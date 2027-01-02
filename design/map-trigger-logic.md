# Trigger logic: rules, nesting, timing and control

**Status:** proposed follow-on (MS2 v2), not implemented. It extends the MS2 v1
foundation in [map-scripting.md](map-scripting.md) (sections 2.2-2.3 and 2.8).
This document only adds typed INI catalogue entries; it introduces no embedded
language, expressions, functions or script blocks. A map uses v2 features only
with `[MS2] Version=2`; `Version=1` maps keep v1 semantics unchanged.

Sibling documents: [map-events-and-conditions.md](map-events-and-conditions.md),
[map-actions.md](map-actions.md), [map-team-and-ai.md](map-team-and-ai.md),
[map-variables-and-campaigns.md](map-variables-and-campaigns.md),
[map-objectives-and-presentation.md](map-objectives-and-presentation.md) and
[map-mission-examples.md](map-mission-examples.md).

## 1. Scope and version

v1 already defines one `For` context, `When=All|Any`, numeric condition and
action rows, edge and level conditions, `Fire=Once|Repeat`, `CooldownSeconds`,
`Priority`, `Start=Disabled`, `EnableRule`/`DisableRule` and `RearmRule`.
v2 adds, without changing any v1 meaning: nested condition groups (AND, OR,
NOT), random and per-action delays, finite repetition, `ForceRule` with loop
guards, rule groups used as folders and batch switches, random rule selection,
difficulty filters, per-player and per-house rule instances, and explicit
failure action lists. Conventions from v1 still apply: identifiers are ASCII
`[A-Za-z_][A-Za-z0-9_]*`, references are names, durations are integer
simulation seconds, and a failed validation is a map load error.

## 2. Catalogue and semantics

### 2.1 Evaluation model

The v1 tick phases are kept (drain notifications, snapshot, collect due rules,
execute, clear). v2 fixes the details tests depend on:

1. Rules become due only from the snapshot and the tick's notification buffer.
2. All due rules are collected before any action runs. Collection includes the
   force closure of section 2.7.
3. Due rules execute in priority order (higher first, ties by `[MS2.Rules]`
   declaration order), each rule's actions in numeric order, delayed actions
   at their due tick in the same order.
4. Variable, timer, objective and rule-state changes are visible from the next
   tick. Only `ForceRule` reaches other rules inside the same tick, and only
   through collection, never through a state read.
5. A rule instance executes at most once per tick. There are no same-tick
   cascades, so no action ordering can create a hidden feedback loop.

### 2.2 Condition groups: nested AND, OR and NOT

A condition group is a reusable named boolean node over ordinary catalogue
conditions. It is referenced as a condition, so arbitrary nesting of AND, OR
and NOT is expressed with typed rows and named groups, never with text
expressions.

```ini
[MS2.ConditionGroups]
StrongPoint = ConditionGroup
RadarQuiet = ConditionGroup

[MS2.ConditionGroup.StrongPoint]
When = All
Condition.1.Type = RegionOccupied
Condition.1.Region = RadarHill
Condition.1.House = Enemies
Condition.1.Min = 1
Condition.2.Type = RegionClear
Condition.2.Region = RadarHill
Condition.2.House = Self

[MS2.ConditionGroup.RadarQuiet]
When = Any
Condition.1.Type = VariableCompare
Condition.1.Variable = RadarAlert
Condition.1.Op = eq
Condition.1.Value = 0
Condition.2.Type = RuleFired
Condition.2.Rule = RadarWarned
Condition.2.Not = yes
```

A rule uses a group like any other condition:

```ini
[MS2.Rule.RadarAssault]
For = Players
When = All
Condition.1.Type = ConditionGroup
Condition.1.Group = RadarQuiet
Condition.2.Type = ConditionGroup
Condition.2.Group = StrongPoint
Condition.2.Not = yes
```

| Field | Values | Meaning |
| --- | --- | --- |
| `When` | `All` (default) or `Any` | AND or OR over the group's rows. |
| `Condition.N.Type` | any condition name, or `ConditionGroup` | A leaf test or a nested group. |
| `Condition.N.Not` | `yes` / `no` (default) | Negates a level leaf or an edge-free group. |
| `Condition.N.Group` | condition group name | Required when `Type=ConditionGroup`. |

