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

#include "planroute.h"
#include <stddef.h>

PlanRoute::PlanRoute()
    : Unit(0)
    , House(0)
    , OrderCount(0)
    , Committed(0)
    , LoopStart(-1)
    , IsRunning(false)
{
    for (int index = 0; index < PLAN_MAX_ORDERS; index++) {
        Orders[index].Mission = PLAN_MISSION_NONE;
        Orders[index].Target = 0;
        Orders[index].Destination = 0;
    }
}

int Plan_Normalize_Mission(int mission)
{
    if (mission == PLAN_MISSION_QMOVE) {
        return PLAN_MISSION_MOVE;
    }
    return mission;
}

bool Plan_Mission_Allowed(int mission)
{
    switch (mission) {
    case PLAN_MISSION_ATTACK:
    case PLAN_MISSION_MOVE:
    case PLAN_MISSION_GUARD_AREA:
    case PLAN_MISSION_ENTER:
    case PLAN_MISSION_CAPTURE:
    case PLAN_MISSION_SABOTAGE:
    case PLAN_MISSION_HARVEST:
        return true;

    default:
        return false;
    }
}

/*
** The key of an order is its node. The target is used if there is one, otherwise the
** destination.
*/
int Plan_Order_Key(PlanOrder const& order)
{
    return Plan_Target_Is_Valid(order.Target) ? order.Target : order.Destination;
}

bool Plan_Order_Is_Terminal(PlanOrder const& order)
{
    switch (order.Mission) {
    case PLAN_MISSION_GUARD_AREA:
    case PLAN_MISSION_ENTER:
    case PLAN_MISSION_CAPTURE:
    case PLAN_MISSION_SABOTAGE:
    case PLAN_MISSION_HARVEST:
        return true;

    case PLAN_MISSION_ATTACK:
        return Plan_Target_Is_Cell(order.Target);

    default:
        return false;
    }
}

PlanRoute* Plan_Find_Route(std::vector<PlanRoute>& routes, int unit)
{
    for (size_t index = 0; index < routes.size(); index++) {
        if (routes[index].Unit == unit) {
            return &routes[index];
        }
    }
    return NULL;
}

PlanRoute const* Plan_Find_Route(std::vector<PlanRoute> const& routes, int unit)
{
    for (size_t index = 0; index < routes.size(); index++) {
        if (routes[index].Unit == unit) {
            return &routes[index];
        }
    }
    return NULL;
}

int Plan_Route_Count(std::vector<PlanRoute> const& routes, int house)
{
    int count = 0;
    for (size_t index = 0; index < routes.size(); index++) {
        if (routes[index].House == house) {
            count++;
        }
    }
    return count;
}

int Plan_Route_Find_Key(PlanRoute const& route, int key)
{
    for (int index = 0; index < route.OrderCount; index++) {
        if (Plan_Order_Key(route.Orders[index]) == key) {
            return index;
        }
    }
    return -1;
}

bool Plan_Route_Can_Add(PlanRoute const& route)
{
    if (route.OrderCount >= PLAN_MAX_ORDERS || route.LoopStart >= 0) {
        return false;
    }
    if (route.OrderCount > 0 && Plan_Order_Is_Terminal(route.Orders[route.OrderCount - 1])) {
        return false;
    }
    return true;
}

bool Plan_Route_Add_Order(PlanRoute& route, PlanOrder const& order)
{
    if (!Plan_Route_Can_Add(route)) {
        return false;
    }
    if (Plan_Order_Key(order) == 0) {
        return false;
    }
    if (route.OrderCount > 0) {
        PlanOrder const& last = route.Orders[route.OrderCount - 1];
        if (Plan_Order_Key(last) == Plan_Order_Key(order)) {
            return false;
        }
    }
    route.Orders[route.OrderCount] = order;
    route.OrderCount++;
    return true;
}

bool Plan_Add_Order(std::vector<PlanRoute>& routes, int unit, int house, PlanOrder order, int max_routes)
{
    order.Mission = Plan_Normalize_Mission(order.Mission);
    if (!Plan_Mission_Allowed(order.Mission)) {
        return false;
    }

    PlanRoute* route = Plan_Find_Route(routes, unit);
    if (route != NULL) {
        return Plan_Route_Add_Order(*route, order);
    }

    if (Plan_Route_Count(routes, house) >= max_routes) {
        return false;
    }
    PlanRoute created;
    created.Unit = unit;
    created.House = house;
    if (!Plan_Route_Add_Order(created, order)) {
        return false;
    }
    routes.push_back(created);
    return true;
}

