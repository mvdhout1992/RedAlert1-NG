//
// Copyright 2020 Electronic Arts Inc.
//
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

/* $Header: /CounterStrike/BASE.CPP 1     3/03/97 10:24a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : BASE.CPP                                                     *
 *                                                                                             *
 *                   Programmer : Bill Randolph                                                *
 *                                                                                             *
 *                   Start Date : 03/27/95                                                     *
 *                                                                                             *
 *                  Last Update : July 30, 1996 [JLB]                                          *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   BaseClass::Get_Building -- Returns ptr to the built building for the given node           *
 *   BaseClass::Get_Node -- Finds the node that matches the cell specified.                    *
 *   BaseClass::Get_Node -- Returns ptr to the node corresponding to given object              *
 *   BaseClass::Is_Built -- Tells if given item in the list has been built yet                 *
 *   BaseClass::Is_Node -- Tells if the given building is part of our base list                *
 *   BaseClass::Load -- loads from a saved game file                                           *
 *   BaseClass::Next_Buildable -- returns ptr to the next node that needs to be built          *
 *   BaseClass::Read_INI -- INI reading routine                                                *
 *   BaseClass::Save -- saves to a saved game file                                             *
 *   BaseClass::Write_INI -- Writes all the base information to the INI database.              *
 *   BaseNodeClass::operator != -- inequality operator                                         *
 *   BaseNodeClass::operator == -- equality operator                                           *
 *   BaseNodeClass::operator > -- greater-than operator                                        *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "function.h"

/*
**	Additional base plans for maps that give more than one computer player a base.
**	The primary plan stays in the global Base object so the existing save format is unchanged.
*/
static BaseClass* ExtraBasePlans[HOUSE_COUNT];
static bool ExtraBasePlansUsed[HOUSE_COUNT];

void Base_Reset_Plans(void)
{
    for (int index = 0; index < HOUSE_COUNT; index++) {
        BaseClass* plan = ExtraBasePlans[index];
        ExtraBasePlans[index] = NULL;
        ExtraBasePlansUsed[index] = false;
        delete plan;
    }
}

BaseClass* Base_Get_Plan(HousesType house)
{
    if (house < HOUSE_FIRST || house >= HOUSE_COUNT)
        return (NULL);
    if (Base.House == house)
        return (&Base);
    if (ExtraBasePlansUsed[house])
        return (ExtraBasePlans[house]);
    return (NULL);
}

static void Read_Base_Section(BaseClass& plan, CCINIClass& ini, char const* section, HousesType default_house)
{
    enum { MAX_BASE_NODES = 1024 };
    char buf[128];
    char uname[12];
    BaseNodeClass node;

    plan.Nodes.Clear();
    plan.House = ini.Get_HousesType(section, "Player", default_house);
    if (plan.House < HOUSE_FIRST || plan.House >= HOUSE_COUNT) {
        plan.House = (default_house >= HOUSE_FIRST && default_house < HOUSE_COUNT) ? default_house : HOUSE_NONE;
    }
    int count = ini.Get_Int(section, "Count", 0);
    if (count < 0)
        count = 0;
    if (count > MAX_BASE_NODES)
        count = MAX_BASE_NODES;
    for (int i = 0; i < count; i++) {
        sprintf(uname, "%03d", i);
        buf[0] = 0;
        ini.Get_String(section, uname, NULL, buf, sizeof(buf));
        if (buf[0] == 0)
            continue;
        char* name = strtok(buf, ",");
        char* cell = strtok(NULL, ",");
        if (name == NULL || cell == NULL)
            continue;
        StructType type = BuildingTypeClass::From_Name(name);
        if (type < STRUCT_FIRST || type >= STRUCT_COUNT)
            continue;
        int cell_value = atoi(cell);
        if (cell_value < 0 || cell_value >= MAP_CELL_TOTAL)
            continue;
        node.Type = type;
        node.Cell = (CELL)cell_value;
        plan.Nodes.Add(node);
    }
}

/***********************************************************************************************
 * BaseNodeClass::operator == -- equality operator                                             *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      node      node to test against                                                         *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      true = equal, false = not equal                                                        *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/24/1995 BRR : Created.                                                                 *
 *=============================================================================================*/
int BaseNodeClass::operator==(BaseNodeClass const& node)
{
    return (Type == node.Type && Cell == node.Cell);
}

/***********************************************************************************************
 * BaseNodeClass::operator != -- inequality operator                                           *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      node      node to test against                                                         *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      comparison result                                                                      *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/24/1995 BRR : Created.                                                                 *
 *=============================================================================================*/
int BaseNodeClass::operator!=(BaseNodeClass const& node)
{
    return (!(*this == node));
}

/***********************************************************************************************
 * BaseNodeClass::operator > -- greater-than operator                                          *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      node      node to test against                                                         *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      comparison result                                                                      *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/24/1995 BRR : Created.                                                                 *
 *=============================================================================================*/
int BaseNodeClass::operator>(BaseNodeClass const&)
{
    return (true);
}

