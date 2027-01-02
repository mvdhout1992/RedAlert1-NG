# Port extras: tech income, autosave, right-drag scroll, long INI lines, custom theaters

This file describes the classic ports added by the `port-extras` work and how to test them.
Everything that changes gameplay is off unless the synced rules or the map turn it on, so a
stock game behaves exactly like the original. Local options live in `redalert.ini` and only
change what that player sees or saves. Nothing here changes the saved-game format.

No build or game run was done in this worktree (the orchestrator builds centrally). The
changes were checked by reading the code, by focused source checks and by `git diff --check`.

## Status by checklist ID

| ID | Feature | Status |
| --- | --- | --- |
| P019 | Oil Pump income and capture bonus | Implemented, optional, default off |
| P027 | Autosave | Implemented (autosave part); opt-in memory-first saving for autosaves |
| P031 | Right-button drag scrolling | Partial: default classic right click unchanged; opt-in `ScrollMethod` 0/1/2 coasting and local drag/coast options |
| P035 | Income from buildings (`ProvidesCredits`) | Implemented, optional per building type, default off |
| P050 | Long settings lines (up to 1,024 characters) | Implemented |
| P079 | `Custom1` to `Custom4` theaters | Implemented |

### P035 Income from buildings (`ProvidesCredits`)

