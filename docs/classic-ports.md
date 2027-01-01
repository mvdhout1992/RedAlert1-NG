# Classic ports checklist (P001-P122)

Status of the 122 comparison rows in `build/review-ports.md`, based on the per-area notes in `docs/ports-*.md` plus targeted source checks. The review list reflects the original CnCNet comparison, not a current audit; its historical notes are kept as context. One row per ID (P001-P122). These worktrees were checked by source review (`git diff --check`), not built or played; manual checks are listed in the per-area documents.

## How to read the status

| Status | Meaning |
| --- | --- |
| implemented | Ported in this tree. Most gameplay ports are opt-in and off by default; the key column names the switch. |
| partial | Ported with a documented gap, or only part of the original multi-part item. |
| existing | Already present in RedAlert1-NG before this port work (including rows marked merged in the review list). |
| deferred | Not implemented, or left out pending a decision. Includes rows marked provisional. |
| not applicable | Intentionally excluded in the report, or assessed as not applicable to this source tree. |

## Quick configuration

Classic defaults need no changes: every new gameplay, rules and display option defaults to off, `no`, `0` or a sentinel that keeps the old behaviour, and the old menus, triggers, AI, timing and random calls are unchanged with no keys set.

| Where | Synced? | Keys summarised here |
| --- | --- | --- |
| `rules.ini` or map `[General]` (and map `[Basic]` for map options) | Synced: every player and replay must use the same rules/map | AI options ([ports-ai.md](ports-ai.md)), combat options ([ports-combat.md](ports-combat.md)), map options and trigger actions ([ports-map.md](ports-map.md)), `Controls*` rules ([ports-controls.md](ports-controls.md)), `SortCameoOrders`/`CameoOrder`/`AlternativeRifleSound`/`UseGrenadeThrowingSound`/`FixTeslaBolt` ([ports-visual.md](ports-visual.md)), world fixes ([ports-world.md](ports-world.md)), `OilPumps`/`ProvidesCredits` ([ports-extras.md](ports-extras.md)), `[MultiplayerDefaults]` additions ([ports-network.md](ports-network.md)) |
| `redalert.ini` `[Options]` | Local to that computer, not synced | `ExtendedMissionMenu`, `SpectatorCards`, `ExtendedControls` and the `[SDLHotkeys]` keys `KeyPlaceBuilding`/`KeyRepeatBuilding`, `ExtendedDisplay` and the individual display options, `AutoSave`/`AutoSaveInterval`, `RightDragScroll` |
| `[Expansions]` in `redalert.ini` | Local | `CounterstrikeEnabled`/`AftermathEnabled` (existing, default on; the expansion files are still required) |

Rules options live in `RulesClass` nested option structs, are read with the current value as fallback so layered rules and map rules override only the keys they name, and are restored by `RulesClass::Reset()`. `RulesClass` is not serialized in savegames; no save, replay or network class size was changed by these ports.

## Network, lobby and spawner ([ports-network.md](ports-network.md))

| Item | Status | Key / limitations |
| --- | --- | --- |
| P001 Expansion switches | existing | `CounterstrikeEnabled`/`AftermathEnabled` (default on) combined with `EXPAND.MIX`/`EXPAND2.MIX` presence. |
| P002 Ignored players | existing | `Ignored=Yes` mutes every message; the short-phrase allowlist belongs to the separate `Diff` chat-mute option. |
| P003 Frame limit | existing | `Video.FrameLimit` default 120; `MaxFPS` read as alias only when `FrameLimit` is absent; no frameskip/behind behaviour, only blocking. |
| P004 Processor use and scrolling | partial | Frame limiter only; `LimitCpuUsage`, `ScrollFix` and `LowCpuUsageScroll` not added. |
| P005 Trigger index crash | implemented | Both trigger loops exit on a negative index; destructor correction unchanged. |
| P006 Network encryption | not applicable | Intentionally excluded in the report: existing CnCNet clients do not need encryption. Historical note preserved. |
| P007 spawn.ini options | deferred (provisional) | Provisional; follow-up in progress. Current tree: `TechCenterBugFix`/`SouthAdvantageFix` not read. |
| P012 Greece, Spain, Turkey | implemented | Opt-in `[MultiplayerDefaults] ExtendedCountries=yes`; default lists the original countries; not verified in a running game. |
| P013 Aftermath notice | implemented | Opt-in `[MultiplayerDefaults] ShowAftermathStatus=yes`; host LAN lobby only, not the join dialog. |
| P025 Diagnostic log | deferred (provisional) | Provisional; follow-up in progress. Current tree: `RA_DIAG.LOG` not added. |
| P026 Private addresses | deferred (provisional) | Provisional; follow-up in progress. Current tree: not implemented; shared settings mask `Ip` as `0.0.0.0`, the user's `spawn.ini` is not rewritten. |
| P078 Spawner options in missions | implemented | Opt-in `[General] NoScreenShake`, `BuildOffAlly`, `SuperTeslaFix`; fallback in solo missions only, other games use `spawn.ini`. |
| P080 `[MultiplayerDefaults]` | implemented | Adds AI player count, AI difficulty, tech level, unit count and `ShowAftermathStatus`; sentinel defaults keep classic behaviour; AI count clamped for a human slot; not verified in a running game. |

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
| P015 Native replays | existing | Existing recording/crash recovery (`replay.bin` zip, last complete frame); chat is not recorded. |
| P016 Replay controls | existing | Space pause, 0.25x-8x speed, 15 s jumps, Home/End, 30 s snapshots; rewind limited to the 40 stored snapshots. |
| P017 Spectator view in replays | existing | Statistics panel (`T` or stats button) during playback; playback only. |
| P020 World state export | implemented | `F5` during a replay with control bar writes `world-<stamp>.txt` in the user folder (64 KB cap); no export in attract mode. |
| P022 Lost players in replays | deferred | Not changed: `REMOVE_PLAYER` is recorded but has no playback handler, so the house is not marked departed and playback does not hold on the loss frame. |
| P023 Hook check | not applicable | Developer tool for patched addresses of the original `ra95.dat`; this source tree has no such binary to compare. |

