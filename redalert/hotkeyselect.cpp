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
#include "planning.h"
#include <chrono>
#include <vector>

#ifndef REMASTER_BUILD

static bool CheerUsed = false;
static std::chrono::steady_clock::time_point CheerTime;

/*
** A unit of the player can take part in hotkey selection. Buildings never do.
*/
static bool Is_Player_Unit(ObjectClass const* object)
{
    if (object == NULL || !object->IsActive) {
        return false;
    }
    RTTIType const rtti = object->What_Am_I();
    if (rtti != RTTI_UNIT && rtti != RTTI_VESSEL && rtti != RTTI_INFANTRY && rtti != RTTI_AIRCRAFT) {
        return false;
    }
    if (object->IsInLimbo || object->Strength <= 0 || !object->Class_Of().IsSelectable) {
        return false;
    }
    HouseClass* house = HouseClass::As_Pointer(object->Owner());
    return house != NULL && house->IsPlayerControl;
}

/*
** Collects every unit of the player, in the same way Handle_Team walks the four lists.
*/
static void Collect_Player_Units(DynamicVectorClass<ObjectClass*>& list)
{
    for (int index = 0; index < Units.Count(); index++) {
        UnitClass* object = Units.Ptr(index);
        if (Is_Player_Unit(object)) {
            list.Add(object);
        }
    }
    for (int index = 0; index < Vessels.Count(); index++) {
        VesselClass* object = Vessels.Ptr(index);
        if (Is_Player_Unit(object)) {
            list.Add(object);
        }
    }
    for (int index = 0; index < Infantry.Count(); index++) {
        InfantryClass* object = Infantry.Ptr(index);
        if (Is_Player_Unit(object)) {
            list.Add(object);
        }
    }
    for (int index = 0; index < Aircraft.Count(); index++) {
        AircraftClass* object = Aircraft.Ptr(index);
        if (Is_Player_Unit(object)) {
            list.Add(object);
        }
    }
}

/*
** Is the center of the object inside the tactical view?
*/
static bool Is_On_Screen(ObjectClass const* object)
{
    COORDINATE const coord = object->Center_Coord();
    int const x = Coord_X(coord);
    int const y = Coord_Y(coord);
    int const left = Coord_X(Map.TacticalCoord);
    int const top = Coord_Y(Map.TacticalCoord);
    return x >= left && x <= left + Map.TacLeptonWidth && y >= top && y <= top + Map.TacLeptonHeight;
}

static bool Is_Same_Type(ObjectClass const* first, ObjectClass const* second)
{
    return first->What_Am_I() == second->What_Am_I() && &first->Class_Of() == &second->Class_Of();
}

static bool Matches_Any_Type(ObjectClass const* object, DynamicVectorClass<ObjectClass*> const& types)
{
    for (int index = 0; index < types.Count(); index++) {
        if (Is_Same_Type(object, types[index])) {
            return true;
        }
    }
    return false;
}

/*
** Selection left by another player is not ours to add to.
*/
static void Fix_Other_Selection(void)
{
    if (CurrentObject.Count() > 0) {
        HouseClass* house = HouseClass::As_Pointer(CurrentObject[0]->Owner());
        if (house == NULL || !house->IsPlayerControl) {
            Unselect_All();
        }
    }
}

static void Select_List(DynamicVectorClass<ObjectClass*>& list, bool additive)
{
    Fix_Other_Selection();
    if (!additive) {
        Unselect_All();
    }
    AllowVoice = true;
    for (int index = 0; index < list.Count(); index++) {
        ObjectClass* object = list[index];
        if (object->Is_Selected_By_Player()) {
            continue;
        }
        if (object->Select()) {
            AllowVoice = false;
        }
    }
    AllowVoice = true;
}

static void Selection_Message(int count, bool whole_map)
{
    char text[80];
    snprintf(text,
             sizeof(text),
             "%d unit%s selected on the %s",
             count,
             count == 1 ? "" : "s",
             whole_map ? "map" : "screen");
    Hotkey_Message(text);
}

