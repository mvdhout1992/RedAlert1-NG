//
// Copyright 2020 Electronic Arts Inc.
//
// TiberianDawn.DLL and RedAlert.dll and corresponding source code is free
// software: you can redistribute it and/or modify it under the terms of
// the GNU General Public License as published by the Free Software Foundation,
// either version 3 of the License, or (at your option) any later version.

// TiberianDawn.DLL and RedAlert.dll and corresponding source code is distributed
// in the hope that it will be useful, but with permitted additional restrictions
// under Section 7 of the GPL. See the GNU General Public License in LICENSE.TXT
// distributed with this program. You should have received a copy of the
// GNU General Public License along with permitted additional restrictions
// with this program. If not, see https://github.com/electronicarts/CnC_Remastered_Collection

/* $Header: /CounterStrike/CONQUER.CPP 6     3/13/97 2:05p Steve_tall $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : CONQUER.CPP                                                  *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : April 3, 1991                                                *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   CC_Draw_Shape -- Custom draw shape handler.                                               *
 *   Call_Back -- Main game maintenance callback routine.                                      *
 *   Color_Cycle -- Handle the general palette color cycling.                                  *
 *   Crate_From_Name -- Given a crate name convert it to a crate type.                         *
 *   Disk_Space_Available -- returns bytes of free disk space                                  *
 *   Fading_Table_Name -- Builds a theater specific fading table name.                         *
 *   Fetch_Techno_Type -- Convert type and ID into TechnoTypeClass pointer.                    *
 *   Force_CD_Available -- Ensures that specified CD is available.                             *
 *   Get_Radar_Icon -- Builds and alloc a radar icon from a shape file                         *
 *   Handle_Team -- Processes team selection command.                                          *
 *   Handle_View -- Either records or restores the tactical view.                              *
 *   KN_To_Facing -- Converts a keyboard input number into a facing value.                     *
 *   Keyboard_Process -- Processes the tactical map input codes.                               *
 *   Language_Name -- Build filename for current language.                                     *
 *   List_Copy -- Makes a copy of a cell offset list.                                          *
 *   Main_Game -- Main game startup routine.                                                   *
 *   Main_Loop -- This is the main game loop (as a single loop).                               *
 *   Message_Input -- allows inter-player message input processing                             *
 *   MixFileHandler -- Handles VQ file access.                                                 *
 *   Name_From_Source -- retrieves the name for the given SourceType                           *
 *   Owner_From_Name -- Convert an owner name into a bitfield.                                 *
 *   Play_Movie -- Plays a VQ movie.                                                           *
 *   Shake_The_Screen -- Dispatcher that shakes the screen.                                    *
 *   Shape_Dimensions -- Determine the minimum rectangle for the shape.                        *
 *   Source_From_Name -- Converts ASCII name into SourceType.                                  *
 *   Sync_Delay -- Forces the game into a 15 FPS rate.                                         *
 *   Theater_From_Name -- Converts ASCII name into a theater number.                           *
 *   Unselect_All -- Causes all selected objects to become unselected.                         *
 *   VQ_Call_Back -- Maintenance callback used for VQ movies.                                  *
 *   Game_Registry_Key -- Returns pointer to string containing the registry subkey for the game.
 *   Is_Demo -- Function to determine if we are running with demo files.
 *   Is_Counterstrike_Installed -- Function to determine the availability of the CS expansion.
 *   Is_Aftermath_Installed -- Function to determine the availability of the AM expansion.
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "function.h"
#include "diaglog.h"
#include "hotkeys.h"
#ifndef REMASTER_BUILD
#include "planning.h"
#endif
#include "replay.h"
#include "replaybar.h"
#include "spawner.h"
#include "msgbox.h"
#include "keyframe.h"
#include "language.h"

#ifdef NETWORKING
#include "wsproto.h"
#endif // NETWORKING
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <chrono>
#include "mssleep.h"

#include "interpal.h"
#include "vortex.h"
#include "common/framelimit.h"
#include "common/paths.h"
#include "common/vqatask.h"
#include "common/vqaloader.h"
#include "common/settings.h"
#include "common/winasm.h"

int RESFACTOR = 2;

/* Dummy function for Interpolate_2X_Scale in `common` database. */
int Get_Resolution_Factor(void)
{
    return RESFACTOR - 1;
}

#define SHAPE_TRANS 0x40

void* Get_Shape_Header_Data(void* ptr);
extern bool Spawn_WChat(bool can_launch);

#ifdef FIXIT_CSII //	checked - ajw 9/28/98
void Enable_Secret_Units(void);
#endif

extern bool Is_Mission_Aftermath(char* file_name);
extern bool Is_Mission_Counterstrike(char* file_name);

#ifdef FIXIT_VERSION_3 //	Stalemate games.
extern void Do_Draw(void);
#endif

#ifdef CHEAT_KEYS
bool bNoMovies = false;
#endif

/****************************************
**	Function prototypes for this module **
*****************************************/
bool Main_Loop(void);
void Keyboard_Process(KeyNumType& input);
static void Message_Input(KeyNumType& input);
static void Quick_Save(void);
static void Auto_Save(void);
static void Auto_Save_Reset(void);
static void Quick_Load(void);
void Color_Cycle(void);

bool UseOldShapeDraw = false;

#ifdef CHEAT_KEYS
void Dump_Heap_Pointers(void);
void Error_In_Heap_Pointers(char* string);
#endif

void Toggle_Formation(void);

extern char* __nheapbeg;

//
// Special module globals for recording and playback
//
char TeamEvent = 0;      // 0 = no event, 1,2,3 = team event type
char TeamNumber = 0;     // which team was selected? (1-9)
char FormationEvent = 0; // 0 = no event, 1 = formation was toggled

/* -----------------10/14/96 7:29PM------------------

 --------------------------------------------------*/

/***********************************************************************************************
 * Main_Game -- Main game startup routine.                                                     *
 *                                                                                             *
 *    This is the first official routine of the game. It handles game initialization and       *
 *    the main game loop control.                                                              *
 *                                                                                             *
 *    Initialization:                                                                          *
 *    - Init_Game handles one-time-only inits                                                  *
 *    - Select_Game is responsible for initializations required for each new game played       *
 *      (these may be different depending on whether a multiplayer game is selected, and       *
 *      other parameters)                                                                      *
 *    - This routine performs any un-inits required, both for each game played, and one-time   *
 *                                                                                             *
 * INPUT:   argc  -- Number of command line arguments (including program name itself).         *
 *                                                                                             *
 *          argv  -- Array of command line argument pointers.                                  *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/01/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void Main_Game(int argc, char* argv[])
{
    static bool fade = true;

    /*
    **	Perform one-time-only initializations
    */
    if (!Init_Game(argc, argv)) {
        return;
    }
    Diag_Log("startup: game initialized");

    /*
    **	Game processing loop:
    **	1) Select which game to play, or whether to exit (don't fade the palette
    **		on the first game selection, but fade it in on subsequent calls)
    **	2) Invoke the main-loop routine until it indicates that the user wants to exit the scenario.
    */
    while (Select_Game(fade)) {

        // ST 5/14/2019
        if (RunningAsDLL) {
            return;
        }

        fade = false;
        ScenarioInit = 0; // Kludge.

        fade = true;

        /*
        ** Initialise the color lookup tables for the chronal vortex
        */
        ChronalVortex.Stop();
        ChronalVortex.Setup_Remap_Tables(Scen.Theater);

        /*
        **	Make the game screen visible, clear the keyboard buffer of spurious
        **	values, and then show the mouse.  This PRESUMES that Select_Game() has
        **	told the map to draw itself.
        */
        GamePalette.Set(FADE_PALETTE_MEDIUM);
        Keyboard->Clear();
        /*
        ** Only show the mouse if we're not playing back a recording.
        */
        if (Session.Play && Session.Attract) {
            Hide_Mouse();
            TeamEvent = 0;
            TeamNumber = 0;
            FormationEvent = 0;
        } else {
            Show_Mouse();
        }

        Set_Video_Cursor_Clip(true);

        if (Spawner.Is_Tracking_Statistics()) {
            Register_Game_Start_Time();
        }

#ifndef REMASTER_BUILD
        Start_Replay_Bar();
#endif

        /*
        **	Main-loop processing
        */
        for (;;) {
            /*
            **	Call the game's main loop
            */
            if (Main_Loop()) {
                break;
            }

            /*
            **	If the SpecialDialog flag is set, invoke the given special dialog.
            **	This must be done outside the main loop, since the dialog will call
            **	Main_Loop(), allowing the game to run in the background.
            */
            if (SpecialDialog != SDLG_NONE) {
                Set_Video_Cursor_Clip(false);

                switch (SpecialDialog) {
                case SDLG_SPECIAL:
                    Map.Help_Text(TXT_NONE);
                    Map.Override_Mouse_Shape(MOUSE_NORMAL, false);
                    Special_Dialog();
                    Map.Revert_Mouse_Shape();
                    SpecialDialog = SDLG_NONE;
                    break;

                case SDLG_OPTIONS:
                    Map.Help_Text(TXT_NONE);
                    Map.Override_Mouse_Shape(MOUSE_NORMAL, false);
                    Options.Process();
                    Map.Revert_Mouse_Shape();
                    SpecialDialog = SDLG_NONE;
                    break;

                case SDLG_SURRENDER:
                    Map.Help_Text(TXT_NONE);
                    Map.Override_Mouse_Shape(MOUSE_NORMAL, false);
                    if (Surrender_Dialog(TXT_SURRENDER)) {
                        OutList.Add(EventClass(EventClass::DESTRUCT));
                    }
                    SpecialDialog = SDLG_NONE;
                    Map.Revert_Mouse_Shape();
                    break;

                    /*ifdef FIXIT_VERSION_3		//	Stalemate games.
                                        case SDLG_PROPOSE_DRAW:
                                            Map.Help_Text(TXT_NONE);
                                            Map.Override_Mouse_Shape(MOUSE_NORMAL, false);
                                            if (Surrender_Dialog(TXT_WOL_PROPOSE_DRAW)) {
                                                OutList.Add(EventClass(EventClass::PROPOSE_DRAW));
                                            }
                                            SpecialDialog = SDLG_NONE;
                                            Map.Revert_Mouse_Shape();
                                            break;

                                        case SDLG_ACCEPT_DRAW:
                                            Map.Help_Text(TXT_NONE);
                                            Map.Override_Mouse_Shape(MOUSE_NORMAL, false);
                                            if (Surrender_Dialog(TXT_WOL_ACCEPT_DRAW)) {
                                                OutList.Add(EventClass(EventClass::ACCEPT_DRAW));
                                            }
                                            SpecialDialog = SDLG_NONE;
                                            Map.Revert_Mouse_Shape();
                                            break;
                    #endif
                    */
                case SDLG_QUICK_SAVE:
                    SpecialDialog = SDLG_NONE;
                    Quick_Save();
                    break;

                case SDLG_QUICK_LOAD:
                    SpecialDialog = SDLG_NONE;
                    Quick_Load();
                    break;

                case SDLG_AUTO_SAVE:
                    SpecialDialog = SDLG_NONE;
                    Auto_Save();
                    break;

                default:
                    break;
                }

                Set_Video_Cursor_Clip(true);
            }
        }

        Set_Video_Cursor_Clip(false);

        Auto_Save_Reset();

        Spawner.Write_Statistics();

        /*
        **	Scenario is done; fade palette to black
        */
        BlackPalette.Set(FADE_PALETTE_SLOW);
        VisiblePage.Clear();

        /*
        **	Un-initialize whatever needs it, for each game played.
        **
        **	Shut down either the modem or network; they'll get re-initialized if
        **	the user selections those options again in Select_Game().  This
        **	"re-boots" the modem & network code, which I currently feel is safer
        **	than just letting it hang around.
        ** (Skip this step if we're in playback mode; the modem or net won't have
        ** been initialized in that case.)
        */
        Stop_Recording();

        if (Session.Type == GAME_NULL_MODEM || Session.Type == GAME_MODEM) {
            if (!Session.Play) {
                // PG Modem_Signoff();
            }
        } else {
            if (Session.Type == GAME_IPX) {
                if (!Session.Play) {
                    // PG Shutdown_Network();
                }
            }
        }

        /*
        **	If we're playing back, the mouse will be hidden; show it.
        ** Also, set all variables back to normal, to return to the main menu.
        */
        if (Session.Play) {
            if (Session.Attract) {
                Show_Mouse();
            }
#ifndef REMASTER_BUILD
            Stop_Replay_Bar();
#endif
            Stop_Playback();
        }
        Map.Hide_Zoom_Layer();
    }

    /*
    **	Free the scenario description buffers
    */
    Session.Free_Scenario_Descriptions();
}

/*
**	The slot of the quick save. The save dialog hands out slots from 0, so it won't reach this one.
*/
static int const QUICK_SAVE_ID = 999;

/*
**	The slots the autosave may use, from high to low. They are separate from the quick save
**	slot and from the slots the save dialogs hand out. A slot is only used when it is free or
**	already holds a save written by the autosave, so an autosave never overwrites a user's
**	save, even if a file with that number already exists.
*/
static int const AUTOSAVE_SLOT_FIRST = 998;
static int const AUTOSAVE_SLOT_LAST = 900;

/*
**	The description of an autosave. The edit gadget of the save dialog accepts only letters,
**	digits and spaces, so a description containing parentheses cannot be entered by a user.
**	A file whose description is this marker was written by the autosave.
*/
static char const* const AUTOSAVE_DESCR = "Autosave (auto)";
static char const AUTOSAVE_TAG[] = "Autosave (auto)\r\n";

/*
**	The slot this mission's autosave has claimed, or -1. Later autosaves of the same mission
**	reuse it, after checking that the file there is still the autosave's own.
*/
static int Autosave_Owned_Slot = -1;

static void Auto_Save_Reset(void)
{
    Autosave_Owned_Slot = -1;
}

/*
**	Returns whether the autosave may write slot 'id': the slot must be free, or its file must
**	be an autosave written earlier. Save_Game() writes a relative name to Paths.User_Path()
**	through CDFileClass, so check exactly that file and not one in the working directory.
**	Only a definite "file does not exist" counts as free; any other failure might be a user's
**	save that cannot be read, so the slot is refused instead of overwritten.
*/
static bool Autosave_Slot_Allowed(int id)
{
    char name[_MAX_FNAME + _MAX_EXT];
    sprintf(name, "SAVEGAME.%03d", id);
    std::string const path = Paths.Concatenate_Paths(Paths.User_Path(), name);

    errno = 0;
    FILE* file = fopen(path.c_str(), "rb");
    if (file == NULL) {
        return (errno == ENOENT);
    }

    char buf[64];
    size_t got = fread(buf, 1, sizeof(buf), file);
    fclose(file);
    size_t const tag_len = sizeof(AUTOSAVE_TAG) - 1;
    return (got >= tag_len && memcmp(buf, AUTOSAVE_TAG, tag_len) == 0);
}

static int Autosave_Slot(void)
{
    if (Autosave_Owned_Slot >= AUTOSAVE_SLOT_LAST && Autosave_Owned_Slot <= AUTOSAVE_SLOT_FIRST
        && Autosave_Slot_Allowed(Autosave_Owned_Slot)) {
        return (Autosave_Owned_Slot);
    }
    Autosave_Owned_Slot = -1;
    for (int id = AUTOSAVE_SLOT_FIRST; id >= AUTOSAVE_SLOT_LAST; id--) {
        if (Autosave_Slot_Allowed(id)) {
            Autosave_Owned_Slot = id;
            return (id);
        }
    }
    return (-1);
}

/***********************************************************************************************
 * Quick_Save -- Saves the mission to the quick save slot.                                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Call this outside of the main loop.                                             *
 *=============================================================================================*/
static void Quick_Save(void)
{
    if (Save_Game(QUICK_SAVE_ID, "Quick Save")) {
        Speak(VOX_SAVE1);
    } else {
        WWMessageBox().Process(TXT_ERROR_SAVING_GAME);
        Map.Flag_To_Redraw(true);
    }
}

/***********************************************************************************************
 * Quick_Load -- Loads the mission from the quick save slot.                                   *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Call this outside of the main loop, because it replaces every object.           *
 *=============================================================================================*/
/***********************************************************************************************
 * Auto_Save -- Saves the mission to the autosave slot.                                        *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Call this outside of the main loop.                                             *
 *=============================================================================================*/
static void Auto_Save(void)
{
    int id = Autosave_Slot();
    if (id >= 0) {
        Save_Game(id, AUTOSAVE_DESCR);
    }
}

static void Quick_Load(void)
{
    if (Load_Game(QUICK_SAVE_ID)) {
        if (PlayerPtr) {
            CurrentObject.Set_Active_Context(PlayerPtr->Class->House);
        }
        Keyboard->Clear();
        Speak(VOX_LOAD1);
        Hide_Mouse();
        SeenPage.Clear();
        GamePalette.Set();
        Show_Mouse();
    } else {
        WWMessageBox().Process(TXT_ERROR_LOADING_GAME);
    }
    Map.Flag_To_Redraw(true);
}

/***********************************************************************************************
 * Keyboard_Process -- Processes the tactical map input codes.                                 *
 *                                                                                             *
 *    This routine is used to process the input codes while the player                         *
 *    has the tactical map displayed. It handles all the keys that                             *
 *    are appropriate to that mode.                                                            *
 *                                                                                             *
 * INPUT:   input -- Input code as returned from Input_Num().                                  *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/21/1992 JLB : Created.                                                                 *
 *   07/04/1995 JLB : Handles team and map control hotkeys.                                    *
 *=============================================================================================*/
