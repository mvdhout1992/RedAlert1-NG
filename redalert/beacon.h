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

#ifndef BEACON_H
#define BEACON_H

#ifndef REMASTER_BUILD

#include "defines.h"

class HouseClass;
class Pipe;
class Straw;

/*
** Beacons of the players in a network game. They are only shown and saved, and are not part of
** the game rules.
*/
bool Beacon_Is_Visible(HousesType house);
void Beacon_Clear(void);
void Beacon_Toggle_Placement(void);
bool Beacon_Is_Placing(void);
void Beacon_Cancel_Placement(void);
void Beacon_Place_At(CELL cell);
bool Beacon_Delete_Key(void);
void Beacon_Place_Event(HouseClass* house, CELL cell);
void Beacon_Delete_Event(HouseClass* house, CELL cell);
bool Beacon_Select(CELL cell);
void Beacon_Deselect(void);
void Beacon_Draw(void);
void Beacon_Flag_AI(void);
bool Beacon_Radar_Color(CELL cell, unsigned char& color);
void Beacon_Save(Pipe& pipe);
bool Beacon_Load(Straw& straw, bool snapshot = false);

#endif

#endif
