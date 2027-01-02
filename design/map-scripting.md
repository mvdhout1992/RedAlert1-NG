# Map scripting: declarative mission logic for RedAlert1-NG

Status: design proposal, documentation only. No engine or data-format change is
implemented by this document.

Scope: extend Red Alert map scripting without Lua or any other embedded
scripting language. The proposal is an opt-in, names-based, declarative INI
schema compiled by the engine and edited with generated forms. Legacy maps keep
their current behaviour.

All "current" statements below were read from `redalert/` at commit `dfd6a58`
and are cited by file and symbol. The proposed sections are labelled
**Proposed**. Nine reference projects and the specific lesson taken from each are
listed in [References and lessons](#3-references-and-lessons).

## 1. Current state at dfd6a58

### 1.1 Where scripting lives

| Concern | Source |
| --- | --- |
| Event IDs, argument needs, per-trigger event state | `redalert/tevent.h`, `tevent.cpp` (`TEventClass`, `Event_Needs`, `Attaches_To`, `TEventClass::operator()`) |
| Action IDs, argument needs, action execution | `redalert/taction.h`, `taction.cpp` (`TActionClass::operator()`) |
| Trigger type, two events/actions, persistence mode | `redalert/trigtype.h`, `trigtype.cpp` (`TriggerTypeClass::Read_INI`, `Fill_In`, `Write_INI`) |
| Trigger instance, springing, detachment | `redalert/trigger.h`, `trigger.cpp` (`TriggerClass::Spring`) |
| Team type, member list, mission list, flags | `redalert/teamtype.h`, `teamtype.cpp` (`TeamTypeClass::Fill_In`, `Build_INI_Entry`) |
| Team runtime and team orders | `redalert/team.cpp` (`TeamClass::AI`, `TMission_*`, `TMission_*` helpers) |
| INI load order and trigger lists | `redalert/scenario.cpp` (`ScenarioClass::Read_INI`, `Set_Global_To`) |
| Map cells, waypoints and cell triggers | `redalert/display.cpp` (`DisplayClass::Read_INI`) |
| Per-frame general trigger dispatch | `redalert/logic.cpp` (`LogicClass::AI`) |
| Per-house (level) trigger dispatch | `redalert/house.cpp` (`HouseClass::AI`) |
| Co-op mode | `docs/coop-mode.md`, `redalert/scenario.cpp` (`In_Coop_Mode`, `Uses_Solo_Logic`) |
| Spawn-house script rewriting | `redalert/spawnhouse.cpp` (`SpawnHousesClass::Resolve_Scripts`) |
| Save/load | `redalert/saveload.cpp`, `redalert/ioobj.cpp` |

### 1.2 Trigger INI layout and load order

A modern map sets `[Basic] NewINIFormat=2`. The load order in
`ScenarioClass::Read_INI` is: `[Basic]`, `[Houses]`, `[TeamTypes]`,
player assignment, `[Trigs]`, `[Map]`/`[Waypoints]`/`[CellTriggers]` and the
map pack, then terrain, units, aircraft, vessels, infantry, buildings, base
nodes and overlays. Teams must be read before triggers because trigger events
and actions refer to teams by index. Triggers must be read before map objects
because objects and cells refer to triggers by name.

`[Trigs]` entries are positional CSV strings (`TriggerTypeClass::Fill_In`):

```ini
[Trigs]
Name = Persistence,House,EventControl,ActionControl,
       Event,TeamSlot,EventData, Event,TeamSlot,EventData,
       Action,TeamSlot,TriggerSlot,ActionData, Action,TeamSlot,TriggerSlot,ActionData
```

- `Persistence`: `0` volatile, `1` semi-persistent, `2` persistent
  (`TriggerTypeClass::PersistantType`). Volatile destroys the instance after a
  successful action; semi-persistent counts attached objects and only springs
  when the last one is removed; persistent resets and can spring again.
- `House`: numeric `HousesType`; `0` Spain, `1` Greece, `2` USSR, ...
  `8` Good, `9` Bad, `10` Neutral, `12` Multi1 ... `19` Multi8.
- `EventControl`/`ActionControl`: `0` only first, `1` AND (both
  events), `2` OR, `3` linked (event/action pairs). The enum is
  `MultiStyleType` in `trigtype.h`. For `ActionControl`, only `0` and the
  default (both) differ in `TriggerClass::Spring`.
- An event tuple is `Event,TeamSlot,Data`. A team slot is a zero-based index
  into the active `TeamTypes` heap; `-1` means none. The data field is the
  event argument (house, number, type index, etc.).
- An action tuple is `Action,TeamSlot,TriggerSlot,Data`. `TriggerSlot` is a
  zero-based index into the active `TriggerTypes` heap; `-1` means none.
- IDs are ordinals of active objects (`FixedIHeapClass::Logical_ID`), i.e.
  section order. They are not names and shift if an earlier entry is removed.
  `Write_INI`/`Build_INI_Entry` write these ordinals.
- There is no per-entry schema version, no unknown-field tolerance, and no
  diagnostic for a missing or out-of-range name. `atoi`/`strtok` are used
  throughout. `NewINIFormat < 2` action loading is explicitly unsupported
  (`DBG_ERROR`); trigger loading also calls it unsupported.

`[TeamTypes]` entries (`NewINIFormat=2`) are:

```ini
[TeamTypes]
Name = House,Flags,RecruitPriority,InitNum,MaxAllowed,Origin,TriggerSlot,
       ClassCount,Type:Quantity,...,
       MissionCount,Mission:Argument,...
```

Flags are a bit mask: `1` RoundAbout, `2` Suicide, `4` Autocreate,
`8` Prebuilt, `16` Reinforcable. `Origin` is a waypoint number; `98` is
`WAYPT_HOME` (`defines.h`, `WaypointEnum`). `TriggerSlot` is attached to each
member when it joins the team (`TeamClass::Add` creates a per-member
`TriggerClass` instance from the team type's trigger). `IsTransient` is not
stored in the INI and is set internally for reinforcement teams.
`MAX_TEAM_CLASSCOUNT=5`, `MAX_TEAM_MISSIONS=20` (`teamtype.h`).

`[CellTriggers]` maps a cell number to a trigger name. `DisplayClass::Read_INI`
resolves the name, calls `Find_Or_Make`, increments `AttachCount`, records the
cell on the trigger instance and stores it in `Map[cell].Trigger`. Object
attachment is different: buildings (`BuildingClass::Read_INI`), infantry
(`InfantryClass::Read_INI`), units (`UnitClass::Read_INI`) and vessels
(`VesselClass::Read_INI`) look up a trigger name in their CSV line and set
`object->Trigger`. Aircraft and terrain have no trigger attachment code found.
Each such attachment increments `AttachCount`.

After all map data is loaded, `ScenarioClass::Read_INI` distributes trigger
types into three lists solely from `TriggerTypeClass::Attaches_To()`:

- `MapTriggers` for `ATTACH_MAP` (zone-entry and any-event triggers),
- `LogicTriggers` for `ATTACH_GENERAL` (time, globals, mission timer, bridge
  and team-leaves-map triggers),
- `HouseTriggers[house]` for `ATTACH_HOUSE` (credits, production, losses,
  low power, etc.).

Cell and object attachments are made by the map/object readers, not by these
lists. `Attaches_To` is based only on event IDs, not on the actual data fields
or attachment target, and `TEVENT_ANY` returns every attachment bit. This
creates both automatic dispatch and false-positive dispatch (see 1.5).

The selected trigger house is `TriggerTypeClass::House`. Some actions use that
house (`TACTION_1_SPECIAL`, `TACTION_FULL_SPECIAL`, `TACTION_PREFERRED_TARGET`,
`TACTION_BASE_BUILDING`); many use `Action.Data.House` instead. For example,
`TACTION_WIN` compares `Data.House` with `PlayerPtr->Class->House`; it does not
use the trigger house. Event argument houses are separate again.

### 1.3 Event catalogue

IDs and names are from `TEventType` in `tevent.h` and `EventText` in
`tevent.cpp`. "Need" is `Event_Needs` (`Event_Needs` defaults to
`NEED_NONE`); "Attach" is `Attaches_To` (`C` cell, `O` object, `M` map
list, `H` house list, `G` general log list, `T` team; no event currently sets
`ATTACH_TEAM`). An event can attach to several kinds of target. The "Actual
behaviour/limitation" column is from `TEventClass::operator()`, the dispatch
sites and `ScenarioClass::Read_INI`.

| ID | INI/editor name | Need | Attach | Actual behaviour and limitations |
| ---: | --- | --- | --- | --- |
| 0 | -No Event- | none | COMHG | Always false (`Event == NONE` returns false), except as the unused second slot. |
| 1 | Entered by... | house | COMH | `FootClass` cell entry calls `Spring(PLAYER_ENTERED)`; matching object must be owned by `Data.House`; requires a cell attachment. A building/techno entry path also exists in `techno.cpp`/`infantry.cpp`, but ordinary cell movement is the main use. Does not fire for cloaked units. |
| 2 | Spied by... | none | O | Spy entering an attached building calls `Spring(SPIED)` (`infantry.cpp`). No `Data.House` filter. |
| 3 | Thieved by... | house | H | Evaluated on the house list every house AI tick; checks `Data.House`'s `IsThieved` flag. No direct dispatch call; it is a level test, not an edge. |
| 4 | Discovered by player | none | CO | Calls `Spring(DISCOVERED)` from `techno.cpp`; no house filter. |
| 5 | House Discovered... | house | H | House-level test of `Data.House`'s `IsDiscovered`; evaluated every house AI tick. |
| 6 | Attacked by anybody | none | O | `ObjectClass::Take_Damage`/`techno.cpp` call `Spring(ATTACKED)` on attached objects. No attacker filter and no "combat damage only" distinction in this code. |
| 7 | Destroyed by anybody | none | O | `Spring(DESTROYED)` on the attached object (`techno.cpp`). No house filter; fires for any destruction path that reaches that call. |
| 8 | Any Event | none | COMHG | No pending predicate. It is true when evaluated with any event (and true immediately when house/logic lists call `Spring()` with no specific event). Because `Attaches_To` gives it every map/house/general bit, an any-event trigger can auto-fire from those lists. |
| 9 | Destroyed, Units, All... | house | H | Checks `Data.House`'s `ActiveUScan | ActiveIScan` is zero. Does not include aircraft or vessels; evaluated on house ticks. |
| 10 | Destroyed, Buildings, All... | house | H | Checks `Data.House`'s `ActiveBScan` is zero. |
| 11 | Destroyed, All... | house | H | Checks `ActiveBScan | ActiveUScan | ActiveIScan | ActiveVScan` is zero. Aircraft are not in this mask. |
| 12 | Credits exceed (x100)... | number | H | House-level test: `Available_Money() >= Data.Value`. The name says x100 but the source compares the raw value. |
| 13 | Elapsed Time (1/10th min)... | number | G | Uses a per-trigger-instance `TDEventClass::Timer`, initialised to `Data.Value * (TICKS_PER_MINUTE/10)`; fires when it reaches zero. `Reset` rearms the timer. Units are tenths of a minute (6-second ticks), not seconds. |
| 14 | Mission Timer Expired | none | G | True when `Scen.MissionTimer` is active and exactly zero. `LogicClass::AI` only calls it while the timer is active and zero. The old suspend check is commented out. |
| 15 | Destroyed, Buildings, #... | number | H | House-level cumulative `BuildingsLost >= Data.Value`. Counts losses, not simultaneous buildings. |
| 16 | Destroyed, Units, #... | number | H | House-level cumulative `UnitsLost >= Data.Value`. |
| 17 | No Factories left | none | H | Checks `Data.House`'s `BScan` against airstrip, tent, weapons factory, barracks and construction yard bits. Other production buildings are ignored. |
| 18 | Civilians Evacuated | none | H | House-level test of `Data.House`'s `IsCivEvacuated`. |
| 19 | Build Building Type... | structure | H | Compares the trigger house's `JustBuiltStructure` with `Data.Structure`; set when a structure finishes. One "last built type" value per house; two simultaneous completions are not queued. |
| 20 | Build Unit Type... | unit | H | Compares trigger house's `JustBuiltUnit`. |
| 21 | Build Infantry Type... | infantry | H | Compares trigger house's `JustBuiltInfantry`. |
| 22 | Build Aircraft Type... | aircraft | H | Compares trigger house's `JustBuiltAircraft`. |
| 23 | Leaves map (team)... | team | G | Scans all `Teams` for `Class == Team && Is_Empty() && IsLeaveMap`. The house check is commented out in the scan (`team.cpp` has another copy of the check commented out); any house's team of that type can satisfy it. Only team removal/leave paths set `IsLeaveMap`. |
| 24 | Zone Entry by... | house | CM | Cell-attached or map-list. Object owned by `Data.House` enters the movement zone of the trigger cell; `FootClass` checks every cell in the current movement zone against map triggers. |
| 25 | Crosses Horizontal Line... | house | C | Any object owned by `Data.House` stepping onto a cell in the trigger's row; `FootClass` scans the row for triggers and springs each match. Cell data field is the house, not a coordinate. |
| 26 | Crosses Vertical Line... | house | C | As above for the trigger's column. The trigger can be on any cell in the column because the entire column is scanned. |
| 27 | Global is set... | number | G | `Scen.GlobalFlags[Data.Value]` true. `Set_Global_To` sets `IsGlobalChanged` and resets the other event slot on triggers that reference the changed global. Index is 0-29; no INI names or initial values exist. |
| 28 | Global is clear... | number | G | `Scen.GlobalFlags[Data.Value]` false. Same global-change handling. |
| 29 | Destroyed, Fakes, All... | none | H | Not implemented: the mask check is commented out (`PG_TO_FIX`, comment about `STRUCTF_FAKEWEAP`/`FAKECONST` not fitting the bit range). In a house list it falls through and returns true. |
| 30 | Low Power... | house | H | House-level test of `Data.House`: `Power_Fraction() < 1`. It is a level test, so it can refire each tick on a persistent trigger. |
| 31 | All bridges destroyed | none | G | True when `Scen.BridgeCount == 0`. `LogicClass::AI` only evaluates it when `Scen.IsBridgeChanged` is set, so a map that starts with no bridges does not necessarily spring it. |
| 32 | Building exists... | structure | H | House-level test of `Data.House`'s `ActiveBScan` bit for `Data.Structure`; no quantity or construction-progress test. |

Events with no explicit dispatch call are still tested because `HouseClass::AI`
calls `Spring()` (default `TEVENT_ANY`) for every trigger in
`HouseTriggers[house]` each tick, and `LogicClass::AI` tests general triggers
with specific environment events. Conversely, `TEventClass::operator()` has a
fall-through `return true` after the switch for an event that was not listed in
the pre-check and is no longer subject to the original event matching. This is
why a wrong attachment class or `TEVENT_ANY` can produce immediate or repeated
firing.

### 1.4 Action catalogue

IDs and names are from `TActionType` in `taction.h` and `ActionText` in
`taction.cpp`. "Need" is `Action_Needs`. All actions are executed by
`TActionClass::operator()`; there is no transactional rollback and the return
value is only used to decide whether a volatile trigger was satisfied.

| ID | INI/editor name | Need | Actual behaviour and limitations |
| ---: | --- | --- | --- |
| 0 | -No Action- | none | Does nothing, returns true. |
| 1 | Winner is... | house | If `Data.House == PlayerPtr` house, flag player win; otherwise flag player lose. In co-op all players win together. The trigger's own house is irrelevant. |
| 2 | Loser is... | house | If not co-op and `Data.House` is not the player's house, flag player win; otherwise flag player lose. In co-op all lose together. |
| 3 | Production Begins | house | Calls `Begin_Production()` on `Data.House`; silently does nothing for `HOUSE_NONE`/missing house. |
| 4 | Create Team... | team | Calls `Team->Create_One_Of()` inside `ScenarioInit`; creates an empty team that must recruit members (not a spawned reinforcement). No null check on the team reference. |
| 5 | Destroy All Teams (`Destroy Team...`) | team | Calls `Team->Destroy_All_Of()`; destroys team objects of that type, not the member units. No null check. |
| 6 | All to Hunt... | house | Calls `Do_All_To_Hunt()` on `Data.House`. |
| 7 | Reinforcement (team)... | team | Calls `Do_Reinforcements(&*Team)`; spawns a reinforcement team from the team type's origin. This is the action that creates members. |
| 8 | Drop Zone Flare (waypoint)... | waypoint | Creates `ANIM_LZ_SMOKE` at `Scen.Waypoint[Data.Value]`; no bounds check. |
| 9 | Fire Sale... | house | Sets `Data.House`'s `State = STATE_ENDGAME`; buildings are sold and units rampage. |
| 10 | Play Movie... | movie | Plays the movie with game suspension, clears seen pages; bounds-checks movie ID but not modal/multiplayer side effects. |
| 11 | Text Trigger (ID num)... | number | Adds `TutorialText[Data.Value]` to `Session.Messages` using the global delay; no bounds check. |
| 12 | Destroy Trigger... | trigger | Detaches and deletes every live trigger instance of the referenced type. Future instances can still be created. No-op if the reference is invalid. |
| 13 | Autocreate Begins... | house | Sets `Data.House`'s `IsAlerted = true`; enables autocreate team selection. |
| 14 | ~don't use~ (`TACTION_WINLOSE`) | none | No `case` in the executor: no-op returning true. |
| 15 | Allow Win (`TACTION_ALLOWWIN`) | none | No executor case. Setup counts trigger types containing it in `House.Blockage`; deleting a trigger instance decrements that blockage. It does not itself decrement or grant a win; treat it as unusable. |
| 16 | Reveal all map | none | Sets `PlayerPtr->IsVisionary` and maps every cell for `PlayerPtr`; not per-house and not `Data.House`. |
| 17 | Reveal around waypoint... | waypoint | `Map.Sight_From(Scen.Waypoint[Data.Value], Rule.GapShroudRadius, PlayerPtr, false)` unless player is visionary. |
| 18 | Reveal zone of waypoint... | waypoint | Reveals all cells in the waypoint cell's `MZONE_CRUSHER` zone (whole islands/water). |
| 19 | Play sound effect... | sound | `Sound_Effect(Data.Sound)`. |
| 20 | Play music theme... | theme | Queues `Data.Theme`. |
| 21 | Play speech... | speech | `Speak(Data.Speech)`. |
| 22 | Force Trigger... | trigger | `Find_Or_Make(Trigger)->Spring(TEVENT_ANY, 0, 0, true)`; creates a trigger instance if none exists. Forced spring uses the trigger instance's embedded cell and runs action 1/2 selection. |
| 23 | Timer Start | none | Starts `Scen.MissionTimer` if not active. |
| 24 | Timer Stop | none | Stops the mission timer; it is a suspend, not a reset. |
| 25 | Timer Extend (1/10th min)... | number | Adds `Data.Value * (TICKS_PER_MINUTE/10)` to the mission timer, even if stopped. |
| 26 | Timer Shorten (1/10th min)... | number | Subtracts the same amount, clamped to zero. |
| 27 | Timer Set (1/10th min)... | number | Sets mission timer and starts it. |
| 28 | Global Set... | number | Sets `Scen.GlobalFlags[Data.Value]`; out-of-range indices are ignored by `Set_Global_To`. |
| 29 | Global Clear... | number | Clears the global flag. |
| 30 | Auto Base Building... | bool | Sets the trigger house's `IsBaseBuilding` from `Data.Bool` (0/1 in INI). |
| 31 | Grow shroud one 'step' | none | `Map.Encroach_Shadow(PlayerPtr)`; player-only, ignores trigger house. |
| 32 | Destroy attached building | none | Kills the attached object, destroys a bridge if attached to a cell, and kills every unit, infantry, aircraft and building whose `Trigger` points at the same trigger instance. Vessels are not in those loops. |
| 33 | Add 1-time special weapon... | special | Trigger house `SuperWeapon[Data.Special].Enable(true, false)`; adds sidebar icon/UI entry for the human owner. |
| 34 | Add repeating special weapon... | special | Same with `Enable(false, false)`. |
| 35 | Preferred target... | quarry | Sets trigger house's `PreferredTarget = Data.Quarry`. |
| 36 | Launch Nukes | none | Assigns `MISSION_MISSILE` to every building of type `STRUCT_MSLO` on the map, regardless of owner; comment calls them fake missiles. |

Missing or null team/trigger references are generally dereferenced without
checks in actions 4, 5, 7, 22 and 32. Some action IDs in the array (14, 15) are
placeholders rather than usable operations. The editor names are display
strings; the engine's `Action_From_Name` does not accept the snake-case enum
name.

### 1.5 Team mission catalogue and TeamType limitations

`TeamTypeClass::Fill_In` stores `MissionCount` followed by `Mission:Argument`
pairs. Mission IDs are sequential enum values. `TeamClass::AI` starts the
mission list only when the team is full strength (or forced active); humans are
ignored for recruitment. The timeout is always set to
`Argument * (TICKS_PER_MINUTE/10)`, but only `TMISSION_GUARD` checks it. The
remaining missions advance on their own completion conditions.

| ID | INI/editor name | Argument per `TeamMission_Needs` / editor | Runtime behaviour and limitations |
| ---: | --- | --- | --- |
| 0 | Attack... | quarry enum | Leader chooses `Greatest_Threat` for the quarry; repeatedly attacks. Vessels quarry is not handled by the switch (falls through with no target), as is `QUARRY_NONE`. Advances when no target can be assigned. |
| 1 | Attack Waypoint... | waypoint | Targets the waypoint cell and attacks; advances when the target cell is no longer legal. |
| 2 | Change Formation to... | formation enum | Sets `Formation` and member offsets, then advances. No immediate movement; the next movement order uses the formation. |
| 3 | Move to waypoint... | waypoint | Moves the team toward the waypoint cell. If the leader cannot enter the cell, `Nearby_Location` is chosen. |
| 4 | Move to Cell... | hex cell number | Moves to a raw cell number; INI stores a decimal integer, editor displays hex. No bounds check. |
| 5 | Guard area (1/10th min)... | number (tenths of a minute) | Regroups and holds; advances only when its timeout reaches zero. The only mission that uses the timeout. |
| 6 | Jump to line #... | 1-based mission index | Sets `CurrentMission = Argument - 1`; the next AI pass increments it. No bounds validation. |
| 7 | Attack Tarcom | no need code; raw TARGET | Assigns `MissionTarget = Argument` and attacks. No validation and no way to express this symbolically in normal editing. |
| 8 | Unload | none | Assigns unload to passenger transports, minelayers with mines, and (under `FIXIT_CSII`) MAD tanks; loaner transports retreat and leave the map. Advances when finished. |
| 9 | Deploy | none | Sends MCVs to `MISSION_UNLOAD` to deploy and orders minelayers with ammo to unload; advances when finished. |
| 10 | Follow friendlies | none | Computes a team centre/`ClosestMember`, sets the target to that zone and moves. It has no advance condition in the mission loop; it is effectively terminal. |
| 11 | Do this... | general `MissionType` enum | Assigns that mission to members after regrouping. It can loop indefinitely; no completion condition. |
| 12 | Set global... | number 0-29 | Sets the global true and advances. Cannot clear a global. |
| 13 | Invulnerable | none | Sets every member's `IronCurtainCountDown` to `Rule.IronCurtainDuration * TICKS_PER_MINUTE` and advances. |
| 14 | Load onto Transport | none | Finds a transport member, assigns `MISSION_ENTER` to other members, advances when loaded or when no transport exists. |
| 15 | Spy on bldg @ waypt... | waypoint | If a building occupies the waypoint cell, attacks it. If no building exists, only the `FIXIT_CSII` Chronotank branch does anything; otherwise the step can stall. |
| 16 | Patrol to waypoint... | waypoint | Moves to the waypoint while periodically scanning `THREAT_NORMAL|THREAT_RANGE`; engages threats then returns to patrol. No advance condition; terminal. |

Team flags and limits are otherwise: `RecruitPriority` 0-15 scale used for
member stealing, `InitNum` initial team count, `MaxAllowed` cap checked in
`Create_One_Of` (except during `ScenarioInit`), `Fear` stored but not used by
the mission switch, five member type/quantity pairs, twenty mission entries.
A newly created team starts empty and recruits matching free units; a
`Reinforcement` action spawns members. Team mission list is not a general
purpose program: there is no condition, no parameter validation, no named
waypoints, no per-step timeout except guard, and only one global set (never
clear).

### 1.6 Persistence, playback and multiplayer behaviour

- `ScenarioClass::Save` writes the whole `Scen` struct, then `TeamTypes`,
  `Teams`, `TriggerTypes` and `Triggers` as heap blocks. `Save` also writes the
  map trigger, logic trigger and per-house trigger target lists
  (`saveload.cpp`). `TriggerClass` stores `Class` pointer, `Event1`/`Event2`
  `TDEventClass` state (tripped flag and per-event timer), attachment count,
  cell and active flag; `TriggerTypeClass` stores events, actions and pointer
  links that are coded/decoded through `ioobj.cpp`.
- Trigger types/instances are not serialized with a scripting schema version.
  Reordering or changing trigger/team records can invalidate the raw heap
  layout and indices. Saved games are not map-portable and are not a scripting
  interchange format.
- Legacy behaviour is deterministic in the sense that it is evaluated from
  simulation state on every peer, but it is not designed for lockstep
  validation: presentation actions run directly, some actions use `PlayerPtr`,
  `rand` is not involved in the trigger engine, and event ordering follows heap
  and map scan order. `Session.Type` and co-op change only a few branches
  (`TACTION_WIN`/`LOSE`, `SpawnHouses` rewriting).
- Co-op (`docs/coop-mode.md`) is enabled per map by
  `[Basic] IsCoopMode=yes`. `In_Coop_Mode()`/`Uses_Solo_Logic()` select solo
  logic for all human houses; players win or lose together; a house is not
  defeated by losing all objects; reinforcements for absent houses are skipped.
  `SpawnHousesClass::Resolve_Scripts` resolves spawn house aliases in team
  houses, trigger houses, and house-argument events/actions; triggers whose
  resolved house is absent are kept but changed to `HOUSE_NONE`, events/actions
  set to NONE and house set to neutral so they cannot act.
- `Session.Type` values and `PlayerPtr` are used by reveal, movie, win/lose and
  UI actions. Any new scripting feature must keep simulation state identical on
  every peer and keep presentation side effects out of the deterministic
  snapshot.

### 1.7 Legacy example: two independent triggers

This fragment shows how to encode two independent triggers on a map with
`[Map] X=1, Y=1, Width=60, Height=40`; cell `2719` is local
`(30,20)` (global x=31, y=21; `XY_Cell(x,y) = x + 128*y`). It assumes a USSR
house and a player Greece house. `SovietRaid` is TeamTypes entry 0;
`BeachEntered` is the first trigger. Team flags `12` mean Autocreate +
Prebuilt. The two mission entries are `3:0` (move to waypoint 0) and `0:1`
(attack `QUARRY_ANYTHING`). The host map must define waypoints 0 and
98 (`WAYPT_HOME`).

```ini
[Basic]
NewINIFormat=2

[TeamTypes]
SovietRaid = 2,12,7,0,1,98,-1,2,E1:4,E3:2,2,3:0,0:1

[Trigs]
; 0 volatile, house 2 (USSR), only/only; event 26 vertical crossing by house 2;
; action 5 destroy team 0; unused event/action slots are zero.
BeachEntered = 0,2,0,0,26,0,2,0,0,0,5,0,0,0,0,0,0,0
; General trigger: event 23 leaves map for team 0; action 1 winner house 1.
RaidGone = 0,2,0,0,23,0,0,0,0,0,1,0,0,1,0,0,0,0

[CellTriggers]
2719=BeachEntered
```

Only `BeachEntered` binds to cell 2719. `RaidGone` runs on the general
trigger list and watches team type 0. Destroying a team is **not** the same
as having its members leave the map. The two orders above do not direct a
team off the map, so do not expect crossing the column to award victory.
For a mission using `RaidGone`, arrange a separate evacuation by a team of
that type. Inserting a new team type before `SovietRaid` would also require
updating both triggers' team references.

### 1.8 Limits and gaps that motivate the proposal

- Fixed global capacity: `Scen.GlobalFlags[30]`, no names, no initial values,
  no clear distinction between global and per-house state.
- One mission timer for the whole scenario; all time actions are expressed in
  tenths of a minute and are silent about stopped/running state.
- Two events and two actions per trigger; no reusable condition groups; no
  negation; no named events or parameters beyond a union.
- Attachment inferred from event ID; `TEVENT_ANY` has every attachment bit and
  no pending check; object/cell attachments require pointing from map data;
  map/house/general lists are built automatically; `ATTACH_TEAM` is unused.
- Level tests can fire repeatedly on persistent triggers (low power, credits,
  building exists, thieved, discovered) and are not edge-triggered.
- No explicit event persistence or cooldown; persistence is a three-way
  trigger mode (`volatile`, `semi-persistent`, `persistent`). `SEMIPERSISTANT`
  counts object/cell attachments, not logical subjects.
- No region or zone authoring; waypoints are the only named locations; cells
  are numeric and bounds checks are absent in several actions/missions.
- No objectives, no per-player state, no message keys, no team-order data
  tables, no typed references to teams/triggers/variables, no dry-run
  validation. Several actions are stubs and several paths can crash on a null
  team/trigger.
- `Rule.TriggerMax=60`, `Rule.TrigTypeMax=80`, `Rule.TeamMax=60`,
  `Rule.TeamTypeMax=60` by default (`rules.cpp`); are configurable through
  `[Maximums]`. Exceeding a heap does not produce a map diagnostic.
- `SpawnHouses` can rewrite legacy scripts after map load, but only for
  spawn houses and only by mutating the same legacy records. There is no
  general validation or migration layer.

These gaps are the acceptance baseline for the proposed design: a new map must
be able to express the same example and much more without numeric IDs, without
attachment guesswork, and without changing the interpretation of any existing
map.

## 2. Proposed design: Mission Script 2 (MS2)

### 2.1 Goals and non-goals

Goals:

1. Let a mapper describe missions with named things: regions, tagged objects,
   houses, teams, variables, timers, objectives, messages and rules.
2. Keep mission logic declarative. There are no user expressions, functions,
   code blocks or embedded language. Fields are validated against a fixed
   catalogue; the same catalogue drives runtime, validator and editor forms.
3. Make evaluation, lifecycle, save state and multiplayer behaviour explicit
   and testable before adding new content.
4. Be strictly opt-in. A map with no `[MS2]` section is parsed and run exactly
   as today. Existing IDs, files and saves are not renumbered or rewritten.
5. Remove the legacy failure modes from new maps: no numeric references, no
   attachment inferred from an event ID, no accidental auto-fire, no silent
   missing-target dereference.

Non-goals: a general-purpose programming language, arbitrary arithmetic
expressions, user callbacks, file/network access, runtime string evaluation,
replacing legacy triggers, or changing existing map data. MS2 rules describe
what should happen when the simulation reaches a state; team order sets are
bounded domain-specific lists, not scripts.

### 2.2 Opt-in and namespaces

MS2 is enabled only when the map contains:

```ini
[MS2]
Version=1
```

`Version` is mandatory. An unsupported version, a malformed `[MS2]` section or
a failed MS2 validation is a load error for that map (and never a partially
armed script). Maps without `[MS2]` skip the entire feature and keep the legacy
path. A map may contain both legacy sections and MS2 sections; both run in the
same simulation. They share world objects, but MS2 variables, timers, messages
and objectives are separate from `Scen.GlobalFlags` and
`Scen.MissionTimer` in v1. Only the game result (win/lose), map effects and
world ownership cross the boundary. A later phase may add explicit bridge
actions; implicit sharing is deliberately avoided.

Naming rules: identifiers are case-insensitive ASCII
`[A-Za-z_][A-Za-z0-9_]*`, at most 63 characters, unique within their kind.
References are names, never ordinals. Durations are integer simulation seconds;
the runtime converts once with `TICKS_PER_SECOND` (15 at dfd6a58). A section
ending in a name has the form `[MS2.<Kind>.<Name>]`; the body's own name is
repeated in the index section so the editor can enumerate the kind without
scanning unrelated sections.

Top-level sections:

| Section | Purpose |
| --- | --- |
| `[MS2]` | `Version`, feature opt-in |
| `[MS2.Variables]` | name = `Scope=..., Initial=..., Min=..., Max=...` |
| `[MS2.Timers]` | name = `Seconds=..., Start=Manual|Scenario, Visible=yes|no` |
| `[MS2.Regions]` | index of region names |
| `[MS2.Region.<Name>]` | `Shape.N = Rect x,y,w,h` or `Cells c,c,...` or `Waypoints n,n,...` |
| `[MS2.Tags]` | name = `Cell=x,y` (anchor of one pre-placed object) |
| `[MS2.Teams]` | index of team names |
| `[MS2.Team.<Name>]` | owner, origin, members, limits, flags and order set |
| `[MS2.OrderSets]` | index of reusable team order sets |
| `[MS2.OrderSet.<Name>]` | numeric keys `01`, `02`, ... for ordered steps |
| `[MS2.Objectives]` | index of objective names |
| `[MS2.Objective.<Name>]` | title, text, owner display, kind and initial state |
| `[MS2.Messages]` | message key = one-line display text |
| `[MS2.Rules]` | index of rule names; index order is declaration order |
| `[MS2.Rule.<Name>]` | `For`, `When`, `Condition.N.*`, `Action.N.*`, lifecycle, priority |

Regions are immutable sets of playable cells resolved at load. Coordinates in
`Rect`, `Cells` and tag/object anchors are absolute map cell coordinates (the
same cell numbers used by `[CellTriggers]`; `cell = x + 128*y`), clipped to the
playable map. A `Rect` uses `x,y,w,h` cell coordinates; `Cells` is a
comma list of cell numbers; `Waypoints` is a comma list of waypoint numbers
resolved through `Scen.Waypoint`. The union of all `Shape.N` entries is the
region. Empty regions, cells outside the map and duplicate region names are
errors. An object's location for region tests is its centre cell (not every
cell of a building footprint).

A tag resolves at load to the one pre-placed object whose anchor is `x,y`.
Zero objects, more than one live object at that anchor, or a tag pointing at a
cell trigger is an error. The tag follows the object's identity if it moves;
if the object dies the tag becomes dead, conditions requiring it are false and
actions targeting it are skipped and logged. Tags do not automatically retarget
to a replacement building.

Variables are signed 32-bit integers. `Scope=Global` has one value;
`Scope=House` has one value per live house. `Initial` defaults to `0`;
`Min`/`Max` default to the full 32-bit range. Arithmetic clamps to the bounds
using a wider intermediate. Variables are saved by default. A house-scoped
variable reference uses the rule's `For` house unless the field or action names
`House` explicitly.

Timers are declared and named. `Start=Manual` is the default; `Start=Scenario`
starts at scenario start. `Seconds` is converted to ticks exactly. A timer is
started, stopped, set, extended or shortened only by MS2 actions; it is not the
legacy mission timer. `Visible=yes` may reuse the existing mission-timer HUD
for one timer; multiple visible timers require the objective HUD work and are
not part of Phase 1.

### 2.3 Rules: the declarative core

A rule has one `For` context (a concrete house, or a house group such as
`Players`), a condition group (`When=All` by default, or `Any`), and an ordered
list of actions. There is no implicit attachment. Each condition and action
names the region, tag, house, team or variable it concerns.

```ini
[MS2.Rules]
BeachContact = Rule

[MS2.Rule.BeachContact]
For = Players
When = All
Condition.1.Type = RegionOccupied
Condition.1.Region = Beach
Condition.1.House = Players
Condition.1.Min = 3
Fire = Once
Priority = 100
Action.1.Type = StartTimer
Action.1.Timer = ReinforcementClock
```

Field rules:

- `For` is optional when every condition/action supplies its own house and no
  house-scoped variable is used. House fields accept a concrete house name
  (`Greece`, `USSR`, `Multi1`, ...) or the filters `Players` (human houses),
  `Allies`/`Enemies` (relative to `For`), and `Any` (all houses). In single
  player `Players` is the player house; in co-op it is all human houses.
- `Condition.N.Type` and `Action.N.Type` are catalogue names. `N` is a
  positive integer; entries execute in numeric order. Duplicate numbers,
  missing required fields, unknown fields and wrong field types are errors.
- `When=All` means every condition must hold; `When=Any` means at least one
  must hold. `Condition.N.Not=yes` negates a **level** condition only. An edge
  condition cannot be negated because "the event did not happen" is not a
  well-defined edge.
- Conditions have a catalogue kind: **Edge** reacts to notifications produced
  in the current tick; **Level** is sampled from the current simulation
  snapshot. An edge latching for a rule is independent per condition instance;
  two rules can both observe the same timer expiry or destruction.
- `Fire=Once` is the default: the rule starts armed, fires at most once, and
  remains disarmed until `RearmRule` targets it. `Fire=Repeat` allows firing
  again after `CooldownSeconds` (default `0`). Edge notifications arriving
  during a cooldown are discarded for that rule. A still-true level condition
  fires when the cooldown ends. `Start=Disabled` makes a rule ineligible until
  `EnableRule`.
- `Priority` is an integer, higher first. Ties break by position in
  `[MS2.Rules]` (declaration order), then by numeric condition/action order.
  Priority affects only scheduling, never condition truth.
- Actions that fail at runtime (dead tag, missing unit, no transport) are
  recorded as skipped; the rule still consumes a Once fire. Statically
  detectable failures (unknown name, wrong owner/type) are validation errors,
  not runtime surprises.

### 2.4 Proposed condition catalogue (prioritized)

Arguments are named fields. "House" means optional when `For` supplies it.
`Class` is `Any|Infantry|Unit|Aircraft|Building|Vessel`. `Type` is a valid
`IniName` from the corresponding RA1 type table, resolved at validation, never
a numeric type index. `By` is an optional actor house/group filter.

| Priority | Name | Kind | Fields | Semantics |
| --- | --- | --- | --- | --- |
| P0 | `RegionEntered` | Edge | `Region`, `House`, `Class?` | A matching live object's centre cell enters the region from outside. Initial presence on the first armed tick counts as entry exactly once. |
| P0 | `RegionOccupied` | Level | `Region`, `House`, `Class?`, `Min?`, `Max?` | Count matching live objects whose centre is in the region; true when within bounds (default `Min=1`). |
| P0 | `RegionClear` | Level | `Region`, `House`, `Class?` | Shorthand for `RegionOccupied` with `Max=0`; true when no matching live object is in the region. |
| P0 | `ObjectDestroyed` | Edge | `Tag`, `By?` | The tagged object died this tick (any damage, sell, or script destruction; `By` is the credited house when known). |
| P0 | `ObjectCaptured` | Edge | `Tag`, `By?` | The tagged object's owner changed; `By` filters the new owner. |
| P0 | `ObjectOwnedBy` | Level | `Tag`, `House` | The tagged object is alive and currently owned by a house matching `House`. |
| P0 | `ObjectCount` | Level | `House`, `Class?`, `Type?`, `Min?`, `Max?` | Counts live owned objects, optionally by class/type. Completed buildings only; units in transports/limbo are excluded. |
| P0 | `CreditsAtLeast` | Level | `House`, `Amount` | `Available_Money() >= Amount`. |
| P0 | `VariableCompare` | Level | `Variable`, `Op`, `Value` | Integer comparison: `eq`, `ne`, `lt`, `le`, `gt`, `ge`. For a house-scoped variable, uses `For` or an explicit `House`. |
| P0 | `TimerExpired` | Edge | `Timer` | The named timer transitioned to zero while active this tick. |
| P0 | `ObjectiveState` | Level | `Objective`, `State` | Objective is `Hidden`, `Active`, `Complete` or `Failed`. |
| P0 | `TeamCount` | Level | `Team`, `Min?`, `Max?` | Counts live team instances of that team type with at least one member; `Min=1` means a team exists. |
| P0 | `AllDestroyed` | Level | `House`, `Category` | No owned objects remain in `Buildings`, `Units` (ground/infantry), `Aircraft`, `Vessels` or `All`. Unlike legacy event 11, `All` includes aircraft and vessels. |
| P0 | `RuleFired` | Level | `Rule` | The named rule has fired at least once since scenario start, including while disabled. |
| P1 | `PowerBelow` | Level | `House`, `Percent` | House power fraction is below `Percent/100`; `100` covers legacy low power. |
| P1 | `ObjectHealthBelow` | Edge | `Tag`, `Percent` | Tagged object crosses from at-or-above to below `Percent` of max strength; fires once per crossing. |
| P1 | `SpyInfiltrated` | Edge | `Tag` or `BuildingType`, `By?` | A spy enters the target building. |
| P1 | `Thieved` | Edge | `House`, `By?` | A thief steals credits from the house; unlike legacy event 3 this is an edge. |
| P1 | `SuperweaponFired` | Edge | `House`, `Special` | The named RA1 special weapon was fired by the house. |
| P1 | `CratePickedUp` | Edge | `House?`, `By?` | A crate was picked up by a matching house. |
| P1 | `TeamLeftMap` | Edge | `Team` | A live team of that type left the map empty; destruction does not satisfy it. |
| P1 | `AllBridgesDestroyed` | Level | none | The map's live bridge count is zero, including at scenario start. |
| P1 | `TagExists` | Level | `Tag` | The tag currently resolves to a live object. |
| P2 | `Allied` / `AtWar` | Level | `House`, `Other` | Diplomatic relation between `House` and `Other`. |
| P2 | `RandomChance` | Edge (evaluated on armed tick) | `Percent`, `Stream` | Deterministic draw from a named saved RNG stream, used only when a rule is otherwise due. |

Every condition is evaluated as a pure read of the simulation snapshot. No
condition may move an object, play a sound, reveal shroud, show text or read
wall-clock time. `ObjectCount`, region membership and `CreditsAtLeast` are
examples of level tests: they do not depend on an event having been dispatched.

### 2.5 Proposed action catalogue (prioritized)

Actions are commands. World-changing actions are ordered and deterministic;
presentation-only actions are queued to the presentation side and never feed
back into simulation state.

| Priority | Name | Fields | Semantics |
| --- | --- | --- | --- |
| P0 | `SetVariable` | `Variable`, `Value`, `House?` | Set to `Value`, clamped to declared bounds. |
| P0 | `AddVariable` | `Variable`, `Delta`, `House?` | Add `Delta`, clamped to bounds. |
| P0 | `SetObjective` | `Objective`, `State` | Transition an objective. Terminal states cannot be reopened in v1; a later change to a terminal objective is rejected and logged. |
| P0 | `StartTimer` / `StopTimer` | `Timer` | Start an idle timer (no-op at zero) / stop it preserving its value. |
| P0 | `SetTimer` | `Timer`, `Seconds` | Set and start; `Seconds=0` stops immediately. |
| P0 | `AddTimer` | `Timer`, `Seconds` | Extend (positive) or shorten (negative, clamped at zero); keeps running state. |
| P0 | `Message` | `Message`, `House?` | Show the named `[MS2.Messages]` text to the players of `House` (default `Players`); text is display-only. |
| P0 | `PlaySound` / `PlaySpeech` / `PlayMusic` | `Sound` / `Speech` / `Theme` | Queue an existing RA1 sound, EVA speech or theme by validated symbolic name. |
| P0 | `Win` / `Lose` | `House` | End the game for the matching side. `House=Players` wins/loses all human players together, matching co-op semantics. |
| P0 | `CreateTeam` | `Team` | Create an empty team instance; it recruits free matching units under normal team rules. |
| P0 | `ReinforceTeam` | `Team` | Spawn a full team at the team type's origin/owner and run its order set. This replaces the ambiguity between legacy Create Team and Reinforcement. |
| P0 | `DestroyTeam` | `Team`, `Mode=Disband|Kill` | `Disband` removes team objects and releases members (legacy behaviour); `Kill` removes the members too. |
| P0 | `EnableRule` / `DisableRule` | `Rule` | Toggle eligibility. Takes effect at the next evaluation; does not rearm a fired `Once` rule. |
| P0 | `RearmRule` | `Rule` | Reset a `Once` rule to armed. |
| P0 | `RevealRegion` | `Region`, `House?` | Reveal the region's cells for the target human house(es). |
| P0 | `RevealMap` | `House?` | Reveal the whole map for the target human house(es). |
| P0 | `GiveCredits` | `House`, `Amount` | Add credits (negative subtracts, clamped at zero). |
| P0 | `DestroyObject` | `Tag` | Destroy the tagged object; if it is a building, the normal destruction path applies. |
| P1 | `SetTeamOrders` | `Team`, `OrderSet` | Replace the current orders of live team instances of that type. |
| P1 | `ChangeOwner` | `Tag`, `To` | Change one tagged object's owner, with normal capture side effects. |
| P1 | `Ally` / `DeclareWar` | `House`, `Other` | Set a one-way/two-way relation between `House` and `Other`; host map decides both directions in v1. |
| P1 | `GrantSuperweapon` | `House`, `Special`, `Mode=Once|Recharge` | Enable a special weapon for the house. |
| P1 | `FireSuperweapon` | `House`, `Special`, `Target=Region|Tag|Cell` | Fire an already available superweapon at a validated target. |
| P1 | `DropZoneFlare` | `Waypoint` or `Region` | Place the existing drop-zone smoke animation. |
| P1 | `PlayMovie` | `Movie` | Single-player only; rejected in multiplayer because pausing one peer breaks lockstep. |
| P2 | `GrowShroud` | `House?` | One shroud step, explicit target house instead of implicit `PlayerPtr`. |
| P2 | `EvacuateCivilians` | none | Trigger the existing evacuation state explicitly. |

Where an operation names two houses, the fields are `House` and `Other` so
that field names stay unique within one operation.

Presentation actions (`Message`, sound/speech/music, reveal, movie) are
restricted by a validation rule: they cannot carry world state and are not
allowed as conditions. `Win`/`Lose` are simulation results; they happen in the
action phase, so all peers reach them at the same tick.

### 2.6 Proposed team orders (prioritized)

A team type's `Orders` field names one order set. An order set is a bounded
list of steps with numeric keys and no expressions. Step fields are
`Key=Value` tokens separated by single spaces. `Goto Step=NN` is the only
control flow; it must target an existing step and is bounded by the per-tick
step limit. Every team instance stores its current step and wait/cooldown
state, and all of it is saved.

Team body fields: `Owner` (concrete house), `Origin` (`Home` or
`Waypoint=<n>`), `Members` (comma list `Type:Count`, at most 16 entries),
`Max`, `Priority`, `Flags` (`Recruitable`, `Prebuilt`, `Autocreate`, `Suicide`,
`RoundAbout`), and `Orders`. Members use RA1 type names, not numeric indices.
`Max` is enforced for runtime `CreateTeam`/`ReinforceTeam`; scenario-start
instantiation follows the same rule. `Origin=Home` maps to `WAYPT_HOME` (98).

| Priority | Order | Arguments | Meaning |
| --- | --- | --- | --- |
| P0 | `Move` | `Region=<name>` or `Waypoint=<n>`, `Formation?` | Move the team to a region (deterministic nearest/centre cell) or waypoint, using a named RA1 formation. Step advances on arrival or when the destination is unusable (logged). |
| P0 | `Attack` | one of `Quarry=<name>`, `Region=<name>`, `Tag=<name>` | Attack matching quarry, enemies in a region, or a tagged object. Step advances when no target remains. |
| P0 | `Guard` | `Region=<name>`, `Seconds=<n>` | Hold/regroup in the region for the specified simulation seconds. |
| P0 | `Patrol` | `From=<region>`, `To=<region>` | Alternate between regions, engaging threats; runs until stopped or replaced. |
| P0 | `Wait` | `Seconds=<n>` | Hold position for simulation seconds; advances on timeout. |
| P0 | `Stop` | none | Stop members and complete the order set. |
| P0 | `Hunt` | none | Put all members into hunt mode; step completes when no hunting target remains. |
| P0 | `Deploy` | none | Deploy MCVs / unload minelayers; advances when finished. |
| P0 | `Unload` | none | Unload passengers and loaner transports; advances when finished. |
| P0 | `Load` | none | Load non-transport members into a transport member; advances when loaded or no transport exists. |
| P0 | `Retreat` | `Region=<name>` | Move members to the region and leave the team order set when they arrive. |
| P0 | `Goto` | `Step=<nn>` | Continue at the named step. Backward jumps must have a Wait, Guard, or terminal step on the cycle; validate that the set can terminate or is explicitly `Loop=yes`. |
| P1 | `Capture` | `BuildingTag=<name>` | Send engineers/users to capture the tagged building. |
| P1 | `Spy` | `BuildingTag=<name>` | Send a spy into the tagged building; replace the legacy waypoint-cell guessing. |
| P1 | `Escort` | `Tag=<name>` | Follow a tagged object, not a nearest-friendly heuristic. |
| P1 | `Harvest` | `Region=<name>` | Harvest in a region and return to the nearest refinery. |
| P1 | `Repair` | `BuildingTag=<name>` | Send a repair unit/engineer to the tagged building. |
| P1 | `Follow` | `Team=<name>` or `Tag=<name>` | Follow a named team instance or tagged object. |

`Attack Quarry` uses the same RA1 quarry names as the editor
(`Anything`, `Buildings`, `Harvesters`, `Infantry`, `Vehicles`, `Factories`,
`Defense`, `Threat`, `Power`, `Fakes`), each validated against the existing
enum. The legacy `QUARRY_VESSELS` hole is not carried forward unless the engine
implements vessel targeting first. `Formation` uses `None`, `Tight`, `Loose`,
`WedgeN/E/S/W`, `LineNS`, `LineEW`, matching the existing nine `FormationType`
values.

### 2.7 Objectives

An objective is player-facing state with a stable name:

```ini
[MS2.Objectives]
HoldBeach = Objective

[MS2.Objective.HoldBeach]
Kind = Primary
For = Players
Title = Hold the beach
Text = Keep the landing force alive until the bridge is secured.
Initial = Active
```

Fields: `Kind=Primary|Secondary|Bonus`, `For` (display houses), `Title`,
`Text`, `Initial=Hidden|Active|Complete|Failed` (default `Hidden`). Rules change
state with `SetObjective`; conditions can read `ObjectiveState`. Terminal states
(`Complete`, `Failed`) are final in v1. Objectives are not a new engine
concept: the existing message system can display changes in Phase 1, and a
compact objective overlay can be added later from the same saved state. The
state machine, save/load and event semantics do not depend on the overlay.

### 2.8 Evaluation, lifecycle and ordering semantics

**Load/compile.** Parse `[MS2]`, resolve names in a fixed pass order: regions
and tags (map/object dependent), variables, timers, messages, objectives,
order sets, team types, rules. Every reference is resolved before the first
simulation tick. Regions, tags and messages are immutable after compile.
Variables, timers, objectives, rule arming and team order cursors are mutable
state.

**Tick phases.** Legacy `LogicClass::AI` and `HouseClass::AI` run in their
current order. MS2 runs once per simulation tick at a single fixed point after
all object and house updates, before networking/render snapshot export:

1. Drain the tick's ordered notification buffer (object entered region/left,
   destroyed, captured, entered building, timer expiry, team left map). Each
   notification is tagged with the producing subject and tick.