void Keyboard_Process(KeyNumType& input)
{
    ObjectClass* obj;
    int index;

    /*
    **	Don't do anything if there is not keyboard event.
    */
    if (input == KN_NONE) {
        return;
    }
#ifndef REMASTER_BUILD
    if (Replay_Bar_Key(input)) {
        input = KN_NONE;
        return;
    }
#endif

    /*
    **	For network & modem, process user input for inter-player messages.
    */
    Message_Input(input);

    /*
    **	The VK_BIT must be stripped from the "plain" value of the key so that a comparison to
    **	KN_1, for example, will yield TRUE if in fact the "1" key was pressed.
    */
    KeyNumType plain = KeyNumType(input & ~(WWKEY_SHIFT_BIT | WWKEY_ALT_BIT | WWKEY_CTRL_BIT | WWKEY_VK_BIT));
    KeyNumType key = KeyNumType(input & ~WWKEY_VK_BIT);

#ifdef CHEAT_KEYS

    if (Debug_Flag) {
        HousesType h;

        switch (int(input)) {
        case int(int(KN_M) | int(KN_SHIFT_BIT)):
        case int(int(KN_M) | int(KN_ALT_BIT)):
        case int(int(KN_M) | int(KN_CTRL_BIT)):
            for (h = HOUSE_FIRST; h < HOUSE_COUNT; h++) {
                Houses.Ptr(h)->Refund_Money(10000);
            }
            break;

        default:
            break;
        }
    }
#endif

#ifdef VIRGIN_CHEAT_KEYS
    if (Debug_Playtest && input == (KN_W | KN_ALT_BIT)) {
        PlayerPtr->Blockage = false;
        PlayerPtr->Flag_To_Win();
    }
#endif

#ifdef CHEAT_KEYS
    if (Debug_Playtest && input == (KA_W | KN_ALT_BIT)) {
        PlayerPtr->Blockage = false;
        PlayerPtr->Flag_To_Win();
    }

    if ((Debug_Flag || Debug_Playtest) && plain == KN_F4) {
        if (Session.Type == GAME_NORMAL) {
            Debug_Unshroud = (Debug_Unshroud == false);
            Map.Flag_To_Redraw(true);
        }
    }

    if (Debug_Flag && input == KN_SLASH) {
        if (Session.Type != GAME_NORMAL) {
            SpecialDialog = SDLG_SPECIAL;
            input = KN_NONE;
        } else {
            Special_Dialog();
        }
    }
#endif

    /*
    **	Process prerecorded team selection. This will be an additive select
    **	if the SHIFT key is held down. It will create the team if the
    **	CTRL or ALT key is held down.
    */
    int action = 0;
    if (input & WWKEY_SHIFT_BIT)
        action = 1;
    if (input & WWKEY_ALT_BIT)
        action = 3;
    if (input & WWKEY_CTRL_BIT)
        action = 2;

    /*
    **	If the "N" key is pressed, then select the next object.
    */
    if (key != 0 && key == Options.KeyNext) {
        if (action) {
            obj = Map.Prev_Object(CurrentObject.Count() ? CurrentObject[0] : NULL);
        } else {
            obj = Map.Next_Object(CurrentObject.Count() ? CurrentObject[0] : NULL);
        }
        if (obj != NULL) {
            Unselect_All();
            obj->Select();
            Map.Center_Map();
            Map.Flag_To_Redraw(true);
        }
        input = KN_NONE;
    }
    if (key != 0 && key == Options.KeyPrevious) {
        if (action) {
            obj = Map.Next_Object(CurrentObject.Count() ? CurrentObject[0] : NULL);
        } else {
            obj = Map.Prev_Object(CurrentObject.Count() ? CurrentObject[0] : NULL);
        }
        if (obj != NULL) {
            Unselect_All();
            obj->Select();
            Map.Center_Map();
            Map.Flag_To_Redraw(true);
        }
        input = KN_NONE;
    }

    /*
    **	All selected units will go into idle mode.
    */
    if (key != 0 && key == Options.KeyStop) {
#ifndef REMASTER_BUILD
        if (Plan_Is_Active()) {
            Plan_Refuse();
        } else
#endif
            if (CurrentObject.Count()) {
            for (index = 0; index < CurrentObject.Count(); index++) {
                ObjectClass const* tech = CurrentObject[index];

                if (tech != NULL
                    && (tech->Can_Player_Move() || (tech->Can_Player_Fire() && tech->What_Am_I() != RTTI_BUILDING))) {
                    OutList.Add(EventClass(EventClass::IDLE, TargetClass(tech)));
                }
            }
        }
        input = KN_NONE;
    }

    /*
    **	All selected units will attempt to go into guard area mode.
    */
    if (key != 0 && key == Options.KeyGuard) {
#ifndef REMASTER_BUILD
        if (Plan_Is_Active()) {
            Plan_Refuse();
        } else
#endif
            if (CurrentObject.Count()) {
            for (index = 0; index < CurrentObject.Count(); index++) {
                ObjectClass const* tech = CurrentObject[index];

                if (tech != NULL && tech->Can_Player_Move()
                    && (tech->Can_Player_Fire()
                        || (Rule.ControlsPorts.IsHarvesterAreaGuard && tech->What_Am_I() == RTTI_UNIT
                            && ((UnitClass*)tech)->Class->IsToHarvest))) {
                    OutList.Add(EventClass(TargetClass(tech), MISSION_GUARD_AREA));
                }
            }
        }
        input = KN_NONE;
    }

    /*
    **	All selected units will attempt to scatter.
    */
    if (key != 0 && key == Options.KeyScatter) {
#ifndef REMASTER_BUILD
        if (Plan_Is_Active()) {
            Plan_Refuse();
        } else
#endif
            if (CurrentObject.Count()) {
            for (index = 0; index < CurrentObject.Count(); index++) {
                ObjectClass const* tech = CurrentObject[index];

                if (tech != NULL && tech->Can_Player_Move()) {
                    OutList.Add(EventClass(EventClass::SCATTER, TargetClass(tech)));
                }
            }
        }
        input = KN_NONE;
    }

    /*
    **	Center the map around the currently selected objects. If no
    **	objects are selected, then fall into the home case.
    */
    if (key != 0 && (key == Options.KeyHome1 || key == Options.KeyHome2)) {
        if (CurrentObject.Count()) {
            Map.Center_Map();
            Map.Flag_To_Redraw(true);
            input = KN_NONE;
        } else {
            input = Options.KeyBase;
        }
    }

    /*
    **	Center the map about the construction yard or construction vehicle
    **	if one is present.
    */
    if (key != 0 && key == Options.KeyBase) {
        Unselect_All();
        if (PlayerPtr->CurBuildings) {
            for (index = 0; index < Buildings.Count(); index++) {
                BuildingClass* building = Buildings.Ptr(index);

                bool is_yard = (building != NULL && *building == STRUCT_CONST);
                if (Settings.Options.ExtendedControls && building != NULL && !is_yard) {
                    is_yard = (building->Class->ToBuild == RTTI_BUILDINGTYPE);
                }
                if (building != NULL && !building->IsInLimbo && building->House == PlayerPtr
                    && is_yard) {
                    Unselect_All();
                    building->Select();
                    if (building->IsLeader)
                        break;
                }
            }
        }
        if (CurrentObject.Count() == 0 && PlayerPtr->CurUnits) {
            for (index = 0; index < Units.Count(); index++) {
                UnitClass* unit = Units.Ptr(index);

                bool is_deployer = (unit != NULL && *unit == UNIT_MCV);
                if (Settings.Options.ExtendedControls && unit != NULL && unit->IsActive && !is_deployer) {
                    is_deployer = (*unit == UNIT_MINELAYER
#ifdef FIXIT_CSII
                                   || *unit == UNIT_CHRONOTANK || *unit == UNIT_MAD
#endif
                    );
                }
                if (unit != NULL && !unit->IsInLimbo && unit->House == PlayerPtr && is_deployer) {
                    Unselect_All();
                    unit->Select();
                    break;
                }
            }
        }
        if (CurrentObject.Count()) {
            Map.Center_Map();
        } else {
            if (PlayerPtr->Center != 0) {
                Map.Center_Map(PlayerPtr->Center);
            }
        }
        Map.Flag_To_Redraw(true);
        input = KN_NONE;
    }

    /*
    ** Toggle the status of formation for the current team
    */
    if (key != 0 && key == Options.KeyFormation) {
        Toggle_Formation();
        input = KN_NONE;
    }

    /*
    **	Quick save and quick load only work offline. The work is done outside of the main loop.
    */
    if (key != 0 && (key == Options.KeyQuickSave || key == Options.KeyQuickLoad)) {
        if ((Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH) && !Session.Play
            && SpecialDialog == SDLG_NONE) {
            SpecialDialog = (key == Options.KeyQuickSave) ? SDLG_QUICK_SAVE : SDLG_QUICK_LOAD;
        }
        input = KN_NONE;
    }

    /*
    **	Bring back the mouse cursor if a bug left it hidden.
    */
    if (key != 0 && key == OptionsClass::KeyShowCursor) {
        Show_Mouse();
        input = KN_NONE;
    }

    /*
    **	Write the current state of the battlefield to a map file.
    */
    if (key != 0 && key == Options.KeyMapSnapshot) {
        if (Write_Map_Snapshot()) {
            Session.Messages.Add_Message(NULL,
                                         0,
                                         MAP_SNAPSHOT_FILE_NAME,
                                         PlayerPtr->RemapColor,
                                         TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW,
                                         Rule.MessageDelay * TICKS_PER_MINUTE);
            Map.Flag_To_Redraw(false);
        }
        input = KN_NONE;
    }

    if (input != 0 && input == Options.KeyResign) {
        if (!PlayerPtr->IsDefeated) {
            SpecialDialog = SDLG_SURRENDER;
        }
        input = KN_NONE;
    }

    /*
    **	Handle making and breaking alliances.
    */
    if (key != 0 && key == Options.KeyAlliance) {
        if (Session.Type != GAME_NORMAL || Debug_Flag) {
            if (CurrentObject.Count() && !PlayerPtr->IsDefeated) {
                if (CurrentObject[0]->Owner() != PlayerPtr->Class->House) {
                    OutList.Add(EventClass(EventClass::ALLY, CurrentObject[0]->Owner()));
                }
            }
        }
        input = KN_NONE;
    }

    /*
    **	Select all the units on the current display. This is equivalent to
    **	drag selecting the whole view.
    */
    if (key != 0 && key == Options.KeySelectView) {
        Map.Select_These(0x00000000, XY_Coord(Map.TacLeptonWidth, Map.TacLeptonHeight));
        input = KN_NONE;
    }

    /*
    **	Toggles the repair state similarly to pressing the repair button.
    */
    if (key != 0 && key == Options.KeyRepair) {
        Map.Repair_Mode_Control(-1);
        input = KN_NONE;
    }

    /*
    **	Toggles the sell state similarly to pressing the sell button.
    */
    if (key != 0 && key == Options.KeySell) {
        Map.Sell_Mode_Control(-1);
        input = KN_NONE;
    }

    /*
    **	Toggles the map zoom mode similarly to pressing the map button.
    */
    if (key != 0 && key == Options.KeyMap) {
        Map.Zoom_Mode_Control();
        input = KN_NONE;
    }

#ifndef REMASTER_BUILD
    /*
    **	Zooms the tactical map. The mouse wheel only does so while the mouse is over the map, elsewhere it
    **	scrolls the sidebar.
    */
    bool wheel_zoom = Settings.Mouse.WheelZoom && Map.Is_Over_Tactical(Get_Mouse_X(), Get_Mouse_Y());
    KeyNumType wheel = (KeyNumType)(key & ~(WWKEY_SHIFT_BIT | WWKEY_CTRL_BIT | WWKEY_ALT_BIT));
    if (key != 0 && (key == OptionsClass::KeyZoomIn || (wheel_zoom && wheel == KN_MOUSEWHEEL_UP))) {
        Map.Zoom_View(1);
        input = key = KN_NONE;
    }
    if (key != 0 && (key == OptionsClass::KeyZoomOut || (wheel_zoom && wheel == KN_MOUSEWHEEL_DOWN))) {
        Map.Zoom_View(-1);
        input = key = KN_NONE;
    }
#endif

    /*
    **	Scrolls the sidebar up one slot.
    */
    if (key != 0
        && (key == Options.KeySidebarUp || (Settings.Options.MouseWheelScrolling && key == KN_MOUSEWHEEL_UP))) {
        int column = Settings.Options.ExtendedControls ? Map.Column_At_Mouse() : -1;
        Map.SidebarClass::Scroll(true, column == -1 ? -1 : column);
        input = KN_NONE;
    }

    /*
    **	Scrolls the sidebar down one slot.
    */
    if (key != 0
        && (key == Options.KeySidebarDown || (Settings.Options.MouseWheelScrolling && key == KN_MOUSEWHEEL_DOWN))) {
        int column = Settings.Options.ExtendedControls ? Map.Column_At_Mouse() : -1;
        Map.SidebarClass::Scroll(false, column == -1 ? -1 : column);
        input = KN_NONE;
    }

    /*
    **	Brings up the options dialog box.
    */
    if (key != 0 && (key == Options.KeyOption1 || key == Options.KeyOption2)) {
        Map.Help_Text(TXT_NONE); // Turns off help text.
        Queue_Options();
        input = KN_NONE;
    }

    /*
    **	Scrolls the tactical map in the direction specified.
    */
    int distance = CELL_LEPTON_W;
    if (key != 0 && key == Options.KeyScrollLeft) {
        Map.Scroll_Map(DIR_W, distance, true);
        input = KN_NONE;
    }
    if (key != 0 && key == Options.KeyScrollRight) {
        Map.Scroll_Map(DIR_E, distance, true);
        input = KN_NONE;
    }
    if (key != 0 && key == Options.KeyScrollUp) {
        Map.Scroll_Map(DIR_N, distance, true);
        input = KN_NONE;
    }
    if (key != 0 && key == Options.KeyScrollDown) {
        Map.Scroll_Map(DIR_S, distance, true);
        input = KN_NONE;
    }

    /*
    **	Teams are handled by the 10 special team keys.
    */
    if (input != 0 && plain == Options.KeyTeam1) {
        Handle_Team(0, action);
        input = KN_NONE;
    }
    if (input != 0 && plain == Options.KeyTeam2) {
        Handle_Team(1, action);
        input = KN_NONE;
    }
    if (input != 0 && plain == Options.KeyTeam3) {
        Handle_Team(2, action);
        input = KN_NONE;
    }
    if (input != 0 && plain == Options.KeyTeam4) {
        Handle_Team(3, action);
        input = KN_NONE;
    }
    if (input != 0 && plain == Options.KeyTeam5) {
        Handle_Team(4, action);
        input = KN_NONE;
    }
    if (input != 0 && plain == Options.KeyTeam6) {
        Handle_Team(5, action);
        input = KN_NONE;
    }
    if (input != 0 && plain == Options.KeyTeam7) {
        Handle_Team(6, action);
        input = KN_NONE;
    }
    if (input != 0 && plain == Options.KeyTeam8) {
        Handle_Team(7, action);
        input = KN_NONE;
    }
    if (input != 0 && plain == Options.KeyTeam9) {
        Handle_Team(8, action);
        input = KN_NONE;
    }
    if (input != 0 && plain == Options.KeyTeam10) {
        Handle_Team(9, action);
        input = KN_NONE;
    }

    /*
    **	Handle the bookmark hotkeys.
    */
    if (input != 0 && plain == Options.KeyBookmark1) {
        Handle_View(0, action);
        input = KN_NONE;
    }
    if (input != 0 && plain == Options.KeyBookmark2) {
        Handle_View(1, action);
        input = KN_NONE;
    }
    if (input != 0 && plain == Options.KeyBookmark3) {
        Handle_View(2, action);
        input = KN_NONE;
    }
    if (input != 0 && plain == Options.KeyBookmark4) {
        Handle_View(3, action);
        input = KN_NONE;
    }

    /*
    **	Handle the hotkeys of the newer commands.
    */
#ifndef REMASTER_BUILD
    Hotkey_Process(input, key);
#endif

#ifdef CHEAT_KEYS
    if (input != 0 && Debug_Flag && input && (input & KN_RLSE_BIT) == 0) {
        Debug_Key(input);
    }
#endif
}

void Toggle_Formation(void)
{

// MBL 03.23.2020: this has been copied to DLLExportClass::Team_Units_Formation_Toggle_On(), and modified as needed
#ifndef REMASTER_BUILD
    int team = -1;
    int minx = 0x7FFFFFFF, miny = 0x7FFFFFFF;
    int maxx = 0, maxy = 0;
    int index;
    bool setform = 0;

    //
    // Recording support
    //
    if (Session.Record) {
        FormationEvent = 1;
    }

    /*
	** Find the first selected object that is a member of a team, and
	** register his group as the team we're using.  Once we find the team
	** number, update the 'setform' flag to know whether we should be setting
	** the formation's offsets, or clearing them.  If they currently have
	** illegal offsets (as in 0x80000000), then we're setting.
	*/
    for (index = 0; index < Units.Count(); index++) {
        UnitClass* obj = Units.Ptr(index);
        if (obj && !obj->IsInLimbo && obj->House == PlayerPtr && obj->IsSelected) {
            team = obj->Group;
            if (team != -1) {
                TeamFormDataStruct& team_form_data = TeamFormData[obj->Owner()];
                setform = obj->XFormOffset == INVALID_FORMATION;
                team_form_data.TeamSpeed[team] = SPEED_WHEEL;
                team_form_data.TeamMaxSpeed[team] = MPH_LIGHT_SPEED;
                break;
            }
        }
    }
    if (team == -1) {
        for (index = 0; index < Infantry.Count(); index++) {
            InfantryClass* obj = Infantry.Ptr(index);
            if (obj && !obj->IsInLimbo && obj->House == PlayerPtr && obj->IsSelected) {
                team = obj->Group;
                if (team != -1) {
                    TeamFormDataStruct& team_form_data = TeamFormData[obj->Owner()];
                    setform = obj->XFormOffset == INVALID_FORMATION;
                    team_form_data.TeamSpeed[team] = SPEED_WHEEL;
                    team_form_data.TeamMaxSpeed[team] = MPH_LIGHT_SPEED;
                    break;
                }
            }
        }
    }

    if (team == -1) {
        for (index = 0; index < Vessels.Count(); index++) {
            VesselClass* obj = Vessels.Ptr(index);
            if (obj && !obj->IsInLimbo && obj->House == PlayerPtr && obj->IsSelected) {
                team = obj->Group;
                if (team != -1) {
                    TeamFormDataStruct& team_form_data = TeamFormData[obj->Owner()];
                    setform = obj->XFormOffset == INVALID_FORMATION;
                    team_form_data.TeamSpeed[team] = SPEED_WHEEL;
                    team_form_data.TeamMaxSpeed[team] = MPH_LIGHT_SPEED;
                    break;
                }
            }
        }
    }

    if (team == -1)
        return;
    /*
	** Now that we have a team, let's go set (or clear) the formation offsets.
	*/
    for (index = 0; index < Units.Count(); index++) {
        UnitClass* obj = Units.Ptr(index);
        if (obj && !obj->IsInLimbo && obj->House == PlayerPtr && obj->Group == team) {
            obj->Mark(MARK_CHANGE);
            if (setform) {
                TeamFormDataStruct& team_form_data = TeamFormData[obj->Owner()];
                int xc = Cell_X(Coord_Cell(obj->Center_Coord()));
                int yc = Cell_Y(Coord_Cell(obj->Center_Coord()));
                if (xc < minx)
                    minx = xc;
                if (xc > maxx)
                    maxx = xc;
                if (yc < miny)
                    miny = yc;
                if (yc > maxy)
                    maxy = yc;
                if (obj->Class->MaxSpeed < team_form_data.TeamMaxSpeed[team]) {
                    team_form_data.TeamMaxSpeed[team] = obj->Class->MaxSpeed;
                    team_form_data.TeamSpeed[team] = obj->Class->Speed;
                }
            } else {
                obj->XFormOffset = obj->YFormOffset = INVALID_FORMATION;
            }
        }
    }

    for (index = 0; index < Infantry.Count(); index++) {
        InfantryClass* obj = Infantry.Ptr(index);
        if (obj && !obj->IsInLimbo && obj->House == PlayerPtr && obj->Group == team) {
            obj->Mark(MARK_CHANGE);
            if (setform) {
                TeamFormDataStruct& team_form_data = TeamFormData[obj->Owner()];
                int xc = Cell_X(Coord_Cell(obj->Center_Coord()));
                int yc = Cell_Y(Coord_Cell(obj->Center_Coord()));
                if (xc < minx)
                    minx = xc;
                if (xc > maxx)
                    maxx = xc;
                if (yc < miny)
                    miny = yc;
                if (yc > maxy)
                    maxy = yc;
                if (obj->Class->MaxSpeed < team_form_data.TeamMaxSpeed[team]) {
                    team_form_data.TeamMaxSpeed[team] = obj->Class->MaxSpeed;
                }
            } else {
                obj->XFormOffset = obj->YFormOffset = INVALID_FORMATION;
            }
        }
    }

    for (index = 0; index < Vessels.Count(); index++) {
        VesselClass* obj = Vessels.Ptr(index);
        if (obj && !obj->IsInLimbo && obj->House == PlayerPtr && obj->Group == team) {
            obj->Mark(MARK_CHANGE);
            if (setform) {
                TeamFormDataStruct& team_form_data = TeamFormData[obj->Owner()];
                int xc = Cell_X(Coord_Cell(obj->Center_Coord()));
                int yc = Cell_Y(Coord_Cell(obj->Center_Coord()));
                if (xc < minx)
                    minx = xc;
                if (xc > maxx)
                    maxx = xc;
                if (yc < miny)
                    miny = yc;
                if (yc > maxy)
                    maxy = yc;
                if (obj->Class->MaxSpeed < team_form_data.TeamMaxSpeed[team]) {
                    team_form_data.TeamMaxSpeed[team] = obj->Class->MaxSpeed;
                }
            } else {
                obj->XFormOffset = obj->YFormOffset = INVALID_FORMATION;
            }
        }
    }

    /*
	** All the units have been counted to find the bounding rectangle and
	** center of the formation, or to clear their offsets.  Now, if we're to
	** set them into formation, proceed to do so.  Otherwise, bail.
	*/
    if (setform) {
        int centerx = (int)((maxx - minx) / 2) + minx;
        int centery = (int)((maxy - miny) / 2) + miny;

        for (index = 0; index < Units.Count(); index++) {
            UnitClass* obj = Units.Ptr(index);
            if (obj && !obj->IsInLimbo && obj->House == PlayerPtr && obj->Group == team) {
                int xc = Cell_X(Coord_Cell(obj->Center_Coord()));
                int yc = Cell_Y(Coord_Cell(obj->Center_Coord()));

                obj->XFormOffset = xc - centerx;
                obj->YFormOffset = yc - centery;
            }
        }

        for (index = 0; index < Infantry.Count(); index++) {
            InfantryClass* obj = Infantry.Ptr(index);
            if (obj && !obj->IsInLimbo && obj->House == PlayerPtr && obj->Group == team) {
                int xc = Cell_X(Coord_Cell(obj->Center_Coord()));
                int yc = Cell_Y(Coord_Cell(obj->Center_Coord()));

                obj->XFormOffset = xc - centerx;
                obj->YFormOffset = yc - centery;
            }
        }

        for (index = 0; index < Vessels.Count(); index++) {
            VesselClass* obj = Vessels.Ptr(index);
            if (obj && !obj->IsInLimbo && obj->House == PlayerPtr && obj->Group == team) {
                int xc = Cell_X(Coord_Cell(obj->Center_Coord()));
                int yc = Cell_Y(Coord_Cell(obj->Center_Coord()));

                obj->XFormOffset = xc - centerx;
                obj->YFormOffset = yc - centery;
            }
        }
    }
#endif
}

