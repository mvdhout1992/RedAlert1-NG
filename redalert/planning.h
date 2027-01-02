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

#ifndef PLANNING_H
#define PLANNING_H

#ifndef REMASTER_BUILD

#include "defines.h"
#include "planroute.h"
#include <vector>

class HouseClass;
class TechnoClass;
class Pipe;
class Straw;

/*
** Waypoint mode of the hotkeys: routes of orders that are carried out when Z is released.
*/
bool Plan_Is_Active(void);
void Plan_Press(void);
bool Plan_Release(void);
void Plan_Refuse(void);
void Plan_Player_Order(TechnoClass* unit, MissionType mission, TARGET target, TARGET destination);
void Plan_Detach(TARGET target, bool all);
void Plan_Clear(void);
void Plan_AI(void);

/*
** Events, which run on every computer.
*/
void Plan_Order_Event(HouseClass* sender, TARGET unit, int mission, TARGET target, TARGET destination);
void Plan_Connect_Event(HouseClass* sender, TARGET unit, TARGET key);
void Plan_Delete_Event(HouseClass* sender, TARGET key);
void Plan_Commit_Event(HouseClass* sender);
void Plan_External_Event(TARGET unit);
void Plan_Note_Event_Sent(void);

/*
** The routes as they are, for drawing, the sync log and the checksum.
*/
std::vector<PlanRoute> const& Plan_Routes(void);
int Plan_Route_Count(void);
PlanRoute const* Plan_Route_Of(TARGET unit);

void Plan_Save(Pipe& pipe);
void Plan_Load(Straw& straw, bool snapshot = false);

#endif

#endif