Rules and edge cases:

- Groups may nest up to depth 4 (a rule row counts as depth 0); at most 64
  groups, 32 rows per group. Direct or indirect cycles are validation errors.
  At most one `Not=yes` per row; double negation is written as a positive row.
- A group is **edge-bearing** when any leaf reachable through it is an Edge
  condition. `Not=yes` on an edge-bearing leaf or group is a validation error,
  as in v1: "the event did not happen" has no edge. Negate level facts only.
- A group has no latching of its own. Each leaf edge inside a group latches
  independently per rule instance. Two rules that include the same group both
  observe the same edge notification.
- `When=All` containing an edge leaf is true only in a tick where that edge
  was notified, all other leaves hold on the snapshot, and the rule is armed
  and eligible; `When=Any` accepts any single edge or level leaf.
- In the example, the rule row is true when the enemy holds the hill, no
  friendly object is on it, and neither alert condition is set.

### 2.3 Rule fields

v1 fields (`For`, `When`, `Condition.N.*`, `Action.N.*`, `Fire`, `CooldownSeconds`,
`Priority`, `Start`, `MissingHouse`) keep their v1 meaning. v2 adds:

| Field | Values | Default | Meaning |
| --- | --- | --- | --- |
| `Difficulty` | comma list of `Easy`, `Normal`, `Hard`, or `Any` | `Any` | Rule is eligible only on those session difficulties (2.9). |
| `FireCount` | `0` or `1..1000` | `0` | Only with `Fire=Repeat`: maximum successful firings; `0` is infinite. |
| `CooldownRandomMin` / `CooldownRandomMax` | `0..86400` | absent | If both are set, each cooldown is drawn uniformly inclusive instead of `CooldownSeconds`. |
| `CooldownStream` | stream name | required with random cooldown | Saved random stream, see [map-variables-and-campaigns.md](map-variables-and-campaigns.md#22-random-streams). |
| `DelaySeconds` | `0..3600` | `0` | Fixed delay between a rule becoming due and its actions executing (2.5). |
| `DelayRandomMin` / `DelayRandomMax` | `0..3600` | absent | If both are set, the rule delay is a uniform inclusive random draw; `DelaySeconds` is ignored. |
| `DelayStream` | stream name | required with random delay | Saved random stream for the rule delay. |
| `FailureFire` | `Off` (default), `Once`, `Repeat`, `Count` | `Off` | Enables the failure action list (2.11); `Count` needs `FailureCount`. |
| `FailureCount` | `1..1000` | absent | Budget for `FailureFire=Count`. |
| `FailureCooldownSeconds` | `0..86400` | `0` | Cooldown of the failure list after it runs. |
| `FailureAction.N.Type` and fields | any action row | absent | Failure action list, same row syntax as `Action.N.*`. |

Per rule there are still at most 32 `Condition.N.*`, 32 `Action.N.*` and 32
`FailureAction.N.*` rows; a `ConditionGroup` row counts as one condition.
`Action.N.DelaySeconds` (0..3600, default 0) delays that single action by a
fixed number of seconds after its rule firing; it is not available on
`FailureAction` rows to keep failure timing simple. Unknown fields, wrong
types and duplicate numbers remain validation errors.

### 2.4 Priorities and ordering

`Priority` is an integer in `-10000..10000`, higher runs first. Ties break by
position in `[MS2.Rules]`, never by section text order or hash order. Priority
never affects truth. A rule forced during collection takes its normal place in
the same order; it is not appended at the end. Delayed firings that become due
on the same tick execute in the same order among the tick's ordinary firings.

### 2.5 Delays

- A rule that becomes due is **pending** for its delay. At the delay tick its
  actions execute in the original rule order and action order, without
  re-evaluating conditions. Conditions may have become false meanwhile; this
  is intentional and documented, so mappers use delays for warnings and
  telegraphing, not for conditional commitments.
- Random delays draw `min + (next(Stream) mod (max - min + 1))` once at the
  moment the rule becomes due. `DelayRandomMin <= DelayRandomMax` is validated.
- A rule has at most one pending firing. While pending, the rule is ineligible
  for new firings and discards edge notifications like a cooling rule. A
  `Once` rule is not marked spent until its pending actions execute; a
  `Repeat`/`FireCount` budget is decremented at execution.
- `Action.N.DelaySeconds` sorts individual actions into later ticks. Actions
  of one firing due on the same tick keep numeric order. World commands stay
  in the tick command queue at the tick they actually execute.
- If the rule is disabled (directly, through its rule group, or by a
  `DisableRule` action committed on an earlier tick) while pending, the pending
  firing is cancelled without consuming fire budget or starting a cooldown.
- Pending firings and per-action countdowns are saved with their remaining
  ticks; they survive save/load and stay identical on all lockstep peers.

### 2.6 Cooldowns and repetition

- `Fire=Once` (default): one firing, then spent until `RearmRule`.
- `Fire=Repeat` with no `FireCount` or `FireCount=0`: infinite repetition.
- `Fire=Repeat` with `FireCount=N`: at most `N` successful firings in total,
  then spent. `Fire=Once` is equivalent to `N=1` except for validation
  warnings.
- `CooldownSeconds` (default 0) starts when the firing's actions execute, not
  when the rule becomes due. Random cooldown fields replace it with a uniform
  inclusive draw from `CooldownStream`, taken when the cooldown starts.
- During cooldown the rule is ineligible and edge notifications for it are
  discarded. Cooldowns tick down once per simulation tick, including while the
  rule is disabled; a level condition that is still true fires on the tick the
  cooldown reaches zero.
- `RearmRule` clears the pending firing, clears the cooldown and restores the
  fire budget (`Once` -> 1, `Repeat` with `FireCount` -> the
  original `FireCount`). It does not enable a disabled rule and does not touch the
  failure budget.
- `EnableRule`/`DisableRule` never rearm and never reset cooldowns.
- Validation warning: a repeating rule with only level conditions and zero
  cooldown can run every tick; this is allowed but flagged, as in v1.

### 2.7 Forcing rules and loop guards

`ForceRule` fires another rule without evaluating its conditions.

```ini
[MS2.Rule.RadarCounterFollowup]
For = USSR
When = All
Condition.1.Type = RuleFired
Condition.1.Rule = RadarCounter
Priority = 50
Action.1.Type = ForceRule
Action.1.Rule = CounterAttackWave
```

- **Collection closure.** Starting from rules that are due normally, rules are
  examined in priority/declaration order. If a collected rule has one or more
  `ForceRule` actions with no delay, each named target is added to the
  collected set (if not already present) and processed in the same order.
  Targets with a delayed `ForceRule` row are added when that action executes at
  its later tick, as a forced firing for that tick's collection.
- **Bypass.** A forced rule skips condition evaluation, `Difficulty`,
  `Start=Disabled`, spent budget and cooldown. Its `Action.N.*` rows run
  normally (delays included); its failure list never runs. Executing it
  consumes one fire, applies its cooldown and starts its pending delay.
- **Guards.** A rule cannot force itself (validation error). The force closure
  may add at most 64 forced rules per tick; further `ForceRule` rows are
  recorded as skipped with diagnostic `MS2_FORCE_LIMIT` and the tick continues.
  Static cycles between rules are allowed (the collected set is a set), but
  the editor shows a warning. A rule executes at most once per tick even if
  forced by several rules. Because state changes are visible next tick and
  every collected rule runs once, a cycle cannot loop within a tick.
- Validation also rejects unknown target rules, forcing a rule while naming a
  missing rule, and `ForceRule` inside `FailureAction` rows that would form a
  cycle through failure lists (warning only; runtime still bounded by the cap).

### 2.8 Rule groups and folders

Rule groups are editor folders with runtime meaning. A group lists rules; a
rule may be listed in at most one group.

```ini
[MS2.RuleGroups]
RadarDefence = RuleGroup

[MS2.RuleGroup.RadarDefence]
Folder = Act2/Radar
Members = RadarCaptured, RadarWarning, RadarReinforce, RadarCounter
```

- `Folder` is a display path (`/` separated, at most 64 characters) used by
  the editor and validation report only. `Members` is a comma list of rule
  names, at most 32, no duplicates.
- `EnableRuleGroup` / `DisableRuleGroup` with `Group=<name>` apply the v1
  `EnableRule` / `DisableRule` semantics to each member in declaration order.
- `EnableRandomRule` with `Group`, `Count` (1..16, default 1), `Stream` and
  optional `Rearm=yes|no` (default `no`) selects enabled candidates from the
  group: without `Rearm`, candidates are members that are disabled or spent;
  with `Rearm=yes`, all members are candidates. `Count` distinct candidates
  are picked by a partial Fisher-Yates pass in declaration order using the
  named stream, then enabled (and rearmed first when `Rearm=yes`). Fewer
  candidates than `Count` enables all candidates and logs `MS2_RANDOM_SHORT`.
- Pending firings of disabled members are cancelled as in 2.5.

### 2.9 Difficulty

`Difficulty` on a rule is a comma list of `Easy`, `Normal`, `Hard` or `Any`
(alias of all three). The session difficulty is a synchronized setting chosen
before scenario start in single player and fixed on every peer in multiplayer.
A rule whose list does not match is ineligible exactly like a disabled rule:
its conditions are not evaluated, its pending firing is cancelled on a change
of eligibility (difficulty cannot change in-mission, so this is a load-time
decision), and it consumes nothing. For finer in-rule tests use the
`DifficultyIs` condition in
[map-events-and-conditions.md](map-events-and-conditions.md#210-player-difficulty-and-session-conditions).

### 2.10 Per-player and per-house rules

`For` accepts the v1 values (concrete house, `Players`, `Allies`, `Enemies`,
`Any`) and two fan-out scopes:

| `For` value | Instances | House order |
| --- | --- | --- |
| `PerPlayer` | One rule instance per human house present at scenario start. | Synchronized human-house list order. |
| `PerHouse` | One per live house at scenario start (human, computer, neutral specials excluded unless listed). | House declaration order (`HousesType`). |

- Each instance owns its own fire budget, failure budget, cooldown, pending
  firing, delayed actions and edge latches. Instances are evaluated one after
  another in house order, each seeing the same pre-action snapshot, so two
  instances can both fire in the same tick.
- Inside a fan-out rule, `Self` in a condition or action `House` field means
  the instance's house; `Players`, `Allies`, `Enemies`, `Any` and concrete
  names keep their v1 meaning (`Players` is always all human houses). A
  house-scoped variable without an explicit `House` uses the instance house.
- Instances exist for the whole scenario: a human who disconnects keeps an
  instance (it continues to evaluate deterministically on all peers), and a
  house is never added mid-mission. Saves store one record per instance keyed
  by house name; adding or removing a human in the lobby changes the map's
  human list before start and therefore the compiled instance set.
- A fan-out rule cannot be listed in a rule group that mixes it with
  non-fan-out rules (validation error); `EnableRule`, `DisableRule`,
  `RearmRule` and `ForceRule` then require a `House` field naming the instance,
  or omit it to apply to every instance in house order. Group actions apply to
  all instances.
- Validation warning: `For=PerPlayer` with no `Self` or house-scoped variable
  in the rule usually means the shared `For=Players` form was intended.

### 2.11 Success and failure actions

A rule can react to its condition group being false without inventing an
inverted rule:

```ini
[MS2.Rule.RadarWindow]
For = Players
When = All
Condition.1.Type = RegionOccupied
Condition.1.Region = RadarHill
Condition.1.House = Self
Condition.1.Min = 1
FailureFire = Once
FailureCooldownSeconds = 0
FailureAction.1.Type = Message
FailureAction.1.Message = RadarLost
FailureAction.2.Type = SetObjective
FailureAction.2.Objective = HoldRadar
FailureAction.2.State = Failed
Action.1.Type = SetObjective
Action.1.Objective = HoldRadar
Action.1.State = Complete
```

- Success actions are the ordinary `Action.N.*` rows. Failure actions are
  `FailureAction.N.*`, evaluated only when `FailureFire` is not `Off`.
- A failure firing happens on a tick where the rule is eligible (enabled,
  difficulty matches, `Start` no longer blocks it), has failure budget, is not
  cooling and has no pending firing, and its condition group evaluates false.
- `FailureFire=Once` fires at most once until `RearmRule`; `Repeat` is
  infinite; `Count` uses `FailureCount`. `FailureCooldownSeconds` starts when
  failure actions execute. Success and failure budgets and cooldowns are
  independent: a success does not consume the failure budget and vice versa.
- Failure actions execute in the same tick's action phase, in rule order,
  action number order, without delay support. They obey `Priority` and
  snapshot rules like any action.
- Because an Edge condition is false on ticks without its notification, a
  failure list on a rule containing any Edge condition is a validation warning
  unless `FailureCooldownSeconds > 0`; mappers should use level-only rules for
  failure reactions. `FailureFire=Repeat` with `FailureCooldownSeconds=0` and
  only level conditions is the same "runs every tick" warning as in 2.6.

### 2.12 Determinism, saves and multiplayer

All v2 additions are integer, tick based and free of pointer, locale or host
UI reads. Random draws always name a saved stream and are consumed in
evaluation order: rule firings in rule order, then actions in action order,
then rule instances in house order. The v1 save chunk is extended with, per
rule and per instance: success and failure remaining budgets, cooldown ticks,
pending firing and its remaining ticks, delayed action entries; plus RNG
stream states. The notification buffer, collection set, force set and one-tick
latches remain transient and are never saved. Loading refuses mismatched map
digests or catalogue versions, as in v1.

### 2.13 Caps and validation

v2 caps: 256 rules, 64 condition groups (32 rows, depth 4), 64 rule groups
(32 members), 32 success actions plus 32 failure actions per rule, 64 forced
rules per tick, delays 0..3600 seconds, priority -10000..10000. Errors:
cycles in condition groups, unknown group/target rule/stream, random bounds
with missing companion field or min greater than max, negated edge (leaf or
group), self-forcing, fan-out rule in a mixed group, `FireCount` without
`Fire=Repeat`. Warnings: static force cycle, edge rule with failure list,
level-only failure repeat without cooldown, per-player rule without `Self`.
Runtime diagnostics (`MS2_FORCE_LIMIT`, `MS2_RANDOM_SHORT`) never abort the
mission and are recorded in the mission log.

### 2.14 Example

```ini
[MS2.RuleGroups]
RadarDefence = RuleGroup

[MS2.RuleGroup.RadarDefence]
Folder = Act2/Radar
Members = RadarCaptured, RadarThreat, RadarCounter

[MS2.Rule.RadarCounter]
For = USSR
When = All
Condition.1.Type = ConditionGroup
Condition.1.Group = StrongPoint
Condition.2.Type = TimerExpired
Condition.2.Timer = CounterWindow
Condition.2.Not = yes
DelayRandomMin = 5
DelayRandomMax = 10
DelayStream = RuleRng
Fire = Repeat
FireCount = 3
CooldownSeconds = 300
Difficulty = Normal, Hard
Priority = 60
Action.1.Type = ReinforceTeam
Action.1.Team = RadarTank
Action.2.Type = Message
Action.2.Message = RadarThreatWarn
Action.3.Type = ForceRule
Action.3.Rule = RadarProbe
FailureFire = Once
FailureAction.1.Type = SetVariable
FailureAction.1.Variable = RadarAlert
FailureAction.1.Value = 1
```

The rule evaluates the `StrongPoint` group against the snapshot, fires at most
three times, waits a random 5-10 seconds before acting, announces, reinforces
and forces a probe rule, then rests 300 seconds. If its conditions fail while
it is eligible, the single failure action raises `RadarAlert`.

## 3. References and provenance

Grouped sources reused from the reference list in
[map-scripting.md](map-scripting.md#3-references-and-lessons); no new
provenance is claimed.

- **Westwood/EA 2D titles (Red Alert 2 / Yuri's Revenge, Tiberian Sun).**
  FinalAlert 2 `FAData.ini` (`[EventsRA2]`, `[ActionsRA2]`, `[ParamTypes]`)
  and FinalSun `FSData.ini` (`[Events]`, `[Actions]`) show typed parameters
  and metadata beside entries (including a random-delay event). Used for the
  typed-field and delay vocabulary; RA2/YR-only actions are not claimed as
  RA1 features.
- **Generals: Zero Hour.** EA's World Builder and engine script sources
  (`ScriptDialog.cpp`, `EditAction.cpp`, `ScriptConditions.h`,
  `ScriptActions.h`) group scripts in editable trees with typed parameters
  and verify them before play. Used for the lesson of editor-side grouping and
  verification: rule groups and folders, catalogue-driven forms. Generals
  script trees, pseudo-code and engine APIs are not adopted.
- **OpenRA.** The Conditions wiki page describes condition sources and boolean
  consumers. Used for the separation of condition producers from boolean
  consumers: named `ConditionGroup` nodes with `All`/`Any`/`Not`. OpenRA's Lua
  API is out of scope.
- **Ares.** Trigger Events/Actions documentation separates persistent from
  non-persistent events and describes incidental versus situational events.
  Used for edge latching and for keeping edge negation invalid; Ares event
  numbers are not reused.
- **Phobos.** AI Scripting and Mapping documentation adds variable predicates
  and extension actions and warns that extended maps may not load in vanilla.
  Used for the opt-in version gate and sparse names instead of numeric ID
  ranges.
- **Vinifera.** Mapping documentation describes typed action parameter
  descriptors (`NeedTeam`, `NeedTrigger`, `NeedTag`) and variable templates.
  Used for typed references and validation; Vinifera features are not asserted
  to exist in RA1.
- **RedAlert1-NG legacy engine.** `TEventType`, `TActionType`,
  `TriggerClass` and the legacy "Force Trigger" action (22) spring a trigger
  instance with a synthetic event. Used as the failure model that `ForceRule`
  replaces with an explicit, ordered, capped closure.

## 4. Engine dependencies

- Catalogue/compiler: v2 schema rows, condition-group and rule-group
  compilation, cycle detection, instance sets, digest coverage.
- Runtime: collection closure with per-tick cap, pending/delayed action queues,
  per-instance rule state, two independent budgets/cooldowns.
- Random streams: named saved streams and consumer order from
  [map-variables-and-campaigns.md](map-variables-and-campaigns.md#22-random-streams).
- Rules-state save chunk extension (versioned v2) with pending and delayed
  entries; map digest and save compatibility checks.
- Difficulty and synchronized human-house list access from simulation state.
- Editor: folders from `RuleGroup.Folder`, nested group editing, validation
  warnings; no expression parser.

## 5. Acceptance checks

1. A two-level `All(Any(A,B), Not(C))` group fires on A and again only after
   reset on B, and never when C holds; `Not=yes` on a group containing an edge
   is rejected at validation.
2. Two rules due from one edge both run in priority then declaration order,
   each seeing the pre-action snapshot; a variable set by the first is read by
   the second only next tick.
3. `DelaySeconds=10` executes actions ten ticks-seconds later even if the
   level condition became false; save at delay 4, load, and observe execution
   at the same tick on every peer. `Action.N.DelaySeconds` shifts only that
   action.
4. `Fire=Repeat, FireCount=3, CooldownSeconds=30` fires at ticks T, T+30 and
   T+60 and never again; `RearmRule` restores one more firing; with
   `FireCount` absent it fires indefinitely. Random cooldown values match a
   recorded stream and survive save/load.
5. A level condition that stays true through a cooldown fires on the tick the
   cooldown ends; an edge arriving during cooldown is discarded.
6. `ForceRule` runs a disabled, spent or cooling target once in the same tick
   and consumes its budget; a cycle A->B->A executes each rule once; a chain
   over 64 forced rules stops with `MS2_FORCE_LIMIT`; self-force fails
   validation.
7. `DisableRuleGroup` cancels a pending member firing without consuming
   budget; `EnableRandomRule` with a fixed stream enables the same candidates
   on every peer and after reload.
8. A `Difficulty=Hard` rule is inert on Normal and consumes no edge; a
   `PerPlayer` rule with `House=Self` keeps independent fire counts and
   cooldowns per human in a two-player co-op save.
9. `FailureFire=Once` runs its failure actions exactly once while conditions
   stay false, independently of a later success; the edge-rule warning is
   reported for an edge condition with a failure list and zero cooldown.
10. Determinism: the same map, seed and input commands produce identical rule,
    variable and action-tick logs across peers and across a save/load pair.
