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

#include "function.h"
#include "replay.h"
#include "carry.h"
#include "event.h"
#include "list.h"
#include "msgbox.h"
#include "spawner.h"
#include "textbtn.h"
#include "common/debugstring.h"
#include "common/file.h"
#include "common/framelimit.h"
#include "common/paths.h"
#include <time.h>
#include <string>
#include <vector>

#define COMMAND_LINE_REPLAY_NAME "RECORD.BIN"

struct ReplayHeaderType
{
    char Magic[4];
    unsigned int Version;
    unsigned int EventSize;
    unsigned int PlayerSize;
    char ScenarioName[_MAX_FNAME + _MAX_EXT];
};

static char const ReplayMagic[4] = {'R', 'A', 'R', 'P'};
/*
** Version 1 has another checksum of the game, so those replays play without a check.
*/
static unsigned int const REPLAY_VERSION_OLD_CHECKSUM = 1;
static unsigned int const REPLAY_VERSION = 2;

/*
** Is the current file one that was named by Start_Recording()?
*/
static bool IsAutoSaved = false;

static bool IsPlaybackContinued = false;
static bool IsPlaybackOutOfSync = false;
static bool IsPlaybackChecked = true;
static bool HasPlaybackFrame = false;
static ReplayFrameType PlaybackFrame;

/*
** Settings of the user that a replay changes.
*/
static unsigned int SavedGameSpeed;
static SpecialClass SavedSpecial;
static bool SavedAntsEnabled;
static bool SavedAttract;

/*
** Reads or writes the state that a scenario is started with.
*/
template <class T> static bool Transfer(CCFileClass& file, bool write, T& value)
{
    if (write) {
        return file.Write(&value, sizeof(T)) == sizeof(T);
    }
    return file.Read(&value, sizeof(T)) == sizeof(T);
}

static bool Transfer_Scenario_State(CCFileClass& file, bool write, bool& is_continued)
{
    bool ok = Transfer(file, write, is_continued);

    if (ok) {
        if (write) {
            Session.Save(file);
        } else {
            Clear_Vector(&Session.Players);
            Session.Load(file);
        }
    }

    ok = ok && Transfer(file, write, Session.ScenarioIsOfficial);
    ok = ok && Transfer(file, write, bAftermathMultiplayer);
    ok = ok && Transfer(file, write, AntsEnabled);
    ok = ok && Transfer(file, write, BuildLevel);
    ok = ok && Transfer(file, write, Debug_Unshroud);
    ok = ok && Transfer(file, write, Seed);
    ok = ok && Transfer(file, write, Frame);
    ok = ok && Transfer(file, write, Whom);
    ok = ok && Transfer(file, write, Special);
    ok = ok && Transfer(file, write, Options.GameSpeed);

    /*
    ** The multiplayer dialogs set these rules directly.
    */
    bool is_growth = Rule.IsTGrowth;
    bool is_spread = Rule.IsTSpread;
    ok = ok && Transfer(file, write, is_growth);
    ok = ok && Transfer(file, write, is_spread);
    Rule.IsTGrowth = is_growth;
    Rule.IsTSpread = is_spread;

    ok = ok && Transfer(file, write, SaveTanya);
    ok = ok && Transfer(file, write, Scen.RandomNumber);
    ok = ok && Transfer(file, write, Scen.Scenario);
    ok = ok && Transfer(file, write, Scen.ScenarioName);
    ok = ok && Transfer(file, write, Scen.Difficulty);
    ok = ok && Transfer(file, write, Scen.CDifficulty);
    ok = ok && Transfer(file, write, Scen.CarryOverMoney);
    ok = ok && Transfer(file, write, Scen.CarryOverTimer);

    /*
    ** The objects carried over from the previous scenario.
    */
    int count = 0;
    if (write) {
        for (CarryoverClass* cptr = Carryover; cptr != NULL; cptr = (CarryoverClass*)cptr->Get_Next()) {
            count++;
        }
    } else {
        while (Carryover != NULL) {
            CarryoverClass* cptr = (CarryoverClass*)Carryover->Get_Next();
            Carryover->Remove();
            delete Carryover;
            Carryover = cptr;
        }
    }

    ok = ok && Transfer(file, write, count);
    CarryoverClass* cptr = Carryover;
    for (int index = 0; ok && index < count; index++) {
        if (!write) {
            cptr = new CarryoverClass;
        }
        ok = ok && Transfer(file, write, cptr->RTTI);
        ok = ok && Transfer(file, write, cptr->Type);
        ok = ok && Transfer(file, write, cptr->Cell);
        ok = ok && Transfer(file, write, cptr->Strength);
        ok = ok && Transfer(file, write, cptr->House);
        if (write) {
            cptr = (CarryoverClass*)cptr->Get_Next();
        } else if (Carryover == NULL) {
            Carryover = cptr;
        } else {
            cptr->Add_Tail(*Carryover);
        }
    }

    return ok;
}

