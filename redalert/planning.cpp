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
#include "planning.h"
#include "planview.h"
#include "hotkeys.h"
#include "options.h"
#include "common/pipe.h"
#include "common/straw.h"
#include <stdint.h>

#ifndef REMASTER_BUILD

static std::vector<PlanRoute> Routes;

static bool PlanDown = false;
static bool PlanUsed = false;
static bool PlanFromRoute = false;
static bool PlanRefused = false;
static int PlanRefuseFrame = -1;

/*
** Compile time check that the numbers in planroute.h match the game's missions and targets.
*/
static_assert(PLAN_MISSION_ATTACK == (int)MISSION_ATTACK, "mission number");
static_assert(PLAN_MISSION_MOVE == (int)MISSION_MOVE, "mission number");
static_assert(PLAN_MISSION_QMOVE == (int)MISSION_QMOVE, "mission number");
static_assert(PLAN_MISSION_ENTER == (int)MISSION_ENTER, "mission number");
static_assert(PLAN_MISSION_CAPTURE == (int)MISSION_CAPTURE, "mission number");
static_assert(PLAN_MISSION_HARVEST == (int)MISSION_HARVEST, "mission number");
static_assert(PLAN_MISSION_GUARD_AREA == (int)MISSION_GUARD_AREA, "mission number");
static_assert(PLAN_MISSION_SABOTAGE == (int)MISSION_SABOTAGE, "mission number");
static_assert(PLAN_TARGET_CELL_KIND == (int)RTTI_CELL, "target kind");

/*
** Holding Z is the waypoint mode. Ending the hold commits the orders that were sent during it.
*/
static void End_Hold(void)
{
    if (!PlanDown) {
        return;
    }
    PlanDown = false;
    bool const used = PlanUsed;
    PlanUsed = false;
    if (used) {
        OutList.Add(EventClass(EventClass::PLAN_COMMIT));
    }
}

void Plan_Press(void)
{
    if (Plan_Is_Active()) {
        return;
    }
    PlanDown = true;
    PlanUsed = false;
    Hotkey_Message("Waypoint mode");
}

bool Plan_Release(void)
{
    if (!PlanDown) {
        return false;
    }
    End_Hold();
    return true;
}

bool Plan_Is_Active(void)
{
    if (!PlanDown) {
        return false;
    }
    KeyNumType const binding = OptionsClass::HotkeyKeys[HOTKEY_PLAN];
    if (binding == KN_NONE || (binding & 0xFF) == 0) {
        End_Hold();
        return false;
    }
    /*
    ** A dialog or a lost focus can swallow the release, so the key has to be held down as
    ** well. The modifiers do not matter.
    */
    if (!Keyboard->Down((unsigned short)(binding & 0xFF))) {
        End_Hold();
        return false;
    }
    return true;
}

void Plan_Note_Event_Sent(void)
{
    if (PlanDown) {
        PlanUsed = true;
    }
}

void Plan_Refuse(void)
{
    /*
    ** Several units are told the same order by one click, but the message is shown only once.
    */
    if (PlanRefused && PlanRefuseFrame == Frame) {
        return;
    }
    PlanRefused = true;
    PlanRefuseFrame = Frame;
    if (PlayerPtr != NULL) {
        Hotkey_Message("This can't be part of a route");
    }
}

void Plan_Clear(void)
{
    Routes.clear();
    PlanDown = false;
    PlanUsed = false;
    PlanRefused = false;
    PlanRefuseFrame = -1;
    Plan_View_Clear();
}

std::vector<PlanRoute> const& Plan_Routes(void)
{
    return Routes;
}

int Plan_Route_Count(void)
{
    return (int)Routes.size();
}

PlanRoute const* Plan_Route_Of(TARGET unit)
{
    return Plan_Find_Route(Routes, unit);
}