bool Plan_Connect_Node(std::vector<PlanRoute>& routes, int unit, int house, int key, int max_routes)
{
    int ownIndex = -1;
    for (size_t index = 0; index < routes.size(); index++) {
        if (routes[index].Unit == unit) {
            ownIndex = (int)index;
            break;
        }
    }

    /*
    ** Connecting to a node of the unit's own route makes a loop.
    */
    if (ownIndex >= 0) {
        PlanRoute& own = routes[ownIndex];
        int const keyIndex = Plan_Route_Find_Key(own, key);
        if (keyIndex >= 0) {
            int const last = own.OrderCount - 1;
            if (keyIndex != last && own.LoopStart < 0 && !Plan_Order_Is_Terminal(own.Orders[last])) {
                own.LoopStart = keyIndex;
                return true;
            }
            return false;
        }
    }

    /*
    ** Otherwise the orders follow the first route of the same house that has the node.
    */
    int sourceIndex = -1;
    int sourceKey = -1;
    for (size_t index = 0; index < routes.size(); index++) {
        if (routes[index].House != house) {
            continue;
        }
        int const keyIndex = Plan_Route_Find_Key(routes[index], key);
        if (keyIndex >= 0) {
            sourceIndex = (int)index;
            sourceKey = keyIndex;
            break;
        }
    }
    if (sourceIndex < 0) {
        return false;
    }

    bool const exists = (ownIndex >= 0);
    if (exists) {
        if (!Plan_Route_Can_Add(routes[ownIndex])) {
            return false;
        }
    } else {
        if (Plan_Route_Count(routes, house) >= max_routes) {
            return false;
        }
    }

    /*
    ** Copy the source so that the vector can be changed below.
    */
    PlanRoute const source = routes[sourceIndex];
    PlanOrder addList[PLAN_MAX_ORDERS];
    int addCount = 0;
    int loopOffset = -1;

    if (source.LoopStart < 0) {
        for (int index = sourceKey; index < source.OrderCount; index++) {
            addList[addCount++] = source.Orders[index];
        }
    } else if (sourceKey >= source.LoopStart) {
        for (int index = sourceKey; index < source.OrderCount; index++) {
            addList[addCount++] = source.Orders[index];
        }
        for (int index = source.LoopStart; index < sourceKey; index++) {
            addList[addCount++] = source.Orders[index];
        }
        loopOffset = 0;
    } else {
        for (int index = sourceKey; index < source.OrderCount; index++) {
            addList[addCount++] = source.Orders[index];
        }
        loopOffset = source.LoopStart - sourceKey;
    }

    int destIndex = ownIndex;
    if (!exists) {
        PlanRoute created;
        created.Unit = unit;
        created.House = house;
        routes.push_back(created);
        destIndex = (int)routes.size() - 1;
    }
    PlanRoute& dest = routes[destIndex];
    int const destStart = dest.OrderCount;

    bool cut = false;
    for (int index = 0; index < addCount; index++) {
        if (!Plan_Route_Add_Order(dest, addList[index])) {
            cut = true;
            break;
        }
    }
    if (!cut && source.LoopStart >= 0) {
        dest.LoopStart = destStart + loopOffset;
    }
    return dest.OrderCount > destStart;
}

void Plan_Commit_Orders(std::vector<PlanRoute>& routes, int house)
{
    for (size_t index = 0; index < routes.size(); index++) {
        if (routes[index].House == house) {
            routes[index].Committed = routes[index].OrderCount;
        }
    }
}

PlanDeleteResult Plan_Route_Delete_Key(PlanRoute& route, int key)
{
    PlanDeleteResult result;
    result.Removed = false;
    result.RunningRemoved = false;
    result.HasNext = false;
    result.Emptied = false;

    int const count = route.OrderCount;
    if (count <= 0) {
        result.Emptied = true;
        return result;
    }

    PlanOrder kept[PLAN_MAX_ORDERS];
    bool removed[PLAN_MAX_ORDERS];
    int keptCount = 0;
    int removedCommitted = 0;

    for (int index = 0; index < count; index++) {
        bool const isRemoved = (Plan_Order_Key(route.Orders[index]) == key);
        removed[index] = isRemoved;
        if (isRemoved) {
            result.Removed = true;
            if (index < route.Committed) {
                removedCommitted++;
            }
        } else {
            kept[keptCount++] = route.Orders[index];
        }
    }
    if (!result.Removed) {
        return result;
    }

    result.RunningRemoved = route.IsRunning && removed[0];

    int committed = route.Committed - removedCommitted;
    if (committed < 0) {
        committed = 0;
    }

    /*
    ** A loop is the part from LoopStart to the end. When the order at LoopStart goes, the
    ** next one in the loop takes its place. Fewer than two orders left is no loop.
    */
    int loopStart = -1;
    if (route.LoopStart >= 0) {
        int survivingLoop = 0;
        int firstIndex = -1;
        int survivorIndex = 0;
        for (int index = 0; index < count; index++) {
            if (!removed[index]) {
                if (index >= route.LoopStart) {
                    if (survivingLoop == 0) {
                        firstIndex = survivorIndex;
                    }
                    survivingLoop++;
                }
                survivorIndex++;
            }
        }
        if (survivingLoop >= 2) {
            loopStart = firstIndex;
        }
    }

    route.OrderCount = keptCount;
    for (int index = 0; index < keptCount; index++) {
        route.Orders[index] = kept[index];
    }
    route.Committed = committed;
    route.LoopStart = loopStart;
    result.Emptied = (keptCount == 0);
    if (result.RunningRemoved) {
        route.IsRunning = false;
    }
    result.HasNext = result.RunningRemoved && route.OrderCount > 0 && route.Committed > 0;
    return result;
}

void Plan_Route_Advance_First(PlanRoute& route)
{
    if (route.OrderCount <= 0) {
        return;
    }
    if (route.LoopStart == 0) {
        PlanOrder const first = route.Orders[0];
        for (int index = 0; index < route.OrderCount - 1; index++) {
            route.Orders[index] = route.Orders[index + 1];
        }
        route.Orders[route.OrderCount - 1] = first;
        return;
    }
    for (int index = 0; index < route.OrderCount - 1; index++) {
        route.Orders[index] = route.Orders[index + 1];
    }
    route.OrderCount--;
    if (route.Committed > 0) {
        route.Committed--;
    }
    if (route.LoopStart > 0) {
        route.LoopStart--;
    }
}