# Mission examples: five worked MS2 v2 scenarios

**Status:** proposed follow-on (MS2 v2), not implemented. Every scenario is a
mapper-facing typed INI example built from the catalogues in
[map-trigger-logic.md](map-trigger-logic.md),
[map-events-and-conditions.md](map-events-and-conditions.md),
[map-actions.md](map-actions.md), [map-team-and-ai.md](map-team-and-ai.md),
[map-variables-and-campaigns.md](map-variables-and-campaigns.md) and
[map-objectives-and-presentation.md](map-objectives-and-presentation.md),
extending the basis in [map-scripting.md](map-scripting.md). Fragments are
partial: each map also has `[MS2] Version=2`, its regions, tags, teams,
messages and objectives as listed under "Assumed bindings". Type names
(`E1`, `E3`, `HTNK`, `V2`, `WEAP`, `SAM`, `ATECH`, `MRJ`), warheads and
animations follow RA1 naming and are resolved at validation. No scenario
uses legacy trigger IDs, and every fragment is proposed, not implemented.

## 1. Scenario bindings and conventions

All five maps assume `[MS2] Version=2`, identifiers as in v1, and durations in
simulation seconds. "Assumed bindings" lists names the fragment references;
all of them must be declared in the same map. Test descriptions state the
condition or action under test and the expected observable result.

## 2. Worked scenarios

### 2.1 SovietCounterattack

**Intent.** After Greece captures the Soviet radar dome, holds it for three
minutes with at least 2000 credits and a war factory, the first Soviet
counterattack fires once: 2000 credits are deducted, two teams assault the
radar, a warning is shown and a counter is incremented. Further waves repeat
on a five-minute cooldown while the conditions still hold.

**Assumed bindings.** Human `Greece`; AI `USSR`. Region `RadarYard` (around
the radar), `RadarApproach` (staging area). Tag `RadarDome` (pre-placed USSR
radar building). Teams `RadarTank`, `RadarInfantry` with `Origin=Region=
SovietGates` and order set `AssaultRadar`; stream `RaidRng`; waypoints 40-42
in `SovietGates`.

```ini
[MS2.Variables]
RadarCaptured = Scope=Global, Initial=0, Min=0, Max=1
CounterCount = Scope=Global, Initial=0, Min=0, Max=9

[MS2.Clocks]
HoldClock = Clock
[MS2.Clock.HoldClock]
Start = Manual

[MS2.RandomStreams]
RaidRng = Stream
[MS2.RandomStream.RaidRng]
Seed = 77123

[MS2.Teams]
RadarTank = Team
RadarInfantry = Team
[MS2.Team.RadarTank]
Owner = USSR
Origin = Region=SovietGates
OriginPick = Random
OriginStream = RaidRng
Members = HTNK:3
Max = 2
Priority = 8
Flags = Recruitable, Prebuilt
Orders = AssaultRadar
[MS2.Team.RadarInfantry]
Owner = USSR
Origin = Region=SovietGates
Members = E1:4,E3:2
Max = 2
Priority = 7
Flags = Recruitable, Prebuilt
Orders = AssaultRadar

[MS2.OrderSets]
AssaultRadar = OrderSet
[MS2.OrderSet.AssaultRadar]
01 = Move Region=RadarApproach Formation=Tight
02 = Attack Tag=RadarDome Priority=Nearest
03 = Guard Region=RadarApproach Seconds=30
04 = Stop

[MS2.Messages]
RadarCapturedMsg = Radar dome captured. Hold the position.
SovietWarning = Soviet counterattack is hitting our supplies! Two attack groups inbound to the radar.
SovietWaveMsg = The Soviets are attacking the radar again.

[MS2.RuleGroups]
SovietCounterattack = RuleGroup
[MS2.RuleGroup.SovietCounterattack]
Folder = Act2/RadarCounter
Members = RadarSeized, SovietCounter, SovietCounterWaves

[MS2.Rules]
RadarSeized = Rule
SovietCounter = Rule
SovietCounterWaves = Rule
[MS2.Rule.RadarSeized]
For = Players
When = All
Condition.1.Type = ObjectCaptured
Condition.1.Tag = RadarDome
Condition.1.By = Players
Fire = Once
Priority = 100
Action.1.Type = SetVariable
Action.1.Variable = RadarCaptured
Action.1.Value = 1
Action.2.Type = StartClock
Action.2.Clock = HoldClock
Action.3.Type = Message
Action.3.Message = RadarCapturedMsg

[MS2.Rule.SovietCounter]
For = USSR
When = All
Condition.1.Type = ObjectOwnedBy
Condition.1.Tag = RadarDome
Condition.1.House = Players
Condition.2.Type = CreditsAtLeast
Condition.2.House = Players
Condition.2.Amount = 2000
Condition.3.Type = ClockAtLeast
Condition.3.Clock = HoldClock
Condition.3.Seconds = 180
Condition.4.Type = ObjectCount
Condition.4.House = Players
Condition.4.Type = WEAP
Condition.4.Min = 1
Condition.5.Type = RuleFired
Condition.5.Rule = SovietCounter
Condition.5.Not = yes
Fire = Once
Priority = 90
Action.1.Type = GiveCredits
Action.1.House = Players
Action.1.Amount = -2000
Action.2.Type = Message
Action.2.Message = SovietWarning
Action.3.Type = ReinforceTeam
Action.3.Team = RadarTank
Action.4.Type = ReinforceTeam
Action.4.Team = RadarInfantry
Action.5.Type = AddVariable
Action.5.Variable = CounterCount
Action.5.Delta = 1

[MS2.Rule.SovietCounterWaves]
For = USSR
When = All
Condition.1.Type = ObjectOwnedBy
Condition.1.Tag = RadarDome
Condition.1.House = Players
Condition.2.Type = CreditsAtLeast
Condition.2.House = Players
Condition.2.Amount = 2000
Condition.3.Type = ObjectCount
Condition.3.House = Players
Condition.3.Type = WEAP
Condition.3.Min = 1
Condition.4.Type = RuleFired
Condition.4.Rule = SovietCounter
Fire = Repeat
CooldownSeconds = 300
Priority = 80
Action.1.Type = GiveCredits
Action.1.House = Players
Action.1.Amount = -2000
Action.2.Type = Message
Action.2.Message = SovietWaveMsg
Action.3.Type = ReinforceTeam
Action.3.Team = RadarTank
Action.4.Type = ReinforceTeam
Action.4.Team = RadarInfantry
Action.5.Type = AddVariable
Action.5.Variable = CounterCount
Action.5.Delta = 1
```

