# Rollback netcode in VanillaRA

VanillaRA's network games normally use lockstep. Every machine waits until it has every player's
commands for a frame and for enough following frames to cover the network delay, so the slowest
link sets the input delay for everybody and a late packet stops the whole game.

Rollback netcode replaces that wait with prediction. Each frame is simulated immediately with an
empty turn for every remote player whose commands have not arrived yet. When the real turn arrives
and contains commands, the game restores a snapshot from before that frame and simulates forward
again with the correct commands. The model follows the rollback engine of ShieldBattery
(`docs/rollback.md` and `game/src/rollback/` in that project, which brought rollback to StarCraft:
Brood War) and the reimplementation notes in `icedstew/starcraft-broodwar`.

## Enabling it

A network game uses rollback when all players have this build and their `SPAWN.INI` contains:

```ini
[Settings]
Rollback=Yes
```

The setting belongs to the `[Settings]` section, beside `Host`, `Seed` and `GameSpeed`. Every player
must use the same value: a rollback client cannot talk to a lockstep client. Games started from
the old LAN menu, skirmishes and replays keep working exactly as before. The setting is stored in
replays, so a replay of a rollback match records the real commands at the frames they actually
ran on.

## How a live session works

- **Turns.** One frame is one turn per human player. The commands a player queues during a frame
  are that player's turn. Commands are no longer sent `MaxAhead` frames into the future: the turn
  for frame `f` carries the commands that execute on frame `f`.
- **Input delay.** Each player's own commands take effect `InputDelay` frames later (2 by default),
  while its turns are sent ahead by that many frames. This absorbs steady one-way latency without
  rollback. The delay is part of the latency budget: with a 2-frame input delay, a link up to about
  2 frames each way plays with little or no visible correction; anything later than that is rolled
  back up to the prediction limit.
- **Prediction limit.** A client may run at most 8 frames past the newest frame for which it has
  all players' turns. Past that it stalls in the network wait, still servicing the connection and
  sending its turns, until the missing turn arrives. It gives up after the same 17-second timeout
  the spawner uses for a missing player; both stall waits log the same error when it expires.
- **Frame pacing.** Rollback games do not exchange the lockstep `TIMING` events, so the live game
  paces frames from `Options.GameSpeed` the same way lockstep computes its specified frame rate:
  speeds 0 and 1 run at 60 FPS, otherwise one frame per `GameSpeed` ticks of 1/60 second. A
  `GAMESPEED` event changes `Options.GameSpeed` inside the simulation and the speed is saved in
  every snapshot, so a rollback that crosses such an event re-simulates it and ends at the new
  speed.
- **Snapshots.** The engine takes a snapshot on the first frame and every 4 frames after it
  (`ROLLBACK_SNAPSHOT_INTERVAL`), after `Logic.AI()` and before the frame's events are executed,
  with the existing in-memory `Save_Snapshot` serialization and the same extra globals the replay
  bar saves (`Special`, game speed, timing, time quake and sonar state). A snapshot is only loaded
  by the same process in the same scenario, so its format is private. It keeps the theater, its
  mixfiles, lookup tables and type-class artwork that the same scenario already loaded, writes the
  cell array as one raw block instead of testing every cell, keeps the cell array and skips the
  map initialization in `Clear_Scenario` because the load overwrites the map object, cells and
  layers, and stores cell pointers as they are because the fixed object heaps keep their
  addresses; the cleanups that pointer coding did on the live game are still done. Dropped
  snapshot buffers are reused for the next snapshot, so the buffer is not zero-filled or allocated
  again. Snapshot saves and loads skip the `Call_Back` callbacks. Saved games still do the full
  theater and cell initialization and use the unchanged saved-game format and load path. The frame
  CRC and tactical coordinate are still computed and stored for every frame, because replays and
  desync checks need them. Snapshots after `Confirmed` are kept, and before it only the newest
  snapshot at or before `Confirmed` is kept, so a rollback always has a snapshot at or before the
  first mispredicted frame. Turns are kept from the oldest kept snapshot onwards, because
  re-simulating from it needs the turns of frames that are already confirmed. Re-simulating
  confirmed frames does not recreate their frame records, record them twice or report their
  outcome twice.
