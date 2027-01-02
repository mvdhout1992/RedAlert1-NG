# Classic ports checklist

Status of the comparison rows, based on the per-area notes in `docs/ports-*.md` plus targeted source checks. One row per ID. Regression evidence from intermediate integration builds is listed below.

## How to read the status

| Status | Meaning |
| --- | --- |
| implemented | Ported in this tree. Most gameplay ports are opt-in and off by default; the key column names the switch. |
| partial | Ported with a documented gap, or only part of the original multi-part item. |
| existing | Already present in RedAlert1-NG before this port work. |
| deferred | Not implemented, or left out pending a decision. |
| not applicable | Intentionally excluded in the report, or assessed as not applicable to this source tree. |

## Quick configuration

Classic defaults need no changes: every new gameplay, rules and display option defaults to off, `no`, `0` or a sentinel that keeps the old behaviour, and the old menus, triggers, AI, timing and random calls are unchanged with no keys set.

| Where | Synced? | Keys summarised here |
| --- | --- | --- |
| `rules.ini` or map `[General]` (and map `[Basic]` for map options) | Synced: every player and replay must use the same rules/map | AI options ([ports-ai.md](ports-ai.md)), combat options ([ports-combat.md](ports-combat.md)), map options and trigger actions ([ports-map.md](ports-map.md)), `Controls*` rules ([ports-controls.md](ports-controls.md)), `SortCameoOrders`/`CameoOrder`/`AlternativeRifleSound`/`UseGrenadeThrowingSound`/`FixTeslaBolt` ([ports-visual.md](ports-visual.md)), world fixes ([ports-world.md](ports-world.md)), `OilPumps`/`ProvidesCredits` ([ports-extras.md](ports-extras.md)), `[MultiplayerDefaults]` additions ([ports-network.md](ports-network.md)) |
| `redalert.ini` `[Options]` | Local to that computer, not synced | `ExtendedMissionMenu`, `SpectatorCards`, `ExtendedControls` and the `[SDLHotkeys]` keys `KeyPlaceBuilding`/`KeyRepeatBuilding`, `ExtendedDisplay` and the individual display options, `AutoSave`/`AutoSaveInterval`/`AutoSaveMemory`, `RightDragScroll`, `RightDragCoast`, `FrameSkip`, `LimitCpuUsage`, `ScrollFix`, `LowCpuUsageScroll`, `DiagnosticLog`, `ReplayDepartures`, `ReplayChat` |
| `spawn.ini` `[Settings]` | `SouthAdvantageFix` and `IgnoredShortPhrases` are synced with the match and replay spawner; `RemovePlayerAddresses` is local file handling | `SouthAdvantageFix` (explicit key only, sets `RangeInEveryDirection`), `IgnoredShortPhrases` (default no; allows ignored peers only original short phrases) and `RemovePlayerAddresses` (redacts `Ip=` under `[OtherN]` in the live file after reading). `TechCenterBugFix` is an accepted permanent gap. |
| `[Expansions]` in `redalert.ini` | Local | `CounterstrikeEnabled`/`AftermathEnabled` (existing, default on; the expansion files are still required) |

Rules options live in `RulesClass` nested option structs, are read with the current value as fallback so layered rules and map rules override only the keys they name, and are restored by `RulesClass::Reset()`. `RulesClass` is not serialized in savegames; no save, replay or network class size was changed by these ports.

## Network, lobby and spawner ([ports-network.md](ports-network.md))

