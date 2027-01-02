# P058 map resize regression (timed triggers)

P058 action 46 (`TACTION_MAP_RESIZE_PLAYER_VIEW`) is opt-in through
`[Basic] ResizePlayableMap=yes` (default off). This note records the durable
offline regression for timed triggers and the limits of that evidence. No
production source changes were made for attempt 31 or attempt 32.

## Helper

`tools/p058-resize-regression.py` (Python standard library only) copies the
supplied data directory into isolated `on` and `off` fixture directories and
edits only their map copies. It never writes to the source data directory.
It uses the exact lines from `build/resize28/gputest.mpr`:

```ini
[Basic]
ResizePlayableMap=yes
[Trigs]
sml=0,12,0,0,13,-1,1,0,-1,0,46,-1,-1,505939978,0,-1,-1,0
big=0,12,0,0,13,-1,3,0,-1,0,46,-1,-1,1077944352,0,-1,-1,0
```

The `on` fixture has both lines; the `off` fixture has the same `[Trigs]`
entries but no `ResizePlayableMap=yes`. The helper refuses to overwrite the
source, refuses an output directory that equals, contains, or is nested inside
the source data directory (compared after resolving links), refuses a
non-empty output directory, refuses a map without `[Basic]` or with an
existing `ResizePlayableMap` key or `[Trigs]` `sml`/`big` entries, and
optionally checks the exact lines against a `--reference-map`. It rejects a
`spawn.ini` `Scenario` that is absolute or escapes the fixture copy, skips
`RECORD.BIN` case-insensitively when copying, and removes the `on`/`off`
directories it created if fixture generation fails.

For each fixture it invokes `tools/compare-port-replays.py` twice with the
candidate executable (candidate vs candidate deterministic self comparison),
then compares the enabled and disabled per-frame replay CRCs. It requires the
common frames to be contiguous and to cover both pre-90 and post-270 gameplay
(first common frame below 90, last common frame above 270), and requires the
first enabled/disabled CRC mismatch to be at or after frame 90 and before
frame 270. It fails if the frames are too short, if CRCs already differ before
frame 90, if the first mismatch is at or after frame 270, or if they never
differ. These frame bounds come from the map's timed `sml`/`big` triggers; the
check does not assert an exact resize rectangle, exact mismatch frame, or that
bounds were restored at frame 270 (a CRC divergence at 143 only shows the
enabled run differs from the disabled run; restore at 270 is observed by
diagnostics, not proven by CRC).

## Command run (Debug)

Attempt 32 (exit 0, log `build/p058-helper-attempt32.log`), without a reference map:

```sh
python tools/p058-resize-regression.py \
  --data-dir build/port-test \
  --out-dir build/p058-check32
```

- `on` self comparison: `PASS: 426 common frames have identical simulation CRCs`.
- `off` self comparison: `PASS: 428 common frames have identical simulation CRCs`.
- enabled vs disabled: `PASS: on/off differ on at least 10 of 426 common frame(s); first differing frame 143`
  (426 common frames span frames 0-425, so pre-90 and post-270 are covered and
  the first mismatch 143 is in [90, 270)).
- Fixtures were written under `build/p058-check32/on` and `off`; the
  source `build/port-test/gputest.mpr` was not modified.

Attempt 31 ran the same helper before the coverage/window checks were added,
with `--out-dir build/p058-fixtures-attempt31 --reference-map build/resize28/gputest.mpr`
(log `build/p058-helper-attempt31.log`) and the same frame counts and first
differing frame 143.

Earlier evidence (not rerun by attempt 31 or 32): clean debug candidate enabled
self-comparison had 429 matching frames and the classic baseline comparison
passed with 432 frames. Temporary diagnostics that were removed before this
attempt observed enabled runs at frame 90 changing `32,32 64x64` to `10,8
40x30` and frame 270 restoring the original bounds, with 12 vehicles and 4
infantry at all four samples. That is not proof of unit identity or activity;
with the flag off, both actions left bounds unchanged.

## Limitations

- The helper covers offline skirmish recording runs with a fixed seed and the
  supplied map only. It does not test replay playback, save/load, network
  synchronization, co-op, or other maps.
- It asserts only CRC divergence starting in frames 90-269 (via the shared
  replay parser), not an exact resize rectangle, exact mismatch frame, unit
  identity, unit activity, victory/defeat outcomes, or camera state. CRC
  divergence does not prove that bounds were restored after frame 270; the
  restore observation comes only from temporary diagnostics.
