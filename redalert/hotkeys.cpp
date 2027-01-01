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
#include "beacon.h"
#include "hotkeylookup.h"
#include "hotkeys.h"
#include "options.h"
#include "settings.h"
#include "planning.h"
#include "planview.h"
#include "spawner.h"
#include "txtlabel.h"
#include <chrono>

#ifndef REMASTER_BUILD

static unsigned Milliseconds()
{
    static std::chrono::steady_clock::time_point const start = std::chrono::steady_clock::now();
    std::chrono::steady_clock::duration const elapsed = std::chrono::steady_clock::now() - start;
    return (unsigned)std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count();
}

/*
** Spectators and replay viewers may only use the hotkeys that are allowed for them.
*/
static bool Is_Viewer()
{
    return Session.Play || Spawner.Is_Spectator(PlayerPtr->Class->House);
}

/*
** The message of the previous command is replaced, so that repeated commands don't push the chat
** off the screen.
*/
void Hotkey_Message(char const* text)
{
    static int const MESSAGE_ID = 0x484B;
    static int const MESSAGE_TIME = 3 * TIMER_SECOND;

    TextLabelClass* label = Session.Messages.Get_Label(MESSAGE_ID);
    if (label != NULL) {
        snprintf(label->Text, MAX_MESSAGE_LENGTH, "%s", text);
        label->UserData1 = TickCount + MESSAGE_TIME;
    } else {
        Session.Messages.Add_Message(NULL,
                                     MESSAGE_ID,
                                     text,
                                     PlayerPtr->RemapColor,
                                     TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW,
                                     MESSAGE_TIME);
    }
    Map.Flag_To_Redraw(false);
}

static void Hotkey_Cursor_Position()
{
    int const x = Get_Mouse_X();
    int const y = Get_Mouse_Y();
    if (!Map.Is_Over_Tactical(x, y)) {
        return;
    }
    CELL const cell = Map.Click_Cell_Calc(x, y);
    char text[64];
    snprintf(text, sizeof(text), "Cell %d, %d (%d)", Cell_X(cell), Cell_Y(cell), (int)cell);
    Hotkey_Message(text);
}

/*
** Repeat last building: remembers the last building type whose production started from
** the sidebar, and starts it again with a normal PRODUCE event.
*/
static int LastBuildingID = -1;

void Hotkey_Clear_Building(void)
{
    LastBuildingID = -1;
}

void Hotkey_Note_Building(int id)
{
    if (id >= 0) {
        LastBuildingID = id;
    }
}

void Hotkey_Place_Building(void)
{
    if (PlayerPtr == NULL || Map.PendingObject != NULL) {
        return;
    }
    FactoryClass* factory = PlayerPtr->Fetch_Factory(RTTI_BUILDINGTYPE);
    if (factory == NULL || factory->Is_Building() || !factory->Has_Completed()) {
        return;
    }
    TechnoClass* pending = factory->Get_Object();
    if (pending == NULL || pending->What_Am_I() != RTTI_BUILDING) {
        return;
    }
    BuildingClass* builder = pending->Who_Can_Build_Me(false, false);
    if (builder != NULL) {
        PlayerPtr->Manual_Place(builder, (BuildingClass*)pending);
    }
}

void Hotkey_Repeat_Building(void)
{
    if (PlayerPtr == NULL || LastBuildingID < 0) {
        return;
    }
    if (PlayerPtr->Is_Hack_Prevented(RTTI_BUILDINGTYPE, LastBuildingID)) {
        return;
    }
    bool is_in_sidebar = false;
    for (int column = 0; column < SidebarClass::COLUMNS && !is_in_sidebar; column++) {
        SidebarClass::StripClass const& strip = Map.Column[column];
        for (int index = 0; index < strip.BuildableCount; index++) {
            if (strip.Buildables[index].BuildableType == RTTI_BUILDINGTYPE
                && strip.Buildables[index].BuildableID == LastBuildingID) {
                is_in_sidebar = true;
                break;
            }
        }
    }
    if (!is_in_sidebar) {
        return;
    }
    FactoryClass* factory = PlayerPtr->Fetch_Factory(RTTI_BUILDINGTYPE);
    if (factory != NULL && (factory->Is_Building() || factory->Has_Completed())) {
        Speak(VOX_NO_FACTORY);
        return;
    }
    Speak(VOX_BUILDING);
    OutList.Add(EventClass(EventClass::PRODUCE, RTTI_BUILDINGTYPE, LastBuildingID));
}