## Observer and spectator ([ports-observer.md](ports-observer.md))

| Item | Status | Key / limitations |
| --- | --- | --- |
| P018 New statistics panel | implemented | Spectator statistics show destroyed buildings per player and owned/killed counts per category. |
| P021 Spectator cards | implemented | Opt-in local `[Options] SpectatorCards=yes`; per-player cards, pages every 5 s, production/buttons hidden in this mode. |
| P024 Spectator house | deferred | Previous attempt reverted; needs an explicit synced opt-in before it can be implemented safely. |

## Economy, saving, INI and theaters ([ports-extras.md](ports-extras.md))

| Item | Status | Key / limitations |
| --- | --- | --- |
| P019 Oil Pump income | implemented | Opt-in `[General] OilPumps=yes`; `$50` per 75 frames default, `$1000` capture bonus; `spawn.ini` `EnableOilPumps` is not read. |
| P027 Autosave | partial | Local `[Options] AutoSave=yes`, `AutoSaveInterval` default 30 s, slots 998-900, normal save format; memory-first saving speed-up not done. |
| P031 Right-click scrolling | partial | Local `[Options] RightDragScroll=yes` pointer-following drag; coasting inertia and `ScrollMethod` 1/2 modes not ported. |
| P035 Income from buildings | implemented | Opt-in per building type `ProvidesCredits=yes` with `ProduceCashAmount`/`Delay`/`Startup`; default off for all types. |
| P050 Long settings lines | implemented | `INIClass` line length 256 to 1024; callers' own smaller buffers still truncate safely. |
| P079 Custom1-Custom4 theaters | implemented | New theaters added after `CAVE`; existing theater enum values unchanged. |

## Controls ([ports-controls.md](ports-controls.md))

| Item | Status | Key / limitations |
| --- | --- | --- |
| P028 Deploy key | existing | Merged 984e158 per review list; deploys all selected units that can deploy. |
| P029 Placement key | implemented | Local `ExtendedControls=yes` plus unbound `[SDLHotkeys] KeyPlaceBuilding`; blocked for spectators/replay viewers. |
| P030 Beacons | existing | Merged 3d04d77 per review list; beacon placement/cancel paths present. |
| P049 Home key | implemented | Local `ExtendedControls=yes`; also finds mod construction yards and actual deployable types (MCV, Mine Layer, Chrono Tank, MAD Tank). |
| P081 Up key in lists | implemented | Local `ExtendedControls=yes`; Up on the first line wraps to the last. |
| P086 Same-type selection key | existing | Merged 984e158 per review list. |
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
| P108 Screenshot key | existing | Merged 0af3b1c per review list; hotkey and screenshot handler present. |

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
| P084 Extra colors | deferred | True Gray and Dirty Green not implemented. |
| P085 Alternative weapon sounds | implemented | Rules `AlternativeRifleSound` and `UseGrenadeThrowingSound` (default false). |
| P091 Sound fades from view centre | implemented | Local `SoundDistanceFromCenter` (or `ExtendedDisplay`); off keeps the top-left origin. |
| P092 One crush sound | implemented | Local `SingleCrushSound` (or `ExtendedDisplay`); off keeps one sound per crushed infantry. |
| P093 Radar animation speed | implemented | Local `RadarFixes` (from radar-fixes `196b15f`, or `ExtendedDisplay`); off keeps per-update animation. |
| P094 Radar shutdown animation | implemented | Local `RadarFixes`; off keeps the original shutdown/jamming path. |