#ifdef NETWORKING
/*
**	The recipients of a message in a network game, in the order in which the Tab key goes through them. After
**	these two come the other players.
*/
enum
{
    MESSAGE_TO_ALL,
    MESSAGE_TO_ALLIES,
    MESSAGE_TO_PLAYER
};

/*
**	The houses of the other players, in the order of the names on the radar. This does not change during a game,
**	so that everybody keeps the same key if a player leaves.
*/
static HousesType MessageHouses[MAX_PLAYERS];
static int MessageHouseCount = 0;

/*
**	The recipient of the message that is being edited, and whether the edit line shows that it can be sent.
*/
static int MessageRecipient = MESSAGE_TO_ALL;
static bool IsMessageSendable = true;

void Assign_Message_Keys(void)
{
    MessageHouseCount = 0;
    for (int index = 0; index < MAX_PLAYERS; index++) {
        HousesType const house = (HousesType)(HOUSE_MULTI1 + index);
        HouseClass const* ptr = HouseClass::As_Pointer(house);
        if (ptr != NULL && ptr != PlayerPtr && ptr->IsHuman) {
            MessageHouses[MessageHouseCount++] = house;
        }
    }
}

/*
**	Does a message to this recipient go to this connection? An alliance has to go both ways, so that nobody
**	reads the messages of a player that they are not allied with.
*/
static bool Is_Message_For(int recipient, int id)
{
    if (recipient == MESSAGE_TO_ALL) {
        return true;
    }
    if (recipient == MESSAGE_TO_ALLIES) {
        HouseClass const* house = HouseClass::As_Pointer((HousesType)id);
        return house != NULL && PlayerPtr->Is_Ally(house) && house->Is_Ally(PlayerPtr);
    }
    return MessageHouses[recipient - MESSAGE_TO_PLAYER] == id;
}

/*
**	Can a message be sent to this recipient now? A player that sees the whole map can only send messages to
**	everybody. QuickMatch games have no messages to the first other player, which is the opponent in a game
**	of two players.
*/
static bool Can_Send_Message(int recipient)
{
    if (recipient == MESSAGE_TO_ALL) {
        return true;
    }
    if (Session.ObiWan || (recipient == MESSAGE_TO_ALLIES && PlayerPtr->IsDefeated)
        || (recipient == MESSAGE_TO_PLAYER && Spawner.IsQuickMatch)
        || recipient >= MESSAGE_TO_PLAYER + MessageHouseCount) {
        return false;
    }
    for (int index = 0; index < Ipx.Num_Connections(); index++) {
        if (Is_Message_For(recipient, Ipx.Connection_ID(index))) {
            return true;
        }
    }
    return false;
}

static void Message_To_Text(int recipient, char* text)
{
    if (recipient == MESSAGE_TO_ALL) {
        strcpy(text, Text_String(TXT_TO_ALL)); // "To All:"
    } else if (recipient == MESSAGE_TO_ALLIES) {
        sprintf(text, Text_String(TXT_TO), Text_String(TXT_ALLIES));
    } else {
        sprintf(
            text, Text_String(TXT_TO), HouseClass::As_Pointer(MessageHouses[recipient - MESSAGE_TO_PLAYER])->IniName);
    }
}

/*
**	Starts a message to a recipient, or changes the recipient of the message that is being edited.
*/
static void Set_Message_Recipient(int recipient)
{
    TextPrintType const style = TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW;
    int const width = 232 * RESFACTOR;
    char text[MAX_MESSAGE_LENGTH + 32];

    if (!Session.Messages.Is_Edit()) {
        Message_To_Text(recipient, text);
        Session.Messages.Add_Edit(Session.ColorIdx, style, text, 0, width);
    }

    /*
    **	Leave room for the longest recipient, so that the text also fits after a change of the recipient.
    */
    int longest = 0;
    Fancy_Text_Print(TXT_NONE, 0, 0, &ColorRemaps[Session.ColorIdx], TBLACK, style);
    for (int index = 0; index < MESSAGE_TO_PLAYER + MessageHouseCount; index++) {
        if (index == MESSAGE_TO_ALL || !Session.ObiWan) {
            Message_To_Text(index, text);
            longest = max(longest, (int)String_Pixel_Width(text));
        }
    }
    Message_To_Text(recipient, text);
    Session.Messages.Set_Edit_To(text, width - longest + String_Pixel_Width(text));

    PlayerColorType color = Session.ColorIdx;
    if (recipient >= MESSAGE_TO_PLAYER) {
        color = HouseClass::As_Pointer(MessageHouses[recipient - MESSAGE_TO_PLAYER])->RemapColor;
    }
    Session.Messages.Set_Edit_Color(color);

    MessageRecipient = recipient;
    IsMessageSendable = true;
    Map.Flag_To_Redraw(true);
}

/*
**	Makes the message that is being edited grey if its recipient is gone.
*/
static void Check_Message_Recipient(void)
{
    if ((Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) && Session.Messages.Is_Edit() && IsMessageSendable
        && !Can_Send_Message(MessageRecipient)) {
        IsMessageSendable = false;
        Session.Messages.Set_Edit_Color(PCOLOR_GREY);
        Map.Flag_To_Redraw(true);
    }
}

/*
**	Handles the keys that start a message or change its recipient, and those that can't be used while the
**	recipient is gone.
*/
static void Message_Recipient_Input(KeyNumType& input)
{
    KeyNumType const key = (KeyNumType)(input & ~WWKEY_SHIFT_BIT);
    bool const is_shift = (input & WWKEY_SHIFT_BIT) != 0;

    if (!Session.Messages.Is_Edit()) {
        if (Session.Play) {
            return;
        }

        /*
        **	F1-F7 are for the first seven other players, F8 is for everybody, and Shift+F1-F8 are for the rest.
        **	RETURN is also for everybody, and BACKSPACE is for the allies.
        */
        int recipient;
        if (input == KN_F8 || input == KN_RETURN) {
            recipient = MESSAGE_TO_ALL;
        } else if (input == KN_BACKSPACE) {
            recipient = MESSAGE_TO_ALLIES;
        } else if (key >= KN_F1 && key <= KN_F8) {
            recipient = MESSAGE_TO_PLAYER + (key - KN_F1) + (is_shift ? 7 : 0);
        } else {
            return;
        }
        if (Can_Send_Message(recipient)) {
            Set_Message_Recipient(recipient);
            input = KN_NONE;
        }
        return;
    }

    if (key == KN_TAB) {
        int const count = MESSAGE_TO_PLAYER + MessageHouseCount;
        int recipient = MessageRecipient;
        do {
            recipient = (recipient + (is_shift ? count - 1 : 1)) % count;
        } while (!Can_Send_Message(recipient));
        Set_Message_Recipient(recipient);
        input = KN_NONE;
        return;
    }

    Check_Message_Recipient();
    bool const is_mouse = (input & ~KN_RLSE_BIT) == KN_LMOUSE || (input & ~KN_RLSE_BIT) == KN_RMOUSE;
    if (!IsMessageSendable && !is_mouse && (input & 0xff) != (KN_ESC & 0xff)
        && (input & 0xff) != (KN_BACKSPACE & 0xff)) {
        if (Can_Send_Message(MessageRecipient)) {
            Set_Message_Recipient(MessageRecipient);
        } else {
            input = KN_NONE;
        }
    }
}
#endif

/***********************************************************************************************
 * Message_Input -- allows inter-player message input processing                               *
 *                                                                                             *
 * INPUT:                                                                                      *
 *		input		key value *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *		none. *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *		none. *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/22/1995 BRR : Created.                                                                 *
 *=============================================================================================*/
//#pragma off (unreferenced)
static void Message_Input(KeyNumType& input)
{
    int rc;
    char txt[MAX_MESSAGE_LENGTH + 32];
    //	SerialPacketType * serial_packet;
    // int i;
    KeyNumType copy_input;
    // char *msg;

    /*
    **	Check keyboard input for a request to send a message.
    **	The 'to' argument for Add_Edit is prefixed to the message buffer; the
    **	message buffer is big enough for the 'to' field plus MAX_MESSAGE_LENGTH.
    **	To send the message, calling Get_Edit_Buf retrieves the buffer minus the
    **	'to' portion.  At the other end, the buffer allocated to display the
    **	message must be MAX_MESSAGE_LENGTH plus the size of "From: xxx (house)".
    */
#ifdef NETWORKING
    if (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) {
        Message_Recipient_Input(input);
    }
#endif
    if ((Session.Type == GAME_NULL_MODEM || Session.Type == GAME_MODEM) && (input == KN_F1 || input == KN_F8)
        && !Session.Messages.Is_Edit()) {
        memset(txt, 0, 40);

        /*
        **	For a serial game, set 'txt' to the "Message:" string & add an editable message to the list.
        */
        strcpy(txt, Text_String(TXT_MESSAGE)); // "Message:"

        Session.Messages.Add_Edit(
            Session.ColorIdx, TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW, txt, 0, 232 * RESFACTOR);

        Map.Flag_To_Redraw(false);
    }

    /*
    **	Process message-system input; send the message out if RETURN is hit.
    */
    copy_input = input;
    rc = Session.Messages.Input(input);

    /*
    **	If a single character has been added to an edit buffer, update the display.
    */
    if (rc == 1 && Session.Type != GAME_NORMAL) {
        Map.Flag_To_Redraw(false);
    }

    /*
    **	If backspace was hit, redraw the map.  If the edit message was removed,
    ** the map must be force-drawn, since it won't be able to compute the
    ** cells to redraw; otherwise, let the map compute the cells to redraw,
    ** by not force-drawing it, but just setting the IsToRedraw bit.
    */
    if (rc == 2 && Session.Type != GAME_NORMAL) {
        if (copy_input == KN_ESC) {
            Map.Flag_To_Redraw(true);
        } else {
            Map.Flag_To_Redraw(false);
        }
        Map.DisplayClass::IsToRedraw = true;
    }

    /*
    **	Drop a message that isn't allowed in a game with restricted chat.
    */
    if (rc == 3 || rc == 4) {
        if (!Spawner.Can_Send_Chat(rc == 3 ? Session.Messages.Get_Edit_Buf() : Session.Messages.Get_Overflow_Buf())) {
            if (rc == 4) {
                Session.Messages.Clear_Overflow_Buf();
            }
            Map.Flag_To_Redraw(true);
            rc = 0;
        }
    }

    /*
    **	Send a message
    */
    if ((rc == 3 || rc == 4) && Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH) {
#ifdef NETWORKING
        /*
        **	Serial game: fill in a SerialPacketType & send it.
        **	(Note: The size of the SerialPacketType.Command must be the same as
        **	the EventClass.Type!)
        */
        if (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) {
#ifdef WOLAPI_INTEGRATION
            NetNumType blip;
            NetNodeType blop;
            Session.MessageAddress.Get_Address(blip, blop);
            if (blip[0] + blip[1] + blip[2] + blip[3] + blop[0] + blop[1] + blop[2] + blop[3] + blop[4] + blop[5]
                == 0) {
                //	This message is a response to the last person that paged me.
                if (pWolapi && !pWolapi->bConnectionDown) //	(As connection may have gone down.)
                {
                    pWolapi->Page(pWolapi->szExternalPager, Session.Messages.Get_Edit_Buf(), false);
                    pWolapi->bFreezeExternalPager = false;
                }
            } else
#endif
            {

                /*
                **	Network game: fill in a GlobalPacketType & send it.
                */
                Session.GPacket.Command = NET_MESSAGE;
                strcpy(Session.GPacket.Name, Session.Players[0]->Name);
                Session.GPacket.Message.Color = Session.ColorIdx;
                Session.GPacket.Message.NameCRC = Compute_Name_CRC(Session.GameName);

                if (rc == 3) {
                    strcpy(Session.GPacket.Message.Buf, Session.Messages.Get_Edit_Buf());
                } else {
                    strcpy(Session.GPacket.Message.Buf, Session.Messages.Get_Overflow_Buf());
                    Session.Messages.Clear_Overflow_Buf();
                }

                /*
                **	Tell the allies that nobody else received the message.
                */
                if (MessageRecipient == MESSAGE_TO_ALLIES) {
                    char text[MAX_MESSAGE_LENGTH];
                    snprintf(text, sizeof(text), "(Allies): %s", Session.GPacket.Message.Buf);
                    strcpy(Session.GPacket.Message.Buf, text);
                }

if (Settings.Options.ReplayChat && MessageRecipient == MESSAGE_TO_ALL) {
                    Replay_Record_Chat(Session.Players[0]->Name, Session.GPacket.Message.Buf, Session.ColorIdx);
                }

                #ifdef FIXIT_CSII //	checked - ajw 9/28/98
                if (MessageRecipient == MESSAGE_TO_ALL) {
                    char* ptr = &Session.GPacket.Message.Buf[0];
                    if (!strncmp(ptr, "SECRET UNITS ON ", 15) && NewUnitsEnabled) {
                        *ptr = 'X'; // force it to an odd hack so we know it was broadcast.
                        Enable_Secret_Units();
                    }
                }
#endif

                /*
                **	Send the message to every connection that it is for.
                */
                for (int i = 0; i < Ipx.Num_Connections(); i++) {
                    int const id = Ipx.Connection_ID(i);
                    if (Is_Message_For(MessageRecipient, id)) {
                        Ipx.Send_Global_Message(
                            &Session.GPacket, sizeof(GlobalPacketType), 1, Ipx.Connection_Address(id));
                        Ipx.Service();
                    }
                }

                /*
                **	Store this message in our LastMessage buffer; the computer may send
                **	us a version of it later.
                */
                strcpy(Session.LastMessage, Session.GPacket.Message.Buf);

                /*
                **	Show the message to the player that sent it too.
                */
                Session.Messages.Add_Message(Session.Players[0]->Name,
                                             Session.ColorIdx,
                                             Session.LastMessage,
                                             Session.ColorIdx,
                                             TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW,
                                             Rule.MessageDelay * TICKS_PER_MINUTE);
            }
        }

        /*
        **	Tell the map to completely update itself, since a message is now missing.
        */
        Map.Flag_To_Redraw(true);
#endif
    }
}
//#pragma on (unreferenced)

/***********************************************************************************************
 * Color_Cycle -- Handle the general palette color cycling.                                    *
 *                                                                                             *
 *    This is a maintenance routine that handles the color cycling. It should be called as     *
 *    often as necessary to achieve smooth color cycling effects -- at least 8 times a second. *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/31/1994 JLB : Created.                                                                 *
 *   06/10/1994 JLB : Uses new cycle color values.                                             *
 *   12/21/1994 JLB : Handles text fade color.                                                 *
 *   07/16/1996 JLB : Faster pulsing of white color.                                           *
 *=============================================================================================*/
void Color_Cycle(void)
{
    static CDTimerClass<SystemTimerClass> _timer;
    static CDTimerClass<SystemTimerClass> _ftimer;
    static bool _up = false;
    static int val = 255;
    bool changed = false;

    if (Options.IsPaletteScroll) {
        /*
        **	Process the fading white color. It is used for the radar box and other glowing
        **	game interface elements.
        */
        if (!_ftimer) {
            _ftimer = TIMER_SECOND / 6;

#define STEP_RATE 20
            if (_up) {
                val += STEP_RATE;
                if (val > 150) {
                    val = 150;
                    _up = false;
                }
            } else {
                val -= STEP_RATE;
                if (val < 0x20) {
                    val = 0x20;
                    _up = true;
                }
            }

            /*
            **	Set the pulse color as the proportional value between white and the
            **	minimum value for pulsing.
            */
            InGamePalette[CC_PULSE_COLOR] = GamePalette[WHITE];
            InGamePalette[CC_PULSE_COLOR].Adjust(val, BlackColor);

            /*
            **	Pulse the glowing embers between medium and dark red.
            */
            InGamePalette[CC_EMBER_COLOR] = RGBClass(255, 80, 80);
            InGamePalette[CC_EMBER_COLOR].Adjust(val, BlackColor);

            changed = true;
        }

        /*
        **	Process the color cycling effects -- water.
        */
        if (!_timer) {
            _timer = TIMER_SECOND / 4;

            RGBClass first = InGamePalette[CYCLE_COLOR_START + CYCLE_COLOR_COUNT - 1];
            for (int index = CYCLE_COLOR_START + CYCLE_COLOR_COUNT - 1; index >= CYCLE_COLOR_START; index--) {
                InGamePalette[index] = InGamePalette[index - 1];
            }
            InGamePalette[CYCLE_COLOR_START] = first;

            changed = true;
        }

        /*
        **	If any of the processing functions changed the palette, then this palette must be
        **	passed to the system.
        */
        if (changed) {
            BStart(BENCH_PALETTE);
            InGamePalette.Set();
            //			Set_Palette(InGamePalette);
            BEnd(BENCH_PALETTE);
        }
    }
}

/***********************************************************************************************
 * Call_Back -- Main game maintenance callback routine.                                        *
 *                                                                                             *
 *    This routine handles all the "real time" processing that needs to                        *
 *    occur. This includes palette fading and sound updating. It needs                         *
 *    to be called as often as possible.                                                       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/07/1992 JLB : Created.                                                                 *
 *=============================================================================================*/
