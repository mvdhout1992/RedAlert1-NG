# R2 playable fixtures and verification

These fixtures cover gate R2 of `design/map-scripting-milestones.md`: P0 world
actions, the presentation queue, MS2 team instances, P0 team orders and the
"Bridgehead" scenario (`design/map-scripting.md` section 2.13) on real Debug
builds. Both maps reuse the terrain packs of `techbuilding_test.mpr` with a
60x40 playable area at `[Map] X=1, Y=1, Width=60, Height=40`.

## Files

- `bridgehead_win.ini` / `bridgehead_win.expect.json`: the Bridgehead script
  from section 2.13 plus four fixture teams (`PlayerBridge`, `HQEngineer`,
  `DestroyerHQ` unused here, and the design's `Relief`/`SovietCounter`). The
  `AutoMoveToBridge` and `AutoCaptureHQ` driver rules stand in for the human
  player's mouse commands: `CreateTeam PlayerBridge` orders the three Beach
  units across the bridge, `CreateTeam HQEngineer` sends the pre-placed
  engineer to capture the damaged Forward HQ through `Attack Tag=ForwardHQ`.
  Expected result: `win` at tick 2810 (BeachContact 1, BridgeSecured 440,
  ForwardHQCaptured 552, ReinforceTeam Relief and SovietCounter 2701 at the
  180 second timer, MissionWon 2810).
- `bridgehead_win_nopres.ini`: the same map with every `Message` action
  removed from the rules and the remaining actions renumbered. The runner
  (`presentationFreeMap` in the expectations) compares the simulation hash of
  both runs; the six queued `Message` presentation records make no difference
  to simulation state, trace hash, ticks or result.
- `bridgehead_lose.ini` / `bridgehead_lose.expect.json`: same scenario with
  `AutoDestroyHQ` (`DestroyObject Tag=ForwardHQ`) instead of the capture
  driver. `ForwardHQLost` fails both objectives and loses at tick 442.
- `orders.ini` / `orders.expect.json`: team/order fixture covering all twelve
  P0 orders (`Move`, `Attack`, `Guard`, `Patrol`, `Wait`, `Stop`, `Hunt`,
  `Deploy`, `Unload`, `Load`, `Retreat`, `Goto`) and the P0 world actions:
  - `Mover`: Move arrival, Wait timeout, Guard timeout, Stop;
  - `BadMover`: `Move Waypoint=97` (undefined waypoint) logs `unreachable`
    and advances to Wait and Stop;
  - `Looper`: Wait/Goto loop logs `timeout` and `goto` repeatedly;
  - `Spinner`: `Loop=yes` Goto cycle hits the 16-step bound and logs
    `skipped reason=step-limit`;
  - `Patroller`: Patrol alternates Near/Far and logs `arrived`;
  - `Hunter`, `Striker` (Attack Tag on a destroyed tag), `Builder` (MCV at
    cell 400 deploys into a `FACT` building, logged as `building=FACT`),
    `Transporter` (APC plus engineer: `Load` logs `passengers=1 onmap=0`,
    then `Unload` logs `passengers=0 onmap=1`; the APC waits for its door to
    close before unloading), `Loader` (Load, no transport), `Retreater`
    (Retreat), `Reinf` (ReinforceTeam + Max), `Victim`/`Victim2`
    (DestroyTeam Disband/Kill);
  - `Pres` queues RevealRegion, RevealMap, PlaySound, PlaySpeech and PlayMusic;
  - `Setup` and `Cleanup` cover GiveCredits, DestroyObject, team-max skips
    and a negative GiveCredits clamped at zero.
- `tools/ms2/run_scripted.py`: parser extended for `team`, `order`,
  `command`, `presentation` and `result` records, a subset expectation
  matcher, the simulation hash (presentation actions and queue records
  excluded; action numbers normalised to their types) and
  `--expect win|lose`. The presentation-free comparison runs automatically
  from `presentationFreeMap`.
- `tools/ms2/test_run_scripted.py`: stdlib unit tests for the trace parser,
  simulation hash, expectation matching, forbidden records and the fixture
  contract (result ticks, all twelve orders, presentation-free map).

## R2 review checks

Run from the repository root after `cmake --build --preset vanillara-debug`:

```sh
python tools/ms2/run_scripted.py --map tests/ms2/fixtures/r2/bridgehead_win.ini --expect win
python tools/ms2/run_scripted.py --map tests/ms2/fixtures/r2/bridgehead_lose.ini --expect lose
python tools/ms2/run_scripted.py --map tests/ms2/fixtures/r2/orders.ini --trace /tmp/r2-orders.log
build/vanillara-debug/Debug/vanillara.exe --validate-map tests/ms2/fixtures/r2/bridgehead_win.ini
python tools/ms2/run_scripted.py --map tests/ms2/fixtures/r1/lifecycle.ini
python tools/ms2/run_scripted.py --map tests/ms2/legacy/baseline.ini --baseline tests/ms2/legacy/baseline.json
python -m unittest discover -s tools/ms2 -p "test_*.py" -v
```

Notes: `MS2_Scenario_Load` does not reload rule data or rebuild the engine
type tables; it validates the map read-only against the tables already built
by `Init_Game` and the map overrides (the type-name heaps are only seeded when
empty, for offline `--validate-map` runs). The legacy `unit.cpp` unload code
is unchanged: the MS2 `Unload` order waits until the transport door is closed
before issuing `MISSION_UNLOAD`. The Bridgehead `CounterAttack` order set
keeps the design's warning about a backward `Goto` without a
Wait/Guard/Stop; `--validate-map` still exits 0. `bridgehead_win.ini`,
`bridgehead_lose.ini` and `orders.ini` are static MS2 validation passes with
warnings only.
