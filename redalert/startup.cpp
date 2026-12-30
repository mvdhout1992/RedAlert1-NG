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

/* $Header: /counterstrike/STARTUP.CPP 6     3/15/97 7:18p Steve_tall $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : STARTUP.CPP                                                  *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : October 3, 1994                                              *
 *                                                                                             *
 *                  Last Update : September 30, 1996 [JLB]                                     *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   Prog_End -- Cleans up library systems in prep for game exit.                              *
 *   main -- Initial startup routine (preps library systems).                                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "function.h"
#include "language.h"
#include "settings.h"
#include "common/paths.h"
#include "common/utfargs.h"

extern char RedAlertINI[_MAX_PATH];

bool Read_Private_Config_Struct(FileClass& file, NewConfigType* config);
void Print_Error_End_Exit(char* string);
void Print_Error_Exit(char* string);

#ifdef SDL_BUILD
#define SDL_MAIN_HANDLED
#ifdef SDL3_BUILD
#include <SDL3/SDL.h>
#else
#include <SDL.h>
#endif
#endif

#ifdef _WIN32
#include <direct.h>
#include "common/utf.h"
extern void Create_Main_Window(HANDLE instance, int command_show, int width, int height);
HINSTANCE ProgramInstance;
#else
#include <unistd.h>
#endif
extern bool RA95AlreadyRunning;
void Check_Use_Compressed_Shapes(void);
void Read_Setup_Options(RawFileClass* config_file);
bool VideoBackBufferAllowed = true;

const char* Game_Registry_Key();

#if (ENGLISH)
#define WINDOW_NAME "Red Alert"
#endif

#if (FRENCH)
#define WINDOW_NAME "Alerte Rouge"
#endif

#if (GERMAN)
#define WINDOW_NAME "Alarmstufe Rot"
#endif

// Added. ST - 5/14/2019
bool ProgEndCalled = false;

extern char* BigShapeBufferStart;
extern char* TheaterShapeBufferStart;
extern unsigned int IsTheaterShape;

extern void Free_Heaps(void);

/* Set global variables that require RESFACTOR value.  */
void Set_Resfactor_Globals(int resfactor)
{
    int windowlist[9][9] = {/* xbyte, ypixel, bytewid, pixelht, cursor color, bkgd color,	cursor x, cursor y */

                            /* do not change the first 2 entries!! they are necc. to the system */

                            {0, 0, 40 * 8 * resfactor, 200 * resfactor, WHITE, BLACK, 0, 0}, /* screen window */
                            {1 * 8, 75, 38 * 8, 100, WHITE, BLACK, 0, 0},                    /* DOS Error window */

                            // Tactical map.
                            {0, 0, 40 * 8 * resfactor, 200 * resfactor, WHITE, LTGREY, 0, 0},

                            // Initial menu window.
                            {12 * 8, 199 - 42, 16 * 8, 42, LTGREY, DKGREY, 0, 0},

                            // Sidebar clipping window.
                            {0, 0, 0, 0, 0, 0, 0, 0},

                            // Scenario editor window.
                            {5 * 8, 30, 30 * 8, 140, 0, 0, 0, 0},

                            // Partial object draw sub-window.
                            {0, 0, 0, 0, WHITE, BLACK, 0, 0},

                            // Custom window.
                            {0, 0, 0, 0, 0, 0, 0, 0},

                            // Virtual window for external rendering. ST - 1/15/2019 3:02PM
                            {0, 0, 0, 0, 0, 0, 0, 0}

    };

    memcpy((void*)WindowList, (void*)windowlist, sizeof(windowlist));
}

/***********************************************************************************************
 * main -- Initial startup routine (preps library systems).                                    *
 *                                                                                             *
 *    This is the routine that is first called when the program starts up. It basically        *
 *    handles the command line parsing and setting up library systems.                         *
 *                                                                                             *
 * INPUT:   argc  -- Number of command line arguments.                                         *
 *                                                                                             *
 *          argv  -- Pointer to array of command line argument strings.                        *
 *                                                                                             *
 * OUTPUT:  Returns with execution failure code (if any).                                      *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/20/1995 JLB : Created.                                                                 *
 *=============================================================================================*/

