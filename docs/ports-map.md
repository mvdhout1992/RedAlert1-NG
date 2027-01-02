# Map and trigger ports

This file covers the map/trigger feature group (P011, P036, P037, P044, P058,
P059, P060, P076 and P099). All extensions are map-only or rules-synced and
default to off, so vanilla maps keep their original gameplay, timing, random
calls, UI and controls.

## Status by ID

| ID | Status | Implementation |
| --- | --- | --- |
| P011 | Implemented (scope below) | `TeamTypeClass::Fill_In` accepts building type names in team member lists. Buildings are created at the team origin when the team is created by `TACTION_CREATE_TEAM` or reinforcement (`Do_Reinforcements`). |
| P036 | Implemented | New actions 37-45: clear smudges, disable/enable triggers by trigger type, give credits, and add vehicle/infantry/building/aircraft/vessel items to the local player's sidebar. |
| P037 | Implemented (scope below) | `ChronoReinforceTanks` / `AllowAllNonInfantryToChrono` map options lift the Chrono Tank restriction in team spell logic. New map actions 65/66 chronoshift attached or trigger objects; vehicles and ships use `DriveClass::Teleport_To`, aircraft are repositioned. |
| P044 | Implemented | `[Tutorial]` entries 0-224 in the scenario INI override `TUTORIAL.INI` for that map. Loaded through the `std::string` INI overload, so the old 128 byte limit is gone. |
| P058 | Partial | Actions 40, 50-67 implement credits, viewport, alliances, color, tech level, control, IQ, vortices, nuke strike, capture, repair, building creation, mission, iron curtain and chronoshift. Map resize is an opt-in RA1 action 46 (`ResizePlayableMap=yes`, default off) with its own encoding, not YR's action 40 parameter layout; see the resize section below. |
| P059 | Implemented | `ReinforceAtWaypoint` (`[Basic]` or `[General]`) places normal reinforcement teams at their team origin waypoint. Action 69 (`Reinforce At Waypoint (team)`) does the same for one reinforcement action. |
| P060 | Implemented | Action 68 (`TACTION_TEXT_COLORED`) displays a tutorial text in a chosen `PCOLOR_*` color. Existing action 11 remains unchanged (green). |
| P076 | Implemented | When a unit, infantry or aircraft attaches to a transport, the transport's trigger is sprung with the existing `TEVENT_PLAYER_ENTERED` ("Entered by...") event. |
| P099 | Implemented (scope below) | `[Base]` remains the original plan. Extra plans use `[Base1]` ... `[Base8]`, each with its own `Player=<house>`/`Count`/`NNN` entries. House AI, rebuilding and building placement use the plan for that house. |

## Map-only options

The following options live in `RulesClass::MapPorts` (`redalert/rules.h`) and
are read in `RulesClass::General` from `[General]` (rules files and map INI) and
from `[Basic]` (map INI). They are all default `false`; `Rule.Reset()` restores
the saved defaults before a map is read.

```ini
[Basic]
NoBuildingCrew=no
BuildingsGetInstantlyCaptured=no
ChronoReinforceTanks=no
AllowAllNonInfantryToChrono=no
ReinforceAtWaypoint=no
```

- `NoBuildingCrew=yes`: destroyed buildings do not produce crew/survivors.
- `BuildingsGetInstantlyCaptured=yes`: an engineer can capture a capturable
  enemy building at any health level, and the capture cursor is shown.
- `ChronoReinforceTanks=yes`: team chronoshift missions accept any vehicle,
  ship or aircraft instead of only `UNIT_CHRONOTANK`.
- `AllowAllNonInfantryToChrono=yes`: the same chrono capability under its
  descriptive map name.
- `ReinforceAtWaypoint=yes`: reinforcement teams are unlimboed at their team
  origin waypoint instead of entering from the map edge.

## Trigger actions added

Older actions keep their numeric IDs. Only new IDs are listed here. All new
actions operate on the trigger owner house unless stated otherwise.