static bool Read_Header(CCFileClass& file, ReplayHeaderType& header)
{
    if (!Transfer(file, false, header) || memcmp(header.Magic, ReplayMagic, sizeof(header.Magic)) != 0
        || header.Version < REPLAY_VERSION_OLD_CHECKSUM
        || header.Version > REPLAY_VERSION || header.EventSize != sizeof(EventClass)
        || header.PlayerSize != sizeof(NodeNameType)) {
        return false;
    }
    header.ScenarioName[sizeof(header.ScenarioName) - 1] = '\0';
    return true;
}

void Start_Recording(bool is_continued)
{
#ifndef REMASTER_BUILD
    if (Session.Play || Debug_Map) {
        return;
    }

    /*
    ** The settings from SPAWN.INI that affect the game aren't part of a replay.
    */
    if (Spawner.IsActive) {
        Stop_Recording();
        return;
    }

    /*
    ** A game recorded from the command line always uses the same file, so only the first scenario can
    ** be kept.
    */
    if (Session.Record && !IsAutoSaved && is_continued) {
        Stop_Recording();
        return;
    }

    if (!Session.Record || IsAutoSaved) {
        Stop_Recording();
        if (!Options.AutoSaveReplays) {
            return;
        }

        time_t now = time(NULL);
        char stamp[32];
        strftime(stamp, sizeof(stamp), "%Y-%m-%d-%H-%M-%S", localtime(&now));
        std::string name = std::string("game-") + stamp + ".replay";
        Session.RecordFile.Set_Name(name.c_str());
        Session.Record = true;
        IsAutoSaved = true;
    }

    ReplayHeaderType header;
    memset(&header, 0, sizeof(header));
    memcpy(header.Magic, ReplayMagic, sizeof(header.Magic));
    header.Version = REPLAY_VERSION;
    header.EventSize = sizeof(EventClass);
    header.PlayerSize = sizeof(NodeNameType);
    strncpy(header.ScenarioName, Scen.ScenarioName, sizeof(header.ScenarioName) - 1);

    if (!Session.RecordFile.Open(WRITE) || !Transfer(Session.RecordFile, true, header)
        || !Transfer_Scenario_State(Session.RecordFile, true, is_continued)) {
        DBG_WARN("Could not write replay '%s'", Session.RecordFile.File_Name());
        Stop_Recording();
    }
#endif
}

void Stop_Recording(void)
{
    if (Session.Record) {
        Session.RecordFile.Close();
        Session.RecordFile.Set_Name(COMMAND_LINE_REPLAY_NAME);
        Session.Record = false;
        IsAutoSaved = false;
    }
}

bool Start_Playback(void)
{
    ReplayHeaderType header;

    Stop_Recording();
    SavedGameSpeed = Options.GameSpeed;
    SavedSpecial = Special;
    SavedAntsEnabled = AntsEnabled;
    SavedAttract = Session.Attract;
    IsPlaybackOutOfSync = false;
    HasPlaybackFrame = false;
    Session.Play = true;

    if (!Session.RecordFile.Is_Available() || !Session.RecordFile.Open(READ) || !Read_Header(Session.RecordFile, header)
        || !Transfer_Scenario_State(Session.RecordFile, false, IsPlaybackContinued)) {
        Stop_Playback();
        return false;
    }
    IsPlaybackChecked = header.Version > REPLAY_VERSION_OLD_CHECKSUM;
    return true;
}

void Stop_Playback(void)
{
    if (Session.Play) {
        Session.RecordFile.Close();
        Session.RecordFile.Set_Name(COMMAND_LINE_REPLAY_NAME);
        Session.Play = false;
        Session.Type = GAME_NORMAL;
        Options.GameSpeed = SavedGameSpeed;
        Special = SavedSpecial;
        AntsEnabled = SavedAntsEnabled;
        Session.Attract = SavedAttract;
        IsPlaybackContinued = false;

        /*
        ** Playing back replaced the user's name, color and side.
        */
        Session.Read_MultiPlayer_Settings();
    }
}

ReplayFrameType const* Next_Playback_Frame(void)
{
    if (!HasPlaybackFrame) {
        HasPlaybackFrame = Transfer(Session.RecordFile, false, PlaybackFrame);
    }
    return HasPlaybackFrame ? &PlaybackFrame : NULL;
}

void Finish_Playback_Frame(void)
{
    HasPlaybackFrame = false;
}

void Check_Playback_Sync(unsigned int crc)
{
    if (IsPlaybackChecked && !IsPlaybackOutOfSync && crc != PlaybackFrame.CRC) {
        IsPlaybackOutOfSync = true;
        DBG_WARN("Replay is out of sync since frame %d", Frame);
#ifdef SAVEGAME_TEST
        fprintf(stderr, "Replay is out of sync since frame %d\n", Frame);
#endif
    }
}

