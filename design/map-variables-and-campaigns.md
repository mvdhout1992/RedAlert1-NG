# Variables, clocks and campaigns: v2 state, arithmetic and persistence

**Status:** proposed follow-on (MS2 v2), not implemented. It extends MS2 v1
variables and timers from [map-scripting.md](map-scripting.md) (section 2.2)
and relies on the rule engine in
[map-trigger-logic.md](map-trigger-logic.md). Typed INI only, no expressions;
`Version=1` maps keep v1 semantics.

Siblings: [map-events-and-conditions.md](map-events-and-conditions.md),
[map-actions.md](map-actions.md), [map-team-and-ai.md](map-team-and-ai.md),
[map-objectives-and-presentation.md](map-objectives-and-presentation.md),
[map-mission-examples.md](map-mission-examples.md).

## 1. Scope and version

v1 gives signed 32-bit `Global` and `House` variables with `Initial`, `Min`
and `Max`, named countdown timers, literal `VariableCompare`, `SetVariable`,
`AddVariable` and the timer actions. v2 adds `Scope=Campaign`, named random
streams, variable-versus-variable, credits and health comparisons, copy,
multiply, divide, modulo and random actions, read actions for object counts,
credits, timers and clocks, count-up clocks, campaign variables, next-mission
selection, and the save and co-op rules for all of it. Clamping always uses a
wider intermediate and then clamps to `[Min, Max]` of the target variable.

## 2. Catalogue

### 2.1 Variables and campaign scope

`[MS2.Variables]` entries keep v1 syntax with one new scope:

```ini
[MS2.Variables]
Escalation = Scope=Global, Initial=0, Min=0, Max=5
WaveKills = Scope=House, Initial=0, Min=0, Max=100
LabAccess = Scope=Campaign, Initial=0, Min=0, Max=1

[MS2.Campaign]
Id = SovietLab
```

- `Scope=Global` and `Scope=House` are unchanged; house-scoped reads and
  writes use the rule's `For` or instance house (`Self`) unless the field
  names `House` explicitly.
- `Scope=Campaign` stores one signed 32-bit value per `[MS2.Campaign] Id`
  and variable name. `[MS2.Campaign] Id=<identifier>` is mandatory when any
  campaign variable exists. Values are flushed to the campaign store only
  when the mission ends in a win for `Players`; a loss, abort or restart does
  not write. The next mission reads a stored value when present, otherwise
  uses `Initial`; loaded values are clamped to `[Min, Max]`.
- Campaign scope exists only in single-player campaign play. Outside it
  (skirmish, multiplayer, co-op) a campaign variable behaves as an in-memory
  `Global` variable and is never flushed; `SetNextMission` is skipped with
  `MS2_CAMPAIGN_MP`. A map with `[Basic] IsCoopMode=yes` using either is a
  validation warning shown in the editor.
- Caps: 64 variables, 32 timers, 32 clocks, 32 random streams. Duplicate
  names across kinds are allowed (separate namespaces), duplicates within a
  kind are errors.

### 2.2 Random streams

Every random consumer names a saved stream; there is no implicit global RNG.

```ini
[MS2.RandomStreams]
WaveRng = Stream
StrikeRng = Stream

[MS2.RandomStream.WaveRng]
Seed = 305419896
```

`Seed` is a decimal unsigned 32-bit value (`0..4294967295`), required and
fixed in the map so every peer starts identically. The generator algorithm is
part of the Version=2 catalogue specification and cannot change without a
version bump. Each stream stores its full 32-bit state in saves; loading
resumes the exact sequence. Consumers are: v1 `RandomChance`, `RandomVariable`,
rule delay and cooldown random fields, `EnableRandomRule`, `FireSuperweaponRandom`,
`ReinforceRandomTeam`, team `OriginPick=Random`, and order `Priority=Random`.
Draws happen in deterministic evaluation order (rules by priority and
declaration, instances by house order, actions by number) and every consumer
takes exactly one draw (`min + (next(Stream) mod (max - min + 1))`, or the
partial shuffle defined by its action). Two consumers sharing one stream stay
deterministic but are order-sensitive; the validator warns when one stream is
used both for gameplay effects and for presentation-adjacent choices.

