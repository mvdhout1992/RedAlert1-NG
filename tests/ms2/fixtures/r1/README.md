# R1 playable fixtures and verification

These fixtures cover gate R1 of `design/map-scripting-milestones.md`: MS2 core
state, P0 conditions, state actions and lifecycle on real playable maps based on
`build/vanillara-debug/share/vanillara/techbuilding_test.mpr`. No R2 world
actions, teams or orders are implemented or tested here.

## Files

- `lifecycle.ini` / `lifecycle.expect.json`: playable map with four scenario
  timers and these checks in a 100-tick real Debug run:
  - `OnceOnly` fires once at tick 15;
  - `RepeatTick` (`Fire=Repeat`, `CooldownSeconds=2`) fires at ticks 1, 31, 61
    and 91;
  - `DisabledEdge` ignores the tick 15 edge while disabled (skip line
    `reason=disabled`, no action);
  - `Rearmable` fires at tick 15, `RearmDriver` fires at tick 30 and calls
    `RearmRule`, and the rearmed rule fires again at tick 45;
  - `Gated`, `EnableGated`, `DisableBeforeEdge`, `DisabledByAction` cover
    `EnableRule` / `DisableRule`;
  - `StateOps` and `ManualExpired` cover `SetVariable`, `AddVariable`,
    `SetObjective`, `StartTimer`, `StopTimer`, `SetTimer`, `AddTimer` and
    `Message`; `ObjectiveDone` and `ObjectiveReopen` cover objective state and
    terminal-objective rejection (skipped action line).
- `mixed_order.ini` / `mixed_order.expect.json`: playable mixed legacy/MS2 map.
  The legacy `LegacyReinforce` trigger creates a USSR `2TNK` reinforcement at
  tick 1; MS2 rule `SeeLegacy` sees it in the MS2 phase of the same tick 1, and
  `Cascade` sees `SeeLegacy`'s variable only at tick 2. This proves legacy logic
  runs first, MS2 second, with no same-tick action cascade.
- `over_cap.ini` / `over_cap.expect.json`: full playable map with 33 actions in
  one rule. The real Debug run exits 1 with
  `MS2.Rule.TooMany/Action.33.Type: rule 'TooMany' has 33 actions, exceeds cap 32`.
- `tools/ms2/run_scripted.py`: stdlib-only runner. It copies the map into the
  game data directory, writes a temporary `spawn.ini` with
  `IsSinglePlayer=Yes` and `Scenario=<temporary map>`, launches
  `vanillara -MINIMIZED -NOAUDIO -NOINTRO -LOCALHOST -SPAWN --MS2-RUN=<ticks>`
  (plus `--MS2-TRACE=<file>`), restores `spawn.ini`, removes the temporary map
  and checks the exit code, trace, diagnostics, sidecar expectations and legacy
  baseline observation. Logs and traces are only written where requested.

## R1 review checks

Run from the repository root after `cmake --build --preset vanillara-debug`:

```sh
python tools/ms2/run_scripted.py --exe build/vanillara-debug/Debug/vanillara.exe --map tests/ms2/fixtures/r1/lifecycle.ini --trace /tmp/r1.log
python tools/ms2/run_scripted.py --map tests/ms2/legacy/baseline.ini --baseline tests/ms2/legacy/baseline.json
python tools/ms2/run_scripted.py --exe build/vanillara-debug/Debug/vanillara.exe --map tests/ms2/fixtures/r1/mixed_order.ini --trace /tmp/r1-mixed.log
python tools/ms2/run_scripted.py --exe build/vanillara-debug/Debug/vanillara.exe --map tests/ms2/fixtures/r1/over_cap.ini
python -m unittest discover -s tools/ms2 -p "test_*.py" -v
python tools/ms2/export_engine_catalogue.py --check
python tools/ms2/run_validation_corpus.py --exe build/vanillara-debug/Debug/vanillara.exe
python tools/ms2/run_validation_corpus.py --exe build/vanillara-debug/Debug/vanillara.exe --legacy-warnings
```

All commands exit 0. The legacy baseline run writes no MS2 trace lines (the
trace file is never created for a map without `[MS2]`). Existing
`-SPAWN` launch with `IsSinglePlayer=Yes`, `Scenario=techbuilding_test.mpr` and
`--MS2-RUN=30` also exits 0.

