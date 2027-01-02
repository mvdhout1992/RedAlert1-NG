# Classic ports limitations

Updated 2027-01-02. This standalone, player-oriented document covers the 18 IDs that
[classic-ports.md](classic-ports.md) tracks as partial or as opt-in variants: P001, P002,
P003, P004, P031, P007, P080, P015, P022, P027, P018, P084, P039, P052, P071, P068, P069
and P058. It is not an audit of all 122 checklist rows. Co-op mode is described separately
in [coop-mode.md](coop-mode.md).

Classic defaults are preserved: every option below is off, `no`, absent or at its classic
sentinel unless stated. After the changes below, the 2027-01-01 Windows Debug preset build
and the 12-second default-CRC replay comparison passed (432 identical simulation frames); a
separate x64 Windows Debug test build with `BUILD_TESTS=ON` built and ran
`test_classicsettings`, `test_chatfilter`, `test_replaydepartures`, `test_autosave` and
`test_replaychat`, all passing. Other test executables were not built or run in this check. Opt-in paths are covered only by the focused tests named in each
entry, and live multiplayer remains a testing gap. Each entry separates
missing work from a testing gap; where the reason is not recorded it is marked unknown.
The 2027-01-02 P058 edit adds an opt-in map resize trigger action; the build and replay
check above was rerun for it. The temporary debug-only engine hook described earlier was
removed before the clean rebuild. A standard-library regression helper
(`tools/p058-resize-regression.py`, documented in
[p058-resize-regression.md](p058-resize-regression.md)) generates isolated
`ResizePlayableMap=yes` on/off fixtures with the exact timed `sml`/`big` triggers and compares
per-frame CRCs, requiring common frames before 90 and after 270 and a first mismatch at or
after frame 90 and before frame 270; no production files changed and no live resize replay
was added to the C++ tests.

## Rules, expansions, network and spawner

### P001 - Expansion switches (partial)

- **Support and defaults:** existing `[Expansions] CounterstrikeEnabled` and
  `AftermathEnabled` default on and require installed `EXPAND.MIX` / `EXPAND2.MIX`. Normal
  classic play needs no new keys. The ra-patches `[Options]` spelling is accepted as a
  fallback alias only when the `[Expansions]` entry is absent, so existing classic INI
  files keep precedence and defaults. In a `-SPAWN` game, spawner `[Settings] Aftermath`
  is read unconditionally as before (`Get_Bool`, default off); it is not gated by the
  MIX check here, so legacy spawner/replay behaviour is unchanged.
- **Remaining limitation:** the patch does not check the MIX files; this port keeps that
  check deliberately for safety, so an installation without `EXPAND.MIX`/`EXPAND2.MIX`
  cannot enable expansions through either spelling. Saved options still write only the
  classic `[Expansions]` keys, so save/replay and network-compatible defaults are unchanged.
- **Tests:** `tests/classicsettings.cpp` covers absent/default, alias-only, and
  `[Expansions]`-wins precedence (both values) for both switches. Live `-SPAWN` play with
  real and missing MIX files remains a testing gap. See [ports-network.md](ports-network.md).


### P002 - Ignored players (implemented, opt-in short phrases)

- **Support and defaults:** `Ignored=Yes` mutes every message from that player by default.
  Local/spawner option `[Settings] IgnoredShortPhrases=yes` (off by default) permits only
  the original CnCNet short-phrase allowlist: leading `(Allies):` is skipped by 9 chars,
  matching is case-insensitive and requires the trailing space; defeated and spectating
  senders are still blocked. Separate `Diff` behaviour is unchanged.
- **Remaining limitation:** only that short-phrase allowlist is restored; other ignored
  chatter stays muted by design. The checklist labels the row implemented, but it is in
  this partial-ID review set, so opt-in and multiplayer coverage remain a testing gap
  rather than known missing code. Reason for the review-set label: unknown.
- **Tests:** `tests/chatfilter.cpp` (`test_chatfilter`) covers option off, allowlist
  semantics, `(Allies):` 9-character skip and non-listed phrases. Ignored and
  defeated/spectating senders in live multiplayer with the option off and on remain a
  testing gap. See [ports-network.md](ports-network.md).


### P003 - Frame limit (implemented, opt-in frame skipping)

