# World ports (unit lifecycle, economy, terrain)

Classic Red Alert 1 bug fixes ported to the world logic. Every gameplay change is off by
default and is enabled per map or per `rules.ini` in the `[General]` section. Settings live
in `Rule.WorldPorts` (nested `RulesClass::WorldOptions` in `redalert/rules.h`), are read in
`RulesClass::General` before its early return with the current value as fallback (so a map
overrides the base rules), and are restored by `RulesClass::Reset` through the saved default
rules. `RulesClass` is not raw-serialized, so no class sizes used by saves, replays or the
network change. `FootClass::Eject_Cargo` is a new method only; no data members were added to
saved classes.

| ID | Setting in `[General]` | Where | Status |
| --- | --- | --- | --- |
| P040 | `FixTemplateTile255=yes` | `redalert/cell.cpp` (land type, template info, draw), `redalert/radar.cpp` | Done, gated. Tile 255 (`ARRO0003`) is treated as a real template. |
| P041 | always on | `redalert/infantry.cpp` (`InfantryClass::Movement_AI`), `redalert/unit.cpp` (`UnitClass::AI`) | Done. Applied the exact upstream fix: an `IsActive` guard before the guard-mode scatter-off-building test in both places, so an inactive object is no longer inspected (fixing the `IsActive != NULL` assert). Crash fix, not gated. |
| P061 | always on | `redalert/display.cpp` (`Get_Occupy_Dimensions`) | Done. `if (!list)` was inverted and dereferenced a null list; now `if (list)`. Height used `min(1, ...)`; now `max(1, ...)`. Crash fix, not gated. |
| P075 | `FixCountryBonusesInMissions=yes` | `redalert/house.cpp` (`Assign_Handicap`), `redalert/techno.cpp` (`Time_To_Build`) | Done, gated. In missions the house types' country biases (Firepower, Groundspeed, Airspeed, Armor, ROF, Cost, BuildTime) are applied, and build time uses the multiplayer path (including the Turkey build-speed bonus and unit build penalty). Superweapon availability was not changed. |
| P077 | `FixShortGameAnyDeployable=yes` | `redalert/house.cpp` (`Check_Pertinent_Structures`) | Done, gated. Short game keeps a house alive if it has an MCV, Mine Layer, or (Aftermath) Chrono Tank or MAD Tank, instead of only the MCV. |
| P095 | `FixSellTransportCargo=yes` | `redalert/foot.cpp` (`FootClass::Sell_Back`, `Eject_Cargo`) | Done, gated. Selling a transport detaches and unlimbos each passenger on the first free adjacent cell (`Can_Enter_Cell == MOVE_OK`, `ScenarioInit++`, move order). If no cell is free the passenger is re-attached and is deleted with the vehicle. |
| P096 | `BurningTreeDamage=yes` | `redalert/terrain.cpp` (`TerrainClass::Take_Damage`) | Done, gated. A burning tree can also be damaged by non-fire weapons (classic only allows `WARHEAD_FIRE` on burning terrain); default keeps classic behaviour. |
| P097 | `FixCampaignOreCarryover=yes` | `redalert/scenario.cpp` (start of next campaign mission) | Done, gated. `Scen.CarryOverMoney` uses `PlayerPtr->Available_Money()` (cash plus stored ore) instead of only `Credits`. |
| P098 | `UseFreeHelipad=yes` | `redalert/building.cpp` (`BuildingClass::Exit_Object`, `RTTI_AIRCRAFT`) | Done, gated. When a new helicopter is produced by a helipad that is already in radio contact (occupied), the game first looks in the `Buildings` list for another free own `STRUCT_HELIPAD` that accepts `RADIO_CAN_LOAD` for this non-fixed-wing aircraft. If one is found, the aircraft is unlimboed at that pad's `Docking_Coord()` with the same `RADIO_HELLO`/`RADIO_TETHER` handshake as the free-pad path; if none exists or the unlimbo fails, it uses the classic map-edge fly-in. Fixed-wing aircraft are unchanged, and no random calls are added or reordered. |
| P114 | `FixLandedHeliCargoEject=yes` | `redalert/aircraft.cpp` (`AircraftClass::Take_Damage`) | Done, gated. A destroyed transport helicopter that is landed (`Height == 0`) ejects its passengers with `Eject_Cargo()` before `Kill_Cargo`; passengers that find no free cell still die with the aircraft. Flying aircraft are unchanged. |
| P115 | `FixScatterFirstCell=yes` | `redalert/drive.cpp` (`DriveClass::Scatter`) | Done, gated. Stops at the first free adjacent cell. |
| P116 | `InstantBurningTreeRemoval=yes` | `redalert/terrain.cpp` (`TerrainClass::Take_Damage`) | Done, gated. A burning tree destroyed by damage is deleted immediately when safe (`!IsCrumbling && !IsInLimbo`) instead of waiting for the fire to go out and start crumbling. |
| P117 | `FixRevealAllInCell=yes` | `redalert/display.cpp` (`DisplayClass::Reveal`) | Done, gated. Walks the cell occupier list and reveals every techno object, not only `Cell_Techno()`. |
| P118 | `FixRepairResume=yes` | `redalert/building.cpp` (`BuildingClass::Repair_AI`) | Done, gated. With the message option off, a repair that cannot be paid stays `IsRepairing` and retries next interval; with the message option on, it stops (one message) and `IsToRepair` lets the normal repair AI restart it when money is available. |
| P119 | `FixRepairNoMoneyMessage=yes` | `redalert/building.cpp` (`BuildingClass::Repair_AI`) | Done, gated. Plays `VOX_NO_CASH` for the player house when a payment fails, then stops that repair cycle so the sound is not repeated every interval. |
| P122 | `FixSoldCountsAsDestroyed=yes` | `redalert/foot.cpp` (`FootClass::Sell_Back`) | Done, gated. Calls `Record_The_Kill(NULL)` before deleting a sold unit so mission triggers see the kill. |