**Behaviour.** `RadarSeized` starts the hold clock on capture. `SovietCounter`
fires on the first tick where the radar is still Greek, credits are at least
2000, the clock has reached 180 seconds and Greece owns a `WEAP`; `RuleFired
Not=yes` is true because it has not fired yet. It deducts 2000 credits, warns,
reinforces both teams and increments `CounterCount`. From the next tick
`SovietCounterWaves` sees `RuleFired SovietCounter` true and re-fires every
300 seconds while the level conditions hold.

**Expected tests.** (1) Capture the radar at tick T with credits 2500 and a
factory: nothing happens before hold clock 180; at 180 the rule fires exactly
once, credits become 500, both teams spawn, `CounterCount=1`. (2) With 1999
credits at 180 seconds nothing fires; giving 1 credit on a later tick fires
then. (3) Sell the factory before 180 seconds: never fires. (4) After the
first firing, grant credits again: the wave rule fires 300 seconds after the
first firing and not earlier; losing the radar stops further waves. (5) Save
at 250 seconds of hold, reload, and observe the first firing at the same
tick on every peer.

### 2.2 Capture and hold three communications centres

**Intent.** Greece must own all three comms centres simultaneously for a
cumulative 300 seconds. Losing any centre pauses the hold clock and announces
the pause; regaining all three resumes from the accumulated time. Soviet
attack waves escalate with the number of waves already sent.

**Assumed bindings.** Human `Greece`; AI `USSR`. Tags `Comms1`, `Comms2`,
`Comms3` on pre-placed capturable comms buildings. Regions `CommYard` (the
three centres) and `CommApproach` (assembly area). Objective `HoldComms`
(Primary, Active). Timer `AttackClock` `Seconds=90, Start=Scenario`. Teams
`RaiderInfantry` (`E1:4,E3:2`), `RaiderTank` (`HTNK:2`), `RaiderRockets`
(`V2:2,E3:2`), all `Origin=Waypoint=44`, order set `RaidComms`; stream
`CommRng`.

