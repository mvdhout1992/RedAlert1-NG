# Map scripting milestones and review gates

Status: planning document, documentation only. Nothing proposed in
[map-scripting.md](map-scripting.md) or its seven follow-on guides is
implemented or shipped. The gates below split the proposal into reviewable
slices; each slice is design until it is approved, implemented separately and
reviewed.

## Rules for every gate

- Gates run in the order below. After each gate the implementer stops and
  reports; the next gate starts only after explicit user approval. Approval of
  one gate never covers the next.
- Gate IDs are stable identifiers. A scope correction edits the gate text; IDs
  are never renumbered or reused.
- Every gate is self-contained: one deliverable set, one reproducible check
  list, no partial activation. A gate that fails a check does not open the
  next one.
- Engine checks use the `vanillara-debug` preset build; launches add
  `-MINIMIZED -NOAUDIO -NOINTRO -LOCALHOST`. Tooling under `tools/ms2/` uses
  Python 3 standard library only and runs offline.
- Every gate ends with `git diff --check` and Markdown validation of changed
  files: balanced fences, relative links and anchors resolve, and INI examples
  keep valid INI structure. Legacy maps without `[MS2]` keep their baseline
  behaviour in every gate.

## Gate order and status

| Gate | Scope | Phase / guide | Depends on | Status |
| --- | --- | --- | --- | --- |
| M1 | Typed catalogue and offline operation checker | Phase 0, slice A | none | Ready for review |
| M2 | Map compiler, validation and `--validate-map` | Phase 0, slice B | M1 | Awaiting review |
| R1 | Core state, P0 conditions, lifecycle, opt-in | Phase 1, slice A | M2 | Ready for review |
| R2 | P0 world actions, teams and P0 orders | Phase 1, slice B | R1 | Ready for review |
| R3 | Deterministic saves, lockstep and map digest | Phase 1, slice C | R2 | Ready for review |
| R4 | Co-op houses and `Players` | Phase 1, slice D | R3 | Not started |
| R5 | Catalogue depth: P1/P2 entries and P1 orders | Phase 2 | R4 | Not started |
| R6 | Editor, migration and scale | Phase 3 | R5 | Not started |
| V2-LOGIC | Nested rule logic, delays, repetition, groups | map-trigger-logic.md | R5 | Not started |
| V2-VARS | Variables, streams, clocks, campaigns | map-variables-and-campaigns.md | V2-LOGIC | Not started |
| V2-CONDS | Extended condition catalogue | map-events-and-conditions.md | V2-LOGIC, V2-VARS | Not started |
| V2-ACTS | Extended action catalogue | map-actions.md | V2-CONDS | Not started |
| V2-TEAMS | Team and AI extensions | map-team-and-ai.md | V2-VARS, V2-ACTS | Not started |
| V2-PRES | Objectives and presentation | map-objectives-and-presentation.md | V2-LOGIC, V2-VARS | Not started |
| V2-EXAMPLES | Five worked scenarios | map-mission-examples.md | all V2 gates above | Not started |

## Phase 0: static tooling

### M1 - Machine-readable typed catalogue and offline operation checker

Scope: §2.4-2.6 and §2.10-2.11 data only. No engine code, no map parsing, no
gameplay, and explicitly not a map validator.

Deliverables:

- `tools/ms2/catalogue.json`: the single source of truth for the base schema:
  26 condition names (P0 14, P1 9, P2 3), 33 action names (P0 23, P1 8,
  P2 2) and 18 order names (P0 12, P1 6). Each entry carries name,
  kind (`Edge`/`Level` for conditions), priority, typed argument fields
  (name, type, required or optional, reference kind or enum, bounds,
  mutual-exclusion group such as `Region`/`Waypoint`) and a non-empty
  description. The same file holds shared enums (house filters, object
  classes, objective states, variable ops, team flags, `DestroyTeam.Mode`,
  `GrantSuperweapon.Mode`, `FireSuperweapon.Target`, quarries, formations,
  team body fields) and the §2.10 caps.
