// RedAlert1-NG savegame test driver. Only part of builds that have the SAVEGAME_TEST option.
//
// This program is free software: you can redistribute it and/or modify it under the terms of the GNU
// General Public License as published by the Free Software Foundation, either version 3 of the License,
// or (at your option) any later version.

#ifdef SAVEGAME_TEST

#include "function.h"
#include "savetest.h"
#include "replay.h"
#include "replaybar.h"
#include "checksum.h"
#include "spawner.h"
#include "vortex.h"

#include <stdio.h>
#include <string>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

SaveTestClass SaveTest;

extern "C" IMAGE_DOS_HEADER __ImageBase;

static const char SECTION[] = "SaveTest";

static struct
{
    std::string Scenario;
    std::string FirstScenario; // Played before the save is loaded, or before the scenario, in the same process.
    std::string LoadAtStart;   // Loaded in place of starting a scenario.
    std::string LoadName;      // Loaded from within the running game.
    std::string SavePrefix;
    std::string Report;
    std::string Dump;
    int LoadFrame;
    int SaveEvery;
    int EndFrame;
    int DumpFrom;
    int DumpTo;
    int SeekFrom; // The frame to go back from in a replay.
    int SeekTo;
    bool IsOrders;
    bool IsRich;
    bool IsClicking;
    int SkirmishPlayers;
} Config;

static FILE* ReportFile;
static FILE* DumpFile;
static bool IsLoaded;
static bool IsStateDue;
static bool IsFirstPlayed;
static bool IsPlayersReported;

/*
**	Orders have their own random numbers. They depend only on the frame and the object, so that a loaded
**	game gets the same orders.
*/
static unsigned OrderSeed;

static void Seed_Orders(unsigned a, unsigned b)
{
    OrderSeed = (a * 2654435761u) ^ (b * 40503u + 0x9E3779B9u);
    OrderSeed ^= OrderSeed >> 15;
}

static unsigned Order_Random(unsigned range)
{
    OrderSeed = OrderSeed * 1664525u + 1013904223u;
    return (OrderSeed >> 12) % range;
}

/*
**	Memory that pointers in the game state can refer to. A pointer is replaced with the region and the
**	offset in it, which makes the state of two processes comparable. Numbers in the game state can look
**	like an address too. A real pointer refers to the start of an object, so other values stay as they are.
*/
struct RegionType
{
    uintptr_t Start;
    uintptr_t End;
    size_t ObjectSize;
    int Block;        // The objects of a type can be in more than one block of memory.
    uintptr_t Offset; // Offset of this memory in the block.
};

static std::vector<RegionType> Regions;
static int BlockCount;

static void Add_Region(void const* start, size_t size, size_t object_size)
{
    RegionType region = {(uintptr_t)start, (uintptr_t)start + size, object_size, BlockCount++, 0};
    Regions.push_back(region);
}

template <class T> static void Add_Heap(TFixedIHeapClass<T>& heap)
{
    int block = BlockCount++;
    for (int index = 0; index < heap.Length();) {
        int first = index;
        char const* start = (char const*)heap.Raw_Ptr(first);
        while (index < heap.Length() && (char const*)heap.Raw_Ptr(index) == start + (index - first) * sizeof(T)) {
            index++;
        }
        RegionType region = {
            (uintptr_t)start, (uintptr_t)start + (index - first) * sizeof(T), sizeof(T), block, first * sizeof(T)};
        Regions.push_back(region);
    }
}

static uintptr_t Normalize(uintptr_t value)
{
    if (value < 0x10000 || value > (uintptr_t)0x7FFFFFFFFFFF) {
        return value;
    }
    for (size_t index = 0; index < Regions.size(); index++) {
        if (value >= Regions[index].Start && value < Regions[index].End) {
            if ((value - Regions[index].Start) % Regions[index].ObjectSize != 0) {
                return value;
            }
            return ((uintptr_t)(0xB0 + Regions[index].Block) << (sizeof(uintptr_t) * 8 - 8)) + Regions[index].Offset
                   + (value - Regions[index].Start);
        }
    }
    return value;
}

static std::vector<uintptr_t> Words;

static void Normalize_Block(void const* data, size_t size)
{
    Words.assign((size + sizeof(uintptr_t) - 1) / sizeof(uintptr_t), 0);
    memcpy(&Words[0], data, size);
    for (size_t index = 0; index < Words.size(); index++) {
        Words[index] = Normalize(Words[index]);
    }
}

static unsigned long long Hash;
static bool IsDumping;

static void Add_Block(char const* name, int id, void const* data, size_t size)
{
    Normalize_Block(data, size);
    for (size_t index = 0; index < Words.size(); index++) {
        Hash = (Hash ^ Words[index]) * 1099511628211ull;
        Hash ^= Hash >> 29;
    }
    if (IsDumping) {
        char fixed_name[16] = {0};
        strncpy(fixed_name, name, sizeof(fixed_name) - 1);
        int header[3] = {Frame, id, (int)size};
        fwrite(fixed_name, sizeof(fixed_name), 1, DumpFile);
        fwrite(header, sizeof(header), 1, DumpFile);
        fwrite(&Words[0], size, 1, DumpFile);
    }
}