## Computer player ([ports-ai.md](ports-ai.md))

| Item | Status | Key / limitations |
| --- | --- | --- |
| P038 Computer repairs in missions | deferred (provisional) | Provisional; follow-up in progress. Current tree: `RepairConstructedBuildingsInSingleplayer` is partial; no construction yard repair animation. |
| P039 Computer production in missions | partial | `FixAIProductionIQ` plus `SingleplayerAIObeyPrerequisites`; expert-strategy decisions themselves not rewritten. |
| P052 `UseNewBuildingAI` | partial | Adds service depot, missile silo, Iron Curtain and Chronosphere choices; extends the ratio planner rather than replacing it. |
| P053 `ForceSingleTileClearing` | implemented | Moves friendly foot units from the 8 neighbours of one-cell buildings; no spacing against other buildings. |
| P054 `PowerExcess`, `PowerEmergencyMinimum` | implemented | Used when above 0; both 0 keeps the old `Power < Drain - 400` test. |
| P055 `SingleplayerAIObeyPrerequisites` | implemented | Solo computer `Can_Build()` follows ownership, prerequisites and tech level. |
| P056 `GuardAreaLoadTransportsInSingleplayer` | implemented | APC/phase transport loading enabled in solo missions. |
| P057 Aircraft choice | implemented | `UseAircraftChoice`; any allowed armed combat aircraft within airstrip/helipad capacity. |
| P070 Iron Curtain and Chronosphere | implemented | `UseSuperweapons`; simple heuristic targeting, not the mouse targeting path. |
| P071 Helicarriers | partial | `HelicarriersFindTargets`; only the existing juicy-target helper (field units, not buildings). |
| P072 Medics and Mechanics | implemented | `BuildMedicsAndMechanics`; low weight while fewer than two owned, barracks prerequisites still apply. |
| P073 AI reserves | implemented | `BuildingReserve`, `UnitReserve`, `AircraftReserve` or `UseAIReserves`. |
| P074 `RepairConstructedBuildingsInSingleplayer` | partial | Shares the P038 implementation; no construction yard animation. |
| P120 AI sells by IQ | implemented | `AISellUsesIQ` uses house IQ instead of tech level. |
| P121 Retry blocked placement | implemented | `RetryBlockedBuildingPlacement` tries `Find_Build_Location()` before abandoning a planned node. |

## Map and triggers ([ports-map.md](ports-map.md))

| Item | Status | Key / limitations |
| --- | --- | --- |
| P011 Buildings in teams | implemented | Team entries may name buildings; placed at team origin on creation/reinforcement, not mobile members. |
| P036 New trigger actions | implemented | Actions 37-45: clear smudges, disable/enable triggers, credits, sidebar items. Actions 46-49 unused. |
| P037 Chronoshift by script | implemented | `ChronoReinforceTanks`/`AllowAllNonInfantryToChrono` and actions 65/66; infantry not chronoshifted, aircraft repositioned. |
| P044 Tutorial text per map | implemented | `[Tutorial]` entries 0-224 override `TUTORIAL.INI`; old 128-byte limit removed. |
| P058 Map trigger actions | partial | Actions 40 and 50-67; map resize not implemented; secondary color maps to the single vanilla remap; disabled-trigger state is runtime-only. |
| P059 Reinforce at waypoint | implemented | `ReinforceAtWaypoint` map/[General] option and action 69. |
| P060 Colored messages | implemented | Action 68 with a `PCOLOR_*` value; existing action 11 stays green. |
| P076 Transport triggers | implemented | Boarding a transport springs its `Entered by...` event. |
| P099 Several base plans | implemented | `[Base]` unchanged plus `[Base1]`-`[Base8]`; only the primary `[Base]` is serialized in vanilla saves. |

## World, units and terrain ([ports-world.md](ports-world.md))

