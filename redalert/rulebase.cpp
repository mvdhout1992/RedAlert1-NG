// RedAlert1-NG
//
// This program is free software: you can redistribute it and/or modify it under the terms of the GNU
// General Public License as published by the Free Software Foundation, either version 3 of the License,
// or (at your option) any later version.

#include "function.h"
#include "rulebase.h"

#include <vector>

extern int NameIDOverride[25];

/*
**	A copy of memory that is written back later.
*/
struct SavedBlockType
{
    void* Address;
    std::vector<char> Data;
};

static std::vector<SavedBlockType> Defaults;

static void Keep(void* address, size_t size)
{
    SavedBlockType block;
    block.Address = address;
    block.Data.assign((char const*)address, (char const*)address + size);
    Defaults.push_back(block);
}

template <class T> static void Keep_Types(TFixedIHeapClass<T>& heap)
{
    for (int index = 0; index < heap.Count(); index++) {
        Keep(heap.Ptr(index), sizeof(T));
    }
}

/*
**	The graphics of a type belong to the loaded theater, so those stay as they are.
*/
struct GraphicsType
{
    ObjectTypeClass* Type;
    void const* ImageData;
    void const* RadarIcon;
    Rect* DimensionData;
};

struct TechnoGraphicsType
{
    TechnoTypeClass* Type;
    void const* CameoData;
};

static std::vector<GraphicsType> Graphics;
static std::vector<TechnoGraphicsType> TechnoGraphics;

struct BuildingGraphicsType
{
    BuildingTypeClass* Type;
    void const* BuildupData;
    char Anims[sizeof(BuildingTypeClass::Anims)]; // Has the length of the theater's buildup.
};

static std::vector<BuildingGraphicsType> BuildingGraphics;

template <class T> static void Keep_Object_Graphics(TFixedIHeapClass<T>& heap)
{
    for (int index = 0; index < heap.Count(); index++) {
        ObjectTypeClass* type = heap.Ptr(index);
        GraphicsType graphics = {type, type->ImageData, type->RadarIcon, type->DimensionData};
        Graphics.push_back(graphics);
    }
}

template <class T> static void Keep_Techno_Graphics(TFixedIHeapClass<T>& heap)
{
    Keep_Object_Graphics(heap);
    for (int index = 0; index < heap.Count(); index++) {
        TechnoTypeClass* type = heap.Ptr(index);
        TechnoGraphicsType graphics = {type, type->CameoData};
        TechnoGraphics.push_back(graphics);
    }
}

static void Keep_Graphics(void)
{
    Graphics.clear();
    TechnoGraphics.clear();
    BuildingGraphics.clear();
    Keep_Object_Graphics(BulletTypes);
    Keep_Techno_Graphics(UnitTypes);
    Keep_Techno_Graphics(InfantryTypes);
    Keep_Techno_Graphics(VesselTypes);
    Keep_Techno_Graphics(AircraftTypes);
    Keep_Techno_Graphics(BuildingTypes);
    for (int index = 0; index < BuildingTypes.Count(); index++) {
        BuildingGraphicsType graphics;
        graphics.Type = BuildingTypes.Ptr(index);
        graphics.BuildupData = graphics.Type->Get_Buildup_Data();
        memcpy(graphics.Anims, (void const*)graphics.Type->Anims, sizeof(graphics.Anims));
        BuildingGraphics.push_back(graphics);
    }
}

static void Restore_Graphics(void)
{
    for (size_t index = 0; index < Graphics.size(); index++) {
        ObjectTypeClass* type = Graphics[index].Type;
        ((void const*&)type->ImageData) = Graphics[index].ImageData;
        ((void const*&)type->RadarIcon) = Graphics[index].RadarIcon;
        type->DimensionData = Graphics[index].DimensionData;
    }
    for (size_t index = 0; index < TechnoGraphics.size(); index++) {
        ((void const*&)TechnoGraphics[index].Type->CameoData) = TechnoGraphics[index].CameoData;
    }
    for (size_t index = 0; index < BuildingGraphics.size(); index++) {
        BuildingGraphicsType const& graphics = BuildingGraphics[index];
        graphics.Type->Set_Buildup_Data(graphics.BuildupData);
        memcpy((void*)graphics.Type->Anims, graphics.Anims, sizeof(graphics.Anims));
    }
}

