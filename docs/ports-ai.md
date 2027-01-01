# Computer AI and production ports

This file describes the optional computer behaviour ports implemented in this worktree and how to verify them. The plain game is unchanged: every boolean option defaults to `false`, every threshold defaults to `0`, and with those defaults the code paths, timing, random calls, UI and controls are the ones that were there before.

## Configuration

All settings live in the `[General]` section of a rules file or map rules INI and are read by `RulesClass::General()` with the current value as fallback, so layered rules and maps override only the keys they name. `RulesClass::Reset()` restores them through the existing `_default_rules` copy (`RulesClass` is not raw-serialized in savegames; saves call `Rule.Reset()` and re-read the rules). No local client setting enables any of these options, and no class used by save/replay/network was changed in size: the state lives in the new `RulesClass::AiOptions` nested struct and its `AiPorts` member.

| Key | Type | Default | Meaning |
| --- | --- | --- | --- |
| `UseNewBuildingAI` | bool | false | Lets `HouseClass::AI_Building()` consider service depot and superweapon structures. |
| `ForceSingleTileClearing` | bool | false | Clears a one-cell ring around computer one-cell buildings when flushing placement. |
| `PowerExcess` | int | 0 | When > 0, replaces the hard-coded 400 power shortage used by `Check_Raise_Power()`. |
| `PowerEmergencyMinimum` | int | 0 | When > 0, also requires a power shortage greater than this before selling for power. |
| `SingleplayerAIObeyPrerequisites` | bool | false | Computer in singleplayer missions obeys ownership, prerequisites and tech level in `Can_Build()`. |
| `GuardAreaLoadTransportsInSingleplayer` | bool | false | Computer APCs/phase transports load nearby infantry in singleplayer missions too. |
| `RepairConstructedBuildingsInSingleplayer` | bool | false | Marks computer-produced buildings as repair targets in missions so `Repair_AI()` repairs them, and links them to the construction yard so its construction animation plays. |
| `UseAircraftChoice` | bool | false | Lets the computer choose any allowed combat aircraft with a primary weapon, respecting airfield/helipad capacity. |
| `UseSuperweapons` | bool | false | Lets the computer fire the Iron Curtain and Chronosphere when ready and at `IQSuperWeapons`. |
| `HelicarriersFindTargets` | bool | false | Loaded computer carriers stay on hunt orders and acquire field targets. |
| `HelicarriersFindBuildings` | bool | false | With `HelicarriersFindTargets`, carriers also target nearby enemy buildings. |
| `BuildMedicsAndMechanics` | bool | false | Adds restricted-weight medic and mechanic choices to computer infantry production. |
| `UseAIReserves` | bool | false | Enables reserve checks even when the three reserve values are zero. |
| `BuildingReserve` | int | 0 | Money kept back when the computer chooses a building (also enabled by a non-zero value). |
| `UnitReserve` | int | 0 | Money kept back when the computer chooses a unit (also enabled by a non-zero value). |
| `AircraftReserve` | int | 0 | Money kept back when the computer chooses an aircraft (also enabled by a non-zero value). |
| `AISellUsesIQ` | bool | false | Uses house IQ instead of tech level for the AI repair/sell-back probability. |
| `RetryBlockedBuildingPlacement` | bool | false | If a planned base node cannot be placed, tries `Find_Build_Location()` before abandoning it. |
| `FixAIProductionIQ` | bool | false | Makes solo-mission AI respect production/base-building settings and build prerequisites. |

## Status by ID