bool Is_Playback_Continued(void)
{
    return Session.Play && IsPlaybackContinued;
}

unsigned int User_Game_Speed(void)
{
    return Session.Play ? SavedGameSpeed : Options.GameSpeed;
}

/***********************************************************************************************
 * Select_Load_Menu_Type -- Asks whether to load a saved game or a replay.                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  What the user chose to load.                                                       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *=============================================================================================*/
LoadMenuType Select_Load_Menu_Type(void)
{
    enum
    {
        BUTTON_LOAD_GAME = 100,
        BUTTON_LOAD_REPLAY,
        BUTTON_CANCEL,
        NUM_OF_BUTTONS = 3
    };

    int const dialog_w = 190 * RESFACTOR;
    int const dialog_h = 78 * RESFACTOR;
    int const dialog_x = (SeenBuff.Get_Width() - dialog_w) / 2;
    int const dialog_y = 90 * RESFACTOR + HIRES_ADJ_H;
    int const margin = 7 * RESFACTOR;
    int const button_w = 80 * RESFACTOR;
    int const cancel_w = 60 * RESFACTOR;
    int const button_h = 9 * RESFACTOR;
    int const center_x = dialog_x + dialog_w / 2;
    int const game_y = dialog_y + margin * 3;
    int const replay_y = game_y + button_h + 2 * RESFACTOR;
    int const cancel_y = replay_y + button_h + margin;

    TextButtonClass gamebtn(
        BUTTON_LOAD_GAME, "Load Game", TPF_BUTTON, center_x - button_w / 2, game_y, button_w, button_h);
    TextButtonClass replaybtn(
        BUTTON_LOAD_REPLAY, "Load Replay", TPF_BUTTON, center_x - button_w / 2, replay_y, button_w, button_h);
    TextButtonClass cancelbtn(
        BUTTON_CANCEL, TXT_CANCEL, TPF_BUTTON, center_x - cancel_w / 2, cancel_y, cancel_w, button_h);
    TextButtonClass* buttons[NUM_OF_BUTTONS] = {&gamebtn, &replaybtn, &cancelbtn};

    ControlClass* commands = &gamebtn;
    replaybtn.Add_Tail(*commands);
    cancelbtn.Add_Tail(*commands);

    int current = 0;
    buttons[current]->Turn_On();

    Set_Logic_Page(SeenBuff);
    Keyboard->Clear();
    Fancy_Text_Print(TXT_NONE, 0, 0, GadgetClass::Get_Color_Scheme(), TBLACK, TPF_CENTER | TPF_TEXT);

    bool display = true;
    int selection = -1;
    while (selection == -1) {
        if (AllSurfaces.SurfacesRestored) {
            AllSurfaces.SurfacesRestored = false;
            display = true;
        }

        Call_Back();

        if (display) {
            Hide_Mouse();
            Load_Title_Page(true);
            CCPalette.Set();
            Dialog_Box(dialog_x, dialog_y, dialog_w, dialog_h);
            Draw_Caption("Load Game/Replay", dialog_x, dialog_y, dialog_w);
            commands->Flag_List_To_Redraw();
            Show_Mouse();
            display = false;
        }

        KeyNumType input = commands->Input();
        int next = current;

        switch (input) {
        case (BUTTON_LOAD_GAME | KN_BUTTON):
        case (BUTTON_LOAD_REPLAY | KN_BUTTON):
        case (BUTTON_CANCEL | KN_BUTTON):
            selection = (input & ~KN_BUTTON) - BUTTON_LOAD_GAME;
            next = selection;
            break;

        case KN_ESC:
            selection = BUTTON_CANCEL - BUTTON_LOAD_GAME;
            next = selection;
            break;

        case KN_RETURN:
            selection = current;
            break;

        case KN_UP:
            next = (current + NUM_OF_BUTTONS - 1) % NUM_OF_BUTTONS;
            break;

        case KN_DOWN:
            next = (current + 1) % NUM_OF_BUTTONS;
            break;

        default:
            break;
        }

        if (next != current) {
            buttons[current]->Turn_Off();
            buttons[current]->Flag_To_Redraw();
            current = next;
            buttons[current]->Turn_On();
            buttons[current]->Flag_To_Redraw();
        }

        if (selection != -1) {
            buttons[current]->IsPressed = true;
            buttons[current]->Draw_Me(true);
        }

        Frame_Limiter();
    }

    switch (selection + BUTTON_LOAD_GAME) {
    case BUTTON_LOAD_GAME:
        return SELECT_LOAD_SAVEGAME;

    case BUTTON_LOAD_REPLAY:
        return SELECT_LOAD_REPLAY;

    default:
        return SELECT_CANCEL;
    }
}