static void End_Section(char const* name)
{
    fprintf(ReportFile, " %s=%016llx", name, Hash);
    Hash = 14695981039346656037ull;
}

/*
**	Whether an object still has to be drawn, and the cached sizes of shapes, depend on the window.
*/
static void Hide_Drawing_State(void*)
{
}

static void Hide_Drawing_State(ObjectClass* object)
{
    object->IsToDisplay = false;
}

void SaveTestClass::Hide_Redraw(FactoryClass* factory)
{
    factory->IsDifferent = false; // Only redraws the sidebar.
}

/*
**	The old messages are for the debug screen. One of them comes from drawing.
*/
void SaveTestClass::Hide_Radio(RadioClass* radio)
{
    memset(radio->Old, 0, sizeof(radio->Old));
}

static void Hide_Drawing_State(TechnoClass* techno)
{
    techno->IsToDisplay = false;
    SaveTest.Hide_Radio(techno);
}

static void Hide_Drawing_State(FactoryClass* factory)
{
    SaveTest.Hide_Redraw(factory);
}

static void Hide_Drawing_State(ObjectTypeClass* type)
{
    type->DimensionData = NULL;
    ((void const*&)type->ImageData) = NULL;
    ((void const*&)type->RadarIcon) = NULL;
}

static void Hide_Drawing_State(TechnoTypeClass* type)
{
    Hide_Drawing_State((ObjectTypeClass*)type);
    ((void const*&)type->CameoData) = NULL;
}

static void Hide_Drawing_State(BuildingTypeClass* type)
{
    Hide_Drawing_State((TechnoTypeClass*)type);
    type->Set_Buildup_Data(NULL);
}

/*
**	The number of images is looked up when an animation is first used.
*/
static void Hide_Drawing_State(AnimTypeClass* type)
{
    Hide_Drawing_State((ObjectTypeClass*)type);
    ((int&)type->Stages) = 0;
    ((int&)type->LoopEnd) = 0;
}

/*
**	Some members point at data in the executable, such as strings and lists. Their addresses
**	depend on the link layout, so replace them with a token of what they contain.
*/
static unsigned long long Fnv1a(unsigned long long hash, void const* data, size_t size)
{
    unsigned char const* bytes = (unsigned char const*)data;
    for (size_t index = 0; index < size; index++) {
        hash = (hash ^ bytes[index]) * 1099511628211ull;
    }
    return hash;
}

static uintptr_t Stable_Token(unsigned char tag, unsigned long long hash)
{
    return ((uintptr_t)tag << (sizeof(uintptr_t) * 8 - 8)) | (uintptr_t)(hash & 0x00FFFFFFFFFFFFFFull);
}

static uintptr_t Stable_String(char const* text)
{
    if (text == NULL) {
        return 0;
    }
    unsigned long long hash = 14695981039346656037ull;
    for (size_t index = 0; index < 4096 && text[index] != '\0'; index++) {
        hash = (hash ^ (unsigned char)text[index]) * 1099511628211ull;
    }
    return Stable_Token(0xE0, hash);
}

static uintptr_t Stable_Short_List(short const* list, size_t limit = 4096)
{
    if (list == NULL) {
        return 0;
    }
    unsigned long long hash = 14695981039346656037ull;
    for (size_t index = 0; index < limit; index++) {
        hash = Fnv1a(hash, &list[index], sizeof(list[index]));
        if (list[index] == 0x7FFF) {
            break;
        }
    }
    return Stable_Token(0xE1, hash);
}

static uintptr_t Stable_Byte_Table(unsigned char const* table)
{
    if (table == NULL) {
        return 0;
    }
    return Stable_Token(0xE2, Fnv1a(14695981039346656037ull, table, 256));
}

static uintptr_t Stable_Do_Controls(DoInfoStruct const* controls)
{
    if (controls == NULL) {
        return 0;
    }
    unsigned long long hash = 14695981039346656037ull;
    for (int index = 0; index < DO_COUNT; index++) {
        hash = Fnv1a(hash, &controls[index].Frame, sizeof(controls[index].Frame));
        hash = (hash ^ controls[index].Count) * 1099511628211ull;
        hash = (hash ^ controls[index].Jump) * 1099511628211ull;
    }
    return Stable_Token(0xE3, hash);
}

template <class T> static void Replace_Field(T const*& field, uintptr_t token)
{
    field = (T const*)token;
}

template <class T> static void Hide_Vtable(T* object)
{
    // The class is already known from the typed block, so the vtable address adds nothing.
    *(void const**)object = NULL;
}

/*
**	Reach a member that is not public, without naming its offset.
*/
template <class Tag, typename Tag::type Member> struct Member_Access
{
    friend typename Tag::type Member_Of(Tag)
    {
        return Member;
    }
};

struct Terrain_Occupy_Member
{
    typedef short const* TerrainTypeClass::*type;
    friend type Member_Of(Terrain_Occupy_Member);
};
template struct Member_Access<Terrain_Occupy_Member, &TerrainTypeClass::Occupy>;

