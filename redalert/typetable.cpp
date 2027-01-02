// RedAlert1-NG
//
// This program is free software: you can redistribute it and/or modify it under the terms of the GNU
// General Public License as published by the Free Software Foundation, either version 3 of the License,
// or (at your option) any later version.

#include "function.h"
#include "typetable.h"
#include "spawner.h"
#include "common/shapipe.h"

/*
**	Receives the name and the value of every rule. Writes them to a file, or computes the checksum.
*/
class TypeTableClass
{
public:
    /*
    **	Without a file, only the checksum is computed.
    */
    TypeTableClass(FILE* file)
        : File(file)
    {
    }

    /*
    **	Is this for comparing the rules of the players?
    */
    bool Is_Comparing(void) const
    {
        return (File == NULL);
    }

    unsigned int Checksum(void) const
    {
        return ((unsigned int)CRC());
    }

    void Section(char const* name)
    {
        char line[256];
        snprintf(line, sizeof(line), "\n[%s]\n", name);
        Line(line, true);
    }

    /*
    **	The number of a type is its position in the list, which maps and network messages use.
    */
    void Type(char const* kind, char const* name, int id)
    {
        Section(name);
        Add("Type", kind);
        Add("Number", id);
    }

    /*
    **	Add a value that changes the game.
    */
    void Add(char const* key, int value)
    {
        Entry(key, value, true);
    }
    void Add(char const* key, fixed const& value)
    {
        Entry(key, value, true);
    }
    void Add(char const* key, char const* value)
    {
        Entry(key, value, true);
    }

    /*
    **	Show a value that the players don't need to have in common.
    */
    void Show(char const* key, int value)
    {
        Entry(key, value, false);
    }
    void Show(char const* key, fixed const& value)
    {
        Entry(key, value, false);
    }
    void Show(char const* key, char const* value)
    {
        Entry(key, value, false);
    }

private:
    void Entry(char const* key, int value, bool is_compared)
    {
        char text[32];
        snprintf(text, sizeof(text), "%d", value);
        Entry(key, text, is_compared);
    }

    /*
    **	Five decimals are enough to tell all values apart.
    */
    void Entry(char const* key, fixed const& value, bool is_compared)
    {
        unsigned int raw;
        static_assert(sizeof(raw) == sizeof(value), "a fixed point number is 32 bits");
        memcpy(&raw, (void const*)&value, sizeof(raw));

        char text[32];
        unsigned int decimals = (unsigned int)(((unsigned long long)(raw & 0xFFFF) * 100000 + 0x8000) >> 16);
        snprintf(text, sizeof(text), "%u.%05u", raw >> 16, decimals);
        Entry(key, text, is_compared);
    }

    void Entry(char const* key, char const* value, bool is_compared)
    {
        char line[256];
        snprintf(line, sizeof(line), "%s=%s\n", key, value != NULL ? value : "none");
        Line(line, is_compared);
    }

    void Line(char const* line, bool is_compared)
    {
        if (is_compared) {
            CRC(line, strlen(line));
        }
        if (File != NULL) {
            fputs(line, File);
        }
    }

    FILE* File;
    CRCEngine CRC;
};

/*
**	Players without the Aftermath expansion can play with those who have it, if the game doesn't use the
**	Aftermath units. They don't have the rules of these units then, so those can't be compared.
*/
static bool Is_Ignored(TypeTableClass const& table, int id, int original_count)
{
#ifdef FIXIT_CSII
    return (table.Is_Comparing() && !NewUnitsEnabled && id >= original_count);
#else
    return (false);
#endif
}

static char const* Unit_Name(UnitType type)
{
    return (type != UNIT_NONE ? UnitTypeClass::As_Reference(type).Name() : NULL);
}

static char const* Weapon_Name(WeaponTypeClass const* weapon)
{
    return (weapon != NULL ? weapon->Name() : NULL);
}

static char const* Anim_Name(AnimType type)
{
    return (type != ANIM_NONE ? AnimTypeClass::As_Reference(type).Name() : NULL);
}