void Call_Back(void)
{
    /*
    **	Music and speech maintenance
    */
    if (SampleType) {
        Sound_Callback();
        Theme.AI();
        Speak_AI();
    }

    /*
    **	Network maintenance.
    */
    if (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) {
        IPX_Call_Back();
    }

    /*
    **	Serial game maintenance.
    */
    if (Session.Type == GAME_NULL_MODEM || ((Session.Type == GAME_MODEM) && Session.ModemService)) {
        // NullModem.Service();		ST - 5/7/2019
    }
}

#ifdef NETWORKING
/***********************************************************************************************
 * Check_Spectator_Command -- Leaves the game if a player asks the spectators to.              *
 *                                                                                             *
 *    A player who is still in the game can type "!spec" to make all spectators and defeated   *
 *    players leave, or "!spec name" for one of them.                                          *
 *                                                                                             *
 * INPUT:   text     -- The message that was received.                                         *
 *                                                                                             *
 *          address  -- The address of the player who sent it.                                 *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *=============================================================================================*/
static void Check_Spectator_Command(char const* text, IPXAddressClass& address)
{
    static char const _command[] = "!spec";
    static int _exit_frame = -1; // Prevents leaving twice.
    int const length = sizeof(_command) - 1;

    if (!Spawner.IsClientGame || !PlayerPtr->IsDefeated || strnicmp(text, _command, length) != 0
        || (text[length] != ' ' && text[length] != '\0') || (_exit_frame != -1 && _exit_frame <= Frame)) {
        return;
    }

    bool is_player = false;
    for (int i = 0; i < Ipx.Num_Connections(); i++) {
        int id = Ipx.Connection_ID(i);
        if (address == *Ipx.Connection_Address(id)) {
            HouseClass const* sender = HouseClass::As_Pointer((HousesType)id);
            is_player = sender != NULL && !sender->IsDefeated;
        }
    }
    if (!is_player) {
        return;
    }

    /*
    **	A part of the name is enough.
    */
    char wanted[MAX_MESSAGE_LENGTH];
    char name[MPLAYER_NAME_MAX];
    snprintf(wanted, sizeof(wanted), "%s", text + length);
    snprintf(name, sizeof(name), "%s", PlayerPtr->IniName);
    _strlwr(wanted);
    _strlwr(name);
    char const* who = strtok(wanted, " ");
    if (who == NULL || strstr(name, who) != NULL) {
        _exit_frame = Frame;
        Queue_Exit();
    }
}
#endif

void IPX_Call_Back(void)
{
#ifdef NETWORKING // PG
    Ipx.Service();

    /*
    ** Read packets only if the game is "closed", so we don't steal global
    ** messages from the connection dialogs.
    */
    if (!Session.NetOpen) {
        if (Ipx.Get_Global_Message(&Session.GPacket, &Session.GPacketlen, &Session.GAddress, &Session.GProductID)) {

            if (Session.GProductID == IPXGlobalConnClass::COMMAND_AND_CONQUER0) {

                /*
                **	If this is another player signing off, remove the connection &
                **	mark that player's house as non-human, so the computer will take
                **	it over.
                */
                if (Session.GPacket.Command == NET_SIGN_OFF) {
                    for (int i = 0; i < Ipx.Num_Connections(); i++) {

                        int id = Ipx.Connection_ID(i);

                        if (Session.GAddress == (*Ipx.Connection_Address(id))) {
                            Destroy_Connection(id, 0);
                        }
                    }
                } else {

                    /*
                    **	Process a message from another user.
                    */

                    if (Session.GPacket.Command == NET_MESSAGE) {
                        bool msg_ok = false;

                        Check_Spectator_Command(Session.GPacket.Message.Buf, Session.GAddress);

                        /*
                        ** If NetProtect is set, make sure this message came from within
                        ** this game.
                        */
                        if (!Session.NetProtect) {
                            msg_ok = true;
                        } else {
                            if (Session.GPacket.Message.NameCRC == Compute_Name_CRC(Session.GameName)) {
                                msg_ok = true;
                            } else {
                                msg_ok = false;
                            }
                        }

#ifdef NETWORKING
                        if (Spawner_Is_Muted(Session.GAddress, Session.GPacket.Message.Buf, Session.GPacket.Message.Color)) {
                            msg_ok = false;
                        }
#endif

                        if (msg_ok) {
                            if (!Session.Messages.Concat_Message(Session.GPacket.Name,
                                                                 Session.GPacket.Message.Color,
                                                                 Session.GPacket.Message.Buf,
                                                                 Rule.MessageDelay * TICKS_PER_MINUTE)) {
#ifdef FIXIT_CSII //	checked - ajw 9/28/98
                                if (NewUnitsEnabled && !strncmp(Session.GPacket.Message.Buf, "XECRET UNITS ON ", 15)) {
                                    Session.GPacket.Message.Buf[0] = 'S';
                                    Enable_Secret_Units();
                                }
#endif
                                Session.Messages.Add_Message(Session.GPacket.Name,
                                                             Session.GPacket.Message.Color,
                                                             Session.GPacket.Message.Buf,
                                                             Session.GPacket.Message.Color,
                                                             TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW,
                                                             Rule.MessageDelay * TICKS_PER_MINUTE);

                                Sound_Effect(VOC_INCOMING_MESSAGE);
                            }

                            /*
                            **	Tell the map to do a partial update (just to force the messages
                            **	to redraw).
                            */
                            Map.Flag_To_Redraw(true);

                            /*
                            **	Save this message in our last-message buffer
                            */
                            strcpy(Session.LastMessage, Session.GPacket.Message.Buf);
                        }
                    } else {
                        Process_Global_Packet(&Session.GPacket, &Session.GAddress);
                    }
                }
            }
        }
    }
#endif
}

/***********************************************************************************************
 * Language_Name -- Build filename for current language.                                       *
 *                                                                                             *
 *    This routine attaches a language specific suffix to the base                             *
 *    filename provided. Typical use of this is when loading language                          *
 *    specific files at game initialization time.                                              *
 *                                                                                             *
 * INPUT:   basename -- Base name to append language specific                                  *
 *                      extension to.                                                          *
 *                                                                                             *
 * OUTPUT:  Returns with pointer to completed filename.                                        *
 *                                                                                             *
 * WARNINGS:   The return pointer value is valid only until the next time                      *
 *             this routine is called.                                                         *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/07/1992 JLB : Created.                                                                 *
 *=============================================================================================*/
char const* Language_Name(char const* basename)
{
    static char _fullname[_MAX_FNAME + _MAX_EXT];

    if (!basename)
        return (NULL);

    sprintf(_fullname, "%s.ENG", basename);
    return (_fullname);
}

/***********************************************************************************************
 * Source_From_Name -- Converts ASCII name into SourceType.                                    *
 *                                                                                             *
 *    This routine is used to convert an ASCII name representing a                             *
 *    SourceType into the actual SourceType value. Typically, this is                          *
 *    used when processing the scenario INI file.                                              *
 *                                                                                             *
 * INPUT:   name  -- The ASCII source name to process.                                         *
 *                                                                                             *
 * OUTPUT:  Returns with the SourceType represented by the name                                *
 *          specified.                                                                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   04/17/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
SourceType Source_From_Name(char const* name)
{
    if (name) {
        for (SourceType source = SOURCE_FIRST; source < SOURCE_COUNT; source++) {
            if (stricmp(SourceName[source], name) == 0) {
                return (source);
            }
        }
    }
    return (SOURCE_NONE);
}

/***********************************************************************************************
 * Name_From_Source -- retrieves the name for the given SourceType         						  *
 *                                                                         						  *
 * INPUT:                                                                  						  *
 *		source		SourceType to get the name for															  *
 *                                                                         						  *
 * OUTPUT:                                                                 						  *
 *		name of SourceType																							  *
 *                                                                         						  *
 * WARNINGS:                                                               						  *
 *		none. *
 *                                                                         						  *
 * HISTORY:                                                                						  *
 *   11/15/1994 BR : Created.                                              						  *
 *=============================================================================================*/
char const* Name_From_Source(SourceType source)
{
    if ((unsigned)source < SOURCE_COUNT) {
        return (SourceName[source]);
    }
    return ("None");
}

/***********************************************************************************************
 * Theater_From_Name -- Converts ASCII name into a theater number.                             *
 *                                                                                             *
 *    This routine converts an ASCII representation of a theater and converts it into a        *
 *    matching theater number. If no match was found, then THEATER_NONE is returned.           *
 *                                                                                             *
 * INPUT:   name  -- Pointer to ASCII name to convert.                                         *
 *                                                                                             *
 * OUTPUT:  Returns with the name converted into a theater number.                             *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/01/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
TheaterType Theater_From_Name(char const* name)
{
    TheaterType index;

    if (name) {
        for (index = THEATER_FIRST; index < THEATER_COUNT; index++) {
            if (stricmp(name, Theaters[index].Name) == 0) {
                return (index);
            }
        }
    }
    return (THEATER_NONE);
}

/***********************************************************************************************
 * KN_To_Facing -- Converts a keyboard input number into a facing value.                       *
 *                                                                                             *
 *    This routine determine which compass direction is represented by the keyboard value      *
 *    provided. It is used for map scrolling and other directional control operations from     *
 *    the keyboard.                                                                            *
 *                                                                                             *
 * INPUT:   input -- The KN number to convert.                                                 *
 *                                                                                             *
 * OUTPUT:  Returns with the facing type that the keyboard number represents. If it could      *
 *          not be translated, then FACING_NONE is returned.                                   *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/28/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
FacingType KN_To_Facing(int input)
{
    input &= ~(KN_ALT_BIT | KN_SHIFT_BIT | KN_CTRL_BIT);
    switch (input) {
    case KN_LEFT:
        return (FACING_W);

    case KN_RIGHT:
        return (FACING_E);

    case KN_UP:
        return (FACING_N);

    case KN_DOWN:
        return (FACING_S);

    case KN_UPLEFT:
        return (FACING_NW);

    case KN_UPRIGHT:
        return (FACING_NE);

    case KN_DOWNLEFT:
        return (FACING_SW);

    case KN_DOWNRIGHT:
        return (FACING_SE);

    default:
        break;
    }
    return (FACING_NONE);
}

/*
** Set if the current game frame isn't shown, because a replay is played faster than that.
*/
static bool IsFrameHidden = false;

/***********************************************************************************************
 * Sync_Delay -- Forces the game into a 15 FPS rate.                                           *
 *                                                                                             *
 *    This routine will wait until the timer for the current frame has expired before          *
 *    returning. It is called at the end of every game loop in order to force the game loop    *
 *    to run at a fixed rate.                                                                  *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   This routine will delay an amount of time according to the game speed setting.  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/04/1995 JLB : Created.                                                                 *
 *   03/06/1995 JLB : Fixed.                                                                   *
 *=============================================================================================*/
static void Sync_Delay(void)
{
    if (IsFrameHidden) {
        return;
    }

    /*
    ** Slow down with frame limiter first.
    */
    Frame_Limiter();

    /*
    **	Accumulate the number of 'spare' ticks that are frittered away here.
    */
    SpareTicks += FrameTimer;

    /*
    **	Delay until the frame timer expires. This forces the game loop to be regulated to a
    **	speed controlled by the game options slider.
    */
    while (FrameTimer) {
        Color_Cycle();
        Call_Back();

        if (SpecialDialog == SDLG_NONE) {
            WWMouse->Erase_Mouse(&HidPage, true);
            KeyNumType input = KN_NONE;
            int x, y;
            Map.Input(input, x, y);
            if (input) {
                Keyboard_Process(input);
            }
            Map.Render();
        }

        Frame_Limiter(FL_NONE);

        /*
        **	Legacy LimitCpuUsage (local option, default off): give up a millisecond in the
        **	idle delay loop so the game uses less CPU.
        */
        if (Options.LimitCpuUsage) {
            ms_sleep(1);
        }
    }
    Color_Cycle();
    Call_Back();
}

/***********************************************************************************************
 * Main_Loop -- This is the main game loop (as a single loop).                                 *
 *                                                                                             *
 *    This function will perform one game loop.                                                *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Should the game end?                                                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/01/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
extern void Check_For_Focus_Loss(void);
void Reallocate_Big_Shape_Buffer(void);

bool Main_Loop()
{
    KeyNumType input; // Player input.
    int x;
    int y;
    int framedelay;

    Mono_Set_Cursor(0, 0);

    if (!GameActive)
        return (!GameActive);

    /*
    **	Autosave the mission every AutoSaveInterval seconds when the option is on. The save
    **	itself runs outside the main loop, as a special dialog, and only in a single player
    **	mission that is really being played.
    */
    if (Options.AutoSave && Session.Type == GAME_NORMAL && !Session.Play && !Session.Attract
        && !Spawner.IsActive && PlayerPtr != NULL && SpecialDialog == SDLG_NONE) {
        int interval = Options.AutoSaveInterval * 15; // The game runs at 15 frames per second.
        if (interval > 0 && Frame > 0 && (Frame % interval) == 0) {
            SpecialDialog = SDLG_AUTO_SAVE;
        }
    }

    /*
    ** Call the focus loss handler
    */
    Check_For_Focus_Loss();

    /*
    ** Allocate extra memory for uncompressed shapes as needed
    */
    Reallocate_Big_Shape_Buffer();

#ifndef REMASTER_BUILD
    if (Hold_Replay_Frame()) {
        return (!GameActive);
    }
#endif

    /*
    ** Sync-bug trapping code
    */
    if (Frame >= Session.TrapFrame) {
        Session.Trap_Object();
    }

    //
    // Initialize our AI processing timer
    //
    Session.ProcessTimer = TickCount;

#if 1
    if (Session.TrapCheckHeap) {
        Debug_Trap_Check_Heap = true;
    }
#endif

#ifdef CHEAT_KEYS

    /*
    **	Update the running status debug display.
    */
    Self_Regulate();
#endif

    BStart(BENCH_GAME_FRAME);

    /*
    **	If there is no theme playing, but it looks like one is required, then start one
    **	playing. This is usually the symptom of there being no transition score.
    */
    if (SampleType && Theme.What_Is_Playing() == THEME_NONE) {
        Theme.Queue_Song(THEME_PICK_ANOTHER);
    }

    /*
    **	Setup the timer so that the Main_Loop function processes at the correct rate.
    */
    if (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH
        && Session.CommProtocol == COMM_PROTOCOL_MULTI_E_COMP) {

        //
        // In attract mode, run as fast as possible.
        //
        if (Session.Play && Session.Attract) {
            FrameTimer = 0;
        } else {
#ifdef FIXIT_VERSION_3
            if (!Session.DesiredFrameRate)
                Session.DesiredFrameRate = 60; //	A division by zero was happening (very rare).
#endif
            framedelay = TIMER_SECOND / Session.DesiredFrameRate;
            FrameTimer = framedelay;
        }
    } else {
        FrameTimer = Options.GameSpeed;
    }

    /*
    **	Opt-in render-only frameskip (local option [Options] FrameSkip, default off). When the
    **	previous frame took longer than its budget, nothing is drawn in this pass. Never skip
    **	two renders in a row, and never skip the simulation: input, Logic.AI and the rest of
    **	Main_Loop still run every frame.
    */
    static bool rendered_last_frame = true;
    static auto last_frame_tick = std::chrono::steady_clock::now();
    bool skip_render = false;
    {
        auto now = std::chrono::steady_clock::now();
        long elapsed_ms = long(std::chrono::duration_cast<std::chrono::milliseconds>(now - last_frame_tick).count());
        last_frame_tick = now;
        int budget_ms = int(Options.GameSpeed) * 1000 / 60;
        if (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH
            && Session.CommProtocol == COMM_PROTOCOL_MULTI_E_COMP) {
            budget_ms = (Session.Play && Session.Attract) ? 0 : (Session.DesiredFrameRate ? 1000 / Session.DesiredFrameRate : 60);
        }
        if (Options.FrameSkip && rendered_last_frame && budget_ms > 0 && elapsed_ms > budget_ms + budget_ms / 2) {
            skip_render = true;
        }
        rendered_last_frame = !skip_render;
    }

#ifndef REMASTER_BUILD
    IsFrameHidden = Adjust_Replay_Delay();
#endif

    /*
    **	Update the display, unless we're inside a dialog.
    */
    if (IsFrameHidden) {
        /*
        **	A replay is played faster than it can be shown.
        */
    } else if (!Session.Play || !Session.Attract) {
        if (SpecialDialog == SDLG_NONE && GameInFocus) {
            WWMouse->Erase_Mouse(&HidPage, true);
            Map.Input(input, x, y);
            if (input) {
                Keyboard_Process(input);
            }
            if (!skip_render) {
                Map.Render();
            }
        }
    } else {
        if (!skip_render) {
            Map.Render();
        }
    }

#ifndef SORTDRAW
    /*
    ** Sort the map's ground layer by y-coordinate value.  This is done
    ** outside the IsToRedraw check, for the purposes of game sync'ing
    ** between machines; this way, all machines will sort the Map's
    ** layer in the same way, and any processing done that's based on
    ** the order of this layer will remain in sync.
    */
    DisplayClass::Layer[LAYER_GROUND].Sort();
#endif

    /*
    ** Start a pending time quake here and not in the caller. The dialogs call Main_Loop too, and
    ** a player with an open dialog must see the same quakes as the other players.
    */
#ifdef FIXIT_CSII //	checked - ajw 9/28/98
    if (Rule.CombatPorts.MultipleTimeQuakes) {
        TimeQuakeCount = PendingTimeQuakeCount;
        for (int qi = 0; qi < TimeQuakeCount; qi++) {
            TimeQuakeCenters[qi] = PendingTimeQuakeCenters[qi];
        }
        PendingTimeQuakeCount = 0;
    }
    TimeQuake = PendingTimeQuake;
    PendingTimeQuake = false;
#else
    TimeQuake = false;
#endif

    /*
    **	AI logic operations are performed here.
    */
    Logic.AI();
    TimeQuake = false;
#ifdef FIXIT_CSII //	checked - ajw 9/28/98
    if (Rule.CombatPorts.MultipleTimeQuakes) {
        TimeQuakeCount = 0;
    }
    if (!PendingTimeQuake) {
        TimeQuakeCenter = 0;
    }
#endif

    /*
    **	Manage the inter-player message list.  If Manage() returns true, it means
    **	a message has expired & been removed, and the entire map must be updated.
    */
#ifdef NETWORKING
    Check_Message_Recipient();
#endif
    if (Session.Messages.Manage()) {
        HiddenPage.Clear();
        Map.Flag_To_Redraw(true);
    }

    //
    // Measure how long it took to process the AI
    //
    Session.ProcessTicks += (TickCount - Session.ProcessTimer);
    Session.ProcessFrames++;

    /*
    **	Process all commands that are ready to be processed.
    */
    Queue_AI();

    /*
    **	Keep track of elapsed time in the game.
    */
    Score.ElapsedTime += TIMER_SECOND / TICKS_PER_SECOND;

    Call_Back();

    /*
    ** Write the statistics before the score screen, in case the player closes the game there.
    */
    if (PlayerWins || PlayerLoses) {
        Spawner.Write_Statistics();
    }

#ifndef REMASTER_BUILD
    /*
    **	A replay ends with its scenario.
    */
    if (Is_Replay_Controlled() && (PlayerWins || PlayerLoses || PlayerRestarts)) {
        End_Replay();
        return (!GameActive);
    }
