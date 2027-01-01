# Visual, sidebar and sound ports

This worktree contains the port-visual worker's changes only. No configure, build or game run was
performed here; the orchestrator builds and tests centrally.

## Local display options (`redalert.ini`, `[Options]`)

All options default to off, so classic UI, sound timing and radar timing are unchanged unless the
user enables them. `ExtendedDisplay=true` enables every optional local item below; each individual
setting can also be enabled on its own.

| Setting | Effect |
| --- | --- |
| `ExtendedDisplay` | Master switch for the optional local items below. |
| `ShowHealthBarOnHover` | P032: health bar and cargo/transport pips for the visible, non-cloaked object under the mouse. |
| `ShowHealthAndAmmoNumbers` | P083: health (and ammo, where applicable) numbers beside health bars. |
| `ShowTargetingLines` | P082: green move / red target lines for selected owned foot objects. |
| `ScalePowerBar` | P046: linear power bar scale up to 4000 power instead of the saturating classic curve. |
| `ShowPowerMarks` | P047: allied and spied-house output marks on the power bar. |
| `NoIconForMissingCameo` | P048: uses `NOICON.SHP` when a sidebar cameo is missing. |
| `FullSidebarCheck` | P034: removes a sidebar icon when any prerequisite is lost, not just the factory. |
| `SoundDistanceFromCenter` | P091: sound distance fades from the view centre instead of its top-left corner. |
| `SingleCrushSound` | P092: one squish sound per overrun cell instead of one per crushed infantry. |
| `RadarFixes` | P093/P094: frame/30 Hz radar animation, complete shutdown animation, and radar activation/shutdown fixes. |

## Rules options (`[General]` and type sections)

Synced map/rules-only options live in the new `RulesClass::VisualOptions VisualPorts` nested
member. They default to off, are read in `RulesClass::General` / `RulesClass::Objects`, and are
restored by `RulesClass::Reset` through the normal `_default_rules` copy and reload. No type class
or save/network class size is changed.

* `[General] SortCameoOrders=`: P033. Sorts each strip's buildables by per-type `CameoOrder`
  values; types without a nonzero `CameoOrder` fall back to type/ID order.
* Per-type `CameoOrder=` (for example `[MTNK] CameoOrder=1`): P033. Stored in
  `VisualPorts.CameoOrder[slot][type id]`; nonzero values are ordered ascending.
* `[General] AlternativeRifleSound=`: P085. Uses `VOC_GUN_5` for weapons whose `Report` is
  `VOC_GUN_RIFLE`.
* `[General] UseGrenadeThrowingSound=`: P085. Uses `VOC_GRENADE_TOSS` for `WEAPON_GRENADE`.
* `[General] FixTeslaBolt=`: P043. Draws one Tesla bolt for one frame instead of the repeated
  multi-frame/multi-bolt redraw: `Fire_It` keeps the zap alive for one draw (`ElectricZapDelay = 1`
  rather than zero, which the AI cleared before drawing) and `Electric_Zap` runs one `shots` pass
  instead of three. This is a rules option because `Electric_Zap` consumes `Sim_Random_Pick`; it is
  off by default so the original 3-frame/3-shot draw and default random consumption are untouched
  and it stays synced between players when enabled. The `REMASTER_BUILD` code paths are not altered.

## Status by ID

* **P032 (L241) Health bar on hover** - Implemented behind local display option. Hover state is
  tracked in `DisplayClass::Mouse_Left_Up`; `TechnoClass::Draw_It` shows health and pips only for
  objects that are discovered by the player and not cloaked to the player. Limitation: only while
  the mouse is over the tactical map with the left button not held.
* **P033 (L242) Sidebar icon order** - Implemented behind rules `SortCameoOrders` (default off)
  using per-type `CameoOrder` values read from type sections in the INI. Limitation: values are
  read from loaded type sections; zero/unset types use type/ID fallback.
* **P034 (L243) Full sidebar check** - Implemented behind local `FullSidebarCheck` (also enabled
  by `ExtendedDisplay`). Recalc checks `HouseClass::Can_Build` prerequisites through the building
  that can produce the type. Limitation: classic behaviour remains when the option is off.