static void Add_Difficulty(TypeTableClass& table, char const* name, DifficultyClass const& difficulty)
{
    table.Section(name);
    table.Add("FirePower", difficulty.FirepowerBias);
    table.Add("Groundspeed", difficulty.GroundspeedBias);
    table.Add("Airspeed", difficulty.AirspeedBias);
    table.Add("Armor", difficulty.ArmorBias);
    table.Add("ROF", difficulty.ROFBias);
    table.Add("Cost", difficulty.CostBias);
    table.Add("BuildTime", difficulty.BuildSpeedBias);
    table.Add("RepairDelay", difficulty.RepairDelay);
    table.Add("BuildDelay", difficulty.BuildDelay);
    table.Add("BuildSlowdown", (int)difficulty.IsBuildSlowdown);
    table.Add("DestroyWalls", (int)difficulty.IsWallDestroyer);
    table.Add("ContentScan", (int)difficulty.IsContentScan);
}

static void Add_Rules(TypeTableClass& table)
{
    table.Section("General");
    table.Add("TurboBoost", Rule.TurboBoost);
    table.Add("BadgerBombCount", Rule.BadgerBombCount);
    table.Show("CurleyShuffle", (int)Rule.IsCurleyShuffle);
    table.Show("FlashLowPower", (int)Rule.IsFlashLowPower);
    table.Add("ChronoKillCargo", (int)Rule.IsChronoKill);
    table.Add("ChronoDuration", Rule.ChronoDuration);
    table.Add("FineDiffControl", (int)Rule.IsFineDifficulty);
    table.Add("WaterCrateChance", Rule.WaterCrateChance);
    table.Add("SoloCrateMoney", Rule.SoloCrateMoney);
    table.Add("ParabombTech", Rule.ParaBombTechLevel);
    table.Add("GPSTechLevel", Rule.GPSTechLevel);
    table.Add("UnitCrateType", Unit_Name(Rule.UnitCrateType));
    table.Add("OreExplosive", (int)Rule.IsExplosiveHarvester);
    table.Add("GapRegenInterval", Rule.GapRegenInterval);
    table.Add("TeamDelay", Rule.TeamDelay);
    table.Add("SubmergeDelay", Rule.CloakDelay);
    table.Add("GameSpeedBias", Rule.GameSpeedBias);
    table.Add("BaseBias", Rule.NervousBias);
    table.Add("ExpSpread", Rule.ExplosionSpread);
    table.Add("FireSupress", (int)Rule.SupressRadius);
    table.Add("ParaTech", Rule.ParaInfantryTechLevel);
    table.Add("SpyPlaneTech", Rule.SpyPlaneTechLevel);
    table.Add("SilverCrate", CrateNames[Rule.SilverCrate]);
    table.Add("WoodCrate", CrateNames[Rule.WoodCrate]);
    table.Add("WaterCrate", CrateNames[Rule.WaterCrate]);
    table.Add("CrateMinimum", Rule.CrateMinimum);
    table.Add("CrateMaximum", Rule.CrateMaximum);
    table.Add("PlayerScatter", (int)Rule.IsScatter);
    table.Add("PlayerReturnFire", (int)Rule.IsSmartDefense);
    table.Add("PlayerAutoCrush", (int)Rule.IsAutoCrush);
    table.Show("NamedCivilians", (int)Rule.IsNamed);
    table.Add("OreGrows", (int)Rule.IsTGrowth);
    table.Add("OreSpreads", (int)Rule.IsTSpread);
    table.Add("MineAware", (int)Rule.IsMineAware);
    table.Add("TreeTargeting", (int)Rule.IsTreeTarget);
    table.Add("SeparateAircraft", (int)Rule.IsSeparate);
    table.Add("DropZoneRadius", (int)Rule.DropZoneRadius);
    table.Add("SavourDelay", Rule.SavourDelay);
    table.Add("AVMineDamage", Rule.AVMineDamage);
    table.Add("APMineDamage", Rule.APMineDamage);
    table.Add("BaseDefenseDelay", Rule.BaseDefenseDelay);
    table.Add("SuspendPriority", Rule.SuspendPriority);
    table.Add("SuspendDelay", Rule.SuspendDelay);
    table.Add("SurvivorRate", Rule.SurvivorFraction);
    table.Add("RadarJamRadius", (int)Rule.RadarJamRadius);
    table.Add("ReloadRate", Rule.ReloadRate);
    table.Add("IdleActionFrequency", Rule.RandomAnimateTime);
    table.Add("BuildupTime", Rule.BuildupTime);
    table.Add("OreTruckRate", Rule.OreDumpRate);
    table.Add("AtomDamage", Rule.AtomDamage);
    table.Add("BailCount", Rule.BailCount);
    table.Add("BallisticScatter", (int)Rule.BallisticScatter);
    table.Add("BridgeStrength", Rule.BridgeStrength);
    table.Add("BuildSpeed", Rule.BuildSpeedBias);
    table.Add("ConditionRed", Rule.ConditionRed);
    table.Add("ConditionYellow", Rule.ConditionYellow);
    table.Add("CrateRadius", (int)Rule.CrateRadius);
    table.Add("Crush", (int)Rule.CrushDistance);
    table.Add("DamageDelay", Rule.DamageDelay);
    table.Add("GapRadius", Rule.GapShroudRadius);
    table.Add("GemValue", Rule.GemValue);
    table.Add("GoldValue", Rule.GoldValue);
    table.Add("ParabombsInMultiplayer", (int)Rule.IsParabombsInMultiplayer);
    table.Add("Gravity", Rule.Gravity);
    table.Add("GrowthRate", Rule.GrowthRate);
    table.Add("HomingScatter", (int)Rule.HomingScatter);
    table.Add("Incoming", (int)Rule.Incoming);
    table.Add("IronCurtain", Rule.IronCurtainDuration);
    table.Add("AllyReveal", (int)Rule.IsAllyReveal);
    table.Add("MCVUndeploy", (int)Rule.IsMCVDeploy);
    table.Add("MaxDamage", Rule.MaxDamage);
    table.Add("MinDamage", Rule.MinDamage);
    table.Add("ProneDamage", Rule.ProneDamageBias);
    table.Add("QuakeDamage", Rule.QuakeDamagePercent);
    table.Add("QuakeChance", Rule.QuakeChance);
    table.Add("RefundPercent", Rule.RefundPercent);
    table.Add("RepairPercent", Rule.RepairPercent);
    table.Add("RepairStep", Rule.RepairStep);
    table.Add("URepairPercent", Rule.URepairPercent);
    table.Add("URepairStep", Rule.URepairStep);
    table.Add("RepairRate", Rule.RepairRate);
    table.Add("ShroudRate", Rule.ShroudRate);
    table.Show("SpeakDelay", Rule.SpeakDelay);
    table.Add("Stray", (int)Rule.StrayDistance);
    table.Add("CloseEnough", (int)Rule.CloseEnoughDistance);
    table.Show("TimerWarning", Rule.TimerWarning);
    table.Show("MovieTime", Rule.MovieTime);
    table.Add("C4Delay", Rule.C4Delay);
    table.Add("ChronoTechLevel", Rule.ChronoTechLevel);
    table.Add("CrateRegen", Rule.CrateTime);
    table.Add("VortexRange", (int)Rule.VortexRange);
    table.Add("VortexSpeed", Rule.VortexSpeed);
    table.Add("VortexDamage", Rule.VortexDamage);
    table.Add("VortexChance", Rule.VortexChance);

    table.Section("Basic");
    table.Add("HarvestClosestGems", (int)Rule.IsHarvestClosest);

    table.Section("MultiplayerDefaults");
    table.Show("Money", Rule.MPDefaultMoney);
    table.Show("MaxMoney", Rule.MPMaxMoney);
    table.Show("ShadowGrow", (int)Rule.IsMPShadowGrow);
    table.Show("Bases", (int)Rule.IsMPBasesOn);
    table.Show("OreGrows", (int)Rule.IsMPTiberiumGrow);
    table.Show("Crates", (int)Rule.IsMPCrates);
    table.Show("CaptureTheFlag", (int)Rule.IsMPCaptureTheFlag);

    table.Section("Recharge");
    table.Add("Sonar", Rule.SonarTime);
    table.Add("Chrono", Rule.ChronoTime);
    table.Add("ParaBomb", Rule.ParaBombTime);
    table.Add("Paratrooper", Rule.ParaInfantryTime);
    table.Add("SpyPlane", Rule.SpyTime);
    table.Add("IronCurtain", Rule.IronCurtainTime);
    table.Add("GPS", Rule.GPSTime);
    table.Add("Nuke", Rule.NukeTime);

    table.Section("AI");
    table.Add("AttackInterval", Rule.AttackInterval);
    table.Add("AttackDelay", Rule.AttackDelay);
    table.Add("PatrolScan", Rule.PatrolTime);
    table.Add("CreditReserve", Rule.RepairThreshhold);
    table.Add("PathDelay", Rule.PathDelay);
    table.Add("OreNearScan", (int)Rule.TiberiumShortScan);
    table.Add("OreFarScan", (int)Rule.TiberiumLongScan);
    table.Add("AutocreateTime", Rule.AutocreateTime);
    table.Add("InfantryReserve", Rule.InfantryReserve);
    table.Add("InfantryBaseMult", Rule.InfantryBaseMult);
    table.Add("PowerSurplus", Rule.PowerSurplus);
    table.Add("BaseSizeAdd", Rule.BaseSizeAdd);
    table.Add("RefineryRatio", Rule.RefineryRatio);
    table.Add("RefineryLimit", Rule.RefineryLimit);
    table.Add("BarracksRatio", Rule.BarracksRatio);
    table.Add("BarracksLimit", Rule.BarracksLimit);
    table.Add("WarRatio", Rule.WarRatio);
    table.Add("WarLimit", Rule.WarLimit);
    table.Add("DefenseRatio", Rule.DefenseRatio);
    table.Add("DefenseLimit", Rule.DefenseLimit);
    table.Add("AARatio", Rule.AARatio);
    table.Add("AALimit", Rule.AALimit);
    table.Add("TeslaRatio", Rule.TeslaRatio);
    table.Add("TeslaLimit", Rule.TeslaLimit);
    table.Add("HelipadRatio", Rule.HelipadRatio);
    table.Add("HelipadLimit", Rule.HelipadLimit);
    table.Add("AirstripRatio", Rule.AirstripRatio);
    table.Add("AirstripLimit", Rule.AirstripLimit);
    table.Add("CompEasyBonus", (int)Rule.IsCompEasyBonus);
    table.Add("Paranoid", (int)Rule.IsComputerParanoid);
    table.Add("FixAIAlly", (int)Rule.IsFixAIAlly);
    table.Add("RemoveAITechupCheck", (int)Rule.IsNoAirThreatCheck);
    table.Add("FixAISendingTanksTopLeft", (int)Rule.IsFixTopLeft);
    table.Add("EasyAIGoldValue", Rule.AIGoldValue[DIFF_EASY]);
    table.Add("EasyAIGemValue", Rule.AIGemValue[DIFF_EASY]);
    table.Add("NormalAIGoldValue", Rule.AIGoldValue[DIFF_NORMAL]);
    table.Add("NormalAIGemValue", Rule.AIGemValue[DIFF_NORMAL]);
    table.Add("HardAIGoldValue", Rule.AIGoldValue[DIFF_HARD]);
    table.Add("HardAIGemValue", Rule.AIGemValue[DIFF_HARD]);
    table.Add("PowerEmergency", Rule.PowerEmergencyFraction);

    table.Section("IQ");
    table.Add("MaxIQLevels", Rule.MaxIQ);
    table.Add("SuperWeapons", Rule.IQSuperWeapons);
    table.Add("Production", Rule.IQProduction);
    table.Add("GuardArea", Rule.IQGuardArea);
    table.Add("RepairSell", Rule.IQRepairSell);
    table.Add("AutoCrush", Rule.IQCrush);
    table.Add("Scatter", Rule.IQScatter);
    table.Add("ContentScan", Rule.IQContentScan);
    table.Add("Aircraft", Rule.IQAircraft);
    table.Add("Harvester", Rule.IQHarvester);
    table.Add("SellBack", Rule.IQSellBack);

    table.Section("Maximums");
    table.Show("Players", Rule.MaxPlayers);
    table.Add("Aircraft", Rule.AircraftMax);
    table.Add("Anim", Rule.AnimMax);
    table.Add("Building", Rule.BuildingMax);
    table.Add("Bullet", Rule.BulletMax);
    table.Add("Factory", Rule.FactoryMax);
    table.Add("Infantry", Rule.InfantryMax);
    table.Add("Overlay", Rule.OverlayMax);
    table.Add("Smudge", Rule.SmudgeMax);
    table.Add("Team", Rule.TeamMax);
    table.Add("TeamType", Rule.TeamTypeMax);
    table.Add("Template", Rule.TemplateMax);
    table.Add("Terrain", Rule.TerrainMax);
    table.Add("Trigger", Rule.TriggerMax);
    table.Add("Unit", Rule.UnitMax);
    table.Add("Vessel", Rule.VesselMax);
    table.Add("Projectile", Rule.ProjectileMax);
    table.Add("Weapon", Rule.WeaponMax);
    table.Add("Warhead", Rule.WarheadMax);
    table.Add("TrigType", Rule.TrigTypeMax);

    table.Section("Aftermath");
#ifdef FIXIT_CSII
    table.Add("NewUnitsEnabled", (int)NewUnitsEnabled);
    table.Add("AftermathFastBuildSpeed", (int)Rule.IsAftermathFastBuild);
    table.Add("EngineerDamage", EngineerDamage);
    table.Add("EngineerCaptureLevel", EngineerCaptureLevel);
    if (!Is_Ignored(table, 1, 1)) {
        table.Add("MTankDistance", MTankDistance);
        table.Add("QuakeUnitDamage", QuakeUnitDamage);
        table.Add("QuakeBuildingDamage", QuakeBuildingDamage);
        table.Add("QuakeInfantryDamage", QuakeInfantryDamage);
        table.Add("QuakeDelay", QuakeDelay);
        table.Add("ChronoTankDuration", ChronoTankDuration);
        table.Add("CarrierLaunchDelay", CarrierLaunchDelay);
    }
#endif

    Add_Difficulty(table, "Easy", Rule.Diff[DIFF_EASY]);
    Add_Difficulty(table, "Normal", Rule.Diff[DIFF_NORMAL]);
    Add_Difficulty(table, "Difficult", Rule.Diff[DIFF_HARD]);

    for (LandType land = LAND_FIRST; land < LAND_COUNT; land++) {
        static char const* _lands[LAND_COUNT] = {
            "Clear", "Road", "Water", "Rock", "Wall", "Ore", "Beach", "Rough", "River"};
        table.Section(_lands[land]);
        table.Add("Foot", Ground[land].Cost[SPEED_FOOT]);
        table.Add("Track", Ground[land].Cost[SPEED_TRACK]);
        table.Add("Wheel", Ground[land].Cost[SPEED_WHEEL]);
        table.Add("Float", Ground[land].Cost[SPEED_FLOAT]);
        table.Add("Buildable", (int)Ground[land].Build);
    }

    table.Section("Powerups");
    for (CrateType crate = CRATE_FIRST; crate < CRATE_COUNT; crate++) {
        char text[64];
        snprintf(text,
                 sizeof(text),
                 "%d,%s,%d",
                 CrateShares[crate],
                 CrateAnims[crate] != ANIM_NONE ? Anim_Name(CrateAnims[crate]) : "none",
                 CrateData[crate]);
        table.Add(CrateNames[crate], text);
    }

    for (MissionType mission = MISSION_FIRST; mission < MISSION_COUNT; mission++) {
        MissionControlClass const& control = MissionControl[mission];
        table.Type("Mission", MissionClass::Mission_Name(mission), mission);
        table.Add("NoThreat", (int)control.IsNoThreat);
        table.Add("Zombie", (int)control.IsZombie);
        table.Add("Recruitable", (int)control.IsRecruitable);
        table.Add("Paralyzed", (int)control.IsParalyzed);
        table.Add("Retaliate", (int)control.IsRetaliate);
        table.Add("Scatter", (int)control.IsScatter);
        table.Add("Rate", control.Rate);
        table.Add("AARate", control.AARate);
    }
}

