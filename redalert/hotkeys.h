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

#ifndef HOTKEYS_H
#define HOTKEYS_H

#include "defines.h"
#include "wwkeyboard.h"

class HouseClass;
class ObjectClass;

/*
** Runs the hotkey command of a key event, if there is one. key is the key event before the
** existing game commands handled it, because the repeat filter has to see all of them.
*/
void Hotkey_Process(KeyNumType& input, KeyNumType key);

/*
** Shows a message on the screen about a hotkey command, for a few seconds.
*/
void Hotkey_Message(char const* text);

/*
** Commands of hotkeyselect.cpp.
*/
void Hotkey_Type_Select_Press(unsigned milliseconds);
bool Hotkey_Type_Select_Release(unsigned milliseconds);
bool Hotkey_Is_Type_Selecting(void);
void Hotkey_Type_Select_Band(void);
void Hotkey_Type_Select_Toggle(ObjectClass* object);
void Hotkey_Type_Select_Click(ObjectClass* object);
bool Hotkey_Is_Type_Select_Target(ObjectClass const* object);
void Hotkey_Select_Combatants(bool is_shift);
void Hotkey_Health_Nav(bool is_shift);
void Hotkey_Deploy(void);
void Hotkey_Place_Building(void);
void Hotkey_Repeat_Building(void);
void Hotkey_Note_Building(int id);
void Hotkey_Clear_Building(void);
void Hotkey_Cheer(void);
void Hotkey_Cheer_Execute(HouseClass* house);
void Hotkey_Detach(TARGET target, bool all);
void Hotkey_Clear(void);

/*
** Commands of hotkeyview.cpp.
*/
void Hotkey_Follow(void);
void Hotkey_Follow_AI(void);
void Hotkey_Radar_Event(void);
void Hotkey_Add_Radar_Event(CELL cell);
void Hotkey_Tab_Structures(void);
void Hotkey_Tab_Defenses(void);
void Hotkey_Tab_Infantry(void);
void Hotkey_Tab_Units(void);
void Hotkey_Screenshot(void);
void Hotkey_View_Detach(TARGET target, bool all);
void Hotkey_View_Clear(void);

#endif