struct Terrain_Overlap_Member
{
    typedef short const* TerrainTypeClass::*type;
    friend type Member_Of(Terrain_Overlap_Member);
};
template struct Member_Access<Terrain_Overlap_Member, &TerrainTypeClass::Overlap>;

struct Building_Occupy_Member
{
    typedef short const* BuildingTypeClass::*type;
    friend type Member_Of(Building_Occupy_Member);
};
template struct Member_Access<Building_Occupy_Member, &BuildingTypeClass::OccupyList>;

struct Building_Overlap_Member
{
    typedef short const* BuildingTypeClass::*type;
    friend type Member_Of(Building_Overlap_Member);
};
template struct Member_Access<Building_Overlap_Member, &BuildingTypeClass::OverlapList>;

struct Map_Array_Member
{
    typedef VectorClass<CellClass> MapClass::*type;
    friend type Member_Of(Map_Array_Member);
};
template struct Member_Access<Map_Array_Member, &MapClass::Array>;

template <class T> static void Hide_Layout_State(T*)
{
}

static void Hide_Layout_State(WeaponTypeClass* weapon)
{
    Replace_Field(weapon->IniName, Stable_String(weapon->IniName));
}

static void Hide_Layout_State(WarheadTypeClass* warhead)
{
    Replace_Field(warhead->IniName, Stable_String(warhead->IniName));
}

static void Hide_Layout_State(AnimTypeClass* type)
{
    Replace_Field(type->VirtualName, Stable_String(type->VirtualName));
}

static void Hide_Layout_State(TerrainTypeClass* type)
{
    short const*& occupy = type->*Member_Of(Terrain_Occupy_Member());
    short const*& overlap = type->*Member_Of(Terrain_Overlap_Member());
    Replace_Field(occupy, Stable_Short_List(occupy));
    Replace_Field(overlap, Stable_Short_List(overlap));
}

static void Hide_Layout_State(BuildingTypeClass* type)
{
    // The sub pen exit list has no REFRESH_EOL terminator; it holds exactly 5 cells.
    bool fixed = type->Type == STRUCT_SUB_PEN || type->Type == STRUCT_FAKE_PEN;
    Replace_Field(type->ExitList, Stable_Short_List(type->ExitList, fixed ? 5 : 4096));
    short const*& occupy = type->*Member_Of(Building_Occupy_Member());
    short const*& overlap = type->*Member_Of(Building_Overlap_Member());
    Replace_Field(occupy, Stable_Short_List(occupy));
    Replace_Field(overlap, Stable_Short_List(overlap));
}

static void Hide_Layout_State(InfantryTypeClass* type)
{
    Replace_Field(type->DoControls, Stable_Do_Controls(type->DoControls));
    Replace_Field(type->DoControlsVirtual, Stable_Do_Controls(type->DoControlsVirtual));
    Replace_Field(type->OverrideRemap, Stable_Byte_Table(type->OverrideRemap));
}

template <class T> static void Add_Objects(char const* name, TFixedIHeapClass<T>& heap)
{
    int count = heap.Count();
    Add_Block("Count", 0, &count, sizeof(count));
    for (int index = 0; index < heap.Count(); index++) {
        T* ptr = heap.Ptr(index);
        static char copy[sizeof(T)];
        memcpy(copy, (void const*)ptr, sizeof(T));
        Hide_Drawing_State((T*)copy);
        Hide_Layout_State((T*)copy);
        Hide_Vtable((T*)copy);
        Add_Block(name, heap.ID(ptr), copy, sizeof(T));
    }
    End_Section(name);
}

template <class T> static void Add_Types(char const* name, TFixedIHeapClass<T>& heap)
{
    for (int index = 0; index < heap.Count(); index++) {
        static char copy[sizeof(T)];
        memcpy(copy, (void const*)heap.Ptr(index), sizeof(T));
        Hide_Drawing_State((T*)copy);
        Hide_Layout_State((T*)copy);
        Hide_Vtable((T*)copy);
        Add_Block(name, index, copy, sizeof(T));
    }
    End_Section(name);
}

static void Add_Pointers(char const* name, int id, DynamicVectorClass<TriggerClass*>& list)
{
    for (int index = 0; index < list.Count(); index++) {
        Add_Block(name, id * 1000 + index, &list[index], sizeof(list[index]));
    }
}

