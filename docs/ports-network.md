# Network port status

Tracks the assigned classic RedAlert1-NG ports in this worktree, by ID.

## Already present, compared against current code
- **P001 Expansion switches**: `Options.CounterstrikeEnabled` / `Options.AftermathEnabled`
  (`[Expansions]`, default on) are combined with `EXPAND.MIX` / `EXPAND2.MIX` availability in
  `Is_Counterstrike_Installed()` / `Is_Aftermath_Installed()` (`redalert/conquer.cpp`).
  Matches the target: both settings and the expansion files are required.
- **P002 Ignored players**: `Ignored=Yes` on `[OtherN]` becomes `SpawnerPeer::IsMuted`;
  `Spawner_Is_Muted()` rejects every message (`redalert/conquer.cpp`, `redalert/spawner.cpp`).
  The short-phrase allowlist in `Can_Send_Chat` is only for the separate `Diff` chat-mute
  option, not for ignored players. Matches the target.
- **P003 Frame limit**: `Video.FrameLimit` (default 120, `common/settings.cpp`) enforced by
  `Frame_Limiter` (`common/framelimit.cpp`). Added a `MaxFPS` alias in `[Video]` that is used
  only when `FrameLimit` is absent; `FrameLimit` and its default are unchanged. Gap: there is
  still no frameskip/behind behaviour like the old `MaxFPS` (only blocking).
- **P004 Processor use and scrolling**: frame limiter exists without the old
  `LimitCpuUsage`, `ScrollFix` and `LowCpuUsageScroll` options. Default behaviour unchanged.

## Implemented here
- **P005 Trigger index crash**: `LogicTriggerID` / `MapTriggerID` can go negative when a
  trigger is destroyed during processing. Both trigger loops (`redalert/logic.cpp`,
  `redalert/foot.cpp`) now leave the loop for a negative index; the destructor correction is
  unchanged.
- **P012 Greece, Spain and Turkey as countries (opt-in)**: new
  `[MultiplayerDefaults] ExtendedCountries`, default **no** (`RulesClass::NetworkPorts`).
  When no, the join dialog and skirmish dialog list exactly the original
  `HOUSE_USSR..HOUSE_FRANCE` with `HOUSE_USSR` index base; when yes they list
  `HOUSE_SPAIN..HOUSE_TURKEY` with `HOUSE_SPAIN` base (`redalert/netdlg.cpp`,
  `redalert/nulldlg.cpp`, all index conversions updated). The active join/lobby dialog
  (`Net_Join_Dialog`) and the active skirmish dialog (`redalert/nulldlg.cpp`) were checked:
  both enum ranges are contiguous and the button indices stay in range. The LAN lobby
  validates and transmits its 8 country values unchanged. The host lobby and skirmish
  default AI count is clamped to leave room for the human player. Not verified in a
  running game.
- **P013 Aftermath notice in the LAN lobby (opt-in)**: the active host LAN lobby
  (`Net_New_Dialog`) posts a message stating whether Aftermath is enabled or disabled for the
  session, only when `[MultiplayerDefaults] ShowAftermathStatus=yes` (default **no**)
  (`redalert/netdlg.cpp`, `redalert/rules.cpp`; uses `Is_Aftermath_Installed()`). The default
  UI is unchanged and the notice is not shown in the join dialog.
- **P080 `[MultiplayerDefaults]` additions**: `RulesClass::NetworkPorts` (nested
  `NetworkOptions`) fields, default-initialised, read in `RulesClass::MPlayer` with current
  values as fallback and restored by `RulesClass::Reset` (whole-object restore):
  `AIPlayers`, `AIDifficulty` (default **-1**, a sentinel meaning no change; 0..2 =
  Easy..Hard, clamped in the skirmish dialog),
  `TechLevel` (`-1` sentinel = do not touch the existing `BuildLevel`; otherwise clamped
  1..`MPLAYER_BUILD_LEVEL_MAX`), `UnitCount` (`-1` sentinel = original midpoint formula;
  otherwise clamped to `CountMin..CountMax`), `ShowAftermathStatus` (default **no**).
  `AIPlayers` is clamped to leave a human slot: `Rule.MaxPlayers - 1` in skirmish and the
  host lobby's `Rule.MaxPlayers - Session.Players.Count()` in the LAN lobby.
  `MPDefaultAIDifficulty` is applied only to the initial difficulty slider of a fresh
  local skirmish in `redalert/nulldlg.cpp` (0 and 2 map to the ends of the five-step fine
  difficulty slider, 1 to its middle); it never changes the lobby wire state. The LAN
  lobby always spawns with the original synchronized `AIDifficulty=2`
  (`redalert/netlobby.cpp`, `redalert/lobby.cpp`).
  Applied in `redalert/netdlg.cpp`, `redalert/nulldlg.cpp`, `redalert/lobby.cpp`.
  Default rules produce the original behaviour.
- **P078 Spawner options in missions (opt-in)**: `[General]` of `rules.ini` or a map reads
  `NoScreenShake`, `BuildOffAlly` and `SuperTeslaFix`, all default **no**
  (`Rule.MissionPorts`). In single-player missions (`Session.Type == GAME_NORMAL`) they are
  used as a fallback to the existing `spawn.ini` `[Settings]` values in
  `redalert/conquer.cpp`, `redalert/spawner.cpp` and `redalert/combat.cpp`; other games keep
  using `spawn.ini` only.

## Not implemented
- **P007** `spawn.ini` `TechCenterBugFix` / `SouthAdvantageFix`: not read, game logic missing.
- **P025** `RA_DIAG.LOG`: no existing safe diagnostic logger to reuse; not added (no log with
  private data was created).
- **P026** Removing private addresses from `spawn.ini`: not implemented; `Shareable_Settings()`
  masks `Ip` as `0.0.0.0` in shared settings, the user's file is not rewritten.
- **P084** True Gray and Dirty Green colors: not implemented.

## Verification
- Source review of `git diff`; `git diff --check` clean.
- No configure/build/run here; in-game checks are left to the central build.
