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

- Not changed. This item needs a decision, and the earlier playback hooks were removed again so
  that classic playback is preserved: a replay plays to its natural end, or ends when the recorded
  scenario ends (`End_Replay` in `redalert/replaybar.cpp` when someone wins, loses or restarts),
  exactly as before.
- What exists: on a live connection loss `Destroy_Connection` in `redalert/netdlg.cpp` queues a
  `REMOVE_PLAYER` event, and `Queue_Record` writes it into the replay. In a live network game
  `Queue_AI_Multiplayer` in `redalert/queue.cpp` handles that event for the other players.
- Gap: native playback runs events through `EventClass::Execute` in `redalert/event.cpp`, which
  has no `REMOVE_PLAYER` case, and the network handler in `queue.cpp` is not used while
  `Session.Play` is set. So in a replay the `REMOVE_PLAYER` event does nothing: the lost player's
  house is not marked departed, the statistics panel keeps showing it, and the replay does not
  hold on the frame of the loss. Replays recorded before this work do not have the event at all.
- Left out because removing a house or stopping playback early changes how existing replays play
  back, and the work list item does not say which of the two the classic game should do.

### P023 - Binary patch tooling / hook check

- Assessed as not applicable. The hook check lists patches of the original `ra95.dat`
  executable; this code base is the game's source and has no patched addresses or binary to
  compare against. Nothing was implemented.

## Files changed

- `redalert/replaybar.cpp`: world state export on `F5` (`Export_World_State`).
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
   before (P022 is unchanged, see the gap above).
5. Attract mode and a normal game behave as before; `F5` still opens chat for that player in a
   live multiplayer game.
