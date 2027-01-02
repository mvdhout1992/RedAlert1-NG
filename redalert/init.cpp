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

/* $Header: /CounterStrike/INIT.CPP 8     3/14/97 5:15p Joe_b $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : INIT.CPP                                                     *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : January 20, 1992                                             *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   Anim_Init -- Initialize the VQ animation control structure.                               *
 *   Bootstrap -- Perform the initial bootstrap procedure.                                     *
 *   Calculate_CRC -- Calculates a one-way hash from a data block.                             *
 *   Init_Authorization -- Verifies that the player is authorized to play the game.            *
 *   Init_Bootstrap_Mixfiles -- Registers and caches any mixfiles needed for bootstrapping.    *
 *   Init_Bulk_Data -- Initialize the time-consuming mixfile caching.                          *
 *   Init_CDROM_Access -- Initialize the CD-ROM access handler.                                *
 *   Init_Color_Remaps -- Initialize the text remap tables.                                    *
 *   Init_Expansion_Files -- Fetch any override expansion mixfiles.                            *
 *   Init_Fonts -- Initialize all the game font pointers.                                      *
 *   Init_Game -- Main game initialization routine.                                            *
 *   Init_Heaps -- Initialize the game heaps and buffers.                                      *
 *   Init_Keys -- Initialize the cryptographic keys.                                           *
 *   Init_Mouse -- Initialize the mouse system.                                                *
 *   Init_One_Time_Systems -- Initialize internal pointers to the bulk data.                   *
 *   Init_Random -- Initializes the random-number generator                                    *
 *   Init_Secondary_Mixfiles -- Register and cache secondary mixfiles.                         *
 *   Load_Title_Page -- Load the background art for the title page.                            *
 *   Obfuscate -- Sufficiently transform parameter to thwart casual hackers.                   *
 *   Parse_Command_Line -- Parses the command line parameters.                                 *
 *   Parse_INI_File -- Parses CONQUER.INI for special options                                  *
 *   Play_Intro -- plays the introduction & logo movies                                        *
 *   Select_Game -- The game's main menu                                                       *
 *   Load_Prolog_Page -- Loads the special pre-prolog "please wait" page.                      *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "classic-settings.h"
#include "function.h"
#include "spawner.h"
#include "settings.h"
#include "language.h"
#include "msgbox.h"
#include "loaddlg.h"
#include "replay.h"
#include "diaglog.h"

#ifdef NETWORKING
#include "wsproto.h"
#include "wspudp.h"
#include "internet.h"
#endif

#include <time.h>

#include "ramfile.h"
#include "common/vqaconfig.h"
#include "common/winasm.h"
#include "intro.h"

RemapControlType SidebarScheme;

#ifdef CHEAT_KEYS
extern bool bNoMovies;
#endif

/****************************************
**	Function prototypes for this module **
*****************************************/
static void Play_Intro(bool sequenced = false);
static void Init_Color_Remaps(void);
static void Init_Heaps(void);
static void Init_Object_Heaps(void);
static void Init_Expansion_Files(void);
static void Init_One_Time_Systems(void);
static void Init_Fonts(void);
static void Init_CDROM_Access(void);
static void Init_Bootstrap_Mixfiles(void);
static void Init_Secondary_Mixfiles(void);
static void Init_Mouse(void);
static void Bootstrap(void);
// static void Init_Authorization(void);
static void Init_Bulk_Data(void);
static void Init_Keys(void);

extern int UnitBuildPenalty;

extern unsigned int RandNumb;

// extern int SimRandIndex;
void Init_Random(void);

#define ATTRACT_MODE_TIMEOUT 3600 // timeout for attract mode

#ifdef FIXIT_VERSION_3
bool Expansion_Dialog(bool bCounterstrike);
#endif

extern bool Is_Mission_Counterstrike(char* file_name);

/*
**	What the command line opens instead of the main menu.
*/
static enum
{
    START_MAIN_MENU,
    START_SKIRMISH,
    START_LAN,
    START_ANT_MISSIONS
} StartMenu = START_MAIN_MENU;

static char DirectMissionName[64] = "";
static int DirectMissionDifficulty = -1;

/***********************************************************************************************
 * Load_Prolog_Page -- Loads the special pre-prolog "please wait" page.                        *
 *                                                                                             *
 *    This loads and displays the prolog page that is displayed before the prolog movie        *
 *    is played. This page is necessary because there is much loading that occurs before       *
 *    the prolog movie is played and looking at a picture is better than looking at a blank    *
 *    screen.                                                                                  *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   11/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static void Load_Prolog_Page(void)
{
    const char* pict = (RESFACTOR == 1) ? "PROLOG.CPS" : "PROLOG.PCX";
    Hide_Mouse();
    Load_Centered_Title_Screen(pict, (unsigned char*)CCPalette.Get_Data());
    HidPage.Blit(SeenPage);
    CCPalette.Set();
    Show_Mouse();
}

/***********************************************************************************************
 * Init_Game -- Main game initialization routine.                                              *
 *                                                                                             *
 *    Perform all one-time game initializations here. This includes all                        *
 *    allocations and table setups. The intro and other one-time startup                       *
 *    tasks are also performed here.                                                           *
 *                                                                                             *
 * INPUT:   argc,argv   -- Command line arguments.                                             *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Only call this ONCE!                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/07/1992 JLB : Created.                                                                 *
 *=============================================================================================*/
#include "sha.h"
//#include    <locale.h>
bool Init_Game(int, char*[])
{
    bool dosmode = (RESFACTOR == 1);
/*
**	Allocate the benchmark tracking objects only if the machine and
**	compile flags indicate.
*/
#if 0
    if (Processor() >= 2) {
        Benches = new Benchmark[BENCH_COUNT];
    }
#endif

    /*
    **	Initialize the encryption keys.
    */
    Init_Keys();

    /*
    **	Bootstrap as much as possible before error-prone initializations are
    **	performed. This bootstrap process will enable the error message
    **	handler to function.
    */
    Bootstrap();

    ////////////////////////////////////////
    // The editor needs to not start the mouse up. - 7/22/2019 JAS
    if (!RunningFromEditor) {
        /*
        **	Check for an initialize a working mouse pointer. Display error and bail if
        **	no mouse driver is installed.
        */
        Init_Mouse();
    }
    /*
    **	Initialize access to the CD-ROM and ensure that the CD is inserted. This can, and
    **	most likely will, result in a visible prompt.
    */
#ifndef REMASTER_BUILD
    Init_CDROM_Access();
#endif

    if (Special.IsFromInstall) {
        Load_Prolog_Page();
    }

    /*
    **	Register and cache any secondary mixfiles.
    */
    Init_Secondary_Mixfiles();

    /*
    **	This is a special hack to initialize the heaps that must be in place before the
    **	rules file is processed. These heaps should properly be allocated as a consequence
    **	of processing the rules.ini file, but that is a bit beyond the capabilities of
    **	the rule parser routine (currently).
    */
    HouseTypes.Set_Heap(HOUSE_COUNT);
    BuildingTypes.Set_Heap(STRUCT_COUNT);
    AircraftTypes.Set_Heap(AIRCRAFT_COUNT);
    InfantryTypes.Set_Heap(INFANTRY_COUNT);
    BulletTypes.Set_Heap(BULLET_COUNT);
    AnimTypes.Set_Heap(ANIM_COUNT);
    UnitTypes.Set_Heap(UNIT_COUNT);
    VesselTypes.Set_Heap(VESSEL_COUNT);
    TemplateTypes.Set_Heap(TEMPLATE_COUNT);
    TerrainTypes.Set_Heap(TERRAIN_COUNT);
    OverlayTypes.Set_Heap(OVERLAY_COUNT);
    SmudgeTypes.Set_Heap(SMUDGE_COUNT);

    HouseTypeClass::Init_Heap();
    BuildingTypeClass::Init_Heap();
    AircraftTypeClass::Init_Heap();
    InfantryTypeClass::Init_Heap();
    BulletTypeClass::Init_Heap();
    AnimTypeClass::Init_Heap();
    UnitTypeClass::Init_Heap();
    VesselTypeClass::Init_Heap();
    TemplateTypeClass::Init_Heap();
    TerrainTypeClass::Init_Heap();
    OverlayTypeClass::Init_Heap();
    SmudgeTypeClass::Init_Heap();

    // Heap init moved here from globals.cpp. ST - 5/20/2019
    CCPtr<AircraftClass>::Set_Heap(&Aircraft);
    CCPtr<AnimClass>::Set_Heap(&Anims);
    CCPtr<BuildingClass>::Set_Heap(&Buildings);
    CCPtr<BulletClass>::Set_Heap(&Bullets);
    CCPtr<FactoryClass>::Set_Heap(&Factories);
    CCPtr<HouseClass>::Set_Heap(&Houses);
    CCPtr<InfantryClass>::Set_Heap(&Infantry);
    CCPtr<OverlayClass>::Set_Heap(&Overlays);
    CCPtr<SmudgeClass>::Set_Heap(&Smudges);
    CCPtr<TeamClass>::Set_Heap(&Teams);
    CCPtr<TeamTypeClass>::Set_Heap(&TeamTypes);
    CCPtr<TemplateClass>::Set_Heap(&Templates);
    CCPtr<TerrainClass>::Set_Heap(&Terrains);
    CCPtr<TriggerClass>::Set_Heap(&Triggers);
    CCPtr<TriggerTypeClass>::Set_Heap(&TriggerTypes);

    CCPtr<HouseTypeClass>::Set_Heap(&HouseTypes);
    CCPtr<BuildingTypeClass>::Set_Heap(&BuildingTypes);
    CCPtr<AircraftTypeClass>::Set_Heap(&AircraftTypes);
    CCPtr<InfantryTypeClass>::Set_Heap(&InfantryTypes);
    CCPtr<BulletTypeClass>::Set_Heap(&BulletTypes);
    CCPtr<AnimTypeClass>::Set_Heap(&AnimTypes);
    CCPtr<UnitTypeClass>::Set_Heap(&UnitTypes);
    CCPtr<VesselTypeClass>::Set_Heap(&VesselTypes);
    CCPtr<TemplateTypeClass>::Set_Heap(&TemplateTypes);
    CCPtr<TerrainTypeClass>::Set_Heap(&TerrainTypes);
    CCPtr<OverlayTypeClass>::Set_Heap(&OverlayTypes);
    CCPtr<SmudgeTypeClass>::Set_Heap(&SmudgeTypes);

    /*
    **	Find and process any rules for this game.
    */
    Spawner.Init();
    Diag_Log(Spawner.IsActive ? "startup: spawner active" : "startup: spawner inactive");
    Load_Rules();
    Rule.Process(RuleINI);
#ifdef FIXIT_CSII //	checked - ajw 9/28/98
    //  Aftermath runtime change 9/29/98
    //	This is safe to do, as only rules for aftermath units are included in this ini.
    if (Is_Aftermath_Installed() == true) {
        Rule.Process(AftermathINI);
    }
#endif

    Diag_Log("startup: rules loaded");
    Session.MaxPlayers = Rule.MaxPlayers;

    /*
    **	Initialize the game object heaps as well as other rules-dependant buffer allocations.
    */
    Init_Heaps();

    /*
    **	Initialize the animation system.
    */
    Anim_Init();

    /*
    **>-Initialize the interpolation table
    */
    if (!dosmode) {
        InterpolationTable = new struct InterpolationTable();
    }

    /*
    **	Play the startup animation.
    */
    if (!Special.IsFromInstall) {
        VisiblePage.Clear();
        //		Mono_Printf("Playing Intro\n");
        if (!Spawner.IsActive && !Settings.Startup.NoIntro && Settings.Options.PlayEnglishIntro) {
            Play_Intro();
        }
        memset(CurrentPalette, 0x01, 768);
        WhitePalette.Set();
    } else {
        memset(CurrentPalette, 0x01, 768);
    }

    /*
    **	Initialize the text remap tables.
    */
    Init_Color_Remaps();

    /*
    **	Get authorization to access the game.
    */
    //	Init_Authorization();
    //	Show_Mouse();

    /*
    **	Set the logic page to the seenpage.
    */
    Set_Logic_Page(SeenBuff);

    /*
    **	If not automatically launching into the intro, then display the title
    **	page while the bulk data is cached.
    */
    if (!Special.IsFromInstall) {
        Load_Title_Page(true);

        Hide_Mouse();
        Fancy_Text_Print(TXT_STAND_BY,
                         160 * RESFACTOR + HIRES_ADJ_W,
                         120 * RESFACTOR + HIRES_ADJ_H,
                         &ColorRemaps[PCOLOR_DIALOG_BLUE],
                         TBLACK,
                         TPF_CENTER | TPF_TEXT | TPF_DROPSHADOW);
        Show_Mouse();

        CCPalette.Set(FADE_PALETTE_SLOW);
        Call_Back();
    }

    /*
    **	Initialize the bulk data. This takes the longest time and must be performed once
    **	before the regular game starts.
    */
    Init_Bulk_Data();
    Diag_Log("startup: game data loaded");

    /*
    **	Remember the rules as they are now, so that every scenario can start with them.
    */
    Rule.Save_Defaults();

    /*
    **	Initialize the multiplayer score values
    */
    Session.GamesPlayed = 0;
    Session.NumScores = 0;
    Session.CurGame = 0;
    for (int i = 0; i < MAX_MULTI_NAMES; i++) {
        Session.Score[i].Name[0] = '\0';
        Session.Score[i].Wins = 0;
        for (int j = 0; j < MAX_MULTI_GAMES; j++) {
            Session.Score[i].Kills[j] = -1; // -1 = this player didn't play this round
        }
    }

    /*
    ** Copy the title screen's palette into the GamePalette & OriginalPalette,
    ** because the options Load routine uses these palettes to set the brightness, etc.
    */
    GamePalette = CCPalette;
    //	InGamePalette = CCPalette;
    OriginalPalette = CCPalette;

    /*
    **	Read game options, so the GameSpeed is initialized when multiplayer
    ** dialogs are invoked.  (GameSpeed must be synchronized between systems.)
    */
    Options.Load_Settings();

    /*
    ** Initialise the color lookup tables for the chronal vortex
    */
    ChronalVortex.Stop();
    ChronalVortex.Setup_Remap_Tables(Scen.Theater);

    /*
    **	Clear out name overrides array
    */
#ifdef FIXIT_NAME_OVERRIDE
    for (int index = 0; index < ARRAY_SIZE(NameOverride); index++) {
        NameOverride[index] = NULL;
        NameIDOverride[index] = 0;
    }
#endif // FIXIT_NAME_OVERRIDE

    return (true);
}