static void Add_Houses(TypeTableClass& table)
{
    for (int index = 0; index < HouseTypes.Count(); index++) {
        HouseTypeClass const& type = *HouseTypes.Ptr(index);
        table.Type("House", type.Name(), index);
        table.Add("Firepower", type.FirepowerBias);
        table.Add("Groundspeed", type.GroundspeedBias);
        table.Add("Airspeed", type.AirspeedBias);
        table.Add("Armor", type.ArmorBias);
        table.Add("ROF", type.ROFBias);
        table.Add("Cost", type.CostBias);
        table.Add("BuildTime", type.BuildSpeedBias);
    }
}

static void Add_Weapons(TypeTableClass& table)
{
    for (int index = 0; index < Warheads.Count(); index++) {
        WarheadTypeClass const& type = *Warheads.Ptr(index);
        if (Is_Ignored(table, index, WARHEAD_MECHANICAL)) {
            continue;
        }
        table.Type("Warhead", type.Name(), index);
        table.Add("Spread", type.SpreadFactor);
        table.Add("Wall", (int)type.IsWallDestroyer);
        table.Add("Wood", (int)type.IsWoodDestroyer);
        table.Add("Ore", (int)type.IsTiberiumDestroyer);
        for (ArmorType armor = ARMOR_FIRST; armor < ARMOR_COUNT; armor++) {
            char key[32];
            snprintf(key, sizeof(key), "Verses.%s", ArmorName[armor]);
            table.Add(key, type.Modifier[armor]);
        }
        table.Add("Explosion", type.ExplosionSet);
        table.Add("InfDeath", type.InfantryDeath);
    }

    for (int index = 0; index < BulletTypes.Count(); index++) {
        BulletTypeClass const& type = *BulletTypes.Ptr(index);
        table.Type("Projectile", type.Name(), index);
        table.Add("Arm", type.Arming);
        table.Add("ROT", (int)type.ROT);
        table.Add("Frames", type.Tumble);
        table.Add("High", (int)type.IsHigh);
        table.Show("Shadow", (int)type.IsShadow);
        table.Add("Arcing", (int)type.IsArcing);
        table.Add("Dropping", (int)type.IsDropping);
        table.Add("Inviso", (int)type.IsInvisible);
        table.Add("Proximity", (int)type.IsProximityArmed);
        table.Add("Animates", (int)type.IsFlameEquipped);
        table.Add("Ranged", (int)type.IsFueled);
        table.Add("Inaccurate", (int)type.IsInaccurate);
        table.Add("AA", (int)type.IsAntiAircraft);
        table.Add("AG", (int)type.IsAntiGround);
        table.Add("ASW", (int)type.IsAntiSub);
        table.Add("Degenerates", (int)type.IsDegenerate);
        table.Add("UnderWater", (int)type.IsSubSurface);
        table.Add("Parachuted", (int)type.IsParachuted);
        table.Add("Rotates", (int)!type.IsFaceless);
        table.Show("Translucent", (int)type.IsTranslucent);
        table.Show("Gigundo", (int)type.IsGigundo);
        table.Show("Image", type.Graphic_Name());
    }

    for (int index = 0; index < Weapons.Count(); index++) {
        WeaponTypeClass const& type = *Weapons.Ptr(index);
        if (Is_Ignored(table, index, WEAPON_PORTATESLA)) {
            continue;
        }
        table.Type("Weapon", type.Name(), index);
        table.Add("Damage", type.Attack);
        table.Add("ROF", type.ROF);
        table.Add("Range", (int)type.Range);
        table.Add("Speed", (int)type.MaxSpeed);
        table.Add("Burst", type.Burst);
        table.Add("Projectile", type.Bullet != NULL ? type.Bullet->Name() : NULL);
        table.Add("Warhead", type.WarheadPtr != NULL ? type.WarheadPtr->Name() : NULL);
        table.Add("Supress", (int)type.IsSupressed);
        table.Add("Camera", (int)type.IsCamera);
        table.Add("Charges", (int)type.IsElectric);
        table.Add("TurboBoost", (int)type.IsTurboBoosted);
        table.Add("Anim", Anim_Name(type.Anim));
        table.Show("Report", type.Sound != VOC_NONE ? Voc_Name(type.Sound) : NULL);
    }
}