#endif

    /*
    **	Check for player wins or loses according to global event flag.
    */
    if (PlayerWins) {
        WWMouse->Erase_Mouse(&HidPage, true);
        PlayerLoses = false;
        PlayerWins = false;
        PlayerRestarts = false;
        Map.Help_Text(TXT_NONE);
        Set_Video_Cursor_Clip(false);
        Do_Win();
        Set_Video_Cursor_Clip(true);
        return (!GameActive);
    }
    if (PlayerLoses) {
        WWMouse->Erase_Mouse(&HidPage, true);
        PlayerWins = false;
        PlayerLoses = false;
        PlayerRestarts = false;
        Map.Help_Text(TXT_NONE);
        Set_Video_Cursor_Clip(false);
        Do_Lose();
        Set_Video_Cursor_Clip(true);
        return (!GameActive);
    }
    if (PlayerRestarts) {
        WWMouse->Erase_Mouse(&HidPage, true);
        PlayerWins = false;
        PlayerLoses = false;
        PlayerRestarts = false;
        Map.Help_Text(TXT_NONE);
        Set_Video_Cursor_Clip(false);
        Do_Restart();
        Set_Video_Cursor_Clip(true);
        return (!GameActive);
    }

#ifdef FIXIT_VERSION_3 //	Stalemate games.
    if (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH && Session.Players.Count() == 2
        && Scen.bLocalProposesDraw && Scen.bOtherProposesDraw) {
        //	End game in a draw.
        WWMouse->Erase_Mouse(&HidPage, true);
        Map.Help_Text(TXT_NONE);
        Set_Video_Cursor_Clip(false);
        Do_Draw();
        Set_Video_Cursor_Clip(true);
        return (!GameActive);
    }
#endif

    /*
    **	The frame logic has been completed. Increment the frame
    **	counter.
    */
    Frame++;

    /*
    ** Is there a memory trasher altering the map??
    */
    if (Debug_Check_Map) {
        if (!Map.Validate()) {
            if (WWMessageBox().Process(TEXT_MAP_ERROR, TEXT_STOP, TEXT_CONTINUE) == 0) {
                GameActive = 0;
            }
            Map.Validate(); // give debugger a chance to catch it
        }
    }

#if (0) // ST - 5/8/2019
    if (Debug_MotionCapture) {
        static void** _array = 0;
        static int _sequence = 0;
        static int _seqsize = Rule.MovieTime * TICKS_PER_MINUTE;

        if (_array == NULL) {
            _array = new void*[_seqsize];
            memset(_array, '\0', _seqsize * sizeof(void*));
        }

        if (_array == NULL) {
            Debug_MotionCapture = false;
        }

        static GraphicBufferClass temp_page(
            SeenBuff.Get_Width(), SeenBuff.Get_Height(), NULL, SeenBuff.Get_Width() * SeenBuff.Get_Height());

        int size = SeenBuff.Get_Width() * SeenBuff.Get_Height();

        if (_sequence < _seqsize) {
            if (_array[_sequence] == NULL) {
                _array[_sequence] = new char[size];
            }

            if (_array[_sequence] != NULL) {
                SeenBuff.Blit(temp_page);
                memmove(_array[_sequence], temp_page.Get_Buffer(), size);
            }
            _sequence++;

        } else {
            Debug_MotionCapture = false;

            CDFileClass file;
            file.Cache(200000);
            char filename[30];

            for (int index = 0; index < _sequence; index++) {
                memmove(temp_page.Get_Buffer(), _array[index], size);
                sprintf(filename, "cap%04d.pcx", index);
                file.Set_Name(filename);

                Write_PCX_File(file, temp_page, &GamePalette);
            }

            _sequence = 0;
        }
    }
#endif
    BEnd(BENCH_GAME_FRAME);

    Sync_Delay();
    return (!GameActive);
}

#ifndef REMASTER_BUILD
/***********************************************************************************************
 * MixFileHandler -- Handles VQ file access.                                                   *
 *                                                                                             *
 *    This routine is called from the VQ player when it needs to access the source file. By    *
 *    using this routine it is possible to virtualize the file system.                         *
 *                                                                                             *
 * INPUT:   vqa   -- Pointer to the VQA handle for this animation.                             *
 *                                                                                             *
 *          action-- The requested action to perform.                                          *
 *                                                                                             *
 *          buffer-- Optional buffer pointer as needed by the type of action.                  *
 *                                                                                             *
 *          nbytes-- The number of bytes (if needed) for this operation.                       *
 *                                                                                             *
 * OUTPUT:  Returns a value consistent with the action requested.                              *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/04/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int MixFileHandler(VQAHandle* vqa, int action, void* buffer, int nbytes)
{
    CCFileClass* file;
    int error;

    file = (CCFileClass*)vqa->VQAio;

    /*
    **	Perform the action specified by the stream command.
    */
    switch (action) {

    /*
    ** VQACMD_READ means read NBytes from the stream and place it in the
    ** memory pointed to by Buffer.
    **
    ** Any error code returned will be remapped by VQA library into
    ** VQAERR_READ.
    */
    case VQACMD_READ:
        error = (file->Read(buffer, (unsigned short)nbytes) != (unsigned short)nbytes);
        break;

    /*
    **	VQACMD_WRITE is analogous to VQACMD_READ.
    **
    ** Writing is not allowed to the VQA file, VQA library will remap the
    ** error into VQAERR_WRITE.
    */
    case VQACMD_WRITE:
        error = 1;
        break;

    /*
    **	VQACMD_SEEK asks that you perform a seek relative to the current
    ** position. NBytes is a signed number, indicating seek direction
    ** (positive for forward, negative for backward). Buffer has no meaning
    ** here.
    **
    ** Any error code returned will be remapped by VQA library into
    ** VQAERR_SEEK.
    */
    case VQACMD_SEEK:
        error = (file->Seek(nbytes, SEEK_CUR) == -1);
        break;

    /*
    **	VQACMD_OPEN asks that you open your stream for access.
    */
    case VQACMD_OPEN:
        file = new CCFileClass((char*)buffer);

        if (file != NULL && file->Is_Available()) {
            error = file->Open((char*)buffer, READ);

            if (error != -1) {
                vqa->VQAio = (void*)file;
                error = 0;
            } else {
                delete file;
                file = 0;
                error = 1;
            }
        } else {
            error = 1;
        }
        break;

    case VQACMD_CLOSE:
        file->Close();
        delete file;
        file = 0;
        vqa->VQAio = 0;
        error = 0;
        break;

    /*
    **	VQACMD_INIT means to prepare your stream for reading. This is used for
    ** certain streams that can't be read immediately upon opening, and need
    ** further preparation. This operation is allowed to fail; the error code
    ** will be returned directly to the client.
    */
    case VQACMD_INIT:

    /*
    **	IFFCMD_CLEANUP means to terminate the transaction with the associated
    ** stream. This is used for streams that can't simply be closed. This
    ** operation is not allowed to fail; any error returned will be ignored.
    */
    case VQACMD_CLEANUP:
        error = 0;
        break;

    default:
        error = 0;
        break;
    }

    return (error);
}
#endif

void Rebuild_Interpolated_Palette(unsigned char* interpal)
{
    for (int y = 0; y < 255; y++) {
        for (int x = y + 1; x < 256; x++) {
            *(interpal + (y * 256 + x)) = *(interpal + (x * 256 + y));
        }
    }
}

unsigned char* InterpolatedPalettes[100];
bool PalettesRead;
unsigned PaletteCounter;

/***********************************************************************************************
 * Load_Interpolated_Palettes -- Loads in any precalculated palettes for hires VQs             *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Name of palette file                                                              *
 *                                                                                             *
 * OUTPUT:   Number of palettes loaded                                                         *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    5/7/96 9:49AM ST : Created                                                               *
 *=============================================================================================*/
int Load_Interpolated_Palettes(char const* filename, bool add)
{
    int num_palettes = 0;
    int i;
    int start_palette;

    if (!InterpolationTable) {
        /* DOSMode should not interpolate anything. Don't allocate memory.  */
        return 0;
    }

    PalettesRead = false;
    CCFileClass file(filename);

    if (!add) {
        for (i = 0; i < ARRAY_SIZE(InterpolatedPalettes); i++) {
            InterpolatedPalettes[i] = NULL;
        }
        start_palette = 0;
    } else {
        for (start_palette = 0; start_palette < ARRAY_SIZE(InterpolatedPalettes); start_palette++) {
            if (!InterpolatedPalettes[start_palette])
                break;
        }
    }

    /*
    **	Hack another interpolated palette if the requested one is
    **	not present.
    */
    if (!file.Is_Available()) {
        file.Set_Name("AAGUN.VQP");
    }

    if (file.Is_Available()) {

        file.Open(READ);
        file.Read(&num_palettes, 4);
        num_palettes = le32toh(num_palettes);

        for (i = 0; i < num_palettes; i++) {
            InterpolatedPalettes[i + start_palette] = (unsigned char*)malloc(65536);
            memset(InterpolatedPalettes[i + start_palette], 0, 65536);
            for (int y = 0; y < 256; y++) {
                file.Read(InterpolatedPalettes[i + start_palette] + y * 256, y + 1);
            }

            Rebuild_Interpolated_Palette(InterpolatedPalettes[i + start_palette]);
        }

        PalettesRead = true;
        file.Close();
    }
    PaletteCounter = 0;
    return (num_palettes);
}

void Free_Interpolated_Palettes(void)
{
    if (!InterpolationTable) {
        /* DOSMode should not interpolate anything.  */
        return;
    }

    for (int i = 0; i < ARRAY_SIZE(InterpolatedPalettes); i++) {
        if (InterpolatedPalettes[i]) {
            free(InterpolatedPalettes[i]);
            InterpolatedPalettes[i] = NULL;
        }
    }
}

/***********************************************************************************************
 * Play_Movie -- Plays a VQ movie.                                                             *
 *                                                                                             *
 *    Use this routine to play a VQ movie. It will dispatch the specified movie to the         *
 *    VQ player. The routine will not return until the movie has finished playing.             *
 *                                                                                             *
 * INPUT:   name  -- The name of the movie file (sans ".VQA").                                 *
 *                                                                                             *
 *          theme -- The identifier for an optional theme that should be played in the         *
 *                   background while this VQ plays.                                           *
 *                                                                                             *
 *          clrscrn -- 'true' if to clear the screen when the movie is over                    *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/19/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
extern void Suspend_Audio_Thread(void);
extern void Resume_Audio_Thread(void);

#ifdef MOVIE640
extern GraphicBufferClass VQ640;
#endif

extern void Play_Movie_GlyphX(const char* movie_name, ThemeType theme, bool immediate);

void Play_Movie(char const* name, ThemeType theme, bool clrscrn, bool immediate)
{
#ifdef REMASTER_BUILD
    if (strcmp(name, "x") == 0 || strcmp(name, "X") == 0) {
        return;
    }

    Play_Movie_GlyphX(name, theme, immediate);
    return;
#else

#ifdef CHEAT_KEYS
//	Mono_Printf("Movie: %s\n", name);
#endif // CHEAT_KEYS
    /*
    ** Don't play movies while a replay is seeking
    */
    if (Is_Replay_Seeking()) {
        return;
    }
    Map.Hide_Zoom_Layer();
#ifdef CHEAT_KEYS
//	Mono_Printf("A\n");
#endif // CHEAT_KEYS
    /*
    ** Don't play movies in multiplayer mode
    */
    if (Session.Type != GAME_NORMAL) {
        return;
    }
#ifdef CHEAT_KEYS
// Mono_Printf("b\n");
#endif // CHEAT_KEYS

    if (name) {
        char fullname[_MAX_FNAME + _MAX_EXT];
        _makepath(fullname, NULL, NULL, name, ".VQA");
        char palname[_MAX_FNAME + _MAX_EXT];
        _makepath(palname, NULL, NULL, name, ".VQP");
#ifdef CHEAT_KEYS
//			Mono_Set_Cursor(0, 0);Mono_Printf("[%s]", fullname);
#endif

        if (!CCFileClass(fullname).Is_Available()) {
#ifdef CHEAT_KEYS
//		 Mono_Printf("fullname: %s\n", fullname);
#endif // CHEAT_KEYS
            return;
        }
        /*
        **	Reset the anim control structure.
        */
        Anim_Init();

        /*
        **	Prepare to play a movie. First hide the mouse and stop any score that is playing.
        **	While the score (if any) is fading to silence, fade the palette to black as well.
        **	When the palette has finished fading, wait until the score has finished fading
        **	before launching the movie.
        */
        Hide_Mouse();
        Theme.Queue_Song(theme);
        if (PreserveVQAScreen == 0 && !clrscrn) {
            BlackPalette.Set(FADE_PALETTE_MEDIUM);
            VisiblePage.Clear();
            BlackPalette.Adjust(0x08, WhitePalette);
            BlackPalette.Set();
            BlackPalette.Adjust(0xFF);
            BlackPalette.Set();
        }
        PreserveVQAScreen = 0;
        Keyboard->Clear();

        VQAHandle* vqa = NULL;

#ifdef MOVIE640
        if (IsVQ640) {
            AnimControl.ImageWidth = 640;
            AnimControl.ImageHeight = 400;
            AnimControl.ImageBuf = (unsigned char*)VQ640.Get_Offset();
        } else {
            AnimControl.ImageWidth = 320;
            AnimControl.ImageHeight = 200;
            AnimControl.ImageBuf = (unsigned char*)SysMemPage.Get_Offset();
        }
#endif

        if (!Debug_Quiet && Get_Digi_Handle() != -1) {
            AnimControl.OptionFlags |= VQAOPTF_AUDIO;
        } else {
            AnimControl.OptionFlags &= ~VQAOPTF_AUDIO;
        }

        if ((vqa = VQA_Alloc()) != NULL) {
            VQA_Init(vqa, MixFileHandler);

            if (VQA_Open(vqa, fullname, &AnimControl) == 0) {
                Brokeout = false;
// Suspend_Audio_Thread();
#ifdef MOVIE640
                if (!IsVQ640) {
                    Load_Interpolated_Palettes(palname);
                }
#else
                Load_Interpolated_Palettes(palname);
#endif
                // Set_Palette(BlackPalette);
                SysMemPage.Clear();
                InMovie = true;
                VQA_Play(vqa, VQAMODE_RUN);
                VQA_Close(vqa);
                // Resume_Audio_Thread();
                InMovie = false;
#ifdef MOVIE640
                if (!IsVQ640) {
                    Free_Interpolated_Palettes();
                }
#else
                Free_Interpolated_Palettes();
#endif
                IsVQ640 = false;
                Set_Primary_Buffer_Format();

                /*
                **	Any movie that ends prematurely must have the screen
                **	cleared to avoid any unexpected palette glitches.
                */
                if (Brokeout) {
                    clrscrn = true;
                    VisiblePage.Clear();
                    Brokeout = false;
                }
            } else {
#ifndef NDEBUG
                bool error = true;
                assert(error);
#endif
            }

            VQA_Free(vqa);
        } else {
            assert(vqa != NULL);
        }
#ifdef CHEAT_KEYS
// Mono_Printf("d");
#endif // CHEAT_KEYS
        /*
        **	Presume that the screen is left in a garbage state as well as the palette
        **	being in an unknown condition. Recover from this by clearing the screen and
        **	forcing the palette to black.
        */
        if (clrscrn) {
            VisiblePage.Clear();
            BlackPalette.Adjust(0x08, WhitePalette);
            BlackPalette.Set();
            BlackPalette.Adjust(0xFF);
            BlackPalette.Set();
        }
        Show_Mouse();
    }
#endif
}

void Play_Movie(VQType name, ThemeType theme, bool clrscrn, bool immediate)
{
    if (name != VQ_NONE) {
        if (name == VQ_REDINTRO && RESFACTOR != 1) {
            IsVQ640 = true;
        }
        Play_Movie(VQName[name], theme, clrscrn, immediate);
        IsVQ640 = false;
    }
}

/***********************************************************************************************
 * Unselect_All -- Causes all selected objects to become unselected.                           *
 *                                                                                             *
 *    This routine will unselect all objects that are currently selected.                      *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void Unselect_All(void)
{
    // while (CurrentObject.Count()) {
    //	CurrentObject[0]->Unselect();
    //}

    // Added some error handling incase there was an issue removing the object - JAS 6/28/2019
    while (CurrentObject.Count()) {

        int count_before = CurrentObject.Count();
        CurrentObject[0]->Unselect();

        if (count_before <= CurrentObject.Count()) {
            GlyphX_Debug_Print("Unselect_All failed to remove an object");
            CurrentObject.Delete(CurrentObject[0]);
        }
    }
    // End of change - JAS 6/28/2019
}

void Unselect_All_Except(ObjectClass* object)
{
    int index = 0;
    while (index < CurrentObject.Count()) {

        if (CurrentObject[index] == object) {
            index++;
            continue;
        }

        int count_before = CurrentObject.Count();
        CurrentObject[index]->Unselect();

        if (count_before <= CurrentObject.Count()) {
            GlyphX_Debug_Print("Unselect_All failed to remove an object");
            CurrentObject.Delete(CurrentObject[index]);
        }
    }
}

/***********************************************************************************************
 * Fading_Table_Name -- Builds a theater specific fading table name.                           *
 *                                                                                             *
 *    This routine builds a standard fading table name. This name is dependant on the theater  *
 *    being played, since each theater has its own palette.                                    *
 *                                                                                             *
 * INPUT:   base  -- The base name of this fading table. The base name can be no longer than   *
 *                   seven characters.                                                         *
 *                                                                                             *
 *          theater  -- The theater that this fading table is specific to.                     *
 *                                                                                             *
 * OUTPUT:  Returns with a pointer to the constructed fading table filename. This pointer is   *
 *          valid until this function is called again.                                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
char const* Fading_Table_Name(char const* base, TheaterType theater)
{
    static char _buffer[_MAX_FNAME + _MAX_EXT];
    char root[_MAX_FNAME];

    sprintf(root, "%1.1s%s", Theaters[theater].Root, base);
    _makepath(_buffer, NULL, NULL, root, ".MRF");
    return (_buffer);
}

/***********************************************************************************************
 * Get_Radar_Icon -- Builds and alloc a radar icon from a shape file                           *
 *                                                                                             *
 * INPUT:      void const * shapefile - pointer to a key framed shapefile                      *
 *             int shapenum          - shape to extract from shapefile                         *
 *                                                                                             *
 * OUTPUT:     void const *           - 3/3 icon set of shape from file                        *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   04/12/1995 PWG : Created.                                                                 *
 *   05/10/1995 JLB : Handles a null shapefile pointer.                                        *
 *=============================================================================================*/