int main(int argc, char* argv[])
{
    UtfArgs args(argc, argv);
    WWDebugString("RA95 - Starting up.\n");

    if (Ram_Free(MEM_NORMAL) < 7000000) {
        printf(TEXT_NO_RAM);

        return (EXIT_FAILURE);
    }

    /*
    **	Remember the current working directory and drive.
    */
    Paths.Init("vanillara", CONFIG_FILE_NAME, "REDALERT.MIX", args.ArgV[0]);
    CDFileClass::Refresh_Search_Drives();

    if (Parse_Command_Line(args.ArgC, args.ArgV)) {

        WinTimerClass::Init(60);

        CCFileClass cfile(CONFIG_FILE_NAME);

        Keyboard = CreateWWKeyboardClass();

        /*
        ** If there is loads of memory then use uncompressed shapes
        */
        Check_Use_Compressed_Shapes();

        /*
        ** If there is not enough disk space free, don't allow the product to run.
        */
        if (Disk_Space_Available() < INIT_FREE_DISK_SPACE) {

#if (0) // PG
            char disk_space_message[512];
            sprintf(disk_space_message, TEXT_CRITICALLY_LOW); // PG , (INIT_FREE_DISK_SPACE) / (1024 * 1024));
            int reply = MessageBoxA(NULL, disk_space_message, TEXT_SHORT_TITLE, MB_ICONQUESTION | MB_YESNO);
            if (reply == IDNO) {
                return (EXIT_FAILURE);
            }
#endif
        }

        Read_Private_Config_Struct(cfile, &NewConfig);

        /*
        ** Set the options as requested by the ccsetup program
        */
        Read_Setup_Options(&cfile);

        /*
        ** A minimized start is always windowed. The player's fullscreen setting is put back before the settings are saved.
        */
        bool const restore_fullscreen = Settings.Startup.Minimized && !Settings.Video.Windowed;
        if (restore_fullscreen) {
            Settings.Video.Windowed = true;
        }

        /* If DOSMode is enabled, adjust resolution accordingly. */
        if (Settings.Video.DOSMode) {
            RESFACTOR = 1;
            ScreenWidth = 320;
            ScreenHeight = 200;
        } else {
            /*
            ** The view has to stay smaller than the 128x128 cell map.
            */
            ScreenWidth = Bound(Settings.Video.GameWidth, 640, 3040) & ~7;
            ScreenHeight = Bound(Settings.Video.GameHeight, 400, 2880) & ~1;
        }
        Set_Resfactor_Globals(RESFACTOR);

#if defined(_WIN32) && !defined(SDL_BUILD)
        /* WinMain seems to pass command_show to Create_Main_Window, but since we
        ** are not using WinMain anymore, we simply pass 0 to it. */
        Create_Main_Window(ProgramInstance, 0, ScreenWidth, ScreenHeight);
#endif
        SoundOn = Audio_Init(16, false, 11025 * 2, false);

        bool video_success = false;

        if (Set_Video_Mode(ScreenWidth, ScreenHeight, 8)) {
            video_success = true;
        }

        if (!video_success) {
#ifdef _WIN32
            MessageBoxA(MainWindow, TEXT_VIDEO_ERROR, TEXT_SHORT_TITLE, MB_ICONEXCLAMATION | MB_OK);
#endif
            // if (Palette) delete Palette;
            return (EXIT_FAILURE);
        }

        VisiblePage.Init(ScreenWidth, ScreenHeight, NULL, 0, (GBC_Enum)(GBC_VISIBLE | GBC_VIDEOMEM));

        /*
        ** Check that we really got a video memory page. Failure is fatal.
        */
        if (VisiblePage.IsAllocated()) {
            /*
            ** Aaaarrgghh!
            */
            WWDebugString(TEXT_DDRAW_ERROR);
            WWDebugString("\n");
#ifdef _WIN32
            MessageBoxA(MainWindow, TEXT_DDRAW_ERROR, TEXT_SHORT_TITLE, MB_ICONEXCLAMATION | MB_OK);
#endif
            return (EXIT_FAILURE);
        }

        /*
        ** If we have enough left then put the hidpage in video memory unless...
        **
        ** If there is no blitter then we will get better performance with a system
        ** memory hidpage
        **
        ** Use a system memory page if the user has specified it via the ccsetup program.
        */
        unsigned video_memory = Get_Free_Video_Memory();
        unsigned video_capabilities = Get_Video_Hardware_Capabilities();
        if (video_memory < (unsigned int)(ScreenWidth * ScreenHeight) || (!(video_capabilities & VIDEO_BLITTER))
            || (video_capabilities & VIDEO_NO_HARDWARE_ASSIST) || !VideoBackBufferAllowed) {
            HiddenPage.Init(ScreenWidth, ScreenHeight, NULL, 0, (GBC_Enum)0);
        } else {
            // HiddenPage.Init (ScreenWidth , ScreenHeight , NULL , 0 , (GBC_Enum)0);
            HiddenPage.Init(ScreenWidth, ScreenHeight, NULL, 0, (GBC_Enum)GBC_VIDEOMEM);

            /*
            ** Make sure we really got a video memory hid page. If we didnt then things
            ** will run very slowly.
            */
            if (HiddenPage.IsAllocated()) {

                /*
                ** Oh dear, big trub. This must be an IBM Aptiva or something similarly cruddy.
                ** We must redo the Hidden Page as system memory.
                */
                HiddenPage.Un_Init();
                HiddenPage.Init(ScreenWidth, ScreenHeight, NULL, 0, (GBC_Enum)0);
            } else {
                VisiblePage.Attach_DD_Surface(&HiddenPage);
            }
        }

        SeenBuff.Attach(&VisiblePage, 0, 0, ScreenWidth, ScreenHeight);
        HidPage.Attach(&HiddenPage, 0, 0, ScreenWidth, ScreenHeight);

        Options.Adjust_Variables_For_Resolution();

        /*
        ** Install the memory error handler
        */
        Memory_Error = &Memory_Error_Handler;

        WindowList[0][WINDOWWIDTH] = SeenBuff.Get_Width();
        WindowList[0][WINDOWHEIGHT] = SeenBuff.Get_Height();
        WindowList[WINDOW_EDITOR][WINDOWWIDTH] = SeenBuff.Get_Width();
        WindowList[WINDOW_EDITOR][WINDOWHEIGHT] = SeenBuff.Get_Height();

        ////////////////////////////////////////
        // The editor needs to not start the mouse up. - 7/22/2019 JAS
        if (!RunningFromEditor) {
            WWMouse = new WWMouseClass(&SeenBuff, 48, 48);
            MouseInstalled = true;
        }

        /*
        ** See if we should run the intro
        */
        INIClass ini;
        ini.Load(cfile);

        /*
        **	Check for forced intro movie run disabling. If the conquer
        **	configuration file says "no", then don't run the intro. The first run also
        **	starts the first mission, so -NOINTRO has to prevent that as well.
        */
        if (!Special.IsFromInstall && !Settings.Startup.NoIntro) {
            Special.IsFromInstall = ini.Get_Bool("Intro", "PlayIntro", true);
        }
        SlowPalette = ini.Get_Bool("Options", "SlowPalette", false);

        /*
        ** Regardless of whether we should run it or not, here we're
        ** gonna change it to say "no" in the future.
        */
        if (Special.IsFromInstall) {
            BreakoutAllowed = true;
            //				BreakoutAllowed = false;
            ini.Put_Bool("Intro", "PlayIntro", false);
            ini.Save(cfile);
        }

        Memory_Error_Exit = Print_Error_End_Exit;

        Main_Game(argc, argv);

        /*
        ** Save settings if they were changed during gameplay.
        */
        if (restore_fullscreen) {
            Settings.Video.Windowed = false;
        }
        ini.Load(cfile);
        Settings.Save(ini);
        ini.Save(cfile);

        VisiblePage.Clear();
        HiddenPage.Clear();
        Memory_Error_Exit = Print_Error_Exit;

#ifdef NEW_VIDEO_BUILD
        Reset_Video_Mode();
#endif

        Sound_End();

        /*
        ** Flag that this is a clean shutdown (not killed with Ctrl-Alt-Del)
        */
        ReadyToQuit = 1;

        /*
        ** Post a message to our message handler to tell it to clean up.
        */
#if defined(_WIN32) && !defined(SDL_BUILD)
        PostMessage(MainWindow, WM_DESTROY, 0, 0);
#endif

#if defined(_WIN32) && !defined(SDL_BUILD)
        /*
        ** Wait until the message handler has dealt with the message
        */
        do {
            Keyboard->Check();
        } while (ReadyToQuit == 1);
#endif

        return (EXIT_SUCCESS);
    }

    return (EXIT_SUCCESS);
}

