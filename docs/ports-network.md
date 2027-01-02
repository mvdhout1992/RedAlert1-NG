# Network port status

Tracks the assigned classic RedAlert1-NG ports in this worktree, by ID.

## Already present, compared against current code
- **P001 Expansion switches (partial, documented difference)**: existing
  `Options.CounterstrikeEnabled` / `Options.AftermathEnabled` are read from `[Expansions]` in
  `redalert.ini` (default on) and combined with `EXPAND.MIX` / `EXPAND2.MIX` availability in
  `Is_Counterstrike_Installed()` / `Is_Aftermath_Installed()` (`redalert/conquer.cpp`). The
  installed MIX files are still required; this tree does not bypass the file checks.
  The CnCNet `expansions.asm` patch differs in three ways: it reads the switches from
  `[Options]` (not `[Expansions]`); its hooks return the switch alone without checking
  `EXPAND.MIX` / `EXPAND2.MIX`; and in a `-SPAWN` game its `Is_Aftermath_Installed` hook
  returns the spawner `[Settings] Aftermath` value (default **no**), ignoring the
  `redalert.ini` Aftermath switch, while `Is_Counterstrike_Installed` still uses
  `CounterstrikeEnabled`. The spawner here reads `[Settings] Aftermath` for
  `bAftermathMultiplayer` / `NewUnitsEnabled` but does not override the expansion-install
  checks. No unsafe bypass was added.
- **P002 Ignored players (implemented, opt-in short phrases)**: `Ignored=Yes` on `[OtherN]`
  becomes `SpawnerPeer::IsMuted`; by default `Spawner_Is_Muted()` still rejects every message
  from that peer (`redalert/conquer.cpp`, `redalert/spawner.cpp`). The separate `Diff` chat-mute
  option and its `Can_Send_Chat` allowlist are unchanged.
  Opt-in `[Settings] IgnoredShortPhrases=yes` in `spawn.ini` (default **no**) lets ignored
  peers through only when the message matches the original CnCNet `chat-func.c` allowlist and
  matching rules: a leading `(Allies):` is skipped (exactly 9 characters, as in the original,
  so the following space remains and ally-prefixed messages do not match), then the whole
  remaining text is compared case-insensitively, including the trailing space the game
  appends to sent messages. A
  defeated or spectating sender stays muted even for a listed phrase. The setting is read with
  the other spawner settings, so all clients and replays use the same value; it does not
  affect outgoing chat or unmuted peers. Implementation: `redalert/chatfilter.h`,
  `SpawnerClass::IsIgnoredShortPhrases`, `Spawner_Is_Muted()`.
- **P003 Frame limit**: `Video.FrameLimit` (default 120, `common/settings.cpp`) enforced by
  `Frame_Limiter` (`common/framelimit.cpp`). Added a `MaxFPS` alias in `[Video]` that is used
  only when `FrameLimit` is absent; `FrameLimit` and its default are unchanged. Opt-in local
  `[Options] FrameSkip=yes` in `redalert.ini` (default no): in `Main_Loop`, when the time
  since the previous frame start is more than 1.5 times the frame budget (`GameSpeed*1000/60`
  ms, or `1000/DesiredFrameRate` in CnCNet network games), `Map.Render` is skipped for that
  pass. Two renders are never skipped in a row, and input, `Logic.AI` and every other part of
  the simulation still run; only drawing is skipped. Simulation state does not depend on the
  option, so saves, replays and network stay compatible.
- **P004 Processor use and scrolling**: the frame limiter, plus three opt-in local
  `[Options]` keys (default no). `LimitCpuUsage=yes` sleeps 1 ms in each idle pass of the
  `Sync_Delay` loop (the only idle delay loop in this port; menus already block in
  `Frame_Limiter`, so the other dialog loops of `limit_cpu_usage.asm` need no switch).
  `ScrollFix=yes` runs the edge scroll in `ScrollClass::AI` at most every 5 ms (the first
  call always runs), or every 50 ms with `LowCpuUsageScroll=yes`; with both on the smooth
  scroll step becomes `(_rate[rate]+8)*3` capped at 500 as in `scrollrate_fix.asm`. Default
  behaviour is unchanged.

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
  `MPDefaultAIDifficulty` is applied to the initial difficulty slider of a fresh local
  skirmish in `redalert/nulldlg.cpp` (0 and 2 map to the ends of the five-step fine
  difficulty slider, 1 to its middle). In the LAN lobby `Update_Hosted_Lobby` gives the
  host's value to `Lobby.Set_Settings`, and a value other than 2 is negotiated in the
  separate `NET_LOBBY_EXTENSION` message: the host sends it only to players that announce
  support in `NET_LOBBY_HELLO` and waits until every player has applied the current
  revision. The classic `NET_LOBBY_STATE` message and its spawn value `AIDifficulty=2`
  are unchanged; with difficulty 2 no extension is sent, and a host waiting for an
  extension cannot start with a player that does not support it
  (`redalert/netlobby.cpp`, `redalert/lobby.cpp`).
  Applied in `redalert/netdlg.cpp`, `redalert/nulldlg.cpp`, `redalert/lobby.cpp`.
  Default rules produce the original behaviour.
