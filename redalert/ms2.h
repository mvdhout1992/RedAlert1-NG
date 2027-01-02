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
**  Scripted save/reload switches (gate R3): --MS2-SAVE=<file> writes a save
**  at --MS2-SAVE-AT=<tick> (or at the end of the run), --MS2-LOAD=<file> loads
**  that save before the scripted loop starts. MS2RunExitCode carries a
**  non-zero exit status back to the scripted loop (map digest mismatch,
**  rejected MS2 save, failed load).
*/
extern char const* MS2SavePath;
extern int MS2SaveAtTick;
extern char const* MS2LoadPath;
extern int MS2RunExitCode;

/*
**  MS2 save chunk (gate R3). The chunk is written after Scen only when the
**  scenario has an active MS2 script; legacy saves have no chunk and keep the
**  legacy layout. The map digest covers the whole map INI file bytes,
**  including [MS2].
*/
#define MS2_SAVE_MAGIC "MS2SAVE1"
#define MS2_SAVE_MAGIC_SIZE 8
#define MS2_SAVE_CHUNK_VERSION 1
#define MS2_CATALOGUE_VERSION 1

class Pipe;
class Straw;

int MS2_Compute_Map_Digest(char const* path, unsigned char digest[20]);
bool MS2_Resolve_Map_Path(char const* name, char* out, int outSize);
void MS2_Digest_Hex(unsigned char const digest[20], char out[41]);
bool MS2_Active(void);
bool MS2_Chunk_Loaded(void);
int MS2_Tick_Count(void);
unsigned long long MS2_Action_Hash(void);
void MS2_Save_Chunk(Pipe& pipe);
bool MS2_Load_Chunk(Straw& straw);
void MS2_Load_Chunk_Apply(void);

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