static int Find_Route_Index(TARGET unit)
{
    for (size_t index = 0; index < Routes.size(); index++) {
        if (Routes[index].Unit == unit) {
            return (int)index;
        }
    }
    return -1;
}

static bool Is_Cell_In_Map(CELL cell)
{
    return cell >= 0 && cell < MAP_CELL_TOTAL && Map.In_Radar(cell);
}

/*
** A target is legal when it is a cell inside the map or an object that exists. For orders
** that come in, the object also has to be alive.
*/
static bool Is_Target_Value_Valid(TARGET target, bool must_be_alive)
{
    if (target == TARGET_NONE) {
        return true;
    }
    if (Is_Target_Cell(target)) {
        return Is_Cell_In_Map(As_Cell(target));
    }
    if (!Is_Target_Object(target)) {
        return false;
    }
    ObjectClass* object = As_Object(target, false);
    if (object == NULL) {
        return false;
    }
    if (must_be_alive && (!object->IsActive || object->Strength <= 0 || object->IsInLimbo)) {
        return false;
    }
    return true;
}

static bool Is_Event_Unit(TARGET unitTarget, HouseClass* sender)
{
    if (sender == NULL) {
        return false;
    }
    TechnoClass* tech = As_Techno(unitTarget);
    if (tech == NULL || !tech->IsActive || tech->Strength <= 0 || tech->IsInLimbo) {
        return false;
    }
    RTTIType const rtti = tech->What_Am_I();
    if (rtti != RTTI_UNIT && rtti != RTTI_INFANTRY && rtti != RTTI_VESSEL) {
        return false;
    }
    return (HouseClass*)tech->House == sender;
}

/*
** A MEGAMISSION from a route has the house index of the route in its ID, so that it reaches
** the sender's house on every computer. The static flag tells the event that it must not
** remove the route it belongs to.
*/
static void Give_Order(PlanRoute const& route, PlanOrder const& order)
{
    /*
    ** Fill the event by hand so that no PlayerPtr is used on the computers where it runs.
    */
    EventClass event;
    event.Type = EventClass::MEGAMISSION;
    event.ID = (unsigned)route.House;
    event.Frame = ::Frame;
    event.Data.MegaMission.Whom = TargetClass((TARGET)route.Unit);
    event.Data.MegaMission.Mission = (MissionType)order.Mission;
    event.Data.MegaMission.Target = TargetClass((TARGET)order.Target);
    event.Data.MegaMission.Destination = TargetClass((TARGET)order.Destination);
    /*
    ** A harvester must go to the field of this order, not back to its previous one.
    */
    TechnoClass* unit = As_Techno((TARGET)route.Unit);
    if (order.Mission == PLAN_MISSION_HARVEST && unit != NULL) {
        unit->ArchiveTarget = TARGET_NONE;
    }

    bool const old = PlanFromRoute;
    PlanFromRoute = true;
    event.Execute();
    PlanFromRoute = old;
}

static void Send_Stop(TARGET unitTarget, int house)
{
    EventClass event;
    event.Type = EventClass::IDLE;
    event.ID = (unsigned)house;
    event.Frame = ::Frame;
    event.Data.Target.Whom = TargetClass(unitTarget);
    bool const old = PlanFromRoute;
    PlanFromRoute = true;
    event.Execute();
    PlanFromRoute = old;
}

void Plan_Order_Event(HouseClass* sender, TARGET unitTarget, int mission, TARGET target, TARGET destination)
{
    if (!Is_Event_Unit(unitTarget, sender)) {
        return;
    }
    mission = Plan_Normalize_Mission(mission);
    if (!Plan_Mission_Allowed(mission)) {
        return;
    }
    if (!Is_Target_Value_Valid(target, true) || !Is_Target_Value_Valid(destination, true)) {
        return;
    }
    PlanOrder order;
    order.Mission = mission;
    order.Target = target;
    order.Destination = destination;
    if (Plan_Order_Key(order) == TARGET_NONE) {
        return;
    }
    Plan_Add_Order(Routes, unitTarget, sender->ID, order, PLAN_MAX_ROUTES_PER_HOUSE);
}