| Item | Status | Key / limitations |
| --- | --- | --- |
| P001 Expansion switches | partial | Existing `[Expansions] CounterstrikeEnabled`/`AftermathEnabled` (default on) combined with `EXPAND.MIX`/`EXPAND2.MIX` presence; installed MIX files still required, no unsafe bypass. Patch `[Options]` spelling accepted only as fallback alias when `[Expansions]` lacks the entry; `-SPAWN` Aftermath comes from spawner `[Settings] Aftermath` (see [ports-network.md](ports-network.md)). |
| P002 Ignored players | implemented | `Ignored=Yes` mutes every message by default; opt-in `spawn.ini` `[Settings] IgnoredShortPhrases=yes` allows only the original CnCNet short-phrase allowlist with its exact matching semantics (leading `(Allies):` skipped by 9 chars, case-insensitive, trailing space required), except defeated/spectating senders. Separate `Diff` behaviour unchanged. |
| P003 Frame limit | implemented | Existing `Video.FrameLimit` default 120; `MaxFPS` read as alias only when `FrameLimit` is absent. Opt-in local `[Options] FrameSkip=yes` (default no) skips a render in `Main_Loop` when the previous frame ran over its budget; never two renders in a row, and input, `Logic.AI` and the rest of the simulation always run. |
| P004 Processor use and scrolling | partial | Frame limiter plus opt-in local `[Options]` keys (default no): `LimitCpuUsage` sleeps 1 ms per idle pass of the `Sync_Delay` loop; `ScrollFix` runs the edge scroll at most every 5 ms (50 ms with `LowCpuUsageScroll`), and with both the scroll step is `(_rate[rate]+8)*3`, capped at 500. `Sync_Delay` is the only idle delay loop in this port (menus already block in `Frame_Limiter`), so the other dialog loops of `limit_cpu_usage.asm` have no separate switch. |
| P005 Trigger index crash | implemented | Both trigger loops exit on a negative index; destructor correction unchanged. |
| P006 Network encryption | not applicable | Intentionally excluded in the report: existing CnCNet clients do not need encryption. Historical note preserved. |
| P007 spawn.ini options | partial | `[General] TechcenterBugFix=yes` is canonical, with `[General] UseLiveBuildingPrerequisites` kept as an alias (canonical precedence); rules/maps only, default off. `[Settings] SouthAdvantageFix=yes` in live `spawn.ini` or the replay spawner sets `RangeInEveryDirection` only when the key is present and is cleared or restored outside the match; `[Settings] TechCenterBugFix` is an accepted permanent gap: ra-patches only reads and saves it (`src/spawn.asm:1230`, `src/loading.asm`, `src/ext/savegame_support.asm`), its commented include `src/todo/main.asm:105` names a missing `src/tech_center_bug_fix.asm`, and no reference code uses the flag. The rules key is not saved in save games or replays. |
| P012 Greece, Spain, Turkey | implemented | Opt-in `[MultiplayerDefaults] ExtendedCountries=yes`; default lists the original countries. |
| P013 Aftermath notice | implemented | Opt-in `[MultiplayerDefaults] ShowAftermathStatus=yes`; host LAN lobby only, not the join dialog. |
| P025 Diagnostic log | implemented | Local `[Options] DiagnosticLog=yes` in `redalert.ini` (default no); writes startup stages, scenario basename and Windows crash offset/module basename to `RA_DIAG.LOG` in the user folder. |
| P026 Private addresses | implemented | Opt-in live `spawn.ini` `[Settings] RemovePlayerAddresses=yes` (default no) rewrites only `Ip=` values in `[OtherN]` to `0.0.0.0` through a verified temporary file; never for replays, lobby or shared settings; the in-memory values keep addresses for the match. |
| P078 Spawner options in missions | implemented | Opt-in `[General] NoScreenShake`, `BuildOffAlly`, `SuperTeslaFix`; fallback in solo missions only, other games use `spawn.ini`. |
| P080 `[MultiplayerDefaults]` | partial | Adds AI player count, AI difficulty, tech level, unit count and `ShowAftermathStatus`; sentinel defaults keep classic behaviour; AI count clamped for a human slot; `AIDifficulty` changes only the initial slider of a fresh local skirmish and the LAN lobby still spawns with fixed `AIDifficulty=2`. |

## Missions, menus and command line ([ports-missions.md](ports-missions.md))

| Item | Status | Key / limitations |
| --- | --- | --- |
| P008 Custom missions menu | implemented | Opt-in local `[Options] ExtendedMissionMenu=yes`; lists `CMU01EA.INI` to `CMU999EA.INI`; default menus unchanged. |
| P009 Mission names | implemented | Extended mission menu omits the `Allies:`/`Soviet:` prefix; original menus keep it. |
| P010 Command line | implemented | `-SKIRMISH`, `-LAN` (when networking is built in), `-ANTMISSIONS` (when Counterstrike is installed); each applies once and is listed in `-?`. |
| P014 Error titles | implemented | Two startup message boxes now titled `Red Alert`. |
| P042 New missions menu | implemented | Same opt-in `ExtendedMissionMenu=yes`; tabs `Counterstrike`, `Aftermath`, `Custom`, `Bonus`; tab captions are English-only. |
| P051 Start a mission directly | implemented | `-MISSION FILE` with `-EASY`/`-MEDIUM`/`-NORMAL`/`-HARD` or a bare scenario file; `CMU*` missions skip the CD and digest check. |

## Replays ([ports-replay.md](ports-replay.md))