2. Snapshot all simulation reads used by conditions. Evaluate armed rules in
   deterministic order (priority descending, then `[MS2.Rules]` declaration
   order). A rule is due when its `When` group is satisfied against the
   snapshot plus the notification buffer. A `Once` rule that is due is marked
   due and disabled for future ticks only in step 4's commit.
3. Collect all due rules and their ordered action lists. Do not apply actions
   while conditions are still being evaluated.
4. Execute the collected actions in the same deterministic rule order, action
   number order. Variable/timer/objective/rule-state changes become the new
   state immediately for the next tick. World commands (spawn, destroy, move,
   owner change) are appended to the tick command queue and applied in that
   order at the end of the MS2 phase. Presentation actions are copied to a
   display queue; they never enqueue simulation commands.
5. Clear the notification buffer, clear one-tick latches, advance cooldowns by
   one tick, and publish the save snapshot.

Consequences, which the tests must enforce:

- State set by an action in tick N is not visible to conditions in tick N; a
  rule that depends on it is evaluated in tick N+1. There are no same-tick
  cascades, so rule order cannot produce a hidden feedback loop.
- If several rules are due from the same edge notification, all run in the
  deterministic order above and each sees the same pre-action snapshot.
- An edge notification produced during a tick where a rule is disabled, already
  fired (`Once`), or cooling down is consumed without arming that rule. Edge
  notifications never accumulate across ticks; only persistent state and the
  explicit `Once` arming state survive a save.