```ini
[MS2.Variables]
HoldProgress = Scope=Global, Initial=0, Min=0, Max=300
AttackLevel = Scope=Global, Initial=0, Min=0, Max=9

[MS2.Clocks]
HoldClock = Clock
[MS2.Clock.HoldClock]
Start = Manual

[MS2.Objectives]
HoldComms = Objective
[MS2.Objective.HoldComms]
Kind = Primary
For = Players
Title = Hold all three relay centres
Text = Own all three centres for five minutes in total. Losing one pauses the clock.
Initial = Active

[MS2.ConditionGroups]
AllCommsHeld = ConditionGroup
AnyCommsTakenByPlayers = ConditionGroup
AnyCommsLost = ConditionGroup
[MS2.ConditionGroup.AllCommsHeld]
When = All
Condition.1.Type = ObjectOwnedBy
Condition.1.Tag = Comms1
Condition.1.House = Players
Condition.2.Type = ObjectOwnedBy
Condition.2.Tag = Comms2
Condition.2.House = Players
Condition.3.Type = ObjectOwnedBy
Condition.3.Tag = Comms3
Condition.3.House = Players
[MS2.ConditionGroup.AnyCommsTakenByPlayers]
When = Any
Condition.1.Type = ObjectCaptured
Condition.1.Tag = Comms1
Condition.1.By = Players
Condition.2.Type = ObjectCaptured
Condition.2.Tag = Comms2
Condition.2.By = Players
Condition.3.Type = ObjectCaptured
Condition.3.Tag = Comms3
Condition.3.By = Players
[MS2.ConditionGroup.AnyCommsLost]
When = Any
Condition.1.Type = ObjectCaptured
Condition.1.Tag = Comms1
Condition.1.By = Enemies
Condition.2.Type = ObjectCaptured
Condition.2.Tag = Comms2
Condition.2.By = Enemies
Condition.3.Type = ObjectCaptured
Condition.3.Tag = Comms3
Condition.3.By = Enemies
Condition.4.Type = ObjectDestroyed
Condition.4.Tag = Comms1
Condition.5.Type = ObjectDestroyed
Condition.5.Tag = Comms2
Condition.6.Type = ObjectDestroyed
Condition.6.Tag = Comms3

[MS2.Messages]
HoldStarted = All three centres are ours. Hold them for five minutes.
HoldPaused = A relay centre was lost. The hold clock is paused.
HoldResumed = All three centres restored. The hold clock resumes.
HoldWon = Communications network secured.
WaveIncoming = Soviet raiders are moving on the relay centres.

[MS2.Rules]
HoldResume = Rule
HoldPause = Rule
HoldComplete = Rule
AttackTimerLoop = Rule
AttackTier1 = Rule
AttackTier2 = Rule
AttackTier3 = Rule

[MS2.Rule.HoldResume]
For = Players
When = All
Condition.1.Type = ConditionGroup
Condition.1.Group = AnyCommsTakenByPlayers
Condition.2.Type = ConditionGroup
Condition.2.Group = AllCommsHeld
Fire = Repeat
Priority = 100
Action.1.Type = StartClock
Action.1.Clock = HoldClock
Action.2.Type = ReadClock
Action.2.Variable = HoldProgress
Action.2.Clock = HoldClock
Action.3.Type = Message
Action.3.Message = HoldResumed

[MS2.Rule.HoldPause]
For = Players
When = All
Condition.1.Type = ConditionGroup
Condition.1.Group = AnyCommsLost
Fire = Repeat
Priority = 95
Action.1.Type = StopClock
Action.1.Clock = HoldClock
Action.2.Type = Message
Action.2.Message = HoldPaused

[MS2.Rule.HoldComplete]
For = Players
When = All
Condition.1.Type = ClockReached
Condition.1.Clock = HoldClock
Condition.1.Seconds = 300
Condition.2.Type = ConditionGroup
Condition.2.Group = AllCommsHeld
Fire = Once
Priority = 90
Action.1.Type = SetObjective
Action.1.Objective = HoldComms
Action.1.State = Complete
Action.2.Type = Message
Action.2.Message = HoldWon
Action.3.Type = Win
Action.3.House = Players

[MS2.Rule.AttackTimerLoop]
For = USSR
When = All
Condition.1.Type = TimerExpired
Condition.1.Timer = AttackClock
Condition.2.Type = ObjectiveState
Condition.2.Objective = HoldComms
Condition.2.State = Active
Fire = Repeat
Priority = 80
Action.1.Type = SetTimer
Action.1.Timer = AttackClock
Action.1.Seconds = 75
Action.2.Type = AddVariable
Action.2.Variable = AttackLevel
Action.2.Delta = 1
Action.3.Type = Message
Action.3.Message = WaveIncoming

[MS2.Rule.AttackTier1]
For = USSR
When = All
Condition.1.Type = TimerExpired
Condition.1.Timer = AttackClock
Condition.2.Type = VariableCompare
Condition.2.Variable = AttackLevel
Condition.2.Op = ge
Condition.2.Value = 0
Fire = Repeat
Priority = 70
Action.1.Type = ReinforceRandomTeam
Action.1.TeamGroup = CommRaiders
Action.1.Count = 1
Action.1.Stream = CommRng

[MS2.Rule.AttackTier2]
For = USSR
When = All
Condition.1.Type = TimerExpired
Condition.1.Timer = AttackClock
Condition.2.Type = VariableCompare
Condition.2.Variable = AttackLevel
Condition.2.Op = ge
Condition.2.Value = 3
Fire = Repeat
Priority = 69
Action.1.Type = ReinforceRandomTeam
Action.1.TeamGroup = CommRaiders
Action.1.Count = 1
Action.1.Stream = CommRng

[MS2.Rule.AttackTier3]
For = USSR
When = All
Condition.1.Type = TimerExpired
Condition.1.Timer = AttackClock
Condition.2.Type = VariableCompare
Condition.2.Variable = AttackLevel
Condition.2.Op = ge
Condition.2.Value = 5
Fire = Repeat
Priority = 68
Action.1.Type = ReinforceRandomTeam
Action.1.TeamGroup = CommRaiders
Action.1.Count = 1
Action.1.Stream = CommRng

[MS2.TeamGroups]
CommRaiders = TeamGroup
[MS2.TeamGroup.CommRaiders]
Members = RaiderInfantry, RaiderTank, RaiderRockets

[MS2.OrderSets]
RaidComms = OrderSet
[MS2.OrderSet.RaidComms]
01 = Move Region=CommApproach Formation=Tight
02 = Attack Region=CommYard
03 = Guard Region=CommYard Seconds=20
04 = Stop
```

**Behaviour.** The hold clock only runs while all three tags are owned by
`Players`: each capture event that leaves all three held starts it, and each
capture by an enemy stops it. `ClockReached 300` fires once when the running
clock first reaches 300, which is the accumulated held time because stopped
time is not counted. `AttackTimerLoop` restarts `AttackClock` every 75
seconds; every tier rule sees the same `TimerExpired` edge and spawns one
random team more once `AttackLevel` reaches 3 and 5.

**Expected tests.** (1) Capturing all three centres starts the clock; it does
not start with two. (2) Losing one at 120 seconds stops the clock and shows
the pause message; recapturing it the same tick leaves the phase unchanged
except that the capture and resume actions have run, and 180 more held
seconds complete the objective and win. (3) Sold or destroyed centres do not
fire `ObjectCaptured`; use the loss of ownership only through capture. (4)
Waves: wave 1 at 90 seconds spawns one team; from wave 4 (`AttackLevel=3`
before the increment) two teams; from wave 6 three; random picks match across
peers for a fixed `CommRng` seed. (5) Objective completes exactly once and
`Win Players` fires once.

### 2.3 Dynamic AI escalation

**Intent.** The Soviet AI starts passive and dynamically upgrades its
behaviour profile when it has built the right structures and keeps its
credits and power healthy: a war factory first, then two SAM sites, then a
second factory with strong power and a larger bank. Each level changes AI
switches and delays, unlocks superweapon use and expands its attack pool.