static void Write_State(void)
{
    Hash = 14695981039346656037ull;
    IsDumping = DumpFile != NULL && Frame >= Config.DumpFrom && Frame <= Config.DumpTo;

    /*
    **	The heaps can move between scenarios, so find the regions again. The order is fixed.
    */
    Regions.clear();
    BlockCount = 0;
    IMAGE_NT_HEADERS const* nt = (IMAGE_NT_HEADERS const*)((char const*)&__ImageBase + __ImageBase.e_lfanew);
    Add_Region(&__ImageBase, nt->OptionalHeader.SizeOfImage, 1);
    Add_Region(&Map[(CELL)0], sizeof(CellClass) * MAP_CELL_TOTAL, sizeof(CellClass));
    Add_Heap(Aircraft);
    Add_Heap(Anims);
    Add_Heap(Buildings);
    Add_Heap(Bullets);
    Add_Heap(Factories);
    Add_Heap(Houses);
    Add_Heap(Infantry);
    Add_Heap(Overlays);
    Add_Heap(Smudges);
    Add_Heap(Teams);
    Add_Heap(TeamTypes);
    Add_Heap(Templates);
    Add_Heap(Terrains);
    Add_Heap(Triggers);
    Add_Heap(Units);
    Add_Heap(Vessels);
    Add_Heap(TriggerTypes);
    Add_Heap(HouseTypes);
    Add_Heap(BuildingTypes);
    Add_Heap(AircraftTypes);
    Add_Heap(InfantryTypes);
    Add_Heap(BulletTypes);
    Add_Heap(AnimTypes);
    Add_Heap(UnitTypes);
    Add_Heap(VesselTypes);
    Add_Heap(TemplateTypes);
    Add_Heap(TerrainTypes);
    Add_Heap(OverlayTypes);
    Add_Heap(SmudgeTypes);
    Add_Heap(Weapons);
    Add_Heap(Warheads);

    fprintf(ReportFile, "%d", Frame);

    Add_Block("Random", 0, &Scen.RandomNumber, sizeof(Scen.RandomNumber));
    End_Section("Random");
    Add_Block("Scen", 0, &Scen, sizeof(Scen));
    End_Section("Scen");
    for (CELL cell = 0; cell < MAP_CELL_TOTAL; cell++) {
        static char copy[sizeof(CellClass)];
        memcpy(copy, (void const*)&Map[cell], sizeof(copy));
        ((CellClass*)copy)->IsPlot = false;
        ((CellClass*)copy)->IsCursorHere = false;
        ((CellClass*)copy)->IsRadarCursor = false;
        Add_Block("Cell", cell, copy, sizeof(copy));
    }
    End_Section("Cell");
    Add_Objects("House", Houses);
    Add_Objects("TeamType", TeamTypes);
    Add_Objects("Team", Teams);
    Add_Objects("TriggerType", TriggerTypes);
    Add_Objects("Trigger", Triggers);
    Add_Objects("Aircraft", Aircraft);
    Add_Objects("Anim", Anims);
    Add_Objects("Building", Buildings);
    Add_Objects("Bullet", Bullets);
    Add_Objects("Infantry", Infantry);
    Add_Objects("Overlay", Overlays);
    Add_Objects("Smudge", Smudges);
    Add_Objects("Template", Templates);
    Add_Objects("Terrain", Terrains);
    Add_Objects("Unit", Units);
    Add_Objects("Factory", Factories);
    Add_Objects("Vessel", Vessels);

    for (int index = 0; index < Logic.Count(); index++) {
        Add_Block("Logic", index, &Logic[index], sizeof(Logic[index]));
    }
    for (int layer = 0; layer < LAYER_COUNT; layer++) {
        for (int index = 0; index < Map.Layer[layer].Count(); index++) {
            Add_Block("Layer", layer * 10000 + index, &Map.Layer[layer][index], sizeof(Map.Layer[layer][index]));
        }
    }
    Add_Pointers("MapTrigger", 0, MapTriggers);
    Add_Pointers("LogicTrigger", 0, LogicTriggers);
    for (int house = 0; house < HOUSE_COUNT; house++) {
        Add_Pointers("HouseTrigger", house, HouseTriggers[house]);
    }
    End_Section("Lists");

    Add_Block("Base", 0, &Base.House, sizeof(Base.House));
    for (int index = 0; index < Base.Nodes.Count(); index++) {
        Add_Block("BaseNode", index, &Base.Nodes[index], sizeof(Base.Nodes[index]));
    }
    Add_Block("Vortex", 0, &ChronalVortex, sizeof(ChronalVortex));

    /*
    **	The score has the real time that was played. That is not the same for two games.
    */
    static char score[sizeof(Score)];
    memcpy(score, (void const*)&Score, sizeof(Score));
    memset(score + ((char const*)&Score.RealTime - (char const*)&Score), 0, sizeof(Score.RealTime));
    Add_Block("Score", 0, score, sizeof(score));
    End_Section("Misc");

    /*
    **	Values that the simulation uses and that are not part of an object.
    */
    Add_Block("TeamForm", 0, TeamFormData, sizeof(TeamFormData));
    Add_Block("FormMove", 0, &FormMove, sizeof(FormMove));
    Add_Block("FormSpeed", 0, &FormSpeed, sizeof(FormSpeed));
    Add_Block("FormMaxSpeed", 0, &FormMaxSpeed, sizeof(FormMaxSpeed));
    Add_Block("TimeQuake", 0, &PendingTimeQuake, sizeof(PendingTimeQuake));
    Add_Block("QuakeCenter", 0, &TimeQuakeCenter, sizeof(TimeQuakeCenter));
    Add_Block("TanyaDead", 0, &IsTanyaDead, sizeof(IsTanyaDead));
    Add_Block("SaveTanya", 0, &SaveTanya, sizeof(SaveTanya));
    Add_Block("BuildLevel", 0, &BuildLevel, sizeof(BuildLevel));
    Add_Block("BuildPenalty", 0, &UnitBuildPenalty, sizeof(UnitBuildPenalty));
    Add_Block("Ants", 0, &AntsEnabled, sizeof(AntsEnabled));
    Add_Block("NewUnits", 0, &NewUnitsEnabled, sizeof(NewUnitsEnabled));
    Add_Block("SecretUnits", 0, &SecretUnitsEnabled, sizeof(SecretUnitsEnabled));
    Add_Block("SonarPulse", 0, &bAutoSonarPulse, sizeof(bAutoSonarPulse));
    Add_Block("Special", 0, &Special, sizeof(Special));
    Add_Block("SessionType", 0, &Session.Type, sizeof(Session.Type));
    Add_Block("MapSize", 0, &Map.MapCellX, sizeof(Map.MapCellX));
    Add_Block("MapSize", 1, &Map.MapCellY, sizeof(Map.MapCellY));
    Add_Block("MapSize", 2, &Map.MapCellWidth, sizeof(Map.MapCellWidth));
    Add_Block("MapSize", 3, &Map.MapCellHeight, sizeof(Map.MapCellHeight));
    Add_Block("TotalValue", 0, &Map.TotalValue, sizeof(Map.TotalValue));
    End_Section("Globals");
    static char mapcopy[sizeof(MapClass)];
    memcpy(mapcopy, (void const*)&Map, sizeof(mapcopy));
    Hide_Vtable((MapClass*)mapcopy);
    Hide_Vtable(&(((MapClass*)mapcopy)->*Member_Of(Map_Array_Member())));
    Add_Block("Map", 0, mapcopy, sizeof(mapcopy));
    End_Section("Map");

    /*
    **	The rules, and the types with the values that were read from them.
    */
    Add_Block("Rule", 0, &Rule, sizeof(Rule));
    Add_Block("Quake", 0, &QuakeUnitDamage, sizeof(QuakeUnitDamage));
    Add_Block("Quake", 1, &QuakeBuildingDamage, sizeof(QuakeBuildingDamage));
    Add_Block("Quake", 2, &QuakeInfantryDamage, sizeof(QuakeInfantryDamage));
    Add_Block("Quake", 3, &QuakeDelay, sizeof(QuakeDelay));
    Add_Block("MTankDistance", 0, &MTankDistance, sizeof(MTankDistance));
    Add_Block("CarrierDelay", 0, &CarrierLaunchDelay, sizeof(CarrierLaunchDelay));
    Add_Block("ChronoTank", 0, &ChronoTankDuration, sizeof(ChronoTankDuration));
    Add_Block("Engineer", 0, &EngineerDamage, sizeof(EngineerDamage));
    Add_Block("Engineer", 1, &EngineerCaptureLevel, sizeof(EngineerCaptureLevel));
    Add_Block("Mission", 0, MissionControl, sizeof(MissionControl));
    Add_Block("CrateShare", 0, CrateShares, sizeof(CrateShares[0]) * CRATE_COUNT);
    Add_Block("CrateAnim", 0, CrateAnims, sizeof(CrateAnims[0]) * CRATE_COUNT);
    Add_Block("CrateData", 0, CrateData, sizeof(CrateData[0]) * CRATE_COUNT);
    Add_Block("Ground", 0, Ground, sizeof(GroundType) * LAND_COUNT);
    for (int weapon = 0; weapon < WEAPON_COUNT; weapon++) {
        static char copy[sizeof(WeaponTypeClass)];
        memcpy(copy, (void const*)WeaponTypeClass::As_Pointer((WeaponType)weapon), sizeof(copy));
        Hide_Layout_State((WeaponTypeClass*)copy);
        Add_Block("Weapon", weapon, copy, sizeof(copy));
    }
    for (int warhead = 0; warhead < WARHEAD_COUNT; warhead++) {
        static char copy[sizeof(WarheadTypeClass)];
        memcpy(copy, (void const*)WarheadTypeClass::As_Pointer((WarheadType)warhead), sizeof(copy));
        Hide_Layout_State((WarheadTypeClass*)copy);
        Add_Block("Warhead", warhead, copy, sizeof(copy));
    }
    End_Section("Rules");
    Add_Types("HouseType", HouseTypes);
    Add_Types("BuildingType", BuildingTypes);
    Add_Types("AircraftType", AircraftTypes);
    Add_Types("InfantryType", InfantryTypes);
    Add_Types("BulletType", BulletTypes);
    Add_Types("AnimType", AnimTypes);
    Add_Types("UnitType", UnitTypes);
    Add_Types("VesselType", VesselTypes);
    Add_Types("TerrainType", TerrainTypes);
    Add_Types("OverlayType", OverlayTypes);
    Add_Types("SmudgeType", SmudgeTypes);

    /*
    **	The checksum that network games and replays use.
    */
    static GameChecksumClass checksum;
    fprintf(ReportFile, " sync=%08x", checksum.Compute());
    for (int section = 0; section < GameChecksumClass::SECTION_COUNT; section++) {
        fprintf(ReportFile, " sync.%s=%08x", GameChecksumClass::Section_Name(section), checksum.Section(section));
    }
    fprintf(ReportFile, "\n");
}