void const* Get_Radar_Icon(void const* shapefile, int shapenum, int frames, int zoomfactor)
{
    static int _offx[] = {0, 0, -1, 1, 0, -1, 1, -1, 1};
    static int _offy[] = {0, 0, -1, 1, 0, -1, 1, -1, 1};
    int lp, framelp;
    char pixel;

    char* retval = NULL;
    char* buffer = NULL;

    /*
    **	If there is no shape file, then there can be no radar icon imagery.
    */
    if (!shapefile)
        return (NULL);

#if (0)
    CCPalette.Set();
    Set_Logic_Page(SeenBuff);
    CC_Draw_Shape(shapefile, shapenum, 64, 64, WINDOW_MAIN, SHAPE_WIN_REL);
#endif

    /*
    ** Get the pixel width and height of the frame we built.  This will
    ** be used to extract icons and build pixels.
    */
    int pixel_width = Get_Build_Frame_Width(shapefile);
    int pixel_height = Get_Build_Frame_Height(shapefile);

    /*
    ** Find the width and height in icons, adjust these by half an
    ** icon because the artists may be sloppy and miss the edge of an
    ** icon one way or the other.
    */
    int icon_width = (pixel_width + 12) / 24;
    int icon_height = (pixel_height + 12) / 24;

    /*
    ** If we have been told to build as many frames as possible, then
    ** find out how many frames there are to build.
    */
    if (frames == -1)
        frames = Get_Build_Frame_Count(shapefile);

    /*
    ** Allocate a position to store our icons.  If the alloc fails then
    ** we don't add these icons to the set.
    **/
    buffer = new char[(icon_width * icon_height * 9 * frames) + 2];
    if (!buffer)
        return (NULL);

    /*
    ** Save off the return value so that we can return it to the calling
    ** function.
    */
    retval = (char*)buffer;
    *buffer++ = (char)icon_width;
    *buffer++ = (char)icon_height;
    int val = 24 / zoomfactor;

    for (framelp = 0; framelp < frames; framelp++) {
        /*
        ** Build the current frame.  If the frame can not be built then we
        ** just need to skip past this set of icons and try to build the
        ** next frame.
        */
        void* ptr;
        if ((ptr = (void*)(Build_Frame(shapefile, shapenum + framelp, SysMemPage.Get_Buffer()))) != NULL) {
            ptr = Get_Shape_Header_Data(ptr);

            /*
            ** Loop through the icon width and the icon height building icons
            ** into the buffer pointer.  When the getx or gety falls outside of
            ** the width and height of the shape, just insert transparent pixels.
            */
            for (int icony = 0; icony < icon_height; icony++) {
                for (int iconx = 0; iconx < icon_width; iconx++) {
                    for (int y = 0; y < zoomfactor; y++) {
                        for (int x = 0; x < zoomfactor; x++) {
                            int getx = (iconx * 24) + (x * val) + (zoomfactor / 2);
                            int gety = (icony * 24) + (y * val) + (zoomfactor / 2);
                            if ((getx < pixel_width) && (gety < pixel_height)) {
                                for (lp = 0; lp < 9; lp++) {
                                    pixel =
                                        *(char*)((char*)ptr + ((gety - _offy[lp]) * pixel_width) + getx - _offx[lp]);
                                    if (pixel == LTGREEN)
                                        pixel = 0;
                                    if (pixel) {
                                        break;
                                    }
                                }
                                *buffer++ = pixel;
                            } else {
                                *buffer++ = 0;
                            }
                        }
                    }
                }
            }
        } else {
            buffer += icon_width * icon_height * 9;
        }
    }
    return (retval);
}

extern void DLL_Draw_Intercept(int shape_number,
                               int x,
                               int y,
                               int width,
                               int height,
                               int flags,
                               const ObjectClass* object,
                               DirType rotation,
                               long scale,
                               const char* shape_file_name,
                               char override_owner);
extern void DLL_Draw_Pip_Intercept(const ObjectClass* object, int pip);
void CC_Draw_Shape(void const* shapefile,
                   int shapenum,
                   int x,
                   int y,
                   WindowNumberType window,
                   ShapeFlags_Type flags,
                   void const* fadingdata,
                   void const* ghostdata,
                   DirType rotation);

void CC_Draw_Shape(const ObjectClass* object,
                   void const* shapefile,
                   int shapenum,
                   int x,
                   int y,
                   WindowNumberType window,
                   ShapeFlags_Type flags,
                   void const* fadingdata,
                   void const* ghostdata,
                   DirType rotation,
                   long virtualscale,
                   int width,
                   int height)
{
#ifdef REMASTER_BUILD
    if (window == WINDOW_VIRTUAL) {
        if (width == 0)
            width = Get_Build_Frame_Width(shapefile);
        if (height == 0)
            height = Get_Build_Frame_Height(shapefile);
        DLL_Draw_Intercept(shapenum, x, y, width, height, (int)flags, object, rotation, virtualscale, NULL, HOUSE_NONE);
        return;
    }
#endif
    CC_Draw_Shape(shapefile, shapenum, x, y, window, flags, fadingdata, ghostdata, rotation);
}

void CC_Draw_Shape(const ObjectClass* object,
                   const char* shape_file_name,
                   void const* shapefile,
                   int shapenum,
                   int x,
                   int y,
                   WindowNumberType window,
                   ShapeFlags_Type flags,
                   void const* fadingdata,
                   void const* ghostdata,
                   DirType rotation,
                   long virtualscale,
                   char override_owner)
{
#ifdef REMASTER_BUILD
    if (window == WINDOW_VIRTUAL) {
        int width = Get_Build_Frame_Width(shapefile);
        int height = Get_Build_Frame_Height(shapefile);
        DLL_Draw_Intercept(
            shapenum, x, y, width, height, (int)flags, object, rotation, virtualscale, shape_file_name, override_owner);
        return;
    }
#endif
    CC_Draw_Shape(shapefile, shapenum, x, y, window, flags, fadingdata, ghostdata, rotation);
}

void CC_Draw_Pip(const ObjectClass* object,
                 void const* shapefile,
                 int shapenum,
                 int x,
                 int y,
                 WindowNumberType window,
                 ShapeFlags_Type flags,
                 void const* fadingdata,
                 void const* ghostdata,
                 DirType rotation)
{
#ifdef REMASTER_BUILD
    if (window == WINDOW_VIRTUAL) {
        DLL_Draw_Pip_Intercept(object, shapenum);
        return;
    }
#endif
    CC_Draw_Shape(shapefile, shapenum, x, y, window, flags, fadingdata, ghostdata, rotation);
}

/***********************************************************************************************
 * CC_Draw_Shape -- Custom draw shape handler.                                                 *
 *                                                                                             *
 *    All draw shape calls will route through this function. It handles all draws for          *
 *    C&C. Such draws always occur to the logical page and assume certain things about         *
 *    the parameters passed.                                                                   *
 *                                                                                             *
 * INPUT:   shapefile   -- Pointer to the shape data file. This data file contains all the     *
 *                         embedded shapes.                                                    *
 *                                                                                             *
 *          shapenum    -- The shape number within the shapefile that will be drawn.           *
 *                                                                                             *
 *          x,y         -- The pixel coordinates to draw the shape.                            *
 *                                                                                             *
 *          window      -- The clipping window to use.                                         *
 *                                                                                             *
 *          flags       -- The custom draw shape flags. This controls how the parameters       *
 *                         are used (if any).                                                  *
 *                                                                                             *
 *          fadingdata  -- If SHAPE_FADING is desired, then this points to the fading          *
 *                         data table.                                                         *
 *                                                                                             *
 *          ghostdata   -- If SHAPE_GHOST is desired, then this points to the ghost remap      *
 *                         table.                                                              *
 *                                                                                             *
 *          rotation    -- Rotation to apply to the shape (DIR_N = no rotation at all).        *
 *                                                                                             *
 *          scale       -- 24.8 fixed point scale factor.                                      *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   02/21/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void CC_Draw_Shape(void const* shapefile,
                   int shapenum,
                   int x,
                   int y,
                   WindowNumberType window,
                   ShapeFlags_Type flags,
                   void const* fadingdata,
                   void const* ghostdata,
                   DirType rotation)
{
    int predoffset;
    uintptr_t shape_pointer;

    /*
    ** Special kludge for E3 to prevent crashes
    */
    if ((flags & SHAPE_GHOST) && (!ghostdata)) {
        ghostdata = DisplayClass::SpecialGhost;
    }
    if ((flags & SHAPE_FADING) && (!fadingdata)) {
        fadingdata = DisplayClass::FadingShade;
    }

    static unsigned char* _xbuffer = 0;

    if (!_xbuffer) {
        _xbuffer = new unsigned char[SHAPE_BUFFER_SIZE];
    }

    if (shapefile != NULL && shapenum != -1) {

        int width = Get_Build_Frame_Width(shapefile);
        int height = Get_Build_Frame_Height(shapefile);

#ifdef NEVER
        /*
        **	Perform a quick clip check against the destination rectangle.
        */
        if (flags & SHAPE_CENTER) {
            if (x - width / 2 >= WindowList[window][WINDOWWIDTH])
                return;
            if (y - width / 2 >= WindowList[window][WINDOWHEIGHT])
                return;
            if (x + width / 2 < 0)
                return;
            if (y + height / 2 < 0)
                return;

        } else {
            if (x >= WindowList[window][WINDOWWIDTH])
                return;
            if (y >= WindowList[window][WINDOWHEIGHT])
                return;
            if (x + width < 0)
                return;
            if (y + height < 0)
                return;
        }
#endif

        /*
        ** In WIn95, build shape returns a pointer to the shape not its size
        */
        shape_pointer = Build_Frame(shapefile, shapenum, _ShapeBuffer);
        if (shape_pointer) {
            GraphicViewPortClass draw_window(LogicPage->Get_Graphic_Buffer(),
                                             WindowList[window][WINDOWX] + LogicPage->Get_XPos(),
                                             WindowList[window][WINDOWY] + LogicPage->Get_YPos(),
                                             WindowList[window][WINDOWWIDTH],
                                             WindowList[window][WINDOWHEIGHT]);
            unsigned char* buffer = (unsigned char*)shape_pointer; // Get_Shape_Header_Data((void*)shape_pointer);

            UseOldShapeDraw = false;
            /*
            **	Rotation handler.
            */
            if (rotation != DIR_N) {

                /*
                ** Get the raw shape data without the new header and flag to use the old shape drawing
                */
                UseOldShapeDraw = true;
                buffer = (unsigned char*)Get_Shape_Header_Data((void*)shape_pointer);
                BitmapClass bm(width, height, buffer);
                width *= 2;
                height *= 2;
                memset(_xbuffer, '\0', SHAPE_BUFFER_SIZE);
                GraphicBufferClass gb(width, height, _xbuffer);
                TPoint2D pt(width / 2, height / 2);

                gb.Scale_Rotate(bm, pt, 0x0100, (256 - (rotation - 64)));
                buffer = _xbuffer;
            }

            /*
            **	Special shadow drawing code (used for aircraft and bullets).
            */
            if ((flags & (SHAPE_FADING | SHAPE_PREDATOR)) == (SHAPE_FADING | SHAPE_PREDATOR)) {
                flags = flags & ~(SHAPE_FADING | SHAPE_PREDATOR);
                flags = flags | SHAPE_GHOST;
                ghostdata = DisplayClass::SpecialGhost;
            }

            predoffset = Frame;

            if (x > WindowList[window][WINDOWWIDTH] >> 1) {
                predoffset = -predoffset;
            }

            if (draw_window.Lock()) {
                if ((flags & (SHAPE_GHOST | SHAPE_FADING)) == (SHAPE_GHOST | SHAPE_FADING)) {
                    Buffer_Frame_To_Page(x,
                                         y,
                                         width,
                                         height,
                                         buffer,
                                         draw_window,
                                         flags | SHAPE_TRANS,
                                         ghostdata,
                                         fadingdata,
                                         1,
                                         predoffset);
                } else {
                    if (flags & SHAPE_FADING) {
                        Buffer_Frame_To_Page(
                            x, y, width, height, buffer, draw_window, flags | SHAPE_TRANS, fadingdata, 1, predoffset);
                    } else {
                        if (flags & SHAPE_PREDATOR) {
                            Buffer_Frame_To_Page(
                                x, y, width, height, buffer, draw_window, flags | SHAPE_TRANS, predoffset);
                        } else {
                            Buffer_Frame_To_Page(
                                x, y, width, height, buffer, draw_window, flags | SHAPE_TRANS, ghostdata, predoffset);
                        }
                    }
                }
                draw_window.Unlock();
            }
        }
    }
}

/***********************************************************************************************
 * Shape_Dimensions -- Determine the minimum rectangle for the shape.                          *
 *                                                                                             *
 *    This routine will calculate (using brute forced) the minimum rectangle that will         *
 *    enclose the pixels of the shape. This rectangle will be relative to the upper left       *
 *    corner of the maximum shape size. By using this minimum rectangle, it is possible to     *
 *    greatly optimize the map 'dirty rectangle' logic.                                        *
 *                                                                                             *
 * INPUT:   shapedata   -- Pointer to the shape data block.                                    *
 *                                                                                             *
 *          shapenum    -- The shape number to examine. Each shape would have a different      *
 *                         dimension rectangle.                                                *
 *                                                                                             *
 * OUTPUT:  Returns with the rectangle that encloses the shape.                                *
 *                                                                                             *
 * WARNINGS:   This routine uses brute force and is slow. It is presumed that the results      *
 *             will be cached for subsiquent reuse.                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/22/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
Rect const Shape_Dimensions(void const* shapedata, int shapenum)
{
    Rect rect;

    if (shapedata == NULL || shapenum < 0 || shapenum > Get_Build_Frame_Count(shapedata)) {
        return (rect);
    }

    char* shape;
    void* sh = (void*)Build_Frame(shapedata, shapenum, _ShapeBuffer);
    if (sh == NULL)
        return (rect);
    //	shape = (char *)sh;
    shape = (char*)Get_Shape_Header_Data(sh);

    int width = Get_Build_Frame_Width(shapedata);
    int height = Get_Build_Frame_Height(shapedata);

    rect.X = 0;
    rect.Y = 0;
    int xlimit = width - 1;
    int ylimit = height - 1;

    /*
    **	Find top edge of the shape.
    */
    for (int y = 0; y <= ylimit; y++) {
        for (int x = 0; x <= xlimit; x++) {
            if (shape[y * width + x] != 0) {
                rect.Y = y;
                rect.X = x;
                y = ylimit + 1;
                break;
            }
        }
    }

    /*
    **	Find bottom edge of the shape.
    */
    for (int y = ylimit; y >= rect.Y; y--) {
        for (int x = xlimit; x >= 0; x--) {
            if (shape[y * width + x] != 0) {
                rect.Height = (y - rect.Y) + 1;
                xlimit = x;
                y = rect.Y - 1;
                break;
            }
        }
    }

    /*
    **	Find left edge of the shape.
    */
    for (int x = 0; x < rect.X; x++) {
        for (int y = rect.Y; y < rect.Y + rect.Height; y++) {
            if (shape[y * width + x] != 0) {
                rect.X = x;
                x = rect.X;
                break;
            }
        }
    }

    /*
    **	Find the right edge of the shape.
    */
    for (int x = width - 1; x >= xlimit; x--) {
        for (int y = rect.Y; y < rect.Y + rect.Height; y++) {
            if (shape[y * width + x] != 0) {
                rect.Width = (x - rect.X) + 1;
                x = xlimit - 1;
                break;
            }
        }
    }

    /*
    **	Normalize the rectangle around the center of the shape.
    */
    rect.X -= width / 2;
    rect.Y -= height / 2;

    /*
    **	Return with the minimum rectangle that encloses the shape.
    */
    return (rect);
}