## Notes

- Defaults are all off; vanilla behaviour is unchanged when no setting is present.
- No new `.cpp` files; `WorldOptions` fields are only in `RulesClass`, which is not serialized.
- `Eject_Cargo` checks map bounds with `Map.In_Radar`, unlimbos at the validated `newcell`, tries
  the next exit when `Unlimbo` fails, skips stale or destroyed passengers, and matches
  `UnitClass::Mission_Unload` otherwise.

## Manual verification

1. `FixTemplateTile255`: place `ARRO0003` on an interior map; it renders and has interior land
   type with the setting on, and is skipped as in vanilla with it off.
2. `Get_Occupy_Dimensions`: entering a build placement with no cursor object no longer crashes;
   the build cursor width/height is non-zero.
3. `FixCountryBonusesInMissions`: in a solo Soviet mission, country bias values from the
   `[England]`/`[France]`/... rules sections apply; Turkey builds 10% faster.
4. `FixShortGameAnyDeployable`: in a short game, a player left with only a Mine Layer or
   Chrono Tank is not defeated; a player with only tanks is.
5. `FixSellTransportCargo`: sell a loaded APC; with the setting on the passengers appear on
   free adjacent cells, with it off they disappear with the APC. Surround the APC and the
   blocked passengers are deleted with it.
6. `BurningTreeDamage`: hit a burning tree with a machine gun; it can be damaged by the
   non-fire weapon when enabled, and only by fire weapons with it off.
6a. `InstantBurningTreeRemoval`: destroy a burning tree with fire; with the setting on it is
   removed at once, with it off it lingers until the fire is out.
7. `FixScatterFirstCell`: scatter a unit; with the setting on it moves to the first free
   adjacent cell, otherwise to the last checked one.
8. `FixRevealAllInCell`: reveal a cell containing several infantry; all are discovered.
9. `FixRepairResume` / `FixRepairNoMoneyMessage`: start a repair with no money; the repair
   resumes after credits return, and `VOX_NO_CASH` is heard once per failed repair cycle.
10. `FixSoldCountsAsDestroyed`: sell a unit watched by a "destroyed by" trigger; the trigger
    fires with the setting on.
11. `FixCampaignOreCarryover`: finish a campaign mission with ore stored; the next mission's
    carryover money equals `Available_Money()` with the setting on and `Credits` with it off.
12. `FixLandedHeliCargoEject`: destroy a landed transport helicopter carrying infantry; with
    the setting on the passengers appear on free adjacent cells, otherwise they die.
13. `UseFreeHelipad`: with two owned helipads, land one helicopter on the first and let the
    computer or player build another; with the setting on the new helicopter appears on the
    free pad with the normal docking handshake, with it off it flies in from the map edge.
    With no free own helipad, the classic fly-in still happens.