static CELL Random_Map_Cell(void)
{
    return XY_Cell(Map.MapCellX + 1 + Order_Random(max(Map.MapCellWidth - 2, 1)),
                   Map.MapCellY + 1 + Order_Random(max(Map.MapCellHeight - 2, 1)));
}

static TechnoClass* Random_Enemy(void)
{
    for (int attempt = 0; attempt < 12; attempt++) {
        TechnoClass* target = NULL;
        switch (Order_Random(4)) {
        case 0:
            target = Buildings.Count() ? Buildings.Ptr(Order_Random(Buildings.Count())) : NULL;
            break;
        case 1:
            target = Infantry.Count() ? Infantry.Ptr(Order_Random(Infantry.Count())) : NULL;
            break;
        case 2:
            target = Units.Count() ? Units.Ptr(Order_Random(Units.Count())) : NULL;
            break;
        default:
            target = Vessels.Count() ? Vessels.Ptr(Order_Random(Vessels.Count())) : NULL;
            break;
        }
        if (target != NULL && target->Strength > 0 && !target->IsInLimbo && !PlayerPtr->Is_Ally(target)) {
            return target;
        }
    }
    return NULL;
}

template <class T> static void Order_Objects(TFixedIHeapClass<T>& heap)
{
    for (int index = 0; index < heap.Count(); index++) {
        T* object = heap.Ptr(index);
        if (object->Owner() != PlayerPtr->Class->House || object->IsInLimbo || object->Strength <= 0) {
            continue;
        }
        Seed_Orders(Frame, object->As_Target());
        if (Order_Random(8) != 0) {
            continue;
        }

        TARGET cell = ::As_Target(Random_Map_Cell());
        if (object->What_Am_I() == RTTI_UNIT && *(UnitClass*)(ObjectClass*)object == UNIT_MCV) {
            OutList.Add(EventClass(TargetClass(object), MISSION_UNLOAD));
            continue;
        }

        TechnoClass* enemy = Random_Enemy();
        switch (Order_Random(8)) {
        case 0:
        case 1:
        case 2:
            Queue_Mission(TargetClass(object), MISSION_MOVE, TARGET_NONE, cell);
            break;
        case 3:
        case 4:
            if (enemy != NULL) {
                Queue_Mission(TargetClass(object), MISSION_ATTACK, enemy->As_Target(), TARGET_NONE);
            }
            break;
        case 5:
            /*
            **	The same event that a move of a team in formation gives.
            */
            OutList.Add(EventClass(TargetClass(object),
                                   MISSION_MOVE,
                                   TargetClass(TARGET_NONE),
                                   TargetClass(cell),
                                   object->Techno_Type_Class()->Speed,
                                   object->Techno_Type_Class()->MaxSpeed));
            break;
        case 6:
            Queue_Mission(TargetClass(object), MISSION_GUARD_AREA, TARGET_NONE, TARGET_NONE);
            break;
        default:
            Queue_Mission(TargetClass(object), MISSION_HUNT, TARGET_NONE, TARGET_NONE);
            break;
        }
    }
}