void Plan_Connect_Event(HouseClass* sender, TARGET unitTarget, TARGET key)
{
    if (!Is_Event_Unit(unitTarget, sender)) {
        return;
    }
    if (key == TARGET_NONE || !Is_Target_Value_Valid(key, true)) {
        return;
    }
    Plan_Connect_Node(Routes, unitTarget, sender->ID, key, PLAN_MAX_ROUTES_PER_HOUSE);
}

void Plan_Commit_Event(HouseClass* sender)
{
    if (sender == NULL) {
        return;
    }
    Plan_Commit_Orders(Routes, sender->ID);
}

/*
** Deletes the orders with key from the route of one unit. A running order that is removed is
** followed by the next order in the next Plan_AI, or the unit stops. No order is given from
** here, because objects are also detached while a scenario is being cleared.
*/
static void Delete_Order_From_Route(TARGET unitTarget, int house, int key, bool stop)
{
    int const index = Find_Route_Index(unitTarget);
    if (index < 0) {
        return;
    }
    if (house >= 0 && Routes[index].House != house) {
        return;
    }
    int const routeHouse = Routes[index].House;
    PlanDeleteResult const result = Plan_Route_Delete_Key(Routes[index], key);
    if (!result.Removed) {
        return;
    }
    if (result.Emptied) {
        Routes.erase(Routes.begin() + index);
        if (result.RunningRemoved && result.HasNext == false && stop) {
            Send_Stop(unitTarget, routeHouse);
        }
        return;
    }
    if (result.RunningRemoved) {
        if (!result.HasNext && stop) {
            Send_Stop(unitTarget, routeHouse);
        }
    }
}

void Plan_Delete_Event(HouseClass* sender, TARGET key)
{
    if (sender == NULL) {
        return;
    }
    if (key == TARGET_NONE || !Is_Target_Value_Valid(key, true)) {
        return;
    }
    std::vector<TARGET> units;
    for (size_t index = 0; index < Routes.size(); index++) {
        if (Routes[index].House == sender->ID) {
            units.push_back(Routes[index].Unit);
        }
    }
    for (size_t index = 0; index < units.size(); index++) {
        Delete_Order_From_Route(units[index], sender->ID, key, true);
    }
}

void Plan_Detach(TARGET target, bool all)
{
    if (!all) {
        return;
    }

    /*
    ** The route of the unit itself goes, and every order that targets it.
    */
    for (;;) {
        int const index = Find_Route_Index(target);
        if (index < 0) {
            break;
        }
        Routes.erase(Routes.begin() + index);
    }
    std::vector<TARGET> units;
    for (size_t index = 0; index < Routes.size(); index++) {
        units.push_back(Routes[index].Unit);
    }
    for (size_t index = 0; index < units.size(); index++) {
        Delete_Order_From_Route(units[index], -1, target, false);
    }
}

void Plan_External_Event(TARGET unitTarget)
{
    if (PlanFromRoute || unitTarget == TARGET_NONE) {
        return;
    }
    int const index = Find_Route_Index(unitTarget);
    if (index >= 0) {
        Routes.erase(Routes.begin() + index);
    }
}

