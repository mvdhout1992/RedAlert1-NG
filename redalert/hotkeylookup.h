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

#ifndef HOTKEYLOOKUP_H
#define HOTKEYLOOKUP_H

#include "wwkeyboard.h"

/*
** The commands that can be bound to a key. The rows of HotkeyTable and the keys in
** OptionsClass::HotkeyKeys are in this order.
*/
enum HotkeyType
{
    HOTKEY_NONE = -1,
    HOTKEY_FIRST = 0,
    HOTKEY_SELECT_TYPE = HOTKEY_FIRST,
    HOTKEY_SELECT_COMBATANTS,
    HOTKEY_HEALTH_NAV,
    HOTKEY_DEPLOY,
    HOTKEY_FOLLOW,
    HOTKEY_RADAR_EVENT,
    HOTKEY_TAB_STRUCTURES,
    HOTKEY_TAB_DEFENSES,
    HOTKEY_TAB_INFANTRY,
    HOTKEY_TAB_UNITS,
    HOTKEY_SCREENSHOT,
    HOTKEY_CHEER,
    HOTKEY_BEACON,
    HOTKEY_DELETE,
    HOTKEY_PLAN,
    HOTKEY_CURSOR_POSITION,
    HOTKEY_PLACE_BUILDING,
    HOTKEY_REPEAT_BUILDING,
    HOTKEY_COUNT
};

/*
** One row of HotkeyTable. IsShiftAllowed lets the command also use Shift plus its key, to add to
** the selection. IsViewerAllowed lets spectators and replay viewers use it too.
*/
struct HotkeyInfo
{
    char const* IniName;
    KeyNumType Default;
    bool IsShiftAllowed;
    bool IsViewerAllowed;
};

extern HotkeyInfo const HotkeyTable[HOTKEY_COUNT];

/*
** Finds the hotkey of an event. is_shift is set if it matched through the Shift variant of a row.
*/
HotkeyType Find_Hotkey(KeyNumType input, KeyNumType const* keys, bool& is_shift);
HotkeyType Find_Hotkey(KeyNumType input,
                       KeyNumType const* keys,
                       bool& is_shift,
                       HotkeyInfo const* info,
                       int count);

/*
** Is this the release of the key of a binding? The modifiers don't matter, because they can be
** released first.
*/
bool Is_Hotkey_Release(KeyNumType input, KeyNumType binding);

/*
** Filters key repeats. Holding a key makes the system send the press again and again, without a
** release in between, while the commands should only run once.
*/
class HotkeyRepeatClass
{
public:
    HotkeyRepeatClass();

    bool Is_Repeat(KeyNumType input, unsigned milliseconds);

private:
    KeyNumType Key; // Low byte of the key that was pressed.
    unsigned Time;  // Time of the last press of that key, in milliseconds.
    bool IsDown;    // Was the key pressed and not released since?
};

#endif