Code review evidence for R1 check 5: `redalert/logic.cpp` contains exactly one
`MS2_Tick()` call, at the end of `LogicClass::AI` after object, team and house
updates. The notification hooks in `redalert/techno.cpp` (`ObjectDestroyed`,
`ObjectCaptured`) and `redalert/foot.cpp` (`ObjectMoved`) call only
`MS2_Notify_ObjectDestroyed`, `MS2_Notify_ObjectCaptured` and
`MS2_Notify_ObjectMoved`; those functions in `redalert/ms2_runtime.cpp` only
append records to `State.pending`. `EvaluateRule` is called only from
`MS2_Tick`.

## Legacy baseline measurement (dfd6a58)

`tests/ms2/legacy/baseline.ini` is a playable full map based on
`techbuilding_test.mpr` and validates as a legacy map with no diagnostics.
Its legacy triggers produce deterministic effects: the existing reveal trigger,
`SetGlobal7` and `GlobalSetSeen` (chained globals 7 and 8), and
`StartMissionTimer` / `TimerExpired` (mission timer 1/10 minute = 90 ticks and
global 9 on expiry).

The isolated detached worktree `E:/RedAlert1-NG-r1-baseline` at commit
`dfd6a581bd88977c9b1f0fae2af8ff9bdb5bb8b9` was built per `AGENTS.md` with
`cmake --preset vanillara-debug` and `cmake --build --preset vanillara-debug`.
For this measurement only, the worktree received temporary observation-only
instrumentation: a deterministic `--MS2-RUN=<ticks>` loop that calls the real
`Logic.AI()` and increments `Frame` once per tick, and a per-tick legacy state
line enabled only by `VANILLARA_LEGACY_OBSERVE=<file>` at the end of
`LogicClass::AI`. The exact temporary diff is recorded in
`tests/ms2/legacy/dfd6a58-observation.patch`; `E:/RedAlert1-NG` was not
touched. The baseline executable used the existing MIX data in
`E:/RedAlert1-NG-map-scripting-design/build/vanillara-debug/share/vanillara`
(the baseline worktree has no copied share data directory).

The recorded measurement was produced by the real dfd6a58 build with:

```sh
python tools/ms2/run_scripted.py \
  --exe E:/RedAlert1-NG-r1-baseline/build/vanillara-debug/Debug/vanillara.exe \
  --data E:/RedAlert1-NG-map-scripting-design/build/vanillara-debug/share/vanillara \
  --map tests/ms2/legacy/baseline.ini \
  --record-baseline tests/ms2/legacy/baseline.json --ticks 220
```

`baseline.json` stores the observed SHA-256
`3c99c3438259628a0f813d946ddacb2d67cd346a31033a0031973276b226a8ea` and 92
state transitions: tick 1 `visionary=1`, `triggers=4`, `logic=4`; tick 91
`timerActive=1`, `timer=90`, `globals=00000180` (globals 7 and 8 set),
`triggers=1`, `logic=1`; the timer counts down deterministically through tick
180; tick 181 `timerActive=0`, `timer=0`, `globals=00000380` (global 9 set),
`triggers=0`, `logic=0`. Re-running the current Debug executable with the same
fixture and tick count reproduces the same transitions and hash; the baseline
run produces no MS2 trace lines.

## Verification notes

- The real game's `Read_Scenario_INI` failure path would show a blocking message
  box. For `--MS2-RUN` runs, a failed scenario load now exits through
  `MS2_Finish_Scripted_Run(1)` instead, so `over_cap.ini` and other invalid maps
  return exit code 1 with their diagnostics.
- `Frame` advances once per scripted tick in `Main_Game`, matching the normal
  main loop order (`Logic.AI()` then `Frame++`), so legacy time triggers and
  `FrameTimerClass` timers behave like the real game in mixed/baseline runs.
- `lifecycle.ini` and `mixed_order.ini` validate with 0 errors and 0 warnings;
  `over_cap.ini` validates with the expected cap error; `baseline.ini`
  validates as a legacy map with no diagnostics.
- The M1/M2 regression suites still pass (unittest, engine catalogue check,
  validation corpus 59/59 and legacy warnings 0 new).