- **Rollback.** When a turn for a frame that has already run differs from the empty prediction, the
  engine restores the newest snapshot at or before that frame (which can be up to 3 frames before
  it), executes the known turns, runs `Logic.AI()` for the intermediate frames, and updates the
  snapshots and frame CRCs it passes on the way. The corrected frame is drawn on the next map
  render.
- **One frame per player.** Events run in the existing `Execute_DoList` order: houses from
  `HOUSE_MULTI1` upward, each house's events in order. The serialization and CRC code are the same
  code the lockstep and replay paths use.
- **Viewer-local state.** The camera, sidebar state and local selection are kept around a restore,
  like the replay bar does; units that no longer exist in the corrected state are dropped from the
  restored selection.
- **Replays and game end.** Only confirmed frames are written to the replay and checked against the
  recorded CRC. Victory, defeat and restart are held until the frame that produced them is
  confirmed, so a predicted win that a rollback removes can never end the match. Score tallying and
  closing the connections happen at that point, not inside the predicted simulation.
- **Desync detection.** Every confirmed frame numbered as a multiple of 8 has its CRC sent with the
  next turn. A disagreement is logged, calls `Spawner.On_Out_Of_Sync()` once, and is otherwise
  left to the ordinary game outcome (the old lockstep sync check is not used in rollback games).

## Transport

The live path reuses the existing `Ipx` connection manager and its private, reliable, ordered
packets, so it works with direct connections and with CnCNet tunnels without changing the spawner
connection code.

Each rollback packet has a 32-byte header (magic `RBL1`, frame, chunk number, latest confirmed hash
frame and CRC, sender house slot, event count, last-chunk flag) followed by whole `EventClass`
records. A turn with more events than fit in one packet is split into ordered chunks that the
receiver joins before completing the turn. The handshake on frame 0 is still the normal lockstep
`FRAMESYNC` exchange; rollback packets that arrive before the other side leaves that wait are
deferred, and a reliable `FRAMESYNC` is queued before the first rollback turn so both sides always
see the handshake before any turn.

## Testing

Two tools are built into the Debug executable.

### Replay-driven oracle

This is the equivalent of StarCraft's rollback harness. It loads every recorded frame, plays the
local player's turns immediately, and delivers the other players' turns with a fixed delay plus
optional ordered jitter. Every confirmed frame's CRC is compared with the CRC recorded in the
replay; a nonzero mismatch is a failure.

```powershell
$env:REDALERT_ROLLBACK_TEST_REPLAY = 'E:\path\to\game.replay'
$env:REDALERT_ROLLBACK_TEST_DELAY = '4'   # frames, 0..8 (default 3)
$env:REDALERT_ROLLBACK_TEST_JITTER = '2'  # extra ordered frames, default 0
$env:REDALERT_ROLLBACK_TEST_LOG = 'E:\path\to\rollback-test.txt'
vanillara -MINIMIZED -NOAUDIO -NOINTRO -LOCALHOST
```

The process exits with code 0 on a pass and 1 on a failure, writes `ROLLBACK TEST PASS/FAIL` with
rollbacks, maximum depth, predicted steps, snapshot/restore timings and snapshot size to the log,
and keeps a `<log>.progress` file with the current frame. `REDALERT_ROLLBACK_TEST_FRAMES=<n>` stops after frame
`n`. Only replays from this replay format (version 5) can be loaded. Frames whose recorded events
only come from the local player may not exercise a rollback; a two-player replay does.

### Unattended two-client network test

`REDALERT_ROLLBACK_TEST_LIVE_FRAMES` ends the match after the given number of frames, and
`REDALERT_ROLLBACK_TEST_ANIM=<n>` makes each client queue a harmless `ANIM_MOVE_FLASH` event every
`n` frames so the turns are not empty. `REDALERT_ROLLBACK_TEST_LATENCY_MS` holds received rollback
packets back by that many milliseconds, to test real live rollbacks without a slow network.
`REDALERT_ROLLBACK_TEST_LATENCY_JITTER_MS=<n>` adds a varying extra delay of 0 to `n` milliseconds
to each received rollback packet, keeping the packets in order, so that rollbacks change depth as
in a real match. `REDALERT_ROLLBACK_LIVE_PROGRESS=<file>` writes a per-tick progress line. These
variables are test tools only and have no effect on normal games. Start two copies with `-SPAWN` on
one computer with `Ip=127.0.0.1` and different `Port` values, wait for both to start, then load the
resulting `game-*.replay` file in the replay-driven test above.