/* Initialize DirectDraw and surfaces */
bool InitDDraw(void)
{
    bool video_success = false;

    if (Set_Video_Mode(ScreenWidth, ScreenHeight, 8)) {
        video_success = true;
    }

    if (!video_success) {
#ifdef _WIN32
        MessageBoxA(MainWindow, TEXT_VIDEO_ERROR, TEXT_SHORT_TITLE, MB_ICONEXCLAMATION | MB_OK);
#endif
        return false;
    }

    if (ScreenWidth == 320) {
        VisiblePage.Init(ScreenWidth, ScreenHeight, NULL, 0, (GBC_Enum)0);
        ModeXBuff.Init(ScreenWidth, ScreenHeight, NULL, 0, (GBC_Enum)(GBC_VISIBLE | GBC_VIDEOMEM));
    } else {
        VisiblePage.Init(ScreenWidth, ScreenHeight, NULL, 0, (GBC_Enum)(GBC_VISIBLE | GBC_VIDEOMEM));

        /* Check that we really got a video memory page. Failure is fatal. */
        if (VisiblePage.IsAllocated()) {
            /* Aaaarrgghh! */
            WWDebugString(TEXT_DDRAW_ERROR);
            WWDebugString("\n");
#ifdef _WIN32
            MessageBoxA(MainWindow, TEXT_DDRAW_ERROR, TEXT_SHORT_TITLE, MB_ICONEXCLAMATION | MB_OK);
#endif
            return false;
        }

        /* If we have enough left then put the hidpage in video memory unless...
         *
         * If there is no blitter then we will get better performance with a system
         * memory hidpage
         *
         * Use a system memory page if the user has specified it via the ccsetup program.
         */
        unsigned video_memory = Get_Free_Video_Memory();
        unsigned video_capabilities = Get_Video_Hardware_Capabilities();

        if (video_memory < (unsigned)(ScreenWidth * ScreenHeight) || (!(video_capabilities & VIDEO_BLITTER))
            || (video_capabilities & VIDEO_NO_HARDWARE_ASSIST) || !VideoBackBufferAllowed) {
            HiddenPage.Init(ScreenWidth, ScreenHeight, NULL, 0, (GBC_Enum)0);
        } else {
            HiddenPage.Init(ScreenWidth, ScreenHeight, NULL, 0, (GBC_Enum)GBC_VIDEOMEM);

            /* Make sure we really got a video memory hid page. If we didnt then things
             * will run very slowly.
             */
            if (HiddenPage.IsAllocated()) {
                /* Oh dear, big trub. This must be an IBM Aptiva or something similarly cruddy.
                 * We must redo the Hidden Page as system memory.
                 */
                HiddenPage.Un_Init();
                HiddenPage.Init(ScreenWidth, ScreenHeight, NULL, 0, (GBC_Enum)0);
            } else {
                VisiblePage.Attach_DD_Surface(&HiddenPage);
            }
        }
    }

    SeenBuff.Attach(&VisiblePage, 0, 0, ScreenWidth, ScreenHeight);
    HidPage.Attach(&HiddenPage, 0, 0, ScreenWidth, ScreenHeight);
    return true;
}

