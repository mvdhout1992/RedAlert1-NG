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

#include "hotkeylookup.h"

HotkeyInfo const HotkeyTable[HOTKEY_COUNT] = {
    {"KeySelectType", KN_W, true, false},
    {"KeySelectCombatants", KN_V, true, false},
    {"KeyHealthNav", KN_J, true, false},
    {"KeyDeploy", KN_D, false, false},
    {"KeyFollow", (KeyNumType)(KN_F | KN_CTRL_BIT), false, true},
    {"KeyRadarEvent", KN_M, false, true},
    {"KeyTabStructures", (KeyNumType)(KN_Q | KN_CTRL_BIT), false, false},
    {"KeyTabDefenses", (KeyNumType)(KN_W | KN_CTRL_BIT), false, false},
    {"KeyTabInfantry", (KeyNumType)(KN_E | KN_CTRL_BIT), false, false},
    {"KeyTabUnits", (KeyNumType)(KN_R | KN_CTRL_BIT), false, false},
    {"KeyScreenshot", (KeyNumType)(KN_S | KN_CTRL_BIT), false, true},
    {"KeyCheer", KN_C, false, false},
    {"KeyBeacon", (KeyNumType)(KN_B | KN_CTRL_BIT), false, false},
    {"KeyDeleteBeacon", KN_DELETE, false, false},
    {"KeyPlanningMode", KN_Z, false, false},
    {"KeyCursorPosition", KN_NONE, false, true},
    {"KeyPlaceBuilding", KN_NONE, false, false},
    {"KeyRepeatBuilding", KN_NONE, false, false},
};

HotkeyType Find_Hotkey(KeyNumType input, KeyNumType const* keys, bool& is_shift)
{
    return Find_Hotkey(input, keys, is_shift, HotkeyTable, HOTKEY_COUNT);
}

HotkeyType Find_Hotkey(KeyNumType input,
                       KeyNumType const* keys,
                       bool& is_shift,
                       HotkeyInfo const* info,
                       int count)
{
    input = (KeyNumType)(input & ~WWKEY_VK_BIT);
    is_shift = false;

    /*
    ** Releases and mouse buttons are not a hotkey press.
    */
    if (input == KN_NONE || (input & WWKEY_RLS_BIT) != 0 || (input & WWKEY_BTN_BIT) != 0) {
        return HOTKEY_NONE;
    }

    /*
    ** An exact match wins over the Shift variant of another row.
    */
    for (int i = 0; i < count; i++) {
        if (keys[i] != KN_NONE && keys[i] == input) {
            return (HotkeyType)i;
        }
    }

    if ((input & WWKEY_SHIFT_BIT) != 0) {
        KeyNumType const without_shift = (KeyNumType)(input & ~WWKEY_SHIFT_BIT);
        for (int i = 0; i < count; i++) {
            if (info[i].IsShiftAllowed && keys[i] != KN_NONE && (keys[i] & WWKEY_SHIFT_BIT) == 0
                && keys[i] == without_shift) {
                is_shift = true;
                return (HotkeyType)i;
            }
        }
    }
    return HOTKEY_NONE;
}

bool Is_Hotkey_Release(KeyNumType input, KeyNumType binding)
{
    binding = (KeyNumType)(binding & ~WWKEY_VK_BIT);
    if (binding == KN_NONE || (binding & 0xFF) == 0) {
        return false;
    }
    return (input & WWKEY_RLS_BIT) != 0 && (input & 0xFF) == (binding & 0xFF);
}

/*
** Holding a key can lose the release in a dialog. After this time the next press counts as a new
** one, even if no release arrived.
*/
static unsigned const REPEAT_TIME = 1100;

HotkeyRepeatClass::HotkeyRepeatClass()
    : Key(KN_NONE)
    , Time(0)
    , IsDown(false)
{
}

bool HotkeyRepeatClass::Is_Repeat(KeyNumType input, unsigned milliseconds)
{
    input = (KeyNumType)(input & ~WWKEY_VK_BIT);
    if (input == KN_NONE || (input & 0xFF) == 0 || (input & WWKEY_BTN_BIT) != 0) {
        return false;
    }

    KeyNumType const key = (KeyNumType)(input & 0xFF);
    if ((input & WWKEY_RLS_BIT) != 0) {
        if (IsDown && key == (Key & 0xFF)) {
            IsDown = false;
        }
        return false;
    }

    if (IsDown && key == (Key & 0xFF) && (unsigned)(milliseconds - Time) <= REPEAT_TIME) {
        Time = milliseconds;
        return true;
    }

    Key = key;
    Time = milliseconds;
    IsDown = true;
    return false;
}