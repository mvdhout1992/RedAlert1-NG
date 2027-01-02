# Teams and AI: v2 team, order and AI profile extensions

**Status:** proposed follow-on (MS2 v2), not implemented. It extends the MS2 v1
team and order catalogue in [map-scripting.md](map-scripting.md) (sections 2.6
and 2.9) and uses the rule engine in
[map-trigger-logic.md](map-trigger-logic.md). Typed INI only; `Version=1` maps
keep v1 team semantics.

Siblings: [map-events-and-conditions.md](map-events-and-conditions.md),
[map-actions.md](map-actions.md),
[map-variables-and-campaigns.md](map-variables-and-campaigns.md),
[map-objectives-and-presentation.md](map-objectives-and-presentation.md),
[map-mission-examples.md](map-mission-examples.md).

## 1. Scope and conventions

v1 team types have `Owner`, `Origin` (`Home` or `Waypoint=<n>`), `Members`,
`Max`, `Priority`, `Flags` and `Orders`, with order sets of up to 64 steps and
4 actions per step. v2 adds arbitrary-location and loaded-transport spawns,
team groups, per-instance targeting, AI profiles with base building, attack
and delay switches, team-versus-team orders, member transfer, random
reinforcement and explicit retasking. All new state (transport ownership,
order cursor, delays, AI profile values) is saved and deterministic.

## 2. Catalogue

### 2.1 Team type fields (v2 additions)