static bool Is_Combatant(ObjectClass const* object)
{
    if (!Is_Player_Unit(object)) {
        return false;
    }
    TechnoTypeClass const* type = ((TechnoClass const*)object)->Techno_Type_Class();
    bool const has_primary = type->PrimaryWeapon != NULL && type->PrimaryWeapon->Attack > 0;
    bool const has_secondary = type->SecondaryWeapon != NULL && type->SecondaryWeapon->Attack > 0;
    return (has_primary || has_secondary) && object->Can_Player_Move();
}

void Hotkey_Select_Combatants(bool is_shift)
{
    Fix_Other_Selection();

    DynamicVectorClass<ObjectClass*> all;
    Collect_Player_Units(all);

    bool screen_has_unselected = false;
    for (int index = 0; index < all.Count(); index++) {
        ObjectClass* object = all[index];
        if (Is_Combatant(object) && Is_On_Screen(object) && !object->Is_Selected_By_Player()) {
            screen_has_unselected = true;
            break;
        }
    }

    bool selected_are_combatants = true;
    for (int index = 0; index < CurrentObject.Count(); index++) {
        if (!Is_Combatant(CurrentObject[index])) {
            selected_are_combatants = false;
            break;
        }
    }

    /*
    ** When everything on the screen is already selected, a second press widens the selection
    ** to the whole map.
    */
    bool const whole_map = !screen_has_unselected && (is_shift || selected_are_combatants);

    DynamicVectorClass<ObjectClass*> list;
    for (int index = 0; index < all.Count(); index++) {
        ObjectClass* object = all[index];
        if (Is_Combatant(object) && (whole_map || Is_On_Screen(object))) {
            list.Add(object);
        }
    }
    Select_List(list, is_shift);
    Selection_Message(CurrentObject.Count(), whole_map);
}

/*
** Type select mode state. A short press selects the same type when the key is released.
** Holding the key changes what clicks and drags do.
*/
static unsigned const TYPE_SELECT_TAP_TIME = 500;
static bool TypeSelectDown = false;
static bool TypeSelectUsed = false;
static unsigned TypeSelectPressTime = 0;

bool Hotkey_Is_Type_Selecting(void)
{
    if (!TypeSelectDown) {
        return false;
    }
    KeyNumType const binding = OptionsClass::HotkeyKeys[HOTKEY_SELECT_TYPE];
    if (binding == KN_NONE || (binding & 0xFF) == 0) {
        return false;
    }
    /*
    ** A dialog can swallow the release, so the key has to be held down as well.
    */
    return Keyboard->Down((unsigned short)(binding & 0xFF));
}

void Hotkey_Type_Select_Press(unsigned milliseconds)
{
    TypeSelectDown = true;
    TypeSelectUsed = false;
    TypeSelectPressTime = milliseconds;
}

static void Select_Same_Type(void)
{
    Fix_Other_Selection();

    DynamicVectorClass<ObjectClass*> selected;
    for (int index = 0; index < CurrentObject.Count(); index++) {
        ObjectClass* object = CurrentObject[index];
        if (Is_Player_Unit(object)) {
            selected.Add(object);
        }
    }
    if (selected.Count() == 0) {
        return;
    }

    DynamicVectorClass<ObjectClass*> all;
    Collect_Player_Units(all);

    bool screen_has_unselected = false;
    for (int index = 0; index < all.Count(); index++) {
        ObjectClass* object = all[index];
        if (Matches_Any_Type(object, selected) && Is_On_Screen(object) && !object->Is_Selected_By_Player()) {
            screen_has_unselected = true;
            break;
        }
    }
    bool const whole_map = !screen_has_unselected;

    DynamicVectorClass<ObjectClass*> list;
    for (int index = 0; index < all.Count(); index++) {
        ObjectClass* object = all[index];
        if (Matches_Any_Type(object, selected) && (whole_map || Is_On_Screen(object))) {
            list.Add(object);
        }
    }
    Select_List(list, true);
    Selection_Message(CurrentObject.Count(), whole_map);
}