**Assumed bindings.** AI `USSR`; human `Greece`. Timer `InitTick`
`Seconds=1, Start=Scenario`; timer `AttackClock` `Seconds=75, Start=Manual`.
Teams `AITank`, `AIRifles`, `AIRockets` with orders `ExpandAttack`; team
group `AIWaves`; stream `AIRng`. AI profiles `Dormant`, `Escalation2`,
`Escalation3`, `Escalation4`.

```ini
[MS2.Variables]
AILevel = Scope=Global, Initial=0, Min=0, Max=4
AIBank = Scope=Global, Initial=0, Min=0, Max=100000

[MS2.AIProfiles]
Dormant = AIProfile
Escalation2 = AIProfile
Escalation3 = AIProfile
Escalation4 = AIProfile
[MS2.AIProfile.Dormant]
BaseBuilding = no
Attacks = no
Autocreate = no
TeamDelaySeconds = 120
AttackDelaySeconds = 120
[MS2.AIProfile.Escalation2]
BaseBuilding = yes
Attacks = yes
Autocreate = yes
TeamDelaySeconds = 60
AttackDelaySeconds = 90
[MS2.AIProfile.Escalation3]
TeamDelaySeconds = 40
AttackDelaySeconds = 50
[MS2.AIProfile.Escalation4]
TeamDelaySeconds = 25
AttackDelaySeconds = 20

[MS2.Messages]
AILevelUp = Enemy command level {var:AILevel}, bank {var:AIBank}. Expect heavier attacks.
SuperReady = Enemy nuclear capability detected.

[MS2.Rules]
AIInit = Rule
Escalate2 = Rule
Escalate3 = Rule
Escalate4 = Rule
AIAttackWaves = Rule

[MS2.Rule.AIInit]
For = USSR
When = All
Condition.1.Type = TimerExpired
Condition.1.Timer = InitTick
Fire = Once
Priority = 100
Action.1.Type = ApplyAIProfile
Action.1.House = USSR
Action.1.Profile = Dormant

[MS2.Rule.Escalate2]
For = USSR
When = All
Condition.1.Type = VariableCompare
Condition.1.Variable = AILevel
Condition.1.Op = eq
Condition.1.Value = 0
Condition.2.Type = ObjectCount
Condition.2.House = USSR
Condition.2.Type = WEAP
Condition.2.Min = 1
Condition.3.Type = CreditsAtLeast
Condition.3.House = USSR
Condition.3.Amount = 1000
Condition.4.Type = PowerBelow
Condition.4.House = USSR
Condition.4.Percent = 100
Condition.4.Not = yes
Fire = Repeat
CooldownSeconds = 15
Priority = 80
Action.1.Type = SetVariable
Action.1.Variable = AILevel
Action.1.Value = 2
Action.2.Type = ApplyAIProfile
Action.2.House = USSR
Action.2.Profile = Escalation2
Action.3.Type = ReadCredits
Action.3.Variable = AIBank
Action.3.CreditsHouse = USSR
Action.4.Type = Message
Action.4.Message = AILevelUp

[MS2.Rule.Escalate3]
For = USSR
When = All
Condition.1.Type = VariableCompare
Condition.1.Variable = AILevel
Condition.1.Op = eq
Condition.1.Value = 2
Condition.2.Type = ObjectCount
Condition.2.House = USSR
Condition.2.Type = SAM
Condition.2.Min = 2
Condition.3.Type = ObjectCount
Condition.3.House = USSR
Condition.3.Type = WEAP
Condition.3.Min = 1
Condition.4.Type = CreditsAtLeast
Condition.4.House = USSR
Condition.4.Amount = 1500
Condition.5.Type = PowerBelow
Condition.5.House = USSR
Condition.5.Percent = 100
Condition.5.Not = yes
Fire = Repeat
CooldownSeconds = 15
Priority = 79
Action.1.Type = SetVariable
Action.1.Variable = AILevel
Action.1.Value = 3
Action.2.Type = ApplyAIProfile
Action.2.House = USSR
Action.2.Profile = Escalation3
Action.3.Type = GrantSuperweapon
Action.3.House = USSR
Action.3.Special = Nuke
Action.3.Mode = Recharge
Action.4.Type = Message
Action.4.Message = SuperReady

[MS2.Rule.Escalate4]
For = USSR
When = All
Condition.1.Type = VariableCompare
Condition.1.Variable = AILevel
Condition.1.Op = eq
Condition.1.Value = 3
Condition.2.Type = ObjectCount
Condition.2.House = USSR
Condition.2.Type = WEAP
Condition.2.Min = 2
Condition.3.Type = CreditsAtLeast
Condition.3.House = USSR
Condition.3.Amount = 3000
Condition.4.Type = PowerBelow
Condition.4.House = USSR
Condition.4.Percent = 80
Condition.4.Not = yes
Fire = Repeat
CooldownSeconds = 15
Priority = 78
Action.1.Type = SetVariable
Action.1.Variable = AILevel
Action.1.Value = 4
Action.2.Type = ApplyAIProfile
Action.2.House = USSR
Action.2.Profile = Escalation4
Action.3.Type = SetTimer
Action.3.Timer = AttackClock
Action.3.Seconds = 20
Action.4.Type = ReadCredits
Action.4.Variable = AIBank
Action.4.CreditsHouse = USSR
Action.5.Type = Message
Action.5.Message = AILevelUp

[MS2.Rule.AIAttackWaves]
For = USSR
When = All
Condition.1.Type = TimerExpired
Condition.1.Timer = AttackClock
Condition.2.Type = VariableCompare
Condition.2.Variable = AILevel
Condition.2.Op = ge
Condition.2.Value = 2
Fire = Repeat
Priority = 70
Action.1.Type = ReinforceRandomTeam
Action.1.TeamGroup = AIWaves
Action.1.Count = 1
Action.1.Stream = AIRng
Action.2.Type = SetTimer
Action.2.Timer = AttackClock
Action.2.Seconds = 75

[MS2.TeamGroups]
AIWaves = TeamGroup
[MS2.TeamGroup.AIWaves]
Members = AITank, AIRifles, AIRockets

[MS2.OrderSets]
ExpandAttack = OrderSet
[MS2.OrderSet.ExpandAttack]
01 = Move Region=FrontLine Formation=Loose
02 = Attack House=Enemies Priority=Random Stream=AIRng
03 = Stop
```