| Item | Status | Key / limitations |
| --- | --- | --- |
| P040 Terrain tile 255 | implemented | Opt-in `FixTemplateTile255`; tile 255 (`ARRO0003`) treated as a real template. |
| P041 Deleted unit check | deferred (provisional) | Provisional; follow-up in progress. Current tree: patch site not confidently identified, not implemented. |
| P061 Building size check | implemented | Always on crash fix; inverted null-list test and height `min`/`max`. |
| P075 Country bonuses in missions | implemented | Opt-in `FixCountryBonusesInMissions`; superweapon availability unchanged. |
| P077 Short game | implemented | Opt-in `FixShortGameAnyDeployable`; MCV, Mine Layer, Chrono Tank or MAD Tank keep a house alive. |
| P095 Transport sold ejects passengers | implemented | Opt-in `FixSellTransportCargo`; free adjacent cell or the passenger is deleted with the vehicle. |
| P096 Burning trees damaged by other weapons | implemented | Opt-in `BurningTreeDamage`. |
| P097 Carryover includes stored ore | implemented | Opt-in `FixCampaignOreCarryover`; uses `Available_Money()` (cash plus stored ore). |
| P098 New aircraft free helipad | deferred (provisional) | Provisional; follow-up in progress. Current tree: not implemented (needs a larger `aircraft.cpp` change). |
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
| P068 Long-range scatter | partial | Prototype: removes the 64-lepton dead zone, still capped by scatter values; no new INI tuning. |
| P069 `SeekerGuard` | partial | Fixed-wing aircraft keep seeking until out of ammo; helicopters return to base first; no ammo/rate-of-fire change. |
| P109 Most dangerous target | implemented | `BestTargetScore` updates the best score in the area scan branches. |
| P110 Target scan from unit | implemented | Shared `RangeInEveryDirection`; area scan origin is `Center_Coord()`. |
| P111 Range in every direction (overlap) | implemented | Same shared option as P062 and P110. |
| P112 Real diagonal distance | implemented | `RealDiagonalDistance`; deterministic integer square root, affects every `Distance()` caller while enabled. |
| P113 Normal reload after moving | implemented | `NormalReloadAfterMoving`; no quarter reload for stopped no-fire-while-moving units. |

## Grouped unfinished work and notes outside the table

The grouped notes in `build/review-ports.md` are report context rather than numbered rows. They are listed here so nothing is implied as done: items that overlap a row above (for example `ChronoReinforceTanks`, `NoBuildingCrew`, `BuildingsGetInstantlyCaptured`, the multiplayer nuke damage and white flash, Greece/Spain/Turkey as countries and the alternative rifle/grenade sounds) are covered only as described in that row. The rest is not implemented and not all of it is planned:

- **Unfinished in ra-patches:** custom campaigns with `NextMissionInCampaign` and `MapSelectA`-`MapSelectC`; new object types from the rules; extra map options and `SecondaryColorScheme`; more multiplayer defaults and filtering the map list by expansion; interface items such as sidebar icons in the player's color, no modem menu and a CnCNet Internet button; unconfirmed bugs such as green shadows on cloaked units and music changing after switching windows. Settings read but unused in ra-patches: `RandomStartingSong`, `ForceAMUnitsInMissions`, `DebugLogging`; the frame rate counter exists only in debug builds.
- **Older 3.03p patch:** three patches switched off there (skirmish ship building, `AI.INI` computer settings, paradrop with other units); unconfirmed items (music after several saves, sidebar showing several units in progress, selling a service depot vehicle only after repair, the Tech Center bug).
- **lovalmidas' ra303s patches:** the modding ideas (new types, custom units, weapons and buildings, computer build weights) and the unconfirmed crash/unit/screen fixes are outside the table and not implemented, apart from the rows listed above.
- **Nyerguds' Tiberian Dawn commits:** the unconfirmed controls, sound, aircraft, building and mission changes listed in the review are outside the table and not verified or implemented here.

## Known save, replay and sync limitations

- New options live in `RulesClass` nested option structs that are not serialized; `RulesClass::Reset()` restores defaults after loading a save or changing maps. No save, replay or network class size was changed by these ports.
- Synced rules and map options (`[General]`, map `[Basic]`, `Controls*`, `FixTeslaBolt`, `OilPumps`, `ProvidesCredits`, `ExtendedCountries`, `ShowAftermathStatus`) must be the same for all players and replays; local `redalert.ini` options (`ExtendedDisplay`, `SpectatorCards`, `ExtendedMissionMenu`, `ExtendedControls`, `AutoSave`, `RightDragScroll`) are per computer and not synced.
- P067 `MultipleTimeQuakes`: the replay bar stores one quake centre, so seeking in a replay does not restore every queued centre; normal play and network sync are unaffected.
- P015/P016/P020/P022: chat is not recorded; rewind is limited to 40 snapshots; world state export is playback-only and unavailable in attract mode; lost-player events are not handled on playback.
- P036/P058/P099: disabled-trigger state is runtime-only and cleared on scenario reset; extra base plans `Base1`-`Base8` are map-loaded and an old save keeps only the primary `[Base]` plan.
- P027 autosaves use slots 998 down to 900 in the user folder and the normal save format; quick save 999 and user slots are not overwritten.
- P035 building income is stored in `RulesClass` and cleared by `RulesClass::Reset()`.
- P012/P013/P080: not verified in a running game; defaults keep the original menus and lobby behaviour.
- Overall: these worktrees were not compiled or run locally; statuses come from source review and the manual verification steps in each per-area document.