bool Hotkey_Type_Select_Release(unsigned milliseconds)
{
    if (!TypeSelectDown) {
        return false;
    }
    bool const is_tap = !TypeSelectUsed && (unsigned)(milliseconds - TypeSelectPressTime) <= TYPE_SELECT_TAP_TIME;
    TypeSelectDown = false;
    TypeSelectUsed = false;
    if (is_tap) {
        Select_Same_Type();
    }
    return true;
}

/*
** The types are taken from what the drag selected, and not from everything in the band. So harvesters
** and MCVs stay out of a mixed selection, as with a normal drag.
*/
void Hotkey_Type_Select_Band(void)
{
    if (!Hotkey_Is_Type_Selecting()) {
        return;
    }
    TypeSelectUsed = true;

    DynamicVectorClass<ObjectClass*> types;
    for (int index = 0; index < CurrentObject.Count(); index++) {
        if (Is_Player_Unit(CurrentObject[index])) {
            types.Add(CurrentObject[index]);
        }
    }

    DynamicVectorClass<ObjectClass*> all;
    Collect_Player_Units(all);

    DynamicVectorClass<ObjectClass*> list;
    for (int index = 0; index < all.Count(); index++) {
        ObjectClass* object = all[index];
        if (Is_On_Screen(object) && Matches_Any_Type(object, types)) {
            list.Add(object);
        }
    }
    if (list.Count() > 0) {
        Select_List(list, true);
    }
}

void Hotkey_Type_Select_Toggle(ObjectClass* object)
{
    if (!Hotkey_Is_Type_Selecting() || !Is_Player_Unit(object)) {
        return;
    }
    TypeSelectUsed = true;

    DynamicVectorClass<ObjectClass*> all;
    Collect_Player_Units(all);

    if (object->Is_Selected_By_Player()) {
        DynamicVectorClass<ObjectClass*> list;
        for (int index = 0; index < all.Count(); index++) {
            ObjectClass* unit = all[index];
            if (Is_On_Screen(unit) && Is_Same_Type(unit, object) && !unit->Is_Selected_By_Player()) {
                list.Add(unit);
            }
        }
        Select_List(list, true);
    } else {
        for (int index = 0; index < all.Count(); index++) {
            ObjectClass* unit = all[index];
            if (Is_On_Screen(unit) && Is_Same_Type(unit, object) && unit->Is_Selected_By_Player()) {
                unit->Unselect();
            }
        }
        AllowVoice = true;
    }
}

/*
** Does a click on this object select its type now?
*/
bool Hotkey_Is_Type_Select_Target(ObjectClass const* object)
{
    return Hotkey_Is_Type_Selecting() && Is_Player_Unit(object);
}

void Hotkey_Type_Select_Click(ObjectClass* object)
{
    if (!Hotkey_Is_Type_Selecting() || !Is_Player_Unit(object)) {
        return;
    }
    TypeSelectUsed = true;

    DynamicVectorClass<ObjectClass*> all;
    Collect_Player_Units(all);

    DynamicVectorClass<ObjectClass*> list;
    for (int index = 0; index < all.Count(); index++) {
        ObjectClass* unit = all[index];
        if (Is_On_Screen(unit) && Is_Same_Type(unit, object)) {
            list.Add(unit);
        }
    }
    Select_List(list, true);
}

/*
** Health navigation.
*/
enum
{
    HEALTH_CRITICAL = 0,
    HEALTH_DAMAGED,
    HEALTH_HEALTHY
};

static bool HealthActive = false;
static int HealthPhase = HEALTH_CRITICAL;
static std::vector<TARGET> HealthList;
static std::vector<TARGET> HealthKept;

