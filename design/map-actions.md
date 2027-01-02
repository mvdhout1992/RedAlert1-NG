# Actions: the extended v2 action catalogue

**Status:** proposed follow-on (MS2 v2), not implemented. It adds actions to
the MS2 v1 foundation in [map-scripting.md](map-scripting.md) (sections 2.5 and
2.8) and runs under the rule engine in
[map-trigger-logic.md](map-trigger-logic.md). Typed INI only; `Version=1` maps
keep the v1 catalogue and every v1 action keeps its name and meaning.

Siblings: [map-events-and-conditions.md](map-events-and-conditions.md),
[map-team-and-ai.md](map-team-and-ai.md),
[map-variables-and-campaigns.md](map-variables-and-campaigns.md),
[map-objectives-and-presentation.md](map-objectives-and-presentation.md),
[map-mission-examples.md](map-mission-examples.md).

## 1. Scope and conventions

Actions are commands executed in the deterministic order of
[map-trigger-logic.md](map-trigger-logic.md#24-priorities-and-ordering). They
never run while conditions are being evaluated. World commands are applied
through the tick command queue. A runtime failure (missing object, blocked
cell, no transport) is recorded as skipped with a diagnostic and does not
abort the remaining actions or undo earlier ones.

**Selectors.** Several v2 actions address a set of objects. A selector is
exactly one of:

| Field | Selects |
| --- | --- |
| `Tag=<name>` | One tagged object. A dead tag is skipped silently with a log entry. |
| `TagGroup=<name>` | All listed tags in member order, dead tags skipped. |
| `Region=<name>` with optional `House?`, `Class?`, `Type?` | Live matching objects whose centre cell is in the region, in deterministic order (cell, then stable object identity). |
| `House=<house>` with optional `Class?`, `Type?` | All live matching objects owned by the house; restricted to house-wide actions only (`ClearModifiers`). |

**Tag groups** are declared once and reused:

```ini
[MS2.TagGroups]
Garrison = TagGroup
RadarSite = TagGroup

[MS2.TagGroup.Garrison]
Members = Barracks, PillboxA, PillboxB
```

At most 32 groups, 32 members each, no nesting, no duplicates; every member
must be a declared tag. "All tagged" means a tag group listing them.

**Bridges** are declared as named cell sets so create, destroy and repair
actions share one validated reference:

```ini
[MS2.Bridges]
NorthSpan = Bridge

[MS2.Bridge.NorthSpan]
Cells = 2722,2723,2724,2725
Kind = Low
```

At most 16 bridges, 256 cells each; cells must be contiguous and lie on map
cells where a bridge of `Kind=High|Low` is legal. Bridges are immutable after
compile.

House fields accept concrete names and the v1 filters (`Players`, `Self`,
`Allies`, `Enemies`, `Any`); `Self` exists in `PerPlayer`/`PerHouse` rules.
`By` is the house credited with an effect and defaults to neutral.

## 2. Catalogue

### 2.1 Spawn, production and technology actions

| Action | Fields | Behaviour and edge cases |
| --- | --- | --- |
| `SpawnObject` | `Type`, `Class?`, `House`, `At=Waypoint n` or `Cell x,y` or `Tag name` or `Region name`, `Count?=1` (1..32), `Facing?=N|NE|E|SE|S|SW|W|NW` (default N), `Veterancy?=Green|Veteran|Elite` (default Green), `Mission?=Guard|Sleep|Hunt` (default Guard) | Spawns `Count` completed objects of one type for `House` at waypoint, cell, tag anchor or region. Units and infantry need a passable free cell; buildings need a fully playable, clear footprint. Region picks the lowest-numbered usable cell; `Cell`/`Tag`/`Waypoint` use ring order (radius 0..15, fixed direction order). If fewer cells qualify the spawnable number is placed and `MS2_SPAWN_PARTIAL` is logged. Spawned objects do not count as produced (`ObjectProduced`, `StatBuilt`), have no production cost and do not fire `ObjectDiscovered` for their owner. |
| `ForceConstruction` | `House`, `Building=<IniName>`, `At=Waypoint n` or `Cell x,y` or `Tag name` or `Region name` | Places one completed building of `Building` immediately at the anchor without cost or prerequisites, using normal placement legality and side effects (for example a refinery's free harvester). A blocked footprint skips the action with `MS2_SPAWN_BLOCKED`. Not counted by `StatBuilt`. For an instant but paid/queued version use `SetProduction` with `Mode=Force`. |
| `SetProduction` | `House`, `Category=Building|Infantry|Unit|Aircraft`, `Item=<IniName>`, `Count?=1` (1..50), `Mode=Replace|Append` (default Replace), `Building?=<tag>`, `IgnorePrerequisites?=no` | Switches the house's production to `Item`; with `Building=<tag>` only the queue of that specific factory building is switched, and the tag must be a live building of the matching producer role or the action is skipped. `Replace` cancels the current item with normal refund rules and sets the requested count to `Count`; `Append` adds `Count` to the existing request of the same item. The item is validated against the house's buildable list; prerequisites are checked unless `IgnorePrerequisites=yes` (which bypasses them for this order only). |
| `UnlockType` | `House`, `Class=Building|Infantry|Unit|Aircraft`, `Type=<IniName>`, `Scope?=House|All` (default House) | Makes `Type` buildable by the house: it ignores prerequisites for this type and is offered in the sidebar. Does not create or reveal prerequisites for other types. `Scope=All` applies to every house. Saved. |
| `DisableType` | `House`, `Class`, `Type`, `Scope?=House|All` | Blocks starting or continuing production of `Type`; queued items of that type are cancelled with normal refund. Existing objects are unaffected; use `DestroyTagged`/`SellObjects` to remove them. Saved. |
| `GrantPrerequisite` | `House`, `Type=<BuildingType IniName>`, `Mode?=Grant|Revoke` (default Grant) | The house counts as owning `Type` for prerequisite checks of buildings and units, without any object existing. `ObjectCount`, `TypeExists` and `ObjectOwnedBy` do not see the grant. `Revoke` removes the grant; finished objects stay, new builds may block again. Saved. |
| `SetCredits` | `House`, `Amount` (>= 0) | Sets the house's available credits to the absolute amount, clamped at zero and the engine's credit cap. Contrast v1 `GiveCredits`, which adds or subtracts. |
| `SetPower` | `House`, `Amount` (-10000..10000), `Mode?=Set|Add` (default Set) | Sets or adds a persistent house power offset in power units, applied to the house's power balance for low-power tests (`PowerBelow`), radar and production. It is not a building and adds no UI icon. Saved. |

### 2.2 Ownership, sale and area actions

| Action | Fields | Behaviour and edge cases |
| --- | --- | --- |
| `TransferTagged` | `Tag` or `TagGroup`, `To=<house>`, `Mode?=Capture|Give` (default Capture) | Transfers every live tagged object to `To`. `Capture` runs the normal capture side effects (like an engineer capture: orders cleared, production stops, base-building reset); `Give` is a plain owner reassignment like v1 `ChangeOwner`. Tagged non-buildings transfer as well. Dead tags skipped. |
| `DestroyTagged` | `Tag` or `TagGroup`, `Mode?=Kill|Sell` (default Kill), `By?` | `Kill` destroys every tagged object through the normal destruction path (`ObjectKilled`, credited to `By`). `Sell` sells tagged buildings through the normal sale path (`ObjectSold`); tagged non-buildings are killed. `DestroyTagged` with all tags dead is a logged no-op. |
| `SellObjects` | `Tag`, `TagGroup` or `Region` (+`House?`, `Type?`, `Class?=Building`) | Sells every matching owned building via the normal sell rules (refund, animation, crew rules). Non-building matches are ignored, not killed. |
| `ChangeHouse` | `From=<house>`, `To=<house>` | Transfers all objects, credits, superweapon charge states and house-level MS2 house state from `From` to `To`, and leaves `From` as an empty, non-playable house. Both are concrete house names and must differ. Used for "the player takes over the captured base" or "the defecting commander joins the AI"; a human `From` stays human-controlled only if `To` is that same human, so transferring to an AI hands the objects to the AI. Refused with a log if either house is absent at runtime. |
| `SetPlayableArea` | `Rect = x,y,width,height` (cells, absolute) | Resizes the playable rectangle inside the map's bounds. Expansion is always allowed within `[Map]` bounds. A shrink that would leave any live object's centre or building footprint outside is refused with `MS2_AREA_BLOCKED`. Regions, tags and bridge cells remain as compiled; the rectangle affects movement, placement legality, camera clamping and map-edge rules only. Saved. |
| `Explosion` | `At=Waypoint n` or `Cell x,y` or `Tag name`, `Damage` (1..10000), `Warhead=<WarheadType IniName>`, `By?`, `Size?=Small|Large` | Applies one warhead hit of `Damage` to the tagged object, or to every live object whose centre is on the waypoint/cell. Normal damage rules (armor, warhead versus armor, Iron Curtain) apply. The explosion animation plays at the cell; `Size` is visual only. |
| `AreaDamage` | `At=Waypoint n` or `Cell x,y` or `Tag name` or `Region name`, `Radius` (0..16), `Damage` (1..10000), `Warhead`, `By?`, `Affect?=All|Enemies|Allies` (default All, relative to `By`) | Applies `Damage` once to every live object whose centre is within Chebyshev `Radius` of the anchor (tag = its current centre; region = each region cell expanded by `Radius`, still once per object). Objects are processed in stable order; deaths take the normal destruction path credited to `By`. Friendly fire applies with `Affect=All`. |
| `AreaHeal` | `At` (as `AreaDamage`), `Radius` (0..16), `Amount` (1..10000), `By?`, `Affect?=Allies|All` (default Allies) | Adds strength up to each object's maximum; never revives, never exceeds max, does not fire `ObjectRepaired` unless the object crosses to full. `Affect=Allies` is relative to `By`, which defaults to the rule's `For` house. |
| `Chronoshift` | Selector (`Tag`, `TagGroup` or `Region`+`House?`/`Class?`/`Type?`), `To=Waypoint n` or `Cell x,y` or `Region name`, `Stream?`, `KillInfantry?=no` | Teleports every selected live non-building object instantly. Destination cells are taken from the target region's lowest cells, or from ring order around a waypoint/cell (radius 0..15). Occupied or impassable cells are skipped; objects without a free cell stay where they are and `MS2_TELEPORT_FULL` is logged. Fires `ObjectChronoshifted` with the acting house; `KillInfantry=yes` destroys infantry at the destination like the superweapon vortex. Buildings in the selection are ignored. |
| `CreateBridge` | `Bridge=<name>` | Rebuilds the named bridge to intact, full health. Existing objects on the cells remain. |
| `DestroyBridge` | `Bridge=<name>`, `By?` | Destroys the named bridge using the normal collapse path: objects on its cells take normal bridge-collapse damage or fall, `AllBridgesDestroyed` updates. Already destroyed is a logged no-op. |
| `RepairBridge` | `Bridge=<name>` | Restores an intact, damaged bridge to full health; no effect on a destroyed bridge (use `CreateBridge`). |

### 2.3 Object state actions

| Action | Fields | Behaviour and edge cases |
| --- | --- | --- |
| `SetInvulnerable` | Selector, `Value?=yes|no` | While yes, all damage is ignored and `ObjectDamaged`/`ObjectAttacked` do not fire; the object is still targetable and crushable only if `SetUntargetable` is not set. Permanent until cleared or changed; saved. `IronCurtain` is the timed, visual form. |
| `SetUntargetable` | Selector, `Value?=yes|no` | While yes, the object cannot be acquired or kept as a weapon target; current attackers drop it. Area effects (`Explosion`, `AreaDamage`, `AreaHeal`) still include it. Independent of invulnerability. |
| `DisableObject` | Selector, `Value?=yes|no`, `What?=All|Weapons|Movement` (default All) | While disabled, the object cannot fire (`Weapons`), cannot move (`Movement`) or both (`All`); a disabled building produces no power and advances no production or superweapon timer. It remains targetable and takes damage. Re-enabling restores normal missions. Saved. |
| `SetHealthPercent` | Selector, `Percent` (1..100) | Sets each object's strength to `max(1, floor(max * Percent / 100))`. Never destroys and fires neither `ObjectDamaged` nor `ObjectRepaired`. |
| `SetModifier` | Selector, `Stat=Speed|Firepower|Armor`, `Percent` (10..400), `Seconds?` (absent/0 = permanent), `Stacking?=Replace|Multiply` (default Replace) | Adds a timed or permanent modifier. `Speed` scales movement rate so steps take `round(ticks * 100 / Percent)` ticks (minimum 1). `Firepower` scales outgoing damage by `Percent/100` (integer truncation) before armor. `Armor` scales incoming damage by `100/Percent` (truncation, minimum 1 when raw damage > 0). `Replace` sets the object's layer for that stat; `Multiply` multiplies it. Timed modifiers are saved with remaining ticks. |
| `ClearModifiers` | Selector (including `House`), `Stat?=Any|Speed|Firepower|Armor` | Removes permanent and timed modifiers for the stat (or all three) from the selected objects. `House` clears house-wide modifiers set by `House` selectors; future objects are unaffected. |

### 2.4 Timed status, Iron Curtain and superweapons

| Action | Fields | Behaviour and edge cases |
| --- | --- | --- |
| `GrantStatus` | Selector, `Status=IronCurtain|Invulnerable|Untargetable|Cloaked|Disabled`, `Seconds` (1..86400), `Stacking?=Refresh|Extend|Ignore`, `What?` (only with `Disabled`) | Applies the named status for a duration using the same runtime state as `SetInvulnerable`, `SetUntargetable`, `DisableObject` or native cloak. `Refresh` restarts the full duration, `Extend` adds `Seconds`, `Ignore` keeps the later expiry. Re-granting with a different stacking replaces the previous rule. Timed states are saved with remaining ticks and appear in the matching level conditions. |
| `RemoveStatus` | Selector, `Status` or `Any`, `What?` | Ends the named status (or every v2 status) immediately on the selected objects, including one granted by a superweapon. Removing an absent status is a no-op. |
| `IronCurtain` | Selector (`Tag`, `TagGroup` or `Region`+`House?`/`Class?`), `Seconds` (1..3600) | Grants invulnerability with the Iron Curtain visual for `Seconds`; objects are `ObjectIronCurtained` while it lasts and use `Stacking=Refresh` on repeated application. Everything else is normal invulnerability semantics. |
| `FireSuperweapon` (v1 extended) | v1 fields plus `Target=Waypoint` with `Waypoint=<n>` (and v1 `Region`, `Tag`, `Cell`) | v1 action; v2 adds the `Waypoint` target form and validates target cells for the special weapon's requirements. Unavailable weapons are skipped with `MS2_SW_UNAVAILABLE`. |
| `FireSuperweaponRandom` | `House`, `Special=<RA1 special>`, `From=Waypoints|Region`, `Waypoints=n,n,...` or `Region=<name>`, `Stream` | Fires an already available superweapon at one target drawn uniformly from the candidate list (waypoints in list order, or playable region cells in ascending cell order) using the named stream. Missing weapon availability or no legal target is skipped and logged; the stream is still consumed only when a valid firing occurs. |

v1 `GrantSuperweapon`, `ReinforceTeam` and other v1 actions keep their fields;
team-related v2 fields live in [map-team-and-ai.md](map-team-and-ai.md).

### 2.5 Caps and validation

Errors: unknown selector combination (zero or several selectors), tag group
with unknown/duplicate member, bridge cell count over cap or non-contiguous
cells, invalid warhead/type/special/stream, `Radius` or `Percent` outside
bounds, `AreaHeal Affect=Allies` without a determinable `By`, `ChangeHouse`
with equal houses, `SetPlayableArea` outside map bounds. Warnings: shrink
rectangle currently containing objects (runtime still checks), `SpawnObject`
in a region with fewer usable cells than `Count`, `DisableType` for an already
unbuildable type, `ChangeHouse` naming a human `From`.

### 2.6 Example

```ini
[MS2.Rule.RiverCrossing]
For = USSR
When = All
Condition.1.Type = VariableCompare
Condition.1.Variable = BridgeArmed
Condition.1.Op = eq
Condition.1.Value = 1
Fire = Once
Priority = 70
Action.1.Type = AreaDamage
Action.1.At = Tag NorthBridgePost
Action.1.Radius = 3
Action.1.Damage = 300
Action.1.Warhead = HE
Action.1.By = USSR
Action.2.Type = DestroyBridge
Action.2.Bridge = NorthSpan
Action.3.Type = DestroyTagged
Action.3.TagGroup = Garrison
Action.3.Mode = Sell
Action.4.Type = SpawnObject
Action.4.House = USSR
Action.4.Type = E1
Action.4.At = Waypoint 41
Action.4.Count = 4
Action.5.Type = GrantStatus
Action.5.TagGroup = RadarSite
Action.5.Status = IronCurtain
Action.5.Seconds = 45
Action.6.Type = SetModifier
Action.6.House = USSR
Action.6.Class = Unit
Action.6.Stat = Speed
Action.6.Percent = 125
Action.6.Seconds = 60
Action.7.Type = FireSuperweaponRandom
Action.7.House = USSR
Action.7.Special = IronCurtain
Action.7.From = Waypoints
Action.7.Waypoints = 31,32,33
Action.7.Stream = StrikeRng
```

The rule blows the bridge, sells the garrison, lands four riflemen at
waypoint 41, makes the radar site invulnerable for 45 seconds, speeds up
Soviet vehicles for a minute and fires the Iron Curtain at a random one of
three waypoints.

## 3. References and provenance

Sources are those in [map-scripting.md](map-scripting.md#3-references-and-lessons);
no other provenance is claimed.

- **Westwood/EA 2D titles (Red Alert 2 / Yuri's Revenge, Tiberian Sun).**
  FinalAlert 2 `FAData.ini` lists RA2 actions such as Change House, Make
  Ally, Resize Player View and Create Building At; FinalSun `FSData.ini`
  lists TS actions and parameter types. Used for the action families spawn,
  change house, resize playable area, sell/destroy and typed parameters. Only
  actions with RA1 mechanics are included; RA2/YR-only actions are not
  claimed.
- **Generals: Zero Hour.** The released World Builder/engine script action
  interfaces (`ScriptActions.h`, `EditAction.cpp`) show typed action
  parameters verified before play. Used for selector and field validation;
  no Generals action or format is copied.
- **OpenRA.** The Mapping and Conditions pages show named actors and
  condition-driven effects. Used for the idea of named selectors and tags
  over ordinals. OpenRA Lua APIs are not adopted.
- **Ares.** Trigger Actions documentation describes area/status/superweapon
  actions and differentiates persistent and timed effects. Used for the
  status-duration, Iron Curtain and superweapon families without reusing Ares
  IDs or YR-only features.
- **Phobos.** AI Scripting and Mapping documentation adds actions such as
  Fire Super Weapon at Waypoint, Undeploy Building to Waypoint and Set Team
  Delays and warns about vanilla compatibility. Used for the
  waypoint-targeted superweapon and the opt-in version gate; Phobos action
  numbers are not reused.
- **Vinifera.** Mapping documentation describes typed action parameter
  descriptors (`NeedTeam`, `NeedTag`, `NeedSound`) and extended text actions.
  Used for validating selector kinds; Vinifera-only actions are not claimed
  for RA1.
- **RedAlert1-NG legacy engine.** `TActionClass` and its action catalogue in
  [map-scripting.md](map-scripting.md#14-action-catalogue) supply the legacy
  behaviours being formalised: win/lose, teams, sale, reveal, superweapon
  grants and launch nukes, destruction, and the unchecked team/trigger
  dereferences that v2 selectors replace with logged skips.

## 4. Engine dependencies

- World command queue entries for spawn, placement, ownership transfer, sale,
  destruction, bridge state, playable rectangle, chronoshift and superweapon
  targeting; each applied at the end of the MS2 phase in action order.
- Per-object status/state layer: invulnerable, untargetable, disabled flags,
  timed status list, Iron Curtain timer reuse, speed/firepower/armor modifier
  layer integrated with movement, damage and armor computation, and house
  power offset; all in the MS2 save chunk.
- Per-house sets for unlocked/disabled types and granted prerequisites, fed
  into sidebar availability and production prerequisite checks.
- Object creation API usable at runtime (spawn and instant placement) that
  preserves normal ownership, stable identity and deterministic cell choice.
- Type tables for warheads, buildings, units, infantry, aircraft, special
  weapons and bridges exported to the catalogue for validation.
- Editor: selector pickers, tag-group and bridge editors, region highlight.

## 5. Acceptance checks

1. `SpawnObject` on a blocked cell places nothing and logs; at a free
   waypoint it places `Count` objects in ring order with the requested facing
   and veterancy; spawning more than the free cells allows logs
   `MS2_SPAWN_PARTIAL` and places the rest; spawned objects never increment
   `StatBuilt`.
2. `ForceConstruction` places a building without cost or prerequisites;
   `SetProduction Mode=Replace` cancels the current item with refund and
   queues the new one; `Building=<tag>` on a non-factory skips.
3. `UnlockType` offers a type without its prerequisite building,
   `GrantPrerequisite` enables another type that needs it, `DisableType`
   blocks and refunds queued items, and all three survive save/load.
4. `TransferTagged Mode=Capture` versus `Mode=Give` differ in capture side
   effects; `DestroyTagged Mode=Sell` sells buildings and kills units;
   `SellObjects` ignores non-buildings; dead tags in a group are skipped
   without aborting later tags.
5. `ChangeHouse` moves objects, credits and superweapon charges and leaves
   `From` empty; `SetPlayableArea` refuses a shrink over a live building and
   accepts the same shrink after it is gone; camera clamps to the new area.
6. `Explosion`, `AreaDamage` with `Radius` and `Affect` filters, and
   `AreaHeal` hit each object at most once and honor warhead, armor and
   invulnerability; kill credit matches `By`.
7. `Chronoshift` fills destination cells in the documented order, leaves
   objects in place when the destination is full, and fires
   `ObjectChronoshifted`; buildings in the selection are ignored.
8. `DestroyBridge` collapses the span and updates `AllBridgesDestroyed`;
   `RepairBridge` heals only intact bridges; `CreateBridge` restores a
   destroyed bridge to full health.
9. `SetInvulnerable`, `SetUntargetable`, `DisableObject` and
   `SetHealthPercent` have the documented independent effects; timed
   `GrantStatus` expires after the same ticks on all peers and after reload;
   `IronCurtain` sets `ObjectIronCurtained`.
10. `SetModifier Speed=50` doubles step ticks, `Firepower=150` truncates
    scaled damage, `Armor=200` halves incoming damage with minimum 1, and
    `ClearModifiers` restores base values; expiry matches across save/load.
11. `FireSuperweaponRandom` picks the same waypoint or region cell from the
    same stream state on every peer and after reload; unavailable weapons
    are skipped without firing.