**Behaviour.** `Dormant` turns the AI fully passive after one second. Each
escalation rule matches one level and a fixed set of level conditions:
`Escalate2` requires a `WEAP`, 1000 credits and power not below 100 percent;
`Escalate3` adds two `SAM` sites and 1500 credits; `Escalate4` requires a
second `WEAP`, 3000 credits and power at or above 80 percent. Reaching level
2 starts the attack timer; `AIAttackWaves` then sends a random team every 75
seconds. `SetTimer` in `Escalate4` shortens the pending first wave to 20
seconds.

**Expected tests.** (1) A bare Soviet base with 5000 credits but low power
never escalates: `PowerBelow Percent=100 Not=yes` blocks level 2. (2) Build a
`WEAP`, raise power above 100 percent and hold 1000 credits: level becomes 2 on
the next 15-second check, the profile switches base building and attacks on,
and `AIAttackWaves` starts firing from `AttackClock`. (3) Two `SAM` sites and
1500 credits advance to level 3 once; the `Nuke` grant fires once. (4) A
second factory, 3000 credits and 80 percent power advance to level 4 and set
the attack timer to 20 seconds. (5) `AILevelUp` shows the current level and
actual credits through `{var:AILevel}` and `{var:AIBank}`. (6) Credits
dropping below the threshold before the check prevents escalation until
restored; no level is skipped.

### 2.4 Scientist rescue and campaign branching

**Intent.** A single-player campaign mission with two branches: escort the
scientist to the extraction zone (branch A, grants lab data and high-tech
access) or, if he dies, destroy or seize the lab core instead (branch B).
The chosen branch selects the next mission and carries campaign variables
into it, where the previous success unlocks advanced technology.

**Assumed bindings.** `[MS2.Campaign] Id=SovietLab`. Human `Greece`; AI
`USSR`. Tag `Scientist` on a pre-placed civilian; region `Extraction`
around waypoint 12; tag `LabCore` on the Soviet lab building. Objective
`Rescue` (Primary), `DestroyLab` (Primary, Hidden), `LabBonus` (Bonus,
Hidden). Campaign variables load from the campaign store; scenario list
includes `SOVLAB_A` and `SOVLAB_B`.