static int Health_State(ObjectClass const* object)
{
    fixed const ratio = object->Health_Ratio();
    if (ratio <= Rule.ConditionRed) {
        return HEALTH_CRITICAL;
    }
    if (ratio <= Rule.ConditionYellow) {
        return HEALTH_DAMAGED;
    }
    return HEALTH_HEALTHY;
}

static bool Same_Health_Selection(void)
{
    if ((int)HealthKept.size() != CurrentObject.Count()) {
        return false;
    }
    for (int index = 0; index < CurrentObject.Count(); index++) {
        TARGET const target = CurrentObject[index]->As_Target();
        bool found = false;
        for (int other = 0; other < (int)HealthKept.size(); other++) {
            if (HealthKept[other] == target) {
                found = true;
                break;
            }
        }
        if (!found) {
            return false;
        }
    }
    return true;
}

static void Health_Message(int count, int phase, bool generic)
{
    char text[80];
    if (generic) {
        snprintf(text, sizeof(text), "%d unit%s selected", count, count == 1 ? "" : "s");
    } else {
        static char const* const names[] = {"critical", "damaged", "healthy"};
        snprintf(text, sizeof(text), "%d %s unit%s selected", count, names[phase], count == 1 ? "" : "s");
    }
    Hotkey_Message(text);
}

void Hotkey_Health_Nav(bool is_shift)
{
    Fix_Other_Selection();

    /*
    ** A new list starts when the mode is off, the list is empty, or the player chose another
    ** selection. Otherwise the next state comes.
    */
    if (!HealthActive || HealthList.empty() || !Same_Health_Selection()) {
        HealthList.clear();

        for (int index = 0; index < CurrentObject.Count(); index++) {
            ObjectClass* object = CurrentObject[index];
            if (Is_Player_Unit(object)) {
                HealthList.push_back(object->As_Target());
            }
        }
        if (HealthList.empty()) {
            DynamicVectorClass<ObjectClass*> all;
            Collect_Player_Units(all);
            for (int index = 0; index < all.Count(); index++) {
                if (Is_On_Screen(all[index])) {
                    HealthList.push_back(all[index]->As_Target());
                }
            }
        }
        HealthPhase = HEALTH_CRITICAL;
        HealthActive = true;
    } else {
        HealthPhase = (HealthPhase + 1) % 3;
    }

    /*
    ** Turn the target values back into objects. A unit may have left the game or changed hands.
    */
    DynamicVectorClass<ObjectClass*> list;
    for (int index = 0; index < (int)HealthList.size(); index++) {
        ObjectClass* object = As_Object(HealthList[index]);
        if (object != NULL && Is_Player_Unit(object) && Health_State(object) == HealthPhase) {
            list.Add(object);
        }
    }

    Select_List(list, is_shift);

    HealthKept.clear();
    for (int index = 0; index < CurrentObject.Count(); index++) {
        HealthKept.push_back(CurrentObject[index]->As_Target());
    }

    int const count = CurrentObject.Count();
    bool other_state = false;
    if (is_shift) {
        for (int index = 0; index < count; index++) {
            ObjectClass const* object = CurrentObject[index];
            if (!Is_Player_Unit(object) || Health_State(object) != HealthPhase) {
                other_state = true;
                break;
            }
        }
    }
    Health_Message(count, HealthPhase, is_shift && other_state);
}

void Hotkey_Detach(TARGET target, bool all)
{
    Hotkey_View_Detach(target, all);
    Plan_Detach(target, all);
    if (!all) {
        return;
    }
    for (int index = (int)HealthList.size() - 1; index >= 0; index--) {
        if (HealthList[index] == target) {
            HealthList.erase(HealthList.begin() + index);
        }
    }
    for (int index = (int)HealthKept.size() - 1; index >= 0; index--) {
        if (HealthKept[index] == target) {
            HealthKept.erase(HealthKept.begin() + index);
        }
    }
}