- **P084 network extra colors (partial)**: `LobbySettings` carries independent `TrueGrayHouse` and `DirtyGreenHouse` lobby slot assignments (`-1` off, validated to `-1..LOBBY_SLOTS-1`); the LAN host seeds them from `RulesClass::NetworkPorts.MPDefaultTrueGrayHouse`/`MPDefaultDirtyGreenHouse` (`[MultiplayerDefaults] TrueGrayHouse`/`DirtyGreenHouse`, default `-1`). They travel in the revision-gated `NET_LOBBY_EXTENSION` message under the separate `LOBBY_FEATURE_EXTRA_COLORS` capability bit: the extension stays 12 bytes when both are off and grows to 14 bytes when set, leaving legacy bytes unchanged; a guest must announce the bit and apply the current revision before start. `Spawn_Settings` emits `TrueGrayHouse=`/`DirtyGreenHouse=` with the spawn house ID only when set to a slot that is actually occupied by a player or computer in the spawn order (values pointing at an empty slot are ignored). Classic `NET_LOBBY_STATE`, slot count and `PCOLOR_COUNT` are unchanged. The live spawner reads `[Settings] TrueGrayHouse`/`DirtyGreenHouse` from `spawn.ini` (and the copy stored in a replay), accepting only spawn houses `HOUSE_MULTI1` and above with `TrueGrayHouse` winning over `DirtyGreenHouse`; `SpawnerClass::Extra_Color_House` applies them only while a non-single-player game is active, keeping local `[Options]` values and classic remaps as fallback, so saves, replays and network messages are unchanged.

- **P078 Spawner options in missions (opt-in)**: `[General]` of `rules.ini` or a map reads
  `NoScreenShake`, `BuildOffAlly` and `SuperTeslaFix`, all default **no**
  (`Rule.MissionPorts`). In single-player missions (`Session.Type == GAME_NORMAL`) they are
  used as a fallback to the existing `spawn.ini` `[Settings]` values in
  `redalert/conquer.cpp`, `redalert/spawner.cpp` and `redalert/combat.cpp`; other games keep
  using `spawn.ini` only.

## Implemented here (continued)
- **P007 SouthAdvantageFix, explicit only**: `[Settings] SouthAdvantageFix=yes` in a live
  `-SPAWN` `spawn.ini`, or in the `spawn.ini` stored in a replay, now sets
  `Rule.CombatPorts.RangeInEveryDirection` (the existing P062/P110/P111 option). It is applied
  only when the key is present, and again after `[General]` is read as a fallback for a map or
  layered rules, so all spawned clients and replays that contain the same `spawn.ini` run the
  same simulation. Lobby-generated settings clear the override, and absent keys leave the
  rules value alone. `TechCenterBugFix` is an accepted permanent gap: the reference only
  reads and saves it (`src/spawn.asm:1230`, `src/loading.asm`, `src/ext/savegame_support.asm`);
  its commented `%include "src/tech_center_bug_fix.asm"` in `src/todo/main.asm:105` points to a
  file absent from ra-patches, and no reference code consults the flag. No behaviour was
  invented; the key remains ignored and classic defaults are unchanged.
- **P025 Diagnostic log (opt-in, local)**: `[Options] DiagnosticLog=no` in the local
  `CONQUER.INI`; default **no**. When enabled, `RA_DIAG.LOG` in the user folder receives startup
  stages (paths, crash handler, command line parsed, configuration/settings, video, rules, game
  data, game initialized, entering/finished game, shutdown), the scenario basename, and on
  Windows the crash offset and module basename from the crash handler. It records no player
  names, network addresses, command-line arguments or other secrets, and sends nothing over
  the network. The setting is read directly at startup before the rest of the settings so
  early crashes can be logged too.