/***********************************************************************************************
 * Fetch_Techno_Type -- Convert type and ID into TechnoTypeClass pointer.                      *
 *                                                                                             *
 *    This routine will convert the supplied RTTI type number and the ID value into a valid    *
 *    TechnoTypeClass pointer. If there is an error in conversion, then NULL is returned.      *
 *                                                                                             *
 * INPUT:   type  -- RTTI type of the techno class object.                                     *
 *                                                                                             *
 *          id    -- Integer representation of the techno sub type number.                     *
 *                                                                                             *
 * OUTPUT:  Returns with a pointer to the techno type class object specified or NULL if the    *
 *          conversion could not occur.                                                        *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/08/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
TechnoTypeClass const* Fetch_Techno_Type(RTTIType type, int id)
{
    switch (type) {
    case RTTI_UNITTYPE:
    case RTTI_UNIT:
        return (&UnitTypeClass::As_Reference(UnitType(id)));

    case RTTI_VESSELTYPE:
    case RTTI_VESSEL:
        return (&VesselTypeClass::As_Reference(VesselType(id)));

    case RTTI_BUILDINGTYPE:
    case RTTI_BUILDING:
        return (&BuildingTypeClass::As_Reference(StructType(id)));

    case RTTI_INFANTRYTYPE:
    case RTTI_INFANTRY:
        return (&InfantryTypeClass::As_Reference(InfantryType(id)));

    case RTTI_AIRCRAFTTYPE:
    case RTTI_AIRCRAFT:
        return (&AircraftTypeClass::As_Reference(AircraftType(id)));

    default:
        break;
    }
    return (NULL);
}

/***********************************************************************************************
 * VQ_Call_Back -- Maintenance callback used for VQ movies.                                    *
 *                                                                                             *
 *    This routine is called every frame of the VQ movie as it is being played. If this        *
 *    routine returns non-zero, then the movie will stop.                                      *
 *                                                                                             *
 * INPUT:   buffer   -- Pointer to the image buffer for the current frame.                     *
 *                                                                                             *
 *          frame    -- The frame number about to be displayed.                                *
 *                                                                                             *
 * OUTPUT:  Should the movie be stopped?                                                       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/24/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void Check_VQ_Palette_Set(void);

extern GraphicBufferClass VQ640;
extern bool IsVQ640;
int VQ_Call_Back(unsigned char*, int)
{
#ifdef REMASTER_BUILD
    return 0;
#else
    int key = 0;
    if (Keyboard->Check()) {
        key = Keyboard->Get();
        Keyboard->Clear();
    }
    Check_VQ_Palette_Set();
#ifdef MOVIE640
    if (IsVQ640) {
        VQ640.Blit(SeenBuff, HIRES_ADJ_W, HIRES_ADJ_H);
    } else {
        Interpolate_2X_Scale_Centered(&SysMemPage, Settings.Video.InterpolationMode);
    }
#else
    Interpolate_2X_Scale_Centered(&SysMemPage, Settings.Video.InterpolationMode);
#endif
    Frame_Limiter();

    if ((BreakoutAllowed || Debug_Flag) && key == KN_ESC) {
        Keyboard->Clear();
        Brokeout = true;
        return (true);
    }

    if (!GameInFocus) {
        VQA_PauseAudio();
        while (!GameInFocus) {
            Check_For_Focus_Loss();
        }
    }
    return (false);
#endif
}

/***********************************************************************************************
 * Handle_Team -- Processes team selection command.                                            *
 *                                                                                             *
 *    This routine will handle creation and selection of pseudo teams that the player can      *
 *    create or control. A team in this sense is an arbitrary grouping of units such that      *
 *    rapid selection control is allowed.                                                      *
 *                                                                                             *
 * INPUT:   team  -- The logical team number to process.                                       *
 *                                                                                             *
 *          action-- The action to perform on this team:                                       *
 *                   0 - Toggle the select state for all members of this team.                 *
 *                   1 - Select the members of this team.                                      *
 *                   2 - Make all selected objects members of this team.                       *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/27/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void Handle_Team(int team, int action)
{
    int index;

    //
    // Recording support
    //
    if (Session.Record) {
        TeamNumber = (char)team;
        TeamEvent = (char)action + 1;
    }

    TeamFormDataStruct& team_form_data = TeamFormData[PlayerPtr->Class->House];

    AllowVoice = true;
    switch (action) {

    /*
    **	Toggle the team selection. If the team is selected, then merely unselect it. If the
    **	team is not selected, then unselect all others before selecting this team.
    */
    case 3:
    case 0:

        /*
        **	If a non team member is currently selected, then deselect all objects
        **	before selecting this team.
        */
        for (index = 0; index < CurrentObject.Count(); index++) {
            ObjectClass* obj = CurrentObject[index];
            if (obj->Is_Foot() && ((FootClass*)obj)->Group != team) {
                Unselect_All();
                break;
            }
        }
        for (index = 0; index < Vessels.Count(); index++) {
            VesselClass* obj = Vessels.Ptr(index);
            if (obj && !obj->IsInLimbo && obj->Group == team && obj->House->IsPlayerControl) {
                if (!obj->Is_Selected_By_Player()) {
                    obj->Select();
                    AllowVoice = false;
                }
            }
        }
        for (index = 0; index < Units.Count(); index++) {
            UnitClass* obj = Units.Ptr(index);
            if (obj && !obj->IsInLimbo && obj->Group == team && obj->House->IsPlayerControl) {
                if (!obj->Is_Selected_By_Player()) {
                    obj->Select();
                    AllowVoice = false;
                }
            }
        }
        for (index = 0; index < Infantry.Count(); index++) {
            InfantryClass* obj = Infantry.Ptr(index);
            if (obj && !obj->IsInLimbo && obj->Group == team && obj->House->IsPlayerControl) {
                if (!obj->Is_Selected_By_Player()) {
                    obj->Select();
                    AllowVoice = false;
                }
            }
        }
        for (index = 0; index < Aircraft.Count(); index++) {
            AircraftClass* obj = Aircraft.Ptr(index);
            if (obj && !obj->IsInLimbo && obj->Group == team && obj->House->IsPlayerControl) {
                if (!obj->Is_Selected_By_Player()) {
                    obj->Select();
                    AllowVoice = false;
                }
            }
        }

        /*
        **	Center the map around the team if the ALT key was pressed too.
        */
        if (action == 3) {
            Map.Center_Map();
            Map.Flag_To_Redraw(true);
        }
        break;

    /*
    **	Additive selection of team.
    */
    case 1:
        for (index = 0; index < Units.Count(); index++) {
            UnitClass* obj = Units.Ptr(index);
            if (obj && !obj->IsInLimbo && obj->Group == team && obj->House->IsPlayerControl) {
                if (!obj->Is_Selected_By_Player()) {
                    obj->Select();
                    AllowVoice = false;
                }
            }
        }
        for (index = 0; index < Vessels.Count(); index++) {
            VesselClass* obj = Vessels.Ptr(index);
            if (obj && !obj->IsInLimbo && obj->Group == team && obj->House->IsPlayerControl) {
                if (!obj->Is_Selected_By_Player()) {
                    obj->Select();
                    AllowVoice = false;
                }
            }
        }
        for (index = 0; index < Infantry.Count(); index++) {
            InfantryClass* obj = Infantry.Ptr(index);
            if (obj && !obj->IsInLimbo && obj->Group == team && obj->House->IsPlayerControl) {
                if (!obj->Is_Selected_By_Player()) {
                    obj->Select();
                    AllowVoice = false;
                }
            }
        }
        for (index = 0; index < Aircraft.Count(); index++) {
            AircraftClass* obj = Aircraft.Ptr(index);
            if (obj && !obj->IsInLimbo && obj->Group == team && obj->House->IsPlayerControl) {
                if (!obj->Is_Selected_By_Player()) {
                    obj->Select();
                    AllowVoice = false;
                }
            }
        }
        break;

    /*
    **	Create the team.
    */
    case 2: {
        int minx = 0x7FFFFFFF, miny = 0x7FFFFFFF;
        int maxx = 0, maxy = 0;
        team_form_data.TeamSpeed[team] = SPEED_WHEEL;
        team_form_data.TeamMaxSpeed[team] = MPH_LIGHT_SPEED;
        for (index = 0; index < Units.Count(); index++) {
            UnitClass* obj = Units.Ptr(index);
            if (obj && !obj->IsInLimbo && obj->House->IsPlayerControl) {
                if (obj->Group == team)
                    obj->Group = 0xFF;
                if (obj->Is_Selected_By_Player()) {
                    obj->Group = team;
                    obj->Mark(MARK_CHANGE);
                    int xc = Cell_X(Coord_Cell(obj->Center_Coord()));
                    int yc = Cell_Y(Coord_Cell(obj->Center_Coord()));
                    if (xc < minx)
                        minx = xc;
                    if (xc > maxx)
                        maxx = xc;
                    if (yc < miny)
                        miny = yc;
                    if (yc > maxy)
                        maxy = yc;
                    if (obj->Class->MaxSpeed < team_form_data.TeamMaxSpeed[team]) {
                        team_form_data.TeamMaxSpeed[team] = obj->Class->MaxSpeed;
                        team_form_data.TeamSpeed[team] = obj->Class->Speed;
                    }
                }
            }
        }

        for (index = 0; index < Vessels.Count(); index++) {
            VesselClass* obj = Vessels.Ptr(index);
            if (obj && !obj->IsInLimbo && obj->House->IsPlayerControl) {
                if (obj->Group == team)
                    obj->Group = -1;
                if (obj->Is_Selected_By_Player()) {
                    obj->Group = team;
                    obj->Mark(MARK_CHANGE);
                    int xc = Cell_X(Coord_Cell(obj->Center_Coord()));
                    int yc = Cell_Y(Coord_Cell(obj->Center_Coord()));
                    if (xc < minx)
                        minx = xc;
                    if (xc > maxx)
                        maxx = xc;
                    if (yc < miny)
                        miny = yc;
                    if (yc > maxy)
                        maxy = yc;
                    if (obj->Class->MaxSpeed < team_form_data.TeamMaxSpeed[team]) {
                        team_form_data.TeamMaxSpeed[team] = obj->Class->MaxSpeed;
                        team_form_data.TeamSpeed[team] = obj->Class->Speed;
                    }
                }
            }
        }

        for (index = 0; index < Infantry.Count(); index++) {
            InfantryClass* obj = Infantry.Ptr(index);
            if (obj && !obj->IsInLimbo && obj->House->IsPlayerControl) {
                if (obj->Group == team)
                    obj->Group = 0xFF;
                if (obj->Is_Selected_By_Player()) {
                    obj->Group = team;
                    obj->Mark(MARK_CHANGE);
                    int xc = Cell_X(Coord_Cell(obj->Center_Coord()));
                    int yc = Cell_Y(Coord_Cell(obj->Center_Coord()));
                    if (xc < minx)
                        minx = xc;
                    if (xc > maxx)
                        maxx = xc;
                    if (yc < miny)
                        miny = yc;
                    if (yc > maxy)
                        maxy = yc;
                    if (obj->Class->MaxSpeed < team_form_data.TeamMaxSpeed[team]) {
                        team_form_data.TeamMaxSpeed[team] = obj->Class->MaxSpeed;
                    }
                }
            }
        }
        for (index = 0; index < Aircraft.Count(); index++) {
            AircraftClass* obj = Aircraft.Ptr(index);
            if (obj && !obj->IsInLimbo && obj->House->IsPlayerControl) {
                if (obj->Group == team)
                    obj->Group = 0xFF;
                if (obj->Is_Selected_By_Player()) {
                    obj->Group = team;
                    obj->Mark(MARK_CHANGE);
                }
            }
        }

        for (index = 0; index < Units.Count(); index++) {
            UnitClass* obj = Units.Ptr(index);
            if (obj && !obj->IsInLimbo && obj->House->IsPlayerControl && (obj->Group == team)
                && (obj->Is_Selected_By_Player())) {

                /*
                ** When a team is first created, they're created without a
                ** formation offset, so they will not be created in
                ** formation.  Later, if they're assigned a formation, the
                ** XFormOffset & YFormOffset numbers will change to valid
                ** offsets, and they'll be formationed.
                */
#if (1)
                obj->XFormOffset = obj->YFormOffset = INVALID_FORMATION;
#else
#if (1)
                // Old always-north formation stuff
                int xc = Cell_X(Coord_Cell(obj->Center_Coord()));
                int yc = Cell_Y(Coord_Cell(obj->Center_Coord()));

                obj->XFormOffset = xc - centerx;
                obj->YFormOffset = yc - centery;
#else
                // New method: save direction and distance rather than x & y offset
                obj->XFormOffset = ::Direction(As_Coord(center), obj->Center_Coord());
                obj->YFormOffset = ::Distance(As_Coord(center), obj->Center_Coord());
#endif
#endif
            }
        }

        for (index = 0; index < Infantry.Count(); index++) {
            InfantryClass* obj = Infantry.Ptr(index);
            if (obj && !obj->IsInLimbo && obj->House->IsPlayerControl) {
                if (obj->Group == team)
                    obj->Group = 0xFF;
                if (obj->Is_Selected_By_Player())
                    obj->Group = team;
                if (obj->Group == team && obj->Is_Selected_By_Player()) {
#if (1)
                    obj->XFormOffset = obj->YFormOffset = INVALID_FORMATION;
#else
#if (1)
                    // Old always-north formation stuff
                    int xc = Cell_X(Coord_Cell(obj->Center_Coord()));
                    int yc = Cell_Y(Coord_Cell(obj->Center_Coord()));

                    obj->XFormOffset = xc - centerx;
                    obj->YFormOffset = yc - centery;
#else
                    // New method: save direction and distance rather than x & y offset
                    obj->XFormOffset = ::Direction(As_Coord(center), obj->Center_Coord());
                    obj->YFormOffset = ::Distance(As_Coord(center), obj->Center_Coord());
#endif
#endif
                }
            }
        }
        break;
    }

    default:
        break;
    }
    AllowVoice = true;
}

/***********************************************************************************************
 * Handle_View -- Either records or restores the tactical view.                                *
 *                                                                                             *
 *    This routine is used to record or restore the current map tactical view.                 *
 *                                                                                             *
 * INPUT:   view  -- The view number to work with.                                             *
 *                                                                                             *
 *          action-- The action to perform with this view number.                              *
 *                   0  =  Restore the view to this previously remembered location.            *
 *                   1  =  Record the current view location.                                   *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/04/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void Handle_View(int view, int action)
{
    if ((unsigned)view < ARRAY_SIZE(Scen.Views)) {
        if (action == 0) {

            Map.Set_Tactical_Position(Coord_Whole(Cell_Coord(View_Center_Offset(Scen.Views[view], -1))));

            /*
            ** Win95 scrolling logic cant handle just jumps in screen position so redraw the lot.
            */
            Map.Flag_To_Redraw(true);
        } else {
            Scen.Views[view] = View_Center_Offset(Coord_Cell(Map.TacticalCoord), 1);
        }
    }
}

#ifndef ROR_NOT_READY
#define ROR_NOT_READY 21
#endif

/***********************************************************************************************
 * Force_CD_Available -- Ensures that specified CD is available.                               *
 *                                                                                             *
 *    Call this routine when you need to ensure that the specified CD is actually in the       *
 *    CD-ROM drive.                                                                            *
 *                                                                                             *
 * INPUT:   cd    -- The CD that must be available. This will either be "0" for the GDI CD, or *
 *                   "1" for the Nod CD. If either CD will qualify, then pass in "-1".         *
 *                0  = CD1
 *                1  = CD2
 *                2  = Counterstrike
 *                3  = Aftermath
 *                4  = Counterstrike or Aftermath
 *                5  = DVD
 *                -1 = Any CD
 *                -2 = Local Harddisk
 *                                                                                             *
 * OUTPUT:  Is the CD inserted and available? If false is returned, then this indicates that   *
 *          the player pressed <CANCEL>.                                                       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/11/1995 JLB : Created.                                                                 *
 *   05/22/1996  ST : Handles multiple CD drives / CD changers                                 *
 *   01/20/1997 V.Grippi added expansion cd message
 *=============================================================================================*/

#ifdef REMASTER_BUILD // ST - 5/13/2019
bool Force_CD_Available(int cd)
{
    static int _last = -1;

    if (_last != cd || cd == ALWAYS_RELOAD_CD) {
        if (cd != ALWAYS_RELOAD_CD) {
            _last = cd;
        }
        Theme.Stop();

        //		if (ConquerMix) delete ConquerMix;
        if (MoviesMix) {
            delete MoviesMix;
            MoviesMix = 0;
        }
        if (GeneralMix) {
            delete GeneralMix;
            GeneralMix = 0;
        }
        if (ScoreMix) {
            delete ScoreMix;
            ScoreMix = 0;
        }
        if (MainMix) {
            delete MainMix;
            MainMix = 0;
        }

        MainMix = new MFCD("MAIN.MIX", &FastKey);
        assert(MainMix != NULL);
        //		ConquerMix = new MFCD("CONQUER.MIX", &FastKey);
        if (CCFileClass("MOVIES1.MIX").Is_Available())
            MoviesMix = new MFCD("MOVIES1.MIX", &FastKey);
        else
            MoviesMix = new MFCD("MOVIES2.MIX", &FastKey);
        assert(MoviesMix != NULL);
        GeneralMix = new MFCD("GENERAL.MIX", &FastKey);
        ScoreMix = new MFCD("SCORES.MIX", &FastKey);
    }

    return true;
}

#else

typedef enum
{
    CD_LOCAL = -2,
    CD_ANY = -1,
    CD_SOVIET = 0,
    CD_ALLIED,
    CD_COUNTERSTRIKE,
    CD_AFTERMATH,
    CD_CS_OR_AM,
    CD_DVD,
    CD_DATADIR = 4,
    CD_COUNT = 5
} CD_VOLUME;

#ifdef FIXIT_VERSION_3

#ifndef DVD
#error DVD must be defined!
#endif

static void Reinit_Secondary_Mixfiles()
{
    static bool in_progress = false;

    // Only reinitialised if the main mix file has been initialised once already.
    if (MainMix != nullptr && !in_progress) {
        in_progress = true;

        delete MoviesMix;
        delete Movies2Mix;
        delete GeneralMix;
        delete ScoreMix;
        delete MainMix;

        MainMix = new MFCD("MAIN.MIX", &FastKey);
        assert(MainMix != NULL);
        //		ConquerMix = new MFCD("CONQUER.MIX", &FastKey);
        if (CCFileClass("MOVIES1.MIX").Is_Available()) {
            MoviesMix = new MFCD("MOVIES1.MIX", &FastKey);
        } else {
            MoviesMix = nullptr;
        }
        if (CCFileClass("MOVIES2.MIX").Is_Available()) {
            Movies2Mix = new MFCD("MOVIES2.MIX", &FastKey);
        } else {
            Movies2Mix = nullptr;
        }
        GeneralMix = new MFCD("GENERAL.MIX", &FastKey);
        ScoreMix = new MFCD("SCORES.MIX", &FastKey);

        in_progress = false;
    }
}

/**
 * Checks for local folders containing data from the various discs.
 */
static int LastCD = -1;

static bool Change_Local_Dir(int cd)
{
    static bool _initialised = false;
    static unsigned _detected = 0;
    static const char* _vol_labels[CD_COUNT] = {"allied", "soviet", "counterstrike", "aftermath", "."};
    std::string paths[3] = {Paths.User_Path(), Paths.Data_Path(), Paths.Program_Path()};

    // Detect which if any of the discs have had their data copied to an appropriate local folder.
    if (!_initialised) {
        for (int i = 0; i < CD_COUNT; ++i) {
            for (int j = 0; j < 3; ++j) {
                std::string path = Paths.Concatenate_Paths(paths[j].c_str(), _vol_labels[i]);
                RawFileClass vol(path.c_str());

                if (vol.Is_Directory()) {
                    CDFileClass::Refresh_Search_Drives();
                    path += PathsClass::SEP;
                    CDFileClass::Add_Search_Drive(path.c_str());
                    CCFileClass fc("MAIN.MIX");

                    // Populate _detected as a bitfield for which discs we found a local copy of.
                    if (fc.Is_Available()) {
                        _detected |= 1 << i;
                    }

                    break;
                }
            }
        }

        _initialised = true;
    }

    // No local folders with cd data dectected so we can't load any.
    if (_detected == 0) {
        return false;
    }

    // This condition just does a CD check to make sure we have at least one disc available.
    // If we reached this point we must have detected at least one stored locally.
    if (cd == CD_ANY) {
        // If the last CD isn't set to CD_ANY, we already did detection and set a CD path so just return true.
        if (LastCD != CD_ANY) {
            return true;
        }

        // Set current disc to most recent expansion.
        for (int i = CD_COUNT - 2; i >= 0; --i) {
            if (_detected & (1 << i)) {
                cd = i;
                break;
            }
        }
    }

    // This condition handles a request for either expansion disk, if we have one initialised already we are good to go.
    // Otherwise initialise to most recent expansion, aftermath.
    if (cd == CD_CS_OR_AM) {
        if (LastCD == CD_AFTERMATH || LastCD == CD_COUNTERSTRIKE) {
            return true;
        } else {
            cd = CD_AFTERMATH;
        }
    }

    // Prevent unneeded changes.
    if (LastCD == cd) {
        return true;
    }

    // If we only detected CD files locally, act like that handles all discs.
    if (_detected == (1 << CD_DATADIR)) {
        cd = CD_DATADIR;
    }

    // If the data from the CD we want was detected, then double check it and set it as though we used the -CD command line.
    if (_detected & (1 << cd)) {
        for (int j = 0; j < 3; ++j) {
            std::string path = Paths.Concatenate_Paths(paths[j].c_str(), _vol_labels[cd]);
            RawFileClass vol(path.c_str());

            if (vol.Is_Directory()) {
                CDFileClass::Refresh_Search_Drives();
                path += PathsClass::SEP;
                CDFileClass::Add_Search_Drive(path.c_str());

                // The file should be available if we reached this point.
                assert(CCFileClass("MAIN.MIX").Is_Available());

                CurrentCD = cd;
                LastCD = cd;
                Theme.Stop();
                Reinit_Secondary_Mixfiles();
                ThemeClass::Scan();

                return true;
            }
        }
    }

    return false;
}

bool Force_CD_Available(int cd_desired) //	ajw
{
    /*
    ** If the required CD is set to -2 then it means that the file is present
    ** on the local hard drive and we shouldn't have to worry about it.
    */
    if (cd_desired == CD_LOCAL || CDFileClass::Is_Local()) {
        return (true);
    }

    /*
    ** Search for the data in local folder first.
    */
    if (Change_Local_Dir(cd_desired)) {
        return (true);
    }

    return (false);
}

#else //	FIXIT_VERSION_3 not defined