/***********************************************************************************************
 * Select_Game -- The game's main menu                                                         *
 *                                                                                             *
 * INPUT:                                                                                      *
 *		fade		if true, will fade the palette in gradually												  *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *		none. *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *		none. *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/05/1995 BRR : Created.                                                                 *
 *=============================================================================================*/
bool Select_Game(bool fade)
{
    //	Enums in Select_Game() must match order of buttons in Main_Menu().
#ifdef FIXIT_VERSION_3
    enum
    {
        SEL_TIMEOUT = -1,     // main menu timeout--go into attract mode
        SEL_NEW_SCENARIO_CS,  // Expansion scenario to play.
        SEL_NEW_SCENARIO_AM,  // Expansion scenario to play.
        SEL_START_NEW_GAME,   // start a new game
        SEL_LOAD_MISSION,     // load a saved game
        SEL_MULTIPLAYER_GAME, // play modem/null-modem/network game
        SEL_INTRO,            // couch-potato mode
        SEL_EXIT,             // exit to DOS
        SEL_FAME,             // view the hall o' fame
        SEL_NONE,             // placeholder default value
    };
#else                //	FIXIT_VERSION_3
    enum
    {
        SEL_TIMEOUT = -1,   // main menu timeout--go into attract mode
        SEL_NEW_SCENARIO,   // Expansion scenario to play.
        SEL_START_NEW_GAME, // start a new game
#ifndef INTERNET_OFF // Denzil 5/1/98 - Internet play
        SEL_INTERNET,
#endif
        SEL_LOAD_MISSION,     // load a saved game
        SEL_MULTIPLAYER_GAME, // play modem/null-modem/network game
        SEL_INTRO,            // couch-potato mode
        SEL_EXIT,             // exit to DOS
        SEL_FAME,             // view the hall o' fame
        SEL_NONE,             // placeholder default value
    };
#endif //	FIXIT_VERSION_3

    bool gameloaded = false; // Has the game been loaded from the menu?
    int selection;           // the default selection
    bool process = true;     // false = break out of while loop
    bool display = true;

#ifdef FIXIT_CSII //	checked - ajw 9/28/98
    int cdcheck = 0;
    bool cs = Is_Counterstrike_Installed();
#endif

    //	#ifndef DVD // Denzil - We want the menu screen			ajw No we don't
    //	if (Special.IsFromInstall) {
    //		display = false;
    //	}
    //	#endif

    Show_Mouse();

#ifdef FIXIT_CSII //	checked - ajw 9/28/98
    NewUnitsEnabled = SecretUnitsEnabled =
        false; // Assume new units disabled, unless specifically .INI enabled or multiplayer negotiations enable it.
#endif

    /*
    **	[Re]set any globals that need it, in preparation for a new scenario
    */
    GameActive = true;
    DoList.Init();
#ifdef MIRROR_QUEUE
    MirrorList.Init();
#endif
    OutList.Init();
    Frame = 0;
    Scen.MissionTimer = 0;
    Scen.MissionTimer.Stop();
    Scen.CDifficulty = DIFF_NORMAL;
    Scen.Difficulty = DIFF_NORMAL;
    PlayerWins = false;
    PlayerLoses = false;
    Session.ObiWan = false;
    Debug_Unshroud = false;
    Map.Set_Cursor_Shape(0);
    Map.PendingObjectPtr = 0;
    Map.PendingObject = 0;
    Map.PendingHouse = HOUSE_NONE;

    Session.ProcessTicks = 0;
    Session.ProcessFrames = 0;
    Session.DesiredFrameRate = 30;
#if (TIMING_FIX)
    NewMaxAheadFrame1 = 0;
    NewMaxAheadFrame2 = 0;
#endif

    /*
    **	Init multiplayer game scores.  Let Wins accumulate; just init the current
    ** Kills for this game.  Kills of -1 means this player didn't play this round.
    */
    for (int i = 0; i < MAX_MULTI_GAMES; i++) {
        Session.Score[i].Kills[Session.CurGame] = -1;
    }

    /*
    **	Set default mouse shape
    */
    Map.Set_Default_Mouse(MOUSE_NORMAL, false);

    /*
    **	If the last game we played was a multiplayer game, jump right to that
    **	menu by pre-setting 'selection'.
    */
    if (Session.Type == GAME_NORMAL) {
        selection = SEL_NONE;
    } else {
        selection = SEL_MULTIPLAYER_GAME;
    }

    /*
    **	The command line can start a mission directly or open part of the main menu once.
    */
    bool directMission = false;
    if (!Spawner.IsActive && !Session.Play) {
        if (DirectMissionName[0] != '\0' && !CCFileClass(DirectMissionName).Is_Available()) {
            DirectMissionName[0] = '\0';
        }
        if (DirectMissionName[0] != '\0') {
            char mission[64];
            strcpy(mission, DirectMissionName);
            DirectMissionName[0] = '\0';

            Scen.CarryOverMoney = 0;
            BuildLevel = 10;
            IsTanyaDead = false;
            SaveTanya = false;
            Scen.Set_Scenario_Name(mission);
            Whom = (strnicmp(Scen.ScenarioName, "SCU", 3) == 0
                    || Is_Custom_Mission(Scen.ScenarioName))
                       ? HOUSE_BAD
                       : HOUSE_GOOD;
            if (DirectMissionDifficulty >= 0) {
                switch (DirectMissionDifficulty) {
                case 0:
                    Scen.CDifficulty = DIFF_HARD;
                    Scen.Difficulty = DIFF_EASY;
                    break;

                case 1:
                    Scen.CDifficulty = DIFF_HARD;
                    Scen.Difficulty = DIFF_NORMAL;
                    break;

                case 2:
                    Scen.CDifficulty = DIFF_NORMAL;
                    Scen.Difficulty = DIFF_NORMAL;
                    break;

                case 3:
                    Scen.CDifficulty = DIFF_EASY;
                    Scen.Difficulty = DIFF_NORMAL;
                    break;

                case 4:
                    Scen.CDifficulty = DIFF_EASY;
                    Scen.Difficulty = DIFF_HARD;
                    break;
                }
            }
            DirectMissionDifficulty = -1;
#ifdef FIXIT_ANTS
            AntsEnabled = (strnicmp(Scen.ScenarioName, "SCA", 3) == 0);
#endif
            Session.Type = GAME_NORMAL;
            selection = SEL_START_NEW_GAME;
            directMission = true;
            process = false;
        } else {
            switch (StartMenu) {
            case START_SKIRMISH:
                Session.Type = GAME_SKIRMISH;
                selection = SEL_MULTIPLAYER_GAME;
                break;

            case START_LAN:
                Session.Type = GAME_IPX;
                selection = SEL_MULTIPLAYER_GAME;
                break;

            case START_ANT_MISSIONS:
                if (Is_Counterstrike_Installed()) {
                    AntsEnabled = true;
                    Session.Type = GAME_NORMAL;
                    selection = SEL_START_NEW_GAME;
                }
                break;

            default:
                break;
            }
        }
        StartMenu = START_MAIN_MENU;
    }

    /*
    **	Main menu processing.
    */
    /*
    ** A saved skirmish can turn the spawner on, but only for that game.
    */
    if (Spawner.IsActive && !Spawner.IsRequested) {
        Spawner.Stop_Playback();
    }

    /*
    ** The spawner replaces the menu.
    */
    if (Spawner.IsActive) {
        if (!Spawner.Start(gameloaded)) {
            return (false);
        }
        process = false;
    } else if (!directMission) {

        /*
        **	Menu selection processing loop
        */
        Theme.Queue_Song(THEME_CRUS);
    }

    /*
    ** If we're playing back a recording, load all pertinent values & skip
    ** the menu loop.  Hide the now-useless mouse pointer.
    */
    if (Session.Play && Start_Playback()) {
        process = false;
        Theme.Fade_Out();
    }

    while (process) {

        /*
        **	Redraw the title page if needed
        */
        if (display) {
            Hide_Mouse();

            /*
            **	Display the title page; fade it in if this is the first time
            **	through the loop, and the 'fade' flag is true
            */
            Load_Title_Page();
            GamePalette = CCPalette;

            HidPage.Blit(SeenPage);
            //				if (fade) {
            //					WhitePalette.Set();
            //					CCPalette.Set(FADE_PALETTE_SLOW, Call_Back);
            //					fade = false;
            //				} else {
            CCPalette.Set();
            //				}

            Set_Logic_Page(SeenBuff);
            display = false;
            Show_Mouse();
        } else {
            if (RunningAsDLL) { // PG
                return true;
                ;
            }
        }

        /*
        **	Display menu and fetch selection from player.
        */
        if (Special.IsFromInstall)
            selection = SEL_START_NEW_GAME;

        if (selection == SEL_NONE) {
#ifdef FIXIT_ANTS
            AntsEnabled = false;
#endif
            selection = Main_Menu(ATTRACT_MODE_TIMEOUT);
        }
        Call_Back();

        switch (selection) {

            /*
            **	Pick an expansion scenario.
            */
#ifdef FIXIT_VERSION_3
        case SEL_NEW_SCENARIO_CS:
        case SEL_NEW_SCENARIO_AM:
#else  //	FIXIT_VERSION_3
        case SEL_NEW_SCENARIO:
#endif //	FIXIT_VERSION_3
            Scen.CarryOverMoney = 0;
            IsTanyaDead = false;
            SaveTanya = false;

#ifdef FIXIT_VERSION_3
            if (Settings.Options.ExtendedMissionMenu) {
                if (Expansion_CS_Present() || Expansion_AM_Present()) {
                    int cd = 2;
                    if (Expansion_AM_Present()) {
                        cd = Expansion_CS_Present() ? 4 : 3; // 4 is either of the two discs
                    }
                    if (!Force_CD_Available(cd)) {
                        selection = SEL_NONE;
                        break;
                    }
                }
#ifdef FIXIT_CSII
                cdcheck = Expansion_AM_Present() ? (Expansion_CS_Present() ? 4 : 3) : 2;
#endif
                if (!Expansion_Dialog(false)) {
                    selection = SEL_NONE;
                    break;
                }
            } else if (selection == SEL_NEW_SCENARIO_CS) {
                if (!Force_CD_Available(2)) {
                    selection = SEL_NONE;
                    break;
                }
                if (!Expansion_Dialog(true)) {
                    selection = SEL_NONE;
                    break;
                }
            } else {
                if (!Force_CD_Available(3)) {
                    selection = SEL_NONE;
                    break;
                }
                if (!Expansion_Dialog(false)) {
                    selection = SEL_NONE;
                    break;
                }
            }
#else             //	FIXIT_VERSION_3
#ifdef FIXIT_CSII //	checked - ajw 9/28/98
            if (cs) {
                cdcheck = 2;
            }
            if (Is_Aftermath_Installed()) {
                if (!cdcheck) {
                    cdcheck = 3;
                } else {
                    cdcheck = 4; // special case: means check for 3 or 4
                }
            }
            if (!Force_CD_Available(cdcheck)) {
                return (false);
            }
#else
            if (!Force_CD_Available(2)) {
                return (false);
            }
#endif
            if (!Expansion_Dialog()) {
                selection = SEL_NONE;
                break;
            }
#endif //	FIXIT_VERSION_3

#ifdef FIXIT_DIFFICULTY
#ifdef FIXIT_CSII //	checked - ajw 9/28/98
            switch (Fetch_Difficulty(cdcheck >= 3)) {
#else
            switch (Fetch_Difficulty()) {
#endif
            case 0:
                Scen.CDifficulty = DIFF_HARD;
                Scen.Difficulty = DIFF_EASY;
                break;

            case 1:
                Scen.CDifficulty = DIFF_HARD;
                Scen.Difficulty = DIFF_NORMAL;
                break;

            case 2:
                Scen.CDifficulty = DIFF_NORMAL;
                Scen.Difficulty = DIFF_NORMAL;
                break;

            case 3:
                Scen.CDifficulty = DIFF_EASY;
                Scen.Difficulty = DIFF_NORMAL;
                break;

            case 4:
                Scen.CDifficulty = DIFF_EASY;
                Scen.Difficulty = DIFF_HARD;
                break;
            }
#endif
            Theme.Fade_Out();
            Theme.Queue_Song(THEME_FIRST);
            Session.Type = GAME_NORMAL;
            process = false;
            break;

        /*
        **	SEL_START_NEW_GAME: Play the game
        */
        case SEL_START_NEW_GAME:
            if (Special.IsFromInstall) {
                Scen.CDifficulty = DIFF_NORMAL;
                Scen.Difficulty = DIFF_NORMAL;
            } else {
                switch (Fetch_Difficulty()) {
                case 0:
                    Scen.CDifficulty = DIFF_HARD;
                    Scen.Difficulty = DIFF_EASY;
                    break;

                case 1:
                    Scen.CDifficulty = DIFF_HARD;
                    Scen.Difficulty = DIFF_NORMAL;
                    break;

                case 2:
                    Scen.CDifficulty = DIFF_NORMAL;
                    Scen.Difficulty = DIFF_NORMAL;
                    break;

                case 3:
                    Scen.CDifficulty = DIFF_EASY;
                    Scen.Difficulty = DIFF_NORMAL;
                    break;

                case 4:
                    Scen.CDifficulty = DIFF_EASY;
                    Scen.Difficulty = DIFF_HARD;
                    break;
                }
            }
            Scen.CarryOverMoney = 0;
            BuildLevel = 10;
            IsTanyaDead = false;
            SaveTanya = false;
            Whom = HOUSE_GOOD;

            if (!Special.IsFromInstall) {
#ifdef FIXIT_ANTS
                if (AntsEnabled) {
                    Scen.Set_Scenario_Name("SCA01EA.INI");
                } else {
#endif
#ifdef FIXIT_VERSION_3
                    switch (WWMessageBox().Process(TXT_CHOOSE, TXT_ALLIES, TXT_CANCEL, TXT_SOVIET)) {
                    case 2:
                        Scen.Set_Scenario_Name("SCU01EA.INI");
                        break;
                    default:
                        selection = SEL_NONE;
                        continue;
#else
                switch (WWMessageBox().Process(TXT_CHOOSE, TXT_ALLIES, TXT_SOVIET)) {
                case 1:
                    Scen.Set_Scenario_Name("SCU01EA.INI");
                    break;
                default:
#endif
                    case 0:
                        if (Is_Demo()) {
                            Scen.Set_Scenario_Name("SCG02EA.INI");
                        } else {
                            Scen.Set_Scenario_Name("SCG01EA.INI");
                        }
                        break;
                    }
#ifdef FIXIT_ANTS
                }
#endif
                Theme.Fade_Out();
                Load_Title_Page();
            } else {
                Theme.Fade_Out();
#ifdef DVD // Denzil			ajw Presumably a bug fix.
                Choose_Side();
                Hide_Mouse();
#else
                Hide_Mouse();
                Choose_Side();
#endif
                if (CurrentCD == 0) {
                    Scen.Set_Scenario_Name("SCG01EA.INI");
                } else {
                    Scen.Set_Scenario_Name("SCU01EA.INI");
                }
            }

            Session.Type = GAME_NORMAL;
            process = false;
            break;

        /*
        **	Load a saved game.
        */
        case SEL_LOAD_MISSION:
            switch (Select_Load_Menu_Type()) {
            case SELECT_LOAD_SAVEGAME:
                if (LoadOptionsClass(LoadOptionsClass::LOAD).Process()) {
                    Theme.Queue_Song(THEME_FIRST);
                    process = false;
                    gameloaded = true;
                }
                break;

            case SELECT_LOAD_REPLAY:
                if (Select_Replay() && Start_Playback()) {
                    Session.Attract = false;
                    process = false;
                    Theme.Fade_Out();
                }
                break;

            default:
                break;
            }

            if (process) {
                display = true;
                selection = SEL_NONE;
            }
            break;

        /*
        **	SEL_MULTIPLAYER_GAME: set 'Session.Type' to NULL-modem, modem, or
        **	network play.
        */
        case SEL_MULTIPLAYER_GAME:
#ifdef WOLAPI_INTEGRATION
            if (!pWolapi) {
#endif
                switch (Session.Type) {

                /*
                **	If 'Session.Type' isn't already set up for a multiplayer game,
                **	we must prompt the user for which type of multiplayer game
                **	they want.
                */
                case GAME_NORMAL:
                    Session.Type = Select_MPlayer_Game();
                    if (Session.Type == GAME_NORMAL) { // 'Cancel'
                        display = true;
                        selection = SEL_NONE;
                    }
                    break;

                case GAME_SKIRMISH:
#ifndef REMASTER_BUILD
                    if (!Com_Scenario_Dialog(true)) {
                        Session.Type = Select_MPlayer_Game();
                        if (Session.Type == GAME_NORMAL) { // user hit Cancel
                            display = true;
                            selection = SEL_NONE;
                        }
                    } else {
                        //	Ever hits? Session.Type set to GAME_SKIRMISH without user selecting in
                        // Select_MPlayer_Game();
#ifdef FIXIT_VERSION_3
                        //	If mission is Counterstrike, CS CD will be required. But aftermath units require AM CD.
                        bAftermathMultiplayer =
                            Is_Aftermath_Installed() && !Is_Mission_Counterstrike(Scen.ScenarioName);
                        //	ajw I'll bet this was needed before also...
                        Session.ScenarioIsOfficial = Session.Scenarios[Session.Options.ScenarioIndex]->Get_Official();
#endif
                    }
#endif // PG
                    break;

#ifndef WOLAPI_INTEGRATION
                /*
                ** Handle being spawned from WChat. Internet play based on IPX code.
                */
                case GAME_INTERNET:
                    break;

#endif //	!WOLAPI_INTEGRATION
                }
#ifdef WOLAPI_INTEGRATION
            } //	if( !pWolapi )

            if (pWolapi)
                Session.Type = GAME_INTERNET;
#endif
            // debugprint( "Session.Type = %i\n", Session.Type );
            switch (Session.Type) {
#ifndef WOLAPI_INTEGRATION
            case GAME_INTERNET:
#endif
            case GAME_SKIRMISH:
                Theme.Fade_Out();
                process = false;
#ifdef FIXIT_VERSION_3
                Options.ScoreVolume = Options.MultiScoreVolume;
#else
                Options.ScoreVolume = 0;
#endif
                break;

#ifdef WOLAPI_INTEGRATION //	implies also WINSOCK_IPX
            case GAME_INTERNET:
                if (PacketTransport)
                    delete PacketTransport;
#ifdef NETWORKING
                PacketTransport = new UDPInterfaceClass;
#endif
                assert(PacketTransport != NULL);
                if (PacketTransport->Init()) {
                    switch (WOL_Main()) {
                    case 1:
                        //	Start game.
#ifdef FIXIT_VERSION_3
                        Options.ScoreVolume = Options.MultiScoreVolume;
#else
                        Options.ScoreVolume = 0;
#endif
                        process = false;
                        Theme.Fade_Out();
                        break;
                    case 0:
                        //	User cancelled.
                        Session.Type = GAME_NORMAL;
                        display = true;
                        selection = SEL_MULTIPLAYER_GAME; // SEL_NONE;
                        delete PacketTransport;
                        PacketTransport = NULL;
                        break;
                    case -1:
                        //	Patch was downloaded. Exit app.
                        Theme.Fade_Out();
                        BlackPalette.Set(FADE_PALETTE_SLOW);
                        return false;
                    }
                } else {
                    Session.Type = GAME_NORMAL;
                    display = true;
                    selection = SEL_MULTIPLAYER_GAME; // SEL_NONE;
                    delete PacketTransport;
                    PacketTransport = NULL;
                }
                break;
#endif

            /*
            **	Network (IPX): start a new network game.
            */
            case GAME_IPX:
                WWDebugString("RA95 - Game type is IPX.\n");
                /*
                ** Init network system & remote-connect
                */
#ifdef NETWORKING
                if (PacketTransport)
                    delete PacketTransport;

                PacketTransport = new UDPInterfaceClass;
                assert(PacketTransport != NULL);

                WWDebugString("RA95 - About to call Init_Network.\n");
                if (Session.Type == GAME_IPX && Init_Network() && Remote_Connect()) {
#ifdef FIXIT_VERSION_3
                    Options.ScoreVolume = Options.MultiScoreVolume;
#else
                    Options.ScoreVolume = 0;
#endif
                    process = false;
                    Theme.Fade_Out();
                } else { // user hit cancel, or init failed
#endif
                    Session.Type = GAME_NORMAL;
                    display = true;
                    selection = SEL_NONE;
#ifdef NETWORKING
                    delete PacketTransport;
                    PacketTransport = NULL;
                }
#endif
                break;
            }
            break;

        /*
        **	Play a VQ
        */
        case SEL_INTRO:
            Theme.Fade_Out();
            if (Debug_Flag) {
                Play_Intro(Debug_Flag);
            } else {
                Hide_Mouse();
                VisiblePage.Clear();
                Show_Mouse();
                Play_Movie(VQ_INTRO_MOVIE, THEME_NONE, true); // no transition picture to briefing
                Keyboard->Clear();
                Play_Movie(VQ_SIZZLE, THEME_NONE, true);
                Play_Movie(VQ_SIZZLE2, THEME_NONE, true);
                Play_Movie(VQ_SIZZLE3, THEME_NONE, true);
                Play_Movie(VQ_SIZZLE4, THEME_NONE, true);
                Play_Movie(VQ_INTROX, THEME_NONE, true);
                //						Play_Movie(VQ_INTRO_MOVIE, THEME_NONE, false);		// has transitino picture to
                //briefing
            }
            Theme.Queue_Song(THEME_CRUS);
            display = true;
            fade = true;
            selection = SEL_NONE;
            break;

        /*
        **	Exit to DOS.
        */
        case SEL_EXIT:
            Theme.Fade_Out();
            BlackPalette.Set(FADE_PALETTE_SLOW);
            return (false);

        /*
        **	Display the hall of fame.
        */
        case SEL_FAME:
            break;

        case SEL_TIMEOUT:
            if (Session.Attract && Start_Playback()) {
                process = false;
                Theme.Fade_Out();
            } else {
                selection = SEL_NONE;
            }
            break;

        default:
            break;
        }
    }

    /*
    **	Don't carry stray keystrokes into game.
    */
    Keyboard->Clear();

    /*
    ** Initialize the random number generator(s)
    */
    Init_Random();

    /*
    ** Save initialization values if we're recording this game.
    */
    if (!gameloaded && !Session.LoadGame) {
        Start_Recording(false);
    }

#ifdef FIXIT_CSII //	checked - ajw 9/28/98
    switch (Session.Type) {
    case GAME_IPX:
#ifdef FIXIT_VERSION_3
        if (!bAftermathMultiplayer) {
#else
        if (PlayingAgainstVersion < VERSION_AFTERMATH_CS) {
#endif
            NewUnitsEnabled = SecretUnitsEnabled = false;
        } else {
            NewUnitsEnabled = true;
        }
        //			debugprint( "Non Internet game: NewUnitsEnabled = %i\n", NewUnitsEnabled );
        break;
    case GAME_INTERNET:
#if (0)
        if (!pWolapi) {
            //				debugprint( "pWolapi is null on internet game!" );
            Fatal("pWolapi is null on internet game!");
        }
        // if( pWolapi->bEnableNewAftermathUnits )
        if (bAftermathMultiplayer)
            NewUnitsEnabled = true;
        else
            NewUnitsEnabled = SecretUnitsEnabled = false;
//			debugprint( "Internet game: NewUnitsEnabled = %i\n", NewUnitsEnabled );
#endif
        break;
    default:
        break;
    }
#endif
    /*
    **	Load the scenario.  Don't specify a variation, to make 'Set_Scenario_Name()' pick a random one.
    **	Skip this if we've already loaded a save-game.
    */
    if (!gameloaded && !Session.LoadGame) {
        /*
        ** Start_Scenario() changes the palette; so, fade out & clear the screen
        ** before calling it.
        */
        Hide_Mouse();

        if (selection != SEL_START_NEW_GAME) {
            BlackPalette.Set(FADE_PALETTE_MEDIUM, Call_Back);
            HiddenPage.Clear();
            VisiblePage.Clear();
        }
        Show_Mouse();
        // Mono_Printf("About to call Start Scenario with %s\n", Scen.ScenarioName);
        if (!Start_Scenario(Scen.ScenarioName)) {
            return (false);
        }
        if (Is_Playback_Continued() && Scen.IsInheritTimer) {
            Scen.MissionTimer = Scen.CarryOverTimer;
            Scen.MissionTimer.Start();
        }
        if (Special.IsFromInstall)
            Show_Mouse();
        Special.IsFromInstall = false;
    }

    /*
    **	For multiplayer games, initialize the inter-player message system.
    **	Do this after loading the scenario, so the map's upper-left corner is
    **	properly set.
    */
    Session.Messages.Init(Map.TacPixelX,
                          Map.TacPixelY,           // x,y for messages
                          6,                       // max # msgs
                          MAX_MESSAGE_LENGTH - 14, // max msg length
                          7 * RESFACTOR,           // font height in pixels
                          -1,
                          -1,                      // x,y for edit line (appears above msgs)
                          0,                       // BG		1,							// enable edit overflow
                          20,                      // min,
                          MAX_MESSAGE_LENGTH - 14, //    max for trimming overflow
                          Map.TacScreenWidth);     // Width in pixels of buffer

#ifndef REMASTER_BUILD
    if (!gameloaded && !Session.LoadGame) {
        Announce_Start_Allies();
    }
#endif

#ifdef NETWORKING
    Assign_Message_Keys();
#endif

    if (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH && !Session.Play) {
        Session.Create_Connections();
    }

    /*
    ** If this isnt an internet game that set the unit build rate to its default value
    */
    if (Session.Type != GAME_INTERNET && !Spawner.IsActive) {
        UnitBuildPenalty = 100;
    }

    /*
    **	Hide the SeenPage; force the map to render one frame.  The caller can
    **	then fade the palette in.
    **	(If we loaded a game, this step will fade out the title screen.  If we
    **	started a scenario, Start_Scenario() will have played a couple of VQ
    **	movies, which will have cleared the screen to black already.)
    */
    Call_Back();
    Hide_Mouse();
    BlackPalette.Set(FADE_PALETTE_MEDIUM, Call_Back);
    //	Fade_Palette_To(BlackPalette, FADE_PALETTE_MEDIUM, Call_Back);
    HiddenPage.Clear();
    VisiblePage.Clear();
    Show_Mouse();

    Set_Logic_Page(SeenBuff);
    /*
    ** Sidebar is always active in hi-res.
    */
    if (!Options.ToggleSidebar) {
        Map.SidebarClass::Activate(1);
    }
    Map.Flag_To_Redraw();
    Call_Back();
    Map.Render();

    return (true);
}

/***********************************************************************************************
 * Play_Intro -- plays the introduction & logo movies                                          *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *		none. *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *		none. *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/06/1995 BRR : Created.                                                                 *
 *   05/08/1996 JLB : Modified for Red Alert and direction control.                            *
 *=============================================================================================*/
static void Play_Intro(bool sequenced)
{
    static VQType _counter = VQ_FIRST;

    Keyboard->Clear();
    if (sequenced) {
        if (_counter <= VQ_FIRST)
            _counter = VQ_COUNT;
        if (_counter == VQ_COUNT)
            _counter--;
        if (_counter == VQ_REDINTRO)
            _counter--;
        if (_counter == VQ_TITLE)
            _counter--;
        Hide_Mouse();
        VisiblePage.Clear();
        Show_Mouse();
        Play_Movie(VQType(_counter--), THEME_NONE);

        //		Show_Mouse();
    } else {
        VQType intro = RESFACTOR == 1 ? VQ_TITLE : VQ_REDINTRO;

        Hide_Mouse();
        VisiblePage.Clear();
        Show_Mouse();
        Play_Movie(intro, THEME_NONE, false);
    }
}

/***********************************************************************************************
 * Anim_Init -- Initialize the VQ animation control structure.                                 *
 *                                                                                             *
 *    VQ animations are controlled by a structure passed to the VQ player. This routine        *
 *    initializes the structure to values required by C&C.                                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Only need to call this routine once at the beginning of the game.               *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/20/1994 JLB : Created.                                                                 *
 *=============================================================================================*/

#ifdef DSOUND_BUILD
extern LPDIRECTSOUND SoundObject;
extern LPDIRECTSOUNDBUFFER PrimaryBufferPtr;
#endif
#ifdef MOVIE640
GraphicBufferClass VQ640(640, 400, nullptr);
#endif
void Anim_Init(void)
{
#ifndef REMASTER_BUILD
    /* Configure player with INI file */
    VQA_DefaultConfig(&AnimControl);
    AnimControl.DrawFlags = VQACFGF_TOPLEFT;
    AnimControl.DrawFlags |= VQACFGF_BUFFER;
    // AnimControl.DrawFlags |= VQACFGF_NODRAW;
    // BG - M. Grayford says turn this off	AnimControl.DrawFlags |= VQACFGF_NOSKIP;

    AnimControl.DrawFlags |= VQACFGF_NOSKIP;
    AnimControl.FrameRate = -1;
    AnimControl.DrawRate = -1;
    AnimControl.DrawerCallback = VQ_Call_Back;
    AnimControl.ImageWidth = 320;
    AnimControl.ImageHeight = 200;
    AnimControl.ImageBuf = (unsigned char*)SysMemPage.Get_Offset();
#ifdef MOVIE640
    if (IsVQ640) {
        AnimControl.ImageWidth = 640;
        AnimControl.ImageHeight = 400;
        AnimControl.ImageBuf = (unsigned char*)VQ640.Get_Offset();
    }
#endif
    AnimControl.Vmode = 0;
    AnimControl.OptionFlags |= VQAOPTF_CAPTIONS | VQAOPTF_EVA;
    if (SlowPalette) {
        AnimControl.OptionFlags |= VQAOPTF_SLOWPAL;
    }
#ifdef DSOUND_BUILD
    AnimControl.SoundObject = SoundObject;
    AnimControl.PrimaryBufferPtr = PrimaryBufferPtr;
#endif
    if (MonoClass::Is_Enabled()) {
        AnimControl.OptionFlags |= VQAOPTF_MONO;
    }
#endif
}

/***********************************************************************************************
 * Parse_Command_Line -- Parses the command line parameters.                                   *
 *                                                                                             *
 *    This routine should be called before the graphic mode is initialized. It examines the    *
 *    command line parameters and sets the appropriate globals. If there is an error, then     *
 *    it outputs a command summary and then returns false.                                     *
 *                                                                                             *
 * INPUT:   argc  -- The number of command line arguments.                                     *
 *                                                                                             *
 *          argv  -- Pointer to character string array that holds the individual arguments.    *
 *                                                                                             *
 * OUTPUT:  bool; Was the command line parsed successfully?                                    *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/18/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool Parse_Command_Line(int argc, char* argv[])
{
    /*
    **	Parse the command line and set globals to reflect the parameters
    **	passed in.
    */
    Whom = HOUSE_GOOD;
    Special.Init();

    Debug_Unshroud = false;

    for (int index = 1; index < argc; index++) {
        char* string; // Pointer to argument.
        int code = 0;

        char arg_string[512];
        int str_len = strlen(argv[index]);
        char* src = argv[index];
        char* dest = arg_string;
        for (int i = 0; i < str_len; i++) {
            if (*src == '\"') {
                src++;
            } else {
                *dest++ = *src++;
            }
        }
        *dest++ = 0;
        string = arg_string;
        strupr(string);

        // string = strupr(argv[index]);

        /*
        **	Print usage text only if requested.
        */
        if (stricmp("/?", string) == 0 || stricmp("-?", string) == 0 || stricmp("-h", string) == 0
            || stricmp("/h", string) == 0) {
            /*
            **	Unrecognized command line parameter... Display usage
            **	and then exit.
            */
            puts(TEXT_OPTIONS);
            return (false);
        }

        /*
        **	Go straight to a part of the main menu.
        */
        if (stricmp(string, "-SKIRMISH") == 0) {
            StartMenu = START_SKIRMISH;
            continue;
        }
#ifdef NETWORKING
        if (stricmp(string, "-LAN") == 0) {
            StartMenu = START_LAN;
            continue;
        }
#endif
        if (stricmp(string, "-ANTMISSIONS") == 0) {
            StartMenu = START_ANT_MISSIONS;
            continue;
        }

        if (stricmp(string, "-TRIGGERPERSISTENCE") == 0 || stricmp(string, "/TRIGGERPERSISTENCE") == 0) {
            TriggerPersistence_Switch = true;
            Settings.Options.TriggerPersistence = true;
            continue;
        }

        /*
        **	Start a mission directly, with an optional difficulty.
        */
        if (stricmp(string, "-EASY") == 0) {
            DirectMissionDifficulty = 0;
            continue;
        }
        if (stricmp(string, "-MEDIUM") == 0) {
            DirectMissionDifficulty = 1;
            continue;
        }
        if (stricmp(string, "-NORMAL") == 0) {
            DirectMissionDifficulty = 2;
            continue;
        }
        if (stricmp(string, "-HARD") == 0) {
            DirectMissionDifficulty = 4;
            continue;
        }
        if (stricmp(string, "-MISSION") == 0 || strnicmp(string, "-MISSION=", 9) == 0) {
            char const* value = NULL;
            char raw[64];
            raw[0] = '\0';
            if (string[8] == '=') {
                value = &string[9];
            } else if (index + 1 < argc) {
                value = argv[++index];
            }
            if (value != NULL) {
                int n = 0;
                for (char const* src = value; *src != '\0' && n < (int)sizeof(raw) - 1; src++) {
                    if (*src != '"') {
                        raw[n++] = *src;
                    }
                }
                raw[n] = '\0';
                strupr(raw);
            }
            if (raw[0] != '\0' && strchr(raw, '.') == NULL
                && strlen(raw) + 4 < sizeof(raw)) {
                strcat(raw, ".INI");
            }
            if (raw[0] != '\0' && CCFileClass(raw).Is_Available()) {
                strncpy(DirectMissionName, raw, sizeof(DirectMissionName) - 1);
                DirectMissionName[sizeof(DirectMissionName) - 1] = '\0';
            } else {
                DirectMissionName[0] = '\0';
            }
            continue;
        }

        /*
        **	A scenario file name on the command line starts that mission.
        */
        if (DirectMissionName[0] == '\0' && string[0] != '-' && string[0] != '/') {
            char probe[64];
            strncpy(probe, string, sizeof(probe) - 1);
            probe[sizeof(probe) - 1] = '\0';
            if (strstr(probe, ".INI") == NULL && strlen(probe) + 4 < sizeof(probe)) {
                strcat(probe, ".INI");
            }
            if (CCFileClass(probe).Is_Available()) {
                strcpy(DirectMissionName, probe);
                continue;
            }
        }

        bool processed = true;
        unsigned ob = unsigned(Obfuscate(string));

        /*
        **	Check to see if the parameter is a cheat enabling one.
        */
        unsigned const* optr = &CheatCodes[0];
        while (*optr) {
            if (*optr++ == ob) {
                Debug_Playtest = true;
                Debug_Flag = true;
                break;
            }
        }

        /*
        **	Check to see if the parameter is a cheat enabling one.
        */
        optr = &PlayCodes[0];
        while (*optr) {
            if (*optr++ == ob) {
                Debug_Playtest = true;
                Debug_Flag = true;
                break;
            }
        }

        switch (ob) {

#ifdef VIRGIN_CHEAT_KEYS
        case PARM_PLAYTEST:
            Debug_Playtest = true;
            break;
#endif

        /*
        ** Special flag - is C&C being run from the install program?
        */
        case PARM_INSTALL:
            Special.IsFromInstall = true;
            // If uncommented, will disable the <ESC> key during the first movie run.
            //				BreakoutAllowed = false;
            break;

        default:
            processed = false;
            break;
        }
        if (processed)
            continue;

#ifdef CHEAT_KEYS
        /*
        **	Validate the map each frame.
        */
        if (stricmp(string, "-CHECKMAP") == 0) {
            Debug_Check_Map = true;
            continue;
        }

#endif

        /*
        **	File search path override.
        */
        if (strstr(string, "-CD")) {
            CCFileClass::Set_Search_Drives(&string[3]);
            continue;
        }

#if (0)
        /*
        ** Build speed modifier
        */
        if (strstr(string, "-UNITRATE:")) {
            int unit_rate;
            sscanf(string, "-UNITRATE:%d", &unit_rate);
            UnitBuildPenalty = unit_rate;
        }
#endif //(0)

        /*
        **	Set the Net Stealth option
        */
        if (strstr(string, "-STEALTH")) {
            Session.NetStealth = true;
            continue;
        }

        /*
        **	Set the Net Protection option
        */
        if (strstr(string, "-MESSAGES")) {
            Session.NetProtect = false;
            continue;
        }

        /*
        ** Start the game that is described in SPAWN.INI.
        */
        if (stricmp(string, "-SPAWN") == 0) {
            Spawner.IsRequested = true;
            continue;
        }

        /*
        **	Start minimized and keep running without the focus
        */
        if (stricmp(string, "-MINIMIZED") == 0) {
            Settings.Startup.Minimized = true;
            continue;
        }

        /*
        **	Run without opening an audio device
        */
        if (stricmp(string, "-NOAUDIO") == 0) {
            Settings.Startup.NoAudio = true;
            continue;
        }

        /*
        **	Go to the main menu without playing the startup movie
        */
        if (stricmp(string, "-NOINTRO") == 0) {
            Settings.Startup.NoIntro = true;
            continue;
        }

        /*
        **	Only accept network connections from this computer
        */
        if (stricmp(string, "-LOCALHOST") == 0) {
            Settings.Startup.LocalhostOnly = true;
            continue;
        }

        /*
        **	Allow "attract" mode
        */
        if (strstr(string, "-ATTRACT")) {
            Session.Attract = true;
            continue;
        }

#ifdef CHEAT_KEYS
        /*
        **	Specify the random number seed (for debugging)
        */
        if (strstr(string, "-SEED")) {
            CustomSeed = (unsigned short)(atoi(string + strlen("SEED")));
            continue;
        }
#endif

#ifdef NEVER
        /*
        **	Handle the prog init differently in this case.
        */
        if (strstr(string, "-V")) {
            continue;
        }
#endif

#ifdef CHEAT_KEYS
        if (strstr(string, "-NOMOVIES")) {
            bNoMovies = true;
        }
#endif

        /*
        **	Special command line control parsing.
        */
        if (strnicmp(string, "-X", strlen("-O")) == 0) {
            string += strlen("-X");
            while (*string) {
                char code = *string++;
                switch (toupper(code)) {

#ifdef CHEAT_KEYS
                /*
                **	Monochrome debug screen enable.
                */
                case 'M':
                    MonoClass::Enable();
                    break;

                /*
                **	Inert weapons -- no units take damage.
                */
                case 'I':
                    Special.IsInert = true;
                    break;

                /*
                **	Hussled recharge timer.
                */
                case 'H':
                    Special.IsSpeedBuild = true;
                    break;

                /*
                **	Print lots of debug stuff about events & packets
                */
                case 'P':
                    Debug_Print_Events = true;
                    break;
#endif

                /*
                **	"Record" a multi-player game
                */
                case 'X':
                    Session.Record = 1;
                    break;

                /*
                **	"Play Back" a multi-player game
                */
                case 'Y':
                    Session.Play = 1;
                    break;

                /*
                **	Quiet mode override control.
                */
                case 'Q':
                    Debug_Quiet = true;
                    break;

                default:
                    puts(TEXT_INVALID);
                    return (false);
                }
            }

            continue;
        }
    }
    return (true);
}

/***********************************************************************************************
 * Obfuscate -- Sufficiently transform parameter to thwart casual hackers.                     *
 *                                                                                             *
 *    This routine borrows from CRC and PGP technology to sufficiently alter the parameter     *
 *    in order to make it difficult to reverse engineer the key phrase. This is designed to    *
 *    be used for hidden game options that will be released at a later time over Westwood's    *
 *    Web page or through magazine hint articles.                                              *
 *                                                                                             *
 *    This algorithm is cryptographically categorized as a "one way hash".                     *
 *                                                                                             *
 *    Since this is a one way transformation, it becomes much more difficult to reverse        *
 *    engineer the pass phrase even if the resultant pass code is known. This has an added     *
 *    benefit of making this algorithm immune to traditional cryptographic attacks.            *
 *                                                                                             *
 *    The largest strength of this transformation algorithm lies in the restriction on the     *
 *    source vector being legal ASCII uppercase characters. This restriction alone makes even  *
 *    a simple CRC transformation practically impossible to reverse engineer. This algorithm   *
 *    uses far more than a simple CRC transformation to achieve added strength from advanced   *
 *    attack methods.                                                                          *
 *                                                                                             *
 * INPUT:   string   -- Pointer to the key phrase that will be transformed into a code.        *
 *                                                                                             *
 * OUTPUT:  Returns with the code that the key phrase is translated into.                      *
 *                                                                                             *
 * WARNINGS:   A zero length pass phrase results in a 0x00000000 result code.                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
unsigned Obfuscate(char const* string)
{
    char buffer[1024];

    if (!string)
        return (0);
    memset(buffer, '\xA5', sizeof(buffer));

    /*
    **	Copy key phrase into a working buffer. This hides any transformation done
    **	to the string.
    */
    strncpy(buffer, string, sizeof(buffer));
    buffer[sizeof(buffer) - 1] = '\0';
    int length = strlen(buffer);

    /*
    **	Only upper case letters are significant.
    */
    strupr(buffer);

    /*
    **	Ensure that only visible ASCII characters compose the key phrase. This
    **	discourages the direct forced illegal character input method of attack.
    */
    int index;
    for (index = 0; index < length; index++) {
        if (!isgraph(buffer[index])) {
            buffer[index] = 'A' + (index % 26);
        }
    }

    /*
    **	Increase the strength of even short pass phrases by extending the
    **	length to be at least a minimum number of characters. This helps prevent
    **	a weak pass phrase from compromising the obfuscation process. This
    **	process also forces the key phrase to be an even multiple of four.
    **	This is necessary to support the cypher process that occurs later.
    */
    if (length < 16 || (length & 0x03)) {
        int maxlen = 16;
        if (((length + 3) & 0x00FC) > maxlen) {
            maxlen = ((length + 3) & 0x00FC);
        }
        for (index = length; index < maxlen; index++) {
            buffer[index] = 'A' + ((('?' ^ buffer[index - length]) + index) % 26);
        }
        length = index;
        buffer[length] = '\0';
    }

    /*
    **	Transform the buffer into a number. This transformation is character
    **	order dependant.
    */
    int code = Calculate_CRC(buffer, length);

    /*
    **	Record a copy of this initial transformation to be used in a later
    **	self referential transformation.
    */
    int copy = code;

    /*
    **	Reverse the character string and combine with the previous transformation.
    **	This doubles the workload of trying to reverse engineer the CRC calculation.
    */
    strrev(buffer);
    code ^= Calculate_CRC(buffer, length);

    /*
    **	Perform a self referential transformation. This makes a reverse engineering
    **	by using a cause and effect attack more difficult.
    */
    code = code ^ copy;

    /*
    **	Unroll and combine the code value into the pass phrase and then perform
    **	another self referential transformation. Although this is a trivial cypher
    **	process, it gives the sophisticated hacker false hope since the strong
    **	cypher process occurs later.
    */
    strrev(buffer); // Restore original string order.
    for (index = 0; index < length; index++) {
        code ^= (unsigned char)buffer[index];
        unsigned char temp = (unsigned char)code;
        buffer[index] ^= temp;
        code >>= 8;
        code |= (((int)temp) << 24);
    }

    /*
    **	Introduce loss into the vector. This strengthens the key against traditional
    **	cryptographic attack engines. Since this also weakens the key against
    **	unconventional attacks, the loss is limited to less than 10%.
    */
    for (index = 0; index < length; index++) {
        static unsigned char _lossbits[] = {0x00, 0x08, 0x00, 0x20, 0x00, 0x04, 0x10, 0x00};
        static unsigned char _addbits[] = {0x10, 0x00, 0x00, 0x80, 0x40, 0x00, 0x00, 0x04};

        buffer[index] |= _addbits[index % (sizeof(_addbits) / sizeof(_addbits[0]))];
        buffer[index] &= ~_lossbits[index % (sizeof(_lossbits) / sizeof(_lossbits[0]))];
    }

    /*
    **	Perform a general cypher transformation on the vector
    **	and use the vector itself as the cypher key. This is a variation on the
    **	cypher process used in PGP. It is a very strong cypher process with no known
    **	weaknesses. However, in this case, the cypher key is the vector itself and this
    **	opens up a weakness against attacks that have access to this transformation
    **	algorithm. The sheer workload of reversing this transformation should be enough
    **	to discourage even the most determined hackers.
    */
    for (index = 0; index < length; index += 4) {
        short key1 = buffer[index];
        short key2 = buffer[index + 1];
        short key3 = buffer[index + 2];
        short key4 = buffer[index + 3];
        short val1 = key1;
        short val2 = key2;
        short val3 = key3;
        short val4 = key4;

        val1 *= key1;
        val2 += key2;
        val3 += key3;
        val4 *= key4;

        short s3 = val3;
        val3 ^= val1;
        val3 *= key1;
        short s2 = val2;
        val2 ^= val4;
        val2 += val3;
        val2 *= key3;
        val3 += val2;

        val1 ^= val2;
        val4 ^= val3;

        val2 ^= s3;
        val3 ^= s2;

        buffer[index] = (char)val1;
        buffer[index + 1] = (char)val2;
        buffer[index + 2] = (char)val3;
        buffer[index + 3] = (char)val4;
    }

    /*
    **	Convert this final vector into a cypher key code to be
    **	returned by this routine.
    */
    code = Calculate_CRC(buffer, length);

    /*
    **	Return the final code value.
    */
    return (code);
}

/***************************************************************************
 * Init_Random -- Initializes the random-number generator                  *
 *                                                                         *
 * INPUT:                                                                  *
 *		none.																						*
 *                                                                         *
 * OUTPUT:                                                                 *
 *		none.																						*
 *                                                                         *
 * WARNINGS:                                                               *
 *		none.																						*
 *                                                                         *
 * HISTORY:                                                                *
 *   12/04/1995 BRR : Created.                                             *
 *=========================================================================*/
void Init_Random(void)
{
    /*
    ** Initialize RNG with the current system time in seconds.
    */
    CryptRandom.Seed_Long(time(NULL));

#ifdef FIXIT_MULTI_SAVE
    //
    // If we've loaded a multiplayer save game, return now; the random #
    // class is loaded along with ScenarioClass.
    //
    if (Session.LoadGame) {
        return;
    }

    //
    // If we're playing a recording, the Seed and the state of the
    // random # class are loaded in Start_Playback().
    //
    if (Session.Play) {
        RandNumb = Seed;
        return;
    }
#else
    /*
    ** Do nothing if we've loaded a multiplayer game, or we're playing back
    ** a recording; the random number generator is initialized by loading
    ** the game.
    */
    if (Session.LoadGame || Session.Play) {
        RandNumb = Seed;
        Scen.RandomNumber = Seed;
        return;
    }
#endif // FIXIT_MULTI_SAVE

    /*
    **	Initialize the random number Seed.  For multiplayer, this will have been done
    ** in the connection dialogs.  For single-player games, AND if we're not playing
    ** back a recording, init the Seed to a random value.
    */
    if (Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH && !Session.Play) {

        /*
        ** Set the optional user-specified seed
        */
        if (CustomSeed != 0) {
            Seed = CustomSeed;
        } else {
            srand((unsigned)time(NULL));
            Seed = rand();
        }
    }

    /*
    **	Initialize the random-number generators
    */
    Scen.RandomNumber = Seed;
    RandNumb = Seed;
}

#ifndef REMASTER_BUILD
/*
** The player colors that are not in PALETTE.CPS, from light to dark. They only use palette entries that are the same in
** every theater and that are not animated.
**
** White, black and flaming blue are from the ra303p-iran patch. Fire is Nyerguds' color of that name for Tiberian Dawn,
** matched to the palette of Red Alert.
*/
static unsigned char const ExtraColorRamps[][16] = {
    {15, 15, 128, 128, 128, 132, 132, 133, 136, 137, 138, 138, 139, 139, 141, 143},   // PCOLOR_WHITE
    {138, 139, 140, 140, 141, 141, 142, 142, 143, 143, 19, 18, 17, 17, 12, 12},       // PCOLOR_BLACK
    {160, 161, 192, 193, 194, 195, 196, 197, 198, 198, 199, 199, 173, 174, 175, 175}, // PCOLOR_FLAMING_BLUE
    {144, 144, 124, 124, 124, 125, 125, 3, 3, 126, 126, 126, 127, 127, 154, 155},     // PCOLOR_BRIGHT_GREEN
    {79, 78, 1, 1, 1, 1, 1, 1, 1, 1, 1, 172, 172, 173, 174, 175},                     // PCOLOR_MAGENTA
    {156, 5, 5, 5, 157, 157, 157, 158, 158, 159, 214, 215, 216, 218, 220, 222},       // PCOLOR_BRIGHT_YELLOW
    {168, 169, 169, 170, 170, 171, 171, 172, 172, 173, 173, 174, 174, 175, 175, 12},  // PCOLOR_NAVY
    {156, 157, 158, 159, 229, 229, 231, 233, 214, 215, 216, 217, 218, 219, 220, 222}, // PCOLOR_FIRE
};

/*
** P084 map-only remaps. They replace the ramps of two extra player colors when the local option is
** on, keeping the original eight colors, PCOLOR_COUNT and the 16-player color numbers unchanged.
*/
static unsigned char const TrueGrayRamp[16] = {
    128, 128, 129, 129, 130, 131, 132, 133, 134, 135, 136, 137, 138, 139, 140, 141
};
static unsigned char const DirtyGreenRamp[16] = {
    144, 144, 124, 124, 124, 125, 125, 125, 3, 3, 126, 126, 126, 127, 127, 127
};

/*
** Local remaps for the two houses chosen by the local options TrueGrayHouse and
** DirtyGreenHouse. They are built from the same ramps regardless of ExtraMapColors.
*/
static unsigned char LocalExtraColorRemaps[2][256];

static void Build_Local_Extra_Color_Ramps(GraphicViewPortClass& page)
{
    for (int i = 0; i < 256; i++) {
        LocalExtraColorRemaps[0][i] = i;
        LocalExtraColorRemaps[1][i] = i;
    }
    for (int x = 0; x < 16; x++) {
        int const source = page.Get_Pixel(x, 0);
        LocalExtraColorRemaps[0][source] = TrueGrayRamp[x];
        LocalExtraColorRemaps[1][source] = DirtyGreenRamp[x];
    }
}

unsigned char const* Local_Extra_Color_Remap(int house_id)
{
    switch (Classic_Extra_Color_House(house_id, Settings.Options.TrueGrayHouse, Settings.Options.DirtyGreenHouse)) {
        case 1:
            return LocalExtraColorRemaps[0];
        case 2:
            return LocalExtraColorRemaps[1];
        default:
            return NULL;
    }
}

/*
** Text in these colors needs lighter shades than the units, or it can't be read on the dark background.
*/
static struct
{
    PlayerColorType Color;
    unsigned char Shades[6];
} const DarkColorText[] = {
    {PCOLOR_BLACK, {132, 133, 134, 135, 136, 137}},
    {PCOLOR_NAVY, {165, 165, 166, 167, 168, 169}},
};

/***********************************************************************************************
 * Add_Extra_Color_Ramps -- Adds the extra player colors to the rows of PALETTE.CPS.           *
 *                                                                                             *
 *    The rows of the player colors have to be in the order of PlayerColorType, so this moves  *
 *    the rows for the dialogs down.                                                           *
 *                                                                                             *
 * INPUT:   page  -- The page that PALETTE.CPS has been loaded to.                             *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *=============================================================================================*/
static void Add_Extra_Color_Ramps(GraphicViewPortClass& page)
{
    static_assert(ARRAY_SIZE(ExtraColorRamps) == PCOLOR_TYPE - PCOLOR_WHITE, "Every extra color needs a ramp");
    static_assert(PCOLOR_TYPE == MAX_MPLAYER_COLORS, "Every player needs a color");

    for (int row = PCOLOR_LAST; row >= PCOLOR_TYPE; row--) {
        for (int x = 0; x < 16; x++) {
            page.Put_Pixel(x, row, page.Get_Pixel(x, row - ARRAY_SIZE(ExtraColorRamps)));
        }
    }
    for (int row = PCOLOR_WHITE; row < PCOLOR_TYPE; row++) {
        unsigned char const* ramp = ExtraColorRamps[row - PCOLOR_WHITE];
        switch (Classic_Extra_Color_Ramp(row, Settings.Options.ExtraMapColors, PCOLOR_WHITE, PCOLOR_BRIGHT_GREEN)) {
            case 1:
                ramp = TrueGrayRamp;
                break;
            case 2:
                ramp = DirtyGreenRamp;
                break;
            default:
                break;
        }
        for (int x = 0; x < 16; x++) {
            page.Put_Pixel(x, row, ramp[x]);
        }
    }
}

/*
** The menus and the score screen have palettes without most of the extra colors. These are the colors to use there.
*/
static struct
{
    RGBClass Box;
    RGBClass Text;
} const ExtraColorMenuShades[] = {
    {RGBClass(239, 239, 239), RGBClass(239, 239, 239)}, // PCOLOR_WHITE
    {RGBClass(32, 32, 32), RGBClass(150, 150, 150)},    // PCOLOR_BLACK
    {RGBClass(36, 85, 207), RGBClass(69, 150, 231)},    // PCOLOR_FLAMING_BLUE
    {RGBClass(0, 255, 0), RGBClass(0, 255, 0)},         // PCOLOR_BRIGHT_GREEN
    {RGBClass(170, 0, 170), RGBClass(215, 40, 215)},    // PCOLOR_MAGENTA
    {RGBClass(255, 215, 0), RGBClass(255, 215, 0)},     // PCOLOR_BRIGHT_YELLOW
    {RGBClass(40, 56, 109), RGBClass(117, 134, 190)},   // PCOLOR_NAVY
    {RGBClass(255, 93, 0), RGBClass(255, 93, 0)},       // PCOLOR_FIRE
};

static RemapControlType GameColorRemaps[ARRAY_SIZE(ExtraColorRamps)];

/***********************************************************************************************
 * Reserve_Color -- Finds a color in a palette, or adds it.                                    *
 *                                                                                             *
 *    A color that isn't in the palette replaces a shade of green that has another one close   *
 *    to it. The menus have many of those, and hardly use them.                                *
 *                                                                                             *
 * INPUT:   palette  -- The palette.                                                           *
 *                                                                                             *
 *          rgb      -- The color to find.                                                     *
 *                                                                                             *
 *          fixed    -- The entries of the palette that can't be replaced.                     *
 *                                                                                             *
 *          moved    -- The entry to use instead of each entry. This is updated for the        *
 *                      entry that is replaced.                                                *
 *                                                                                             *
 * OUTPUT:  Returns with the entry of the color.                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *=============================================================================================*/
static int Reserve_Color(PaletteClass& palette, RGBClass const& rgb, bool fixed[256], unsigned char moved[256])
{
    int const CLOSE_ENOUGH = 30;

    int color = palette.Closest_Color(rgb);
    if (rgb.Difference(palette[color]) > CLOSE_ENOUGH) {
        int replaced = -1;
        int neighbor = -1;
        int lowest = 0;

        for (int i = 0; i < 256; i++) {
            RGBClass const& entry = palette[i];
            if (fixed[i] || entry.Green_Component() <= entry.Red_Component()
                || entry.Green_Component() <= entry.Blue_Component()) {
                continue;
            }
            for (int j = 0; j < 256; j++) {
                int difference = entry.Difference(palette[j]);
                if (i != j && (replaced == -1 || difference < lowest)) {
                    replaced = i;
                    neighbor = j;
                    lowest = difference;
                }
            }
        }

        if (replaced != -1) {
            for (int i = 0; i < 256; i++) {
                if (moved[i] == replaced) {
                    moved[i] = neighbor;
                }
            }
            palette[replaced] = rgb;
            color = replaced;
        }
    }

    fixed[color] = true;
    return color;
}

/***********************************************************************************************
 * Fit_Extra_Colors -- Makes the extra player colors look right with a palette.                *
 *                                                                                             *
 *    This changes the shades for text and boxes, and not the remap tables of the units.       *
 *                                                                                             *
 * INPUT:   palette  -- The palette. Some entries can be replaced.                             *
 *                                                                                             *
 *          page     -- The picture that uses the palette. It is updated for the replaced      *
 *                      entries.                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Call Restore_Extra_Colors before the palette of the game is used again.         *
 *=============================================================================================*/
void Fit_Extra_Colors(PaletteClass& palette, GraphicViewPortClass& page)
{
    static int const _percent[] = {100, 80, 60};

    bool fixed[256];
    unsigned char moved[256];
    for (int i = 0; i < 256; i++) {
        fixed[i] = i < 16;
        moved[i] = i;
    }
    for (int color = PCOLOR_FIRST; color < PCOLOR_COUNT; color++) {
        if (color < PCOLOR_WHITE || color >= PCOLOR_TYPE) {
            for (int i = 80; i < 96; i++) {
                fixed[ColorRemaps[color].RemapTable[i]] = true;
            }
        }
    }

    for (int index = 0; index < ARRAY_SIZE(ExtraColorMenuShades); index++) {
        RemapControlType& remap = ColorRemaps[PCOLOR_WHITE + index];
        RGBClass box = ExtraColorMenuShades[index].Box;
        RGBClass text = ExtraColorMenuShades[index].Text;
        if (Settings.Options.ExtraMapColors) {
            if (PCOLOR_WHITE + index == PCOLOR_WHITE) {
                box = RGBClass(160, 160, 160);
                text = RGBClass(160, 160, 160);
            } else if (PCOLOR_WHITE + index == PCOLOR_BRIGHT_GREEN) {
                box = RGBClass(71, 89, 43);
                text = RGBClass(96, 120, 58);
            }
        }

        remap.Box = Reserve_Color(palette, box, fixed, moved);
        for (int shade = 0; shade < ARRAY_SIZE(_percent); shade++) {
            RGBClass rgb(text.Red_Component() * _percent[shade] / 100,
                         text.Green_Component() * _percent[shade] / 100,
                         text.Blue_Component() * _percent[shade] / 100);
            int color = Reserve_Color(palette, rgb, fixed, moved);
            remap.FontRemap[10 + shade * 2] = color;
            remap.FontRemap[11 + shade * 2] = color;
        }
        remap.Color = remap.FontRemap[12];
        remap.Bright = remap.FontRemap[10];
    }

    for (int y = 0; y < page.Get_Height(); y++) {
        for (int x = 0; x < page.Get_Width(); x++) {
            int pixel = page.Get_Pixel(x, y) & 0xFF;
            if (moved[pixel] != pixel) {
                page.Put_Pixel(x, y, moved[pixel]);
            }
        }
    }
}

/***********************************************************************************************
 * Restore_Extra_Colors -- Undoes Fit_Extra_Colors for the palette of the game.                *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *=============================================================================================*/
void Restore_Extra_Colors(void)
{
    memcpy(&ColorRemaps[PCOLOR_WHITE], GameColorRemaps, sizeof(GameColorRemaps));
}
#endif

/***********************************************************************************************
 * Load_Title_Page -- Load the background art for the title page.                              *
 *                                                                                             *
 *    This routine will load the background art in a machine independent format. There is      *
 *    different art required for the hi-res and lo-res versions of the game.                   *
 *                                                                                             *
 * INPUT:   visible  -- Should the title page art be copied to the visible page by this        *
 *                      routine?                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Be sure the mouse is hidden if the image is to be copied to the visible page.   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void Load_Title_Page(bool visible)
{
    const char* titlepict = RESFACTOR == 1 ? "TITLE.CPS" : "TITLE.PCX";

    Load_Centered_Title_Screen(titlepict, (unsigned char*)CCPalette.Get_Data());
#ifndef REMASTER_BUILD
    Fit_Extra_Colors(CCPalette, HidPage);
#endif
    if (visible) {
        HidPage.Blit(SeenPage);
    }
}

/***********************************************************************************************
 * Init_Color_Remaps -- Initialize the text remap tables.                                      *
 *                                                                                             *
 *    There are various color scheme remap tables that are dependant upon the color remap      *
 *    information embedded within the palette control file. This routine will fetch that       *
 *    data and build the text remap tables as indicated.                                       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/03/1996 JLB : Created.                                                                 *
 *   09/11/2019 ST : The default resolution doesn't have to match the size of the palette image*
 *=============================================================================================*/
static void Init_Color_Remaps(void)
{
    /*
    **	Setup the remap tables.  PALETTE.CPS contains a special set of pixels in
    ** the upper-left corner.  Each row of 16 pixels is one range of colors.  The
    ** first row represents unity (the default color units are drawn in); rows
    ** after that are the remap colors.
    */

    GraphicBufferClass temp_page(320, 200, (void*)NULL);
    temp_page.Clear();
    Load_Picture("PALETTE.CPS", temp_page, temp_page, NULL, BM_DEFAULT);
    temp_page.Blit(HidPage);
#ifndef REMASTER_BUILD
    Add_Extra_Color_Ramps(HidPage);
    Build_Local_Extra_Color_Ramps(HidPage);
#endif
    for (PlayerColorType pcolor = PCOLOR_FIRST; pcolor < PCOLOR_COUNT; pcolor++) {

        unsigned char* ptr = ColorRemaps[pcolor].RemapTable;

        for (int color = 0; color < 256; color++) {
            ptr[color] = color;
        }

        int index;
        for (index = 0; index < 16; index++) {
            ptr[HidPage.Get_Pixel(index, 0)] = HidPage.Get_Pixel(index, pcolor);
        }
        for (index = 0; index < 6; index++) {
            ColorRemaps[pcolor].FontRemap[10 + index] = HidPage.Get_Pixel(2 + index, pcolor);
        }
        ColorRemaps[pcolor].BrightColor = WHITE;
        //		ColorRemaps[pcolor].BrightColor = HidPage.Get_Pixel(1, pcolor);
        ColorRemaps[pcolor].Color = HidPage.Get_Pixel(4, pcolor);

        ColorRemaps[pcolor].Shadow = HidPage.Get_Pixel(10, pcolor);
        ColorRemaps[pcolor].Background = HidPage.Get_Pixel(9, pcolor);
        ColorRemaps[pcolor].Corners = HidPage.Get_Pixel(7, pcolor);
        ColorRemaps[pcolor].Highlight = HidPage.Get_Pixel(4, pcolor);
        ColorRemaps[pcolor].Bright = HidPage.Get_Pixel(0, pcolor);
        ColorRemaps[pcolor].Underline = HidPage.Get_Pixel(0, pcolor);
        ColorRemaps[pcolor].Bar = HidPage.Get_Pixel(6, pcolor);

        /*
        **	This must grab from column 4 because the multiplayer color dialog palette counts
        **	on this to be true.
        */
        ColorRemaps[pcolor].Box = HidPage.Get_Pixel(4, pcolor);
    }

#ifndef REMASTER_BUILD
    for (int index = 0; index < ARRAY_SIZE(DarkColorText); index++) {
        RemapControlType& remap = ColorRemaps[DarkColorText[index].Color];
        memcpy(&remap.FontRemap[10], DarkColorText[index].Shades, sizeof(DarkColorText[index].Shades));
        remap.Color = DarkColorText[index].Shades[2];
    }

    /*
    ** Keep these apart from red and dark gray on the radar.
    */
    ColorRemaps[PCOLOR_FIRE].Bar = 229;
    ColorRemaps[PCOLOR_BLACK].Bar = 12;

    memcpy(GameColorRemaps, &ColorRemaps[PCOLOR_WHITE], sizeof(GameColorRemaps));
#endif

#ifdef REMASTER_BUILD
    /* 12/9/2019 SKY - Swap Blue and Grey color remaps */
    {
        RemapControlType temp;
        memcpy(&temp, &ColorRemaps[PCOLOR_BLUE], sizeof(RemapControlType));
        memcpy(&ColorRemaps[PCOLOR_BLUE], &ColorRemaps[PCOLOR_GREY], sizeof(RemapControlType));
        memcpy(&ColorRemaps[PCOLOR_GREY], &temp, sizeof(RemapControlType));
    }
#endif

    /*
    ** Now do the special dim grey scheme
    */
    for (int color = 0; color < 256; color++) {
        GreyScheme.RemapTable[color] = color;
    }
    for (int index = 0; index < 6; index++) {
        GreyScheme.FontRemap[10 + index] = HidPage.Get_Pixel(9 + index, PCOLOR_GREY) & 0x00FF;
    }
    GreyScheme.BrightColor = HidPage.Get_Pixel(3, PCOLOR_GREY) & 0x00FF;
    GreyScheme.Color = HidPage.Get_Pixel(7, PCOLOR_GREY) & 0x00FF;

    GreyScheme.Shadow = ColorRemaps[PCOLOR_GREY].RemapTable[HidPage.Get_Pixel(15, PCOLOR_GREY) & 0x00FF];
    GreyScheme.Background = ColorRemaps[PCOLOR_GREY].RemapTable[HidPage.Get_Pixel(14, PCOLOR_GREY) & 0x00FF];
    GreyScheme.Corners = ColorRemaps[PCOLOR_GREY].RemapTable[HidPage.Get_Pixel(13, PCOLOR_GREY) & 0x00FF];
    GreyScheme.Highlight = ColorRemaps[PCOLOR_GREY].RemapTable[HidPage.Get_Pixel(9, PCOLOR_GREY) & 0x00FF];
    GreyScheme.Bright = ColorRemaps[PCOLOR_GREY].RemapTable[HidPage.Get_Pixel(5, PCOLOR_GREY) & 0x00FF];
    GreyScheme.Underline = ColorRemaps[PCOLOR_GREY].RemapTable[HidPage.Get_Pixel(5, PCOLOR_GREY) & 0x00FF];
    GreyScheme.Bar = ColorRemaps[PCOLOR_GREY].RemapTable[HidPage.Get_Pixel(11, PCOLOR_GREY) & 0x00FF];
    GreyScheme.Box = ColorRemaps[PCOLOR_GREY].RemapTable[HidPage.Get_Pixel(11, PCOLOR_GREY) & 0x00FF];

    /*
    ** Set up the metallic remap table for the font that prints over the tabs
    */
    memset((void*)&MetalScheme, 4, sizeof(MetalScheme));
    for (int color_counter = 0; color_counter < 16; color_counter++) {
        MetalScheme.FontRemap[color_counter] = color_counter;
    }
    MetalScheme.FontRemap[1] = 128;
    MetalScheme.FontRemap[2] = 12;
    MetalScheme.FontRemap[3] = 13;
    MetalScheme.FontRemap[4] = 14;
    MetalScheme.Color = 128;
    MetalScheme.Background = 0;
    MetalScheme.Underline = 128;

    /*
    ** Set up the font remap table for the mission briefing font
    */
    for (int colr = 0; colr < 16; colr++) {
        ColorRemaps[PCOLOR_TYPE].FontRemap[colr] = HidPage.Get_Pixel(colr, PCOLOR_TYPE);
    }

    ColorRemaps[PCOLOR_TYPE].Shadow = 11;
    ColorRemaps[PCOLOR_TYPE].Background = 10;
    ColorRemaps[PCOLOR_TYPE].Corners = 10;
    ColorRemaps[PCOLOR_TYPE].Highlight = 9;
    ColorRemaps[PCOLOR_TYPE].Bright = 15;
    ColorRemaps[PCOLOR_TYPE].Underline = 11;
    ColorRemaps[PCOLOR_TYPE].Bar = 11;
    ColorRemaps[PCOLOR_TYPE].Box = 10;
    ColorRemaps[PCOLOR_TYPE].BrightColor = 15;
    ColorRemaps[PCOLOR_TYPE].Color = 9;

    GadgetClass::Set_Color_Scheme(&ColorRemaps[PCOLOR_DIALOG_BLUE]);
    //	GadgetClass::Set_Color_Scheme(&ColorRemaps[PCOLOR_BLUE]);
}

/***********************************************************************************************
 * Init_Heaps -- Initialize the game heaps and buffers.                                        *
 *                                                                                             *
 *    This routine will allocate the game heaps and buffers. The rules file has already been   *
 *    processed by the time that this routine is called.                                       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static void Init_Heaps(void)
{
    Init_Object_Heaps();

    /*
    **	Speech holding tank buffer. Since speech does not mix, it can be placed
    **	into a custom holding tank only as large as the largest speech file to
    **	be played.
    */
    for (int index = 0; index < ARRAY_SIZE(SpeechBuffer); index++) {
        SpeechBuffer[index] = new char[SPEECH_BUFFER_SIZE];
        SpeechRecord[index] = VOX_NONE;
        assert(SpeechBuffer[index] != NULL);
    }

    /*
    **	Allocate the theater buffer block.
    */
    TheaterBuffer = new Buffer(THEATER_BUFFER_SIZE);
    assert(TheaterBuffer != NULL);
}