| Field | Values | Default | Meaning |
| --- | --- | --- | --- |
| `Origin` | `Home`, `Waypoint=<n>`, `Region=<name>` | `Home` | v1 values keep their meaning. `Region` spawns the team at a cell of that region (arbitrary location). |
| `OriginPick` | `First` or `Random` | `First` | With `Origin=Region`: take the lowest-numbered usable cell, or pick uniformly among all region cells with `OriginStream`. |
| `OriginStream` | random stream name | required when `OriginPick=Random` | Stream from [map-variables-and-campaigns.md](map-variables-and-campaigns.md#22-random-streams). |
| `Transport` | RA1 transport `IniName` (for example `APC`) | absent | Spawn members loaded in owned transports of this type at the origin. The team takes `ceil(member count / capacity)` transports, all owned by `Owner`; the transports become team members for movement, orders and team conditions. |
| `Veterancy` | `Green`, `Veteran`, `Elite` | `Green` | Initial veterancy of spawned members and transports. |

Loaded transport spawn: members are placed inside the transports at creation,
so they neither fire `TransportEntered` nor count as on-map objects for region
conditions. `Move` and `AttackMove` move the transports; `Unload` empties
them; destroying a transport destroys or strands its cargo by normal RA1
rules. Validation requires that the transport type exists, is buildable by
`Owner`, has positive capacity and can carry every `Members` type; otherwise
the team type is a validation error. `Transport` is ignored for the
`Prebuilt` flag (prebuilt teams are recruited from existing map objects).

### 2.2 Team groups and instance selection

```ini
[MS2.TeamGroups]
FirstWave = TeamGroup

[MS2.TeamGroup.FirstWave]
Members = RadarTank, RadarInfantry, RadarV2, RadarAPC
```

At most 32 team groups, 32 team-type members each, no duplicates or nesting.
Team actions that v1 applies to all live instances of a team type accept a
`Team` or `TeamGroup` field plus an optional `Instance` selector:
`All` (default), `Oldest`, `Newest`. Instance order is creation order; each
instance has a saved stable ordinal. `TeamGroup` with `Instance=Oldest` picks
the oldest live instance of each member team type in group order.

### 2.3 Spawn actions (v2 additions)

| Action | Fields | Behaviour |
| --- | --- | --- |
| `ReinforceTeam` (extended) | v1 `Team`, plus `At?=Default|Waypoint n|Region name|Tag name`, `Transport?=<IniName>|None`, `Instance?` | `At` overrides the team type's `Origin` for this reinforcement only; `Transport` overrides the team's transport (or disables it with `None`). Spawning, capacity and `Max` rules are unchanged: a `Max` of live instances already reached skips with `MS2_TEAM_MAX`. The new instance runs its order set from step 01. |
| `ReinforceRandomTeam` | `TeamGroup=<name>`, `Count?=1` (1..16, not above group size), `Stream=<name>`, `At?` | Picks `Count` distinct team types from the group by a partial Fisher-Yates pass in declaration order using `Stream`, then executes `ReinforceTeam` for each in pick order with the optional `At`. A pick whose team is at `Max` is skipped and logged; no replacement draw is made. |
| `RetaskTeam` | `Team` or `TeamGroup`, `Instance?`, `Orders=<OrderSet>`, `Restart?=yes|no` | Replaces the order set of the selected live instances. With `Restart=yes` (default) every cursor returns to step 01 and waits clear; with `Restart=no` the cursor is kept when the instance already runs `Orders`, otherwise it restarts. The replaced order set ends without firing `TeamOrdersDone`. v1 `SetTeamOrders` remains as an alias equal to `Instance=All, Restart=yes`. |
| `TransferTeamMembers` | `From=<Team>`, `To=<Team>`, `FromInstance?=All|Oldest|Newest`, `ToInstance?=Oldest|Newest|New`, `Count?` (default all), `MemberType?=<IniName>` | Moves live members from `From` instances to one `To` instance in creation order (optionally filtered by `MemberType`, capped at `Count`). `ToInstance=Oldest` uses the oldest live `To` instance, creating one at the `From` leader's position if none exists; `New` always creates a fresh instance; `Newest` requires a live instance. The `To` team type's `Max` caps member count: excess members stay in `From` with `MS2_TEAM_FULL`. Health, veterancy and cargo travel with the member; orders of both instances are unaffected. `From` and `To` must differ. |

### 2.4 AI profiles

AI behaviour switches are declared as reusable named profiles and applied to
one house at a time. Absent fields leave the current value unchanged, so a
profile can change only one switch.

```ini
[MS2.AIProfiles]
Escalation = AIProfile
Ceasefire = AIProfile

[MS2.AIProfile.Escalation]
BaseBuilding = yes
Attacks = yes
Autocreate = no
TeamDelaySeconds = 45
AttackDelaySeconds = 90

[MS2.AIProfile.Ceasefire]
Attacks = no
TeamDelaySeconds = 120
```

| Field | Values | Meaning |
| --- | --- | --- |
| `BaseBuilding` | `yes` / `no` | AI base construction and rebuilding switch (same engine state as legacy action "Auto Base Building"). |
| `Attacks` | `yes` / `no` | Allows or blocks the AI from launching offensive team orders and attack waves. Defensive teams and already-running attack orders are not recalled. |
| `Autocreate` | `yes` / `no` | AI autocreate team selection (same state as legacy "Autocreate Begins"). |
| `TeamDelaySeconds` | `0..3600` | Minimum simulation seconds between AI team creation attempts. |
| `AttackDelaySeconds` | `0..3600` | Minimum simulation seconds between AI attack launches. |

`ApplyAIProfile` (`House`, `Profile`) applies the profile to an AI house and
records the values in house state; applying a profile to a human house is a
validation warning and changes nothing. At scenario start the AI uses its
normal engine defaults until a profile is applied. All values are saved and
identical on every peer; AI decisions remain part of the normal AI tick and
use no MS2 randomness except through order-set `Stream` fields.

### 2.5 Order set extensions

Order sets keep v1 step syntax (`01 = Move Region=Beach Formation=Tight`)
and the `Goto Step=NN` control flow with bounded steps. v2 adds and extends
steps and targeting keys:

| Order | Arguments | Meaning |
| --- | --- | --- |
| `Move` (extended) | `Region=<name>` or `Waypoint=<n>` or `Cell=x,y`, `Formation?` | Adds a raw cell destination. Region cells are resolved to the deterministic usable cell as in v1. |
| `Attack` (extended) | one of `Quarry=<name>`, `Region=<name>`, `Tag=<name>`, `Team=<name>`, `House=<house>`, plus `Priority?=Nearest|Weakest|Strongest|Random`, `Stream?` | Adds team-versus-team (`Team` matches live instances of that team type) and house-wide (`House`, relative filters allowed) targets. `Priority` selects among valid targets: `Nearest` (Chebyshev distance, then stable object order), `Weakest` (lowest strength percent, then distance, then order), `Strongest` (inverse), `Random` (uniform over valid targets via `Stream`, required). Step completes when no valid target remains. |
| `AttackMove` | `Region=<name>` or `Waypoint=<n>` or `Cell=x,y`, `Formation?` | Move toward the destination and engage any enemy encountered; step completes on arrival or when the team is destroyed. |
| `Defend` | `Tag=<name>` or `Region=<name>`, `Radius?=4` (0..16), `Seconds?=0` | Hold within `Radius` of the tag's current position or inside the region, engaging attackers and nearby enemies. Completes when `Seconds` elapse, or for `Seconds=0` when the tag dies (a region has no end and runs until replaced). |
| `Escort` (extended) | `Tag=<name>` or `Team=<name>` | Follow a tagged object (v1) or the oldest live instance of a team type until it is gone. |
| `LoadTransport` | `Tag=<name>` | Move members to the tagged transport and load; completes when loaded or when the transport is dead or full (`MS2_LOAD_FAILED`). |

Targeting edge cases: `House=Enemies` is relative to the team's owner; dead
tags give no target; `Team` targets exclude the attacking instance itself;
`Quarry` names remain the v1 validated RA1 list. `Goto` rules are unchanged.

### 2.6 Caps and validation

Errors: unknown transport, stream, team group, order set or house; transport
unable to carry a member; `Count` over group size; `TransferTeamMembers` with
equal teams or unknown destination selector; `Priority=Random` without
`Stream`; `TeamDelaySeconds`/`AttackDelaySeconds` outside 0..3600; `Origin`
region empty. Warnings: `Transport` with `Prebuilt`, profile applied to a
human house, `OriginPick=Random` on a one-cell region, team group containing
an unused team. Caps: 64 team types, 64 order sets, 32 team groups, 64 steps,
4 actions per step, 16 member entries, 32 live instances per team type.

### 2.7 Example

```ini
[MS2.Team.RadarAPC]
Owner = USSR
Origin = Region=NorthRoad
OriginPick = Random
OriginStream = WaveRng
Transport = APC
Members = E1:3,E3:4
Max = 2
Priority = 8
Flags = Recruitable, Prebuilt
Orders = AssaultRadar

[MS2.OrderSet.AssaultRadar]
01 = Move Region=RadarApproach Formation=Tight
02 = Unload
03 = Attack Tag=RadarDome Priority=Nearest
04 = Attack Team=RadarDefenders Priority=Weakest
05 = Defend Tag=RadarDome Radius=5 Seconds=120
06 = Stop

[MS2.Rule.RadarWave]
For = USSR
When = All
Condition.1.Type = VariableCompare
Condition.1.Variable = Escalation
Condition.1.Op = ge
Condition.1.Value = 2
Fire = Repeat
CooldownSeconds = 120
Priority = 50
Action.1.Type = ApplyAIProfile
Action.1.House = USSR
Action.1.Profile = Escalation
Action.2.Type = ReinforceRandomTeam
Action.2.TeamGroup = FirstWave
Action.2.Count = 2
Action.2.Stream = WaveRng
Action.2.At = Region NorthRoad
```

`ReinforceRandomTeam` can also draw `RadarAPC`; its members then arrive
loaded in APCs at a random `NorthRoad` cell and unload before attacking the
tagged radar dome and the defenders' team.

## 3. References and provenance

Sources are those in [map-scripting.md](map-scripting.md#3-references-and-lessons);
no additional provenance is claimed.

- **Westwood/EA 2D titles (Red Alert 2 / Yuri's Revenge, Tiberian Sun).**
  FinalAlert 2 `FAData.ini` and FinalSun `FSData.ini` document team types,
  team orders, trigger actions and typed team parameters. Used for the team
  order vocabulary and typed team references; RA2/YR-only team scripts and
  owners are not claimed for RA1.
- **Generals: Zero Hour.** The released World Builder and script sources show
  teams with typed order scripts, reinforcement and AI script actions, and a
  separate AI/script layer. Used for the separation of team orders from AI
  behaviour switches and reusable AI profiles; no Generals script file or
  engine API is adopted.
- **OpenRA.** The Conditions and Mapping pages show named actors and
  condition-driven behaviour. Used for named tags and teams instead of
  numeric indices; OpenRA Lua scripting is not adopted.
- **Ares.** Trigger Events/Actions documentation describes team-related
  extensions and persistent versus non-persistent state. Used for saving team
  cursor, delay and profile state; Ares IDs are not reused.
- **Phobos.** AI Scripting and Mapping documentation lists team delay and
  next-scenario actions and warns about vanilla compatibility. Used for the
  explicit `TeamDelaySeconds`/`AttackDelaySeconds` profile fields and the
  opt-in version gate; Phobos numbers are not reused.
- **Vinifera.** Mapping documentation lists typed `NeedTeam`/`NeedTag`
  parameters and tag persistence on AI deploy. Used for typed team fields and
  for keeping team state independent of owner/deploy transitions.
- **RedAlert1-NG legacy engine.** `TeamTypeClass`, `TeamClass`,
  `TeamMissionClass` and the team/action catalogue in
  [map-scripting.md](map-scripting.md#15-team-mission-catalogue-and-teamtype-limitations)
  supply the behaviours being formalised: Create Team versus Reinforcement,
  Destroy Team, Hunt, team creation limits and the waypoint-only origin that
  v2 `Origin=Region` and `Transport` replace.

## 4. Engine dependencies

- Team type loader fields for origin region/pick/stream, transport and
  veterancy; team creation path supporting pre-loaded cargo and owned
  transports; deterministic region cell choice.
- Per-instance stable ordinals and saved order cursor/wait state (v1 already
  saves cursors); team group validation.
- Order execution for `AttackMove`, `Defend`, `LoadTransport`, extended
  `Attack`/`Escort` targets and deterministic targeting priorities.
- Member transfer that moves existing objects between live team instances
  without changing identity, health, cargo or veterancy; `Max` enforcement.
- AI house state for base building, attack permission, autocreate, team and
  attack delays, with save support and deterministic application from
  `ApplyAIProfile`.
- Random streams shared with
  [map-variables-and-campaigns.md](map-variables-and-campaigns.md#22-random-streams).

## 5. Acceptance checks

1. `Origin=Region` with `OriginPick=First` always reinforces at the same
   usable cell; `Random` with a fixed stream picks the same cell on every
   peer and after reload, falling back through ring order when occupied.
2. A team with `Transport=APC` and seven members spawns the required number
   of owned APCs with all members loaded; `Move` moves the APCs, `Unload`
   fires `TransportExited` per passenger, `TransportEmpty` becomes true, and
   invalid transport types fail validation.
3. `ReinforceRandomTeam Count=2` over a three-team group selects the same two
   types in the same order from a fixed stream on every peer; a full team is
   skipped without a replacement pick; `Max` is never exceeded.
4. `ApplyAIProfile` toggles base building, attacks, autocreate, team delay
   and attack delay independently; absent fields keep their previous value;
   a profile applied to a human house logs a warning and changes nothing.
5. `Attack Team=RadarDefenders` engages live instances of that team and ends
   when none remain; `Attack House=Enemies Priority=Random Stream=X` picks
   identical targets on all peers; `Priority=Nearest` breaks ties by stable
   object order.
6. `AttackMove` engages encountered enemies and still completes on arrival;
   `Defend Seconds=0` ends when its tag dies; `LoadTransport` completes when
   full, loaded, or the transport is lost.
7. `TransferTeamMembers` moves members in creation order, respects
   `MemberType`, `Count`, `To`'s `Max` and health/cargo/veterancy; a new `To`
   instance is created when none exists; excess members remain in `From`.
8. `RetaskTeam Restart=yes` returns every selected instance to step 01 without
   firing `TeamOrdersDone`; `Restart=no` keeps the cursor only for the same
   order set; v1 `SetTeamOrders` behaves identically to `Instance=All,
   Restart=yes`.
9. `Instance=Oldest` and `Newest` address the expected instance after several
   reinforcements and after save/load; ordinals stay stable.
10. Team cursors, delays, transport cargo, group draws and AI profile values
    produce identical team-action logs across peers and across reload.