- `tools/ms2/ms2_check.py`, a Python-stdlib CLI:
  - `export` prints canonical catalogue JSON (UTF-8, LF, sorted keys);
  - `describe --kind condition|action|order --name <Name>` prints one entry;
  - `check --kind condition|action|order --name <Name> [--field Key=Value ...]`
    checks one operation's typed arguments: exit 0 with `ok`, or exit 1 with
    one `<Kind>.<Name>/<Field>: <reason>` line per problem (unknown name,
    missing required field, unknown field, wrong integer/enum/boolean, out of
    bounds, mutually exclusive arguments). It checks one operation only; it
    never opens maps, resolves regions/tags/houses, checks rule sections or
    cross-operation limits, or simulates anything.
- `tools/ms2/test_ms2_check.py`: stdlib `unittest` regression suite.

Review checks:

1. `python tools/ms2/ms2_check.py export > /tmp/ms2-a.json && python tools/ms2/ms2_check.py export > /tmp/ms2-b.json && git diff --no-index --exit-code /tmp/ms2-a.json /tmp/ms2-b.json` exits 0, and the file loads with `python -m json.tool`.
2. `python -m unittest discover -s tools/ms2 -p "test_*.py" -v` passes.
3. The coverage test asserts the exact name and priority sets (counts above), a
   non-empty description and typed fields for every entry, and that every enum
   value referenced by a field exists in the enum table.
4. Individual checks:
   - `python tools/ms2/ms2_check.py check --kind condition --name RegionOccupied --field Region=Beach --field House=Players --field Min=1` prints `ok`, exit 0;
   - the same with `--field Bogus=1` exits 1 naming unknown field `Bogus`; without `House` exits 1 naming missing required field `House`;
   - `--kind action --name SetTimer --field Timer=t --field Seconds=abc` exits 1 naming an integer;
   - `--kind order --name Attack --field Region=Beach --field Tag=Target` exits 1 naming mutually exclusive arguments;
   - `--kind order --name Move --field Waypoint=98 --field Formation=WedgeN` prints `ok`; `Formation=WedgeX` exits 1 naming the formation enum.
5. `python tools/ms2/ms2_check.py --help` lists only `export`, `describe` and
   `check`; `git grep -nE "^(import|from) " -- tools/ms2` shows standard
   library modules only.

### M2 - Static map compiler, validation and `--validate-map`

Scope: §2.8 load/compile order and §2.11 diagnostics. No simulation change.

Deliverables:

- Static MS2 compiler and validator (new module per §2.12): parses `[MS2]`,
  resolves names in the §2.8 pass order, enforces the §2.10 caps and every
  §2.11 error and warning, and emits structured diagnostics (map path,
  section, key, value, reason, catalogue entry). Any error leaves no compiled
  MS2 state (atomic failure).
- Engine catalogue table generated from `tools/ms2/catalogue.json` by
  `tools/ms2/export_engine_catalogue.py`; its `--check` mode fails when the
  generated table and the JSON differ.
- Developer switch `vanillara --validate-map <map.ini>`: static validation
  only, prints diagnostics, exit 0 for clean or warnings only, exit 1 for
  errors; never starts a match.
- Fixtures in `tests/ms2/`: `positive/` (complete maps for every positive INI
  example in `map-scripting.md`), `negative/` (one fixture per §2.11 error
  class), `warnings/`, `legacy/` (maps without `[MS2]`), and `manifest.json`
  mapping each fixture to its expected result, section, key and reason. Runner
  `tools/ms2/run_validation_corpus.py`, stdlib only.

Review checks:

1. `cmake --build --preset vanillara-debug`, then
   `python tools/ms2/run_validation_corpus.py --exe build/vanillara-debug/Debug/vanillara.exe`
   passes: positive fixtures exit 0, every error fixture exits 1 with the
   expected `section/key: reason`, warning fixtures exit 0 with warning text.
2. `python tools/ms2/export_engine_catalogue.py --check` exits 0.
3. A legacy fixture validates with no MS2 diagnostic and exit 0; the runner
   asserts the manifest covers every §2.11 error and warning class.
4. `tests/ms2/negative/unresolved_region.ini` exits 1 with a single diagnostic
   naming the rule, the condition key and the unresolved region, and the load
   aborts before any scenario start.
5. `python tools/ms2/run_validation_corpus.py --legacy-warnings` reports no
   new warnings for legacy fixtures compared with the baseline list.

## Phase 1: core runtime

### R1 - Core state, P0 conditions and lifecycle

Depends on: M2. Scope: §2.8 tick phases, §2.8 lifecycle, §2.2/§2.10 opt-in.

Deliverables:

