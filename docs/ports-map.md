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
| P058 | Partial | Actions 40, 50-67 implement credits, viewport, alliances, color, tech level, control, IQ, vortices, nuke strike, capture, repair, building creation, mission, iron curtain and chronoshift. **Map resize is not implemented** (see limitations). |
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
| 53 | Set House Secondary Color | `PlayerColorType` value (vanilla has one remap color) |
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

The integrated build is run centrally, so no configure/build/game run was done
in this worktree. Focused source checks performed:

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

## Known limitations / partials

- **P058 map resize** is not implemented. Resizing the live map grid would
  require reallocating map/save structures and was left out rather than adding
  a non-functional trigger.
- `TACTION_MAP_SET_SECONDARY_COLOR` maps to the single vanilla `RemapColor`;
  Red Alert's classic code has no separate per-house secondary color field.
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