void Save_Rule_Defaults(void)
{
    if (!Defaults.empty()) {
        return;
    }

    Keep(&Rule, sizeof(Rule));
    Keep(Ground, sizeof(GroundType) * LAND_COUNT);
    Keep(MissionControl, sizeof(MissionControlClass) * MISSION_COUNT);
    Theme.Keep_Theme_Data(Keep);
    Keep(CrateShares, sizeof(CrateShares[0]) * CRATE_COUNT);
    Keep(CrateAnims, sizeof(CrateAnims[0]) * CRATE_COUNT);
    Keep(CrateData, sizeof(CrateData[0]) * CRATE_COUNT);
#ifdef FIXIT_CSII
    Keep(&MTankDistance, sizeof(MTankDistance));
    Keep(&QuakeUnitDamage, sizeof(QuakeUnitDamage));
    Keep(&QuakeBuildingDamage, sizeof(QuakeBuildingDamage));
    Keep(&QuakeInfantryDamage, sizeof(QuakeInfantryDamage));
    Keep(&QuakeDelay, sizeof(QuakeDelay));
    Keep(&ChronoTankDuration, sizeof(ChronoTankDuration));
#ifdef FIXIT_CARRIER
    Keep(&CarrierLaunchDelay, sizeof(CarrierLaunchDelay));
#endif
#ifdef FIXIT_ENGINEER
    Keep(&EngineerDamage, sizeof(EngineerDamage));
    Keep(&EngineerCaptureLevel, sizeof(EngineerCaptureLevel));
#endif
#endif
    for (int index = 0; index < WARHEAD_COUNT; index++) {
        Keep(WarheadTypeClass::As_Pointer((WarheadType)index), sizeof(WarheadTypeClass));
    }
    for (int index = 0; index < WEAPON_COUNT; index++) {
        Keep(WeaponTypeClass::As_Pointer((WeaponType)index), sizeof(WeaponTypeClass));
    }
    Keep_Types(BulletTypes);
    Keep_Types(UnitTypes);
    Keep_Types(InfantryTypes);
    Keep_Types(VesselTypes);
    Keep_Types(AircraftTypes);
    Keep_Types(BuildingTypes);
    Keep_Types(HouseTypes);
}

static void Restore_Rule_Defaults(void)
{
    Save_Rule_Defaults();
    Keep_Graphics();

    /*
    **	The remastered game sets these itself; they do not come from a rules file.
    */
    bool is_smart_defense = Rule.IsSmartDefense;
    auto health_bar_mode = Rule.HealthBarDisplayMode;
    auto resource_bar_mode = Rule.ResourceBarDisplayMode;

    for (size_t index = 0; index < Defaults.size(); index++) {
        memcpy(Defaults[index].Address, Defaults[index].Data.data(), Defaults[index].Data.size());
    }

    if (RunningAsDLL) {
        Rule.IsSmartDefense = is_smart_defense;
    }
    Rule.HealthBarDisplayMode = health_bar_mode;
    Rule.ResourceBarDisplayMode = resource_bar_mode;
    Restore_Graphics();
}

void Read_Rules(CCINIClass& ini)
{
    Rule.General(ini);
    Rule.Recharge(ini);
    Rule.AI(ini);
    Rule.Powerups(ini);
    Rule.Land_Types(ini);
    Rule.Themes(ini);
    Rule.IQ(ini);
    Rule.Objects(ini);
    Rule.Difficulty(ini);
}