* **P043 (L252) Tesla bolt** - Implemented behind rules `[General] FixTeslaBolt` (default off).
  When off, the original 3-frame/3-shot draw and random calls remain unchanged. When on, exactly
  one bolt is drawn for one frame; `REMASTER_BUILD` paths are unchanged.
* **P046 (L266) `ScalePowerBar`** - Implemented behind local display option; linear 0..4000
  power scale instead of the saturating classic curve.
* **P047 (L267) Power marks** - Implemented behind local display option; horizontal marks show
  allied output and output of houses whose power plant is spied by the player.
* **P048 (L268) Missing icon** - Implemented behind local display option; falls back to
  `NOICON.SHP` (and then blank strip art if the asset is unavailable).
* **P082 (L309) Targeting lines** - Implemented behind local display option; draws a line from
  selected owned foot objects to `NavCom`, red when a target (`TarCom`) is legal, green otherwise.
  Limitation: drawn in screen/tactical coordinates without clipping at the view edge.
* **P083 (L310) Health and ammo as numbers** - Implemented behind local display option; prints
  strength (and ammo where applicable) beside the health bar.
* **P085 (L312) `AlternativeRifleSound`, `UseGrenadeThrowingSound`** - Implemented as rules
  `[General]` booleans (default false), applied when a weapon fires.
* **P091 (L343) Sound fades with distance from view centre** - Gated behind local
  `SoundDistanceFromCenter` (or `ExtendedDisplay`); when off, distance is still measured from
  `Map.TacticalCoord` exactly as before.
* **P092 (L344) One crush sound for several infantry** - Gated behind local `SingleCrushSound`
  (or `ExtendedDisplay`); when off, one squish sound is still played per crushed infantry in the
  original order.
* **P093 (L345) Radar animation follows game speed** - Ported from radar-fixes `196b15f`, gated
  behind local `RadarFixes`/`ExtendedDisplay`; off keeps the original per-update animation.
* **P094 (L346) Radar shutdown animation** - Ported from radar-fixes `196b15f`, gated behind
  local `RadarFixes`/`ExtendedDisplay`; when off, the original `Radar_Activate(4)` path, house
  shutdown trigger and jamming check are preserved. `Art_House` was already present in this tree.

## Verification / source checks

Run from the repository root with python available:

```sh
git diff --check
python - <<'PY'
from pathlib import Path
checks = {
    'common/settings.cpp': ['ExtendedDisplay', 'ShowHealthBarOnHover', 'FullSidebarCheck',
                            'SoundDistanceFromCenter', 'SingleCrushSound', 'RadarFixes'],
    'redalert/rules.h': ['struct VisualOptions', 'VisualOptions VisualPorts', 'FixTeslaBolt',
                         'CameoOrder', 'Get_CameoOrder', 'Set_CameoOrder'],
    'redalert/rules.cpp': ['SortCameoOrders', 'AlternativeRifleSound', 'UseGrenadeThrowingSound',
                           'FixTeslaBolt', 'CameoOrder'],
    'redalert/techno.cpp': ['HoveredObject', 'Is_Discovered_By_Player', 'FixTeslaBolt'],
    'redalert/display.cpp': ['HoveredObject', 'ShowTargetingLines'],
    'redalert/power.cpp': ['ScalePowerBar', 'ShowPowerMarks'],
    'redalert/audio.cpp': ['SoundDistanceFromCenter'],
    'redalert/unit.cpp': ['SingleCrushSound'],
    'redalert/radar.cpp': ['RadarAnimTimer', 'RadarFixes', 'Get_Jammed(PlayerPtr)'],
}
for f, needles in checks.items():
    text = Path(f).read_text(encoding='utf-8')
    for n in needles:
        assert n in text, (f, n)
print('source checks ok')
PY
```

Manual verification to run in the integrated debug build (not run here):

1. Default config: confirm every new option is off and the sidebar, sound timing, radar animation
   and radar shutdown path behave exactly as before.
2. Enable each local option (or `ExtendedDisplay=true`) and verify hover health/pips on visible and
   cloaked objects, prerequisite loss, targeting lines, power marks/scaling, missing cameo art,
   single crush sound, view-centre sound fade, and radar animation/shutdown.
3. Add `[General] SortCameoOrders=true` plus per-type `CameoOrder` values, sound options, or
   `FixTeslaBolt=true` to a test rules file/map; verify both players agree and `RulesClass::Reset`
   restores defaults after loading another map.