- MS2 runtime state: regions as cell sets, tags bound to object identity,
  variables (Global/House, 32-bit clamped), timers (integer simulation seconds
  at 15 ticks per second), objectives, messages, rule arming, cooldowns and
  evaluation order (priority descending, then `[MS2.Rules]` declaration order,
  then numeric condition order).
- P0 conditions only from §2.4; state actions only (`SetVariable`,
  `AddVariable`, `SetObjective`, `StartTimer`, `StopTimer`, `SetTimer`,
  `AddTimer`, `EnableRule`, `DisableRule`, `RearmRule`, `Message`).
- One MS2 tick phase at the §2.8 point in `LogicClass::AI`; hooks only enqueue
  immutable notifications. Legacy-then-MS2 order for mixed maps, no same-tick
  cascade; caps fail with a diagnostic and never drop a rule.
- Debug switch `--ms2-trace=<file>` (one line per fired rule, action and skip
  with tick, rule and entry) and `tools/ms2/run_scripted.py` to launch a
  fixture map and compare traces or action hashes.

Review checks:

1. `python tools/ms2/run_scripted.py --exe build/vanillara-debug/Debug/vanillara.exe --map tests/ms2/fixtures/r1/lifecycle.ini --trace /tmp/r1.log`
   shows `Once` firing once, `Repeat` honouring `CooldownSeconds`, disabled
   rules ignoring edges, and `RearmRule` re-arming.
2. `run_scripted.py --map tests/ms2/legacy/baseline.ini --baseline tests/ms2/legacy/baseline.json`
   matches the dfd6a58 baseline and writes no MS2 trace lines.
3. `tests/ms2/fixtures/r1/mixed_order.ini` trace proves legacy logic runs
   first, MS2 second, with no action visible to another rule in the same tick.
4. `tests/ms2/fixtures/r1/over_cap.ini` exits 1 with a diagnostic naming the cap.
5. Code review check: one MS2 call in `LogicClass::AI`; notification hooks
   contain no rule evaluation.

### R2 - P0 world actions, teams and P0 team orders

Depends on: R1.

Deliverables:

- Remaining P0 actions: sound, speech and music, `Win`/`Lose`, team creation,
  reinforcement and destruction, reveal, credits, `DestroyObject`; ordered
  world command phase; presentation queue for message, sound, speech, music
  and reveal, never writing simulation state.
- Team runtime per §2.6: instances with members, current step, wait and
  cooldown state; team body fields; `Max` enforcement; `Origin=Home` as
  waypoint 98.
- All P0 orders (`Move`, `Attack`, `Guard`, `Patrol`, `Wait`, `Stop`, `Hunt`,
  `Deploy`, `Unload`, `Load`, `Retreat`, `Goto`) with arrival, timeout,
  unreachable destination and `Goto` termination validation.
- The "Bridgehead" scenario (§2.13) as fixture and test map.

Review checks:

1. `run_scripted.py --map tests/ms2/fixtures/r2/bridgehead_win.ini --expect win`
   and `--map tests/ms2/fixtures/r2/bridgehead_lose.ini --expect lose` both
   reach the expected result at the expected tick.
2. `--validate-map tests/ms2/fixtures/r2/bridgehead_win.ini` exits 0.
3. `tests/ms2/fixtures/r2/orders.ini` trace covers arrival, timeout,
   unreachable destination (logged, step advances), `Goto` and the step bound.
4. Presentation actions logged in the queue cause no simulation difference:
   their trace hash matches a run with the presentation section removed.
5. Legacy baseline and existing test targets still pass.

### R3 - Deterministic saves, lockstep and map digest

Depends on: R2. Scope: §2.9 and §2.12 `saveload.cpp`, digest, lockstep.

Deliverables:

- Versioned MS2 save chunk with digest, read and written only for MS2 maps;
  legacy `ioobj.cpp` coding untouched.
- Map digest covers the whole INI including `[MS2]`; peers with a different
  script are rejected before the match.
- Action hash for scripted runs; integer-only evaluation, declaration-order
  iteration, no `PlayerPtr`, wall-clock or host UI state in conditions or
  simulation actions.

Review checks:

1. `run_scripted.py --map tests/ms2/fixtures/r2/bridgehead_win.ini --save-at 300 --reload`
   reports the same action hash as the uninterrupted run.
2. Two `-LOCALHOST` Debug peers on the same fixture log identical action
   hashes; changing one `[MS2]` value makes the second peer reject the map
   before start with a digest diagnostic.
