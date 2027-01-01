# Red Alert combat port notes

This worktree ports the combat, nuclear and targeting entries assigned to the combat group.
Every change is opt-in through the synced `[General]` section of rules or a map, defaults to
vanilla behaviour, and does not change any class binary layout, save layout or replay layout.
Rules are read in `RulesClass::General` with the current value as fallback, so layered rules
and map overrides keep values they do not mention; `RulesClass::Reset` restores the defaults
through the existing `_default_rules` snapshot (`CombatOptions` defaults all off/zero).

## Options

| INI key in `[General]` | Type | Default | IDs |
| --- | --- | --- | --- |
| `FixWideAreaDamage` | bool | false | P045 |
| `RangeInEveryDirection` | bool | false | P062, P110, P111 |
| `ZeroDamageWarheads` | bool | false | P063 |
| `ShipsTargetShips` | bool | false | P064 |
| `AtomRadius` | int | 0 | P065 |
| `UseSinglePlayerAtomDamage` | bool | false | P066 |
| `UseAtomWhiteScreenEffectInMP` | bool | false | P066 |
| `MultipleTimeQuakes` | bool | false | P067 |
| `LongRangeScatter` | bool | false | P068 (prototype) |
| `LongRangeScatterDivisor` | int | 16 | P068 scatter divisor, clamped 1..256 |
| `LongRangeScatterMinimum` | int | 0 | P068 scatter reduction, clamped 0..4096 |
| `SeekerGuard` | bool | false | P069 |
| `BestTargetScore` | bool | false | P109 |
| `RealDiagonalDistance` | bool | false | P112 |
| `NormalReloadAfterMoving` | bool | false | P113 |

## Status by ID

- **P045 FixWideAreaDamage — done.** `Wide_Area_Damage` now attenuates linearly from full
  damage at the centre to zero at the nominal radius (`combat.cpp`). Affects nuclear blasts and
  every other wide-area explosion.
- **P062 Range in every direction — done.** `RangeInEveryDirection` makes all
  `TechnoClass::In_Range` overloads measure from `Center_Coord()` instead of the gun offset.
- **P063 Zero-damage warheads — done.** `ZeroDamageWarheads` rejects targets in
  `Evaluate_Object` and returns `FIRE_ILLEGAL` in `Can_Fire` when neither weapon's warhead has a
  non-zero modifier against the target armour. This also blocks player-ordered shots at immune
  armour.
- **P064 Ships — done.** `ShipsTargetShips` adds `THREAT_BOATS` for `VESSEL_CA` and
  `VESSEL_MISSILESUB` in `VesselClass::Greatest_Threat` (the submarine already had it).
- **P065 AtomRadius — done.** Non-zero `AtomRadius` overrides both single-player and
  multiplayer nuclear radius, clamped to 1..20 for map-size safety; 0 keeps vanilla (4/3).
- **P066 UseSinglePlayerAtomDamage, UseAtomWhiteScreenEffectInMP — done.**
  `UseSinglePlayerAtomDamage` uses the single-player `AtomDamage` (and radius 4 unless
  `AtomRadius` overrides it) in multiplayer. `UseAtomWhiteScreenEffectInMP` enables the white
  and game palette fades in multiplayer. Single player is unchanged.
- **P067 Several time quakes — done.** `MultipleTimeQuakes` queues up to 16 MAD explosion
  centres per logic tick and applies each quake independently; overlapping quakes can stack
  damage. Globals are not part of the save layout. Limitation: `ReplayBar` only stores one
  `TimeQuakeCenter`, so replay seeking with this option enabled does not restore every queued
  quake centre; normal play and network sync are unaffected.
- **P068 Long-range scatter — opt-in tuning.** Rules `[General]` `LongRangeScatter` (default
  false) removes the 64-lepton dead zone from inaccurate-projectile scatter on homing and
  ballistic paths. `LongRangeScatterDivisor` (default 16, clamped 1..256) sets the distance
  divisor and `LongRangeScatterMinimum` (default 0, clamped 0..4096) subtracts a fixed scatter
  reduction before the existing `HomingScatter` / `BallisticScatter` cap and zero floor. With
  the toggle off, distance, random calls and spread are unchanged. Scatter distance and
  clamps are covered by `test_classicsettings` (`TestCarriersScatterSeeker`); the reference
  notes describe a prototype, so this tuning is deterministic but not a verified match for
  every range.
- **P069 SeekerGuard — partial.** Rules `[General]` `SeekerGuard` (default false) keeps
  fixed-wing aircraft and helicopters seeking a new `THREAT_NORMAL` target while they have ammo
  instead of returning to base on losing a target, and lets airborne weapon-equipped aircraft on
  guard acquire a target. Unarmed or camera aircraft, aircraft in a team, and aircraft with no
  ammo still return to base to rearm. Ammo and rate of fire are unchanged.
- **P109 Most dangerous target — done.** `BestTargetScore` updates `bestval` in the four area
  scan branches so the highest-scoring target wins instead of the last one found. Full-map scans
  already updated the score.
- **P110 Target scan starts from unit, P111 overlap with P062 — done.** Both use the shared
  `RangeInEveryDirection` option: area scan origin is `Center_Coord()` rather than
  `Fire_Coord(0)`, and range is measured from the unit. Building size bonus and the reciprocal
  range check remain unchanged.
- **P112 Real distances on diagonals — done.** `RealDiagonalDistance` makes `Distance()` use a
  deterministic integer square root instead of adding half the shorter side. No floating point
  is used. It affects every caller of `Distance()` while enabled.
- **P113 Normal reload time after moving — done.** `NormalReloadAfterMoving` uses the normal
  `Rearm_Delay(true)` for no-fire-while-moving units that have stopped, instead of a quarter.

## Source checks performed

No build or game run was made in this worker (the integrated build is central). Performed:

- `git diff --check` (clean).
- Static audit that all 13 `CombatOptions` fields are declared with vanilla defaults, read from
  `[General]` with fallback in `RulesClass::General`, and referenced by implementation code.
- Reviewed all hunks for C++11 compatibility, overflow safety (64-bit integer math in the
  wide-area damage and integer square root paths), and unchanged default branches.

## Manual verification

1. Put the keys above in `[General]` of a test `rules.ini` or map INI; with them absent verify
   vanilla saves/replays and combat values are unchanged.
2. P045/P065/P066: fire a nuclear strike in single player and multiplayer; check centre damage
   is highest, `AtomRadius` changes the blast footprint, and the two P066 flags apply single
   player damage/flash in multiplayer.
3. P062/P110/P111/P112: order attacks from north, south, east and diagonal positions with equal
   actual distance; range and target selection must be symmetric and diagonal distance must not
   use the old 1.5x approximation.
4. P063: order a rifle/AP weapon at armour with zero warhead modifier; it should not select or
   fire at it. P064: cruiser and missile submarine should acquire enemy ships.
5. P067: detonate several MAD tanks together; each quake centre should damage objects near it.
6. P068: shoot inaccurate ballistic/homing shots at short and long range with the toggle off, then
   on with different divisor/minimum values; off must match vanilla and on must stay capped.
7. P069: send fixed-wing aircraft and helicopters against several targets with enough ammo; they
   should keep seeking until ammo reaches zero, then return; unarmed/camera aircraft still land.
8. P109: place several enemy targets in range with different values; the highest-value target
   must be chosen regardless of scan order.
9. P113: stop a no-fire-while-moving vehicle after moving and measure its first shot delay;
   it should be the normal reload time, not a quarter.
10. Verify toggling each option off restores the original code path, including after loading a
    save or changing maps (`RulesClass::Reset`).
