#ifndef SPAWNHOUSE_H
#define SPAWNHOUSE_H

#include "defines.h"

#ifndef REMASTER_BUILD

class CCINIClass;

/*
** Spawn1 to Spawn16 stand for the player that starts at waypoint 0 to 15 of a multiplayer map. The object sections of a
** map use these names, and its triggers and teams use the numbers from HOUSE_SPAWN_FIRST. This is based on the Spawn
** houses of the CnCNet patches for Tiberian Sun.
**
** The starting positions are only known after the map is read. So the objects of the Spawn houses are skipped at first
** and placed by Place_Objects, and the numbers in the triggers and teams are replaced by Resolve_Scripts. Nothing else
** in the game ever sees a Spawn house.
*/
class SpawnHousesClass
{
public:
    enum
    {
        HOUSE_SPAWN_FIRST = 50,
        COUNT = MAX_PLAYERS
    };

    SpawnHousesClass();

    /*
    ** Forgets the starting positions. Call before a scenario is read.
    */
    void Reset();

    /*
    ** Sets the house that starts at a waypoint. Other waypoints than the first 16 are ignored.
    */
    void Set_Holder(int waypoint, HousesType house);

    /*
    ** Owner of an entry in one of the object sections of a map, or HOUSE_NONE if the object must not be created now.
    */
    HousesType Object_Owner(char const* name) const;

    /*
    ** Creates the objects of the Spawn houses.
    */
    void Place_Objects(CCINIClass& ini);

    /*
    ** Replaces the Spawn houses in the triggers and teams of the map. A trigger of a starting position that nobody holds
    ** does nothing, and a team of such a position is never created.
    */
    void Resolve_Scripts() const;

private:
    HousesType Resolve(HousesType house) const;

    static int Waypoint_From_Name(char const* name);

    HousesType Holders[COUNT];
    bool IsPlacing;
};

extern SpawnHousesClass SpawnHouses;

#endif

#endif