3. A legacy save loads unchanged; a map without `[MS2]` writes no MS2 chunk.

### R4 - Co-op houses and `Players`

Depends on: R3. Scope: §2.9 co-op and house filters.

Deliverables:

- `Players` derived from the synchronized human-house list, not `PlayerPtr`;
  filters `Players`, `Allies`, `Enemies`, `Any`; `Win`/`Lose` with
  `House=Players` resolves all human houses together; house-scoped variables
  per live house; absent-house and missing-house diagnostics.

Review checks:

1. Two-human co-op fixture: `Players` rules fire for both, win and lose apply
   to both together, both peers log identical action hashes.
2. A fixture whose human house is absent from the map exits 1 with a
   diagnostic; a missing `For` with several house groups reports the §2.11
   warning.
3. Single-player traces from R3 are unchanged.

## Phase 2 and 3

### R5 - Catalogue depth: P1/P2 entries and P1 orders

Depends on: R4. Scope: §2.14 Phase 2. `catalogue.json` changes first, then the
generated engine table.

Deliverables:

- Every P1 condition, P1 action and P1 order from §2.4-2.6; `SetTeamOrders`;
  superweapon and bridge conditions; objective overlay or message-only
  projection as the existing HUD supports; the §2.2 `Visible` timer limit.
- P2 entries: `GrowShroud`, `EvacuateCivilians`, `Allied`/`AtWar`.
  `RandomChance` and its named saved 32-bit stream are included only if the
  user accepts them in this gate; otherwise they stay catalogue-only and
  validation rejects their use with a clear diagnostic.

Review checks:

1. Corpus manifest lists, for every newly enabled catalogue entry, one
   positive validation case, one negative validation case and one scripted
   runtime case; the runner passes.
2. An order-set fixture covers arrival, timeout, unreachable destination,
   `Goto`, interruption and save mid-order (`--save-at` during an order,
   reload, same step transitions).
3. `AllBridgesDestroyed` is true at scenario start when the map has no live
   bridges; `PowerBelow`, `SpyInfiltrated`, `Thieved`, `SuperweaponFired` and
   `TeamLeftMap` are edges and do not refire while true.
4. Saving and reloading at several ticks reproduces the same trace hash; v1
   and legacy suites pass.

### R6 - Editor, migration and scale

Depends on: R5. Scope: §2.14 Phase 3 and §2.11 editor.

Deliverables:

- Editor forms generated from `catalogue.json`: dropdowns, add/remove rows,
  inline reference checks, region highlight, tag picking, objective and
  message preview, validate-map command. Manual INI editing stays supported.
- Optional legacy-to-MS2 converter, report-only by default, never rewriting a
  legacy file on open.
- Mixed-map bridge actions only if needed and approved; cap changes only under
  a version bump.

Review checks:

1. Editor round-trip of every fixture loses nothing; unknown future fields are
   preserved only when the version allows them.
2. Converter run on a legacy fixture leaves the file byte-identical
   (`git diff --no-index --exit-code`) and prints only a report.
3. A fixture at 256 rules and each §2.10 cap limit stays inside the simulation
   tick budget on the Debug build, with measured tick time in the log.
4. A 1,000-legacy-trigger fixture matches the legacy baseline; an MS2-only
   map allocates no legacy trigger heap records (allocation counter test).

## MS2 v2 follow-on gates

Every V2 gate applies only to maps with `[MS2] Version=2`; v1 and legacy maps
are unchanged. Each gate records one positive validation case, one negative
validation case and one scripted runtime case per catalogue entry it adds, and
refreshes `catalogue.json`, the generated engine table and the drift check.

### V2-LOGIC - Nested rule logic, delays, repetition and groups

Guide: [map-trigger-logic.md](map-trigger-logic.md). Depends on: R5.

Deliverables: nested AND/OR/NOT groups, priorities, fixed and random delays,
cooldowns, finite and infinite repetition, `ForceRule` with loop guards, rule
groups and folders, difficulty, per-player rules, success and failure actions,
deterministic evaluation.

Review checks:

1. Each construct has positive and negative validation cases and a runtime
   case in the corpus.
2. A `ForceRule` cycle without a wait, guard or terminal step is rejected at
   validation with a diagnostic naming the cycle.
