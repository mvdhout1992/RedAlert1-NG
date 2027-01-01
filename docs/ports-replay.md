# Replay ports

Ports of the replay items of the CnCNet/ra-patches work list. Everything here is playback-only;
the default game, its timing, random calls, replay file format and classic replay playback are
unchanged. No rules setting was added, because none of these change gameplay.

## Status

### P015 - Existing native replays; compare crash recovery and chat

- Done by the existing replay code in `redalert/replay.cpp` and `redalert/queue.cpp`.
- Recording: `Start_Recording`, `Queue_Record` and `Queue_Playback` write and read `replay.bin` in
  a zip archive together with the map, spawner settings and rules.
- Crash recovery: while a game is being recorded the archive stays readable, `Finish_Replay`
  rewrites it compressed at the end (also from `atexit`), and `Find_Last_Playback_Frame` stops at
  the last complete frame when the events of the last frame are missing.
- Gap: chat is not recorded. Multiplayer chat is sent as network packets and shown with
  `Session.Messages.Add_Message`; it is not part of the recorded event list, so a replay does not
  show it. Recording it would need a new replay entry; left out to keep the format.

### P016 - Replay controls

- Done by the existing `redalert/replaybar.cpp` (CO2's replay controls): space pauses, the bar
  buttons and `,` / `.` jump 15 seconds (`SEEK_STEP`), `-` / `[` and `=` / `]` change the speed
  (1/4x to 8x), `Home` / `End` go to the start or end, rewind uses snapshots taken every 30
  seconds (`MAX_SNAPSHOTS` 40, about 2 MB each), and the bar can be dragged. Only available in
  non-Remastered builds and not in attract mode.
- Limit: only the 40 snapshots that were kept can be rewound to; rewinding further loads the
  earliest snapshot and continues from there.

### P017 - Spectator view in replays

- Done by the existing statistics panel of `redalert/replaybar.cpp` (`T` or the stats button). It
  shows each active player's name, money, units, buildings and kills, and updates as the replay
  plays. No changes were made, as no spectators panel work was asked for.

### P020 - World state export

- Added. While a replay is played back with its control bar, `F5` calls `Export_World_State` in
  `redalert/replaybar.cpp` and writes `world-<date-time>.txt` to the user's Red Alert folder
  (`Paths.User_Path()`). It lists the frame and one block for every active house that is not the
  neutral house: human players and computer houses, with money, unit count, buildings, kills and
  the status of the house (`departed` when it lost its connection or left, `defeated`, or
  `computer`). The file name is shown in a game message.
- The write is bounded: at most `MAX_PLAYERS` houses and 64 KB. Text is built with `snprintf`.
- `F5` is free during playback: it is only the live-game chat key for the fourth other player,
  and chat input is disabled while a replay is played. The key is handled only by
  `Replay_Bar_Key`, so a normal game and attract mode are not affected. In attract mode a replay
  has no control bar, so export is not available there.

### P022 - Lost players in replays

- Done, opt-in. `ReplayDepartures=yes` in the `[Options]` section of `REDALERT.INI`
  (`Options.ReplayDepartures`) turns on the annotation of lost players in replays. The default is
  `no`: without it, nothing in this section has any effect and playback behaves exactly as before.
- What exists: on a live connection loss `Destroy_Connection` in `redalert/netdlg.cpp` marks the
  house departed and queues a `REMOVE_PLAYER` event, whose `Data.General.Value` is the
  `HousesType` of the player who left. `Queue_Record` in `redalert/queue.cpp` writes the event into
  the replay. No replay format change was made: the event is already part of the recorded events.
- Index: `Find_Last_Playback_Frame` in `redalert/replay.cpp` reads the events of every complete
  frame during its scan (it does not execute them and puts the file position back) and records in
  `DepartureFrame` the file frame of the first `REMOVE_PLAYER` event for each house.
  `Get_Playback_Departure_Frame` returns it, or -1. `Start_Playback` and `Stop_Playback` clear the
  index, and every `Find_Last_Playback_Frame` scan rebuilds it.
- Display: with the setting on, `Is_Departed_By_Replay` in `redalert/replaybar.cpp` is true once
  the current `Frame` is at or past the indexed frame. It only compares frames, so seeking,
  rewinding through a snapshot and starting over need no extra state. The statistics panel draws
  the card grey and adds ` (left)` to the name; `F5` world state export writes ` (departed)` for
  that house instead of `defeated` or `computer`.
- Never ends the replay: a departure does not call `End_Replay` or change `LastFrame`. The replay
  still ends only at its natural last frame (`Frame > LastFrame` calls the existing `End_Replay`),
  or when the recorded scenario ends through a win, loss or restart, as before.
- No simulation change during playback: the annotation is not stored in `HouseClass`. The
  simulation is not told about the loss, so after the departure frame the lost player's units,
  buildings and money in the replay keep being simulated and counted exactly as they were before.
- Limits: a departure is only recognised from a recorded `REMOVE_PLAYER` event. Replays made before
  this event was recorded, single player and skirmish replays, and losses that produced no event
  (for example a game that ended before the event was executed) have no entry, so nothing is
  marked. The event is trusted only for its house number; an out-of-range value is ignored, and
  only the first event for a house counts. `Data.General.Value` is assumed to be `HousesType` as
  `netdlg.cpp` and `queue.cpp` use it. Seeking before the indexed frame clears the mark again.
- Left out on purpose: nothing is written to the houses (`IsDeparted`), nobody is removed, and
  playback is not stopped or delayed on a loss. Chat is still not recorded (see P015).

### P023 - Binary patch tooling / hook check

- Assessed as not applicable. The hook check lists patches of the original `ra95.dat`
  executable; this code base is the game's source and has no patched addresses or binary to
  compare against. Nothing was implemented.

## Files changed

- `redalert/replaybar.cpp`: world state export on `F5` (`Export_World_State`), and for P022
  `Is_Departed_By_Replay` with the statistics panel and export annotation.
- `redalert/replay.cpp`, `redalert/replay.h`: P022 departure index (`Get_Playback_Departure_Frame`).
- `common/settings.h`, `common/settings.cpp`: P022 `[Options] ReplayDepartures`, default `no`.
- `docs/ports-replay.md`: this file.

## Verification

Focused source checks and `git diff --check` were run. Nothing was configured, built or run here;
the integrated build does that.

Manual checks in a Vanilla RA x64 Debug build (`vanillara -MINIMIZED -NOAUDIO -NOINTRO -LOCALHOST`):

1. Play a skirmish or multiplayer game with AutoSaveReplays and confirm a `.replay` in the user
   folder plays back from Load Replay.
2. During playback: space pauses, `,` / `.` jump about 15 seconds back and forward, `-` / `=`
   change speed, `T` shows the statistics, the bar can be dragged and the start button rewinds.
3. Press `F5` during playback: `world-<stamp>.txt` appears in the user folder with the frame and
   one block per house (human and computer, with departed/defeated/computer status), and the
   message says it was saved.
4. Play a multiplayer replay where a player lost their connection: it plays to its natural end as
   before. With `ReplayDepartures=yes` in `[Options]` of `REDALERT.INI`, that player's statistics
   card turns grey with ` (left)`, the `F5` export says ` (departed)` from the loss frame on, and
   jumping back before the loss frame clears the mark; with the default `no` nothing changes.
5. Attract mode and a normal game behave as before; `F5` still opens chat for that player in a
   live multiplayer game.

## Replay chat, departed players and autosave

- **P015 replay chat (opt-in):** local `redalert.ini` `[Options] ReplayChat=yes` (default no)
  records the local player's public chat (`MESSAGE_TO_ALL`, never allies, private messages or
  system messages) with frame, colour, name and text into a separate versioned
  `replay-chat.bin` zip entry (`RAPC` magic, version 1). The entry carries the replay binding
  (map CRC, rules IDs, spawned flag) and uses bounded strict parsing: at most 4 MiB, 2000
  records, 1024-byte names and texts, combined `Name:Text` of at most 149 bytes for the
  game message buffer, valid player colours, no embedded NUL and non-decreasing frames; the
  ZIP entry size is checked before reading and a malformed or mismatched entry is ignored.
  Playback state is reset on every new playback and display is gated by the local option. Base replay streams stay version 4 and replays without the option or
  without chat have no entry; old replays load unchanged. Playback also requires local
  `ReplayChat=yes`, shows lines up to the current frame, and seeking skips lines at or before
  the target frame. Chat recorded after the last completed archive rewrite may be lost if
  the game crashes. Chat from network peers is not recorded because the packet does not carry
  a certain audience. Focused test `test_replaychat` covers the codec.
- **P022 departed players:** opt-in `ReplayDepartures=yes` still labels players named by recorded
  `REMOVE_PLAYER` events only in the statistics panel and `F5` export. Playback is not held on the
  loss frame and the lost player's units and money keep running; this is display-only, not a full
  simulation of a departure. Replays without the event show no mark.
- **P027 autosave:** no memory-first speed-up is attempted yet; save pauses in long missions still
  need to be measured before changing the save writer.