`REDALERT_ROLLBACK_TEST_LIVE_REPLAY=<replay file>` plays a recorded match again on two live
clients: each client uses its own player's recorded commands from that replay, in the recorded
order, as its local input instead of the captured input, while the other player's turns still
arrive over the network. Give both clients the same replay file and set
`REDALERT_ROLLBACK_TEST_LIVE_FRAMES` to end the match. The replay is read without changing the
scenario or the replay that the live match records itself. On every confirmed frame the client
compares the frame CRC with the recorded one and logs the first mismatch with the frame, expected
and actual CRC, then goes on. Recorded frames before the input delay cannot be sent live; if the
local player has events there, the client logs an error. When the frame limit ends the match, the
client logs one line with the confirmed frames, rollbacks, deepest rollback, CRC mismatches, first
mismatching frame and the total snapshot, restore and step time in milliseconds. Both clients must
start from the same seed and players as the recorded match.

### Environment knobs

- `REDALERT_ROLLBACK_INPUT_DELAY=<frames>`: override the live input delay (default 2, 0..8).
- `REDALERT_ROLLBACK_TEST_LATENCY_MS=<ms>`: simulated one-way receive latency for live tests.

## Known limits

- **Sides must agree.** All players must use the same build and set `Rollback=Yes`. A lockstep
  client in a rollback game is not detected gracefully.
- **Leaving players.** A player leaving during a rollback game is not supported. The lockstep
  `EXIT`/`REMOVE_PLAYER` handling drops connections inside the simulation, which cannot be undone
  by a rollback. The match times out if a player disappears without finishing the match normally.
- **Pausing and dialogs.** The engine steps one turn per simulated frame. Menus and dialogs that
  call `Main_Loop()` still keep turns flowing, but a long modal pause can exceed the prediction
  limit and stall the other players just like a hitch in a lockstep game.
- **Effects while re-simulating.** Sound effects and EVA speech are suppressed while a frame is
  re-simulated, so a correction cannot play a sound twice. A genuinely new sound from the corrected
  turn is not recovered. UI messages are reset on a restore and rebuilt by the re-simulation.
- **Snapshot cost.** `Save_Snapshot` serializes the whole map and object pools. Measured in the
  unoptimized Debug build with the replay test: a snapshot costs about 0.63-0.68 ms on a 2000-frame
  state (315-341 ms for 501 snapshots with both delays running in parallel) and 0.63-0.66 ms late
  in an 8600-frame match (1351-1428 ms for 2151 snapshots with both delays running in parallel). A
  restore costs about 0.47 ms on a 2000-frame state and 0.46 ms late in an 8600-frame match (38 ms
  for 82 restores), down from about 1.9 ms before snapshots kept cell pointers and skipped the map
  clear. The snapshot size is about 1.98 MB there, mostly the raw 16,384-cell block of 1,835,008
  bytes. Before the snapshot format changes a snapshot cost about 2.8 ms and a restore about
  1.9 ms; the full 8600-frame replay test spent 7.6-8.0 s on snapshots. Live takes a snapshot only
  every 4 frames, so the average snapshot cost fits a 60 FPS frame easily, at the price of
  restoring a snapshot up to 3 frames older and running a few more logic-only frames per rollback.
  The full snapshot could still be replaced by a sparse snapshot ring like ShieldBattery's.
- **Other builds.** Only the x64 Debug `vanillara` target is built and tested here. The Tiberian
  Dawn executable and Remastered DLLs were not built. `redalert/rollback.cpp` is in the shared Red
  Alert source list and its live path is behind `NETWORKING`; the replay test entry points are
  compiled out of the Remastered build where the replay bar does not exist.