/***********************************************************************************************
 * Prog_End -- Cleans up library systems in prep for game exit.                                *
 *                                                                                             *
 *    This routine should be called before the game terminates. It handles cleaning up         *
 *    library systems so that a graceful return to the host operating system is achieved.      *
 *                                                                                             *
 * INPUT:   why - text description of exit reason                                              *
 *          fatal - indicates a fatal error                                                    *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/20/1995 JLB : Created.                                                                 *
 *   08/07/2019  ST : Added why and fatal params                                               *
 *=============================================================================================*/
void Prog_End(const char* why, bool fatal)
{
    DBG_LOG("Prog_End()");

    if (why) {
        DBG_LOG(why);
    }
    if (fatal) {
        *((int*)0) = 0;
    }

    Sound_End();
    if (WWMouse) {
        delete WWMouse;
        WWMouse = NULL;
    }

    ProgEndCalled = true;
}

void Print_Error_End_Exit(char* string)
{
    Prog_End(string, true);
    printf("%s\n", string);
    exit(1);
}

void Print_Error_Exit(char* string)
{
    DBG_LOG(string);

    printf("%s\n", string);
    exit(1);
}

/***********************************************************************************************
 * Emergency_Exit -- Function to call when we want to exit unexpectedly.                       *
 *                   Use this function instead of exit(n) so everything is properly cleaned up.*
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Code to return to the OS                                                          *
 *                                                                                             *
 * OUTPUT:   Nothing                                                                           *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    3/13/97 1:32AM ST : Created                                                              *
 *=============================================================================================*/