void Plan_Player_Order(TechnoClass* unit, MissionType mission, TARGET target, TARGET destination)
{
    HouseClass* house = (unit != NULL) ? (HouseClass*)unit->House : NULL;
    if (unit == NULL || !unit->IsActive || house == NULL) {
        Plan_Refuse();
        return;
    }
    RTTIType const rtti = unit->What_Am_I();
    if (rtti != RTTI_UNIT && rtti != RTTI_INFANTRY && rtti != RTTI_VESSEL) {
        Plan_Refuse();
        return;
    }
    int const missionValue = Plan_Normalize_Mission((int)mission);
    if (!Plan_Mission_Allowed(missionValue)) {
        Plan_Refuse();
        return;
    }
    if (!Is_Target_Value_Valid(target, true) || !Is_Target_Value_Valid(destination, true)) {
        Plan_Refuse();
        return;
    }
    PlanOrder order;
    order.Mission = missionValue;
    order.Target = target;
    order.Destination = destination;
    if (Plan_Order_Key(order) == TARGET_NONE) {
        Plan_Refuse();
        return;
    }

    EventClass event;
    event.Type = EventClass::PLAN_ORDER;
    event.ID = (unsigned)house->ID;
    event.Frame = ::Frame;
    event.Data.MegaMission.Whom = TargetClass(unit->As_Target());
    event.Data.MegaMission.Mission = (MissionType)missionValue;
    event.Data.MegaMission.Target = TargetClass(target);
    event.Data.MegaMission.Destination = TargetClass(destination);
    if (OutList.Add(event)) {
        Plan_Note_Event_Sent();
    }
}

static bool Unit_Alive_For_Route(TechnoClass* unit, int house)
{
    if (unit == NULL || !unit->IsActive || unit->Strength <= 0 || unit->IsInLimbo) {
        return false;
    }
    RTTIType const rtti = unit->What_Am_I();
    if (rtti != RTTI_UNIT && rtti != RTTI_INFANTRY && rtti != RTTI_VESSEL) {
        return false;
    }
    HouseClass* unitHouse = (HouseClass*)unit->House;
    return unitHouse != NULL && unitHouse->ID == house;
}

static bool Order_Object_Gone(PlanOrder const& order)
{
    TARGET objectTarget = TARGET_NONE;
    switch (order.Mission) {
    case PLAN_MISSION_ATTACK:
        objectTarget = order.Target;
        break;

    case PLAN_MISSION_ENTER:
    case PLAN_MISSION_CAPTURE:
    case PLAN_MISSION_SABOTAGE:
        objectTarget = order.Destination;
        break;

    default:
        return false;
    }
    if (!Is_Target_Object(objectTarget)) {
        return false;
    }
    ObjectClass* object = As_Object(objectTarget, false);
    if (object == NULL) {
        return true;
    }
    return !object->IsActive || object->Strength <= 0 || object->IsInLimbo;
}

static bool Route_Finished(TechnoClass* unit, PlanRoute const& route)
{
    if (route.Orders[0].Mission == PLAN_MISSION_HARVEST) {
        return true;
    }
    FootClass* foot = (FootClass*)unit;
    if (unit->MissionQueue != MISSION_NONE) {
        return false;
    }
    if (Target_Legal(foot->NavCom)) {
        return false;
    }
    if (foot->IsDriving) {
        return false;
    }
    MissionType const mission = unit->Mission;
    return mission == MISSION_GUARD || mission == MISSION_GUARD_AREA || mission == MISSION_HARVEST;
}

static void Process_Route(TARGET unitTarget)
{
    /*
    ** At most one order is given per unit per frame, so that a loop cannot hang the game.
    ** Skipping orders whose target has gone does not give an order.
    */
    for (int guard = 0; guard <= PLAN_MAX_ORDERS; guard++) {
        int const index = Find_Route_Index(unitTarget);
        if (index < 0) {
            return;
        }
        PlanRoute route = Routes[index];
        TechnoClass* unit = As_Techno(unitTarget);
        if (unit == NULL || !Unit_Alive_For_Route(unit, route.House) || route.OrderCount <= 0) {
            Routes.erase(Routes.begin() + index);
            return;
        }
        if (route.IsRunning) {
            bool const finished = Route_Finished(unit, route);
            if (!finished) {
                return;
            }
            Plan_Route_Advance_First(route);
            route.IsRunning = false;
            if (route.OrderCount <= 0) {
                Routes.erase(Routes.begin() + index);
                return;
            }
            Routes[index] = route;
            continue;
        }

        if (route.Committed <= 0) {
            return;
        }
        if (Order_Object_Gone(route.Orders[0])) {
            Plan_Route_Advance_First(route);
            if (route.OrderCount <= 0) {
                Routes.erase(Routes.begin() + index);
                return;
            }
            Routes[index] = route;
            continue;
        }

        /*
        ** The order is not seen as finished in the same frame in which it is given. It is
        ** marked running before it is executed, so that a detach during the execution sees it.
        */
        route.IsRunning = true;
        Routes[index] = route;
        Give_Order(route, route.Orders[0]);
        return;
    }
}