```ini
[MS2.Campaign]
Id = SovietLab

[MS2.Variables]
ScientistSaved = Scope=Global, Initial=0, Min=0, Max=1
LabAccess = Scope=Campaign, Initial=0, Min=0, Max=1

[MS2.Objectives]
Rescue = Objective
DestroyLab = Objective
LabBonus = Objective
[MS2.Objective.Rescue]
Kind = Primary
For = Players
Title = Reach the scientist
Text = Find the scientist in the compound and bring him to the extraction zone.
Initial = Active
[MS2.Objective.DestroyLab]
Kind = Primary
For = Players
Title = Destroy the lab
Text = The scientist is dead. Destroy or seize the lab core instead.
Initial = Hidden
[MS2.Objective.LabBonus]
Kind = Bonus
For = Players
Title = Seize the lab intact
Text = Keep the lab core intact to recover its research data.
Initial = Hidden

[MS2.Messages]
FoundMsg = Scientist located. Bring him to the extraction zone.
SavedMsg = Scientist secured. Research data recovered.
LostMsg = The scientist is dead. Destroy or seize the lab.
LabTakenMsg = Lab core seized. Research data recovered.
LabDataLost = Lab core destroyed. Research data lost.
CarryoverMsg = Previous mission data unlocks the Mobile Radar Jammer.
NextAMsg = Next: escape with the scientist.
NextBMsg = Next: regroup west of the lab.

[MS2.Rules]
CampaignCarryover = Rule
ScientistFound = Rule
ScientistExtracted = Rule
ScientistLost = Rule
LabCaptured = Rule
LabDestroyedByPlayers = Rule

[MS2.Rule.CampaignCarryover]
For = Players
When = All
Condition.1.Type = VariableCompare
Condition.1.Variable = LabAccess
Condition.1.Op = eq
Condition.1.Value = 1
Fire = Once
Priority = 100
Action.1.Type = UnlockType
Action.1.House = Players
Action.1.Class = Unit
Action.1.Type = MRJ
Action.2.Type = SetObjective
Action.2.Objective = LabBonus
Action.2.State = Active
Action.3.Type = Message
Action.3.Message = CarryoverMsg

[MS2.Rule.ScientistFound]
For = Players
When = All
Condition.1.Type = RegionOccupied
Condition.1.Region = LabCompound
Condition.1.House = Neutral
Condition.1.Min = 1
Condition.2.Type = TagExists
Condition.2.Tag = Scientist
Fire = Once
Priority = 90
Action.1.Type = Message
Action.1.Message = FoundMsg
Action.2.Type = SetObjective
Action.2.Objective = LabBonus
Action.2.State = Active

[MS2.Rule.ScientistExtracted]
For = Players
When = All
Condition.1.Type = ObjectNearWaypoint
Condition.1.Tag = Scientist
Condition.1.Waypoint = 12
Condition.1.Radius = 2
Fire = Once
Priority = 95
Action.1.Type = SetVariable
Action.1.Variable = ScientistSaved
Action.1.Value = 1
Action.2.Type = SetVariable
Action.2.Variable = LabAccess
Action.2.Value = 1
Action.3.Type = SetObjective
Action.3.Objective = Rescue
Action.3.State = Complete
Action.4.Type = SetObjective
Action.4.Objective = LabBonus
Action.4.State = Complete
Action.5.Type = GrantPrerequisite
Action.5.House = Players
Action.5.Type = ATECH
Action.6.Type = SetNextMission
Action.6.Scenario = SOVLAB_A
Action.7.Type = Message
Action.7.Message = SavedMsg
Action.8.Type = Win
Action.8.House = Players

[MS2.Rule.ScientistLost]
For = Players
When = All
Condition.1.Type = ObjectKilled
Condition.1.Tag = Scientist
Fire = Once
Priority = 94
Action.1.Type = SetVariable
Action.1.Variable = ScientistSaved
Action.1.Value = 0
Action.2.Type = SetVariable
Action.2.Variable = LabAccess
Action.2.Value = 0
Action.3.Type = SetObjective
Action.3.Objective = Rescue
Action.3.State = Failed
Action.4.Type = SetObjective
Action.4.Objective = DestroyLab
Action.4.State = Active
Action.5.Type = SetObjective
Action.5.Objective = LabBonus
Action.5.State = Failed
Action.6.Type = Message
Action.6.Message = LostMsg

[MS2.Rule.LabCaptured]
For = Players
When = All
Condition.1.Type = ObjectOwnedBy
Condition.1.Tag = LabCore
Condition.1.House = Players
Condition.2.Type = ObjectiveState
Condition.2.Objective = DestroyLab
Condition.2.State = Active
Fire = Once
Priority = 80
Action.1.Type = SetVariable
Action.1.Variable = ScientistSaved
Action.1.Value = 0
Action.2.Type = SetVariable
Action.2.Variable = LabAccess
Action.2.Value = 1
Action.3.Type = UnlockType
Action.3.House = Players
Action.3.Class = Unit
Action.3.Type = MRJ
Action.4.Type = SetObjective
Action.4.Objective = DestroyLab
Action.4.State = Complete
Action.5.Type = SetNextMission
Action.5.Scenario = SOVLAB_B
Action.6.Type = Message
Action.6.Message = LabTakenMsg
Action.7.Type = Win
Action.7.House = Players

[MS2.Rule.LabDestroyedByPlayers]
For = Players
When = All
Condition.1.Type = ObjectDestroyed
Condition.1.Tag = LabCore
Condition.1.By = Players
Condition.2.Type = ObjectiveState
Condition.2.Objective = DestroyLab
Condition.2.State = Active
Fire = Once
Priority = 80
Action.1.Type = SetVariable
Action.1.Variable = LabAccess
Action.1.Value = 0
Action.2.Type = SetObjective
Action.2.Objective = DestroyLab
Action.2.State = Complete
Action.3.Type = SetNextMission
Action.3.Scenario = SOVLAB_B
Action.4.Type = Message
Action.4.Message = LabDataLost
Action.5.Type = Win
Action.5.House = Players
```

**Behaviour.** `CampaignCarryover` reads the stored campaign variable at
scenario start: with `LabAccess=1` from a previous mission, the Mobile Radar
Jammer (`MRJ`) is unlocked in the sidebar without its normal prerequisite and
the bonus objective is active. Escorting the scientist into the extraction
radius completes the rescue and bonus objectives, sets campaign variables,
grants the `ATECH` prerequisite, selects `SOVLAB_A` and wins. If the scientist
is killed first (`ObjectKilled`, not capture or sale), the rescue fails and
the secondary primary `DestroyLab` activates; capturing the lab core then
grants the in-mission unlock and stores `LabAccess=1` for `SOVLAB_B`, while
destroying it stores `LabAccess=0`. On win, `LabAccess` and `ScientistSaved`
are flushed to the campaign store for the next mission.

**Expected tests.** (1) Fresh campaign: `CampaignCarryover` does not fire,
`MRJ` is not offered, `LabBonus` is hidden until the scientist is found. (2)
Replaying with stored `LabAccess=1`: the rule fires once at the first tick,
unlocks `MRJ` and activates the bonus. (3) Walking the scientist to waypoint
12 within radius 2 completes `Rescue` and the bonus, sets `LabAccess=1`,
selects `SOVLAB_A` and wins; the next mission loads `LabAccess=1`. (4)
Killing the scientist by any damage source fires `ScientistLost` once, not
`ScientistExtracted`; destroying the lab core with `By=Players` wins with
`LabAccess=0` and next mission `SOVLAB_B`. (5) Capturing the intact core after
the scientist died stores `LabAccess=1` and unlocks `MRJ` immediately. (6) In
non-campaign play the campaign variable behaves as an in-memory global,
`SetNextMission` is skipped with `MS2_CAMPAIGN_MP` and nothing is flushed.

### 2.5 Co-op survival

**Intent.** Two humans defend a shared base against random waves from random
directions, scaled by the active human count. Both share the survival
objective, each has a personal kill goal, surviving players receive credit
rewards at wave milestones, and the HUD shows the wave number and the time to
the next wave.