- **Support and defaults:** existing `Video.FrameLimit` defaults to 120; `MaxFPS` is read
  as an alias only when `FrameLimit` is absent. Local `[Options] FrameSkip=yes` defaults
  to no: when the previous frame exceeded its budget one render is skipped, never two in a
  row, while input, `Logic.AI` and the rest of the simulation always run.
- **Remaining limitation:** this changes rendering only, not simulation rate. The checklist
  labels the row implemented; it is retained in the partial-ID set and lacks documented
  opt-in play/live coverage. Reason for the review-set label: unknown.
- **Tests:** `tests/classicsettings.cpp` verifies `FrameSkip` defaults off and parses when
  set. Frame times and no-consecutive-skip checks in menus, skirmish, replay and network
  play remain a testing gap. See [ports-extras.md](ports-extras.md).


### P004 - Processor use and scrolling (partial)

- **Support and defaults:** frame limiter plus local `[Options]` keys, all default no:
  `LimitCpuUsage` sleeps 1 ms per idle pass of `Sync_Delay`; `ScrollFix` limits edge scroll
  to once every 5 ms (50 ms with `LowCpuUsageScroll`), and with both the step is
  `(_rate[rate]+8)*3`, capped at 500.
- **Remaining limitation:** `Sync_Delay` is the only idle delay loop here; the other dialog
  loops of `limit_cpu_usage.asm` have no separate switch. Reason: menus already block in
  `Frame_Limiter`, so equivalent loops were not ported.
- **Tests:** `tests/classicsettings.cpp` verifies the local option keys default off and
  parse independently when set. CPU profiling in menus and gameplay, and live edge-scroll
  cadence/500-cap checks, remain a testing gap. See [ports-extras.md](ports-extras.md).


### P031 - Right-click scrolling (partial)

- **Support and defaults:** the Yuri's Revenge right-button scroll coasting port from
  `ec03d4a` is integrated as opt-in `[Options] ScrollMethod`, default `-1` (off; the
  upstream default `0` was made opt-in so classic right-click cancels by default). `0`
  coasts away from the press point, `1` moves with the pointer and recentres it, `2` moves
  the other way, and any other value is off; `ScrollRate` slows it. The earlier local
  `[Options] RightDragScroll=yes` (default no) pointer-following drag and
  `RightDragCoast=yes` (default no) 3/4-per-frame coast remain, and are bypassed when
  `ScrollMethod` is 0..2 so the two coasting paths cannot conflict. `Scroll_Map` uses
  `DesiredTacticalCoord` only for methods 0..2; off uses the classic `TacticalCoord` path
  and the coast clock is not updated, so default behaviour matches HEAD.
- **Remaining limitation:** classic right-click defaults are unchanged only while
  `ScrollMethod` is off; enabling 0..2 deliberately replaces right-click cancel with
  remember-on-press/cancel-on-click. Exact YR edge/rate feel and the two coasting paths were
  not compared side by side in an automated test.
- **Tests:** build, replay comparison and `git diff --check` pass. Drag, release and coast
  stop conditions remain manually tested only and are a testing gap. See
  [ports-extras.md](ports-extras.md).


### P007 - spawn.ini options (partial)

- **Live building prerequisites (opt-in):** `[General] TechcenterBugFix=yes` is canonical and
  `[General] UseLiveBuildingPrerequisites=yes` remains an alias (canonical precedence) in
  `Classic_Techcenter_Bug_Fix`; either derives prerequisite flags locally in
  `HouseClass::Can_Build` from active, owned, placed, non-selling buildings. Sticky
  `BScan`/`ActiveBScan` remain classic and the default is off. Sidebar recalculation checks
  `Can_Build` when a tracked building is added or removed. It applies to shared rules and
  maps in single-player and multiplayer and leaves classic defaults unchanged.
- **Support and defaults:** `[Settings] SouthAdvantageFix=yes` in a live `spawn.ini` or the
  replay spawner sets `RangeInEveryDirection` only when the key is present, and the value
  is cleared or restored outside the match. Classic absence leaves ranges unchanged.
- **Remaining limitation:** the rules key itself is not saved in save games or replays, so
  mixed or mid-game changes can differ from the original build list. `[Settings]
  TechcenterBugFix` in `spawn.ini` remains unimplemented: ra-patches only reads and saves it
  (`src/spawn.asm:1230`, `src/loading.asm`, `src/ext/savegame_support.asm`), its commented
  include `src/todo/main.asm:105` names a missing `src/tech_center_bug_fix.asm`, and no
  reference code uses the flag. Reason: no reference behaviour to port.
