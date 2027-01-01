# Controls ports (RedAlert1-NG)

This worktree ports the classic controls improvements P029, P049, P081, P087-P090,
P100-P107. Default gameplay, input and simulation are unchanged.

## Configuration

- Local input extensions are enabled with `[Options] ExtendedControls=yes` in
  `redalert.ini`. The default is `no`.
- New hotkeys are unbound by default in `[SDLHotkeys]`: `KeyPlaceBuilding` and
  `KeyRepeatBuilding`. They only do anything when `ExtendedControls=yes`.
- Synced gameplay options are read from `[General]` of `rules.ini` or the map, all
  default `no`: `ControlsSellWallsWithoutBuildings`, `ControlsDeployMultiple`,
  `ControlsShiftClickTransportSelect`, `ControlsCtrlForceOwnTransports`,
  `ControlsHarvesterAreaGuard`. They live in `RulesClass::ControlsPorts` and are reset
  by `RulesClass::Reset`.

## Status by ID

| ID | Status | Implementation |
| --- | --- | --- |
| P029 | Done | `KeyPlaceBuilding` hotkey starts placement of the completed building in the building factory (`Hotkey_Place_Building`). Blocked for spectators/replay viewers by `HotkeyTable`. |
| P049 | Done | Home/Base also finds mod construction yards (`Class->ToBuild == RTTI_BUILDINGTYPE`) and actual deployable unit types (MCV, Mine Layer, Chrono Tank, MAD Tank) instead of `Deploy_Action() == ACTION_SELF`. Local, `ExtendedControls`. |
| P081 | Done | Up at the first list line wraps to the last in `ListClass` and `TListClass` when `ExtendedControls`. |
| P087 | Done | `KeyRepeatBuilding` repeats the last building whose sidebar production was started (`Hotkey_Repeat_Building`), only while that building is still in the sidebar. `LastBuildingID` is cleared on scenario clear/load/start. Blocked for spectators/replay viewers by `HotkeyTable`. |
| P088 | Done | Mouse wheel over a sidebar strip scrolls only that column (`SidebarClass::Column_At_Mouse`). |
| P089 | Done | Repair/Sell controls and hotkeys cancel pending building placement before toggling their mode. |
| P090 | Done | `ControlsSellWallsWithoutBuildings`: Sell mode is available with owned walls and no buildings, and is not auto-cancelled when buildings are gone. |
| P100 | Done | `ControlsDeployMultiple`: clicking a selected deployable unit deploys all selected deployables; Alt forces a move instead. |
| P101 | Done | `ControlsShiftClickTransportSelect`: Shift+click on an own transport adds it to the selection instead of forcing an enter order. |
| P102 | Done | `ControlsCtrlForceOwnTransports`: Ctrl/Ctrl+Alt keeps force attack/guard-area action on own transports and docks instead of overriding it with enter. |
| P103 | Done | Shift+drag adds units to the selection instead of replacing it (`ExtendedControls`). |
| P104 | Done | `ControlsHarvesterAreaGuard`: area-guard key and Ctrl+Alt clicks accept harvesters, which then use their harvest logic. |
| P105 | Done | While placing a building, clicking a selectable unit selects it instead of placing; placement stays active (`ExtendedControls`). |
| P106 | Done | Repair, Sell and superweapon targeting cancel each other (`ExtendedControls`). |
| P107 | Done | Home, End, Page Up and Page Down navigate lists (`ListClass` and `TListClass`, `ExtendedControls`). |

## Manual verification

1. Leave `[Options] ExtendedControls` unset or `no` and all `Controls*` rules unset:
   check placement, Home, list keys, wheel, repair/sell, deploy, transports, area
   guard and mode switching behave as vanilla.
2. Set `ExtendedControls=yes`, bind `KeyPlaceBuilding` and `KeyRepeatBuilding` in
   `[SDLHotkeys]`, start a skirmish:
   - finish a building, press the placement key to enter placement;
   - start two buildings, press the repeat key to start the last one again;
   - open a long list (e.g. keyboard/game options) and test Up wrap, Home, End, PgUp,
     PgDn;
   - scroll the wheel over each sidebar column separately;
   - click Repair/Sell while placing a building; verify placement cancels;
   - Shift+drag a second group of units; select a unit while placing a building;
   - activate Repair then Sell then a superweapon; verify previous modes turn off.
3. Put the `Controls*` keys in a skirmish map `[Basic]`/rules `[General]` (map rules
   are synced to all players) and test:
   - sell mode with only walls and no buildings;
   - select several deployable units, click one to deploy them all, then Alt+click to
     move them instead;
   - Shift+click a transport with infantry selected adds the transport to selection;
   - Ctrl/Ctrl+Alt click on own transport/dock gives force attack/guard instead of enter;
   - Ctrl+Alt area guard on harvesters.

## Limitations / untested

- No configure/build/run was performed in this worktree by instruction; changes were
  checked by source review and `git diff --check` only. Central build and manual tests
  above are required.
- P100 deploy-all targets deployable units that implement the existing `ACTION_SELF`
  path; mixed selections only deploy the members whose `Deploy_Action()` returns
  `ACTION_SELF`.
- P029/P087 only track buildings started from the sidebar since the last scenario
  clear/load/start; repeat is ignored when the building type is no longer in the sidebar.
- Local options `[Options] ExtendedControls` and the new hotkeys default off (`no` /
  `KN_NONE`); all `Controls*` rules default `no`.