static void Order_Production(void)
{
    static const struct
    {
        RTTIType Type;
        int Count;
    } _kinds[] = {{RTTI_BUILDINGTYPE, STRUCT_COUNT},
                  {RTTI_INFANTRYTYPE, INFANTRY_COUNT},
                  {RTTI_UNITTYPE, UNIT_COUNT},
                  {RTTI_VESSELTYPE, VESSEL_COUNT},
                  {RTTI_AIRCRAFTTYPE, AIRCRAFT_COUNT}};

    for (int kind = 0; kind < ARRAY_SIZE(_kinds); kind++) {
        Seed_Orders(Frame, 1000 + kind);
        FactoryClass* factory = PlayerPtr->Fetch_Factory(_kinds[kind].Type);
        if (factory == NULL) {
            for (int attempt = 0; attempt < 20; attempt++) {
                int type = Order_Random(_kinds[kind].Count);
                if (PlayerPtr->Can_Build(Fetch_Techno_Type(_kinds[kind].Type, type), PlayerPtr->ActLike)) {
                    OutList.Add(EventClass(EventClass::PRODUCE, _kinds[kind].Type, type));
                    break;
                }
            }
        } else if (factory->Has_Completed() && factory->Get_Object() != NULL
                   && factory->Get_Object()->What_Am_I() == RTTI_BUILDING && Buildings.Count() > 0) {
            BuildingClass* building = (BuildingClass*)factory->Get_Object();
            for (int attempt = 0; attempt < 60; attempt++) {
                BuildingClass* near_to = Buildings.Ptr(Order_Random(Buildings.Count()));
                if (near_to->Owner() != PlayerPtr->Class->House || near_to->IsInLimbo) {
                    continue;
                }
                CELL cell = Coord_Cell(near_to->Center_Coord());
                cell = XY_Cell(Cell_X(cell) + Order_Random(9) - 4, Cell_Y(cell) + Order_Random(9) - 4);
                if (Map.In_Radar(cell) && building->Class->Legal_Placement(cell)
                    && Map.Passes_Proximity_Check(
                        building->Class, PlayerPtr->Class->House, building->Class->Occupy_List(true), cell)) {
                    OutList.Add(EventClass(EventClass::PLACE, RTTI_BUILDING, cell));
                    break;
                }
            }
        }
    }

    for (int special = SPC_FIRST; special < SPC_COUNT; special++) {
        Seed_Orders(Frame, 2000 + special);
        if (PlayerPtr->SuperWeapon[special].Is_Ready() && Order_Random(4) == 0) {
            TechnoClass* enemy = Random_Enemy();
            CELL cell = enemy != NULL ? Coord_Cell(enemy->Center_Coord()) : Random_Map_Cell();
            OutList.Add(EventClass(EventClass::SPECIAL_PLACE, special, cell));
        }
    }
}

