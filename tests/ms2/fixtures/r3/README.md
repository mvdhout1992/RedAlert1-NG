# R3 deterministic save/reload and two-peer fixtures

These fixtures cover gate R3 of `design/map-scripting-milestones.md`: the
versioned MS2-only save chunk with digest validation, real save/reload
determinism, deterministic action hashing, the whole-INI map digest and
two-peer localhost lockstep rejection. Both maps reuse the terrain of
`techbuilding_test.mpr` through `bridgehead_win.ini`.

## Files

- `peers.ini`: two-peer deterministic fixture. `TickClock` (1 second) and
  `FinishClock` (3 seconds) drive `Start` (SetVariable, SetObjective, Message),
  `Grow` (Repeat level rule incrementing `PeersSeen` while below 5) and
  `Finish` (Message and `Win House=Greece` at tick 45). No Prebuilt teams, so a
  mismatched map writes no simulation lines before rejection.
- `peers_mismatch.ini`: the same map with one `[MS2]` value changed
  (`FinishClock = Seconds=4`). Peers with this map against `peers.ini` must
  reject the map at frame-0 sync before any simulation tick.
- `peers.expect.json`: expected fire sequence, Win command and result tick.

## R3 review checks

Run from the repository root after `cmake --build --preset vanillara-debug`:

```sh
python tools/ms2/run_scripted.py --map tests/ms2/fixtures/r2/bridgehead_win.ini --save-at 300 --reload
python tools/ms2/run_scripted.py --map tests/ms2/fixtures/r3/peers.ini --peers 2
python tools/ms2/run_scripted.py --map tests/ms2/fixtures/r3/peers.ini --peers 2 --peer2-map tests/ms2/fixtures/r3/peers_mismatch.ini
python tools/ms2/run_scripted.py --map tests/ms2/legacy/baseline.ini --baseline tests/ms2/legacy/baseline.json --save-at 50 --reload
python tools/ms2/run_scripted.py --map tests/ms2/fixtures/r3/peers.ini --save-at 17 --reload --reload-map tests/ms2/fixtures/r3/peers_mismatch.ini
```

- Check 1: the uninterrupted and save/reload runs report the same engine
  action hash (`MS2 actionhash=<16 hex>`) and the same Python simulation hash.
- Check 2: the matched peers exit 0 with identical action hashes and traces;
  with `--peer2-map peers_mismatch.ini` both peers exit 1 with
  `error: map digest mismatch: local=<40 hex> (crc=<8 hex>) peer-crc=<8 hex>`
  and no simulation ticks.
- Check 3: the legacy baseline map writes `ms2chunk=no`, produces no trace,
  and its save/reload observation hash and transitions match
  `tests/ms2/legacy/baseline.json`. `--reload-map` proves an MS2 save is
  rejected with `map digest mismatch` when the map script changed.
- All runs write `Seed=1` into `spawn.ini`; the R2 APC load/unload timing
  variation was caused by the legacy random seed (`Init_Random` seeded from
  wall-clock time) shifting legacy mission delays, so scripted runs now use a
  fixed seed.