- **Tests:** `tests/classicsettings.cpp` covers `TechcenterBugFix` canonical/alias precedence
  and `SouthAdvantageFix` absent, present `no` and present `yes` through the shared helper
  used by the spawner. Applying and restoring the value in live and replay spawner paths
  remains a testing gap. See [ports-network.md](ports-network.md).


### P080 - `[MultiplayerDefaults]` (partial)

- **Support and defaults:** adds AI player count, AI difficulty, tech level, unit count and
  `ShowAftermathStatus`; sentinel defaults preserve classic behaviour, and AI count is
  clamped for a human slot. `AIDifficulty` changes the initial slider of a fresh local
  skirmish and, through a separately negotiated lobby extension, the LAN lobby host's
  difficulty. The classic lobby state still means `AIDifficulty=2`.
- **Remaining limitation:** the LAN extension uses new `NET_LOBBY_HELLO` and
  `NET_LOBBY_EXTENSION` messages. With difficulty 2 the host sends none, so classic peers
  are unaffected; with another value the host waits for each player to announce support
  and apply the current revision, so a player whose build lacks the extension cannot
  start that game until the difficulty is put back to 2. The class-focused tests are in
  `tests/lobby.cpp` (`Test_Extension`); the live message handshake is not unit tested.
  See [ports-network.md](ports-network.md).

## Replays, saving, statistics and display

### P015 - Native replays (partial)

- **Support and defaults:** recording and crash recovery (`replay.bin` zip, last complete
  frame) are unchanged and `ReplayChat` defaults off. With local `[Options] ReplayChat=yes`,
  the local player's public (`MESSAGE_TO_ALL`) chat is written to a separate versioned
  `replay-chat.bin` zip sidecar (`RAPC` version 1) bound to the replay by map CRC, rules IDs
  and spawned flag. Base replay stream and header stay version 4, and no sidecar is written
  when the option is off or there is no chat; legacy replays load unchanged. Playback is also
  gated by local `ReplayChat=yes`, displays lines at their frames and skips them when seeking.
  The sidecar codec (`redalert/replaychat.h`) uses strict bounded parsing: 4 MiB, 2000 lines,
  1024-byte names/texts, combined `Name:Text` at most 149 bytes to fit the game message
  buffer, valid player colours, no embedded NUL and non-decreasing frames. The ZIP entry
  size is checked before reading; malformed or mismatched sidecars are ignored. Playback
  state is reset on every new playback and display is gated by the option.
- **Remaining limitation:** only the local player's outgoing public chat is recorded. Chat
  received from network peers is not recorded because packets do not carry a certain
  audience (all/team/private), so uncertain, private, team and system messages stay excluded.
  Chat added after the last archive rewrite can be lost on a crash. This is opt-in metadata
  outside simulation, saves, network state and the replay CRC stream.
- **Evidence:** `tests/replaychat.cpp` (`test_replaychat` in `build/port-focused`) covers
  round-trip, binding mismatch, truncation, oversized names/texts, record/frame limits and
  malformed data. `test_replaydepartures` and `test_autosave` cover the pure P022/P027
  helpers; the classic default replay path is still covered by the replay comparison run.
- **Manual gap:** recording a live public chat in a replay and playing it back, including
  crash recovery, still needs a manual run.
- **Next action/test:** manual live record/playback check; see [ports-replay.md](ports-replay.md).

### P022 - Lost players in replays (partial)

- **Support and defaults:** local `[Options] ReplayDepartures=yes` (default no) labels
  players named by recorded `REMOVE_PLAYER` events in the statistics panel and `F5`
  export.
- **Remaining limitation:** labels are display-only, not stored in the simulation, and
  playback is not held on the loss frame. A replay without a recorded `REMOVE_PLAYER` event
  cannot be labelled. Reason: avoids changing replay compatibility and simulation timing.
- **Evidence:** departure-frame scanning now uses small pure helpers
  (`redalert/classic-replay-departures.h`) covered by `test_replaydepartures`: first
  `REMOVE_PLAYER` event per house wins, frame 0 is valid, invalid house indices and null
  frames are ignored, and missing entries stay `-1`. No replay bytes, events or timing
  changed.