| Item | Status | Key / limitations |
| --- | --- | --- |
| P015 Native replays | partial | Existing recording and crash recovery (`replay.bin` zip, last complete frame); chat is not recorded. |
| P016 Replay controls | existing | Space pause, 0.25x-8x speed, 15 s jumps, Home/End, 30 s snapshots; rewind limited to the 40 stored snapshots. |
| P017 Spectator view in replays | existing | Statistics panel (`T` or stats button) during playback; playback only. |
| P020 World state export | implemented | `F5` during a replay with control bar writes `world-<stamp>.txt` in the user folder (64 KB cap); no export in attract mode. |
| P022 Lost players in replays | partial | Opt-in local `[Options] ReplayDepartures=yes` labels players named by recorded `REMOVE_PLAYER` events in the statistics panel and `F5` export; labels only, not stored in the simulation, and playback is not held on the loss frame. |
| P023 Hook check | not applicable | Developer tool for patched addresses of the original `ra95.dat`; this source tree has no such binary to compare. |

## Observer and spectator ([ports-observer.md](ports-observer.md))

| Item | Status | Key / limitations |
| --- | --- | --- |
| P018 New statistics panel | implemented (opt-in per-type view) | Spectator statistics show destroyed buildings per player and owned/killed counts per category (Vehicle/Infantry/Building/Aircraft). The local opt-in `[Options] SpectatorTypes=yes` adds a paged per-unit-type alive/killed breakdown for each player, reusing the existing statistics counters for spectators only; defaults unchanged, no save or network change. |
| P021 Spectator cards | implemented | Opt-in local `[Options] SpectatorCards=yes`; per-player cards, pages every 5 s, production/buttons hidden in this mode. |
| P024 Spectator house | deferred | Spectators still use existing multiplayer houses with `IsSpectator=yes`. No separate spectator country was added. |

## Economy, saving, INI and theaters ([ports-extras.md](ports-extras.md))

| Item | Status | Key / limitations |
| --- | --- | --- |
| P019 Oil Pump income | implemented | Opt-in `[General] OilPumps=yes`; `$50` per 75 frames default, `$1000` capture bonus; `spawn.ini` `EnableOilPumps` is not read. |
| P027 Autosave | partial | Local `[Options] AutoSave=yes`, `AutoSaveInterval` default 30 s, slots 998-900, normal save format. Opt-in local `[Options] AutoSaveMemory=no`: autosaves capture the identical byte stream in a bounded 16 MiB memory buffer and write atomically; overflow falls back to the normal path and a failed write leaves the existing file untouched. Manual saves and defaults unchanged. |
| P031 Right-click scrolling | partial | Default classic right click unchanged. Opt-in local `[Options] ScrollMethod` (default -1): `0` coasts from the press point, `1`/`2` drag with/opposite the pointer, paced by `ScrollRate`; local `[Options] RightDragScroll=yes` pointer-following drag and `RightDragCoast=yes` 3/4-per-frame coast remain when `ScrollMethod` is off (0..2 bypasses them). Exact YR feel and drag/coast stop conditions are manually tested only. |
| P035 Income from buildings | implemented | Opt-in per building type `ProvidesCredits=yes` with `ProduceCashAmount`/`Delay`/`Startup`; default off for all types. |
| P050 Long settings lines | implemented | `INIClass` line length 256 to 1024; callers' own smaller buffers still truncate safely. |
| P079 Custom1-Custom4 theaters | implemented | New theaters added after `CAVE`; existing theater enum values unchanged. |

## Controls ([ports-controls.md](ports-controls.md))

