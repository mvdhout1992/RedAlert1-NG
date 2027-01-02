// RedAlert1-NG
//
// This program is free software: you can redistribute it and/or modify it under the terms of the GNU
// General Public License as published by the Free Software Foundation, either version 3 of the License,
// or (at your option) any later version.

#ifndef CHECKSUM_H
#define CHECKSUM_H

#include "houseset.h"
#include "typeset.h"

class AbstractClass;
class ObjectClass;
class TechnoClass;
class FootClass;
class DriveClass;
class FlyClass;
class StageClass;
class DoorClass;
class CellClass;
class HouseClass;
class SuperClass;
class TeamClass;
class TriggerClass;
class FactoryClass;
class FacingClass;
class fixed;

/*
**	Calculates a checksum of everything that decides how the game goes on. All players of a network game
**	must have the same value in the same frame, and a replay must give the values of the recorded game.
**
**	A value that is not the same for all players must not be part of it. That goes for what a player has
**	selected or discovered, the state of the screen and the sidebar, and for real time. Reading the
**	values must not change the game either, so it can't use random numbers.
*/
class GameChecksumClass
{
public:
    enum SectionType
    {
        SECTION_RANDOM,
        SECTION_SCENARIO,
        SECTION_HOUSE,
        SECTION_TEAM,
        SECTION_TRIGGER,
        SECTION_FACTORY,
        SECTION_INFANTRY,
        SECTION_UNIT,
        SECTION_VESSEL,
        SECTION_AIRCRAFT,
        SECTION_BUILDING,
        SECTION_BULLET,
        SECTION_ANIM,
        SECTION_TERRAIN,
        SECTION_CELL,
        SECTION_MAP,
        SECTION_LAYER,

        SECTION_COUNT
    };

    GameChecksumClass(void);

    /*
    **	Returns the checksum of the current state of the game. The sections tell where two games differ.
    */
    unsigned int Compute(void);

    unsigned int Section(int section) const
    {
        return Sections[section];
    }
    static char const* Section_Name(int section);

private:
    /*
    **	The steps can be undone, so two states that differ in one value never have the same checksum.
    */
    void Add(unsigned int value)
    {
        Value = (Value ^ value) * 0x9E3779B1u;
        Value ^= Value >> 15;
    }
    void Add(fixed const& value);
    void Add_Set(HouseSetClass const& set)
    {
        for (int index = 0; index < HouseSetClass::WORDS; index++) {
            Add(set.Bits[index]);
        }
    }
    template <class T> void Add_Set(TypeSetClass<T> const& set)
    {
        for (unsigned int bits : set.Bits) {
            Add(bits);
        }
    }
    void Add(FacingClass const& facing);
    template <class T> void Add_Timer(T const& timer)
    {
        Add(timer.Value());
        Add(timer.Is_Active());
    }
    void Add_Target(AbstractClass const* object);
    void Add_Stage(StageClass const& stage);
    void Add_Door(DoorClass const& door);

    void Add_Object(ObjectClass const& object);
    void Add_Techno(TechnoClass const& techno);
    void Add_Foot(FootClass const& foot);
    void Add_Drive(DriveClass const& drive);
    void Add_Fly(FlyClass const& fly);
    void Add_House(HouseClass const& house);
    void Add_Super(SuperClass const& super);
    void Add_Team(TeamClass const& team);
    void Add_Trigger(TriggerClass const& trigger);
    void Add_Factory(FactoryClass const& factory);
    void Add_Cell(CellClass const& cell);

    void Add_Scenario(void);
    void Add_Infantry(void);
    void Add_Units(void);
    void Add_Vessels(void);
    void Add_Aircraft(void);
    void Add_Buildings(void);
    void Add_Bullets(void);
    void Add_Anims(void);
    void Add_Terrain(void);
    void Add_Map(void);
    void Add_Layers(void);

    void End_Section(SectionType section);

    unsigned int Value;
    unsigned int Sections[SECTION_COUNT];
};

#endif