- **P026 RemovePlayerAddresses (opt-in, live `-SPAWN` only)**: `[Settings]
  RemovePlayerAddresses=yes` in the physical live `spawn.ini`; default **no**. After the file is
  fully read and the live spawner has started, only the values of `Ip=` entries inside
  `[OtherN]` sections are replaced with `0.0.0.0` in the physical file. All other bytes,
  including line endings, whitespace, inline `;` comments and sections, are preserved. The
  original is re-read and compared before writing a temporary file next to it; the temporary
  file is created exclusively and an existing `.tmp` file is never overwritten or deleted
  (startup aborts and preserves it on a collision). The temporary file is read back and
  verified, the source is checked again immediately before the atomic rename, and on any
  mismatch or failure only the temporary file created by this attempt is removed while the
  original is left untouched; startup then fails closed with a message. It runs only after
  the live `spawn.ini` was read and all settings/players were accepted. It never runs for
  replays (`Start_Playback`), lobby settings (`Start_Lobby`), saved games loaded through
  replay, `Shareable_Settings()`, or when the setting is absent; the in-memory `File` keeps
  the addresses for the current match.

## Implemented here (continued)
- **P084 True Gray and Dirty Green (opt-in, local)**: `[Options] ExtraMapColors=yes` in the local
  `redalert.ini`, default **no** (`Settings.Options.ExtraMapColors`, `common/settings.h/.cpp`). When
  on, the palette rows of two extra player colors, `PCOLOR_WHITE` and `PCOLOR_BRIGHT_GREEN`, are
  replaced locally with True Gray and Dirty Green ramps in `redalert/init.cpp`; the original eight
  colors, `PCOLOR_COUNT`, all 16 color numbers and the 16-player wire format are unchanged, and no
  serialized class layout changed. A map can name `Color=TrueGray` (or `True Gray`/`TrueGrey`) or
  `Color=DirtyGreen` (or `Dirty Green`) in a `[House]` section (`redalert/house.cpp`); these
  map-only names reuse the same two existing extra color numbers and are ignored when the option is
  off, leaving the house color unchanged. When off, defaults and all existing colors are unchanged.
  True Gray and Dirty Green ramps were chosen from the existing Red Alert palette ranges; not
  verified in a running game.
- **P024 Spectator house (existing explicit opt-in)**: see [ports-observer.md](ports-observer.md).
  Spectators remain ordinary `Multi1`..`Multi16` houses, marked defeated and given no start
  waypoint; there is no Neutral-house assignment and no change to the serialized house range.
  `[MultiN] IsSpectator=yes` is part of the shared `spawn.ini` read by `Start`, `Start_Playback`
  and `Start_Lobby` and kept by `Shareable_Settings` (only `Ip=` values are redacted), so all
  clients and replays of a match that opts in use the same setup. Default is off. No new
  `spawner.cpp` changes were needed for this entry.

## Verification
- Source review of `git diff`; `git diff --check` clean.
- No configure/build/run here; in-game checks are left to the central build.
- P007: verified by source review only: `SouthAdvantageFix` is read with `Is_Present`, defaults
  off, is applied in live `Start`, `Start_Playback` and `RulesClass::General`, and is cleared
  in `Start_Lobby`; `Stop_Playback` and `On_Mission_Loaded` restore the saved rule value so
  the override does not leak. No serialized class layout was changed. `TechCenterBugFix` is
  not parsed. In-game sync/replay check pending.
- P025: verified by source review only: `DiagnosticLog` defaults off in `SettingsClass`, is read
  from `[Options]`, and every log call site emits only static stage names, a basename or a
  crash offset/module basename. Writing `RA_DIAG.LOG` itself was not run here (no user data
  touched).
- P026: verified by source review only: redaction scans bytes line by line and changes only
  `Ip=` values under `[OtherN]`; write path is temp file, read-back verification and rename;
  replay/lobby/default paths never call it. No fixture file was written into user data; a
  central build should test a temporary fixture `spawn.ini` with mixed line endings and
  unrelated sections.

## P002 focused tests
- `tests/chatfilter.cpp` (`test_chatfilter` target) covers disabled full mute, enabled original
  allowlist and case/`(Allies):` matching, nonlisted phrases, near matches (missing or extra
  spaces, prefixes/suffixes, lowercase prefix), unmuted peers, and defeated/spectating senders.
- Verified in this worktree with the standalone x64 Debug test executable; see the worker
  report for the exact command result.

**P084 audit (independent colors):** Making True Gray and Dirty Green coexist with all
eight existing colors was reviewed and not implemented. Color numbers are the existing
eight-entry `PCOLOR_*` range (`PCOLOR_COUNT`), remap selection (`RemapColor`), lobby
player color messages and replay player records all carry those numbers, and the player
color field is a small fixed enumeration in the 16-player wire format. Adding two more
independent colors would change serialized/replay/lobby compatibility; the local
replacement of White and Bright Green remains the compatible opt-in behaviour.