- A level condition does not need an event notification. A repeat rule with
  only level conditions and no cooldown is a validation warning because it can
  execute every tick by design.
- A rule whose `Condition.N.Not=yes` negates a level test reads the pre-action
  snapshot. Edge negation is rejected at compile time, as in 2.3.
- Timers tick once per simulation tick only while started. `TimerExpired` is a
  one-tick notification on transition to zero. A timer at zero does not repeat
  every tick. Loading a save preserves active/stopped state, remaining ticks
  and whether expiry was already notified.
- `Win`/`Lose` set the same result flags as legacy actions but execute in the
  action phase, and are saved with the session result. `House=Players` uses
  the co-op rule: all human houses win or lose together. A map may not mix
  per-player and group win/lose actions for the same side without validation
  warning.
- Objectives are terminal on first entry to `Complete`/`Failed`. `SetObjective`
  to a different terminal state is rejected and logged. `Hidden` is only an
  initial state; once active, rules must use `SetObjective` explicitly.

### 2.9 Determinism, multiplayer, co-op and saves

**Determinism.** All MS2 evaluation is integer/boolean and tick based. No
floating point, wall-clock, unordered container iteration, pointer value,
locale or host UI state participates. Names are resolved to integer handles at
load in a fixed pass; iteration follows declaration/insertion order, never
hash order. Any random source is an explicit named stream with a saved 32-bit
state; core v1 has no random conditions or actions. Presentation actions are
the only branches allowed to consult local display state, and they cannot
write simulation state.