3. Random delays use only named saved streams: save at tick N, reload, and a
   two-peer run produce identical trace hashes.
4. Difficulty and per-player results depend only on synchronized state.
5. v1 and legacy regression suites pass unchanged.

### V2-VARS - Variables, streams, clocks and campaigns

Guide: [map-variables-and-campaigns.md](map-variables-and-campaigns.md).
Depends on: V2-LOGIC.

Deliverables: variable operations and comparisons, random streams, clocks,
campaign variables, next mission, save and co-op semantics from the guide.

Review checks:

1. A saved stream produces the same sequence after save and reload and across
   two peers.
2. A campaign-variable fixture carries its values into the next mission
   fixture.
3. In a two-human co-op fixture, house-scoped variables stay isolated per
   house and shared state is identical on both peers.
4. Clock-derived conditions and actions advance only by simulation ticks.
5. v1 saves load unchanged.

### V2-CONDS - Extended condition catalogue

Guide: [map-events-and-conditions.md](map-events-and-conditions.md).
Depends on: V2-LOGIC, V2-VARS.

Deliverables: the extended edge and level conditions (regions, teams, dwell,
proximity, discovery, damage, ownership, production, statistics, transport,
session, object state) with typed fields and descriptions.

Review checks:

1. A coverage test maps every condition named in the guide to a catalogue
   entry and fails on omissions.
2. Every new condition has a positive and a negative validation case and a
   runtime case.
3. Edge conditions cannot be negated and do not refire while true; level
   conditions read state only.
4. Two peers produce identical trace hashes on the condition fixture.

### V2-ACTS - Extended action catalogue

Guide: [map-actions.md](map-actions.md). Depends on: V2-CONDS.

Deliverables: the extended actions (spawning, transfer and sale, production
and technology, house transfer, playable area, area effects, chronoshift,
bridges, statuses, superweapons, multipliers) with typed fields.

Review checks:

1. Every new action has a positive and a negative validation case and a
   runtime case.
2. Presentation-only additions cannot be used as conditions and do not change
   the simulation trace hash.
3. Saving mid-effect and reloading reproduces the same trace hash; two peers
   log identical action hashes.
4. Invalid targets (dead tag, enemy-only object, missing prerequisite) fail
   validation or are logged as skipped exactly as the guide states.

### V2-TEAMS - Team and AI extensions

Guide: [map-team-and-ai.md](map-team-and-ai.md). Depends on: V2-VARS, V2-ACTS.

Deliverables: team origins, loaded transport spawns, team groups, AI profiles
and delays, team-versus-team orders, member transfer, random reinforcement and
retasking from the guide.

Review checks:

1. Save mid-order, reload and continue shows the same order cursor and step
   transitions.
2. Transport spawn and random reinforcement are deterministic: identical
   traces after reload and across two peers.
3. AI delays advance on simulation ticks only.
4. Member transfer preserves member counts and validation rejects a transfer
   that violates the guide's rules.
5. Every new fill or order in the guide has validation negative cases.

### V2-PRES - Objectives and presentation

Guide:
[map-objectives-and-presentation.md](map-objectives-and-presentation.md).
Depends on: V2-LOGIC, V2-VARS.

Deliverables: objectives, markers, HUD items, message substitution, flash,
animation, lighting, cameras, controls and safe cinematics from the guide.

Review checks:

1. A test asserts no presentation action is accepted as a condition and none
   changes the simulation trace hash.
2. Cinematic controls that pausing or camera movement would break are
   rejected in multiplayer.
3. Message substitution output is identical for the same saved state.
4. HUD and objective state survive save and reload; camera state does not
   enter the sim hash.

### V2-EXAMPLES - Five worked scenarios

Guide: [map-mission-examples.md](map-mission-examples.md). Depends on all V2
gates above.

Deliverables: the five scenarios as complete `Version=2` fixture maps under
`tests/ms2/v2/examples/`, with the guide's expected outcomes encoded in the
corpus manifest.

Review checks:

1. `--validate-map` exits 0 on all five scenarios.
2. `run_scripted.py` reaches each scenario's expected win, loss or state
   assertions within its stated tick budget.
3. Save and reload, and two-peer `-LOCALHOST` runs, produce identical action
   hashes for scenarios that reach the stated checkpoints.
4. The full suite passes: M2 validation corpus, v1 runtime corpus, v2 corpus
   and the legacy baseline.