void Hotkey_Clear(void)
{
    TypeSelectDown = false;
    TypeSelectUsed = false;
    TypeSelectPressTime = 0;
    HealthActive = false;
    HealthPhase = HEALTH_CRITICAL;
    HealthList.clear();
    HealthKept.clear();
    Hotkey_View_Clear();
    Beacon_Clear();
    Plan_Clear();
    CheerUsed = false;
    Hotkey_Clear_Building();
}

/*
** Deploy.
*/
void Hotkey_Deploy(void)
{
    if (Plan_Is_Active()) {
        Plan_Refuse();
        return;
    }

    bool any_no_deploy = false;
    bool any_deploy = false;
    bool has_mcv = false;

    AllowVoice = true;
    for (int index = 0; index < CurrentObject.Count(); index++) {
        ObjectClass* object = CurrentObject[index];
        if (!Is_Player_Unit(object)) {
            continue;
        }
        RTTIType const rtti = object->What_Am_I();
        if (rtti != RTTI_UNIT && rtti != RTTI_VESSEL && rtti != RTTI_AIRCRAFT) {
            continue;
        }
        if (rtti == RTTI_UNIT && *(UnitClass*)object == UNIT_MCV) {
            has_mcv = true;
        }
        if (!object->Can_Player_Move()) {
            continue;
        }
        ActionType action = ACTION_NONE;
        if (rtti == RTTI_UNIT) {
            UnitClass* unit = (UnitClass*)object;
            if ((*unit == UNIT_MAD || *unit == UNIT_CHRONOTANK) && CurrentObject.Count() != 1) {
                continue;
            }
#ifdef FIXIT_CSII //	checked - ajw 9/28/98
            /*
            ** The click does not deploy a MAD tank that is dumping or about to.
            */
            if (*unit == UNIT_MAD && (unit->IsDumping || unit->Gold)) {
                continue;
            }
#endif
            action = unit->Deploy_Action();
        } else if (rtti == RTTI_VESSEL) {
            action = ((VesselClass*)object)->Deploy_Action();
        } else {
            action = ((AircraftClass*)object)->Deploy_Action();
        }
        if (action == ACTION_SELF) {
            ((TechnoClass*)object)->Player_Assign_Mission(MISSION_UNLOAD);
            any_deploy = true;
            AllowVoice = false;
        } else if (action == ACTION_NO_DEPLOY) {
            any_no_deploy = true;
        }
    }
    AllowVoice = true;

    if (any_no_deploy && !any_deploy && has_mcv) {
        Speak(VOX_DEPLOY);
    }
}

/*
** Cheer.
*/
void Hotkey_Cheer(void)
{
    std::chrono::steady_clock::time_point const now = std::chrono::steady_clock::now();
    if (CheerUsed && (now - CheerTime) < std::chrono::seconds(3)) {
        return;
    }
    CheerUsed = true;
    CheerTime = now;
    OutList.Add(EventClass(EventClass::CHEER));
}

void Hotkey_Cheer_Execute(HouseClass* house)
{
    if (house == NULL || !house->IsActive) {
        return;
    }
    for (int index = 0; index < Infantry.Count(); index++) {
        InfantryClass* infantry = Infantry.Ptr(index);
        if (infantry == NULL || !infantry->IsActive || infantry->IsInLimbo
            || (HouseClass*)infantry->House != house) {
            continue;
        }
        if (infantry->Strength <= 0 || Target_Legal(infantry->NavCom) || Target_Legal(infantry->TarCom)) {
            continue;
        }
        if (infantry->IsDriving || infantry->IsFiring || infantry->IsProne || infantry->Class->IsDog) {
            continue;
        }
        if (infantry->Doing != DO_NOTHING && infantry->Doing != DO_STAND_READY && infantry->Doing != DO_STAND_GUARD) {
            continue;
        }
        DoType const gesture = (((unsigned)Frame + (unsigned)index) & 1) ? DO_GESTURE1 : DO_GESTURE2;
        infantry->Do_Action(gesture);
    }
}

#endif