struct ReplayFileType
{
    std::string Name;
    std::string Description;
    unsigned int DateTime;
    bool IsValid;
};

/*
** Finds all replays, with the newest first.
*/
static std::vector<ReplayFileType> Find_Replays(void)
{
    std::vector<ReplayFileType> files;
    Find_File_Data* ff = nullptr;
    std::string path = Paths.Concatenate_Paths(Paths.User_Path(), "*.replay");

    bool found = Find_First(path.c_str(), 0, &ff);
    while (found) {
        ReplayFileType entry;
        ReplayHeaderType header;
        CCFileClass file(ff->GetName());

        entry.Name = ff->GetName();
        entry.DateTime = ff->GetTime();
        entry.IsValid = file.Open(READ) && Read_Header(file, header);
        file.Close();
        entry.Description = entry.IsValid ? entry.Name + "  (" + header.ScenarioName + ")" : "(old) " + entry.Name;

        size_t index = 0;
        while (index < files.size()
               && (files[index].DateTime > entry.DateTime
                   || (files[index].DateTime == entry.DateTime && files[index].Name > entry.Name))) {
            index++;
        }
        files.insert(files.begin() + index, entry);

        found = Find_Next(ff);
    }
    if (ff) {
        Find_Close(ff);
    }

    return files;
}

/***********************************************************************************************
 * Select_Replay -- Lets the user choose a replay to play back.                                *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Was a replay chosen? Session.RecordFile is set to it then.                   *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *=============================================================================================*/
bool Select_Replay(void)
{
    enum
    {
        BUTTON_LOAD = 100,
        BUTTON_CANCEL,
        BUTTON_LIST
    };

    std::vector<ReplayFileType> files = Find_Replays();
    if (files.empty()) {
        WWMessageBox().Process("There are no replays to load.");
        return false;
    }

    int const dialog_w = 250 * RESFACTOR;
    int const dialog_h = 156 * RESFACTOR;
    int const dialog_x = (SeenBuff.Get_Width() - dialog_w) / 2;
    int const dialog_y = (SeenBuff.Get_Height() - dialog_h) / 2;
    int const margin = 7 * RESFACTOR;
    int const list_margin = 16 * RESFACTOR;
    int const list_y = dialog_y + margin * 2 + 11 * RESFACTOR;
    int const button_w = 50 * RESFACTOR;
    int const button_y = dialog_y + dialog_h - 13 * RESFACTOR - margin;
    int const center_x = dialog_x + dialog_w / 2;

    TextButtonClass loadbtn(BUTTON_LOAD, TXT_LOAD_BUTTON, TPF_BUTTON, center_x - button_w - margin, button_y, button_w);
    TextButtonClass cancelbtn(BUTTON_CANCEL, TXT_CANCEL, TPF_BUTTON, center_x + margin, button_y, button_w);
    ListClass listbtn(BUTTON_LIST,
                      dialog_x + list_margin,
                      list_y,
                      dialog_w - list_margin * 2,
                      104 * RESFACTOR,
                      TPF_6PT_GRAD | TPF_NOSHADOW,
                      MFCD::Retrieve("BTN-UP.SHP"),
                      MFCD::Retrieve("BTN-DN.SHP"));

    for (size_t index = 0; index < files.size(); index++) {
        listbtn.Add_Item(files[index].Description.c_str());
    }

    ControlClass* commands = &loadbtn;
    cancelbtn.Add_Tail(*commands);
    listbtn.Add_Tail(*commands);

    Set_Logic_Page(SeenBuff);
    Keyboard->Clear();

    bool display = true;
    for (;;) {
        Call_Back();

        if (AllSurfaces.SurfacesRestored) {
            AllSurfaces.SurfacesRestored = false;
            display = true;
        }

        if (display) {
            Hide_Mouse();
            Dialog_Box(dialog_x, dialog_y, dialog_w, dialog_h);
            Draw_Caption("Load Replay", dialog_x, dialog_y, dialog_w);
            commands->Flag_List_To_Redraw();
            Show_Mouse();
            display = false;
        }

        switch (commands->Input()) {
        case KN_RETURN:
        case (BUTTON_LOAD | KN_BUTTON): {
            ReplayFileType const& file = files[listbtn.Current_Index()];
            if (file.IsValid) {
                Session.RecordFile.Set_Name(file.Name.c_str());
                return true;
            }
            WWMessageBox().Process("This replay was made by another version of the game.");
            loadbtn.Turn_Off();
            loadbtn.IsPressed = false;
            display = true;
        } break;

        case KN_ESC:
        case (BUTTON_CANCEL | KN_BUTTON):
            return false;

        default:
            break;
        }

        Frame_Limiter();
    }
}