void Hotkey_Process(KeyNumType& input, KeyNumType key)
{
    static HotkeyRepeatClass repeat;

    /*
    ** The filter sees every key event, also the ones that an existing command already handled.
    */
    bool const is_repeat = repeat.Is_Repeat(key, Milliseconds());

    /*
    ** Releases come before the lookup of presses, which ignores them. The release of the
    ** select type key ends its mode, or selects the same type when it was a short press.
    */
    if (Is_Hotkey_Release(key, OptionsClass::HotkeyKeys[HOTKEY_SELECT_TYPE])) {
        if (Hotkey_Type_Select_Release(Milliseconds())) {
            input = KN_NONE;
        }
        return;
    }

    if (Is_Hotkey_Release(key, OptionsClass::HotkeyKeys[HOTKEY_PLAN])) {
        if (Plan_Release()) {
            input = KN_NONE;
        }
        return;
    }

    if (input == KN_NONE) {
        return;
    }

    bool is_shift = false;
    HotkeyType const hotkey = Find_Hotkey(input, OptionsClass::HotkeyKeys, is_shift);
    if (hotkey == HOTKEY_NONE) {
        return;
    }
    if (is_repeat) {
        input = KN_NONE;
        return;
    }
    if (Is_Viewer() && !HotkeyTable[hotkey].IsViewerAllowed) {
        input = KN_NONE;
        return;
    }

    switch (hotkey) {
    case HOTKEY_SELECT_TYPE:
        Hotkey_Type_Select_Press(Milliseconds());
        break;

    case HOTKEY_SELECT_COMBATANTS:
        Hotkey_Select_Combatants(is_shift);
        break;

    case HOTKEY_HEALTH_NAV:
        Hotkey_Health_Nav(is_shift);
        break;

    case HOTKEY_DEPLOY:
        Hotkey_Deploy();
        break;

    case HOTKEY_PLACE_BUILDING:
        if (Settings.Options.ExtendedControls) {
            Hotkey_Place_Building();
        }
        break;

    case HOTKEY_REPEAT_BUILDING:
        if (Settings.Options.ExtendedControls) {
            Hotkey_Repeat_Building();
        }
        break;

    case HOTKEY_FOLLOW:
        Hotkey_Follow();
        break;

    case HOTKEY_RADAR_EVENT:
        Hotkey_Radar_Event();
        break;

    case HOTKEY_TAB_STRUCTURES:
        Hotkey_Tab_Structures();
        break;

    case HOTKEY_TAB_DEFENSES:
        Hotkey_Tab_Defenses();
        break;

    case HOTKEY_TAB_INFANTRY:
        Hotkey_Tab_Infantry();
        break;

    case HOTKEY_TAB_UNITS:
        Hotkey_Tab_Units();
        break;

    case HOTKEY_SCREENSHOT:
        Hotkey_Screenshot();
        break;

    case HOTKEY_CHEER:
        Hotkey_Cheer();
        break;

    case HOTKEY_BEACON:
        Beacon_Toggle_Placement();
        break;

    case HOTKEY_DELETE:
        if (!Plan_View_Delete_Key() && !Beacon_Delete_Key()) {
            return;
        }
        break;

    case HOTKEY_PLAN:
        Plan_Press();
        break;

    case HOTKEY_CURSOR_POSITION:
        Hotkey_Cursor_Position();
        break;

    default:
        break;
    }
    input = KN_NONE;
}

#endif