**Lockstep.** Every peer loads the same map and the same validated compile
result. Map digest covers the complete INI including `[MS2]` so a peer with a
different script is rejected before the match, not discovered at the first
divergent tick. The engine does not rerun rules locally on the host only.
`Players` is derived from the synchronized human-house list, not from
`PlayerPtr`. No MS2 condition uses `PlayerPtr`, `Session.Type`, local options
or `Frame` outside the simulation tick. `Visible` timers and objective text
are display projections of synchronized state. A changed save/load or co-op
test must compare action hashes across peers and across reload.

**Co-op.** `[Basic] IsCoopMode=yes` remains the opt-in. MS2 uses the existing
`Uses_Solo_Logic()` semantics and `Players` means all human houses in the map.
Team `Owner` must be a concrete house; use separate teams if two humans need
separate reinforcement teams. `SpawnHouses.Resolve_Scripts` does not need to
rewrite MS2 names; the MS2 compiler resolves spawn aliases through the same
house resolver and, if a referenced house is absent, either reports a
validation error (default) or drops that rule deterministically
(`MissingHouse=Ignore` proposed per rule). This is stricter than legacy
silent neutralisation. Objectives and results shared by `Players` are
identical on every peer; if one human disconnects, the synchronized human-house
list used by `Players` must be updated by the same rule on every peer.