- **P038 (L247) Computer repairs in missions** — **implemented**. `RepairConstructedBuildingsInSingleplayer` sets `IsToRepair` on buildings the computer places through `BuildingClass::Exit_Object()`, so the existing `Repair_AI()` no longer skips them in solo play. It also sends `RADIO_HELLO` from the producing construction yard itself (the building whose factory placed the new structure) to the newly placed building, when that yard is not already in radio contact, so the building's usual `MISSION_CONSTRUCTION` (`RADIO_BUILDING` / `RADIO_COMPLETE` / `RADIO_OVER_OUT`) drives the construction yard animation as it does for a player-placed building. No self-contact or other-yard link is made; the contact is released by the normal construction/radio cleanup. Factory completion stays in `BuildingClass::Factory_AI()`, so the factory is completed and deleted in one place and no dangling factory is introduced. Classic behaviour is unchanged when the option is off.
- **P039 (L248) Computer production in missions** — **partial**. `FixAIProductionIQ` stops the automatic solo `IsBaseBuilding` override and closes the `Can_Build()` "computer can build everything" shortcut, in addition to `SingleplayerAIObeyPrerequisites`. In solo missions it also makes a scripted base plan authoritative in `AI_Building()` and stops the expert strategy from selling mission buildings (`STRATEGY_FIRE_SALE`, `RAISE_MONEY`, `RAISE_POWER`, `LOWER_POWER`). Limitation: the full expert-strategy production wish list was not rewritten.
- **P052 (L272) `UseNewBuildingAI`** — **partial**. `AI_Building()` now adds service depot, missile silo, Iron Curtain and Chronosphere choices from `Can_Build()` when the option is on, raising the service depot to high urgency while the house is threatened or attacked. Limitation: it extends the existing ratio planner rather than replacing it with a new planner.
- **P053 (L273) `ForceSingleTileClearing`** — **implemented (limited)**. `BuildingTypeClass::Flush_For_Placement()` moves friendly foot units out of the eight neighbouring cells of a one-cell computer building. Limitation: it only clears foot units; it does not enforce spacing against other buildings.
- **P054 (L274) `PowerExcess`, `PowerEmergencyMinimum`** — **implemented**. `Check_Raise_Power()` uses these values when non-zero; with both zero it is exactly the old `Power < Drain - 400` test.
- **P055 (L275) `SingleplayerAIObeyPrerequisites`** — **implemented**. Solo computer `Can_Build()` follows the same ownership, prerequisite and tech-level checks as a human.
- **P056 (L276) `GuardAreaLoadTransportsInSingleplayer`** — **implemented**. `UnitClass::Mission_Guard_Area()` enables the existing APC/phase transport loading logic in `GAME_NORMAL` missions as well.
- **P057 (L277) Aircraft choice** — **implemented**. `UseAircraftChoice` makes `AI_Aircraft()` collect every allowed aircraft with a primary weapon, respecting fixed-wing airstrip and rotor helipad capacity, then chooses among them; the old fixed Longbow/Hind/Mig/Yak order is untouched when off.
- **P070 (L297) Iron Curtain and Chronosphere** — **implemented (heuristic)**. `Super_Weapon_Handler()` fires the ready Iron Curtain on the computer's strongest armed unit and the Chronosphere teleports its strongest armed non-chrono unit to the highest-value enemy building. Limitation: target choice is deliberately simple and does not use the mouse-based targeting path.
- **P071 (L298) Helicarriers** — **done for opt-in targeting**. Loaded computer carriers with `HelicarriersFindTargets` no longer retreat from `MISSION_HUNT` and acquire `Find_Juicy_Target()` targets. With the additional opt-in `HelicarriersFindBuildings` they prefer nearby enemy buildings. Defaults stay off; the reference does not settle whether buildings should always be included.
- **P072 (L299) Medics and Mechanics** — **implemented**. `BuildMedicsAndMechanics` gives both infantry types a low weight in `AI_Infantry()` while fewer than two are owned; barracks prerequisites still apply.
- **P073 (L300) `BuildingReserve`, `UnitReserve`, `AircraftReserve`** — **implemented**. Non-zero reserves (or `UseAIReserves`) subtract the reserve from available money in building, unit and aircraft selection; existing `InfantryReserve` behaviour is unchanged.
- **P074 (L301) RepairConstructedBuildingsInSingleplayer** — **implemented**. Shares the P038 implementation, including the construction yard animation.
- **P120 (L386) Computer sells buildings depending on its intelligence** — **implemented**. `AISellUsesIQ` switches the `Repair_AI()` emergency sell-back check from `Control.TechLevel` to `IQ`.
- **P121 (L387) Computer looks for another place when a planned one is blocked** — **implemented**. `RetryBlockedBuildingPlacement` makes `BuildingClass::Exit_Object()` retry with `HouseClass::Find_Build_Location()` when the planned base node cannot be unlimboed.

## Tests and verification

Focused checks run in this worktree (no configure/build/game run was performed here, as instructed):

- `git diff --check` — clean.
- Python source audit — confirmed all 18 `AiPorts` fields are initialized in `AiOptions`' constructor, read in `RulesClass::General()` with current-value fallback, and referenced by their gated code paths.
- Checked `redalert/saveload.cpp` calls `Rule.Reset()`/`Rule.General()` rather than serializing `RulesClass`; no savegame/replay/network class size changed.
- No unrelated file, README or other worker file was edited.

Manual verification in the integrated build:

1. Launch vanilla with unmodified rules/maps and confirm AI production, superweapon firing, sell/repair, aircraft choices and mission behaviour are identical to the baseline (all options default off).
2. In a test map or rules INI add `[General]` keys one at a time, for example `UseNewBuildingAI=true`, `SingleplayerAIObeyPrerequisites=true`, `RepairConstructedBuildingsInSingleplayer=true`, `UseSuperweapons=true`, `UseAircraftChoice=true`, `BuildMedicsAndMechanics=true`, `HelicarriersFindTargets=true`, `GuardAreaLoadTransportsInSingleplayer=true`, `BuildingReserve=500`, `UnitReserve=500`, `AircraftReserve=500`, `PowerExcess=500`, `PowerEmergencyMinimum=200`, `AISellUsesIQ=true`, `RetryBlockedBuildingPlacement=true`, `FixAIProductionIQ=true`.
3. Verify in a singleplayer mission that an AI-built damaged building repairs, the AI's construction yard plays its construction animation while a new building is placed, a too-high-tech unit is not built when prerequisites are enabled, an APC loads infantry, medics/mechanics appear only when enabled, and a blocked planned building is placed elsewhere.
4. In a skirmish verify service depot/superweapon construction and superweapon firing, reserve limits, carrier hunting, and that disabling the keys restores baseline behaviour. Save and reload a game with options on and confirm the same values after `Rule.Reset()`.