| Item | Status | Key / limitations |
| --- | --- | --- |
| P028 Deploy key | existing | Merged in 984e158; deploys all selected units that can deploy. |
| P029 Placement key | implemented | Local `ExtendedControls=yes` plus unbound `[SDLHotkeys] KeyPlaceBuilding`; blocked for spectators/replay viewers. |
| P030 Beacons | existing | Merged in 3d04d77; beacon placement/cancel paths present. |
| P049 Home key | implemented | Local `ExtendedControls=yes`; also finds mod construction yards and actual deployable types (MCV, Mine Layer, Chrono Tank, MAD Tank). |
| P081 Up key in lists | implemented | Local `ExtendedControls=yes`; Up on the first line wraps to the last. |
| P086 Same-type selection key | existing | Merged in 984e158. |
| P087 Repeat last building | implemented | Local `ExtendedControls=yes` plus unbound `KeyRepeatBuilding`; tracked per scenario, ignored if the type left the sidebar. |
| P088 Sidebar wheel scrolling | implemented | Local `ExtendedControls=yes`; wheel scrolls only the column under the mouse. |
| P089 Repair/Sell cancel placement | implemented | Local `ExtendedControls=yes`; buttons and hotkeys cancel pending placement. |
| P090 Sell mode for walls only | implemented | Opt-in rules `ControlsSellWallsWithoutBuildings`; sell mode available with owned walls and no buildings. |
| P100 Deploy several units | implemented | Opt-in rules `ControlsDeployMultiple`; Alt forces a move; only units whose `Deploy_Action()` returns `ACTION_SELF`. |
| P101 Shift+click transport | implemented | Opt-in rules `ControlsShiftClickTransportSelect`. |
| P102 Ctrl on own transports/docks | implemented | Opt-in rules `ControlsCtrlForceOwnTransports`; keeps force attack/guard instead of enter. |
| P103 Shift+drag adds selection | implemented | Local `ExtendedControls=yes`. |
| P104 Harvester area guard | implemented | Opt-in rules `ControlsHarvesterAreaGuard`. |
| P105 Select while placing | implemented | Local `ExtendedControls=yes`; selection keeps placement active. |
| P106 Repair/Sell/superweapon cancel | implemented | Local `ExtendedControls=yes`; the modes cancel each other. |
| P107 Home/End/PgUp/PgDn in lists | implemented | Local `ExtendedControls=yes`. |
| P108 Screenshot key | existing | Merged in 0af3b1c; hotkey and screenshot handler present. |

## Visual, sidebar and sound ([ports-visual.md](ports-visual.md))

| Item | Status | Key / limitations |
| --- | --- | --- |
| P032 Health bar on hover | implemented | Local `ShowHealthBarOnHover` (or `ExtendedDisplay`); discovered, non-cloaked objects under the mouse only. |
| P033 Sidebar icon order | implemented | Rules `SortCameoOrders` plus per-type `CameoOrder`; default off; unset types use type/ID order. |
| P034 Full sidebar check | implemented | Local `FullSidebarCheck` (or `ExtendedDisplay`); removes an icon when any prerequisite is lost. |
| P043 Tesla bolt | implemented | Rules `FixTeslaBolt` (default off); needs to be synced because the classic path consumes random picks. |
| P046 `ScalePowerBar` | implemented | Local display option; linear 0..4000 power scale. |
| P047 Power marks | implemented | Local display option; allied and spied-house output marks. |
| P048 Missing icon | implemented | Local display option; `NOICON.SHP` fallback, then blank strip art. |
| P082 Targeting lines | implemented | Local `ShowTargetingLines`; not clipped at the view edge. |
| P083 Health and ammo numbers | implemented | Local `ShowHealthAndAmmoNumbers`. |
| P084 Extra colors | partial | `[Options] ExtraMapColors=yes` replaces the White and Bright Green ramps with True Gray and Dirty Green locally; numeric `TrueGrayHouse`/`DirtyGreenHouse` give those remaps to a chosen local house ID; the LAN lobby network layer carries separate per-slot `TrueGrayHouse`/`DirtyGreenHouse` assignments under a negotiated extension bit; the host writes the chosen house IDs to spawn.ini, and the spawner, replay playback and local remap runtime consume them (invalid or missing keys keep local options/off). These are not two additional independent colors: an audit found that color numbers, `PCOLOR_COUNT`, remap fields, lobby player messages and replay player blocks all assume the existing eight-color numbering and 16-player wire format, so 18 simultaneous colors were not implemented to preserve compatibility. |
| P085 Alternative weapon sounds | implemented | Rules `AlternativeRifleSound` and `UseGrenadeThrowingSound` (default false). |
| P091 Sound fades from view centre | implemented | Local `SoundDistanceFromCenter` (or `ExtendedDisplay`); off keeps the top-left origin. |
| P092 One crush sound | implemented | Local `SingleCrushSound` (or `ExtendedDisplay`); off keeps one sound per crushed infantry. |
| P093 Radar animation speed | implemented | Local `RadarFixes` (from radar-fixes `196b15f`, or `ExtendedDisplay`); off keeps per-update animation. |
| P094 Radar shutdown animation | implemented | Local `RadarFixes`; off keeps the original shutdown/jamming path. |

## Computer player ([ports-ai.md](ports-ai.md))