- **Manual gap:** labels and `F5` export in the statistics panel, uninterrupted playback
  and no label for old replays without the event still need a manual replay run.
- **Next action/test:** test labels and `F5` export on a replay with a departure, and verify
  uninterrupted playback and no label for old replays without the event. See
  [ports-replay.md](ports-replay.md).

### P027 - Autosave (partial)

- **Support and defaults:** local `[Options] AutoSave=yes` (default no),
  `AutoSaveInterval=30` seconds (clamped 1..3600, counted as `interval * 15` frames on the
  shared `Frame` counter), slots 998-900, normal save format. It runs only in normal
  single-player missions, not playback or attract mode, and checks files in
  `Paths.User_Path()`.
- **Memory-first (opt-in):** local `[Options] AutoSaveMemory=yes` (default no) makes
  autosaves only capture the identical byte stream in a bounded 16 MiB memory buffer and
  write it atomically via a temporary file; overflow falls back to the normal path and a
  failed write leaves the existing save untouched. Manual saves, defaults, replays and
  network games are unchanged. No measured speedup is claimed without before/after
  profiling.
- **Evidence:** interval clamping and frame conversion, the autosave file marker check and
  slot selection/reuse are pure helpers (`redalert/classic-autosave.h`) covered by
  `test_autosave` in `build/port-focused`: clamp 1..3600 seconds to 15..54000 frames,
  exact `Autosave (auto)\r\n` marker, rotation 998 down to 900, owned-slot reuse only while
  the slot is still allowed, skipping user files and returning -1 when full. Memory-first
  helpers (bounded append/patch, temp path, atomic replace with failure leaving the old
  file intact) are covered by `test_autosave` in `build/port-focused`. Manual saves and
  default autosaves still take the normal `Save_Game` path; no speedup measured without
  profiling.
- **Manual gap:** an in-game autosave run checking `Paths.User_Path()` files and exclusion
  from playback/attract mode, plus profiling save pauses, still need a manual run.
- **Next action/test:** test slot rotation 998-900, interval clamps, user-path files and
  exclusion from playback/attract mode; profile save pauses before considering a
  memory-first path. See [ports-extras.md](ports-extras.md).

### P018 - New statistics panel (implemented, opt-in per-type view)

- **Support and defaults:** spectator statistics show destroyed buildings per player and
  owned/killed counts per category (Vehicle, Infantry, Building, Aircraft). Local
  `[Options] SpectatorTypes=yes` (default no) adds a paged per-unit-type alive/killed
  breakdown for each player in spectator mode only. It reuses existing statistics
  counters; no save or network layout changed.
- **Remaining limitation:** the detailed per-type view is spectator-only and opt-in; the
  default panel stays compact and nothing extra is serialized or sent over the network.
  Reason: preserve classic display and save/network compatibility. The checklist labels
  the row implemented, but P018 is in this review set; live spectator coverage is a
  testing gap.
- **Test coverage and gaps:** `tests/classicsettings.cpp` (`TestSpectatorAndColors`) now
  exercises the production helpers: the compact panel is the default, `SpectatorTypes`
  and `SpectatorCards` select their views (cards win when both are set), spectator
  houses are skipped from the player list, and the Vehicle/Infantry/Building/Aircraft
  owned and killed breakdown order is formatted as expected. These helpers only choose
  the view and format existing counters, so no save or network layout changed. Not
  covered: on-screen rendering, every player/category combination in a live spectator
  game, and a save/replay check with the option on. See
  [ports-observer.md](ports-observer.md).

### P084 - Extra colors (partial)

- **Support and defaults:** local `[Options] ExtraMapColors=yes` (default no) replaces the
  White and Bright Green ramps with True Gray and Dirty Green locally. Local numeric
  `[Options] TrueGrayHouse=<house ID>` and `[Options] DirtyGreenHouse=<house ID>` in
  `conquer.ini` (default `-1`, off) give those remaps to the chosen house ID even with
  `ExtraMapColors` off; negative IDs never match and if both name the same house True Gray
  wins. House IDs are the scenario house numbers (0-based, as stored in `HouseClass::ID`).