void Emergency_Exit(int code)
{
    /*
    ** Clear out the video buffers so we dont glitch when we lose focus
    */
    VisiblePage.Clear();
    HiddenPage.Clear();
    BlackPalette.Set();
    Memory_Error_Exit = Print_Error_Exit;

    /*
    ** Flag that this is an emergency shut down - not a clean shutdown but
    ** not killed with Ctrl-Alt-Del either.
    */
    ReadyToQuit = 3;

    /*
    ** Post a message to our message handler to tell it to clean up.
    */
#ifdef SDL_BUILD
    SDL_Event sdlevent = {};
#ifdef SDL3_BUILD
    sdlevent.type = SDL_EVENT_QUIT;
#else
    sdlevent.type = SDL_QUIT;
#endif
    SDL_PushEvent(&sdlevent);
#elif defined _WIN32
    PostMessage(MainWindow, WM_DESTROY, 0, 0);
#endif

#if defined(_WIN32) && !defined(SDL_BUILD)
    /*
    ** Wait until the message handler has dealt with the message
    */
    do {
        Keyboard->Check();
    } while (ReadyToQuit == 3);
#endif

    exit(code);
}

/***********************************************************************************************
 * Read_Setup_Options -- Read stuff in from the INI file that we need to know sooner           *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Ptr to config file class                                                          *
 *                                                                                             *
 * OUTPUT:   Nothing                                                                           *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    6/7/96 4:09PM ST : Created                                                               *
 *   09/30/1996 JLB : Uses INI class.                                                          *
 *=============================================================================================*/
void Read_Setup_Options(RawFileClass* config_file)
{
    INIClass ini;

    ini.Load(*config_file);

    /*
    ** Read in global settings
    */
    Settings.Load(ini);

    /*
    ** Read in the boolean options
    */
    VideoBackBufferAllowed = ini.Get_Bool("Options", "VideoBackBuffer", true);
    AllowHardwareBlitFills = ini.Get_Bool("Options", "HardwareFills", true);
}

void Get_OS_Version(void)
{
    // PG
    // WindowsNT = ((GetVersion() & 0x80000000) == 0) ? true : false;

#if (0)
    OSVERSIONINFO osversion;
    if (GetVersionEx(&osversion)) {
        WindowsNT = (osversion.dwPlatformId == VER_PLATFORM_WIN32_NT) ? true : false;
        OutputDebugString("RA95 - Got OS version\n");
    } else {
        OutputDebugString("RA95 - Failed to get OS version\n");
        char debugstr[128];
        sprintf(debugstr, "RA95 - Error code is %d\n", GetLastError());
        OutputDebugString(debugstr);
    }
#endif //(0)
}