bool Force_CD_Available(int cd)
{
    static int _last = -1;
    //	static char _palette[768];
    //	static char _hold[256];
    static void* font;
#ifdef FRENCH
    static char* _cd_name[] = {
        "ALERTE ROUGE CD1",
        "ALERTE ROUGE CD2",
        "CD Missions Taiga",
        "CD Missions M.A.D.",

// Denzil 4/15/98
#ifdef DVD
        "ALERTE ROUGE DVD",
#endif
    };

#endif
#ifdef GERMAN
    static char* _cd_name[] = {
        "ALARMSTUFE ROT CD1 einlegen",
        "ALARMSTUFE ROT CD2 einlegen",
        "CD Gegenangriff einlegen",
        "CD TRANS einlegen",

// Denzil 4/15/98
#ifdef DVD
        "ALARMSTUFE ROT DVD einlegen",
#endif
    };
#endif
#ifdef ENGLISH
    static char* _cd_name[] = {
        "RED ALERT DISK 1",
        "RED ALERT DISK 2",
        "CounterStrike CD",
        "Aftermath CD",

// Denzil 4/15/98
#ifdef DVD
        "RED ALERT DVD",
#endif
    };
#endif

    int new_cd_drive = 0;
    int cd_index;
    char buffer[128];
    int cd_drive;
    int current_drive;
    int drive_search_timeout;

    ThemeType theme_playing = THEME_NONE;

    //#ifdef FIXIT_ANTS
    //	if(Scen.ScenarioName[2] == 'A')
    //	   cd = 2;
    //#endif
    /*
    ** If the required CD is set to -2 then it means that the file is present
    ** on the local hard drive and we shouldn't have to worry about it.
    */
    if (cd == CD_LOCAL)
        return (true);

    /*
    ** Find out if the CD in the current drive is the one we are looking for
    */
    current_drive = CCFileClass::Get_CD_Drive();
    cd_index = Get_CD_Index(current_drive, 1 * 60);

#ifdef CHEAT_KEYS
//	Mono_Printf("Get_CD_Index just returned %d\n", cd_index);
//	Mono_Printf("We are checking for %d\n", cd);
//	Mono_Printf("current_drive = %d\n", current_drive);
#endif // CHEAT_KEYS

#ifdef DVD // Denzil
    // CD1 and CD2 are ignored, force the DVD
    if (cd_index == 0 || cd_index == 1)
        cd_index = -1;
#endif

    if (cd_index >= 0) {
#ifdef FIXIT_CSII //	checked - ajw 9/28/98
        // Require CS or AM
        if (cd == CD_CS_OR_AM) {
            // If the current cd is CS or AM then change request to whatever
            // is present.
            if (cd_index == 2 || cd_index == 3) {
                cd = cd_index;
            }
        }
#endif

#ifdef DVD // Denzil
        // If the current drive is the DVD then requests for CD1 and CD2 are okay
        if (cd_index == 4) {
            // CD1, CD2 & DVD requests
            if (cd == 0 || cd == 1 || cd == 5) {
                cd_index = cd;
            }
        }
#endif

        // If the current CD is requested or any CD will work
        if (cd == cd_index || cd == -1) {
            /*
            ** The required CD is still in the CD drive we used last time
            */
            new_cd_drive = current_drive;
        }
    }

    /*
    ** Flag that we will have to restart the theme
    */
    theme_playing = Theme.What_Is_Playing();
    Theme.Stop();

    // Check the last drive
    if (!new_cd_drive) {
        /*
        ** Check the last CD drive we used if it's different from the current one
        */
        int last_drive = CCFileClass::Get_Last_CD_Drive();

        /*
        ** Make sure the last drive is valid and it isn't the current drive
        */
        if (last_drive && last_drive != CCFileClass::Get_CD_Drive()) {
            /*
            ** Find out if there is a C&C cd in the last drive and if so is it the one we are looking for
            ** Give it a nice big timeout so the CD changer has time to swap the discs
            */
            cd_index = Get_CD_Index(last_drive, 10 * 60);

#ifdef DVD // Denzil                                                                                                   \
           // Ignore CD1 and CD2 disks, force DVD
            if (cd_index == 0 || cd_index == 1)
                cd_index = -1;
#endif

            if (cd_index >= 0) {
#ifdef FIXIT_CSII //	checked - ajw 9/28/98
                // Require CS or AM
                if (cd == 4) {
                    // If CS or AM was the last drive then use it
                    if (cd_index == 2 || cd_index == 3) {
                        cd = cd_index;
                    }
                }
#endif

#ifdef DVD // Denzil                                                                                                   \
           // If DVD is in drive
                if (cd_index == 4) {
                    // CD1, CD2 and DVD requests are all on the DVD
                    if ((cd == 0) || (cd == 1) || (cd == 5)) {
                        cd_index = cd;
                    }
                }
#endif

                // If the cd is present or any cd will work
                if (cd == cd_index || cd == -1) {
                    /*
                    ** The required CD is in the CD drive we used last time
                    */
                    new_cd_drive = last_drive;
                }
            }
        }
    }

    /*
    ** Lordy.  No sign of that blimming CD anywhere. Search all the CD drives
    ** then if we still can't find it prompt the user to insert it.
    */
    if (!new_cd_drive) {
        /*
        ** Small timeout for the first pass through the drives
        */
        drive_search_timeout = 2 * 60;

        for (;;) {
            /*
            ** Search all present CD drives for the required disc.
            */
            for (int i = 0; i < CDList.Get_Number_Of_Drives(); i++) {
                cd_drive = CDList.Get_Next_CD_Drive();
                cd_index = Get_CD_Index(cd_drive, drive_search_timeout);

#ifdef DVD // Denzil                                                                                                   \
           // Ignore CD1 and CD2, force the DVD
                if (cd_index == 0 || cd_index == 1)
                    cd_index = -1;
#endif

                if (cd_index >= 0) {
/*
** We found a C&C cd - lets see if it was the one we were looking for
*/
#ifdef FIXIT_CSII //	checked - ajw 9/28/98                                                                             \
                  // Require CS or AM
                    if (cd == 4) {
                        // If the disk is CS or AM then request it
                        if (cd_index == 2 || cd_index == 3) {
                            cd = cd_index;
                        }
                    }
#endif

#ifdef DVD // Denzil
                    if (cd_index == 4) {
                        if ((cd == 0) || (cd == 1) || (cd == 5)) {
                            cd_index = cd;
                        }
                    }
#endif

                    if (cd == cd_index || cd == -1 || cd == -2) {
                        /*
                        ** Woohoo! The disk was in a different cd drive. Refresh the search path list
                        * and return.
                        */
                        new_cd_drive = cd_drive;
                        break;
                    }
                }
            }

            /*
            ** A new disc has become available so break
            */
            if (new_cd_drive)
                break;

            /*
            ** Increase the timeout for subsequent drive searches.
            */
            drive_search_timeout = 5 * 60;

/*
**	Prompt to insert the CD into the drive.
*/
// V.Grippi
#ifdef FIXIT_CSII //	checked - ajw 9/28/98
            if (cd == 4)
                cd--;

            // CS or AM
            if (cd == 2 || cd == 3) {
#else
            if (cd == 2) {
#endif

#ifdef FRENCH
                sprintf(buffer, "InsŠrez le %s", _cd_name[cd]);
#else
#ifdef GERMAN
                sprintf(buffer, "Bitte %s", _cd_name[cd]);
#else
                sprintf(buffer, "Please insert the %s", _cd_name[cd]);
#endif
#endif
            } else {
#ifdef DVD
#ifdef FRENCH
                sprintf(buffer, "InsŠrez le %s", _cd_name[4]);
#else
#ifdef GERMAN
                sprintf(buffer, "Bitte %s", _cd_name[4]);
#else
                sprintf(buffer, "Please insert the %s", _cd_name[4]);
#endif
#endif
#else
                if (cd == -1) {
                    sprintf(buffer, Text_String(TXT_CD_DIALOG_1), cd + 1, _cd_name[cd]);
                } else {
                    sprintf(buffer, Text_String(TXT_CD_DIALOG_2), cd + 1, _cd_name[cd]);
                }
#endif
            }

            GraphicViewPortClass* oldpage = Set_Logic_Page(SeenBuff);
            theme_playing = Theme.What_Is_Playing();
            Theme.Stop();
            int hidden = Get_Mouse_State();
            font = (void*)FontPtr;

            /*
            **	Only set the palette if necessary.
            */
            if (PaletteClass::CurrentPalette[1].Red_Component() + PaletteClass::CurrentPalette[1].Blue_Component()
                    + PaletteClass::CurrentPalette[1].Green_Component()
                == 0) {
                GamePalette.Set();
            }

            Keyboard->Clear();

            while (Get_Mouse_State())
                Show_Mouse();

            if (WWMessageBox().Process(buffer, TXT_OK, TXT_CANCEL, TXT_NONE, true) == 1) {
                Set_Logic_Page(oldpage);
                Hide_Mouse();
                return (false);
            }

            while (hidden--)
                Hide_Mouse();
            Set_Font(font);
            Set_Logic_Page(oldpage);
        }
    }

    CurrentCD = cd_index;

    CCFileClass::Set_CD_Drive(new_cd_drive);
    CCFileClass::Refresh_Search_Drives();

/*
**	If it broke out of the query for CD-ROM loop, then this means that the
**	CD-ROM has been inserted.
*/
#ifdef FIXIT_CSII //	checked - ajw 9/28/98
    if (cd == 4)
        cd--;
#endif
    //	if (cd > -3 && _last != cd) {
    if (cd > -1 && _last != cd) {
        _last = cd;

        Theme.Stop();

        //		if (ConquerMix) delete ConquerMix;
        if (MoviesMix)
            delete MoviesMix;
        if (GeneralMix)
            delete GeneralMix;
        if (ScoreMix)
            delete ScoreMix;
        if (MainMix)
            delete MainMix;

        MainMix = new MFCD("MAIN.MIX", &FastKey);

        assert(MainMix != NULL);
        //		ConquerMix = new MFCD("CONQUER.MIX", &FastKey);

        if (CCFileClass("MOVIES1.MIX").Is_Available()) {
            MoviesMix = new MFCD("MOVIES1.MIX", &FastKey);
        } else {
            MoviesMix = new MFCD("MOVIES2.MIX", &FastKey);
        }
        assert(MoviesMix != NULL);
        GeneralMix = new MFCD("GENERAL.MIX", &FastKey);
        ScoreMix = new MFCD("SCORES.MIX", &FastKey);
        ThemeClass::Scan();
    }

    if (theme_playing != THEME_NONE) {
        Theme.Queue_Song(theme_playing);
    }

    return (true);
}

#endif //	FIXIT_VERSION_3
#endif // ST - 5/13/2019

/***************************************************************************
 * DISK_SPACE_AVAILABLE -- returns bytes of free disk space                *
 *                                                                         *
 * INPUT:		none                                                        *
 *                                                                         *
 * OUTPUT:     returns amount of free disk space                           *
 *                                                                         *
 * HISTORY:                                                                *
 *   08/11/1995 PWG : Created.                                             *
 *=========================================================================*/
unsigned int Disk_Space_Available(void)
{
    return 0x7fffffff; // ST - 5/8/2019
#if (0)
    struct diskfree_t diskdata;
    unsigned drive;

    _dos_getdrive(&drive);
    _dos_getdiskfree(drive, &diskdata);

    return (diskdata.avail_clusters * diskdata.sectors_per_cluster * diskdata.bytes_per_sector);
#endif
}

/***********************************************************************************************
 * Hires_Load -- Allocates memory for, and loads, a resolution dependant file.                 *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Name of file to load                                                              *
 *                                                                                             *
 * OUTPUT:   Ptr to loaded file                                                                *
 *                                                                                             *
 * WARNINGS: Caller is responsible for releasing the memory allocated                          *
 *                                                                                             *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    5/13/96 3:20PM ST : Created                                                              *
 *=============================================================================================*/
void* Hires_Load(char* name)
{
    char filename[30];
    int length;
    void* return_ptr;

    sprintf(filename, "H%s", name);
    CCFileClass file(filename);

    if (file.Is_Available()) {

        length = file.Size();
        return_ptr = new char[length];
        file.Read(return_ptr, length);
        return (return_ptr);

    } else {
        return (NULL);
    }
}

/***********************************************************************************************
 * Crate_From_Name -- Given a crate name convert it to a crate type.                           *
 *                                                                                             *
 *    Use this routine to convert an ASCII crate name into a crate type. If no match could     *
 *    be found, then CRATE_MONEY is assumed.                                                   *
 *                                                                                             *
 * INPUT:   name  -- Pointer to the crate name text to convert into a crate type.              *
 *                                                                                             *
 * OUTPUT:  Returns with the crate name converted into a crate type.                           *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/12/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
CrateType Crate_From_Name(char const* name)
{
    if (name != NULL) {
        for (CrateType crate = CRATE_FIRST; crate < CRATE_COUNT; crate++) {
            if (stricmp(name, CrateNames[crate]) == 0)
                return (crate);
        }
    }
    return (CRATE_MONEY);
}

/***********************************************************************************************
 * Owner_From_Name -- Convert an owner name into a bitfield.                                   *
 *                                                                                             *
 *    This will take an owner specification and convert it into a bitfield that represents     *
 *    it. Sometimes this will be just a single house bit, but other times it could be          *
 *    all the allies or soviet house bits combined.                                            *
 *                                                                                             *
 * INPUT:   text  -- Pointer to the text to convert into a house bitfield.                     *
 *                                                                                             *
 * OUTPUT:  Returns with the houses specified. The value is in the form of a bit field with    *
 *          one bit per house type.                                                            *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/12/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
int Owner_From_Name(char const* text)
{
    int ownable = 0;
    if (stricmp(text, "soviet") == 0) {
        ownable |= HOUSEF_SOVIET;
    } else {
        if (stricmp(text, "allies") == 0 || stricmp(text, "allied") == 0) {
            ownable |= HOUSEF_ALLIES;
        } else {
            HousesType h = HouseTypeClass::From_Name(text);
            if (h != HOUSE_NONE && (In_Coop_Mode() || h < HOUSE_MULTI1 || h >= HOUSE_MULTI1 + MAX_PLAYERS)) {
                ownable |= (1 << h);
            }
        }
    }
    return (ownable);
}

/***********************************************************************************************
 * Shake_The_Screen -- Dispatcher that shakes the screen.                                      *
 *                                                                                             *
 *    This routine will shake the game screen the number of shakes requested.                  *
 *                                                                                             *
 * INPUT:   shakes   -- The number of shakes to shake the screen.                              *
 *          house    -- House to perform the shake for (or HOUSE_NONE if all players).         *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/04/1996 BWG : Created.                                                                 *
 *=============================================================================================*/
void Shake_The_Screen(int shakes, HousesType house)
{
    if (Spawner.IsNoScreenShake || (Session.Type == GAME_NORMAL && Rule.MissionPorts.NoScreenShake)) {
        return;
    }

#ifdef REMASTER_BUILD
    for (char h = HOUSE_FIRST; h < HOUSE_COUNT; ++h) {
        if ((house != HOUSE_NONE) && (h != house)) {
            continue;
        }
        HouseClass* hptr = HouseClass::As_Pointer((HousesType)h);
        if ((hptr != nullptr) && hptr->IsActive && hptr->IsHuman) {
            hptr->ScreenShakeTime = CDTimerClass<FrameTimerClass>(hptr->ScreenShakeTime + shakes + shakes);
            hptr->ScreenShakeTime.Start();
        }
    }
#else
    shakes += shakes;

    bool is_shown = !Is_Replay_Seeking();
    if (is_shown) {
        Hide_Mouse();
        SeenPage.Blit(HidPage);
    }
    int oldyoff = 0;
    int newyoff = 0;
    while (shakes--) {
        do {
            newyoff = Sim_Random_Pick(0, 2) - 1;
        } while (newyoff == oldyoff);
        if (!is_shown) {
            continue;
        }
        switch (newyoff) {
        case -1:
            HidPage.Blit(SeenPage, 0, 2, 0, 0, SeenPage.Get_Width(), SeenPage.Get_Height() - 2);
            break;
        case 0:
            HidPage.Blit(SeenPage);
            break;
        case 1:
            HidPage.Blit(SeenPage, 0, 0, 0, 2, SeenPage.Get_Width(), SeenPage.Get_Height() - 2);
            break;
        }
        Map.Shift_Zoom_Layer(newyoff * 2);
        Frame_Limiter();
    }
    if (is_shown) {
        HidPage.Blit(SeenPage);
        Map.Shift_Zoom_Layer(0);
        Show_Mouse();
    }
#endif
}

/***********************************************************************************************
 * List_Copy -- Makes a copy of a cell offset list.                                            *
 *                                                                                             *
 *    This routine will make a copy of a cell offset list. It will only copy the significant   *
 *    elements of the list limited by the maximum length specified.                            *
 *                                                                                             *
 * INPUT:   source   -- Pointer to a cell offset list.                                         *
 *                                                                                             *
 *          len      -- The maximum number of cell offset elements to store in to the          *
 *                      destination list pointer.                                              *
 *                                                                                             *
 *          dest     -- Pointer to the destination list to store the copy into.                *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Ensure that the destination list is large enough to hold the list copy.         *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/04/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void List_Copy(short const* source, int len, short* dest)
{
    if (len < 1 || dest == NULL || dest == NULL) {
        return;
    }

    while (len > 0) {
        *dest = *source;
        if (*dest == REFRESH_EOL)
            return;
        dest++;
        source++;
        len--;
    }

    /*
    **  Always end a list with EOL even when it is overflowing
    */
    *(--dest) = REFRESH_EOL;
}

/***********************************************************************************************
 * Game_Registry_Key -- Returns pointer to string containing the registry subkey for the game.
 *                      This is located under HKEY_LOCAL_MACHINE.
 * HISTORY:
 *    11/19/98 ajw : Created
 *=============================================================================================*/
const char* Game_Registry_Key()
{
#ifdef ENGLISH
    static char szKey[] = "SOFTWARE\\Westwood\\Red Alert Windows 95 Edition";
#else
#ifdef GERMAN
    static char szKey[] = "SOFTWARE\\Westwood\\Alarmstufe Rot Windows 95 Edition";
#else
    static char szKey[] = "SOFTWARE\\Westwood\\Alerte Rouge version Windows 95";
#endif
#endif
    return szKey;
}

/***********************************************************************************************
 * Is_Demo -- Function to determine if we are running with demo files                          *
 *                                                                                             *
 * INPUT:    Nothing                                                                           *
 *                                                                                             *
 * OUTPUT:   true if we seem to have demo files                                                *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 *=============================================================================================*/
bool Is_Demo(void)
{
    static bool bAlreadyChecked = false;
    static bool bDemo = false;

    if (!bAlreadyChecked) {
        CCFileClass file("DEMOPIC.PCX");
        bDemo = file.Is_Available();
        bAlreadyChecked = true;
    }

    return bDemo;
}

/***********************************************************************************************
 * Is_Counterstrike_Installed -- Function to determine the availability of the CS expansion    *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Nothing                                                                           *
 *                                                                                             *
 * OUTPUT:   true if Counterstrike is present                                                  *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    4/1/97 11:39PM ST : Created                                                              *
 *=============================================================================================*/
bool Is_Counterstrike_Installed(void)
{
#ifdef REMASTER_BUILD
    return true; // Remasters always have Aftermath. ST - 10/18/2019 11:06AM

#else
    //	ajw 9/29/98
    static bool bAlreadyChecked = false;
    static bool bInstalled = false;

    if (!bAlreadyChecked) {
        if (!bAlreadyChecked) {
            CCFileClass file("EXPAND.MIX");
            bInstalled = file.Is_Available();
            bAlreadyChecked = true;
        }
    }

    return bInstalled && Options.CounterstrikeEnabled;
#endif
}

#ifdef FIXIT_CSII //	checked - ajw 9/28/98
/***********************************************************************************************
 *=============================================================================================*/
bool Is_Aftermath_Installed(void)
{
#ifdef REMASTER_BUILD
    return true; // Remasters always have Aftermath. ST - 10/18/2019 11:06AM

#else
    static bool bAlreadyChecked = false;
    static bool bInstalled = false;

    if (!bAlreadyChecked) {
        CCFileClass file("EXPAND2.MIX");
        bInstalled = file.Is_Available();
        bAlreadyChecked = true;
    }

    return bInstalled && Options.AftermathEnabled;
#endif
}
#endif

#ifdef FIXIT_CSII //	checked - ajw 9/28/98
void Enable_Secret_Units(void)
{
#if 0
	SecretUnitsEnabled=true;
	UnitTypeClass::As_Reference(UNIT_PHASE).Level=10;
	VesselTypeClass::As_Reference(VESSEL_CARRIER).Level=10;
	for (int index = 0; index < Buildings.Count(); index++) {
		Buildings.Ptr(index)->Update_Buildables();
	}
#endif
}
#endif

#ifdef FIXIT_VERSION_3
bool Force_Scenario_Available(const char* szName)
{
    //	Calls Force_CD_Available based on type of scenario. szName is assumed to be an official scenario here.
    if (Is_Mission_Counterstrike((char*)szName)) {
        //		debugprint( "Force_Scenario_Available requiring disk 4...\n" );
        return Force_CD_Available(4);
    } else if (Is_Mission_Aftermath((char*)szName)) {
        //		debugprint( "Force_Scenario_Available requiring disk 3...\n" );
        return Force_CD_Available(3);
    }
    return true;
}
#endif