static void Add_Techno(TypeTableClass& table, TechnoTypeClass const& type)
{
    table.Add("TechLevel", (int)type.Level);
    for (int index = 0; index < type.Prerequisite.Count(); index++) {
        table.Add("Prerequisite", BuildingTypeClass::As_Reference(type.Prerequisite[index]).Name());
    }
    for (int index = 0; index < HouseTypes.Count(); index++) {
        if (type.Ownable.Has(index)) {
            table.Add("Owner", HouseTypes.Ptr(index)->Name());
        }
    }
    table.Add("DoubleOwned", (int)type.IsDoubleOwned);
    table.Add("Cost", type.Cost);
    table.Add("Points", type.Points);
    table.Add("Strength", (int)type.MaxStrength);
    table.Add("Armor", ArmorName[type.Armor]);
    table.Add("Speed", (int)type.MaxSpeed);
    table.Add("Locomotion", (int)type.Speed);
    table.Add("MovementZone", (int)type.MZone);
    table.Add("ROT", type.ROT);
    table.Add("Sight", type.SightRange);
    table.Add("GuardRange", (int)type.ThreatRange);
    table.Add("Primary", Weapon_Name(type.PrimaryWeapon));
    table.Add("Secondary", Weapon_Name(type.SecondaryWeapon));
    table.Add("Ammo", type.MaxAmmo);
    table.Add("Passengers", type.MaxPassengers);
    table.Add("Cloakable", (int)type.IsCloakable);
    table.Add("Crewed", (int)type.IsCrew);
    table.Add("Crushable", (int)type.IsCrushable);
    table.Add("Explodes", (int)type.IsExploding);
    table.Add("Invisible", (int)type.IsInvisible);
    table.Add("Repairable", (int)type.IsRepairable);
    table.Add("SelfHealing", (int)type.IsSelfHealing);
    table.Add("Sensors", (int)type.IsScanner);
    table.Show("Image", type.Graphic_Name());
}