/*
**	Loads the rules files. The rules take effect when they are processed or when a scenario starts.
*/
void Load_Rules(void)
{
    CCFileClass rules(Spawner.Rules_Filename());
    RuleINI.Clear();
    RuleINI.Load(rules, false);
    if (Is_Aftermath_Installed()) {
        CCFileClass aftermath(Spawner.Aftermath_Rules_Filename());
        AftermathINI.Clear();
        AftermathINI.Load(aftermath, false);
    }
}

/*
**	Clears the scenario, and changes the maximum number of objects to that of the loaded rules.
*/
void Update_Object_Heaps(void)
{
    Clear_Scenario();
    Rule.Object_Maximums(RuleINI);
    Rule.Object_Maximums(AftermathINI);
    Init_Object_Heaps();
}

static void Init_Object_Heaps(void)
{
    /*
    **	Initialize the game object heaps.
    **
    **	The maximums are only the size to start with for the objects of the players, and for what they
    **	need to fight and to produce. The teams don't grow, and their maximum is meant for eight players.
    */
    Vessels.Allow_Growth();
    Units.Allow_Growth();
    Infantry.Allow_Growth();
    Buildings.Allow_Growth();
    Aircraft.Allow_Growth();
    Factories.Allow_Growth();
    Bullets.Allow_Growth();
    Anims.Allow_Growth();
    Vessels.Set_Heap(Rule.VesselMax);
    Units.Set_Heap(Rule.UnitMax);
    Factories.Set_Heap(Rule.FactoryMax);
    Terrains.Set_Heap(Rule.TerrainMax);
    Templates.Set_Heap(Rule.TemplateMax);
    Smudges.Set_Heap(Rule.SmudgeMax);
    Overlays.Set_Heap(Rule.OverlayMax);
    Infantry.Set_Heap(Rule.InfantryMax);
    Bullets.Set_Heap(Rule.BulletMax);
    Buildings.Set_Heap(Rule.BuildingMax);
    Anims.Set_Heap(Rule.AnimMax);
    Aircraft.Set_Heap(Rule.AircraftMax);
    Triggers.Set_Heap(Rule.TriggerMax);
    TeamTypes.Set_Heap(Rule.TeamTypeMax);
    Teams.Set_Heap(Rule.TeamMax * (MAX_PLAYERS / 8));
    Houses.Set_Heap(HOUSE_MAX);
    TriggerTypes.Set_Heap(Rule.TrigTypeMax);
    //	Weapons.Set_Heap(Rule.WeaponMax);
}