- The debug-only `P058_RESIZE_TEST` hook remains separate from this helper;
  the helper does not enable the environment hook and does not modify the
  source map.
- `[Trigs]` timing is taken from the map's exact lines; if a run is too short
  to reach the trigger it fails instead of silently passing. Use a longer
  `--seconds` only when the map's timing needs it.
- No production files were changed; no C++ test executable was added.

## Attempt 34: repeatable probe diagnostics patch
The temporary diagnostics are preserved as a test-only unified diff,
`tools/p058-probe33.patch`. It adds only instrumentation (no gameplay
change): `P058_Probe33_Snapshot` in `redalert/taction.cpp` (declared in
`redalert/taction.h`), called from `redalert/logic.cpp` before and after
action 46 and at frame 380. It appends `SNAP <tag> frame=<n>` blocks to the
relative file `p058-probe33.txt` in the game working directory. Each block
records `MAP x y w h`, units (`U`), infantry (`I`) and buildings (`B`) with
`id`, `owner`, `type`, `mission`, lepton position (`x`,`y`) and strength,
plus per-house `H` lines (`power`, `drain`, `defeated`, `activeb`). Cell
coordinates are leptons divided by 256.

Apply, build and run on the helper's `on` fixture (the helper creates
isolated fixtures from `build/port-test`):
```sh
git apply --check tools/p058-probe33.patch
git apply tools/p058-probe33.patch
cmake --build --preset vanillara-debug
python tools/p058-resize-regression.py --data-dir build/port-test --out-dir build/p058-fixtures
python tools/compare-port-replays.py build/vanillara-debug/Debug/vanillara.exe build/vanillara-debug/Debug/vanillara.exe --data-dir build/p058-fixtures/on --seconds 12 --keep
# copy p058-probe33.txt from the kept ra-replay-* run directory to build/probe33-attempt34.txt
python tools/p058-check-probe.py build/probe33-attempt34.txt
git apply -R tools/p058-probe33.patch
```
Attempt 34 applied the patch, built debug and ran on the helper fixture
(`build/resize28`); both runs recorded 429 frames with identical simulation
CRCs. The saved output is `build/probe33-attempt34.txt`. The stdlib-only
script `tools/p058-check-probe.py` parses it and asserts the four action
bounds, identical 12 unit + 4 infantry identities/positions across each
before/after action pair, and retention of the excluded owner-12 guards
through restoration; a mutated copy must fail.

Findings (cells = leptons / 256):
- The resize rectangle is `x=32 y=32 w=64 h=64`, becomes `x=10 y=8 w=40 h=30`
  after the first action (frame 90), and is restored to `x=32 y=32 w=64 h=64`
  after the second (frame 270).
- The owner-13 MCV, not owner 12, moved from cell (87,84) at frame 90 to
  (87,83) at frame 270: outside the small rectangle but inside the original
  rectangle. The owner-12 MCV stayed at (14208,11136) (cell (55,43)) in every
  snapshot, and all owner-12 guard units and infantry were retained through
  the restoration.
- At frame 380 an owner-13 `FACT` sits at the moved MCV's raw position
  (22400,21376). The probe also lists `POWR` owner 13 at (254,254) with house
  13 `activeb=2`, but `IsActive` includes limbo objects, so this does not
  prove a power plant was placed.

## Save-game persistence

`redalert/mapresize-save.h` adds an optional save-game extension block written
after the beacon and waypoint route blocks. It is written only when
`MapResize_Active` is set, so classic saves and saves without a resize are
byte-for-byte unchanged. The block is 16 bytes (magic `MRSZ`, size 8, version
1, active flag). Loading is best effort: an older save that ends before the
block, or a truncated, wrong-magic, wrong-version or invalid-flag block, leaves
`MapResize_Active` reset to inactive. The runtime flag is set again after load
so the outside-map guards, targeting drops and acquisition restrictions stay
in force; the raw bounds are already part of the saved map. The
`[Basic] ResizePlayableMap=yes` opt-in is not stored in the save: `Load_Game`
re-reads the scenario map and calls the rule readers again.

Focused coverage in `tests/mapresize.cpp` uses a fake pipe/straw to check that
an inactive save writes nothing, an active block round-trips and is fully
consumed, and old, truncated, bad-magic and invalid-flag inputs are rejected.