Set on a building type in `rules.ini` (or a map's rules), so every player in a game has it:

```ini
[POWR]
ProvidesCredits=yes
ProduceCashAmount=25
ProduceCashDelay=100
ProduceCashStartup=1000
```

- `ProduceCashAmount` credits are paid to the owner every `ProduceCashDelay` frames while the
  building is active, not in limbo, has strength above zero and belongs to a living,
  non-neutral house. Payouts happen on the shared game frame counter (`Frame % delay == 0`),
  the same as the tech buildings reference (`238531a`), so they stay in sync and in replays.
- `ProduceCashStartup` is paid once, when the building is captured for the first time (the
  existing `IsCaptured` flag prevents paying again on re-captures).
- Default for every building type is `ProvidesCredits=no` (all amounts 0), so stock rules
  are unchanged. Values are clamped to 0..100000. No fields were added to
  `BuildingTypeClass` (the save-game version hashes `sizeof(BuildingTypeClass)`); the values
  live in `RulesClass::ExtrasPorts.Buildings[StructType]`
  (`RulesClass::ExtrasBuildingIncome`), read in `RulesClass::Objects` right after
  `BuildingTypeClass::Read_INI` with the current value as fallback. `RulesClass::Reset`
  restores the whole `ExtrasPorts` from `_default_rules`, clearing values a map set for
  other building types.

### P019 Oil Pump income

Port of the `oil-pump-income` / `Replays-V1-integration` patch (`src/oil_pump.asm`,
`src/oil_pump-func.c`), but gated by synced rules instead of a local `spawn.ini` setting.
Turn it on in `[General]` of the rules or of a map (all defaults are off/classic):

```ini
[General]
OilPumps=yes
OilPumpIncome=50
OilPumpInterval=75
OilPumpCaptureBonus=1000
```

With `OilPumps=yes`:

- Every living, active, non-limbo Oil Pump (`STRUCT_PUMP`) owned by a living, non-neutral,
  non-JP house pays its owner `OilPumpIncome` credits every `OilPumpInterval` frames. The
  defaults match the patch: $50 per pump every 75 frames (5 seconds at 15 fps).
- Capturing a fresh pump (not previously captured) pays `OilPumpCaptureBonus` ($1000) once.
- An engineer can capture an Oil Pump of a passive house (Neutral/JP) at any strength and
  sees the capture cursor, as in the patch.

The settings are `RulesClass::ExtrasPorts` (nested struct `ExtrasOptions`), read in
`RulesClass::General` from `[General]` before its early return, with the current value as
the fallback so layered map rules keep the rules-file values they do not override.
`RulesClass::Reset` restores them through `*this = _default_rules`. `RulesClass` is not
raw-serialized, and no `BuildingClass`/`HouseClass`/`BuildingTypeClass` members were added,
so the saved-game layout and `SAVEGAME_VERSION` (which uses those `sizeof` values) are
untouched. Values are clamped to 0..100000 (interval 0 disables the timer).

Limitation: `EnableOilPumps` in `spawn.ini` is not read; use the rules setting above so all
players agree.

### P027 Autosave

Local option in `redalert.ini`:

```ini
[Options]
AutoSave=no
AutoSaveInterval=30
AutoSaveMemory=no
```

When `AutoSave=yes`, a single-player mission is saved every `AutoSaveInterval` seconds
(clamped 1..3600), counted as `interval * 15` game frames on the shared `Frame` counter.
It only runs when `Session.Type == GAME_NORMAL`, not in playback or attract mode
(`!Session.Play && !Session.Attract`), not driven by `spawn.ini` (`!Spawner.IsActive`) and
with a live player (`PlayerPtr != NULL`, `GameActive`). The save itself runs in the outer
special-dialog path like Quick Save (`SDLG_AUTO_SAVE` / `Auto_Save()` in
`redalert/conquer.cpp`), outside the main loop. Save files are named `SAVEGAME.%03d` and
are written by the unchanged `Save_Game()` path, so the save layout is the same as any
other save.

The autosave uses slots 998 down to 900; Quick Save uses 999 and the save dialogs hand out
slots from 0. It checks the file in `Paths.User_Path()` (the folder `Save_Game` writes to
through `CDFileClass`), not the working directory. A slot is usable only if that file does
not exist (a failed open counts as free only for `ENOENT`; any other open or read error
counts as occupied) or if it starts with the autosave's own description
`"Autosave (auto)\r\n"`. That marker contains parentheses, which the save dialog's edit
gadget (letters, digits and spaces only) cannot produce, so a user save is never mistaken
for an autosave and an existing user save is never overwritten, even in slots 900..998.
The first autosave of a mission claims the highest usable slot and later autosaves of the
same mission reuse that slot, re-checking the marker first; if the user has replaced or
changed the file, it is no longer taken as the autosave's and the autosave claims another
usable slot. The claimed slot is forgotten when the mission ends. If no slot is usable,
the autosave is skipped silently. Default is off, so classic behaviour is unchanged.

Opt-in memory-first autosave: local `AutoSaveMemory=yes` (default no) makes only autosaves capture the identical save byte stream in a bounded 16 MiB memory buffer (`classic-autosave-memory.h`, `Classic_MemoryPipe` in `saveload.cpp`) and write it to a temporary file next to the save before atomically replacing the target. If the buffer cannot be allocated or overflows, the save falls back to the normal direct path before touching the target. If the atomic write fails, the temporary file is removed and the existing save is left untouched; no truncation. Manual saves, quick saves, network games, replays and the default `AutoSaveMemory=no` path are unchanged and write the same bytes through `Save_Game`. P058 `.TGD` persistence still binds to the final on-disk save bytes and runs unchanged after the atomic replace. No save layout, replay or network change. No speedup is claimed without before/after profiling.

### P031 Right-button drag scrolling

Local option in `redalert.ini`:

```ini
[Options]
RightDragScroll=no
```

When `RightDragScroll=yes`, holding the right mouse button on the battlefield and dragging
scrolls the map with the pointer: dragging right scrolls the view left, dragging down
scrolls it up, following how far the pointer moved since the last frame (3-pixel dead zone
from the press point) and converted to leptons so it works at every zoom level. A right
click without a drag still cancels the current action or clears the selection, exactly as
before. The gadget flags of `TacticalClass` are unchanged; `TacticalClass::Action` only
records the press point on `RIGHTPRESS`, and `DisplayClass::AI` does the per-frame scrolling
while `Keyboard->Down(KN_RMOUSE)` and the cancel on release. All drag state is file-static
in `redalert/display.cpp` (no new `DisplayClass` data members, vtable unchanged) and is
reset in `DisplayClass::Init_Theater` when a scenario starts.

The Yuri's Revenge `ScrollMethod` port from `ec03d4a` is another opt-in local option,
default `-1` (off) to keep classic right click unchanged. With `ScrollMethod=0`, a right
drag coasts the view away from the press point while held; `1` and `2` drag the view with
or against the pointer. `ScrollRate` scales all methods. Methods 0..2 replace right-click
cancel with remember-on-press/cancel-on-plain-click and bypass `RightDragScroll` and
`RightDragCoast` so the two coasting paths never conflict. `DisplayClass::Scroll_Map` only
uses `DesiredTacticalCoord` instead of `TacticalCoord` when `ScrollMethod` is 0..2; with
the default off it runs the classic path unchanged.

Coasting is a second local option, off by default, in the same section:

```ini
[Options]
RightDragCoast=yes
```

With `RightDragScroll=yes` and `RightDragCoast=yes`, releasing a drag that moved keeps the
map moving with the last per-frame drag step, slowed to 3/4 each frame until it drops below
half a view pixel per frame. Coasting stops when the speed reaches zero, when `Scroll_Map`
reports the map edge, when the right button is pressed again (a new drag or click), and when
the left button is held. The speed is in view pixels, so the stop rule is the same at every
zoom level. Coast state lives in the same file-static variables and is cleared by
`Right_Drag_Reset`.

Limitation (partial): the `ScrollMethod` 1/2 modes of Yuri's Revenge reference `ec03d4a`
are not ported. Checked 2027-01-01: that commit is absent from all refs of the local
`ra-patches` repository and it contains no `ScrollMethod` code, so no reference semantics
were available and none were invented. No `Set_Video_Mouse`/pointer-warping changes were made.

### P050 Long settings lines

`INIClass::MAX_LINE_LENGTH` (`common/ini.h`) went from 256 to 1024. `INIClass::Load` reads
into a buffer of that size through `Read_Line`, which already respects the buffer length,
so lines up to 1,023 characters are read and stored in full. Callers that pass their own
smaller buffers to `Get_String` still truncate safely at their own buffer size. This is in
`common/`, so the Tiberian Dawn build (not built here) also sees 1024.

### P079 `Custom1` to `Custom4` theaters

`TheaterType` gained `THEATER_CUSTOM1`..`THEATER_CUSTOM4` after `THEATER_CAVE`, so the enum
values of existing theaters (and saves) are unchanged. `Theaters[]` in `redalert/const.cpp`
has entries `CUSTOM1`..`CUSTOM4` with mix roots `CUSTOM1`..`CUSTOM4` and suffixes
`CU1`..`CU4`; a map selects them with `[Map] Theater=Custom1` (the existing lookup is
case-insensitive). The four extra-theater names of `src/extra_theaters.asm` (WINTER, DESERT,
JUNGLE, BARREN, CAVE) were already in the tree.

## Changed files

- `redalert/rules.h`, `redalert/rules.cpp` — `RulesClass::ExtrasOptions ExtrasPorts`, read in `General`.
- `redalert/building.cpp` — building income payout, capture startup bonus, Oil Pump capture (reads `Rule.ExtrasPorts.Buildings[]`; `type.h`/`bdata.cpp` untouched).
- `redalert/infantry.cpp` — engineer capture cursor and at-any-strength capture of passive Oil Pumps when `OilPumps=yes`.
- `redalert/options.h`, `redalert/options.cpp` — `RightDragScroll`, `AutoSave`, `AutoSaveInterval`, `AutoSaveMemory` in `redalert.ini` (`OptionsClass` is local settings only, never saved in a save game).
- `redalert/display.cpp` — right-drag scrolling with file-static state (`display.h` untouched).
- `redalert/defines.h`, `redalert/conquer.cpp` — `SDLG_AUTO_SAVE`, autosave slots 900..998, `Auto_Save()`, `Auto_Save_Reset()`.
- `redalert/defines.h`, `redalert/const.cpp` — `Custom1`..`Custom4` theaters.
- `common/ini.h` — `MAX_LINE_LENGTH` 1024.
- `docs/ports-extras.md` — this file.

## Checks and manual verification

Focused source checks run here: `git diff --check` (clean), brace/paren balance of every
changed file compared with `HEAD` (unchanged), dependency inspection of the new symbols
(`Rule`, `Options`, `HouseClass::Class`, `Refund_Money`, `IsDefeated`, `Pixel_To_Lepton`,
`Read_Line` length handling, `THEATER_COUNT` users). No compile or run in this worktree.

Manual tests for the integrated build (`vanillara -MINIMIZED -NOAUDIO -NOINTRO -LOCALHOST`):

1. Default compatibility: start a skirmish with stock rules; no building pays credits, Oil
   Pumps do nothing and cannot be engineer-captured by a neutral ally, right-click cancel
   and selection clearing work as before, right-drag does nothing, saves load as before.
2. P035: add `ProvidesCredits=yes`, `ProduceCashAmount=25`, `ProduceCashDelay=100`,
   `ProduceCashStartup=1000` to a building type in rules (or a map's rules); build one, see
   +25 every 100 frames; capture one, see the one-time 1000; start another map without it
   and confirm the payout stops (`Rule.Reset` clears it). Also load an existing save from
   before this change: it must still load (no `sizeof` changes).
3. P019: add `[General] OilPumps=yes` in a map's rules; capture an Oil Pump with an engineer
   at full health for +1000, then +50 every 75 frames per pump; capture again, no second bonus.
4. P027: set `AutoSave=yes` in `redalert.ini`, play a campaign mission for 30 s; check that
   an autosave `SAVEGAME.998` appears in `Paths.User_Path()` (and not in the game's working
   directory), that a save in slot 1 and the quick save (999) are untouched, and that the
   next autosave rewrites 998 instead of using another slot. Put a normal user save named
   `SAVEGAME.998` there first and check it is kept and the autosave uses 997 instead; while
   the mission runs, replace the autosave file with a user save and check the next autosave
   leaves it alone and claims another slot. Turn `AutoSave` off (the default) and check no
   autosave file appears, including in a spawn.ini game and in replay/attract playback.
5. P031: set `RightDragScroll=yes`; hold right button and drag on the battlefield (map
   scrolls with the pointer at any zoom); a plain right click still cancels/clears. With the
   option off (default), right click cancels/clears on press exactly as before.
6. P050: put a 1,000-character value (e.g. a long `PlayerName`/message string) in an INI
   read by `INIClass` (e.g. `redalert.ini` options or a map's `[Basic] Name=`); confirm it
   is read in full (e.g. score screen/message text is not cut at 256 characters).
7. P079: set `[Map] Theater=Custom1` (..`Custom4`) in a map with the matching
   `CUSTOM1.MIX`/art; the map loads; existing maps using the old theater names still load.