static std::string Get_Setting(CCINIClass& ini, char const* entry)
{
    char buffer[260];
    ini.Get_String(SECTION, entry, "", buffer, sizeof(buffer));
    return buffer;
}

void SaveTestClass::Init(char const* filename)
{
    CCINIClass ini;
    RawFileClass file(filename);
    if (!ini.Load(file, false)) {
        fprintf(stderr, "savetest: cannot read %s\n", filename);
        exit(3);
    }

    Config.Scenario = Get_Setting(ini, "Scenario");
    Config.FirstScenario = Get_Setting(ini, "FirstScenario");
    Config.LoadAtStart = Get_Setting(ini, "LoadAtStart");
    Config.LoadName = Get_Setting(ini, "LoadName");
    Config.SavePrefix = Get_Setting(ini, "SavePrefix");
    Config.Report = Get_Setting(ini, "Report");
    Config.Dump = Get_Setting(ini, "Dump");
    Config.LoadFrame = ini.Get_Int(SECTION, "LoadFrame", -1);
    Config.SaveEvery = ini.Get_Int(SECTION, "SaveEvery", 0);
    Config.EndFrame = ini.Get_Int(SECTION, "EndFrame", 1000);
    Config.DumpFrom = ini.Get_Int(SECTION, "DumpFrom", 0);
    Config.DumpTo = ini.Get_Int(SECTION, "DumpTo", -1);
    Config.SeekFrom = ini.Get_Int(SECTION, "SeekFrom", -1);
    Config.SeekTo = ini.Get_Int(SECTION, "SeekTo", 0);
    Config.IsOrders = ini.Get_Bool(SECTION, "Orders", true);
    Config.IsRich = ini.Get_Bool(SECTION, "Rich", false);
    Config.IsClicking = ini.Get_Bool(SECTION, "Clicks", false);
    Config.SkirmishPlayers = ini.Get_Int(SECTION, "SkirmishPlayers", 0);
    CustomSeed = ini.Get_Int(SECTION, "Seed", 1234);

    ReportFile = fopen(Config.Report.c_str(), "w");
    if (ReportFile == NULL) {
        fprintf(stderr, "savetest: cannot write the report\n");
        exit(3);
    }
    if (!Config.Dump.empty()) {
        DumpFile = fopen(Config.Dump.c_str(), "wb");
    }
    IsActive = true;
}

void SaveTestClass::Finish(char const* reason)
{
    fprintf(ReportFile, "END %d %s\n", Frame, reason);
    fclose(ReportFile);
    if (DumpFile != NULL) {
        fclose(DumpFile);
    }
    Stop_Recording();
    fflush(NULL);
    TerminateProcess(GetCurrentProcess(), 0);
}

/*
**	What the skirmish dialog does.
*/
static void Setup_Skirmish(void)
{
    Session.Type = GAME_SKIRMISH;
    Session.Options.Bases = true;
    Session.Options.Credits = 10000;
    Session.Options.Tiberium = false;
    Session.Options.Goodies = true;
    Session.Options.UnitCount = 10;
    Session.Options.AIPlayers = 3;
    Session.NumPlayers = 1;
    Session.MaxPlayers = 4;
    if (Config.SkirmishPlayers > 0) {
        int players = Config.SkirmishPlayers > MAX_PLAYERS ? MAX_PLAYERS : Config.SkirmishPlayers;
        Session.Options.AIPlayers = players - 1;
        Session.MaxPlayers = players;
    }
    Special.IsTGrowth = Special.IsTSpread = false;
    Special.IsShadowGrow = false;
    Special.IsCaptureTheFlag = false;
    Scen.Difficulty = Scen.CDifficulty = DIFF_NORMAL;
    strcpy(Session.Handle, "Player");
    Session.House = HOUSE_GREECE;
    Session.ColorIdx = PCOLOR_GOLD;

    NodeNameType* who = new NodeNameType;
    memset((void*)who, 0, sizeof(*who));
    strcpy(who->Name, Session.Handle);
    who->Player.House = Session.House;
    who->Player.Color = Session.ColorIdx;
    who->Player.ProcessTime = -1;
    Clear_Vector(&Session.Players);
    Session.Players.Add(who);
}

/*
**	Things that a player does without giving orders. They must not change the game, or its checksum.
*/
template <class T> static void Click_Objects(TFixedIHeapClass<T>& heap)
{
    for (int index = 0; index < heap.Count(); index++) {
        T* object = heap.Ptr(index);
        if (object->IsInLimbo || object->Strength <= 0) {
            continue;
        }
        switch (rand() % 12) {
        case 0:
            object->Select();
            break;
        case 1:
            object->Unselect();
            break;
        case 2:
            object->Clicked_As_Target(PlayerPtr->Class->House);
            break;
        default:
            break;
        }
    }
}