**Saves.** Add an optional versioned MS2 chunk after `Scen` and before or
alongside the existing heap blocks. It stores: schema/catalog version, map
digest, rule armed/disabled/fired and cooldown state, variables, timers,
objective states, team order cursors, RNG stream states, and no transient
notification buffer. Saves are accepted only when the map digest and MS2
version match; otherwise they are refused with a clear message rather than
partially loading. Existing saves without the chunk load through the legacy
path. The legacy heap layout for teams/triggers is untouched when MS2 is not
enabled. MS2 must not depend on pointer values in its saved records.

Saving is only allowed at a tick boundary (after phase 5). That makes the
in-tick notification buffer and due set transient by construction. Loading
continues at the next tick with exactly the saved state.

### 2.10 Backward compatibility and limits

- No legacy enum value, section name, entry layout, default or evaluation
  order changes. New legacy event/action IDs, if ever added, append after the
  current last enum; their names and argument needs must be documented and
  tested. Existing IDs are never renumbered. The proposed catalogue uses names
  and its own version, so it does not consume legacy IDs.
- Files without `[MS2]` follow the current code path. Files with `[MS2]` are
  compiled as a unit; a bad MS2 file never runs half the new script and never
  falls back to legacy interpretation of the same sections. Legacy sections in
  a mixed map continue to run, with this documented order: legacy logic/house
  evaluation first, MS2 phase second, MS2 world commands third. No implicit
  variable or trigger sharing.