static void Add_Technos(TypeTableClass& table)
{
    for (int index = 0; index < BuildingTypes.Count(); index++) {
        BuildingTypeClass const& type = *BuildingTypes.Ptr(index);
        table.Type("Building", type.Name(), index);
        Add_Techno(table, type);
        table.Add("Power", type.Power - type.Drain);
        table.Add("Storage", type.Capacity);
        table.Add("Adjacent", type.Adjacent);
        table.Add("BaseNormal", (int)type.IsBase);
        table.Add("Bib", (int)type.IsBibbed);
        table.Add("Capturable", (int)type.IsCaptureable);
        table.Add("Powered", (int)type.IsPowered);
        table.Add("Unsellable", (int)type.IsUnsellable);
    }
    for (int index = 0; index < UnitTypes.Count(); index++) {
        UnitTypeClass const& type = *UnitTypes.Ptr(index);
        if (!Is_Ignored(table, index, UNIT_RA_COUNT)) {
            table.Type("Vehicle", type.Name(), index);
            Add_Techno(table, type);
            table.Add("NoMovingFire", (int)type.IsNoFireWhileMoving);
        }
    }
    for (int index = 0; index < InfantryTypes.Count(); index++) {
        InfantryTypeClass const& type = *InfantryTypes.Ptr(index);
        if (!Is_Ignored(table, index, INFANTRY_RA_COUNT)) {
            table.Type("Infantry", type.Name(), index);
            Add_Techno(table, type);
            table.Add("C4", (int)type.IsBomber);
            table.Add("Fraidycat", (int)type.IsFraidyCat);
            table.Add("Infiltrate", (int)type.IsCapture);
            table.Add("IsCanine", (int)type.IsDog);
        }
    }
    for (int index = 0; index < VesselTypes.Count(); index++) {
        VesselTypeClass const& type = *VesselTypes.Ptr(index);
        if (!Is_Ignored(table, index, VESSEL_RA_COUNT)) {
            table.Type("Vessel", type.Name(), index);
            Add_Techno(table, type);
        }
    }
    for (int index = 0; index < AircraftTypes.Count(); index++) {
        AircraftTypeClass const& type = *AircraftTypes.Ptr(index);
        table.Type("Aircraft", type.Name(), index);
        Add_Techno(table, type);
    }
}