/***********************************************************************************************
 * Init_Expansion_Files -- Fetch any override expansion mixfiles.                              *
 *                                                                                             *
 *    This routine will search for and register/cache any override mixfiles found.             *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static void Init_Expansion_Files(void)
{
    /*
    ** Need to search the search paths. ST - 3/15/2019 2:18PM
    */
    const char* path = ".\\";
    char search_path[_MAX_PATH];
    char scan_path[_MAX_PATH];
    Find_File_Data* ffd;
    bool found;

    for (int p = 0; p < 100; p++) {

        strcpy(search_path, path);
        if (search_path[strlen(search_path) - 1] != '\\') {
            strcat(search_path, "\\");
        }

        strcpy(scan_path, search_path);
        strcat(scan_path, "SC*.MIX");

        found = Find_First(scan_path, 0, &ffd);
        while (found) {
            char* ptr = strdup(ffd->GetName());
            new MFCD(ptr, &FastKey);
            found = Find_Next(ffd);
        }
        if (ffd) {
            Find_Close(ffd);
        }

        strcpy(scan_path, search_path);
        strcat(scan_path, "Ss*.MIX");

        found = Find_First(scan_path, 0, &ffd);
        while (found) {
            char* ptr = strdup(ffd->GetName());
            new MFCD(ptr, &FastKey);
            found = Find_Next(ffd);
        }
        if (ffd) {
            Find_Close(ffd);
        }

        path = CDFileClass::Get_Search_Path(p);

        if (path == NULL) {
            break;
        }
    }
}