void Read_Scenario_Rules(CCINIClass& ini)
{
    Restore_Rule_Defaults();

#ifdef FIXIT_NAME_OVERRIDE
    for (int index = 0; index < ARRAY_SIZE(NameOverride); index++) {
        if (NameOverride[index] != NULL)
            free((void*)NameOverride[index]);
        NameOverride[index] = NULL;
        NameIDOverride[index] = 0;
    }
#endif

#ifdef FIXIT_ANTS
    WeaponTypeClass::As_Pointer(WEAPON_FLAMER)->Sound = VOC_NONE;
    InfantryTypeClass::As_Reference(INFANTRY_THIEF).IsDoubleOwned = false;
    InfantryTypeClass::As_Reference(INFANTRY_E4).IsDoubleOwned = false;
    InfantryTypeClass::As_Reference(INFANTRY_SPY).PrimaryWeapon = NULL;
    InfantryTypeClass::As_Reference(INFANTRY_SPY).SecondaryWeapon = NULL;
    InfantryTypeClass::As_Reference(INFANTRY_GENERAL).IsBomber = false;
    UnitTypeClass::As_Reference(UNIT_HARVESTER).IsExploding = false;
    UnitTypeClass::As_Reference(UNIT_ANT1).Level = -1;
    UnitTypeClass::As_Reference(UNIT_ANT2).Level = -1;
    UnitTypeClass::As_Reference(UNIT_ANT3).Level = -1;
    BuildingTypeClass::As_Reference(STRUCT_QUEEN).Level = -1;
    BuildingTypeClass::As_Reference(STRUCT_LARVA1).Level = -1;
    BuildingTypeClass::As_Reference(STRUCT_LARVA2).Level = -1;
#endif

    /*
    **	The rules files normally do not have this setting, so clear the value of the
    **	previous scenario.
    */
    Rule.IsFixAIAlly = false;

#ifdef FIXIT_CSII
    /*
    **	Only the rules and the scenario decide this in a mission. In other games it was set before.
    */
    if (Session.Type == GAME_NORMAL) {
        NewUnitsEnabled = SecretUnitsEnabled = false;
    }
#endif

    /*
    **	A replay can have rules with other maximums, which the heaps have been changed to.
    */
    Rule.Object_Maximums(RuleINI);
    Rule.Object_Maximums(AftermathINI);

    Read_Rules(RuleINI);
#ifdef FIXIT_CSII //	checked - ajw 9/28/98 - Except does this _change_ any rules, or just add to them? - Just adds.
    Read_Rules(AftermathINI);
#endif

    /*
    **	For civilians, remove the graphics name override from the base rules (can still be overridden in
    *scenario-specific INI).
    */
    for (int iindex = 0; iindex < InfantryTypes.Count(); iindex++) {
        InfantryTypeClass* itype = InfantryTypes.Ptr(iindex);
        if (itype->IsCivilian) {
            itype->GraphicName[0] = '\0';
        }
    }

    /*
    **	Override any rules values specified in this
    **	particular scenario file.
    */
    Read_Rules(ini);

    /*
    **	Corrections for missions of the original game.
    */
    if (_stricmp(Scen.ScenarioName, "scu42ea.ini") == 0) {
        BuildingTypeClass::As_Reference(STRUCT_PILLBOX).IsCaptureable = false;
    }

    if ((_stricmp(Scen.ScenarioName, "scu35ea.ini") == 0) || (_stricmp(Scen.ScenarioName, "scu47ea.ini") == 0)) {
        WeaponTypeClass::As_Pointer(Weapon_From_Name("Sniper"))->Burst = 2;
    }

    /*
    **	- Use ore growth and spread values from the special settings.
    */
    if (Session.Type != GAME_NORMAL) {
        Rule.IsTGrowth = Special.IsTGrowth;
        Rule.IsTSpread = Special.IsTSpread;
    }
}