| ID | Name | `Data.Value` |
| --- | --- | --- |
| 37 | Clear Smudges | ignored |
| 38 | Disable Trigger | trigger type ID (the action's Trigger field) |
| 39 | Enable Trigger | trigger type ID (the action's Trigger field) |
| 40 | Give Credits | credits (may be negative, clamped at 0) |
| 41 | Add Vehicle to Sidebar | `UnitType` |
| 42 | Add Infantry to Sidebar | `InfantryType` |
| 43 | Add Building to Sidebar | `StructType` |
| 44 | Add Aircraft to Sidebar | `AircraftType` |
| 45 | Add Vessel to Sidebar | `VesselType` |
| 50 | Set Viewport (waypoint) | waypoint index |
| 51 | Set Player Control | 0 or 1 |
| 52 | Set House Primary Color | `PlayerColorType` value |
| 53 | Set House Secondary Color | `PlayerColorType` value (vanilla remap; with `SecondaryColor=yes`, see below) |
| 54 | Set House Build Level | tech level |
| 55 | Set House IQ | IQ value |
| 56 | Make House Ally | target `HousesType` |
| 57 | Make House Enemy | target `HousesType` |
| 58 | Create Chronal Vortex (waypoint) | waypoint index |
| 59 | Nuke Strike (waypoint) | waypoint index |
| 60 | Capture Attached Objects | ignored; objects with the action trigger are captured |
| 61 | Iron Curtain Attached Objects | duration in frames |
| 62 | Create Building at Waypoint | `waypoint * 65536 + StructType` |
| 63 | Set Mission Attached Objects | `MissionType` |
| 64 | Repair Attached Buildings | ignored |
| 65 | Chrono Shift Attached Objects | destination waypoint index |
| 66 | Chrono Shift Trigger Object | destination waypoint index |
| 67 | Iron Curtain Trigger Object | duration in frames |
| 68 | Colored Text Message | `tutorial index * 256 + PCOLOR_* value` |
| 69 | Reinforce At Waypoint (team) | ignored; uses the action's Team field |

IDs 46-49 are reserved/unused.

## Secondary house color (P058)

By default action 53 sets the same `RemapColor` as action 52, because vanilla
RA1 has one remap per house. A map can opt in with:

```ini
[General]   ; or [Basic]
SecondaryColor=yes
```

With the option on, action 53 stores a separate runtime secondary color for the
trigger owner house. It changes only the house name/text color in the sidebar
player list; unit, building and minimap remaps keep using `RemapColor`. The
color is kept outside the saved house, so it is not saved and is cleared when
the scenario is reset. It is not sent over the network or stored in replays,
so each client sees only its own color actions.

## Disabled trigger state (P058)

Disabling triggers through action 38 is tracked outside the saved classes and
cleared on scenario reset. It is runtime-only: the save, replay and network
formats are unchanged and no sidecar file is written, so disabled-trigger state
is not restored from a save or replay. Persisting it is deferred until it can be
bound safely to an exact save slot without risking stale state.

## Buildings in team types

A team entry may name a building as a member, for example:

```ini
[TeamTypes]
ParachuteBase=2,0,7,0,1,0,0,0,0,1,GAWEAP:1,0
```

The building type is resolved after the existing infantry/unit/aircraft/vessel
lookup. When the team is created with action 4 (`Create Team`) or brought on
with action 7/69 (`Reinforcements`), each building member is placed at the
team's origin waypoint for the team's house. `ReinforceAtWaypoint` also
applies to normal reinforcement teams.

## Several base plans

Original maps keep using `[Base]` unchanged. To give additional computer
players their own plan, add sections `[Base1]` through `[Base8]` with the same
format as `[Base]`:

```ini
[Base]
Player=Russians
Count=1
000=NACNST,100

[Base1]
Player=Ukraine
Count=1
000=NACNST,200
```

Each extra section must have its own `Player=`. The primary plan stays in the
global `Base` object for save compatibility; extra plans live outside serialized
classes and are rebuilt when the map is read.

## P044 tutorial text example

```ini
[Tutorial]
0=Welcome to this map.
1=This text may be much longer than the old 128 byte buffer.
```

Then action 11 with `Data.Value=0` displays entry 0 in green, and action 68 with
`Data.Value=0*256+PCOLOR_YELLOW` displays it in the selected color.

## Verification performed

Verified in this worktree:

- `cmake --build --preset vanillara-debug` passed.
- `python tools/compare-port-replays.py ../RedAlert1-NG-port-baseline/build/vanillara-debug/Debug/vanillara.exe build/vanillara-debug/Debug/vanillara.exe --data-dir build/port-test --seconds 12` passed with 432 identical simulation CRC frames.
- `git diff --check` (clean; only repository CRLF warnings from Git).
- Verified the new `TActionType` values are contiguous and the `ActionText`
  initializer has one entry per enum value (70 entries, 0-69).
- Verified `Rule.Reset()` still restores `MapPorts` through `_default_rules`
  and that `RulesClass::General` reads the options before its `[General]`
  early return.
- Verified no save/load class layouts were changed; new state is stored in
  `RulesClass::MapPorts`, existing `BaseClass`/`TriggerClass` objects, and
  map-only runtime data.

## Manual verification

1. Load a vanilla map and a vanilla campaign mission; confirm triggers, team
   reinforcements, base AI, chrono tank team missions, tutorial text and
   message colors are unchanged with all map options absent.
2. Create a test map with one of each new action and a `[Tutorial]` section;
   trigger each action and check the visible or house-state effect.
3. Put a trigger on a transport with event "Entered by..." for the passenger's
   house; board a unit and confirm the action fires.
4. Set `ReinforceAtWaypoint=yes` or use action 69 and confirm reinforcements
   appear on the waypoint rather than at the map edge.
5. Add `[Base1]` for a second computer house in a co-op/skirmish map and
   confirm both houses build/rebuild their own base plans.
6. Toggle `NoBuildingCrew`, `BuildingsGetInstantlyCaptured` and
   `ChronoReinforceTanks` one at a time and confirm default behaviour is
   unchanged when absent or `no`.

## Map resize: Yuri's Revenge player-view resize and RA1 action 46 (P058)

In the pinned Yuri's Revenge decompilation, action 40 (`TACTION_RESIZE_PLAYER_VIEW`)
is dispatched at [taction.cpp L460](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/taction.cpp#L460), takes a rectangle parameter
([taction.cpp L2133-L2134](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/taction.cpp#L2133-L2134)) and is defined at
[taction.cpp L1414-L1437](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/taction.cpp#L1414-L1437). It sets `Map.LocalRect = TriggerRect`,
calls `Reset_Radar()`, recalculates cell attributes, calls `Zone_Reset()` and
`Reset_All_Subzones()`, then `Complete_Radar_Refresh()`
([radar.cpp L2061](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/radar.cpp#L2061)) and `Update_Radar_Position(true)` on buildings.
The building loop only updates radar positions. The resize itself does not delete, move, limbo or deactivate units or buildings.

The object effect comes from `Reset_Radar()`
([radar.cpp L1292-L1305](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/radar.cpp#L1292-L1305)), which calls
`Map.Set_Local_Dimensions(LocalRect)` ([map.cpp L678-L695](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/map.cpp#L678-L695)). That
helper intersects the request with `PlayRect`, clamps X and Y to at least 2 and keeps
a 2-cell right and 6-row bottom margin, then recomputes every techno's
`IsInPlayfield = In_Local_Radar(PositionCell)`. A techno that changes from outside to
inside, is player-controlled, active, not in limbo and not a building calls `Look()`.
So a shrink clears `IsInPlayfield` for objects outside the new rectangle without
deleting or moving them, and re-expanding recomputes the flags and calls `Look()` on
qualifying player objects newly inside. The flag gates other code:
`FootClass::Should_Delete_Off_Map` returns false when `!IsInPlayfield`
([foot.cpp L3122-L3134](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/foot.cpp#L3122-L3134), used at
[foot.cpp L1798](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/foot.cpp#L1798)), so being off-field does not trigger deletion, and
team logic consults `IsInPlayfield` ([team.cpp L1016](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/team.cpp#L1016) and
`Has_Entered_Map` at [team.cpp L1383](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/team.cpp#L1383)). This is a static source
trace: it does not prove that out-of-area objects keep simulating normally or are
guaranteed to return after re-expansion, and no YR runtime test was performed.

### Remaining off-playfield behavior (YR static trace)

No YR/RA2 runtime test harness exists in this worktree; every row below is a static
source trace. "Unknown" means the cached paths do not prove the outcome (and no runtime
test was run), not that the behavior is absent.

| Area | Proven static behavior | Not proven / unknown |
| --- | --- | --- |
| Flag and local-radar bounds | [map.cpp L687-L694](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/map.cpp#L687-L694) recomputes `IsInPlayfield` for every techno in `Technos`; only a false-to-true flip on a player-controlled, active, non-limbo, non-building object calls `Look()`. Bounds come from the diamond test in [map.cpp L6013-L6035](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/map.cpp#L6013-L6035). Placement sets the flag in [techno.cpp L1445](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/techno.cpp#L1445); entry/exit sides force it in [techno.cpp L1116](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/techno.cpp#L1116) (`Per_Cell_Process` at `PCP_END` restores the flag if `Map.In_Local_Radar(cell,true)`, but actual motion is unknown), [foot.cpp L2491-L2495](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/foot.cpp#L2491-L2495) (BalloonHover only) and [building.cpp L2576](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/building.cpp#L2576) (objects exiting a building). | Whether an off-field object can keep moving and later flip back through `Per_Cell_Process` without a new resize. |
| Per-class distinctions | `BuildingClass` participates in the resize loop and flag update but is excluded from the on-enter `Look()`; `TechnoClass::Is_Players_Army` rejects off-field and building technos ([techno.cpp L376-L380](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/techno.cpp#L376-L380)). | Any class-specific behavior outside the cached files. |
| Combat / target acquisition | `TechnoClass::Evaluate_Object` rejects off-field candidate targets ([techno.cpp L1791](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/techno.cpp#L1791)). `FootClass::Approach_Target` skips its in-range early return when `!IsInPlayfield` ([foot.cpp L901](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/foot.cpp#L901)). Player move action requires local radar ([techno.cpp L4521](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/techno.cpp#L4521)). Sight is suppressed off-field ([techno.cpp L7757](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/techno.cpp#L7757), [techno.cpp L7780](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/techno.cpp#L7780), [techno.cpp L7821](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/techno.cpp#L7821)), and radar visibility/position use local radar ([techno.cpp L8542](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/techno.cpp#L8542), [techno.cpp L8781](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/techno.cpp#L8781)). | Attacker firing/acquisition behavior off-field is unknown; no runtime test exists. |
| Movement | A move click outside local radar is rejected ([foot.cpp L1504](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/foot.cpp#L1504)); `Move_Order` treats off-radar destinations as not in radar and asks `Nearby_Location` ([foot.cpp L3674](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/foot.cpp#L3674), [foot.cpp L3707](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/foot.cpp#L3707)). Local-to-off-radar zone transitions are allowed when leaving ([map.cpp L2463-L2477](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/map.cpp#L2463-L2477)). Leaving the map requires the flag ([foot.cpp L2367](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/foot.cpp#L2367)), and `Should_Delete_Off_Map` returns false off-field ([foot.cpp L3124](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/foot.cpp#L3124), caller [foot.cpp L1798](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/foot.cpp#L1798)), so this specific deletion path is skipped. | Whether autonomous off-field movement continues normally after a shrink. |
| AI missions | `TeamClass::Calc_Center` ignores off-field members ([team.cpp L1016](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/team.cpp#L1016)); `Has_Entered_Map` is false while any member is off-field ([team.cpp L1383](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/team.cpp#L1383)); a cell mission target outside local radar sets the team to leave ([team.cpp L274](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/team.cpp#L274), [team.cpp L1370](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/team.cpp#L1370)). | Foot mission-script dispatch has no cached `IsInPlayfield` guard, so off-field mission behavior is unknown. |
| Production | Area checks require local radar ([map.cpp L10355](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/map.cpp#L10355)); cells outside are not clear to build ([cell.cpp L575](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/cell.cpp#L575)) and become `PASSABLE_OUTSIDE` ([cell.cpp L3036](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/cell.cpp#L3036)). AI wall building requires local radar ([house.cpp L6525](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/house.cpp#L6525)), as does building occupation ([building.cpp L8866](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/building.cpp#L8866)). | Whether a factory already producing off-field continues production; no cached production path has an explicit `IsInPlayfield` guard. |
| Income | Harvester `Tiberium_Check` and `Weed_Check` reject off-radar cells ([foot.cpp L3294](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/foot.cpp#L3294), [foot.cpp L3499](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/foot.cpp#L3499)); tiberium germination requires local radar ([cell.cpp L2930](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/cell.cpp#L2930)); random zone cells are clipped ([house.cpp L4506](https://github.com/gibbo101/ra2-decomp/blob/45a1087b414d794bca37e3d53655868ce9cb0dad/src/house.cpp#L4506)). | Whether existing harvesters keep earning after a shrink; no cached credit/refinery path has an explicit `IsInPlayfield` guard and no runtime test exists. |

RA1 action 46 (`TACTION_MAP_RESIZE_PLAYER_VIEW`) is this port's own opt-in encoding,
gated by `ResizePlayableMap=yes`; it is not YR action 40's serialized rectangle.
Its packed `Data.Value` layout and limits are described in
[classic-ports-limitations.md](classic-ports-limitations.md).

## Known limitations / partials

- **P058 map resize** is an opt-in RA1 action 46 (`ResizePlayableMap=yes`). The `IsInPlayfield` behavior described above is YR source evidence, not a verified RA1 guarantee. A playable resized-map mission remains untested. See [classic-ports-limitations.md](classic-ports-limitations.md).
- `TACTION_MAP_SET_SECONDARY_COLOR` uses the single vanilla `RemapColor`
  unless the map opts in with `SecondaryColor=yes`; then it sets a separate
  runtime sidebar text color only. That color is not saved, replayed or synced,
  and is cleared on scenario reset.
- Disabled-trigger state is not persisted in saves or replays and is cleared on
  scenario reset. The save format was not extended to carry it.
- `TACTION_MAP_NUKE_STRIKE` launches the standard `BULLET_NUKE_DOWN` strike at
  the waypoint using the retail nuke values; it does not play a custom warning
  sequence.
- Attached-object actions identify objects by the trigger instance attached at
  action execution time (`ObjectClass::Trigger`). Disabled-trigger state is
  runtime-only and is cleared on scenario reset; it is not saved in savegames.
- Extra base plans (`Base1`-`Base8`) are map-loaded runtime plans. The original
  single `[Base]` plan remains the only plan serialized in the vanilla save
  format, so loading an old save preserves the primary plan only.
- Building team members are placed at the origin when the team is created or
  reinforced; they are not recruited as mobile members because vanilla
  `TeamClass` members are `FootClass` objects.
- `TACTION_MAP_CHRONO_SHIFT_*` handles vehicles and ships through
  `DriveClass::Teleport_To`; aircraft are repositioned directly, and infantry
  are intentionally not chronoshifted by these map actions.
- `TACTION_MAP_REPAIR_ATTACHED` applies to attached buildings only.

P058 debug test hook: debug-only `P058_RESIZE_TEST=<packed value>` (with optional `P058_RESIZE_LOG`) calls the shared action 46 function `TAction_Map_Resize_Player_View` right after scenario initialization for replay-comparison test runs; it is compiled out of release builds, runs only in offline single-player or skirmish (skipped in network sessions), and bypasses trigger parsing. Regression observations and verification runs: [p058-resize-regression.md](p058-resize-regression.md). Each requested resize must change the bounds from the previous step. Centered example: packed `808462376` (40,40 48x48). Verified: single step `505939978` stays 10,8 40x30 and timed out without a replay (`build/diag58_run1.log`, not a proven crash); `505939978,1077944352` shrinks then expands back to 32,32 64x64 with 432 identical CRCs across two recordings (`build/diag58_run2.log`, `build/diag58_expand.log`); centered `808462376` resized 32,32 64x64 to 40,40 48x48 with 432 identical CRCs (`build/finalcenter.log`, `build/finalcenterrun.log`).