/***********************************************************************************************
 * BaseClass::Load -- loads from a saved game file                                             *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      file      open file                                                                    *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      true = success, false = failure                                                        *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/24/1995 BRR : Created.                                                                 *
 *   07/04/1996 JLB : Converted to demand driven data source.                                  *
 *=============================================================================================*/
bool BaseClass::Load(Straw& file)
{
    int num_struct;
    int i;
    BaseNodeClass node;

    /*
    ** Read in & check the size of this class
    */
    if (file.Get(&i, sizeof(i)) != sizeof(i)) {
        return (false);
    }

    if (i != sizeof(*this)) {
        return (false);
    }

    /*
    ** Read in the House & the number of structures in the base
    */
    if (file.Get(&House, sizeof(House)) != sizeof(House)) {
        return (false);
    }

    if (file.Get(&num_struct, sizeof(num_struct)) != sizeof(num_struct)) {
        return (false);
    }

    /*
    ** Read each node entry & add it to the list
    */
    for (i = 0; i < num_struct; i++) {
        if (file.Get(&node, sizeof(node)) != sizeof(node)) {
            return (false);
        }
        Nodes.Add(node);
    }

    return (true);
}

/***********************************************************************************************
 * BaseClass::Save -- saves to a saved game file                                               *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      file      open file                                                                    *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      true = success, false = failure                                                        *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/24/1995 BRR : Created.                                                                 *
 *   07/04/1996 JLB : Converted to supply driven data output.                                  *
 *=============================================================================================*/
bool BaseClass::Save(Pipe& file) const
{
    int num_struct;
    int i;
    BaseNodeClass node;

    /*
    ** Write the size of this class
    */
    i = sizeof(*this);
    file.Put(&i, sizeof(i));

    /*
    ** Write the House & the number of structures in the base
    */
    file.Put(&House, sizeof(House));

    num_struct = Nodes.Count();
    file.Put(&num_struct, sizeof(num_struct));

    /*
    ** Write each node entry
    */
    for (i = 0; i < num_struct; i++) {
        node = Nodes[i];
        file.Put(&node, sizeof(node));
    }

    return (true);
}

/***********************************************************************************************
 * BaseClass::Is_Built -- Tells if given item in the list has been built yet                   *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      index      index into base list                                                        *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      true = yes, false = no                                                                 *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/24/1995 BRR : Created.                                                                 *
 *=============================================================================================*/
bool BaseClass::Is_Built(int index) const
{
    if (Get_Building(index) != NULL) {
        return (true);
    } else {
        return (false);
    }
}

/***********************************************************************************************
 * BaseClass::Get_Building -- Returns ptr to the built building for the given node             *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      obj      pointer to building to test                                                   *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      ptr to already-built building, NULL if none                                            *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/24/1995 BRR : Created.                                                                 *
 *   07/30/1996 JLB : Handle arbitrary overlapper list length.                                 *
 *=============================================================================================*/
BuildingClass* BaseClass::Get_Building(int index) const
{
    ObjectClass* obj[1 + ARRAY_SIZE(Map[(CELL)0].Overlapper)];

    /*
    ** Check the location on the map where this building should be; if it's
    ** there, return a pointer to it.
    */
    CELL cell = Nodes[index].Cell;

    obj[0] = Map[cell].Cell_Building();
    int count = 1;
    for (int xindex = 0; xindex < ARRAY_SIZE(Map[cell].Overlapper); xindex++) {
        if (Map[cell].Overlapper[xindex] != NULL) {
            obj[count++] = Map[cell].Overlapper[xindex];
        }
    }

    BuildingClass* bldg = NULL;
    for (int i = 0; i < count; i++) {
        if (obj[i] && Coord_Cell(obj[i]->Coord) == Nodes[index].Cell && obj[i]->What_Am_I() == RTTI_BUILDING
            && ((BuildingClass*)obj[i])->Class->Type == Nodes[index].Type) {

            bldg = (BuildingClass*)obj[i];
            break;
        }
    }

    return (bldg);
}

/***********************************************************************************************
 * BaseClass::Is_Node -- Tells if the given building is part of our base list                  *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      obj      pointer to building to test                                                   *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      true = building is a node in the list, false = isn't                                   *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/24/1995 BRR : Created.                                                                 *
 *=============================================================================================*/
bool BaseClass::Is_Node(BuildingClass const* obj)
{
    if (Get_Node(obj) != NULL) {
        return (true);
    } else {
        return (false);
    }
}

/***********************************************************************************************
 * BaseClass::Get_Node -- Returns ptr to the node corresponding to given object                *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      obj      pointer to building to test                                                   *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      ptr to node                                                                            *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/24/1995 BRR : Created.                                                                 *
 *=============================================================================================*/
BaseNodeClass* BaseClass::Get_Node(BuildingClass const* obj)
{
    for (int i = 0; i < Nodes.Count(); i++) {
        if (obj->Class->Type == Nodes[i].Type && Coord_Cell(obj->Coord) == Nodes[i].Cell) {
            return (&Nodes[i]);
        }
    }
    return (NULL);
}

