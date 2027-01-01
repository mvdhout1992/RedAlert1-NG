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
#include "hotkeys.h"
#include "replay.h"
#include "common/paths.h"
#include "common/rawfile.h"
#include "common/video.h"
#include <chrono>
#include <string>

#ifndef REMASTER_BUILD

/*
** Following a unit.
*/
static TARGET FollowTarget = TARGET_NONE;
static bool FollowOther = false;
static COORDINATE FollowLastCoord = 0;
static COORDINATE FollowViewCoord = 0;
static LEPTON FollowWidth = 0;
static LEPTON FollowHeight = 0;

static void Stop_Follow(void)
{
    FollowTarget = TARGET_NONE;
    FollowOther = false;
}

/*
** Centers the view on the unit and records where the view was put.
*/
static void Center_On_Unit(ObjectClass* object)
{
    FollowLastCoord = object->Center_Coord();
    Map.Center_Map(FollowLastCoord);
    FollowViewCoord = Map.DesiredTacticalCoord;
    FollowWidth = Map.TacLeptonWidth;
    FollowHeight = Map.TacLeptonHeight;
}

void Hotkey_Follow(void)
{
    if (FollowTarget != TARGET_NONE) {
        Stop_Follow();
        Hotkey_Message("Stopped following");
        return;
    }
    if (CurrentObject.Count() == 0) {
        return;
    }
    ObjectClass* object = CurrentObject[0];
    if (object == NULL || !object->IsActive || object->IsInLimbo || !object->Is_Foot()) {
        return;
    }
    FollowTarget = object->As_Target();
    FollowOther = !((TechnoClass*)object)->Is_Owned_By_Player();
    Center_On_Unit(object);
    Hotkey_Message("Following the unit");
}

void Hotkey_Follow_AI(void)
{
    if (FollowTarget == TARGET_NONE) {
        return;
    }
    ObjectClass* object = As_Object(FollowTarget);
    if (object == NULL || !object->Is_Foot() || object->IsInLimbo) {
        Stop_Follow();
        return;
    }
    if (FollowOther && ((TechnoClass*)object)->Is_Cloaked(PlayerPtr)) {
        Stop_Follow();
        return;
    }

    /*
    ** A zoom changes the visible area, so the unit has to be centered again.
    */
    if (Map.TacLeptonWidth != FollowWidth || Map.TacLeptonHeight != FollowHeight) {
        Center_On_Unit(object);
        return;
    }

    /*
    ** Any other change of the view means the player moved it.
    */
    if (Map.DesiredTacticalCoord != FollowViewCoord) {
        Stop_Follow();
        return;
    }

    COORDINATE const coord = object->Center_Coord();
    if (coord != FollowLastCoord) {
        Center_On_Unit(object);
    }
}

/*
** Radar events.
*/
static int const MAX_RADAR_EVENTS = 8;
static unsigned const RADAR_PRESS_TIME = 1600;

struct RadarEvent
{
    CELL Cell;
    std::chrono::steady_clock::time_point Time;
};

static RadarEvent RadarEvents[MAX_RADAR_EVENTS];
static int RadarEventCount = 0;
static bool RadarPressed = false;
static std::chrono::steady_clock::time_point RadarPressTime;
static bool RadarShown = false;
static CELL RadarShownCell = -1;
static std::chrono::steady_clock::time_point RadarShownTime;

void Hotkey_Add_Radar_Event(CELL cell)
{
    if (cell <= 0) {
        return;
    }

    /*
    ** A long fight in one place is one event.
    */
    for (int index = 0; index < RadarEventCount; index++) {
        if (Distance(Cell_Coord(RadarEvents[index].Cell), Cell_Coord(cell)) <= 10 * CELL_LEPTON_W) {
            for (int move = index; move < RadarEventCount - 1; move++) {
                RadarEvents[move] = RadarEvents[move + 1];
            }
            RadarEventCount--;
            index--;
        }
    }
    if (RadarEventCount == MAX_RADAR_EVENTS) {
        RadarEventCount--;
    }
    for (int index = RadarEventCount; index > 0; index--) {
        RadarEvents[index] = RadarEvents[index - 1];
    }
    RadarEvents[0].Cell = cell;
    RadarEvents[0].Time = std::chrono::steady_clock::now();
    RadarEventCount++;
}

void Hotkey_Radar_Event(void)
{
    if (RadarEventCount == 0) {
        return;
    }

    std::chrono::steady_clock::time_point const now = std::chrono::steady_clock::now();
    int index = 0;
    if (RadarPressed && (now - RadarPressTime) <= std::chrono::milliseconds(RADAR_PRESS_TIME)) {
        /*
        ** The shown event may have moved down the list or been replaced since.
        */
        if (RadarShown) {
            for (int i = 0; i < RadarEventCount; i++) {
                if (RadarEvents[i].Cell == RadarShownCell && RadarEvents[i].Time == RadarShownTime) {
                    index = (i + 1) % RadarEventCount;
                    break;
                }
            }
        }
    }
    RadarPressed = true;
    RadarPressTime = now;
    RadarShown = true;
    RadarShownCell = RadarEvents[index].Cell;
    RadarShownTime = RadarEvents[index].Time;

    Map.Center_Map(Cell_Coord(RadarShownCell));
    Map.Flag_To_Redraw(true);
}