void Plan_AI(void)
{
    /*
    ** Giving an order can detach units and change the list, so the routes are looked up again
    ** by their unit. No new routes are made during this pass.
    */
    std::vector<TARGET> units;
    units.reserve(Routes.size());
    for (size_t index = 0; index < Routes.size(); index++) {
        units.push_back(Routes[index].Unit);
    }
    for (size_t index = 0; index < units.size(); index++) {
        Process_Route(units[index]);
    }
}

/*
** Saving. The block has a magic number, its size and a version, like the beacon block. All
** values are 32 bits.
*/
static uint32_t const PLAN_SAVE_MAGIC = 0x314E4C50u;
static uint32_t const PLAN_SAVE_VERSION = 1;
static uint32_t const PLAN_SAVE_MAX_SIZE = 2 * 1024 * 1024;
static uint32_t const PLAN_SAVE_MAX_ROUTES = (uint32_t)(PLAN_MAX_ROUTES_PER_HOUSE * HOUSE_COUNT);

static void Plan_Discard_Bytes(Straw& straw, uint32_t size)
{
    char buffer[128];
    while (size > 0) {
        uint32_t const chunk = (size < (uint32_t)sizeof(buffer)) ? size : (uint32_t)sizeof(buffer);
        int const got = straw.Get(buffer, (int)chunk);
        if (got <= 0) {
            break;
        }
        size -= (uint32_t)got;
        if ((uint32_t)got < chunk) {
            break;
        }
    }
}

void Plan_Save(Pipe& pipe)
{
    uint32_t orderCount = 0;
    for (size_t index = 0; index < Routes.size(); index++) {
        orderCount += (uint32_t)Routes[index].OrderCount;
    }
    uint32_t const size = 8 + (uint32_t)Routes.size() * 24 + orderCount * 12;

    pipe.Put(PLAN_SAVE_MAGIC);
    pipe.Put(size);
    pipe.Put(PLAN_SAVE_VERSION);
    pipe.Put((uint32_t)Routes.size());
    for (size_t index = 0; index < Routes.size(); index++) {
        PlanRoute const& route = Routes[index];
        pipe.Put((uint32_t)route.Unit);
        pipe.Put((uint32_t)route.House);
        pipe.Put((uint32_t)route.OrderCount);
        pipe.Put((uint32_t)route.Committed);
        pipe.Put((uint32_t)route.LoopStart);
        pipe.Put((uint32_t)(route.IsRunning ? 1 : 0));
        for (int order = 0; order < route.OrderCount; order++) {
            PlanOrder const& item = route.Orders[order];
            pipe.Put((uint32_t)item.Mission);
            pipe.Put((uint32_t)item.Target);
            pipe.Put((uint32_t)item.Destination);
        }
    }
}