**Assumed bindings.** `[Basic] IsCoopMode=yes`; human houses `Greece` and
`Spain`; AI `USSR`. Regions `Base`, `BaseApproach`, `North`, `East`, `South`,
`West` (spawn regions). Timer `WaveTimer` `Seconds=40, Start=Scenario`.
Team group `WavePool` with teams `NorthRifles` (`E1:4,E3:2`, `Origin=Region=
North`), `EastArmor` (`HTNK:2`, `Origin=Region=East`), `SouthRockets`
(`V2:2,E3:2`, `Origin=Region=South`), `WestMixed` (`E1:3,HTNK:1`,
`Origin=Region=West`), all `OriginPick=Random`, `OriginStream=WaveRng`,
`Max=3`, orders `RaidBase`; stream `WaveRng`.

```ini
[MS2.Variables]
Wave = Scope=Global, Initial=0, Min=0, Max=99

[MS2.HudItems]
WaveCounter = HudItem
NextWaveTimer = HudItem
[MS2.HudItem.WaveCounter]
Kind = Counter
Source = Wave
Label = Wave
For = Players
Visible = yes
Order = 1
[MS2.HudItem.NextWaveTimer]
Kind = Timer
Source = WaveTimer
Label = Next wave
For = Players
Visible = yes
Order = 2

[MS2.Objectives]
Survive = Objective
GreeceGoal = Objective
SpainGoal = Objective
[MS2.Objective.Survive]
Kind = Primary
For = Players
Title = Survive ten waves
Text = Hold the base until wave ten is destroyed.
Initial = Active
[MS2.Objective.GreeceGoal]
Kind = Secondary
For = Greece
Title = Greek vanguard
Text = Destroy 15 enemy objects with Greek forces.
Initial = Active
[MS2.Objective.SpainGoal]
Kind = Secondary
For = Spain
Title = Spanish vanguard
Text = Destroy 15 enemy objects with Spanish forces.
Initial = Active

[MS2.Messages]
WaveIncoming = Wave {var:Wave} incoming. Next wave in {timer:WaveTimer}.
SharedWin = All ten waves survived. The base holds.
GreekGoalMsg = Greek vanguard goal complete.
SpanishGoalMsg = Spanish vanguard goal complete.
BigReward = Wave ten survived. Surviving commanders receive 1500 credits.

[MS2.RuleGroups]
Waves = RuleGroup
[MS2.RuleGroup.Waves]
Folder = Survival/Waves
Members = WavePulse, WaveExtraHuman2, WaveExtraHuman3

[MS2.Rules]
WavePulse = Rule
WaveExtraHuman2 = Rule
WaveExtraHuman3 = Rule
SurvivalComplete = Rule
WaveReward5 = Rule
WaveReward10 = Rule
GreeceKills = Rule
SpainKills = Rule

[MS2.Rule.WavePulse]
For = USSR
When = All
Condition.1.Type = TimerExpired
Condition.1.Timer = WaveTimer
Condition.2.Type = ObjectiveState
Condition.2.Objective = Survive
Condition.2.State = Active
Fire = Repeat
Priority = 90
Action.1.Type = SetTimer
Action.1.Timer = WaveTimer
Action.1.Seconds = 40
Action.2.Type = AddVariable
Action.2.Variable = Wave
Action.2.Delta = 1
Action.3.Type = Message
Action.3.Message = WaveIncoming
Action.3.House = Players
Action.4.Type = ReinforceRandomTeam
Action.4.TeamGroup = WavePool
Action.4.Count = 1
Action.4.Stream = WaveRng

[MS2.Rule.WaveExtraHuman2]
For = USSR
When = All
Condition.1.Type = TimerExpired
Condition.1.Timer = WaveTimer
Condition.2.Type = ActiveHumanCount
Condition.2.Min = 2
Condition.3.Type = ObjectiveState
Condition.3.Objective = Survive
Condition.3.State = Active
Fire = Repeat
Priority = 89
Action.1.Type = ReinforceRandomTeam
Action.1.TeamGroup = WavePool
Action.1.Count = 1
Action.1.Stream = WaveRng

[MS2.Rule.WaveExtraHuman3]
For = USSR
When = All
Condition.1.Type = TimerExpired
Condition.1.Timer = WaveTimer
Condition.2.Type = ActiveHumanCount
Condition.2.Min = 3
Condition.3.Type = ObjectiveState
Condition.3.Objective = Survive
Condition.3.State = Active
Fire = Repeat
Priority = 88
Action.1.Type = ReinforceRandomTeam
Action.1.TeamGroup = WavePool
Action.1.Count = 1
Action.1.Stream = WaveRng

[MS2.Rule.SurvivalComplete]
For = Players
When = All
Condition.1.Type = VariableCompare
Condition.1.Variable = Wave
Condition.1.Op = ge
Condition.1.Value = 10
Fire = Once
Priority = 80
Action.1.Type = SetObjective
Action.1.Objective = Survive
Action.1.State = Complete
Action.2.Type = Message
Action.2.Message = SharedWin
Action.2.House = Players
Action.3.Type = Win
Action.3.House = Players

[MS2.Rule.GreeceKills]
For = Greece
When = All
Condition.1.Type = StatKilled
Condition.1.House = Greece
Condition.1.Min = 15
Fire = Once
Priority = 70
Action.1.Type = SetObjective
Action.1.Objective = GreeceGoal
Action.1.State = Complete
Action.2.Type = Message
Action.2.Message = GreekGoalMsg
Action.2.House = Greece

[MS2.Rule.SpainKills]
For = Spain
When = All
Condition.1.Type = StatKilled
Condition.1.House = Spain
Condition.1.Min = 15
Fire = Once
Priority = 70
Action.1.Type = SetObjective
Action.1.Objective = SpainGoal
Action.1.State = Complete
Action.2.Type = Message
Action.2.Message = SpanishGoalMsg
Action.2.House = Spain

[MS2.Rule.WaveReward5]
For = PerPlayer
When = All
Condition.1.Type = VariableCompare
Condition.1.Variable = Wave
Condition.1.Op = eq
Condition.1.Value = 5
Condition.2.Type = ObjectCount
Condition.2.House = Self
Condition.2.Class = Building
Condition.2.Min = 1
Fire = Once
Priority = 60
Action.1.Type = GiveCredits
Action.1.House = Self
Action.1.Amount = 800
Action.2.Type = Message
Action.2.Message = BigReward
Action.2.House = Self

[MS2.Rule.WaveReward10]
For = PerPlayer
When = All
Condition.1.Type = VariableCompare
Condition.1.Variable = Wave
Condition.1.Op = eq
Condition.1.Value = 10
Condition.2.Type = ObjectCount
Condition.2.House = Self
Condition.2.Class = Building
Condition.2.Min = 1
Fire = Once
Priority = 60
Action.1.Type = GiveCredits
Action.1.House = Self
Action.1.Amount = 1500
Action.2.Type = Message
Action.2.Message = BigReward
Action.2.House = Self

[MS2.TeamGroups]
WavePool = TeamGroup
[MS2.TeamGroup.WavePool]
Members = NorthRifles, EastArmor, SouthRockets, WestMixed

[MS2.OrderSets]
RaidBase = OrderSet
[MS2.OrderSet.RaidBase]
01 = Move Region=BaseApproach Formation=Loose
02 = Attack Region=Base
03 = Stop
```