### 2.3 Comparison conditions

All are Level, pure snapshot reads, with `Op` in `eq|ne|lt|le|gt|ge`
(signed 32-bit comparison).

| Condition | Fields | Compares |
| --- | --- | --- |
| `VariableCompare` (v1) | `Variable`, `House?`, `Op`, `Value` | `Variable <Op> Value` (literal). |
| `VariableCompareVariable` | `Variable`, `House?`, `Op`, `Other`, `OtherHouse?` | `Variable <Op> Other`, with each house scope resolved from its own house or the rule house. |
| `VariableCompareCredits` | `Variable`, `House?`, `Op`, `CreditsHouse`, `Offset?=0` | `Variable <Op> (Available_Money() + Offset)`. |
| `VariableCompareHealth` | `Variable`, `House?`, `Op`, `Tag`, `Mode?=Percent|Points` (default Percent), `Offset?=0` | `Variable <Op> (health + Offset)`, where `Percent = floor(100 * strength / max)` and `Points = current strength`. False while the tag is dead. |

### 2.4 Variable actions

| Action | Fields | Behaviour and edge cases |
| --- | --- | --- |
| `CopyVariable` | `Variable`, `House?`, `Source`, `SourceHouse?` | `Variable = Source`, clamped to the target's bounds. |
| `MultiplyVariable` | `Variable`, `House?`, `Factor` (-1000000..1000000) | `Variable = clamp(Variable * Factor)` using a 64-bit intermediate. |
| `DivideVariable` | `Variable`, `House?`, `Divisor` (-1000000..1000000, non-zero) | Integer division truncating toward zero (`-7 / 2 = -3`), then clamped. `Divisor=0` is a validation error; there is no variable divisor. |
| `ModuloVariable` | `Variable`, `House?`, `Divisor` (non-zero) | Remainder with the sign of the dividend (`-7 mod 2 = -1`), stored clamped. |
| `RandomVariable` | `Variable`, `House?`, `Min`, `Max` (inclusive, `Min <= Max`), `Stream` | Draws uniformly in `[Min, Max]` from `Stream` and stores the result, clamped to the variable bounds. The draw happens once when the action executes. |
| `ReadObjectCount` | `Variable`, `House?` (destination), `CountHouse`, `Class?`, `Type?` | Stores the count of live completed objects owned by `CountHouse` (same counting rules as v1 `ObjectCount`), clamped. |
| `ReadCredits` | `Variable`, `House?`, `CreditsHouse` | Stores `Available_Money()` of `CreditsHouse`. |
| `ReadTimer` | `Variable`, `House?`, `Timer`, `Mode?=Remaining|Elapsed` (default Remaining) | Stores whole seconds: remaining ticks divided by `TICKS_PER_SECOND` (floor), or the timer's initial duration minus that value. A stopped timer reports its frozen value. |
| `ReadClock` | `Variable`, `House?`, `Clock` | Stores the clock's whole elapsed seconds (floor). |

`SetVariable` and `AddVariable` (v1) are unchanged, including clamping.
Reading a variable that belongs to a house not present in the scenario is a
validation error, like any other house reference.

### 2.5 Clocks

Timers (v1) count down and expire once; clocks count up and support repeated
threshold crossings.

```ini
[MS2.Clocks]
Battle = Clock

[MS2.Clock.Battle]
Start = Scenario
```

`Start=Manual|Scenario` (default Manual). A clock starts at zero, advances by
one simulation tick per tick while running, and stops when stopped. A
`Seconds` threshold compares against whole elapsed seconds. Clocks are saved
with exact tick counts. Actions: `StartClock` (`Clock`; no-op when already
running), `StopClock` (`Clock`; preserves value), `ResetClock` (`Clock`; value
zero, stopped), `SetClock` (`Clock`, `Seconds`; sets value, running state
unchanged). Conditions: `ClockAtLeast` (Level: `Clock`, `Seconds`; true while
elapsed `>= Seconds`; `Seconds=0` is always true) and `ClockReached` (Edge:
`Clock`, `Seconds`; true only on the tick the clock first reaches or passes
`Seconds` after being started or reset).

