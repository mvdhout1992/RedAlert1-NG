# P058 map resize regression (offline debug hook)

This note records verified observations for the opt-in RA1 action 46 map resize
(`ResizePlayableMap=yes`, `TACTION_MAP_RESIZE_PLAYER_VIEW`). It began as documentation and verification; attempt 27 adds a narrow protection
for resize-excluded vehicles and infantry (see below).

## Verified observations

- Debug offline hook: `P058_RESIZE_TEST=505939978` resized from initial
  `32,32 64x64` to origin `10,8` size `40x30` and logged PASS.
- Comparing the candidate debug build with itself for that shrink produced no
  replay entry: `ERROR: RECORD.BIN has no replay.bin entry` (compare exit 1).
- Temporary traces used for that investigation were removed; the source is
  clean without them.
- Trace result for the shrink: at frame 1, `PlayerLoses` became true during
  `Logic.AI`; `HouseClass::MPlayer_Defeated` reported
  `all_allies=1 num_alive=1 num_humans=0 playerDefeated=1 solo=0 coop=0`
  (skirmish, not co-op). This is skirmish elimination, not a proven crash.
- That trace predates attempt 27 and did not establish whether units excluded by
  the shrink were still alive. The exclusion is not permission to suppress a
  legitimate defeat; defeat handling is not suppressed.
- Workaround for a passing resize run: keep starting positions and units
  inside the new playable bounds. `P058_RESIZE_TEST=977019938` (origin `34,36`
  size `60x58`) passed previously with 432 identical simulation CRCs.

## Attempt 22 verification (2027-01-02)

- Clean source without traces built with `cmake --build --preset vanillara-debug`
  (exit 0, `build/p058-attempt22-build.log`).
- Required baseline comparison:
  `python tools/compare-port-replays.py ../RedAlert1-NG-port-baseline/build/vanillara-debug/Debug/vanillara.exe build/vanillara-debug/Debug/vanillara.exe --data-dir build/port-test --seconds 12`
  passed: 432 common frames have identical simulation CRCs
  (`build/p058-attempt22-baseline-compare.log`).
- Candidate vs candidate with `P058_RESIZE_TEST=977019938` passed: hook line
  `P058 action46 PASS mode=record ... before=32,32 64x64 after=34,36 60x58 requested=977019938`
  (both runs, `build/p058-attempt22-977-resize.log`) and 432 common frames have
  identical simulation CRCs (`build/p058-attempt22-977-compare.log`).

## Attempt 27: excluded vehicles/infantry protection (2027-01-02)

- Before the fix (`build/count58.prev.txt`): frame 0 had 5 vehicles and 2
  infantry, no human-player assets.
- After the fix (`build/count58.txt`): frames 0 and 1 each totaled 12 vehicles
  and 4 infantry, with both sides present.
- Scope: `MapResize_ProtectObjects` / `MapResize_IsProtected` protect only
  vehicles and infantry excluded by a shrink from edge-of-world deletion and
  similar cleanup. There is no general freeze and no promise about save files
  or replay compatibility for resized games.
- Verification (2027-01-02): clean Debug build passed
  (`build/final27-build.log`); required baseline comparison passed with 432
  identical simulation CRCs (`build/p058-attempt27-baseline-compare.log`);
  candidate vs candidate with `P058_RESIZE_TEST=505939978` passed with 432
  identical simulation CRCs (`build/tiny22.log`); `git diff --check` clean.

## Next test and limits of the offline hook

- Next test: run action 46 through a real map trigger (or replay) with
  `ResizePlayableMap=yes` instead of the startup environment hook, and check
  win/lose triggers, save/load and replay playback. Off-center shrink of
  excluded vehicles/infantry now keeps them alive (attempt 27); excluded
  buildings and save/replay semantics for resized games remain untested. Whether skirmish elimination should count
  only units inside the playable bounds. Do not change defeat logic until that
  is understood.
- The offline hook is debug-only, runs only in offline single-player or
  skirmish (`GAME_NORMAL`, `GAME_SKIRMISH`), never in network sessions, skips
  trigger parsing and dispatch, and resizes once right after `Start_Scenario`.
  It runs in recording mode (`mode=record record=1 play=0`), so it verifies
  deterministic simulation CRCs for recording runs, not replay playback, save
  compatibility or network synchronization.