- **Remaining limitation:** these are not two additional independent colors. Color numbers,
  `PCOLOR_COUNT`, remap fields, lobby player messages and replay player blocks all assume
  the existing color numbering and 16-player wire format, so 18 simultaneous colors
  were not implemented. Reason: avoid breaking compatibility. Source evidence:
  `redalert/defines.h` defines `MAX_PLAYERS 16` (8 with `REMASTER_BUILD`) and the
  non-Remaster `PlayerColorType` enum has 8 base palette colors (`PCOLOR_GOLD`..`PCOLOR_BROWN`)
  plus extra `PCOLOR_WHITE`/`PCOLOR_BRIGHT_GREEN` slots, with `PCOLOR_COUNT` 19 (11 in
  Remaster); P084 remaps the existing White/Bright Green slots rather than adding color
  numbers to that enum or to player messages.
- **Render paths that change:** only `HouseClass::Remap_Table` for the matching local
  house returns the replacement table (`Local_Extra_Color_Remap` in `init.cpp`, built from
  the same `PALETTE.CPS` row-0 source pixels and `TrueGrayRamp`/`DirtyGreenRamp` tables as
  the `ExtraMapColors` remaps). That covers world drawing of that house's units, infantry,
  aircraft, buildings and house-owned animations (`techno.cpp`, `building.cpp`,
  `anim.cpp`), its sidebar cameo (`sidebar.cpp`), minimap pixels (`planview.cpp`) and
  beacons (`beacon.cpp`). Text colors, dialog UI, `ColorRemaps`, `RemapColor`, save
  layouts, replay player blocks, lobby messages and network packets are unchanged.
- **Test coverage and gaps:** `tests/classicsettings.cpp` (`TestSpectatorAndColors`) now
  exercises the production helpers: with `ExtraMapColors` off every color keeps its
  classic ramp and `TrueGray`/`DirtyGreen` names are ignored; with it on only the White
  and Bright Green rows switch to True Gray and Dirty Green, the name spellings map to
  those two existing colors, and unknown names fall through to the normal `Color`
  number. `Classic_Extra_Color_House` is covered disabled (`-1`), matching True Gray or
  Dirty Green, other/negative houses and the both-options conflict. Not covered: rendered
  ramps, live minimap/sidebar and replay playback with the local house options on;
  independent colors would need a versioned save/wire design first. See
  [ports-visual.md](ports-visual.md) and [classic-ports.md](classic-ports.md).

## AI and combat

Network layer status: the LAN lobby extension now carries independent `TrueGrayHouse` and `DirtyGreenHouse` slot assignments (`-1` off) under a separate `LOBBY_FEATURE_EXTRA_COLORS` capability bit, with range validation and revision START gating; the classic state bytes, player count and `PCOLOR_COUNT` are unchanged, and off-by-default extension bytes remain the legacy 12-byte format. Host defaults come from `[MultiplayerDefaults]` in the rules, and `Spawn_Settings` writes `TrueGrayHouse`/`DirtyGreenHouse` house IDs into `spawn.ini` when set. The spawner reads the house IDs back (validated to the Multi house range), replay playback restores them through spawn.ini, and the palette runtime uses them for the matching house, falling back to the local options when absent.

### P039 - Computer production in missions (partial)

- **Support and defaults:** `FixAIProductionIQ` and `SingleplayerAIObeyPrerequisites` are
  opt-in and default off. The scripted plan is authoritative and expert strategy cannot
  sell mission buildings in solo; classic defaults leave AI production unchanged.
- **Remaining limitation:** the full expert production wish list is not rewritten. Reason:
  preserves mission scripts and avoids solo sell regressions.
- **Tests:** `tests/classicsettings.cpp` (`TestMissionProduction`) covers the shared
  decision helpers used by `house.cpp` with each key off and on: the classic solo
  "computer builds everything" shortcut, the IQ production base-building gate, the
  scripted plan being authoritative in solo, and blocking expert selling/power strategies
  in solo. Live gap: full campaign missions with each key off and on have not been played
  against the reference, so the wish list rewrite remains undone; the helpers only cover
  the decisions listed above. See [ports-ai.md](ports-ai.md).

### P052 - `UseNewBuildingAI` (partial)

- **Support and defaults:** rules `[General] UseNewBuildingAI` (default false) adds service
  depot, missile silo, Iron Curtain and Chronosphere choices through `Can_Build()`, with
  threat urgency for the repair depot.
- **Remaining limitation:** it extends the existing ratio planner rather than replacing it,
  so this is not full new-building AI. Reason: keep the old planner and classic defaults
  intact.