- Legacy `Rule.TriggerMax`, `TrigTypeMax`, `TeamMax`, `TeamTypeMax` limits do
  not cap MS2. MS2 gets separate, checked limits. If the runtime cannot
  allocate enough compiled objects, the map fails validation/load with a clear
  diagnostic; it does not silently drop a rule.
- Proposed v1 caps, enforced by validator and loader: 256 rules, 32 conditions
  and 32 actions per rule, 64 regions, 256 cells after expansion per region,
  64 tags, 32 variables, 32 timers, 64 objectives, 64 team types, 64 messages,
  64 order sets, 64 steps per order set, 16 member entries per team, and 4
  actions per order step. Caps are data in the catalogue, exported to the
  editor; a future version may raise them only with a version bump.

### 2.11 Validation and editor

The catalogue is the single source of truth: every condition, action, order,
field, type, required/optional flag, cap and applicability constraint lives in
one machine-readable table. Runtime registration, the map validator and the
editor forms all read that table. This avoids the legacy situation where the
editor's `FAData.ini` names, engine enum names and map values can drift.

Validation runs before simulation and produces structured diagnostics with
map path, section, key, offending value and expected type/catalogue entry.
Errors (fail load) include: unknown version, duplicate names, unresolved
references, wrong reference kind, missing/extra fields, bad numeric bounds,
empty region, out-of-map cell or waypoint, missing current waypoint for a
shape, tag with zero/ambiguous objects, unknown house/type/sound/theme/movie,
wrong attachment subject, negated edge, unknown objective state, terminal
objective transition, illegal formation/quarry, order `Goto` outside the set,
rule condition/action count over cap and `Once` rule with no possible trigger
(no edge and only impossible constant state). Warnings (load allowed, editor
and build report show them) include: repeat rule with level-only conditions and
zero cooldown, unreachable rule, rule that can only be enabled by itself,
no-op-ish redundant condition, missing `For` when multiple house groups are
used, and a visible timer without display support.

The in-editor experience should be generated from the catalogue: dropdowns for
kinds/types/houses/regions/tags/teams/rules/objectives, add/remove condition
and action rows, inline reference existence checks, region highlight on the
map, tag anchor picking, an objective/message preview, and a "validate map"
command that reports warnings before launch. Manual INI editing remains fully
supported; the schema is readable without the editor and is documented in
this repository. The editor never needs to parse arbitrary expressions because
there are none.

### 2.12 Integration points in RedAlert1-NG

No code is changed here, but the implementation surface is deliberately
narrow:

- New MS2 module (catalogue, compiler, runtime state, validator) next to the
  existing scripting files. Existing `tevent.*`, `taction.*`, `trigtype.*`,
  `trigger.*`, `teamtype.*` and `team.*` remain the legacy engine.
- `ScenarioClass::Read_INI`: after house resolution and existing map/object
  load, compile MS2 once. Run MS2 validation before allowing the scenario to
  start. Use the same `HousesType` resolver as `SpawnHousesClass` for aliases.
- `LogicClass::AI`: single call to the MS2 tick phase at the defined point;
  notification hooks at `FootClass` cell entry/region crossing, `TechnoClass`
  damage/death/discovery, `InfantryClass` spy entry, `UnitClass` capture/thief
  and team removal, and bridge/global changes. Hooks only enqueue immutable
  notifications; they do not run rules inline.
- `DisplayClass::Read_INI`, `BuildingClass`, `UnitClass`, `InfantryClass`,
  `VesselClass`, `TerrainClass`: no change to existing trigger attachment.
  MS2 tags resolve from object positions after those loaders; object sections
  do not need a new field in v1.
- `saveload.cpp`: optional versioned MS2 chunk with digest, written and read
  only for MS2 maps. `ioobj.cpp` pointer coding stays legacy-only.
- `spawnhouse.cpp`: use house alias resolution for MS2 owner references;
  do not mutate MS2 rules by setting event IDs to NONE.
- `session.cpp`/map digest: include `[MS2]` bytes in the synced map identity.
- Presentation: message/objective/sound queues feed existing message, sound
  and HUD paths; no presentation call is made while evaluating conditions.
- Rules/INI docs and the map editor import/export: catalogue export, editor
  schema, and an optional converter that reports (does not silently rewrite)
  legacy triggers. No conversion is required for compatibility.

### 2.13 Worked proposed example: "Bridgehead"

This example is self-contained at the scripting level. It assumes the map has
60x40 playable cells at `[Map] X=1, Y=1, Width=60, Height=40`, a human Greece
player, a USSR computer house, waypoint 98 (`Home`) near the player base, and
one pre-placed USSR building at cell anchor `(50,12)`. `E1` and `E3` are
existing RA1 type names. Names in references can be reordered without
rewriting any numeric field.

