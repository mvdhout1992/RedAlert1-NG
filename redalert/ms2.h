/*******************************************************************************
 *                                                                             *
 *  MS2.H - Mission Script 2 static map compiler and validator (gate M2) and   *
 *          core runtime (gate R1).                                            *
 *                                                                             *
 *  This module implements the static half of design/map-scripting.md: it      *
 *  parses the [MS2] sections of a map, resolves names in the section 2.8 pass  *
 *  order, enforces the section 2.10 caps and reports the section 2.11 errors   *
 *  and warnings as structured diagnostics. It changes no simulation state.     *
 *                                                                             *
 ******************************************************************************/

#ifndef MS2_H
#define MS2_H

#include "defines.h"

class ObjectClass;

/*
**  Set by the --validate-map <map.ini> developer switch. When it is not null,
**  startup validates the map statically and exits without starting a match.
*/
extern char const* MS2ValidateMapPath;

/*
**  Debug switches for scripted runs: --ms2-trace=<file> writes one trace line
**  per fired rule, action and skip. --ms2-run=<ticks> runs exactly that many
**  real simulation ticks after the scenario starts and exits.
*/
extern char const* MS2TracePath;
extern int MS2RunTicks;
extern bool MS2LoadFailed;

/*
**  Statically validate the map file at path. Prints one diagnostic per line:
**      <path>: error|warning: <Section>/<Key>: <reason>
**  and a final summary line. Returns 0 when the map is clean or has warnings
**  only, and 1 when it has errors or cannot be read.
*/
int MS2_Validate_Map_File(char const* path);

/*
**  Runtime integration (gate R1). MS2_Scenario_Reset clears all MS2 runtime
**  state; MS2_Scenario_Load compiles and binds the map after all map objects
**  have been loaded. It returns 0 for a legacy map or a clean MS2 map, and 1
**  for a failed MS2 compile. MS2_Tick is the single MS2 phase called from
**  LogicClass::AI. The notification hooks only append immutable notifications.
*/
void MS2_Scenario_Reset(void);
int MS2_Scenario_Load(char const* mapPath);
void MS2_Tick(void);
int MS2_Result_State(void); /*  0 none, 1 win, 2 lose after an MS2 Win/Lose action */
void MS2_Finish_Scripted_Run(int exitCode);
void MS2_Notify_ObjectDestroyed(ObjectClass* object, HousesType by);
void MS2_Notify_ObjectCaptured(ObjectClass* object, HousesType newOwner);
void MS2_Notify_ObjectMoved(ObjectClass* object, CELL cell);

#endif // MS2_H
