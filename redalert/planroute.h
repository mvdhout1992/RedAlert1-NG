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

#ifndef PLANROUTE_H
#define PLANROUTE_H

#include <vector>

/*
** The plans of the units in waypoint mode. This file has no game dependencies, so that the
** route lists can be tested on their own. Targets and missions are plain integers.
*/
int const PLAN_MAX_ORDERS = 16;
int const PLAN_MAX_ROUTES_PER_HOUSE = 128;

/*
** Mission numbers, the same as MissionType.
*/
enum PlanMission
{
    PLAN_MISSION_NONE = -1,
    PLAN_MISSION_ATTACK = 1,
    PLAN_MISSION_MOVE = 2,
    PLAN_MISSION_QMOVE = 3,
    PLAN_MISSION_ENTER = 7,
    PLAN_MISSION_CAPTURE = 8,
    PLAN_MISSION_HARVEST = 9,
    PLAN_MISSION_GUARD_AREA = 10,
    PLAN_MISSION_SABOTAGE = 16
};

/*
** A target is a TARGET value: the top byte is the kind, the low 24 bits the value. Cell
** targets have the kind of RTTI_CELL.
*/
int const PLAN_TARGET_CELL_KIND = 9;

inline int Plan_Target_Kind(int target)
{
    return ((unsigned int)target >> 24) & 0xFF;
}

inline bool Plan_Target_Is_Valid(int target)
{
    return target != 0;
}

inline bool Plan_Target_Is_Cell(int target)
{
    return Plan_Target_Kind(target) == PLAN_TARGET_CELL_KIND;
}

inline int Plan_Cell_Target(int value)
{
    return (PLAN_TARGET_CELL_KIND << 24) | (value & 0xFFFFFF);
}

struct PlanOrder
{
    int Mission;
    int Target;
    int Destination;
};

struct PlanRoute
{
    int Unit;
    int House;
    PlanOrder Orders[PLAN_MAX_ORDERS];
    int OrderCount;
    int Committed;
    int LoopStart;
    bool IsRunning;

    PlanRoute();
};

struct PlanDeleteResult
{
    bool Removed;
    bool RunningRemoved;
    bool HasNext;
    bool Emptied;
};

int Plan_Normalize_Mission(int mission);
bool Plan_Mission_Allowed(int mission);
int Plan_Order_Key(PlanOrder const& order);
bool Plan_Order_Is_Terminal(PlanOrder const& order);

PlanRoute* Plan_Find_Route(std::vector<PlanRoute>& routes, int unit);
PlanRoute const* Plan_Find_Route(std::vector<PlanRoute> const& routes, int unit);
int Plan_Route_Count(std::vector<PlanRoute> const& routes, int house);
int Plan_Route_Find_Key(PlanRoute const& route, int key);

bool Plan_Route_Can_Add(PlanRoute const& route);
bool Plan_Route_Add_Order(PlanRoute& route, PlanOrder const& order);

/*
** Route list operations. max_routes is the limit of routes per house.
*/
bool Plan_Add_Order(std::vector<PlanRoute>& routes, int unit, int house, PlanOrder order, int max_routes);
bool Plan_Connect_Node(std::vector<PlanRoute>& routes, int unit, int house, int key, int max_routes);
void Plan_Commit_Orders(std::vector<PlanRoute>& routes, int house);

/*
** Removes the orders with this key from a route. Committed and LoopStart are kept right, and
** IsRunning is set to false if the running order was removed.
*/
PlanDeleteResult Plan_Route_Delete_Key(PlanRoute& route, int key);

/*
** Removes the first order of a route, or moves it to the end when it is a loop.
*/
void Plan_Route_Advance_First(PlanRoute& route);

#endif