```ini
[MS2]
Version=1

[MS2.Variables]
BridgeSecured = Scope=Global, Initial=0, Min=0, Max=1
HQCaptured = Scope=Global, Initial=0, Min=0, Max=1

[MS2.Timers]
ReinforcementClock = Seconds=180, Start=Manual, Visible=no

[MS2.Regions]
Beach = Region
Bridge = Region
[MS2.Region.Beach]
Shape.1 = Rect 18,24,6,4
[MS2.Region.Bridge]
Shape.1 = Rect 34,20,2,2
Shape.2 = Cells 2722,2723

[MS2.Tags]
ForwardHQ = Cell=50,12

[MS2.Teams]
Relief = Team
SovietCounter = Team

[MS2.Team.Relief]
Owner = Greece
Origin = Home
Members = E1:4,E3:2
Max = 1
Priority = 9
Flags = Recruitable, Prebuilt, Reinforcable
Orders = HoldBeach

[MS2.Team.SovietCounter]
Owner = USSR
Origin = Home
Members = E1:4,E3:2
Max = 1
Priority = 7
Flags = Recruitable, Prebuilt
Orders = CounterAttack

[MS2.OrderSets]
HoldBeach = OrderSet
CounterAttack = OrderSet

[MS2.OrderSet.HoldBeach]
01 = Move Region=Beach Formation=Tight
02 = Guard Region=Beach Seconds=300
03 = Stop

[MS2.OrderSet.CounterAttack]
01 = Move Region=Beach Formation=WedgeN
02 = Attack Region=Beach
03 = Goto Step=01

[MS2.Objectives]
HoldBeach = Objective
SecureBridge = Objective

[MS2.Objective.HoldBeach]
Kind = Primary
For = Players
Title = Hold the beach
Text = Keep the landing force alive until the bridge is secured.
Initial = Active

[MS2.Objective.SecureBridge]
Kind = Primary
For = Players
Title = Secure the crossing
Text = Hold the bridge and capture the Forward HQ.
Initial = Hidden

[MS2.Messages]
BeachHeld = Beachhead established. Secure the bridge.
BridgeTaken = Bridge secured. Hold until relief arrives.
HQCaptured = Forward HQ captured.
ForwardHQLost = The Forward HQ was destroyed. Mission failed.
ReliefArrived = Relief force is landing.
CounterAttack = Soviet counterattack incoming.
MissionWon = Bridgehead secured. Mission complete.

[MS2.Rules]
BeachContact = Rule
BridgeSecured = Rule
ForwardHQCaptured = Rule
ForwardHQLost = Rule
BringRelief = Rule
LaunchCounter = Rule
MissionWon = Rule

[MS2.Rule.BeachContact]
For = Players
When = All
Condition.1.Type = RegionOccupied
Condition.1.Region = Beach
Condition.1.House = Players
Condition.1.Min = 3
Fire = Once
Priority = 100
Action.1.Type = SetObjective
Action.1.Objective = SecureBridge
Action.1.State = Active
Action.2.Type = StartTimer
Action.2.Timer = ReinforcementClock
Action.3.Type = Message
Action.3.Message = BeachHeld

[MS2.Rule.BridgeSecured]
For = Players
When = All
Condition.1.Type = RegionOccupied
Condition.1.Region = Bridge
Condition.1.House = Players
Condition.1.Min = 2
Condition.2.Type = RegionClear
Condition.2.Region = Bridge
Condition.2.House = Enemies
Fire = Once
Priority = 90
Action.1.Type = SetVariable
Action.1.Variable = BridgeSecured
Action.1.Value = 1
Action.2.Type = Message
Action.2.Message = BridgeTaken

[MS2.Rule.ForwardHQCaptured]
For = Players
When = All
Condition.1.Type = ObjectCaptured
Condition.1.Tag = ForwardHQ
Condition.1.By = Players
Fire = Once
Priority = 85
Action.1.Type = SetVariable
Action.1.Variable = HQCaptured
Action.1.Value = 1
Action.2.Type = Message
Action.2.Message = HQCaptured

[MS2.Rule.ForwardHQLost]
For = Players
When = All
Condition.1.Type = ObjectDestroyed
Condition.1.Tag = ForwardHQ
Condition.2.Type = VariableCompare
Condition.2.Variable = HQCaptured
Condition.2.Op = eq
Condition.2.Value = 0
Fire = Once
Priority = 80
Action.1.Type = SetObjective
Action.1.Objective = SecureBridge
Action.1.State = Failed
Action.2.Type = SetObjective
Action.2.Objective = HoldBeach
Action.2.State = Failed
Action.3.Type = Message
Action.3.Message = ForwardHQLost
Action.4.Type = Lose
Action.4.House = Players

[MS2.Rule.BringRelief]
For = Greece
When = All
Condition.1.Type = TimerExpired
Condition.1.Timer = ReinforcementClock
Condition.2.Type = VariableCompare
Condition.2.Variable = BridgeSecured
Condition.2.Op = eq
Condition.2.Value = 1
Fire = Once
Priority = 75
Action.1.Type = Message
Action.1.Message = ReliefArrived
Action.2.Type = ReinforceTeam
Action.2.Team = Relief

[MS2.Rule.LaunchCounter]
For = USSR
When = All
Condition.1.Type = TimerExpired
Condition.1.Timer = ReinforcementClock
Condition.2.Type = VariableCompare
Condition.2.Variable = BridgeSecured
Condition.2.Op = eq
Condition.2.Value = 1
Fire = Once
Priority = 70
Action.1.Type = Message
Action.1.Message = CounterAttack
Action.2.Type = ReinforceTeam
Action.2.Team = SovietCounter

[MS2.Rule.MissionWon]
For = Players
When = All
Condition.1.Type = VariableCompare
Condition.1.Variable = BridgeSecured
Condition.1.Op = eq
Condition.1.Value = 1
Condition.2.Type = VariableCompare
Condition.2.Variable = HQCaptured
Condition.2.Op = eq
Condition.2.Value = 1
Condition.3.Type = RegionOccupied
Condition.3.Region = Beach
Condition.3.House = Players
Condition.3.Min = 1
Fire = Once
Priority = 60
Action.1.Type = SetObjective
Action.1.Objective = SecureBridge
Action.1.State = Complete
Action.2.Type = SetObjective
Action.2.Objective = HoldBeach
Action.2.State = Complete
Action.3.Type = Message
Action.3.Message = MissionWon
Action.4.Type = Win
Action.4.House = Players
```

Walkthrough: three player units in `Beach` arm `SecureBridge` and start the
180-second timer. Two player units holding `Bridge` with no enemy in it set
`BridgeSecured`. Capturing the tagged Forward HQ sets `HQCaptured`; destroying
it before capture fails the mission. When the timer expires after the bridge is
secured, both the Greek relief team and the Soviet counter team spawn in the
same MS2 phase (priority 75 before 70), each running its own order set. Once
the bridge remains secured, the Forward HQ is captured and at least one player
unit is in `Beach`, `MissionWon` wins the mission. No rule sees an action
performed in its own tick; each dependency is checked on the following tick.
`Bridge`'s `Cells 2722,2723` are the absolute cells `(34,21)` and `(35,21)`;
`Shape.1` and `Shape.2` are unioned and duplicates are ignored.

### 2.14 Phased implementation plan and acceptance tests

**Phase 0 â€” catalogue and static validator (no runtime changes).** Add the
machine-readable catalogue, parser/compiler, diagnostics and a developer
`--validate-map` path. Acceptance: (a) all positive examples in this document
parse; (b) a negative corpus covers every error class in 2.11 and each reports
section/key/reason; (c) legacy maps without `[MS2]` have an identical parse
result and no new warnings; (d) catalogue export is byte-stable and every
condition/action/order in the tables above has a description and typed field
schema; (e) an `[MS2]` map with one bad reference fails atomically.

**Phase 1 â€” core runtime and opt-in compatibility.** Regions, tags, variables,
timers, message/objective state, level and edge conditions, P0 actions, team
creation/reinforcement with P0 orders, save chunk, co-op `Players`,
presentation queue. Acceptance: (a) `Bridgehead` completes by both win and
loss paths; (b) a legacy fixture map with the same trigger cells fires exactly
as the dfd6a58 baseline, with no MS2 symbols evaluated; (c) a mixed map runs
legacy and MS2 at the documented phase and never cascades within a tick;
(d) `Once` rules do not refire, `Repeat` respects cooldowns, disabled rules
ignore edges, and `RearmRule` works; (e) save at tick N, reload and continue
produces the same action hash as an uninterrupted run; (f) two peers in a
lockstep test produce identical action hashes and reject a map/script digest
mismatch; (g) co-op two-human `Players` win/lose, absent-house and missing
house diagnostics pass; (h) all caps fail with a diagnostic rather than
dropping a rule.

**Phase 2 â€” catalogue depth and team orders.** P1 conditions/actions and P1
team orders, objective overlay or message-only projection as supported,
`SetTeamOrders`, superweapon and bridge conditions, deterministic random
stream if accepted. Acceptance: each new catalogue entry has positive and
negative validation cases and one scripted runtime case; a team order-set
fixture covers arrival, timeout, unreachable destination, `Goto`, interruption
and save mid-order; `AllBridgesDestroyed` is true at scenario start when
appropriate; `PowerBelow`, `SpyInfiltrated`, `Thieved`, `SuperweaponFired` and
`TeamLeftMap` are edges and do not refire while conditions remain true.

**Phase 3 â€” editor, migration and scale.** Generated editor forms and region/tag
picking, optional legacy-to-MS2 report/converter, mixed-map bridge actions if
needed, larger caps under a version bump. Acceptance: editor round-trips every
example without loss and preserves unknown-but-valid future fields only when
the version allows them; converter output is report-only by default and never
changes a legacy file on open; load/runtime test of 256 rules and the declared
caps stays within the simulation tick budget on the reference Debug build;
a map with 1,000 legacy triggers retains the legacy baseline result and the
MS2-only map does not allocate legacy trigger heap records.

The order is deliberate: validation and compatibility first, then a small
runtime with save/multiplayer proof, then breadth, then tooling. No phase
requires a scripting language, and every phase has a test that proves a legacy
map without `[MS2]` is unaffected.

Reviewable gates with stable IDs, dependencies, deliverables and reproducible
review checks are tracked in [map-scripting-milestones.md](map-scripting-milestones.md);
each gate stops for explicit user approval before the next one starts.

### 2.15 Follow-on design documents (MS2 v2, proposed)

The seven sibling documents below specify the proposed MS2 v2 follow-on. They
are design proposals, not implemented behaviour, and use the v1 foundation in
this document unchanged; a map uses v2 only with `[MS2] Version=2`.