### 2.6 Campaign flow and next mission

`SetNextMission` (`Scenario=<scenario name>`; single-player only) sets the
next scenario used when this mission ends in a win for `Players`. The name is
the RA1 scenario identifier in the same form as the legacy `NextScenario`
value and is validated against the installed scenario list at load. Without
this action the legacy next-scenario chain is untouched. The chosen name is
saved with the mission state and applied only after `Win` commits; on loss it
is discarded. In co-op or multiplayer it is skipped with `MS2_CAMPAIGN_MP`.

### 2.7 Save, load and co-op semantics

- The MS2 save chunk stores Global and House variable values, Campaign
  variable working copies, timer and clock ticks and running states, the
  chosen next mission, and every random stream state. Load continues at the
  next tick with identical values; a save is refused on digest or version
  mismatch as in v1.
- The campaign store is separate from save games: mid-mission save/load
  restores the working copies, and the store is written once on win. Starting
  a different campaign does not touch it because records are keyed by
  `[MS2.Campaign] Id`.
- Co-op/multiplayer: `RandomVariable` and all stream consumers are
  deterministic and saved; house-scoped variables exist for every house in
  the compiled scenario, including a human house whose player disconnects, so
  all peers keep evaluating identically. `Scope=Campaign` and
  `SetNextMission` are unavailable and logged. `ActiveHumanCount` scaling is
  deterministic because it reads the synchronized human list.
- Legacy maps without MS2 and v1 variables/timers are unaffected; legacy
  `Scen.GlobalFlags` and mission timer remain separate, and no implicit
  bridge exists.

### 2.8 Validation

Errors: zero divisor; `Min > Max`; seed outside range; unknown stream,
variable, timer, clock or house; `Scope=Campaign` without `[MS2.Campaign] Id`;
duplicate names in a kind; `SetNextMission` with unknown scenario. Warnings:
campaign scope or next mission in a co-op map; one stream shared by gameplay
and selection consumers; campaign variable not referenced by any condition,
action or message; `CopyVariable` to itself; clock never started.

### 2.9 Example

```ini
[MS2.RandomStreams]
WaveRng = Stream
[MS2.RandomStream.WaveRng]
Seed = 20270102

[MS2.Variables]
NextWaveSeconds = Scope=Global, Initial=60, Min=30, Max=300
WavesSurvived = Scope=Global, Initial=0, Min=0, Max=99
LabKey = Scope=Campaign, Initial=0, Min=0, Max=1
VeteranBonus = Scope=House, Initial=0, Min=0, Max=50

[MS2.Clocks]
Survival = Clock
[MS2.Clock.Survival]
Start = Scenario

[MS2.Rule.NextWave]
For = Players
When = Any
Condition.1.Type = ClockReached
Condition.1.Clock = Survival
Condition.1.Seconds = 120
Condition.2.Type = VariableCompareCredits
Condition.2.Variable = WavesSurvived
Condition.2.Op = ge
Condition.2.CreditsHouse = Greece
Condition.2.Offset = 3
Fire = Repeat
CooldownSeconds = 5
Action.1.Type = RandomVariable
Action.1.Variable = NextWaveSeconds
Action.1.Min = 30
Action.1.Max = 90
Action.1.Stream = WaveRng
Action.2.Type = ReadClock
Action.2.Variable = VeteranBonus
Action.2.Clock = Survival
Action.3.Type = MultiplyVariable
Action.3.Variable = VeteranBonus
Action.3.Factor = 2
Action.4.Type = DivideVariable
Action.4.Variable = VeteranBonus
Action.4.Divisor = 60
```

`RandomVariable` draws the next wave interval, `ReadClock` reads elapsed
seconds (per house for `PerHouse` rules), and `VeteranBonus` becomes elapsed
minutes times two. `ClockReached` is an edge: it fires only on the tick the
battle clock passes 120 seconds.

## 3. References and provenance

