#include "function.h"
#include "spawnhouse.h"

#ifndef REMASTER_BUILD

SpawnHousesClass SpawnHouses;

SpawnHousesClass::SpawnHousesClass()
{
    Reset();
}

void SpawnHousesClass::Reset()
{
    IsPlacing = false;
    for (int i = 0; i < COUNT; i++) {
        Holders[i] = HOUSE_NONE;
    }
}

void SpawnHousesClass::Set_Holder(int waypoint, HousesType house)
{
    if (waypoint >= 0 && waypoint < COUNT) {
        Holders[waypoint] = house;
    }
}

int SpawnHousesClass::Waypoint_From_Name(char const* name)
{
    if (name != NULL) {
        for (int i = 0; i < COUNT; i++) {
            char spawn[16];
            snprintf(spawn, sizeof(spawn), "Spawn%d", i + 1);
            if (stricmp(name, spawn) == 0) {
                return i;
            }
        }
    }
    return -1;
}

HousesType SpawnHousesClass::Object_Owner(char const* name) const
{
    if (!IsPlacing) {
        return HouseTypeClass::From_Name(name);
    }

    int waypoint = Waypoint_From_Name(name);
    return waypoint != -1 ? Holders[waypoint] : HOUSE_NONE;
}

void SpawnHousesClass::Place_Objects(CCINIClass& ini)
{
    IsPlacing = true;
    UnitClass::Read_INI(ini);
    AircraftClass::Read_INI(ini);
    VesselClass::Read_INI(ini);
    InfantryClass::Read_INI(ini);
    BuildingClass::Read_INI(ini);
    IsPlacing = false;
}

HousesType SpawnHousesClass::Resolve(HousesType house) const
{
    if (house >= HOUSE_SPAWN_FIRST && house < HOUSE_SPAWN_FIRST + COUNT) {
        return Holders[house - HOUSE_SPAWN_FIRST];
    }
    return house;
}

void SpawnHousesClass::Resolve_Scripts() const
{
    int index;

    for (index = 0; index < TeamTypes.Count(); index++) {
        TeamTypeClass* team = TeamTypes.Ptr(index);
        team->House = Resolve(team->House);
    }

    for (index = 0; index < TriggerTypes.Count(); index++) {
        TriggerTypeClass* trigger = TriggerTypes.Ptr(index);
        HousesType owner = Resolve(trigger->House);

        /*
        ** Other triggers, cells and objects can refer to the trigger, so it stays but it can't do anything.
        */
        if (owner == HOUSE_NONE && trigger->House != HOUSE_NONE) {
            owner = HOUSE_NEUTRAL;
            trigger->Event1.Event = TEVENT_NONE;
            trigger->Event2.Event = TEVENT_NONE;
            trigger->Action1.Action = TACTION_NONE;
            trigger->Action2.Action = TACTION_NONE;
        }
        trigger->House = owner;

        TEventClass* events[] = {&trigger->Event1, &trigger->Event2};
        for (int i = 0; i < ARRAY_SIZE(events); i++) {
            if (Event_Needs(events[i]->Event) == NEED_HOUSE) {
                events[i]->Data.House = Resolve(events[i]->Data.House);
            }
        }

        TActionClass* actions[] = {&trigger->Action1, &trigger->Action2};
        for (int i = 0; i < ARRAY_SIZE(actions); i++) {
            if (Action_Needs(actions[i]->Action) == NEED_HOUSE) {
                actions[i]->Data.House = Resolve(actions[i]->Data.House);
            }
        }
    }
}

#endif