**Behaviour.** Every 40 seconds `WavePulse` increments `Wave`, restarts the
timer, announces the wave to both humans and spawns one random team from
`WavePool`; each team's origin region is the direction and `OriginPick=Random`
picks the exact cell. When two humans are active, `WaveExtraHuman2` adds one
more random team in the same tick; three humans add another. All pulls use the
same saved stream in deterministic rule and instance order. `Survive` is
shared: at `Wave >= 10` it completes and `Win House=Players` ends the game
for both humans. Personal goals read `StatKilled` for each concrete house.
`WaveReward5`/`WaveReward10` run once per human instance for houses that
still own at least one building at the milestone tick. The HUD shows `Wave`
and the remaining `WaveTimer`; message text substitutes live values.

**Expected tests.** (1) Solo: each wave spawns exactly one team; two humans
active: two teams per wave; after one disconnects at a tick boundary the next
wave spawns one fewer team and every peer sees the same count on the same
tick. (2) With a fixed seed the sequence of team types, origin cells and
`Wave` values is identical on all peers and after save/load. (3) A human who
lost every building at wave 5 receives no 800 credits, the other receives
them; each receives the reward at most once per milestone. (4) `GreeceGoal`
completes only from Greek kill credit; Spanish kills do not advance it. (5)
`Survive` completes once at wave 10 and both humans win together; a human
with a failed personal goal still wins. (6) HUD counter shows `Wave`, timer
shows `mm:ss`, and `WaveIncoming` on each peer displays the same wave number
and remaining time.

## 3. References and provenance

Sources are the summary in
[map-scripting.md](map-scripting.md#3-references-and-lessons); these examples
assert no other provenance.

- **Westwood/EA 2D titles (Red Alert 1, Red Alert 2 / Yuri's Revenge,
  Tiberian Sun).** RA1 supplies the houses, types, warheads, superweapons and
  mission model used in the fragments; FinalAlert 2 and FinalSun data show
  trigger/action patterns (credits, timers, reinforcements, random delay)
  that inspired the examples' shapes. RA2/YR-only owners and actions are not
  used.
- **Generals: Zero Hour.** Released World Builder and script sources
  illustrate team, AI and objective scripting workflows. Used only as a
  design lesson for scenario structure and typed parameters.
- **OpenRA.** Conditions wiki motivates named map entities and separate
  condition consumers. Used for tags, regions and groups instead of numeric
  IDs; no OpenRA API is used.
- **Ares / Phobos / Vinifera.** Community extensions document variable
  predicates, typed parameters, team delays, next scenario and variable text
  templates, and warn about compatibility. Used for the feature shapes and
  the opt-in version gate; their numeric IDs and YR-only features are not
  imported.
- **RedAlert1-NG legacy engine.** The event/action/team catalogues in
  [map-scripting.md](map-scripting.md#13-event-catalogue) are the legacy
  behaviours these examples replace with explicit named rules.

## 4. Engine dependencies

These examples exercise every dependency listed in the sibling documents:
the MS2 v2 compiler and rule instance state, all v2 condition notifications
and counters, world command queue actions (spawn, transfer, destruction,
bridges, modifiers, superweapon targeting), teams with region origins,
transports and AI profiles, campaign store and next-mission selection,
random streams, HUD/marker/camera/cinematic presentation and control locks.
None of it exists at dfd6a58; the legacy sections are untouched.

## 5. Acceptance checks

Each scenario lists its expected tests in section 2. In addition the whole
set must pass these cross-scenario checks:

1. Every fragment validates with no errors against the v2 catalogue and
   reports only the warnings explicitly named in the sibling documents.
2. Running each map twice with the same command stream produces identical
   rule, variable, stream and team action logs on every peer.
3. Save/load at three arbitrary ticks per map resumes with identical state
   for rules, clocks, timers, waves, campaign working copies and RNG streams.
4. No scenario references a name that is not declared in the same map or in
   its assumed bindings, and no fragment relies on legacy trigger IDs.