| Item | Status | Key / limitations |
| --- | --- | --- |
| P038 Computer repairs in missions | implemented | Opt-in `[General] RepairConstructedBuildingsInSingleplayer`; marks computer-placed buildings for repair in missions and links the producing construction yard so its construction animation plays. |
| P039 Computer production in missions | partial | `FixAIProductionIQ` plus `SingleplayerAIObeyPrerequisites`; scripted plan is authoritative and expert strategy cannot sell mission buildings in solo; full expert production wish list not rewritten. |
| P052 `UseNewBuildingAI` | partial | Adds service depot, missile silo, Iron Curtain and Chronosphere choices with threat urgency for repair depot; extends the ratio planner rather than replacing it. |
| P053 `ForceSingleTileClearing` | implemented | Moves friendly foot units from the 8 neighbours of one-cell buildings; no spacing against other buildings. |
| P054 `PowerExcess`, `PowerEmergencyMinimum` | implemented | Used when above 0; both 0 keeps the old `Power < Drain - 400` test. |
| P055 `SingleplayerAIObeyPrerequisites` | implemented | Solo computer `Can_Build()` follows ownership, prerequisites and tech level. |
| P056 `GuardAreaLoadTransportsInSingleplayer` | implemented | APC/phase transport loading enabled in solo missions. |
| P057 Aircraft choice | implemented | `UseAircraftChoice`; any allowed armed combat aircraft within airstrip/helipad capacity. |
| P070 Iron Curtain and Chronosphere | implemented | `UseSuperweapons`; simple heuristic targeting, not the mouse targeting path. |
| P071 Helicarriers | partial | `HelicarriersFindTargets`; only the existing juicy-target helper (field units, not buildings). |
| P072 Medics and Mechanics | implemented | `BuildMedicsAndMechanics`; low weight while fewer than two owned, barracks prerequisites still apply. |
| P073 AI reserves | implemented | `BuildingReserve`, `UnitReserve`, `AircraftReserve` or `UseAIReserves`. |
| P074 `RepairConstructedBuildingsInSingleplayer` | implemented | Shares the P038 `RepairConstructedBuildingsInSingleplayer` implementation, including the construction yard animation. |
| P120 AI sells by IQ | implemented | `AISellUsesIQ` uses house IQ instead of tech level. |
| P121 Retry blocked placement | implemented | `RetryBlockedBuildingPlacement` tries `Find_Build_Location()` before abandoning a planned node. |

## Map and triggers ([ports-map.md](ports-map.md))

| Item | Status | Key / limitations |
| --- | --- | --- |
| P011 Buildings in teams | implemented | Team entries may name buildings; placed at team origin on creation/reinforcement, not mobile members. |
| P036 New trigger actions | implemented | Actions 37-45: clear smudges, disable/enable triggers, credits, sidebar items. Actions 46-49 unused. |
| P037 Chronoshift by script | implemented | `ChronoReinforceTanks`/`AllowAllNonInfantryToChrono` and actions 65/66; infantry not chronoshifted, aircraft repositioned. |
| P044 Tutorial text per map | implemented | `[Tutorial]` entries 0-224 override `TUTORIAL.INI`; old 128-byte limit removed. |
| P058 Map trigger actions | partial | Actions 40 and 50-67; opt-in `[General]`/`[Basic]` `ResizePlayableMap=yes` enables reserved action 46 as a port of YR resize-player-view semantics (rect validated atomically, camera clamped; runtime resize state survives save/load through an optional block written only when active (old/classic saves unchanged); see [classic-ports-limitations.md](classic-ports-limitations.md)); with `SecondaryColor=yes` action 53 sets a separate runtime text color (sidebar only, not saved); in normal single-player, local `[Options] TriggerPersistence=yes` (or `-TRIGGERPERSISTENCE`) saves disabled-trigger state in a `<save>.TGD` sidecar (full name plus `.TGD`, e.g. `SAVEGAME.001.TGD`) bound to the save bytes; default off. |
| P059 Reinforce at waypoint | implemented | `ReinforceAtWaypoint` map/[General] option and action 69. |
| P060 Colored messages | implemented | Action 68 with a `PCOLOR_*` value; existing action 11 stays green. |
| P076 Transport triggers | implemented | Boarding a transport springs its `Entered by...` event. |
| P099 Several base plans | implemented | `[Base]` unchanged plus `[Base1]`-`[Base8]`; only the primary `[Base]` is serialized in vanilla saves. |

## World, units and terrain ([ports-world.md](ports-world.md))