/***********************************************************************************************
 * Init_One_Time_Systems -- Initialize internal pointers to the bulk data.                     *
 *                                                                                             *
 *    This performs the one-time processing required after the bulk data has been cached but   *
 *    before the game actually starts. Typically, this routine extracts pointers to all the    *
 *    embedded data sub-files within the main game data mixfile. This routine must be called   *
 *    AFTER the bulk data has been cached.                                                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Call this routine AFTER the bulk data has been cached.                          *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static void Init_One_Time_Systems(void)
{
    Call_Back();
    Map.One_Time();
    Logic.One_Time();
    Options.One_Time();
    Session.One_Time();

    ObjectTypeClass::One_Time();
    BuildingTypeClass::One_Time();
    BulletTypeClass::One_Time();
    HouseTypeClass::One_Time();
    TemplateTypeClass::One_Time();
    OverlayTypeClass::One_Time();
    SmudgeTypeClass::One_Time();
    TerrainTypeClass::One_Time();
    UnitTypeClass::One_Time();
    VesselTypeClass::One_Time();
    InfantryTypeClass::One_Time();
    AnimTypeClass::One_Time();
    AircraftTypeClass::One_Time();
    HouseClass::One_Time();
}

/***********************************************************************************************
 * Init_Fonts -- Initialize all the game font pointers.                                        *
 *                                                                                             *
 *    This routine is used to fetch pointers to the game fonts. The mixfile containing these   *
 *    fonts must have been previously cached. This routine is a necessary prerequisite to      *
 *    displaying any dialogs or printing any text.                                             *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static void Init_Fonts(void)
{
    Metal12FontPtr = MFCD::Retrieve("12METFNT.FNT");
    MapFontPtr = MFCD::Retrieve("HELP.FNT");
    Font6Ptr = MFCD::Retrieve("6POINT.FNT");
    GradFont6Ptr = MFCD::Retrieve("GRAD6FNT.FNT");
    EditorFont = MFCD::Retrieve("EDITFNT.FNT");
    Font8Ptr = MFCD::Retrieve("8POINT.FNT");
    FontPtr = (char*)Font8Ptr;
    Set_Font(FontPtr);
    Font3Ptr = MFCD::Retrieve("3POINT.FNT");
    ScoreFontPtr = MFCD::Retrieve("SCOREFNT.FNT");
    FontLEDPtr = MFCD::Retrieve("LED.FNT");
    VCRFontPtr = MFCD::Retrieve("VCR.FNT");
    TypeFontPtr = MFCD::Retrieve("8POINT.FNT"); //("TYPE.FNT"); //VG 10/17/96
}

/***********************************************************************************************
 * Init_CDROM_Access -- Initialize the CD-ROM access handler.                                  *
 *                                                                                             *
 *    This routine is called to setup the CD-ROM access or emulation handler. It will ensure   *
 *    that the appropriate CD-ROM is present (dependant on the RequiredCD global).             *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   The fonts, palettes, and other bootstrap systems must have been initialized     *
 *             prior to calling this routine since this routine will quite likely display      *
 *             a dialog box requesting the appropriate CD be inserted.                         *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static void Init_CDROM_Access(void)
{
    VisiblePage.Clear();
    HidPage.Clear();

    /*
    **	Always try to look at the CD-ROM for data files.
    **
    **	This call is needed because of a side effect of this function. It will examine the
    **	CD-ROMs attached to this computer and set the appropriate status values. Without this
    **	call, the "?:\\" could not be filled in correctly.
    */
    RequiredCD = Force_CD_Available(-1) ? -1 : -2;
}