/***********************************************************************************************
 * BaseClass::Get_Node -- Finds the node that matches the cell specified.                      *
 *                                                                                             *
 *    This routine is used to find a matching node the corresponds to the cell specified.      *
 *                                                                                             *
 * INPUT:   cell  -- The cell to use in finding a match.                                       *
 *                                                                                             *
 * OUTPUT:  Returns a pointer to the matching node if found. If not found, then NULL is        *
 *          returned.                                                                          *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/12/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
BaseNodeClass* BaseClass::Get_Node(CELL cell)
{
    for (int index = 0; index < Nodes.Count(); index++) {
        if (cell == Nodes[index].Cell) {
            return (&Nodes[index]);
        }
    }
    return (NULL);
}

/***********************************************************************************************
 * BaseClass::Next_Buildable -- returns ptr to the next node that needs to be built            *
 *                                                                                             *
 * If 'type' is not NONE, returns ptr to the next "hole" in the list of the given type.        *
 * Otherwise, returns ptr to the next hole in the list of any type.                            *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      type      type of building to check for                                                *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      ptr to a BaseNodeClass, NULL if none                                                   *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/24/1995 BRR : Created.                                                                 *
 *=============================================================================================*/
BaseNodeClass* BaseClass::Next_Buildable(StructType type)
{
    /*
    ** Loop through all node entries, returning a pointer to the first
    ** un-built one that matches the requested type.
    */
    for (int i = 0; i < Nodes.Count(); i++) {

        /*
        ** For STRUCT_NONE, return the first hole found
        */
        if (type == STRUCT_NONE) {
            if (!Is_Built(i)) {
                return (&Nodes[i]);
            }

        } else {

            /*
            ** For a "real" building type, return the first hold for that type
            */
            if (Nodes[i].Type == type && !Is_Built(i)) {
                return (&Nodes[i]);
            }
        }
    }

    // If no entry could be found, then create a fake one that will allow
    // placement of the building. Make it static and reuse the next time this
    // routine is called.

    return (NULL);
}

/***********************************************************************************************
 * BaseClass::Read_INI -- INI reading routine                                                  *
 *                                                                                             *
 * INI entry format:                                                                           *
 *      BLDG=COORDINATE                                                                        *
 *      BLDG=COORDINATE                                                                        *
 *        ...                                                                                  *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      buffer      pointer to loaded INI file                                                 *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      none.                                                                                  *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      This routines assumes there is only one base defined for the scenario.                 *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/24/1995 BRR : Created.                                                                 *
 *   02/20/1996 JLB : Fixed to know what house to build base from.                             *
 *=============================================================================================*/
void BaseClass::Read_INI(CCINIClass& ini)
{
    Mono_Clear_Screen();

    /*
    **	The original single-plan section.
    */
    Base_Reset_Plans();
    Read_Base_Section(*this, ini, INI_Name(), PlayerPtr->Class->House);

    /*
    **	A map can give further computer players their own plan in Base1 to Base8.
    **	Each has the same format as Base, including its own Player= entry.
    */
    for (int index = 1; index <= 8; index++) {
        char section[16];
        sprintf(section, "Base%d", index);
        if (!ini.Is_Present(section))
            continue;
        HousesType house = ini.Get_HousesType(section, "Player", HOUSE_NONE);
        if (house == HOUSE_NONE || house == Base.House || house < HOUSE_FIRST || house >= HOUSE_COUNT)
            continue;

        BaseClass* plan = new BaseClass();
        if (plan == NULL)
            continue;
        Read_Base_Section(*plan, ini, section, house);
        if (plan->House == HOUSE_NONE || plan->House == Base.House) {
            delete plan;
            continue;
        }
        if (ExtraBasePlansUsed[plan->House]) {
            delete ExtraBasePlans[plan->House];
        }
        ExtraBasePlans[plan->House] = plan;
        ExtraBasePlansUsed[plan->House] = true;
    }
}

/***********************************************************************************************
 * BaseClass::Write_INI -- Writes all the base information to the INI database.                *
 *                                                                                             *
 *    Use this routine to write all prebuild base information to the INI database specified.   *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the INI database to store the data to.                       *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   If there was any preexisting prebuild base data in the database, it will be     *
 *             be erased by this routine.                                                      *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/30/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void BaseClass::Write_INI(CCINIClass& ini)
{
    /*
    **	Clear out all existing base data from the ini file.
    */
    ini.Clear(INI_Name());

    if (House != HOUSE_NONE) {

        /*
        **	Write out the owner of this buildable list.
        */
        ini.Put_HousesType(INI_Name(), "Player", House);

        /*
        **	Save the # of buildings in the Nodes list.  This is essential because
        **	they must be read in the same order they were created, so "000" must be
        **	read first, etc.
        */
        ini.Put_Int(INI_Name(), "Count", Nodes.Count());

        /*
        **	Write each entry into the INI
        */
        for (int i = 0; i < Nodes.Count(); i++) {
            char buf[128];
            char uname[12];

            sprintf(uname, "%03d", i);
            sprintf(buf, "%s,%d", BuildingTypeClass::As_Reference(Nodes[i].Type).IniName, Nodes[i].Cell);

            ini.Put_String(INI_Name(), uname, buf);
        }
    }
}