Sources are those in [map-scripting.md](map-scripting.md#3-references-and-lessons);
no other provenance is claimed.

- **Tiberian Sun (FinalSun `FSData.ini`).** Local/global variable events,
  random delay and threshold predicates plus a parameter-type table. Used for
  the split of variable scopes and threshold comparisons; numeric variable
  indices are deliberately not copied.
- **Phobos.** AI Scripting and Mapping documentation provides
  variable-comparison events and unlimited global/local variables and warns
  about vanilla compatibility. Used for the variable-comparison condition
  family and the version gate; Phobos IDs and YR-only features are not
  imported.
- **Vinifera.** Mapping documentation describes up to 500 signed local and
  global variables and enhanced text triggers with variable templates. Used
  for the extended variable range and for message substitution; Vinifera
  storage formats and limits are not claimed for RA1.
- **Ares.** Trigger documentation distinguishes persistent from
  non-persistent state. Used for the rule that all variable, clock, stream
  and pending-next-mission state is saved while transient buffers are not.
- **OpenRA.** Conditions wiki separates condition sources from consumers.
  Used for keeping variable and clock reads pure snapshot conditions.
- **Generals: Zero Hour.** Released script sources show player/team script
  state and campaign flow as engine data. Used for the campaign-variable and
  next-mission split; no Generals flag/script API is adopted.
- **RedAlert1-NG legacy engine.** `Scen.GlobalFlags`, the mission timer
  actions (timer start/stop/extend/shorten/set) and `Scen.NextScenario`
  described in [map-scripting.md](map-scripting.md#14-action-catalogue) are
  the legacy behaviours MS2 keeps separate and never mutates implicitly.

## 4. Engine dependencies

- Catalogue extension for `Scope=Campaign`, streams, clocks and read
  actions; deterministic 32-bit generator specified in the catalogue version.
- Save chunk storing variables, timers, clocks, stream states and next
  mission; campaign store keyed by campaign id, written at win, read at
  mission start, with clamping and corruption fallback to `Initial`.
- Scenario flow hook to apply `SetNextMission` at result commit in single
  player only; campaign start hook to load stored values.
- Read access to `Available_Money()`, object counts under the v1 counting
  rules, timer ticks and clock ticks.
- Validation against installed scenarios for `SetNextMission`.

## 5. Acceptance checks

1. `VariableCompareVariable` compares two variables with all six operators,
   resolving separate `House` scopes correctly in a `PerHouse` rule.
2. `VariableCompareCredits Offset=200` is true exactly when the variable is
   at least the house credits plus 200; `VariableCompareHealth` reports floor
   percent and is false for a dead tag.
3. `MultiplyVariable` clamps on 64-bit overflow (`Max=1000`, factor 1000);
   `DivideVariable` truncates toward zero for negative values; `ModuloVariable`
   keeps the dividend sign; a zero `Divisor` fails validation.
4. `RandomVariable Min=5 Max=5` always yields 5 and still consumes one draw;
   with a fixed seed the sequence is identical across peers and after
   save/load; `Stream` state resumes exactly.
5. `ReadObjectCount`, `ReadCredits`, `ReadTimer Remaining|Elapsed` and
   `ReadClock` store the documented whole-second values; a stopped timer
   reports its frozen value.
6. `ClockReached Seconds=60` fires once at 60 and not again; after
   `ResetClock` and restart it fires again at 60; `ClockAtLeast` is a level
   condition; all clock actions preserve or change running state as specified.
7. Campaign variables use `Initial` on a fresh store, are clamped when loaded,
   are flushed only on win, restore correctly in a mid-mission save, and are
   ignored without flushing in skirmish or co-op with `MS2_CAMPAIGN_MP`.
8. `SetNextMission` selects the validated scenario on win, is discarded on
   loss, survives save/load, and is skipped with a log in multiplayer; absent
   it, the legacy next scenario is unchanged.
9. A two-player co-op mission with `RandomVariable` and a `PerHouse` rule
   produces identical variable and stream values on both peers after a
   disconnect of one human and after a save/load pair.