static void Add_All(TypeTableClass& table)
{
    Add_Rules(table);
    Add_Houses(table);
    Add_Weapons(table);
    Add_Technos(table);
}

unsigned int Type_Table_Checksum(void)
{
    TypeTableClass table(NULL);
    Add_All(table);
    return (table.Checksum());
}

static void Add_File_Fingerprint(unsigned int* checksum, char const* filename, bool include_name)
{
    if (include_name) {
        for (char const* text = filename; *text != '\0'; text++) {
            Add_CRC(checksum, (unsigned char)*text);
        }
    }

    char fingerprint[FILE_FINGERPRINT_SIZE];
    if (File_Fingerprint(filename, fingerprint)) {
        Add_CRC(checksum, 0x1000);
        for (char const* text = fingerprint; *text != '\0'; text++) {
            Add_CRC(checksum, (unsigned char)*text);
        }
    } else {
        Add_CRC(checksum, 0x2000);
    }
}

unsigned int Rules_Fingerprint(void)
{
    unsigned int checksum = Type_Table_Checksum();
    Add_File_Fingerprint(&checksum, Spawner.Rules_Filename(), true);
    if (Is_Aftermath_Installed()) {
        Add_File_Fingerprint(&checksum, Spawner.Aftermath_Rules_Filename(), true);
    }
    Add_File_Fingerprint(&checksum, "MPLAYER.INI", true);
    Add_File_Fingerprint(&checksum, "THEATERS.INI", true);
    static char const* theaters[] = {
        "TEMPERAT.INI", "TEMPERATE.INI", "SNOW.INI", "INTERIOR.INI", "JUNGLE.INI", "DESERT.INI", "WINTER.INI"
    };
    for (int index = 0; index < (int)(sizeof(theaters) / sizeof(theaters[0])); index++) {
        Add_File_Fingerprint(&checksum, theaters[index], true);
    }
    return (checksum);
}