void Plan_Load(Straw& straw, bool snapshot)
{
    /*
    ** A snapshot only replaces the routes, not what the player is doing with them.
    */
    if (snapshot) {
        Routes.clear();
    } else {
        Plan_Clear();
    }

    uint32_t magic = 0;
    if (!straw.Get(magic) || magic != PLAN_SAVE_MAGIC) {
        return;
    }
    uint32_t size = 0;
    if (!straw.Get(size) || size < 8 || size > PLAN_SAVE_MAX_SIZE) {
        return;
    }

    uint32_t version = 0;
    if (!straw.Get(version)) {
        return;
    }
    if (version != PLAN_SAVE_VERSION) {
        Plan_Discard_Bytes(straw, size - 4);
        return;
    }

    uint32_t count = 0;
    if (!straw.Get(count)) {
        return;
    }
    if (count > PLAN_SAVE_MAX_ROUTES || size < 8 + count * 24) {
        Plan_Discard_Bytes(straw, size - 8);
        return;
    }

    uint32_t consumed = 8;
    for (uint32_t routeNumber = 0; routeNumber < count; routeNumber++) {
        uint32_t unitValue = 0;
        uint32_t houseValue = 0;
        uint32_t orderCountValue = 0;
        uint32_t committedValue = 0;
        uint32_t loopValue = 0;
        uint32_t runningValue = 0;
        if (!straw.Get(unitValue) || !straw.Get(houseValue) || !straw.Get(orderCountValue) || !straw.Get(committedValue)
            || !straw.Get(loopValue) || !straw.Get(runningValue)) {
            return;
        }
        consumed += 24;
        if (orderCountValue > (uint32_t)PLAN_MAX_ORDERS || consumed + orderCountValue * 12 > size) {
            if (size > consumed) {
                Plan_Discard_Bytes(straw, size - consumed);
            }
            return;
        }

        PlanOrder orders[PLAN_MAX_ORDERS];
        bool ordersOk = true;
        for (uint32_t index = 0; index < orderCountValue; index++) {
            uint32_t missionValue = 0;
            uint32_t targetValue = 0;
            uint32_t destinationValue = 0;
            if (!straw.Get(missionValue) || !straw.Get(targetValue) || !straw.Get(destinationValue)) {
                return;
            }
            consumed += 12;
            int const mission = (int)(int32_t)missionValue;
            int const target = (int)(int32_t)targetValue;
            int const destination = (int)(int32_t)destinationValue;
            orders[index].Mission = mission;
            orders[index].Target = target;
            orders[index].Destination = destination;
            if (!Plan_Mission_Allowed(mission)) {
                ordersOk = false;
            }
            if (!Is_Target_Value_Valid((TARGET)target, false) || !Is_Target_Value_Valid((TARGET)destination, false)) {
                ordersOk = false;
            }
            if (Plan_Order_Key(orders[index]) == TARGET_NONE) {
                ordersOk = false;
            }
        }

        bool ok = ordersOk && orderCountValue > 0 && committedValue <= orderCountValue && runningValue <= 1;
        int loopStart = -1;
        if (loopValue == 0xFFFFFFFFu) {
            loopStart = -1;
        } else if (loopValue < orderCountValue) {
            loopStart = (int)loopValue;
        } else {
            ok = false;
        }

        TARGET const unit = (TARGET)(int32_t)unitValue;
        if (!Is_Target_Value_Valid(unit, false)
            || (!Is_Target_Unit(unit) && !Is_Target_Infantry(unit) && !Is_Target_Vessel(unit))) {
            ok = false;
        }
        if (!ok || Plan_Find_Route(Routes, unit) != NULL) {
            continue;
        }
        if (houseValue > 0x7FFFFFFFu || Houses.Raw_Ptr((int)houseValue) == NULL) {
            continue;
        }
        int const house = (int)houseValue;
        if (Plan_Route_Count(Routes, house) >= PLAN_MAX_ROUTES_PER_HOUSE) {
            continue;
        }

        PlanRoute route;
        route.Unit = unit;
        route.House = house;
        route.OrderCount = (int)orderCountValue;
        route.Committed = (int)committedValue;
        route.LoopStart = loopStart;
        route.IsRunning = (runningValue != 0);
        for (int index = 0; index < route.OrderCount; index++) {
            route.Orders[index] = orders[index];
        }
        Routes.push_back(route);
    }

    if (size > consumed) {
        Plan_Discard_Bytes(straw, size - consumed);
    }
}

#endif