| Document | Scope |
| --- | --- |
| [map-trigger-logic.md](map-trigger-logic.md) | Nested AND/OR/NOT condition groups, priorities, fixed and random delays, cooldowns, finite and infinite repetition, `ForceRule` with loop guards, rule groups and folders, difficulty, per-player rules, success and failure actions, determinism. |
| [map-events-and-conditions.md](map-events-and-conditions.md) | Extended edge and level condition catalogue: regions, teams, dwell, proximity, discovery, damage, ownership, production, statistics, transport, session and object state. |
| [map-actions.md](map-actions.md) | Extended action catalogue: spawning, transfer and sale, production and technology, house transfer, playable area, area effects, chronoshift, bridges, statuses, superweapons and multipliers. |
| [map-team-and-ai.md](map-team-and-ai.md) | Team origins, loaded transport spawns, team groups, AI profiles and delays, team-versus-team orders, member transfer, random reinforcement and retasking. |
| [map-variables-and-campaigns.md](map-variables-and-campaigns.md) | Variable operations and comparisons, random streams, clocks, campaign variables, next mission, save and co-op semantics. |
| [map-objectives-and-presentation.md](map-objectives-and-presentation.md) | Objectives, markers, HUD items, message substitution, flash, animation, lighting, cameras, controls and safe cinematics. |
| [map-mission-examples.md](map-mission-examples.md) | Five worked scenarios with typed INI fragments, behaviour and expected tests. |

## 3. References and lessons

Each source below was consulted individually. Links are to the specific
edition or source file; where a project distinguishes editor metadata,
that metadata is named. The lessons are translated to RA1 features in this
proposal, not copied wholesale.

1. **Yuri's Revenge.** Electronic Arts' open-sourced FinalAlert 2 metadata,
   `[EventsRA2]` and `[ActionsRA2]`, marks entries added for Yuri's Revenge
   (events 58-61, actions 130-145) with a trailing YR-only flag, alongside the
   RA2 base table. Source:
   <https://github.com/electronicarts/CNC_TS_and_RA2_Mission_Editor/blob/main/MissionEditor/data/FinalAlert2/FAData.ini>
   (`[EventsRA2]`, `[ActionsRA2]`, `[ParamTypes]`).
   Lesson: additions have stable IDs and per-entry metadata rather than being
   mixed into one anonymous parser; parameter kinds are explicit and shared by
   editor and engine. Translation: MS2 has a versioned catalogue with typed
   fields; if the legacy enumerations ever grow, new IDs append and are
   documented, while MS2 itself uses names and never needs a legacy ID.

2. **Red Alert 2.** The same FinalAlert 2 data shows the RA2 base event/action
   list (events 0-57, including "Any Event" as an immediate spring and
   "Destroyed by anything [not infiltrate]", and actions such as Change House,
   Make Ally, Resize Player View and Create Building At) and the RA2 map
   format's named tags (`MissionEditor/Triggers.cpp` writes a `[Tags]`
   section). Sources:
   <https://github.com/electronicarts/CNC_TS_and_RA2_Mission_Editor/blob/main/MissionEditor/data/FinalAlert2/FAData.ini>
   and
   <https://github.com/electronicarts/CNC_TS_and_RA2_Mission_Editor/blob/main/MissionEditor/Triggers.cpp>.
   Lesson: named tags decouple "which objects are attached" from trigger
   ordering, and typed per-event descriptions reveal semantic traps (for
   example Any Event springs immediately). Translation: MS2 uses explicit tags
   and regions as first-class references and never gives an `Any` event an
   implicit target; `RegionEntered`/`RegionOccupied` replace attachment
   guesswork.

3. **Tiberian Sun.** FinalSun's data table (`FSData.ini`, sections `[Events]`
   and `[Actions]`) records TS local/global variable events (36/37 and 27/28),
   "Comes near waypoint" (34), damage thresholds (38-43), random delay (51),
   credits below (52) and EMP (53), plus a parameter-type table. Source:
   <https://github.com/electronicarts/CNC_TS_and_RA2_Mission_Editor/blob/main/MissionEditor/data/FinalSun/FSData.ini>.
   Lesson: variables divided by scope and threshold/predicate events are far
   more useful than one global flag array; however numeric variable indices
   and editor metadata are easy to drift. Translation: MS2 has named Global
   and House-scoped signed variables, level comparisons and explicit
   `PowerBelow`/health thresholds, with catalogue-driven validation.

4. **Generals: Zero Hour.** EA's released source has the World Builder script
   editor and engine script subsystem: `ScriptDialog.cpp` builds and verifies
   script trees, `ScriptConditions.h`/`ScriptActions.h` define condition and
   action execution interfaces, and `EditAction.cpp` groups actions in a tree
   with typed parameters. Sources:
   <https://github.com/electronicarts/CnC_Generals_Zero_Hour/blob/main/GeneralsMD/Code/Tools/WorldBuilder/src/ScriptDialog.cpp>,
   <https://github.com/electronicarts/CnC_Generals_Zero_Hour/blob/main/GeneralsMD/Code/Tools/WorldBuilder/src/EditAction.cpp>,
   <https://github.com/electronicarts/CnC_Generals_Zero_Hour/blob/main/GeneralsMD/Code/GameEngine/Include/GameLogic/ScriptConditions.h>
   and
   <https://github.com/electronicarts/CnC_Generals_Zero_Hour/blob/main/GeneralsMD/Code/GameEngine/Include/GameLogic/ScriptActions.h>.
   Lesson: script definitions need editor-side grouping, parameter typing and
   verification, not just a runtime switch; conditions and actions deserve
   separate catalogues. Translation: MS2's single catalogue drives editor
   forms, static verification and runtime; mission logic is authored as
   named rule groups instead of opaque lists.

5. **Command & Conquer 3: Kane's Wrath.** The Kane's Wrath World Builder
   distribution and its in-editor help document the map scripting UI built
   around named waypoints and zones, player/team scripts, conditions and
   actions, and objectives; the community World Builder guide documents the
   same editor's waypoint/start-position workflow. Sources:
   <https://kaneswrath.com/download/worldbuilder-kanes-wrath/> (Kane's Wrath
   World Builder) and <https://kaneswrath.com/worldbuilder-installation-manual/>
   (Worldbuilder Guide, waypoint and planting sections). The editor help's
   Scripts/Waypoints/Zones/Objectives sections are the manual reference; no
   claim is made beyond the editor UI names. Lesson: named areas and explicit
   objective state make missions legible to mappers without exposing raw
   coordinates; zones scale better than a single waypoint cell. Translation:
   MS2's immutable regions (rectangles/cells/waypoints) and named objectives
   are directly referenceable by rules, teams and the editor.

6. **OpenRA.** The OpenRA wiki's Mapping page describes `map.yaml` actor
   placement, named actors and rule/trait overrides, and its Conditions page
   describes condition sources (permanent, timed or event-based), condition
   consumers via boolean `&&`/`||` expressions, and `RequiresCondition`.
   Sources: <https://github.com/OpenRA/OpenRA/wiki/Mapping> and
   <https://github.com/OpenRA/OpenRA/wiki/Conditions> (raw wiki text:
   <https://raw.githubusercontent.com/wiki/OpenRA/OpenRA/Conditions.md>).
   Lesson: named map entities plus a small declared condition vocabulary
   compose better than opaque numeric pointers; separate condition production
   from condition consumption. Translation: MS2 regions/tags/teams are named
   compile-time handles, and rules consume only catalogue conditions. MS2 does
   **not** adopt OpenRA's Lua scripting API, which is outside this task's
   constraints.

7. **Ares.** Ares documentation's "Trigger Events" and "Trigger Actions"
   chapters add YR events/actions (for example events 62-76 for EMP, spotlight,
   driver killed, vehicle taken and abduction, and actions 92/93 Firestorm,
   102/104 disable EVA and set group) and define persistent versus
   non-persistent, incidental versus situational events, plus editor support.
   Sources:
   <https://ares-developers.github.io/Ares-docs/new/triggerevents.html> and
   <https://ares-developers.github.io/Ares-docs/new/triggeractions.html>.
   Lesson: event lifetime (does the game remember it?) is independent of
   trigger lifetime and must be specified per event; incidental events need
   ordering rules. Translation: MS2 makes Edge versus Level an explicit
   condition kind, defines per-rule edge latching/cooldowns and one-pass
   ordering, and documents when an event is consumed.

8. **Phobos.** Phobos' "AI Scripting and Mapping" documentation adds
   variable-comparison events (500-535), trigger actions (for example 506 Fire
   Super Weapon at Waypoint, 511 Undeploy Building to Waypoint, 513 Set
   Mission Timer Properties, 610 Set TeamDelays, 611 Set Next Scenario),
   unlimited global/local variables, and script-action ranges (10000-10999,
   12000-12999, 14000-14999, 16003-16005); it warns that maps using some
   features cannot be loaded by vanilla and may be corrupted by tools. Source:
   <https://phobos.readthedocs.io/en/latest/AI-Scripting-and-Mapping.html>.
   Lesson: extensions need sparse/namespaced IDs, variable predicates and
   explicit compatibility warnings; adding range-based IDs forever is fragile.
   Translation: MS2 is opt-in/versioned so vanilla compatibility is explicit,
   uses names rather than allocated numeric ranges, and validation rejects
   features not supported by the current catalogue version.

9. **Vinifera.** Vinifera's "Mapping" documentation adds up to 500 local and
   global signed variables, 32767 waypoints, action `NeedCode` parameter
   descriptors (for example `NeedTeam`, `NeedTrigger`, `NeedTag`,
   `NeedSound`), six-parameter actions, enhanced Text Trigger with variable
   templates, tag persistence on AI deploy, and new trigger events. Source:
   <https://vinifera.readthedocs.io/en/latest/Mapping.html>.
   Lesson: action parameters should say which kind of name they accept, and
   values should survive ownership/deploy transitions. Translation: every MS2
   condition/action field has a declared reference kind and is resolved during
   validation; tags follow object identity; text templates and arbitrary
   string substitution are deliberately left out of v1 logic.

Reference boundary: the nine projects above are design inputs only. RA1's
shipped feature set, entity list, superweapons and movement model remain the
target. Features listed in a reference that do not exist in RA1 (for example
Generals' script folders, OpenRA's Lua API, or RA2/YR-specific owners and
superweapons) are not asserted as available and are not required by the MS2
catalogue.