#ifndef REMASTER_BUILD
/*
**	Loads a data file that doesn't have to exist.
*/
static void Load_Extra_Mixfile(char const* name, bool is_cached = true)
{
    if (CCFileClass(name).Is_Available()) {
        new MFCD(name, &FastKey);
        if (is_cached) {
            MFCD::Cache(name);
        }
    }
}
#endif

/***********************************************************************************************
 * Init_Bootstrap_Mixfiles -- Registers and caches any mixfiles needed for bootstrapping.      *
 *                                                                                             *
 *    This routine will register the initial mixfiles that are required to display error       *
 *    messages and get input from the player.                                                  *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Be sure to call this routine before any dialogs would be displayed to the       *
 *             player.                                                                         *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static void Init_Bootstrap_Mixfiles(void)
{
#ifdef REMASTER_BUILD
    const bool is_remaster = true;
#else
    const bool is_remaster = false;
#endif

    int temp = RequiredCD;
    RequiredCD = -2;

#ifndef REMASTER_BUILD
    /*
    **	The language pack replaces files of all others.
    */
    static char const* const _languagepacks[] = {"GERMANLANGUAGEPACK.MIX",
                                                 "GERMANCENSOREDLANGUAGEPACK.MIX",
                                                 "GERMANUNCENSOREDLANGUAGEPACK.MIX",
                                                 "FRENCHLANGUAGEPACK.MIX",
                                                 "SPANISHLANGUAGEPACK.MIX",
                                                 "RUSSIANLANGUAGEPACK.MIX"};
    int language = Settings.Options.GameLanguage - 2;
    if (language >= 0 && language < ARRAY_SIZE(_languagepacks)) {
        Load_Extra_Mixfile(_languagepacks[language]);
    }

    /*
    **	Extra data files used by the CnCNet version of the game, in the same order. The first file that
    **	has some data takes precedence over later ones, so these come before the original files.
    */
    static struct
    {
        char const* Name;
        bool IsCached;
    } const _extrafiles[] = {
        {"CAMPAIGN.MIX", true},   {"AFTERMATH.MIX", true}, {"COUNTERSTRIKE.MIX", true}, {"MOVIES-TLF.MIX", false}, {"OOS-FIX.MIX", true},
        {"MOVIES-10.MIX", false}, {"MOVIES-9.MIX", false}, {"MOVIES-8.MIX", false},     {"MOVIES-7.MIX", false},
        {"MOVIES-6.MIX", false},  {"MOVIES-5.MIX", false}, {"MOVIES-4.MIX", false},     {"MOVIES-3.MIX", false},
        {"MOVIES-2.MIX", false},  {"MOVIES-1.MIX", false}, {"EXPAND9.MIX", true},       {"EXPAND8.MIX", true},
        {"EXPAND7.MIX", true},    {"EXPAND6.MIX", true},   {"EXPAND5.MIX", true},       {"EXPAND4.MIX", true},
        {"EXPAND3.MIX", true},
    };
    for (auto const& extra : _extrafiles) {
        Load_Extra_Mixfile(extra.Name, extra.IsCached);
    }