static void Click(void)
{
    Click_Objects(Infantry);
    Click_Objects(Units);
    Click_Objects(Vessels);
    Click_Objects(Buildings);
    if (rand() % 4 == 0) {
        Handle_Team(rand() % 10, 2);
    }
    if (rand() % 4 == 0) {
        Handle_Team(rand() % 10, rand() % 2);
    }
    Map.Set_Tactical_Position(Cell_Coord(XY_Cell(Map.MapCellX + rand() % Map.MapCellWidth, Map.MapCellY + rand() % Map.MapCellHeight)));
}

bool SaveTestClass::Start(bool& gameloaded)
{
    Options.GameSpeed = 0;
    Options.AutoSaveReplays = false;
    IsPlayersReported = false;

    /*
    **	The spawner starts the network games, and a replay has its own settings.
    */
    if (Spawner.IsActive || Session.Play) {
        return true;
    }

    Session.Type = GAME_NORMAL;
    Scen.CarryOverMoney = 0;
    IsTanyaDead = false;
    SaveTanya = false;
    BuildLevel = 10;

    if (!Config.LoadAtStart.empty()) {
        if (!Load_Game(Config.LoadAtStart.c_str())) {
            Finish("LOADFAILED");
        }
        CurrentObject.Set_Active_Context(PlayerPtr->Class->House);
        gameloaded = true;
        IsLoaded = true;
        IsStateDue = true;
        return true;
    }
    std::string const& name = Config.FirstScenario.empty() || IsFirstPlayed ? Config.Scenario : Config.FirstScenario;
    Scen.Set_Scenario_Name(name.c_str());
    AntsEnabled = strnicmp(name.c_str(), "SCA", 3) == 0; // The menu does this.
    Scen.Scenario = atoi(name.substr(3, 2).c_str());
    if (strnicmp(name.c_str(), "SCM", 3) == 0) {
        Setup_Skirmish();
    }
    return true;
}

void SaveTestClass::Before_Frame(void)
{
    /*
    **	The state directly after a load has to be the state that was saved.
    */
    if (IsStateDue) {
        IsStateDue = false;
        Write_State();
    }
    if (Config.IsClicking && Frame > 5 && (Frame % 7) == 0) {
        srand(Frame * 31 + PlayerPtr->Class->House);
        Click();
    }
    if (Config.IsRich && Frame == 1) {
        PlayerPtr->Refund_Money(50000);
    }
    if (Config.IsOrders && Frame > 5 && (Frame % 10) == 0) {
        Order_Objects(Infantry);
        Order_Objects(Units);
        Order_Objects(Vessels);
        Order_Objects(Aircraft);
        Order_Production();
    }
}

/*
**	This is the point where the options dialog, with its save and load buttons, appears in a normal game.
*/
void SaveTestClass::After_Frame(void)
{
    if (!Config.LoadName.empty() && !IsLoaded && Frame == Config.LoadFrame) {
        IsLoaded = true;
        if (!Load_Game(Config.LoadName.c_str())) {
            Finish("LOADFAILED");
        }
        CurrentObject.Set_Active_Context(PlayerPtr->Class->House);
        fprintf(ReportFile, "LOADED %d\n", Frame);
        IsPlayersReported = false;
        IsStateDue = true;
        return;
    }

    /*
    **	Go back to the menu, which starts the next match.
    */
    if (!Config.FirstScenario.empty() && Config.LoadName.empty() && !IsFirstPlayed && Frame >= Config.LoadFrame) {
        IsFirstPlayed = true;
        fprintf(ReportFile, "LOADED %d\n", Frame);
        GameActive = false;
        return;
    }
    if (!GameActive) {
        return;
    }
    if (!IsPlayersReported) {
        IsPlayersReported = true;
        int humans = 0;
        int active = 0;
        int players = 0;
        for (int index = 0; index < Houses.Count(); index++) {
            HouseClass* house = Houses.Ptr(index);
            if (house->IsHuman) {
                humans++;
            }
            if (house->IsActive) {
                active++;
            }
            if (house->IsHuman || (house->IsStarted && !house->IsDefeated)) {
                players++;
            }
        }
        fprintf(ReportFile, "PLAYERS session=%d ai=%d players=%d houses=%d human=%d active=%d\n",
                Session.NumPlayers, Session.Options.AIPlayers, players, Houses.Count(), humans, active);
    }
    Write_State();
#ifndef REMASTER_BUILD
    if (Session.Play && Frame == Config.SeekFrom) {
        Config.SeekFrom = -1;
        fprintf(ReportFile, "LOADED %d\n", Frame);
        Seek_Replay(Config.SeekTo);
        return;
    }
#endif
    if (Config.SaveEvery > 0 && Frame % Config.SaveEvery == 0) {
        std::string name = Config.SavePrefix + std::to_string(Frame) + ".sav";
        if (!Save_Game(name.c_str(), "Savegame test")) {
            Finish("SAVEFAILED");
        }
    }
    if (Frame >= Config.EndFrame) {
        Finish("OK");
    }
}

#endif