- **Tests:** `tests/classicsettings.cpp` (`TestNewBuildingAI`) covers the production
  helpers used in `AI_Building()`: each added structure (service depot, missile silo,
  Iron Curtain, Chronosphere) is chosen only with the option on, when unowned, buildable,
  affordable and with enough power, and the repair depot is high urgency only while
  threatened or attacked (otherwise medium). Live gap: in-game AI base growth with the
  option on has not been observed in a running mission. See [ports-ai.md](ports-ai.md).

### P071 - Helicarriers (partial)

- **Support and defaults:** rules `[General] HelicarriersFindTargets` (default false) stops
  loaded computer carriers from retreating from `MISSION_HUNT` and uses the existing
  juicy-target helper; opt-in `HelicarriersFindBuildings` (default false) prefers nearby
  enemy buildings first and falls back to the field target. Both keys off preserves the
  classic retreat and no-acquire path; helpers are used by `VesselClass::AI()`.
- **Remaining limitation/live gap:** target selection is still the existing juicy/building
  helpers, not a verified match for any further reference targeting. Buildings are a
  separate opt-in class, not enabled by `HelicarriersFindTargets` alone. Live in-game
  computer carrier behaviour with each key on/off has not been observed in a mission.
- **Next action/test:** focused `test_classicsettings` covers both keys and both target
  classes (`TestCarriersScatterSeeker`); next observe live missions and align the checklist
  row if the reference proves buildings belong to the main key. See [ports-ai.md](ports-ai.md).

### P068 - Long-range scatter (partial)

- **Support and defaults:** opt-in rules `[General] LongRangeScatter` (default false),
  `LongRangeScatterDivisor` (default 16, clamped 1..256) and
  `LongRangeScatterMinimum` (default 0, clamped 0..4096); deterministic distance tuning
  shared with `rules.cpp` clamping and `bullet.cpp` homing/ballistic scatter. RNG calls
  and order are unchanged because scatter distance is computed before `Random_Pick`.
- **Remaining limitation/live gap:** prototype reference tuning, still capped by existing
  `HomingScatter` / `BallisticScatter` values; exact reference scatter at every range is
  not verified, and in-game ballistic/homing spread has not been compared against the
  reference executable.
- **Next action/test:** focused `test_classicsettings` covers short/long distances, caps,
  zero floor and divisor/minimum clamps; next compare live ballistic and homing scatter
  against the reference. See [ports-combat.md](ports-combat.md).

### P069 - `SeekerGuard` (implemented, opt-in)

- **Support and defaults:** rules `[General] SeekerGuard` (default false) makes fixed-wing
  aircraft and helicopters reacquire targets while ammo remains; empty, unarmed, camera or
  team aircraft return to base. Ammo and rate of fire are unchanged. The production gates
  are shared helpers (`Classic_Seeker_Reacquire`, `Classic_Seeker_Keep_Attacking`,
  `Classic_Seeker_Return_To_Base`).
- **Remaining limitation/live gap:** no ammunition or rate-of-fire change is intended. The
  checklist labels the row implemented while [ports-combat.md](ports-combat.md) calls it
  partial; no missing behaviour is identified beyond live verification. Live in-game
  reacquisition, return-to-base and ammo/rate-of-fire behaviour with the option off and on
  has not been observed.
- **Next action/test:** focused `test_classicsettings` covers reacquisition gates, ammo,
  RTB cases and keep-attacking; next verify live missions and align the checklist wording.
  See [ports-combat.md](ports-combat.md).

## Map triggers

### P058 - Map trigger actions (partial)

- **Timed-trigger regression helper:** `tools/p058-resize-regression.py` generates isolated
  on/off fixture maps from `--data-dir` using the exact `ResizePlayableMap=yes` and `[Trigs]`
  `sml`/`big` lines from `build/resize28/gputest.mpr`, reuses `tools/compare-port-replays.py`
  for candidate self comparisons, and asserts enabled/disabled per-frame CRC divergence
  starting in frames 90-269 with common frames covering pre-90 and post-270 gameplay (CRC
  divergence does not prove bounds restore at frame 270). Commands, evidence and limits are in
  [p058-resize-regression.md](p058-resize-regression.md); production code is unchanged.

- **Support and defaults:** actions 40 and 50-67 are covered; all new map options default
  off. With `[General]`/`[Basic] SecondaryColor=yes`, action 53 stores a separate runtime
  sidebar text color; the default uses the classic single `RemapColor`.