#endif

#ifdef WOLAPI_INTEGRATION
    CCFileClass fileWolapiMix("WOLAPI.MIX");
    if (fileWolapiMix.Is_Available()) {
        new MFCD("WOLAPI.MIX", &FastKey);
        MFCD::Cache("WOLAPI.MIX");
    }
#endif

#ifdef FIXIT_CSII //	Ok. ajw
    CCFileClass file2("EXPAND2.MIX");
    if (file2.Is_Available()) {
        new MFCD("EXPAND2.MIX", &FastKey);
        bool ok = MFCD::Cache("EXPAND2.MIX");
        assert(ok);
    }
#endif

#ifdef FIXIT_CSII //	Ok. ajw
    bool ok1;
    if (RESFACTOR != 1 && !is_remaster) {
        CCFileClass fileHires1Mix("HIRES1.MIX");
        if (fileHires1Mix.Is_Available()) {
            new MFCD("HIRES1.MIX", &FastKey);
            ok1 = MFCD::Cache("HIRES1.MIX");
            assert(ok1);
        }
    } else {
        new MFCD("LORES1.MIX", &FastKey);
        ok1 = MFCD::Cache("LORES1.MIX");
        //assert(ok1);
    }
#endif

#ifdef FIXIT_ANTS //	Ok. ajw
    CCFileClass file("EXPAND.MIX");
    if (file.Is_Available()) {
        new MFCD("EXPAND.MIX", &FastKey);
        bool ok = MFCD::Cache("EXPAND.MIX");
        assert(ok);
    }
#endif

    new MFCD("REDALERT.MIX", &FastKey);

#ifndef REMASTER_BUILD
    /*
    **	Optional artwork, and the data that only a game started by a client uses.
    */
    struct
    {
        char const* Name;
        bool IsUsed;
    } const _optionalfiles[] = {
        {"DOSINTERFACEMOD.MIX", Settings.Options.UseDOSInterfaceMod},
        {"BETACRUISER.MIX", Settings.Options.UseBetaCruiser},
        {"BETAGUNBOAT.MIX", Settings.Options.UseBetaGunboat},
        {"BETASUBMARINE.MIX", Settings.Options.UseBetaSubmarine},
        {"BETADESTROYER.MIX", Settings.Options.UseBetaDestroyer},
        {"BETATESLATANK.MIX", Settings.Options.UseBetaTeslaTank},
        {"SMALLINFANTRY.MIX", Settings.Options.UseSmallInfantry},
        {"SPAWN1.MIX", Spawner.IsRequested},
    };
    for (auto const& optional : _optionalfiles) {
        if (optional.IsUsed) {
            Load_Extra_Mixfile(optional.Name);
        }
    }
#endif

    /*
    **	Bootstrap enough of the system so that the error dialog box can successfully
    **	be displayed.
    */
    new MFCD("LOCAL.MIX", &FastKey); // Cached.
    bool ok = MFCD::Cache("LOCAL.MIX");
    assert(ok);

    if (RESFACTOR != 1 && !is_remaster) {
        new MFCD("HIRES.MIX", &FastKey);
        ok = MFCD::Cache("HIRES.MIX");
        assert(ok);

        new MFCD("NCHIRES.MIX", &FastKey); //Non-cached hires stuff incl VQ palettes
    } else {
        new MFCD("LORES.MIX", &FastKey);
        ok = MFCD::Cache("LORES.MIX");
        assert(ok);
    }

    RequiredCD = temp;
}

/***********************************************************************************************
 * Init_Secondary_Mixfiles -- Register and cache secondary mixfiles.                           *
 *                                                                                             *
 *    This routine is used to register the mixfiles that are needed for main menu processing.  *
 *    Call this routine before the main menu is display and processed.                         *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static void Init_Secondary_Mixfiles(void)
{
    MainMix = new MFCD("MAIN.MIX", &FastKey);
    assert(MainMix != NULL);

    /*
    **	Inform the file system of the various MIX files.
    */
    ConquerMix = new MFCD("CONQUER.MIX", &FastKey); // Cached.
                                                    //	new MFCD("TRANSIT.MIX", &FastKey);

    if (GeneralMix == NULL)
        GeneralMix = new MFCD("GENERAL.MIX", &FastKey); // Never cached.

    /*
    **	Each disc has one of these, but an installation can have both.
    */
    if (CCFileClass("MOVIES1.MIX").Is_Available()) {
        MoviesMix = new MFCD("MOVIES1.MIX", &FastKey); // Never cached.
    }
    if (CCFileClass("MOVIES2.MIX").Is_Available()) {
        Movies2Mix = new MFCD("MOVIES2.MIX", &FastKey); // Never cached.
    }

    /*
    **	Register the score mixfile.
    */
    ScoresPresent = true;
    ScoreMix = new MFCD("SCORES.MIX", &FastKey);