| Item | Status | Key / limitations |
| --- | --- | --- |
| P040 Terrain tile 255 | implemented | Opt-in `FixTemplateTile255`; tile 255 (`ARRO0003`) treated as a real template. |
| P041 Deleted unit check | implemented | Always-on crash fix: exact upstream `IsActive` guards before the guard-mode scatter-off-building test in `InfantryClass::Movement_AI` and `UnitClass::AI` (commit `8f729f293f3f2d773e2f8492a8ce255ca0b9ff79`). |
| P061 Building size check | implemented | Always on crash fix; inverted null-list test and height `min`/`max`. |
| P075 Country bonuses in missions | implemented | Opt-in `FixCountryBonusesInMissions`; superweapon availability unchanged. |
| P077 Short game | implemented | Opt-in `FixShortGameAnyDeployable`; MCV, Mine Layer, Chrono Tank or MAD Tank keep a house alive. |
| P095 Transport sold ejects passengers | implemented | Opt-in `FixSellTransportCargo`; free adjacent cell or the passenger is deleted with the vehicle. |
| P096 Burning trees damaged by other weapons | implemented | Opt-in `BurningTreeDamage`. |
| P097 Carryover includes stored ore | implemented | Opt-in `FixCampaignOreCarryover`; uses `Available_Money()` (cash plus stored ore). |
| P098 New aircraft free helipad | implemented | Opt-in `[General] UseFreeHelipad=yes`; a new non-fixed-wing aircraft from an occupied helipad first uses another free own helipad, else the classic map-edge fly-in; fixed-wing aircraft and random calls are unchanged. |
| P114 Landed heli passengers survive | implemented | Opt-in `FixLandedHeliCargoEject`; no free cell still dies with the aircraft; flying aircraft unchanged. |
| P115 Scatter first free cell | implemented | Opt-in `FixScatterFirstCell`. |
| P116 Burning tree disappears on destruction | implemented | Opt-in `InstantBurningTreeRemoval` when safe. |
| P117 All infantry in revealed cell | implemented | Opt-in `FixRevealAllInCell`. |
| P118 Repair resumes with money | implemented | Opt-in `FixRepairResume`; interacts with the P119 message option. |
| P119 Repair no-money message | implemented | Opt-in `FixRepairNoMoneyMessage`; `VOX_NO_CASH` once per failed repair cycle. |
| P122 Sold vehicles count as destroyed | implemented | Opt-in `FixSoldCountsAsDestroyed`; records the kill when a unit is sold. |

## Combat and targeting ([ports-combat.md](ports-combat.md))

| Item | Status | Key / limitations |
| --- | --- | --- |
| P045 `FixWideAreaDamage` | implemented | Rules opt-in; linear falloff from full damage at the centre to zero at the radius. |
| P062 Range in every direction | implemented | `RangeInEveryDirection`; `In_Range` overloads measure from `Center_Coord()`. |
| P063 Zero-damage warheads | implemented | `ZeroDamageWarheads`; blocks selection and firing against immune armour. |
| P064 Ships target ships | implemented | `ShipsTargetShips`; cruisers and missile submarines acquire enemy ships. |
| P065 `AtomRadius` | implemented | Non-zero overrides SP and MP radius, clamped 1..20; 0 keeps vanilla 4/3. |
| P066 SP nuke damage/white flash in MP | implemented | `UseSinglePlayerAtomDamage` and `UseAtomWhiteScreenEffectInMP`; single player unchanged. |
| P067 Several time quakes | implemented | `MultipleTimeQuakes` queues up to 16 centres; replay seeking restores only one quake centre. |
| P068 Long-range scatter | partial | Opt-in deterministic distance tuning (`LongRangeScatterDivisor`, `LongRangeScatterMinimum`); prototype reference, capped by scatter values. |
| P069 `SeekerGuard` | implemented | Fixed-wing aircraft and helicopters reacquire while ammo remains; empty, unarmed, camera or team aircraft return to base; no ammo/rate-of-fire change. |
| P109 Most dangerous target | implemented | `BestTargetScore` updates the best score in the area scan branches. |
| P110 Target scan from unit | implemented | Shared `RangeInEveryDirection`; area scan origin is `Center_Coord()`. |
| P111 Range in every direction (overlap) | implemented | Same shared option as P062 and P110. |
| P112 Real diagonal distance | implemented | `RealDiagonalDistance`; deterministic integer square root, affects every `Distance()` caller while enabled. |
| P113 Normal reload after moving | implemented | `NormalReloadAfterMoving`; no quarter reload for stopped no-fire-while-moving units. |

## Grouped unfinished work and notes outside the table