- **Disabled-trigger persistence (opt-in):** `redalert.ini` `[Options]`
  `TriggerPersistence=yes` (default no; command line `-TRIGGERPERSISTENCE` also enables it)
  saves disabled trigger IDs in a bounded `.TGD` sidecar next to the save file in normal
  single-player games only, using `Trigger_Save_Disabled`/`Trigger_Load_Disabled` with the
  absolute save filename (relative names resolved against `Paths.User_Path()`, where
  `Save_Game` writes) and the exact save bytes. The sidecar is the full save filename plus
  `.TGD` (`SAVEGAME.001.TGD`, `SAVEGAME.002.TGD`); the extension is appended, never
  replaced, so slots stay distinct and a `.TGD` input cannot delete itself. The sidecar
  binds to save length and SHA-256 and is ignored if stale. Saving with the option off
  still calls the save hook with `enabled=false` to remove that save's stale `.TGD` file
  only; loading with it off calls the load hook with `enabled=false`, which clears runtime
  disabled state without touching files.
  Multiplayer, skirmish and playback neither read nor write `.TGD`.
- **Map resize action (opt-in):** `[General]` or `[Basic]` `ResizePlayableMap=yes` (default off) enables map trigger action 46 (`TACTION_MAP_RESIZE_PLAYER_VIEW`), an original RA1 port of the Yuri's Revenge action 40 resize-player-view semantics (`ra2-decomp` revision `45a1087b414d794bca37e3d53655868ce9cb0dad`, `src/taction.cpp` `TAction_RESIZE_PLAYER_VIEW`): the action sets the playable map rectangle, recalculates cell attributes and zones, and clamps the tactical camera. The rectangle is stored only in the existing fixed serialized action value `Data.Value` as a packed decimal 32-bit integer (low bytes x, y, width, height); no extra INI fields are written or read, so the next action is never consumed. Example action entry: `46,0,0,505939978` (x=10, y=8, width=40, height=30 = 10 | 8<<8 | 40<<16 | 30<<24). Validation is atomic: disabled option, negative/corrupted values, rectangles outside the safe physical map interior (1-cell border reserved, maximum 127), or smaller than 8x8 are ignored with no state change; expansion beyond the current playable bounds is allowed. On success dimensions are set, cell attributes recalculated, all zones reset (`MZONEF_ALL`), the existing tactical camera position is clamped rather than snapped and a full redraw is requested. Covered by focused `test_mapresize` (disabled, shrink, expansion, corrupted inputs, decimal roundtrip, and P058 membership/target-rule checks). P058 resize behavior on the same opt-in action 46: while a resized playable rectangle is active, membership is recomputed on resize for units, infantry, aircraft and buildings without deleting or freezing them; explored terrain is never unmapped. Vehicles and infantry excluded by a shrink are additionally protected from edge-of-world cleanup (no general freeze; no save/replay promise for resized games): before the fix frame 0 had 5 vehicles and 2 infantry with no human assets, after the fix frames 0 and 1 had 12 vehicles and 4 infantry with both sides present (`build/count58.prev.txt`, `build/count58.txt`). Look calls for outside objects are blocked while active and an appropriate Look(false) is restored when an object re-enters or expansion makes it inside, including buildings. Movement and team script guard->move->guard continuing outside, and power/drain/income and production remaining active including physically valid factory exits, are OpenTS observations; the corresponding RA1 economy, production and movement behavior is unverified. Automatic acquisition filters outside candidates early in Evaluate_Object before scoring, so a guard outside may still acquire and fire at an inside enemy. Existing attacks are unchanged except when both attacker and target are outside, which drops attack to guard; an inside attacker keeps firing at an outside target. An outside attacker against an inside target moving back in and re-engaging was observed in OpenTS only; RA1 keeps the order and relies on the native AI, neither forced nor verified. Orders are never bulk-cleared and existing IsLocked handling is unchanged. Evidence: measured OpenTS x64 build 66984722 headless runs (20 runs), not retail YR evidence. Gaps: Look suppression is per-object and does not hide previously explored cells; the runtime-only membership side table is erased on object destruction and reset on mission clear, and does not serialize; focused coverage is helper-only (unit tests; no live resize replay is included) and the replay verifies classic defaults only.