#ifndef REMASTER_BUILD
    ThemeClass::Read_Music_INI();
#endif
    ThemeClass::Scan();

    /*
    **	These are sound card specific, but the install program would have
    **	copied the correct versions to the hard drive.
    */
    new MFCD("SPEECH.MIX", &FastKey);  // Cached.
    new MFCD("SOUNDS.MIX", &FastKey);  // Cached.
    new MFCD("RUSSIAN.MIX", &FastKey); // Cached.
    new MFCD("ALLIES.MIX", &FastKey);  // Cached.
}

/***********************************************************************************************
 * Bootstrap -- Perform the initial bootstrap procedure.                                       *
 *                                                                                             *
 *    This routine will load and initialize the game engine such that a dialog box could be    *
 *    displayed. Because this is very critical, call this routine before any other game        *
 *    initialization code.                                                                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static void Bootstrap(void)
{
    BlackPalette.Set();

    /*
    **	Be sure to short circuit the CD-ROM check if there is a CD-ROM override
    **	path.
    */
    if (CCFileClass::Is_There_Search_Drives()) {
        RequiredCD = -2;
    }

    /*
    ** Process the message loop until we are in focus. We need to be in focus to read pixels from
    ** the screen.
    */
#ifndef REMASTER_BUILD
    do {
        Keyboard->Check();
    } while (!GameInFocus);
    AllSurfaces.SurfacesRestored = false;

    /*
    **	Perform any special debug-only processing. This includes preparing the
    **	monochrome screen.
    */
    Mono_Clear_Screen();
#endif
    /*
    **	Register and make resident all local mixfiles with particular emphasis
    **	on the mixfiles that are necessary to display and error messages and
    **	process further initialization.
    */
    Init_Bootstrap_Mixfiles();

    /*
    **	Initialize the resident font pointers.
    */
    Init_Fonts();

    /*
    **	Setup the keyboard processor in preparation for the game.
    */
    Keyboard->Clear();

    /*
    **	This is the shape staging buffer. It must always be available, so it is
    **	allocated here and never freed. The library sets the globals ShapeBuffer
    **	and ShapeBufferSize to these values, so it can be accessed for other
    **	purposes.
    */
    Set_Shape_Buffer(new unsigned char[SHAPE_BUFFER_SIZE], SHAPE_BUFFER_SIZE);

    /*
    **	Fetch the language text from the hard drive first. If it cannot be
    **	found on the hard drive, then look for it in the mixfile.
    */
#ifdef STEVES_LOAD_OVERRIDE
    RawFileClass strings("CONQUER.ENG");
    if (strings.Is_Available()) {
        SystemStrings = new char[strings.Size()];
        strings.Read((void*)SystemStrings, strings.Size());
    } else {
        SystemStrings = (char const*)MFCD::Retrieve(Language_Name("CONQUER"));
    }
#else
    SystemStrings = (char const*)MFCD::Retrieve(Language_Name("CONQUER"));
#endif
    DebugStrings = (char const*)MFCD::Retrieve("DEBUG.ENG");

    /*
    **	Default palette initialization.
    */
    // PG_TO_FIX. This doesn't seem right. ST - 5/9/2019
#ifndef REMASTER_BUILD
    memmove((unsigned char*)&GamePalette[0], (void*)MFCD::Retrieve("TEMPERAT.PAL"), 768L);
    WhitePalette[0] = BlackPalette[0];
    //GamePalette.Set();
#endif
    /*
    **	Initialize expansion files (if present). Expansion files must be located
    **	in the current directory.
    */
    Init_Expansion_Files();

    SidebarScheme.Background = BLACK;
    SidebarScheme.Corners = LTGREY;
    SidebarScheme.Shadow = DKGREY;
    SidebarScheme.Highlight = WHITE;
    SidebarScheme.Color = LTGREY;
    SidebarScheme.Bright = WHITE;
    SidebarScheme.BrightColor = WHITE;
    SidebarScheme.Box = LTGREY;
    GadgetClass::Set_Color_Scheme(&SidebarScheme);
}

/***********************************************************************************************
 * Init_Mouse -- Initialize the mouse system.                                                  *
 *                                                                                             *
 *    This routine will ensure that a valid mouse driver is present and a working mouse        *
 *    pointer can be displayed. The mouse is hidden when this routine exits.                   *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static void Init_Mouse(void)
{
    /*
    ** Since there is no mouse shape currently available we need
    ** to set one of our own.
    */
#if defined(_WIN32) && !defined(SDL_BUILD)
    ShowCursor(false);
#endif
    if (MouseInstalled) {
        void const* temp_mouse_shapes = MFCD::Retrieve("MOUSE.SHP");
        if (temp_mouse_shapes) {
            Set_Mouse_Cursor(0, 0, Extract_Shape(temp_mouse_shapes, 0));
            while (Get_Mouse_State() > 1)
                Show_Mouse();
        }
    } else {
        char buffer[255];
        GamePalette.Set();
        GamePalette.Set();
        sprintf(buffer, TEXT_NO_MOUSE);
        VisiblePage.Clear();
        WWMessageBox().Process(buffer, TXT_OK);
        Prog_End("Init_Mouse", true);
        Emergency_Exit(1);
    }

    Map.Set_Default_Mouse(MOUSE_NORMAL, false);
    Show_Mouse();
    while (Get_Mouse_State() > 1)
        Show_Mouse();
    Call_Back();
    Hide_Mouse();
}

#ifdef OBSOLETE
/***********************************************************************************************
 * Init_Authorization -- Verifies that the player is authorized to play the game.              *
 *                                                                                             *
 *    This is a development routine that restricts access to the game by way of passwords.     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static void Init_Authorization(void)
{
    if (Special.IsFromInstall)
        return;

    Load_Title_Page();
    Wait_Vert_Blank();

    CCPalette.Set();
    //		Set_Palette(Palette);
    HidPage.Blit(SeenPage);
    Show_Mouse();

    /*
    **	Fetch the type of game to be played. This will be either
    **	C&C:Red Alert or C&C:Plus.
    */
    // tryagain:

    bool ok = Debug_Flag;
    int counter = 3;

    if (Debug_Flag)
        ok = true;

    /*
    **	C&C:Red Alert requires a password for legal entry. Try (three times) to get a correct
    **	password. If not found, then try again.
    */
    bool skipper = false;
#ifdef NEVER
    while (!ok && counter) {
        SmartPtr<char const> str = Fetch_Password(TXT_PASSWORD_CAPTION, TXT_PASSWORD_MESSAGE, TXT_OK);
        SmartPtr<int const> lptr = &CheatCodes[0];
        while (*lptr) {
            if (Obfuscate(str) == *lptr++) {
                ok = true;
                break;
            }
        }
        lptr = &PlayCodes[0];
        while (*lptr) {
            if (Obfuscate(str) == *lptr++) {
                ok = true;
                skipper = true;
                break;
            }
        }

        if (ok)
            break;

        Hide_Mouse();
        Load_Title_Page();
        HidPage.Blit(SeenPage);
        Show_Mouse();
        Delay(TIMER_SECOND * (4 - counter) * 1);
        if (WWMessageBox().Process(TXT_PASSWORD_ERROR, TXT_TRY_AGAIN, TXT_CANCEL)) {
            goto tryagain;
        }

        counter--;
        if (counter == 0)
            goto tryagain;
    }
#endif

    if (!skipper) {
        CCPalette.Set();
    }

    Hide_Mouse();
    Load_Title_Page();
    HidPage.Blit(SeenPage);
    Show_Mouse();
    Call_Back();
}
#endif

/***********************************************************************************************
 * Init_Bulk_Data -- Initialize the time-consuming mixfile caching.                            *
 *                                                                                             *
 *    This routine is called to handle the time consuming process of game initialization.      *
 *    The title page will be displayed when this routine is called.                            *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   This routine will take a very long time.                                        *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static void Init_Bulk_Data(void)
{
    /*
    **	Cache the main game data. This operation can take a very long time.
    */
    MFCD::Cache("CONQUER.MIX");
    if (SampleType != 0 && !Debug_Quiet) {
        MFCD::Cache("SOUNDS.MIX");
        MFCD::Cache("RUSSIAN.MIX");
        MFCD::Cache("ALLIES.MIX");
#ifndef REMASTER_BUILD
        /*
        **	Reading these from the disk during the game can make it stutter.
        */
        MFCD::Cache("SPEECH.MIX");
        MFCD::Cache("SCORES.MIX");
#endif
    }
    Call_Back();

    /*
    **	Fetch the tutorial message data.
    */
    INIClass ini;
    CCFileClass tutorialIniFile("TUTORIAL.INI");
    ini.Load(tutorialIniFile);
    for (int index = 0; index < ARRAY_SIZE(TutorialText); index++) {
        TutorialText[index] = NULL;

        char buffer[128];
        char num[10];
        sprintf(num, "%d", index);
        if (ini.Get_String("Tutorial", num, "", buffer, sizeof(buffer))) {
            TutorialText[index] = strdup(buffer);
        }
    }

    /*
    **	Perform one-time game system initializations.
    */
    Init_One_Time_Systems();
}

/***********************************************************************************************
 * Init_Keys -- Initialize the cryptographic keys.                                             *
 *                                                                                             *
 *    This routine will initialize the fast cryptographic key.                                  *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/08/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static void Init_Keys(void)
{
    RAMFileClass file((void*)Keys, strlen(Keys));
    INIClass ini;
    ini.Load(file);

    FastKey = ini.Get_PKey(true);
}

void __PRO(void)
{
    //	printf("_pro\n");
}

/***********************************************************************************************
 * Free_Heaps -- Clear out the heaps before exit                                               *
 *                                                                                             *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/18/2019 11:59AM ST : Created.                                                                 *
 *=============================================================================================*/
void Free_Heaps(void)
{
    HouseTypes.Clear();
    BuildingTypes.Clear();
    AircraftTypes.Clear();
    InfantryTypes.Clear();
    BulletTypes.Clear();
    AnimTypes.Clear();
    UnitTypes.Clear();
    VesselTypes.Clear();
    TemplateTypes.Clear();
    TerrainTypes.Clear();
    OverlayTypes.Clear();
    SmudgeTypes.Clear();
#if (0)
    HouseTypeClass::Init_Heap();
    BuildingTypeClass::Init_Heap();
    AircraftTypeClass::Init_Heap();
    InfantryTypeClass::Init_Heap();
    BulletTypeClass::Init_Heap();
    AnimTypeClass::Init_Heap();
    UnitTypeClass::Init_Heap();
    VesselTypeClass::Init_Heap();
    TemplateTypeClass::Init_Heap();
    TerrainTypeClass::Init_Heap();
    OverlayTypeClass::Init_Heap();
    SmudgeTypeClass::Init_Heap();

    // Heap init moved here from globals.cpp. ST - 5/20/2019
    CCPtr<AircraftClass>::Set_Heap(&Aircraft);
    CCPtr<AnimClass>::Set_Heap(&Anims);
    CCPtr<BuildingClass>::Set_Heap(&Buildings);
    CCPtr<BulletClass>::Set_Heap(&Bullets);
    CCPtr<FactoryClass>::Set_Heap(&Factories);
    CCPtr<HouseClass>::Set_Heap(&Houses);
    CCPtr<InfantryClass>::Set_Heap(&Infantry);
    CCPtr<OverlayClass>::Set_Heap(&Overlays);
    CCPtr<SmudgeClass>::Set_Heap(&Smudges);
    CCPtr<TeamClass>::Set_Heap(&Teams);
    CCPtr<TeamTypeClass>::Set_Heap(&TeamTypes);
    CCPtr<TemplateClass>::Set_Heap(&Templates);
    CCPtr<TerrainClass>::Set_Heap(&Terrains);
    CCPtr<TriggerClass>::Set_Heap(&Triggers);
    CCPtr<TriggerTypeClass>::Set_Heap(&TriggerTypes);

    CCPtr<HouseTypeClass>::Set_Heap(&HouseTypes);
    CCPtr<BuildingTypeClass>::Set_Heap(&BuildingTypes);
    CCPtr<AircraftTypeClass>::Set_Heap(&AircraftTypes);
    CCPtr<InfantryTypeClass>::Set_Heap(&InfantryTypes);
    CCPtr<BulletTypeClass>::Set_Heap(&BulletTypes);
    CCPtr<AnimTypeClass>::Set_Heap(&AnimTypes);
    CCPtr<UnitTypeClass>::Set_Heap(&UnitTypes);
    CCPtr<VesselTypeClass>::Set_Heap(&VesselTypes);
    CCPtr<TemplateTypeClass>::Set_Heap(&TemplateTypes);
    CCPtr<TerrainTypeClass>::Set_Heap(&TerrainTypes);
    CCPtr<OverlayTypeClass>::Set_Heap(&OverlayTypes);
    CCPtr<SmudgeTypeClass>::Set_Heap(&SmudgeTypes);
#endif

    Vessels.Clear();
    Units.Clear();
    Factories.Clear();
    Terrains.Clear();
    Templates.Clear();
    Smudges.Clear();
    Overlays.Clear();
    Infantry.Clear();
    Bullets.Clear();
    Buildings.Clear();
    Anims.Clear();
    Aircraft.Clear();
    Triggers.Clear();
    TeamTypes.Clear();
    Teams.Clear();
    Houses.Clear();
    TriggerTypes.Clear();

    /*
    **	Speech holding tank buffer. Since speech does not mix, it can be placed
    **	into a custom holding tank only as large as the largest speech file to
    **	be played.
    */
    for (int index = 0; index < ARRAY_SIZE(SpeechBuffer); index++) {
        if (SpeechBuffer[index]) {
            delete[] static_cast<char*>(SpeechBuffer[index]);
            SpeechBuffer[index] = NULL;
        }
    }

    /*
    **	Allocate the theater buffer block.
    */
    if (TheaterBuffer) {
        delete TheaterBuffer;
        TheaterBuffer = NULL;
    }

    /* Deallocate the interpolation table.  */
    if (InterpolationTable) {
        delete InterpolationTable;
        InterpolationTable = NULL;
    }
}