The grouped notes from the original comparison are context rather than numbered rows. They are listed here so nothing is implied as done: items that overlap a row above (for example `ChronoReinforceTanks`, `NoBuildingCrew`, `BuildingsGetInstantlyCaptured`, the multiplayer nuke damage and white flash, Greece/Spain/Turkey as countries and the alternative rifle/grenade sounds) are covered only as described in that row. The rest is not implemented and not all of it is planned:

- **Unfinished in ra-patches:** custom campaigns with `NextMissionInCampaign` and `MapSelectA`-`MapSelectC`; new object types from the rules; extra map options and `SecondaryColorScheme`; more multiplayer defaults and filtering the map list by expansion; interface items such as sidebar icons in the player's color, no modem menu and a CnCNet Internet button; unconfirmed bugs such as green shadows on cloaked units and music changing after switching windows. Settings read but unused in ra-patches: `RandomStartingSong`, `ForceAMUnitsInMissions`, `DebugLogging`, `TechCenterBugFix`; the frame rate counter exists only in debug builds.
- **Older 3.03p patch:** three patches switched off there (skirmish ship building, `AI.INI` computer settings, paradrop with other units); unconfirmed items (music after several saves, sidebar showing several units in progress, selling a service depot vehicle only after repair, the Tech Center bug).
- **lovalmidas' ra303s patches:** the modding ideas (new types, custom units, weapons and buildings, computer build weights) and the unconfirmed crash/unit/screen fixes are outside the table and not implemented, apart from the rows listed above.
- **Nyerguds' Tiberian Dawn commits:** the unconfirmed controls, sound, aircraft, building and mission changes from the original comparison are outside the table and not verified or implemented here.

## Regression evidence and untested areas

The achieved evidence comes from intermediate integration builds, not from a final verification of every option:

- Build: MSVC x64 Debug `vanillara` only. No other configuration or platform was built, including the `common/` changes for Tiberian Dawn.
- Classic skirmish against origin/vanilla `6991aa6`: matched for 1200 common frames. The skirmish quick-save round trip also passed between this baseline and the integration build.
- Local UI options: 688 frames compared with vanilla.
- 35 enabled settings: 1932 frames in two same-build runs.
- Quicksave compatibility: a vanilla quicksave was loaded and resaved on the integrated version, then reloaded and resaved in vanilla.
- Autosave: protected slot 998 and reused slot 997.
- Direct startup with `CMU01EA.INI` and `CMU999EA.INI`.
- Offline synthetic spawn redaction: on, off and temporary-file collision cases passed.
- P002 focused `test_chatfilter` cases passed (disabled, enabled, nonlisted, near matches, unmuted, blocked sender); x64 Debug build and the 432-frame port replay comparison passed.

- Command-line replay playback with `ReplayDepartures=yes` and F5 export produced a world-state file. This did not exercise a live disconnect.

Not all options or paths were exercised. Untested here: gameplay effects and toggles of rules/map options not covered by the enabled-settings runs, `SouthAdvantageFix` sync and replay use, the `RA_DIAG.LOG` write path, mission AI repair and construction animation, free-helipad placement, the P041 crash path, spectator statistics and cards, replay controls/seeking and departure labels, mission menus and command-line switches apart from the direct custom-mission startup, network/LAN menus and lobby behaviour including P080 difficulty, and P012/P013 country and Aftermath UI. Multiplayer play is not guaranteed.

## Known save, replay and sync limitations