unsigned int Match_Checksum(char const* map_name)
{
    unsigned int checksum = Rules_Fingerprint();
    /*
    **	The map may have been downloaded under another name, so only its contents count.
    */
    Add_File_Fingerprint(&checksum, map_name, false);
    return (checksum);
}

bool Write_Type_Table(char const* filename)
{
    FILE* file = fopen(filename, "w");
    if (file == NULL) {
        return (false);
    }
    fputs("; The rules and types of the game with the values that are in use.\n", file);
    TypeTableClass table(file);
    Add_All(table);
    bool is_written = !ferror(file);
    return (fclose(file) == 0 && is_written);
}

bool File_Fingerprint(char const* filename, char* fingerprint)
{
    fingerprint[0] = '\0';

    CCFileClass file(filename);
    if (!file.Is_Available() || !file.Open(READ)) {
        return (false);
    }

    SHAPipe sha;
    char buffer[4096];
    int size;
    while ((size = file.Read(buffer, sizeof(buffer))) > 0) {
        sha.Put(buffer, size);
    }
    file.Close();

    unsigned char digest[20];
    sha.Result(digest);
    for (int index = 0; index < (FILE_FINGERPRINT_SIZE - 1) / 2; index++) {
        sprintf(&fingerprint[index * 2], "%02x", digest[index]);
    }
    return (true);
}
