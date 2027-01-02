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