- New options live in `RulesClass` nested option structs that are not serialized; `RulesClass::Reset()` restores defaults after loading a save or changing maps. No save, replay or network class size was changed by these ports.
- Synced rules and map options (`[General]`, map `[Basic]`, `Controls*`, `FixTeslaBolt`, `OilPumps`, `ProvidesCredits`, `ExtendedCountries`, `ShowAftermathStatus`) must be the same for all players and replays; local `redalert.ini` options (`ExtendedDisplay`, `SpectatorCards`, `ExtendedMissionMenu`, `ExtendedControls`, `AutoSave`, `AutoSaveMemory`, `RightDragScroll`, `RightDragCoast`, `FrameSkip`, `LimitCpuUsage`, `ScrollFix`, `LowCpuUsageScroll`, `DiagnosticLog`, `ReplayDepartures`, `ReplayChat`, `TriggerPersistence`) are per computer and not synced; they only change rendering, CPU sleeps, scroll rate or local input, never simulation state.
- P067 `MultipleTimeQuakes`: the replay bar stores one quake centre, so seeking in a replay does not restore every queued centre; normal play and network sync are unaffected.
- P015/P016/P020/P022: public replay chat is opt-in (`ReplayChat=yes`) and allies/private chat is never recorded; rewind is limited to 40 snapshots; world state export is playback-only and unavailable in attract mode; P022 departure labels come only from recorded `REMOVE_PLAYER` events and do not change the simulation or hold playback.
- P036/P058/P099: disabled-trigger state is runtime-only and cleared on scenario reset unless the local opt-in `TriggerPersistence=yes` (normal single-player only) stores it in a `.TGD` sidecar bound to the save bytes; no replay, network or multiplayer persistence; extra base plans `Base1`-`Base8` are map-loaded and an old save keeps only the primary `[Base]` plan.
- P027 autosaves use slots 998 down to 900 in the user folder and the normal save format; quick save 999 and user slots are not overwritten. With local `AutoSaveMemory=yes` (default no) autosaves alone use the memory-first atomic write path; manual saves, replays and network games are unaffected.
- P035 building income is stored in `RulesClass` and cleared by `RulesClass::Reset()`.
- P080: defaults keep the original menus and lobby behaviour, with LAN difficulty still fixed at 2.


## Live building prerequisites

`TechcenterBugFix=yes` in the `[General]` section of the rules is the canonical P007
spelling; `UseLiveBuildingPrerequisites=yes` is kept as an alias, and the canonical key
wins if both are present. Either makes `HouseClass::Can_Build` derive its prerequisite
mask for the current call from the house's active owned buildings that are placed (not
in limbo), alive and not being sold.
It does not alter the sticky `BScan`/`ActiveBScan` fields. Losing, selling, capturing or
reacquiring a building therefore updates build availability immediately, and the sidebar
recalculates and rechecks `Can_Build` when a building is added or removed. Duplicate
buildings still count only once in the prerequisite mask. The default is off, so classic
games, save games, replays and network games keep the original behaviour unless every
player enables the option. The rules key itself is not stored in save games or replay
streams; changing it during a saved game may not reproduce the original build list.

Map resize example: action 46 with packed decimal `Data.Value`; `46,0,0,505939978` resizes the playable view to x=10, y=8, width=40, height=30.

Debug test hook (debug builds only, compiled out of release builds): after `Start_Scenario` initialization, environment variable `P058_RESIZE_TEST=<packed value>` calls the shared action 46 production function (`TAction_Map_Resize_Player_View`) with the opt-in resize rule enabled and asserts that each requested resize changes `MapCellX/Y/Width/Height` from the bounds before that step; `P058_RESIZE_LOG=<path>` appends a PASS/FAIL line with before/after bounds. It runs only in offline single-player or skirmish (`GAME_NORMAL`, `GAME_SKIRMISH`), never in network sessions, and skips trigger parsing and trigger dispatch. Drive it with the existing replay comparison tool by comparing the debug build with itself and setting both variables for both runs. Use a centered resize that leaves bases intact, for example packed `808462376` (x=40, y=40, 48x48 on the 128x128 map).

Timed-trigger regression helper: `tools/p058-resize-regression.py` generates isolated
`ResizePlayableMap=yes` on/off fixtures with the exact `[Trigs]` `sml`/`big` lines, runs
candidate self comparisons with `tools/compare-port-replays.py`, and asserts per-frame CRC
divergence beginning at or after frame 90 and before frame 270, with common frames covering
pre-90 and post-270 gameplay; commands, evidence and limits are in
[p058-resize-regression.md](p058-resize-regression.md).

Verified debug evidence (recording runs, not playback): `P058_RESIZE_TEST=505939978` alone resized 32,32 64x64 to 10,8 40x30 and the run timed out without a replay (`RECORD.BIN has no replay.bin entry`, exit 1, `build/diag58_run1.log`); this is not a proven crash. `P058_RESIZE_TEST=505939978,1077944352` shrinks to 10,8 40x30 and immediately expands back to 32,32 64x64, both steps logged PASS (`build/diag58_expand.log`), and the two recordings produced 432 identical simulation CRCs (`build/diag58_run2.log`). The centered `808462376` run also passed: 32,32 64x64 to 40,40 48x48 (`build/finalcenter.log`) with 432 identical CRCs (`build/finalcenterrun.log`). Off-center `977019938` (34,36 60x58) passed again in attempt 22 with 432 identical CRCs; the shrink to 10,8 40x30 triggers skirmish elimination during `Logic.AI`, not a proven crash. See [p058-resize-regression.md](p058-resize-regression.md).
