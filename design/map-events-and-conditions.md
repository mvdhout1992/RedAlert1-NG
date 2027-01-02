# Events and conditions: the extended v2 condition catalogue

**Status:** proposed follow-on (MS2 v2), not implemented. It adds conditions to
the MS2 v1 foundation in [map-scripting.md](map-scripting.md) (sections 2.3-2.4)
and uses the rule engine in [map-trigger-logic.md](map-trigger-logic.md).
Typed INI only; `Version=1` maps keep the v1 catalogue. Every v1 condition
keeps its name and meaning.

Siblings: [map-actions.md](map-actions.md), [map-team-and-ai.md](map-team-and-ai.md),
[map-variables-and-campaigns.md](map-variables-and-campaigns.md),
[map-objectives-and-presentation.md](map-objectives-and-presentation.md),
[map-mission-examples.md](map-mission-examples.md).

## 1. Scope and conventions

Conditions are pure reads of the simulation snapshot or of the tick's
notification buffer. They never move objects, play sounds, reveal shroud or
show text. Common field conventions, identical to v1:

- `House` accepts a concrete house, `Players`, `Allies`/`Enemies` (relative to
  the rule's `For` house or `Self`), `Any`, and in fan-out rules `Self`.
- `Class` is `Any|Infantry|Unit|Aircraft|Building|Vessel`. `Type` is an
  RA1 `IniName`, resolved at validation, never a numeric index.
- `Tag` names one tagged object; a dead tag makes the condition false (an edge
  on a dead tag never fires). `Team` names a team type and matches all live
  instances. `Region` names a load-time region. `Waypoint` is a waypoint number.
- `Radius` and distances use Chebyshev cell distance `max(|dx|,|dy|)` of the
  object's centre cell, so all geometry stays integer.
- **Edge** conditions are true only in a tick where their notification was
  delivered to this rule instance; **Level** conditions are sampled from the
  snapshot every tick. Edge latching, cooldown discarding and snapshot timing
  are defined in [map-trigger-logic.md](map-trigger-logic.md#21-evaluation-model).
  Edge conditions may not be negated.
- Endings: "verified" means the value is recorded at scenario start, excluding
  objects in transports, limbo or build queues unless stated.

## 2. Catalogue

### 2.1 Region and movement conditions

| Name | Kind | Fields | Behaviour and edge cases |
| --- | --- | --- | --- |
| `RegionExited` | Edge | `Region`, `House`, `Class?` | A matching live object's centre cell leaves the region for a cell outside it. Leaving because of destruction, sale, chronoshift or transport loading does not fire. Initial presence never fires exit; the object must have been inside while simulated. |
| `RegionOccupiedPercent` | Level | `Region`, `House`, `Class?`, `Min?`, `Max?`, `Of?=All|Enemies` | `Percent = floor(100 * matching / total)` where total is all live objects of `Class` in the region (`Of=All`) or all objects not owned by `House` (`Of=Enemies`); `Of=All` is the default and excludes nobody. Zero total gives 0. True when `Min <= Percent <= Max` (default `Min=1`). Region entry is by centre cell. |
| `RegionControlled` | Level | `Region`, `House`, `Class?`, `Min?` | True when `House` has at least `Min` (default 1) matching objects in the region and no object at war with `House` has one there. Neutral and allied objects are ignored. |
| `DwellInRegion` | Edge | `Region`, `House`, `Class?`, `Seconds`, `Min?` | Per-object dwell clocks accumulate only while the object is alive and inside; leaving or dying resets its clock to zero. Fires in every tick where at least `Min` (default 1) matching objects have clocks `>= Seconds`. A second firing needs a new rule arming (edge latch) or a newly qualifying object. Clocks are saved. |
| `TeamEnteredRegion` | Edge | `Team`, `Region`, `Whole?=no` | `Whole=no`: the first live member enters from outside. `Whole=yes`: every live member is inside the region and at least one exists. An empty team never satisfies it. Leaving and re-entering fires again. |
| `TeamLeftRegion` | Edge | `Team`, `Region`, `Whole?=yes` | `Whole=yes`: after at least one live member was inside, all live members are now outside. `Whole=no`: the last inside member leaves. Members destroyed inside are removed from the live set and do not count as leaving; if the team ceases to exist use `TeamDestroyed`. |
| `TeamInRegion` | Level | `Team`, `Region`, `Min?`, `Max?` | Number of live members whose centre is in the region, within bounds (default `Min=1`). |

### 2.2 Proximity, discovery and visibility conditions

| Name | Kind | Fields | Behaviour and edge cases |
| --- | --- | --- | --- |
| `ObjectNearWaypoint` | Level | `Waypoint`, `Radius` (0..32), `Tag?` or `Team?` | At least one live object (the tagged object, or any live member of `Team`) is within `Radius` cells of the waypoint cell. With neither `Tag` nor `Team` the condition is a validation error; with both too. |
| `ObjectNearObject` | Level | `NearTag`, `Radius` (0..32), `Tag?` or `Team?` | Same distance test against the current centre of `NearTag`. False while either side is dead. For "the VIP reaches the exit" combine with `RegionOccupied` at the exit (radius 0). |
| `ObjectDiscovered` | Edge | `Tag`, `By?` | A house (`By`, default any house) first sees the tagged object. Fires once per object per house regardless of how often shroud changes; pre-discovered objects at scenario start do not fire after arming. |
| `ObjectVisibleTo` | Level | `Tag`, `By` | `By` currently sees the tagged object (discovered and not hidden by shroud or cloak). |
| `ObjectCloaked` | Level | `Tag` | The tagged object is alive and currently cloaked (spy disguise cloak or equivalent). |
| `ObjectInRange` | Level | `Tag`, `Waypoint?` or `NearTag?` | The tagged object's primary weapon can reach the waypoint cell or the centre of `NearTag`: Chebyshev centre distance is `<=` the weapon's current maximum range. False if the object has no weapon or the target is dead. |

### 2.3 Combat and repair conditions

| Name | Kind | Fields | Behaviour and edge cases |
| --- | --- | --- | --- |
| `ObjectAttacked` | Edge | `Tag`, `By?`, `Class?` | The tagged object was fired upon or assigned as an attack target this tick, even when the shot misses or deals zero damage. `By` filters the attacker's house; `Class` filters attacker class. |
| `ObjectDamaged` | Edge | `Tag`, `By?`, `Warhead?`, `MinDamage?` | Positive damage was applied to the tagged object this tick. `By` filters the credited attacker (friendly fire included unless `By=Enemies`); `Warhead` is a WarheadType `IniName`; `MinDamage` defaults to 1. Fires at most once per tick per object even under several hits. |
| `ObjectRepaired` | Edge | `Tag`, `Full?=yes` | `Full=yes`: the object crosses from below to exactly full strength (repair depot, engineer, repair action). `Full=no`: any repair points were applied this tick. Reaching full by construction completion does not fire. |
| `ObjectDestroyed` (v1, extended) | Edge | `Tag`, `By?`, `Cause?=Any` | Unchanged v1 meaning: the tagged object ceased to exist for any reason, including sell and scripted destruction. v2 adds `Cause=Any|Combat|Sell|Script`. Capture and spy infiltration never destroy an object and never fire this. |
| `ObjectKilled` | Edge | `Tag`, `By?` | Stricter companion of `ObjectDestroyed`: strength reached zero through damage (`Combat`) or `DestroyObject`/`DestroyTagged Mode=Kill` (`Script`). Excludes capture, spy infiltration, thief, sale, chronoshift removal, `DestroyTagged Mode=Disband` and owner change. |
| `ObjectIronCurtained` | Level | `Tag` | The tagged object is alive and currently invulnerable because of the Iron Curtain superweapon or the `IronCurtain` action. |
| `ObjectChronoshifted` | Edge | `Tag`, `By?` | The tagged object was teleported this tick by the chronoshift superweapon or the `Chronoshift` action. Does not fire for cargo or chrono-free teleports. |

### 2.4 Ownership, existence and economy conditions

| Name | Kind | Fields | Behaviour and edge cases |
| --- | --- | --- | --- |
| `ObjectOwnedBy`, `ObjectCaptured`, `ObjectCount` (v1) | Level / Edge / Level | v1 | Ownership catalogue: `ObjectOwnedBy` tests the owner of a tagged object; `ObjectCaptured` is the owner-change edge (not a destruction); `ObjectCount` with `Type`/`Class` counts owned, completed objects. No v2 duplicate was added. |
| `ObjectSold` | Edge | `Tag`, `By?` | The tagged building was sold (normal sell cursor or `SellObjects`), not destroyed. Cannot fire together with `ObjectKilled`; `ObjectDestroyed` with `Cause=Any` also fires. |
| `TypeExists` | Level | `Type`, `Class?`, `House?`, `Min?` | Live objects of exact `Type` anywhere on the map, any owner; `House` restricts the owner, `Min` defaults to 1. `Class` is required only when the `IniName` is ambiguous across type tables. Objects loaded in transports, limbo or build queues are excluded. |
| `TypeAbsent` | Level | `Type`, `Class?`, `House?` | True when the `TypeExists` count with the same fields is zero, including at scenario start. |
| `CreditsBelow` | Level | `House`, `Amount` | `Available_Money() < Amount`, strict. `Amount=0` is always false; use `CreditsAtLeast` for the inclusive test. Negative balances cannot occur, so `Amount<=0` is false. |

### 2.5 Production and builder conditions

| Name | Kind | Fields | Behaviour and edge cases |
| --- | --- | --- | --- |
| `NoFactories` | Level | `House`, `IncludeHelipad?=no` | No completed building of `House` remains in the legacy event-17 role list: construction yard, barracks, tent, weapons factory, airstrip (plus helipad when enabled). Mirrors legacy event 17 without its attachment ambiguity. |
| `NoConstructionYard` | Level | `House`, `IncludeMCV?=no` | No completed construction yard belongs to `House`; with `IncludeMCV=yes` a live MCV also prevents the condition. A yard under construction does not count. |
| `NoBuilders` | Level | `House`, `Include?=All` | Role-based companion: no completed production building for the categories in `Include` (`Structures` needs a yard, `Infantry` a barracks/tent, `Vehicles` a weapons factory, `Aircraft` an airstrip/helipad; `All` requires none of any). MCVs and queued items do not count. Unlike `NoFactories` the role map is data, so a future producer building joins automatically. |
| `ObjectProduced` | Edge | `House`, `Type`, `Class?` | `House` completed one object of `Type` from a production queue (structure placed, infantry/unit/aircraft delivered). Pre-placed and action-spawned objects do not fire. Fires once per completed item. |

### 2.6 Team conditions

| Name | Kind | Fields | Behaviour and edge cases |
| --- | --- | --- | --- |
| `TeamDestroyed` | Edge | `Team`, `IncludeDisband?=no` | The last live member of a team instance is gone through death or `DestroyTeam Mode=Kill`. `TeamLeftMap` (v1) remains the separate exit-map edge. `DestroyTeam Mode=Disband` fires only with `IncludeDisband=yes`. Empty recruiting teams created by `CreateTeam` never fire. |
| `TeamStrength` | Level | `Team`, `Min?`, `Max?`, `HealthAtLeast?` | Becomes true when a team instance has between `Min` (default 1) and `Max` live members and, if `HealthAtLeast` is given, their summed strength is at least that percentage of the summed maximum strength of the current live members. It does not refer to the original roster size. |
| `TeamArrived` | Edge | `Team`, `Region?` | A team instance completed a movement order step (`Move`, `AttackMove`, `Retreat`, `Patrol` leg) and the step's destination lies in `Region`; without `Region` any destination counts. Replaced orders cancelling a step do not fire; `TeamOrdersDone` covers the end of the set. |
| `TeamOrdersDone` | Edge | `Team` | A team instance reached the end of its order set (explicit `Stop`, exhausted steps, `Retreat` exit). Not fired when orders are replaced by `SetTeamOrders`/`RetaskTeam`, when the team is destroyed or when it leaves the map. |
| `TeamIdle` | Level | `Team`, `Seconds?=0` | At least one live member exists and every live member has no target and no active move path. With `Seconds>0` the instance must have stayed idle continuously for that long; any member activity resets the instance's idle clock. The clock is saved. |

### 2.7 Statistics conditions

Level conditions over counters that start at scenario start, clamp at 32-bit,
and are saved. Each has fields `House`, `Class?` (only where meaningful),
`Min?` (default 1), `Max?`.

| Name | Counts |
| --- | --- |
| `StatBuilt` | Objects completed by `House` from its queues (buildings placed, infantry/unit/aircraft delivered), optionally of `Class`. |
| `StatKilled` | Objects at war with `House` destroyed by damage credited to `House`. Own and neutral losses do not count. |
| `StatLost` | Own objects destroyed or sold; with `IncludeCaptured=yes` also objects lost by capture. |
| `StatCollected` | Credits harvested and returned by `House`'s harvesters; with `IncludeCrates=yes` also cash from crates. |
| `StatSpent` | Credits debited for production, repair and structure placement. Credit losses from `GiveCredits` with a negative amount or `SetCredits` do not count. |

### 2.8 Transport conditions

| Name | Kind | Fields | Behaviour and edge cases |
| --- | --- | --- | --- |
| `TransportEntered` | Edge | `Tag`, `By?` | A passenger entered the tagged transport by a load order this tick. Passengers already inside at scenario start, or loaded by a team's `Transport=` spawn, do not fire. |
| `TransportExited` | Edge | `Tag`, `By?` | A living passenger left the tagged transport by an unload order this tick. Passengers or transport destroyed while loaded do not fire. |
| `TransportFull` | Level | `Tag` | The tagged transport is alive and its passenger count equals its capacity. |
| `TransportEmpty` | Level | `Tag` | The tagged transport is alive and carries zero passengers. |

### 2.9 Object state conditions

| Name | Kind | Fields | Behaviour and edge cases |
| --- | --- | --- | --- |
| `ObjectMoving` | Level | `Tag` | The object is alive and currently moving: it has an active move path or changed cell/sub-cell position this tick. Turret rotation and turning in place do not count. |
| `ObjectAttacking` | Level | `Tag` | The object is alive and has a live target that it is currently engaging (aiming or firing). Guarding without a target is false. |
| `ObjectDeployed` | Edge | `Tag` | The tagged object changed into its deployed form (MCV into construction yard, or an equivalent RA1 deployment). Fires once per change. |
| `ObjectUndeployed` | Edge | `Tag` | The tagged object changed from deployed form back to mobile form (construction yard packed into MCV). |

### 2.10 Player, difficulty and session conditions

| Name | Kind | Fields | Behaviour and edge cases |
| --- | --- | --- | --- |
| `HouseKind` | Level | `House`, `Kind=Human|AI|Neutral` | Classifies the house from synchronized session data: `Human` is a human-controlled house on the synchronized human list (including a disconnected human's house, which stays in the simulation), `AI` a computer house, `Neutral` the special neutral houses. |
| `DifficultyIs` | Level | `Difficulty=Easy|Normal|Hard` | The session difficulty equals the given value. Same value on every lockstep peer; fixed before scenario start. For rule-wide filtering prefer the rule `Difficulty` field. |
| `ActiveHumanCount` | Level | `Min?` or `Max?` (at least one) | Number of humans currently connected and active. Updates on disconnect or reconnect through the synchronized human list, so all peers read the same value. Use for co-op scaling; `For=PerPlayer` handles per-player work. |

## 3. References and provenance

Sources are the ones listed in
[map-scripting.md](map-scripting.md#3-references-and-lessons); no additional
provenance is asserted.

- **Westwood/EA 2D titles (Red Alert 2 / Yuri's Revenge, Tiberian Sun).**
  FinalAlert 2 `FAData.ini` and FinalSun `FSData.ini` document events such as
  "Destroyed by anything [not infiltrate]", "Comes near waypoint", damage
  thresholds, credits below, random delay and EMP. Used for the vocabulary of
  proximity, damage, repair, credit and exclusion tests. Only tests that map
  to RA1 mechanics are included; RA2/YR-only owners, EMP and superweapons are
  not claimed for RA1.
- **Generals: Zero Hour.** The released World Builder and script condition
  interfaces show separate typed condition catalogues evaluated per player or
  team. Used for the per-player and team-level condition families and for
  keeping tests pure reads; no Generals code or data format is reused.
- **OpenRA.** The Conditions wiki separates condition production from boolean
  consumption. Used for the rule that conditions read state and never mutate
  it, and for keeping edge and level facts distinct. OpenRA Lua scripting is
  not adopted.
- **Ares.** Trigger Events documentation distinguishes persistent from
  non-persistent events and incidental from situational events. Used for the
  Edge/Level split, the non-negatable edge rule and the documented consumption
  of edge notifications; Ares event IDs are not reused.
- **Phobos.** AI Scripting and Mapping documentation adds variable-comparison
  events and other predicates and warns about vanilla compatibility. Used for
  the opt-in versioned catalogue; Phobos IDs and YR-specific events are not
  imported.
- **Vinifera.** Mapping documentation lists mapped trigger events and typed
  parameter descriptors. Used for typed `Tag`/`Team`/`Region` references; no
  Vinifera-only event is claimed as an RA1 feature.
- **RedAlert1-NG legacy engine.** The event catalogue in
  [map-scripting.md](map-scripting.md#13-event-catalogue) supplies the
  behaviour being replaced or formalised: discovery, attacked, destroyed,
  "not infiltrate", low power, "No Factories left", team-leaves-map, credits
  and all-bridges-destroyed. v2 keeps those meanings where they exist in RA1
  and removes attachment guesswork.

## 4. Engine dependencies

- Notification hooks must cover region exit, dwell resets, team step
  completion, discovery per house, attack target assignment, damage with
  attacker and warhead, repair completion, capture versus destruction cause,
  sale, chronoshift, deploy/undeploy, transport load/unload, production
  completion and clock/timer events.
- Per-object saved dwell and idle clocks; per-team instance order cursors;
  per-house discovery bits already tracked by the engine.
- Statistics counters for built, killed, lost, collected and spent credits,
  incremented at the existing production, damage-credit, sale, harvest and
  spend sites; saved in the MS2 chunk.
- Role tables for `NoFactories`, `NoConstructionYard` and `NoBuilders`, shared
  with the catalogue rather than hard-coded in maps.
- Synchronized session data for `HouseKind`, `DifficultyIs` and
  `ActiveHumanCount`, including disconnect updates.

## 5. Acceptance checks

1. `RegionExited` does not fire when a tagged unit is destroyed, sold,
   chronoshifted or loaded inside the region; it fires when the unit walks
   out, and `TeamLeftRegion` with `Whole=yes` waits for the last live member.
2. `RegionOccupiedPercent` returns floor percentages for 1 of 3 (33) and 0 for
   an empty region, and `RegionControlled` flips when one enemy enters even
   while 10 friendly objects remain.
3. `DwellInRegion Seconds=30 Min=2` fires once two objects have each stayed
   30 seconds; moving one out at second 20 resets only its clock; save at
   second 25 and load continues to the same firing tick.
4. `ObjectNearWaypoint Radius=4` uses Chebyshev distance (diagonal 4 counts
   as 4); `ObjectInRange` is false for a soldier against a target 6 cells
   away and true at 4.
5. `ObjectDiscovered` fires once per house and not for the house that placed
   the object; `ObjectDamaged Warhead=HE MinDamage=50` ignores a 49-damage hit
   and fires once when three hits land in one tick.
6. `ObjectKilled` does not fire for a captured building, a spy entering a
   building, a sold building (`ObjectSold` fires) or `DestroyTagged
   Mode=Disband`; `ObjectDestroyed Cause=Sell` fires only for sale.
7. `ObjectRepaired Full=yes` fires when a damaged building reaches 100% and
   never for a new building; `TypeAbsent` is true at scenario start for a
   type not on the map.
8. `NoFactories` matches legacy event 17 for a house that loses all five
   legacy producers; `NoConstructionYard IncludeMCV=yes` stays false while an
   MCV lives; `NoBuilders Include=Aircraft` only tracks air producers.
9. `TeamDestroyed` fires on the last member's death but not on `TeamLeftMap`
   or `Disband`; `TeamArrived` fires only for an ordered destination;
   `TeamOrdersDone` is skipped when orders are retasked; `TeamIdle Seconds=15`
   resets when any member moves.
10. `StatBuilt` increments only on production completion, `StatKilled` only
    for enemy losses credited to the house, `StatSpent` ignores `SetCredits`,
    and all five counters survive save/load and match across peers.
11. `TransportFull` and `TransportEmpty` track capacity and zero passengers;
    scenario-start and team-spawn cargo never fires `TransportEntered`.
12. In two-player co-op `ActiveHumanCount Min=2` is true; after one peer
    disconnects every peer sees `Min=2` false on the same tick, while a
    `PerPlayer` rule still evaluates the disconnected player's instance.