/*
** Sidebar tabs.
*/
enum TabKind
{
    TAB_STRUCTURES,
    TAB_DEFENSES,
    TAB_INFANTRY,
    TAB_UNITS
};

static bool Is_Building_Kind(BuildingTypeClass const* type, int kind)
{
    bool const is_defense = type->PrimaryWeapon != NULL || type->IsWall;
    return is_defense == (kind == TAB_DEFENSES);
}

static bool Is_Tab_Entry(SidebarClass::StripClass::BuildType const& entry, int kind)
{
    switch (kind) {
    case TAB_STRUCTURES:
    case TAB_DEFENSES: {
        if (entry.BuildableType != RTTI_BUILDINGTYPE) {
            return false;
        }
        BuildingTypeClass const* type = &BuildingTypeClass::As_Reference((StructType)entry.BuildableID);
        return Is_Building_Kind(type, kind);
    }

    case TAB_INFANTRY:
        return entry.BuildableType == RTTI_INFANTRYTYPE;

    case TAB_UNITS:
        return entry.BuildableType == RTTI_UNITTYPE || entry.BuildableType == RTTI_VESSELTYPE
               || entry.BuildableType == RTTI_AIRCRAFTTYPE;
    }
    return false;
}

/*
** Starts placing the completed building of this kind, as the click on its cameo does.
*/
static void Start_Tab_Placement(int kind)
{
    if (Map.PendingObject != NULL || Map.PendingObjectPtr != NULL) {
        return;
    }
    FactoryClass* factory = PlayerPtr->Fetch_Factory(RTTI_BUILDING);
    if (factory == NULL || !factory->Has_Completed()) {
        return;
    }
    TechnoClass* pending = factory->Get_Object();
    if (pending == NULL || pending->What_Am_I() != RTTI_BUILDING) {
        return;
    }
    BuildingTypeClass const* type = (BuildingTypeClass const*)pending->Techno_Type_Class();
    if (!Is_Building_Kind(type, kind)) {
        return;
    }
    BuildingClass* builder = pending->Who_Can_Build_Me(false, false);
    if (builder == NULL) {
        return;
    }
    PlayerPtr->Manual_Place(builder, (BuildingClass*)pending);
}

static void Hotkey_Tab(int kind)
{
    int const column = (kind == TAB_STRUCTURES || kind == TAB_DEFENSES) ? 0 : 1;
    SidebarClass::StripClass& strip = Map.Column[column];
    int index = -1;
    for (int i = 0; i < strip.BuildableCount; i++) {
        if (Is_Tab_Entry(strip.Buildables[i], kind)) {
            index = i;
            break;
        }
    }
    if (index < 0) {
        return;
    }

    if (!Map.IsSidebarActive) {
        Map.Activate(1);
    }
    strip.Scroll_To(index);

    if (kind == TAB_STRUCTURES || kind == TAB_DEFENSES) {
        Start_Tab_Placement(kind);
    }
}

void Hotkey_Tab_Structures(void)
{
    Hotkey_Tab(TAB_STRUCTURES);
}

void Hotkey_Tab_Defenses(void)
{
    Hotkey_Tab(TAB_DEFENSES);
}

void Hotkey_Tab_Infantry(void)
{
    Hotkey_Tab(TAB_INFANTRY);
}

void Hotkey_Tab_Units(void)
{
    Hotkey_Tab(TAB_UNITS);
}

/*
** Screenshot.
*/
void Hotkey_Screenshot(void)
{
#ifdef SDL3_BUILD
    std::string const directory = Paths.User_Path();
    std::string const stamp = Time_Stamp();
    char name[80];
    snprintf(name, sizeof(name), "screenshot-%s.png", stamp.c_str());
    for (int number = 2;; number++) {
        std::string const path = Paths.Concatenate_Paths(directory.c_str(), name);
        if (!RawFileClass(path.c_str()).Is_Available()) {
            break;
        }
        snprintf(name, sizeof(name), "screenshot-%s-%d.png", stamp.c_str(), number);
    }

    std::string const path = Paths.Concatenate_Paths(directory.c_str(), name);
    if (Save_Video_Screenshot(path.c_str())) {
        Hotkey_Message(name);
        return;
    }
#endif
    Hotkey_Message("The screenshot could not be saved");
}

void Hotkey_View_Detach(TARGET target, bool all)
{
    if (FollowTarget == TARGET_NONE || target != FollowTarget) {
        return;
    }
    /*
    ** Somebody else's unit leaves the view when it cloaks or changes hands.
    */
    if (all || FollowOther) {
        Stop_Follow();
    }
}

void Hotkey_View_Clear(void)
{
    Stop_Follow();
    RadarEventCount = 0;
    RadarPressed = false;
    RadarShown = false;
}

#endif