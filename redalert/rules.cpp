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

/* $Header: /CounterStrike/RULES.CPP 1     3/03/97 10:25a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : RULES.CPP                                                    *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : 05/12/96                                                     *
 *                                                                                             *
 *                  Last Update : September 10, 1996 [JLB]                                     *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   Difficulty_Get -- Fetch the difficulty bias values.                                       *
 *   RulesClass::AI -- Processes the AI control constants from the database.                   *
 *   RulesClass::General -- Process the general main game rules.                               *
 *   RulesClass::Heap_Maximums -- Fetch and process the heap override values.                  *
 *   RulesClass::IQ -- Fetches the IQ control values from the INI database.                    *
 *   RulesClass::Land_Types -- Inits the land type values.                                     *
 *   RulesClass::MPlayer -- Fetch and process the multiplayer default settings.                *
 *   RulesClass::Powerups -- Process the powerup values from the database.                     *
 *   RulesClass::Process -- Fetch the bulk of the rule data from the control file.             *
 *   RulesClass::Recharge -- Process the super weapon recharge statistics.                     *
 *   RulesClass::RulesClass -- Default constructor for rules class object.                     *
 *   RulesClass::Themes -- Fetches the theme control values from the INI database.             *
 *   Techno_Get -- Get rule data common for all techno type objects.                           *
 *   _Scale_To_256 -- Scales a 1..100 number into a 1..255 number.                             *
 *   RulesClass::Difficulty -- Fetch the various difficulty group settings.                    *
 *   RulesClass::Objects -- Fetch all the object characteristic values.                        *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "classic-settings.h"
#include "function.h"
#include "spawner.h"
#include "vortex.h"
#include <string>
#include <vector>

/***********************************************************************************************
 * _Scale_To_256 -- Scales a 1..100 number into a 1..255 number.                               *
 *                                                                                             *
 *    This is a helper routine that will take a decimal percentage number and convert it       *
 *    into a game based fixed point number.                                                    *
 *                                                                                             *
 * INPUT:   val   -- Decimal percent number to convert.                                        *
 *                                                                                             *
 * OUTPUT:  Returns with the decimal percent number converted to a game fixed point number.    *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/17/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static inline int _Scale_To_256(int val)
{
    val = fixed(100, 256) * val;
    val = min(val, 255);
    return (val);
}

/***********************************************************************************************
 * RulesClass::RulesClass -- Default constructor for rules class object.                       *
 *                                                                                             *
 *    This is the default constructor for the rules class object. Although it initializes the  *
 *    rule data with default values, it is expected that they will all be overridden by the    *
 *    rules control file.                                                                      *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/17/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
RulesClass::RulesClass(void)
    : TurboBoost("1.5")
    , AttackInterval(3)
    , AttackDelay(5)
    , PowerEmergencyFraction(3, 4)
    , BadgerBombCount(1)
    , AirstripRatio(".12")
    , AirstripLimit(5)
    , HelipadRatio(".12")
    , HelipadLimit(5)
    , TeslaRatio(".16")
    , TeslaLimit(10)
    , AARatio(".14")
    , AALimit(10)
    , DefenseRatio(".5")
    , DefenseLimit(40)
    , WarRatio(".1")
    , WarLimit(2)
    , BarracksRatio(".16")
    , BarracksLimit(2)
    , RefineryLimit(4)
    , RefineryRatio(".16")
    , BaseSizeAdd(3)
    , PowerSurplus(50)
    , InfantryReserve(2000)
    , InfantryBaseMult(2)
    , ChronoDuration(3)
    , WaterCrateChance(".2")
    , SoloCrateMoney(2000)
    , GPSTechLevel(0)
    , UnitCrateType(UNIT_NONE)
    , PatrolTime(".016")
    , TeamDelay(".6")
    , CloakDelay(0)
    , GameSpeedBias(1)
    , NervousBias(1)
    , VortexRange(10 * CELL_LEPTON_W)
    , VortexSpeed((MPHType)10)
    , VortexDamage(200)
    , VortexChance(".2")
    , ExplosionSpread(1, 2)
    , SupressRadius(CELL_LEPTON_W)
    , ParaInfantryTechLevel(10)
    , SpyPlaneTechLevel(10)
    , ParaBombTechLevel(10)
    , MaxIQ(5)
    , IQSuperWeapons(4)
    , IQProduction(5)
    , IQGuardArea(4)
    , IQRepairSell(3)
    , IQCrush(2)
    , IQScatter(3)
    , IQContentScan(4)
    , IQAircraft(4)
    , IQHarvester(3)
    , IQSellBack(2)
    , SilverCrate(CRATE_HEAL_BASE)
    , WoodCrate(CRATE_MONEY)
    , WaterCrate(CRATE_MONEY)
    , CrateMinimum(1)
    , CrateMaximum(255)
    , LZScanRadius(16 * CELL_LEPTON_W)
    , MPDefaultMoney(3000)
    , MPMaxMoney(10000)
    , IsMPShadowGrow(true)
    , IsMPBasesOn(true)
    , IsMPTiberiumGrow(true)
    , IsMPCrates(true)
    , IsMPAIPlayers(false)
    , IsMPCaptureTheFlag(false)
    , DropZoneRadius(4 * CELL_LEPTON_W)
    , MessageDelay("1")
    , SavourDelay(".03")
    , AVMineDamage(1200)
    , APMineDamage(1000)
    , MaxPlayers(MAX_PLAYERS)
    , BaseDefenseDelay(1, 4)
    , SuspendPriority(20)
    , SuspendDelay(2)
    , SurvivorFraction(1, 2)
    , ReloadRate(".05")
    , AutocreateTime(5)
    , BuildupTime(".05")
    , OreDumpRate(2)
    , AtomDamage(1000)
    , IsComputerParanoid(true)
    , IsFixAIAlly(false)
    , IsNoAirThreatCheck(false)
    , IsFixTopLeft(false)
    , IsHarvestClosest(false)
    , IsParabombsInMultiplayer(false)
    , IsAftermathFastBuild(false)
    , IsCurleyShuffle(false)
    , IsFlashLowPower(true)
    , IsCompEasyBonus(true)
    , IsFineDifficulty(false)
    , IsExplosiveHarvester(false)
    , IsMCVDeploy(false)
    , IsAllyReveal(true)
    , IsSeparate(false)
    , IsTreeTarget(false)
    , IsMineAware(true)
    , IsTGrowth(true)
    , IsTSpread(true)
    , IsNamed(false)
    , IsAutoCrush(false)
    , IsSmartDefense(false)
    , IsScatter(false)
    , IsChronoKill(true)
    , ProneDamageBias(1, 2)
    , QuakeDamagePercent(".33")
    , QuakeChance(".2")
    , GrowthRate(2)
    , ShroudRate(4)
    , CrateTime(10)
    , TimerWarning(2)
    , ChronoTechLevel(1)
    , SonarTime(14)
    , ChronoTime(3)
    , ParaBombTime(14)
    , ParaInfantryTime(2)
    , ParaSaboteurTime(14)
    , SpyTime(2)
    , IronCurtainTime(14)
    , GPSTime(1)
    , NukeTime(14)
    , SpeakDelay(2)
    , DamageDelay(1)
    , Gravity(3)
    , GapShroudRadius(10)
    , GapRegenInterval(".1")
    , RadarJamRadius(10 * CELL_LEPTON_W)
    , Incoming(MPH_IMMOBILE)
    , MinDamage(1)
    , MaxDamage(1000)
    , RepairStep(5)
    , RepairPercent(1, 4)
    , URepairStep(5)
    , URepairPercent(1, 4)
    , RepairRate(".016")
    , ConditionGreen(1)
    , ConditionYellow(1, 2)
    , ConditionRed(1, 4)
    , RandomAnimateTime(".083")
    , BailCount(28)
    , GoldValue(35)
    , GemValue(110)
    , AircraftMax(100)
    , AnimMax(100)
    , BuildingMax(500)
    , BulletMax(40)
    , FactoryMax(20)
    , InfantryMax(500)
    , OverlayMax(1)
    , SmudgeMax(1)
    , TeamMax(60)
    , TeamTypeMax(60)
    , TemplateMax(1)
    , TerrainMax(500)
    , TriggerMax(60)
    , UnitMax(500)
    , VesselMax(100)
    , ProjectileMax(20)
    , WeaponMax(20)
    , WarheadMax(20)
    , TrigTypeMax(80)
    , CloseEnoughDistance(0x0280)
    , StrayDistance(0x0200)
    , CrushDistance(0x0180)
    , CrateRadius(0x0280)
    , HomingScatter(0x0200)
    , BallisticScatter(0x0100)
    , RefundPercent(1, 2)
    , IronCurtainDuration(1, 2)
    , BridgeStrength(1000)
    , BuildSpeedBias(1)
    , C4Delay(".03")
    , RepairThreshhold(1000)
    , PathDelay(".016")
    , MovieTime(1, 4)
    , TiberiumShortScan(0x0600)
    , TiberiumLongScan(0x2000)
    , HealthBarDisplayMode(HB_SELECTED)
    , ResourceBarDisplayMode(RB_SELECTED)
{
    for (DiffType diff = DIFF_FIRST; diff < DIFF_COUNT; diff++) {
        AIGoldValue[diff] = -1;
        AIGemValue[diff] = -1;
    }

#ifdef FIXIT_CSII //	checked - ajw 9/28/98
    NewUnitsEnabled = SecretUnitsEnabled = false;
    MTankDistance = 30;
    QuakeUnitDamage = 0x080;
    QuakeBuildingDamage = 0x040;
    QuakeInfantryDamage = 0;
    QuakeDelay = 120;
    ChronoTankDuration = 0x300;
#ifdef FIXIT_ENGINEER                     //	checked - ajw 9/28/98
    EngineerDamage = (fixed)1 / (fixed)3; // Amount of damage an engineer does
    EngineerCaptureLevel = ConditionRed;  // Building damage level before engineer can capture
#endif
#ifdef FIXIT_CARRIER //	checked - ajw 9/28/98
    CarrierLaunchDelay = 60;
#endif
#endif
}

/***********************************************************************************************
 * Difficulty_Get -- Fetch the difficulty bias values.                                         *
 *                                                                                             *
 *    This will fetch the difficulty bias values for the section specified.                    *
 *                                                                                             *
 * INPUT:   ini   -- Reference the INI database to fetch the values from.                      *
 *                                                                                             *
 *          diff  -- Reference to the difficulty class object to fill in with the values.      *
 *                                                                                             *
 *          section  -- The section identifier to lift the values from.                        *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/11/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static void Difficulty_Get(CCINIClass& ini, DifficultyClass& diff, char const* section)
{
    if (ini.Is_Present(section)) {
        diff.FirepowerBias = ini.Get_Fixed(section, "FirePower", 1);
        diff.GroundspeedBias = ini.Get_Fixed(section, "Groundspeed", 1);
        diff.AirspeedBias = ini.Get_Fixed(section, "Airspeed", 1);
        diff.ArmorBias = ini.Get_Fixed(section, "Armor", 1);
        diff.ROFBias = ini.Get_Fixed(section, "ROF", 1);
        diff.CostBias = ini.Get_Fixed(section, "Cost", 1);
        diff.RepairDelay = ini.Get_Fixed(section, "RepairDelay", ".02");
        diff.BuildDelay = ini.Get_Fixed(section, "BuildDelay", ".03");
        diff.IsBuildSlowdown = ini.Get_Bool(section, "BuildSlowdown", false);
        diff.BuildSpeedBias = ini.Get_Fixed(section, "BuildTime", 1);
        diff.IsWallDestroyer = ini.Get_Bool(section, "DestroyWalls", true);
        diff.IsContentScan = ini.Get_Bool(section, "ContentScan", false);
    }
}

/***********************************************************************************************
 * RulesClass::Process -- Fetch the bulk of the rule data from the control file.               *
 *                                                                                             *
 *    This routine will fetch the rule data from the control file.                             *
 *                                                                                             *
 * INPUT:   file  -- Reference to the rule file to process.                                    *
 *                                                                                             *
 * OUTPUT:  bool; Was the rule file processed?                                                 *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/17/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool RulesClass::Process(CCINIClass& ini)
{
    BStart(BENCH_RULES);

    General(ini);
    MPlayer(ini);
    Recharge(ini);
    Heap_Maximums(ini);
    AI(ini);
    Powerups(ini);
    Land_Types(ini);
    Themes(ini);
    IQ(ini);
    Objects(ini);
    Difficulty(ini);

    BEnd(BENCH_RULES);

    return (true);
}

/***********************************************************************************************
 * RulesClass::General -- Process the general main game rules.                                 *
 *                                                                                             *
 *    This fetches the control constants uses for regular game processing. Any game behavior   *
 *    controlling values that don't properly fit in any of the other catagories will be        *
 *    stored here.                                                                             *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the database to fetch the values from.                       *
 *                                                                                             *
 * OUTPUT:  bool; Was the general section found and processed?                                 *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/08/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool RulesClass::General(CCINIClass& ini)
{
    static char const* const GENERAL = "General";

    /*
    **	Combat port options are read with the current value as fallback, so layered
    **	rules and map overrides keep values they do not mention.
    */
    CombatPorts.FixWideAreaDamage = ini.Get_Bool(GENERAL, "FixWideAreaDamage", CombatPorts.FixWideAreaDamage);
    CombatPorts.RangeInEveryDirection = ini.Get_Bool(GENERAL, "RangeInEveryDirection", CombatPorts.RangeInEveryDirection);
    Spawner.Apply_South_Advantage_Fix();
    CombatPorts.ZeroDamageWarheads = ini.Get_Bool(GENERAL, "ZeroDamageWarheads", CombatPorts.ZeroDamageWarheads);
    CombatPorts.ShipsTargetShips = ini.Get_Bool(GENERAL, "ShipsTargetShips", CombatPorts.ShipsTargetShips);
    CombatPorts.AtomRadius = ini.Get_Int(GENERAL, "AtomRadius", CombatPorts.AtomRadius);
    CombatPorts.UseSinglePlayerAtomDamage = ini.Get_Bool(GENERAL, "UseSinglePlayerAtomDamage", CombatPorts.UseSinglePlayerAtomDamage);
    CombatPorts.UseAtomWhiteScreenEffectInMP = ini.Get_Bool(GENERAL, "UseAtomWhiteScreenEffectInMP", CombatPorts.UseAtomWhiteScreenEffectInMP);
    CombatPorts.MultipleTimeQuakes = ini.Get_Bool(GENERAL, "MultipleTimeQuakes", CombatPorts.MultipleTimeQuakes);
    CombatPorts.LongRangeScatter = ini.Get_Bool(GENERAL, "LongRangeScatter", CombatPorts.LongRangeScatter);
    CombatPorts.SeekerGuard = ini.Get_Bool(GENERAL, "SeekerGuard", CombatPorts.SeekerGuard);
    CombatPorts.LongRangeScatterDivisor =
        ini.Get_Int(GENERAL, "LongRangeScatterDivisor", CombatPorts.LongRangeScatterDivisor);
    CombatPorts.LongRangeScatterMinimum =
        ini.Get_Int(GENERAL, "LongRangeScatterMinimum", CombatPorts.LongRangeScatterMinimum);
    CombatPorts.LongRangeScatterDivisor = Classic_Clamp_Scatter_Divisor(CombatPorts.LongRangeScatterDivisor);
    CombatPorts.LongRangeScatterMinimum = Classic_Clamp_Scatter_Minimum(CombatPorts.LongRangeScatterMinimum);
    CombatPorts.BestTargetScore = ini.Get_Bool(GENERAL, "BestTargetScore", CombatPorts.BestTargetScore);
    CombatPorts.RealDiagonalDistance = ini.Get_Bool(GENERAL, "RealDiagonalDistance", CombatPorts.RealDiagonalDistance);
    CombatPorts.NormalReloadAfterMoving = ini.Get_Bool(GENERAL, "NormalReloadAfterMoving", CombatPorts.NormalReloadAfterMoving);

    /*
    **	Optional computer ports. The current value is the fallback so a later rules
    **	layer, such as a map, overrides only the settings that it names.
    */
    AiPorts.UseNewBuildingAI = ini.Get_Bool(GENERAL, "UseNewBuildingAI", AiPorts.UseNewBuildingAI);
    AiPorts.ForceSingleTileClearing =
        ini.Get_Bool(GENERAL, "ForceSingleTileClearing", AiPorts.ForceSingleTileClearing);
    AiPorts.SingleplayerAIObeyPrerequisites =
        ini.Get_Bool(GENERAL, "SingleplayerAIObeyPrerequisites", AiPorts.SingleplayerAIObeyPrerequisites);
    AiPorts.GuardAreaLoadTransportsInSingleplayer = ini.Get_Bool(
        GENERAL, "GuardAreaLoadTransportsInSingleplayer", AiPorts.GuardAreaLoadTransportsInSingleplayer);
    AiPorts.RepairConstructedBuildingsInSingleplayer = ini.Get_Bool(
        GENERAL, "RepairConstructedBuildingsInSingleplayer", AiPorts.RepairConstructedBuildingsInSingleplayer);
    AiPorts.UseAircraftChoice = ini.Get_Bool(GENERAL, "UseAircraftChoice", AiPorts.UseAircraftChoice);
    AiPorts.UseSuperweapons = ini.Get_Bool(GENERAL, "UseSuperweapons", AiPorts.UseSuperweapons);
    AiPorts.HelicarriersFindTargets =
        ini.Get_Bool(GENERAL, "HelicarriersFindTargets", AiPorts.HelicarriersFindTargets);
    AiPorts.HelicarriersFindBuildings =
        ini.Get_Bool(GENERAL, "HelicarriersFindBuildings", AiPorts.HelicarriersFindBuildings);
    AiPorts.BuildMedicsAndMechanics =
        ini.Get_Bool(GENERAL, "BuildMedicsAndMechanics", AiPorts.BuildMedicsAndMechanics);
    AiPorts.UseAIReserves = ini.Get_Bool(GENERAL, "UseAIReserves", AiPorts.UseAIReserves);
    AiPorts.AISellUsesIQ = ini.Get_Bool(GENERAL, "AISellUsesIQ", AiPorts.AISellUsesIQ);
    AiPorts.RetryBlockedBuildingPlacement =
        ini.Get_Bool(GENERAL, "RetryBlockedBuildingPlacement", AiPorts.RetryBlockedBuildingPlacement);
    AiPorts.FixAIProductionIQ = ini.Get_Bool(GENERAL, "FixAIProductionIQ", AiPorts.FixAIProductionIQ);
    AiPorts.UseLiveBuildingPrerequisites = ini.Get_Bool(GENERAL, "UseLiveBuildingPrerequisites", AiPorts.UseLiveBuildingPrerequisites);
    AiPorts.PowerExcess = ini.Get_Int(GENERAL, "PowerExcess", AiPorts.PowerExcess);
    AiPorts.PowerEmergencyMinimum =
        ini.Get_Int(GENERAL, "PowerEmergencyMinimum", AiPorts.PowerEmergencyMinimum);
    AiPorts.BuildingReserve = ini.Get_Int(GENERAL, "BuildingReserve", AiPorts.BuildingReserve);
    AiPorts.UnitReserve = ini.Get_Int(GENERAL, "UnitReserve", AiPorts.UnitReserve);
    AiPorts.AircraftReserve = ini.Get_Int(GENERAL, "AircraftReserve", AiPorts.AircraftReserve);

    /*
    **	World ports options (P040, P075, P077, P095, P096, P115, P116, P117, P118, P119, P122).
    **	Read before the early return so a map's [General] overrides the base rules.
    */
    WorldPorts.IsFixTemplateTile255 = ini.Get_Bool(GENERAL, "FixTemplateTile255", WorldPorts.IsFixTemplateTile255);
    WorldPorts.IsFixCountryBonusesInMissions = ini.Get_Bool(GENERAL, "FixCountryBonusesInMissions", WorldPorts.IsFixCountryBonusesInMissions);
    WorldPorts.IsFixShortGameAnyDeployable = ini.Get_Bool(GENERAL, "FixShortGameAnyDeployable", WorldPorts.IsFixShortGameAnyDeployable);
    WorldPorts.IsFixSellTransportCargo = ini.Get_Bool(GENERAL, "FixSellTransportCargo", WorldPorts.IsFixSellTransportCargo);
    WorldPorts.BurningTreeDamage = ini.Get_Bool(GENERAL, "BurningTreeDamage", WorldPorts.BurningTreeDamage);
    WorldPorts.InstantBurningTreeRemoval = ini.Get_Bool(GENERAL, "InstantBurningTreeRemoval", WorldPorts.InstantBurningTreeRemoval);
    WorldPorts.IsFixScatterFirstCell = ini.Get_Bool(GENERAL, "FixScatterFirstCell", WorldPorts.IsFixScatterFirstCell);
    WorldPorts.IsFixRevealAllInCell = ini.Get_Bool(GENERAL, "FixRevealAllInCell", WorldPorts.IsFixRevealAllInCell);
    WorldPorts.IsFixRepairResume = ini.Get_Bool(GENERAL, "FixRepairResume", WorldPorts.IsFixRepairResume);
    WorldPorts.IsFixRepairNoMoneyMessage = ini.Get_Bool(GENERAL, "FixRepairNoMoneyMessage", WorldPorts.IsFixRepairNoMoneyMessage);
    WorldPorts.IsFixSoldCountsAsDestroyed = ini.Get_Bool(GENERAL, "FixSoldCountsAsDestroyed", WorldPorts.IsFixSoldCountsAsDestroyed);
    WorldPorts.IsFixCampaignOreCarryover = ini.Get_Bool(GENERAL, "FixCampaignOreCarryover", WorldPorts.IsFixCampaignOreCarryover);
    WorldPorts.IsFixLandedHeliCargoEject = ini.Get_Bool(GENERAL, "FixLandedHeliCargoEject", WorldPorts.IsFixLandedHeliCargoEject);
    WorldPorts.UseFreeHelipad = ini.Get_Bool(GENERAL, "UseFreeHelipad", WorldPorts.UseFreeHelipad);

    /*
    **	P078: opt-in spawner options for single-player missions.
    */
    MissionPorts.NoScreenShake = ini.Get_Bool(GENERAL, "NoScreenShake", MissionPorts.NoScreenShake);
    MissionPorts.BuildOffAlly = ini.Get_Bool(GENERAL, "BuildOffAlly", MissionPorts.BuildOffAlly);
    MissionPorts.SuperTeslaFix = ini.Get_Bool(GENERAL, "SuperTeslaFix", MissionPorts.SuperTeslaFix);

    /*
    ** RedAlert1-NG port controls. Existing values are the fallback so layered rule files
    ** and maps override each other as usual.
    */
    ControlsPorts.IsSellWallsWithoutBuildings = ini.Get_Bool(GENERAL, "ControlsSellWallsWithoutBuildings", ControlsPorts.IsSellWallsWithoutBuildings);
    ControlsPorts.IsDeployMultiple = ini.Get_Bool(GENERAL, "ControlsDeployMultiple", ControlsPorts.IsDeployMultiple);
    ControlsPorts.IsShiftClickTransportSelect = ini.Get_Bool(GENERAL, "ControlsShiftClickTransportSelect", ControlsPorts.IsShiftClickTransportSelect);
    ControlsPorts.IsCtrlForceOwnTransports = ini.Get_Bool(GENERAL, "ControlsCtrlForceOwnTransports", ControlsPorts.IsCtrlForceOwnTransports);
    ControlsPorts.IsHarvesterAreaGuard = ini.Get_Bool(GENERAL, "ControlsHarvesterAreaGuard", ControlsPorts.IsHarvesterAreaGuard);

    /*
    **	Map-only options. Read before the early return so layered rules files and maps
    **	keep values from the layer below when an entry is missing.
    */
    MapPorts.NoBuildingCrew = ini.Get_Bool(GENERAL, "NoBuildingCrew", MapPorts.NoBuildingCrew);
    MapPorts.BuildingsGetInstantlyCaptured = ini.Get_Bool(GENERAL, "BuildingsGetInstantlyCaptured", MapPorts.BuildingsGetInstantlyCaptured);
    MapPorts.ChronoReinforceTanks = ini.Get_Bool(GENERAL, "ChronoReinforceTanks", MapPorts.ChronoReinforceTanks);
    MapPorts.AllowAllNonInfantryToChrono = ini.Get_Bool(GENERAL, "AllowAllNonInfantryToChrono", MapPorts.AllowAllNonInfantryToChrono);
    MapPorts.AllowAllNonInfantryToChrono = ini.Get_Bool(
        GENERAL,
        "Allow_all_non_infantry_technotypes_to_chrono_not_just_chrono_tank",
        MapPorts.AllowAllNonInfantryToChrono);
    MapPorts.ReinforceAtWaypoint = ini.Get_Bool(GENERAL, "ReinforceAtWaypoint", MapPorts.ReinforceAtWaypoint);
    MapPorts.SecondaryColor = ini.Get_Bool(GENERAL, "SecondaryColor", MapPorts.SecondaryColor);
    MapPorts.ResizePlayableMap = ini.Get_Bool(GENERAL, "ResizePlayableMap", MapPorts.ResizePlayableMap);

    MapPorts.NoBuildingCrew = ini.Get_Bool("Basic", "NoBuildingCrew", MapPorts.NoBuildingCrew);
    MapPorts.BuildingsGetInstantlyCaptured = ini.Get_Bool("Basic", "BuildingsGetInstantlyCaptured", MapPorts.BuildingsGetInstantlyCaptured);
    MapPorts.ChronoReinforceTanks = ini.Get_Bool("Basic", "ChronoReinforceTanks", MapPorts.ChronoReinforceTanks);
    MapPorts.AllowAllNonInfantryToChrono = ini.Get_Bool("Basic", "AllowAllNonInfantryToChrono", MapPorts.AllowAllNonInfantryToChrono);
    MapPorts.AllowAllNonInfantryToChrono = ini.Get_Bool(
        "Basic",
        "Allow_all_non_infantry_technotypes_to_chrono_not_just_chrono_tank",
        MapPorts.AllowAllNonInfantryToChrono);
    MapPorts.ReinforceAtWaypoint = ini.Get_Bool("Basic", "ReinforceAtWaypoint", MapPorts.ReinforceAtWaypoint);
    MapPorts.SecondaryColor = ini.Get_Bool("Basic", "SecondaryColor", MapPorts.SecondaryColor);
    MapPorts.ResizePlayableMap = ini.Get_Bool("Basic", "ResizePlayableMap", MapPorts.ResizePlayableMap);

    /*
    **	A map sets this next to its other options. It is kept here, because the rules are read again
    **	from the map when a saved game is loaded.
    */
    IsHarvestClosest = ini.Get_Bool("Basic", "HarvestClosestGems", IsHarvestClosest);

#ifdef FIXIT_CSII //	checked - ajw 9/28/98
    static char const* const AFTERMATH = "Aftermath";

    if (ini.Is_Present(AFTERMATH)) {
        // debugprint( "NewUnitsEnabled previously %i\n", NewUnitsEnabled );
        NewUnitsEnabled = ini.Get_Int(AFTERMATH, "NewUnitsEnabled", 0);
        // debugprint( "NewUnitsEnabled set to %i by Rules\n", NewUnitsEnabled );
        MTankDistance = ini.Get_Int(AFTERMATH, "MTankDistance", MTankDistance);
        IsAftermathFastBuild = ini.Get_Bool(AFTERMATH, "AftermathFastBuildSpeed", IsAftermathFastBuild);
        QuakeUnitDamage = ini.Get_Fixed(AFTERMATH, "QuakeUnitDamage", QuakeUnitDamage);
        QuakeBuildingDamage = ini.Get_Fixed(AFTERMATH, "QuakeBuildingDamage", QuakeBuildingDamage);
        QuakeInfantryDamage = ini.Get_Int(AFTERMATH, "QuakeInfantryDamage", QuakeInfantryDamage);
        QuakeDelay = ini.Get_Int(AFTERMATH, "QuakeDelay", QuakeDelay);
        ChronoTankDuration = ini.Get_Fixed(AFTERMATH, "ChronoTankDuration", ChronoTankDuration);
// Mono_Set_Cursor(0,0);Mono_Printf("Chrono duration: %08x \n",ChronoTankDuration);Keyboard->Get();Keyboard->Get();
#ifdef FIXIT_CARRIER //	checked - ajw 9/28/98
        CarrierLaunchDelay = ini.Get_Int(AFTERMATH, "CarrierLaunchDelay", 120);
#endif
#ifdef FIXIT_ENGINEER //	checked - ajw 9/28/98
        //	Engineer changing fields were specifically left out of Aftrmath.ini, thus these values are not found to set.
        //ajw 	Implies interesting security hole if user creates a separate Aftrmath.ini file!
        EngineerDamage =
            ini.Get_Fixed(AFTERMATH, "EngineerDamage", EngineerDamage); // Amount of damage an engineer does
        EngineerCaptureLevel = ini.Get_Fixed(AFTERMATH,
                                             "EngineerCaptureLevel",
                                             EngineerCaptureLevel); // Building damage level before engineer can capture
#endif
    }

#endif

    /*
    **	Optional ports. Read before the early return and with the current value as the
    **	fallback, so a map's rules keep the values of the rules files they override.
    */
    ExtrasPorts.OilPumps = ini.Get_Bool(GENERAL, "OilPumps", ExtrasPorts.OilPumps);
    ExtrasPorts.OilPumpIncome = ini.Get_Int(GENERAL, "OilPumpIncome", ExtrasPorts.OilPumpIncome);
    ExtrasPorts.OilPumpInterval = ini.Get_Int(GENERAL, "OilPumpInterval", ExtrasPorts.OilPumpInterval);
    ExtrasPorts.OilPumpCaptureBonus =
        ini.Get_Int(GENERAL, "OilPumpCaptureBonus", ExtrasPorts.OilPumpCaptureBonus);
    if (ExtrasPorts.OilPumpIncome < 0) {
        ExtrasPorts.OilPumpIncome = 0;
    }
    if (ExtrasPorts.OilPumpInterval < 0) {
        ExtrasPorts.OilPumpInterval = 0;
    }
    if (ExtrasPorts.OilPumpInterval > 100000) {
        ExtrasPorts.OilPumpInterval = 100000;
    }
    if (ExtrasPorts.OilPumpCaptureBonus < 0) {
        ExtrasPorts.OilPumpCaptureBonus = 0;
    }
    if (ExtrasPorts.OilPumpCaptureBonus > 100000) {
        ExtrasPorts.OilPumpCaptureBonus = 100000;
    }

    if (ini.Is_Present(GENERAL)) {
        VisualPorts.SortCameoOrders =
            ini.Get_Bool(GENERAL, "SortCameoOrders", VisualPorts.SortCameoOrders);
        VisualPorts.AlternativeRifleSound =
            ini.Get_Bool(GENERAL, "AlternativeRifleSound", VisualPorts.AlternativeRifleSound);
        VisualPorts.UseGrenadeThrowingSound =
            ini.Get_Bool(GENERAL, "UseGrenadeThrowingSound", VisualPorts.UseGrenadeThrowingSound);
        VisualPorts.FixTeslaBolt = ini.Get_Bool(GENERAL, "FixTeslaBolt", VisualPorts.FixTeslaBolt);
        TurboBoost = ini.Get_Fixed(GENERAL, "TurboBoost", TurboBoost);
        BadgerBombCount = ini.Get_Int(GENERAL, "BadgerBombCount", BadgerBombCount);
        IsCurleyShuffle = ini.Get_Bool(GENERAL, "CurleyShuffle", IsCurleyShuffle);
        IsFlashLowPower = ini.Get_Bool(GENERAL, "FlashLowPower", IsFlashLowPower);
        IsChronoKill = ini.Get_Bool(GENERAL, "ChronoKillCargo", IsChronoKill);
        ChronoDuration = ini.Get_Fixed(GENERAL, "ChronoDuration", ChronoDuration);
        IsFineDifficulty = ini.Get_Bool(GENERAL, "FineDiffControl", IsFineDifficulty);
        WaterCrateChance = ini.Get_Fixed(GENERAL, "WaterCrateChance", WaterCrateChance);
        SoloCrateMoney = ini.Get_Int(GENERAL, "SoloCrateMoney", SoloCrateMoney);
        ParaBombTechLevel = ini.Get_Int(GENERAL, "ParabombTech", ParaBombTechLevel);
        GPSTechLevel = ini.Get_Int(GENERAL, "GPSTechLevel", GPSTechLevel);
        UnitCrateType = ini.Get_UnitType(GENERAL, "UnitCrateType", UnitCrateType);
        IsExplosiveHarvester = ini.Get_Fixed(GENERAL, "OreExplosive", IsExplosiveHarvester);
        GapRegenInterval = ini.Get_Fixed(GENERAL, "GapRegenInterval", GapRegenInterval);
        TeamDelay = ini.Get_Fixed(GENERAL, "TeamDelay", TeamDelay);
        CloakDelay = ini.Get_Fixed(GENERAL, "SubmergeDelay", CloakDelay);
        GameSpeedBias = ini.Get_Fixed(GENERAL, "GameSpeedBias", GameSpeedBias);
        NervousBias = ini.Get_Fixed(GENERAL, "BaseBias", NervousBias);
        ExplosionSpread = ini.Get_Fixed(GENERAL, "ExpSpread", ExplosionSpread);
        SupressRadius = ini.Get_Lepton(GENERAL, "FireSupress", SupressRadius);
        ParaInfantryTechLevel = ini.Get_Int(GENERAL, "ParaTech", ParaInfantryTechLevel);
        SpyPlaneTechLevel = ini.Get_Int(GENERAL, "SpyPlaneTech", SpyPlaneTechLevel);
        SilverCrate = ini.Get_CrateType(GENERAL, "SilverCrate", SilverCrate);
        WoodCrate = ini.Get_CrateType(GENERAL, "WoodCrate", WoodCrate);
        WaterCrate = ini.Get_CrateType(GENERAL, "WaterCrate", WaterCrate);
        CrateMinimum = ini.Get_Int(GENERAL, "CrateMinimum", CrateMinimum);
        CrateMaximum = ini.Get_Int(GENERAL, "CrateMaximum", CrateMaximum);
        IsScatter = ini.Get_Bool(GENERAL, "PlayerScatter", IsScatter);
        IsSmartDefense = ini.Get_Bool(GENERAL, "PlayerReturnFire", IsSmartDefense);
        IsAutoCrush = ini.Get_Bool(GENERAL, "PlayerAutoCrush", IsAutoCrush);
        IsNamed = ini.Get_Bool(GENERAL, "NamedCivilians", IsNamed);
        IsTGrowth = ini.Get_Bool(GENERAL, "OreGrows", IsTGrowth);
        IsTSpread = ini.Get_Bool(GENERAL, "OreSpreads", IsTSpread);
        IsMineAware = ini.Get_Bool(GENERAL, "MineAware", IsMineAware);
        IsTreeTarget = ini.Get_Bool(GENERAL, "TreeTargeting", IsTreeTarget);
        IsSeparate = ini.Get_Bool(GENERAL, "SeparateAircraft", IsSeparate);
        DropZoneRadius = ini.Get_Lepton(GENERAL, "DropZoneRadius", DropZoneRadius);
        SavourDelay = ini.Get_Fixed(GENERAL, "SavourDelay", SavourDelay);
        AVMineDamage = ini.Get_Int(GENERAL, "AVMineDamage", AVMineDamage);
        APMineDamage = ini.Get_Int(GENERAL, "APMineDamage", APMineDamage);
        BaseDefenseDelay = ini.Get_Fixed(GENERAL, "BaseDefenseDelay", BaseDefenseDelay);
        SuspendPriority = ini.Get_Int(GENERAL, "SuspendPriority", SuspendPriority);
        SuspendDelay = ini.Get_Fixed(GENERAL, "SuspendDelay", SuspendDelay);
        SurvivorFraction = ini.Get_Fixed(GENERAL, "SurvivorRate", SurvivorFraction);
        RadarJamRadius = ini.Get_Lepton(GENERAL, "RadarJamRadius", RadarJamRadius);
        ReloadRate = ini.Get_Fixed(GENERAL, "ReloadRate", ReloadRate);
        RandomAnimateTime = ini.Get_Fixed(GENERAL, "IdleActionFrequency", RandomAnimateTime);
        BuildupTime = ini.Get_Fixed(GENERAL, "BuildupTime", BuildupTime);
        OreDumpRate = ini.Get_Int(GENERAL, "OreTruckRate", OreDumpRate);
        AtomDamage = ini.Get_Int(GENERAL, "AtomDamage", AtomDamage);
        BailCount = ini.Get_Int(GENERAL, "BailCount", BailCount);
        BallisticScatter = ini.Get_Lepton(GENERAL, "BallisticScatter", BallisticScatter);
        BridgeStrength = ini.Get_Int(GENERAL, "BridgeStrength", BridgeStrength);
        BuildSpeedBias = ini.Get_Fixed(GENERAL, "BuildSpeed", BuildSpeedBias);
        ConditionGreen = 1;
        ConditionRed = ini.Get_Fixed(GENERAL, "ConditionRed", ConditionRed);
        ConditionYellow = ini.Get_Fixed(GENERAL, "ConditionYellow", ConditionYellow);
        CrateRadius = ini.Get_Lepton(GENERAL, "CrateRadius", CrateRadius);
        CrushDistance = ini.Get_Lepton(GENERAL, "Crush", CrushDistance);
        DamageDelay = ini.Get_Fixed(GENERAL, "DamageDelay", DamageDelay);
        GapShroudRadius = ini.Get_Int(GENERAL, "GapRadius", GapShroudRadius);
        GemValue = ini.Get_Int(GENERAL, "GemValue", GemValue);
        GoldValue = ini.Get_Int(GENERAL, "GoldValue", GoldValue);
        IsParabombsInMultiplayer = ini.Get_Bool(GENERAL, "ParabombsInMultiplayer", IsParabombsInMultiplayer);
        Gravity = ini.Get_Int(GENERAL, "Gravity", Gravity);
        GrowthRate = ini.Get_Fixed(GENERAL, "GrowthRate", GrowthRate);
        HomingScatter = ini.Get_Lepton(GENERAL, "HomingScatter", HomingScatter);
        Incoming = ini.Get_MPHType(GENERAL, "Incoming", MPH_IMMOBILE);
        IronCurtainDuration = ini.Get_Fixed(GENERAL, "IronCurtain", IronCurtainDuration);
        IsAllyReveal = ini.Get_Bool(GENERAL, "AllyReveal", IsAllyReveal);
        IsMCVDeploy = ini.Get_Bool(GENERAL, "MCVUndeploy", IsMCVDeploy);
        MaxDamage = ini.Get_Int(GENERAL, "MaxDamage", MaxDamage);
        MinDamage = ini.Get_Int(GENERAL, "MinDamage", MinDamage);
        ProneDamageBias = ini.Get_Fixed(GENERAL, "ProneDamage", ProneDamageBias);
        QuakeDamagePercent = ini.Get_Fixed(GENERAL, "QuakeDamage", QuakeDamagePercent);
        QuakeChance = ini.Get_Fixed(GENERAL, "QuakeChance", QuakeChance);
        RefundPercent = ini.Get_Fixed(GENERAL, "RefundPercent", RefundPercent);
        RepairPercent = ini.Get_Fixed(GENERAL, "RepairPercent", RepairPercent);
        RepairStep = ini.Get_Int(GENERAL, "RepairStep", RepairStep);
        URepairPercent = ini.Get_Fixed(GENERAL, "URepairPercent", URepairPercent);
        URepairStep = ini.Get_Int(GENERAL, "URepairStep", URepairStep);
        RepairRate = ini.Get_Fixed(GENERAL, "RepairRate", RepairRate);
        ShroudRate = ini.Get_Fixed(GENERAL, "ShroudRate", ShroudRate);
        SpeakDelay = ini.Get_Fixed(GENERAL, "SpeakDelay", SpeakDelay);
        StrayDistance = ini.Get_Lepton(GENERAL, "Stray", StrayDistance);
        CloseEnoughDistance = ini.Get_Lepton(GENERAL, "CloseEnough", CloseEnoughDistance);
        TimerWarning = ini.Get_Fixed(GENERAL, "TimerWarning", TimerWarning);
        MovieTime = ini.Get_Fixed(GENERAL, "MovieTime", MovieTime);
        C4Delay = ini.Get_Fixed(GENERAL, "C4Delay", C4Delay);
        ChronoTechLevel = ini.Get_Int(GENERAL, "ChronoTechLevel", ChronoTechLevel);
        CrateTime = ini.Get_Fixed(GENERAL, "CrateRegen", CrateTime);
        VortexRange = ini.Get_Lepton(GENERAL, "VortexRange", VortexRange);
        VortexSpeed = MPHType(_Scale_To_256(ini.Get_Int(GENERAL, "VortexSpeed", VortexSpeed)));
        VortexDamage = ini.Get_Int(GENERAL, "VortexDamage", VortexDamage);
        VortexChance = ini.Get_Fixed(GENERAL, "VortexChance", VortexChance);

        ChronalVortex.Set_Range(VortexRange / CELL_LEPTON_W);
        ChronalVortex.Set_Speed(VortexSpeed);
        ChronalVortex.Set_Damage(VortexDamage);

        // ChronalVortex.Set_Range ( ini.Get_Int (GENERAL, "VortexRange", ChronalVortex.Get_Range() ) );
        // ChronalVortex.Set_Speed ( ini.Get_Int (GENERAL, "VortexSpeed", ChronalVortex.Get_Speed() ) );
        // ChronalVortex.Set_Damage ( ini.Get_Int (GENERAL, "VortexDamage", ChronalVortex.Get_Damage() ) );

        return (true);
    }
    return (false);
}

/***********************************************************************************************
 * RulesClass::MPlayer -- Fetch and process the multiplayer default settings.                  *
 *                                                                                             *
 *    This is used to set the default settings for the multiplayer system.                     *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the INI database.                                            *
 *                                                                                             *
 * OUTPUT:  bool; Was the multiplayer default override section found and processed?            *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/08/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool RulesClass::MPlayer(CCINIClass& ini)
{
    static char const* const MPLAYER = "MultiplayerDefaults";
    if (ini.Is_Present(MPLAYER)) {
        MPDefaultMoney = ini.Get_Int(MPLAYER, "Money", MPDefaultMoney);
        MPMaxMoney = ini.Get_Int(MPLAYER, "MaxMoney", MPMaxMoney);
        IsMPShadowGrow = ini.Get_Bool(MPLAYER, "ShadowGrow", IsMPShadowGrow);
        IsMPBasesOn = ini.Get_Bool(MPLAYER, "Bases", IsMPBasesOn);
        IsMPTiberiumGrow = ini.Get_Bool(MPLAYER, "OreGrows", IsMPTiberiumGrow);
        IsMPCrates = ini.Get_Bool(MPLAYER, "Crates", IsMPCrates);
        IsMPCaptureTheFlag = ini.Get_Bool(MPLAYER, "CaptureTheFlag", IsMPCaptureTheFlag);
        NetworkPorts.MPDefaultAIPlayers = ini.Get_Int(MPLAYER, "AIPlayers", NetworkPorts.MPDefaultAIPlayers);
        NetworkPorts.MPDefaultAIDifficulty = ini.Get_Int(MPLAYER, "AIDifficulty", NetworkPorts.MPDefaultAIDifficulty);
        NetworkPorts.MPDefaultTrueGrayHouse = ini.Get_Int(MPLAYER, "TrueGrayHouse", NetworkPorts.MPDefaultTrueGrayHouse);
        NetworkPorts.MPDefaultDirtyGreenHouse = ini.Get_Int(MPLAYER, "DirtyGreenHouse", NetworkPorts.MPDefaultDirtyGreenHouse);
        NetworkPorts.MPDefaultTechLevel = ini.Get_Int(MPLAYER, "TechLevel", NetworkPorts.MPDefaultTechLevel);
        NetworkPorts.MPDefaultUnitCount = ini.Get_Int(MPLAYER, "UnitCount", NetworkPorts.MPDefaultUnitCount);
        NetworkPorts.ExtendedCountries = ini.Get_Bool(MPLAYER, "ExtendedCountries", NetworkPorts.ExtendedCountries);
        NetworkPorts.ShowAftermathStatus = ini.Get_Bool(MPLAYER, "ShowAftermathStatus", NetworkPorts.ShowAftermathStatus);
        return (true);
    }
    return (false);
}

/***********************************************************************************************
 * RulesClass::Recharge -- Process the super weapon recharge statistics.                       *
 *                                                                                             *
 *    Use this to set the recharge times for the various super weapons available.              *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the database.                                                *
 *                                                                                             *
 * OUTPUT:  bool; Was the recharge section found and processed?                                *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/08/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool RulesClass::Recharge(CCINIClass& ini)
{
    static char const* const RECHARGE = "Recharge";
    if (ini.Is_Present(RECHARGE)) {
        SonarTime = ini.Get_Fixed(RECHARGE, "Sonar", SonarTime);
        ChronoTime = ini.Get_Fixed(RECHARGE, "Chrono", ChronoTime);
        ParaBombTime = ini.Get_Fixed(RECHARGE, "ParaBomb", ParaBombTime);
        ParaInfantryTime = ini.Get_Fixed(RECHARGE, "Paratrooper", ParaInfantryTime);
        SpyTime = ini.Get_Fixed(RECHARGE, "SpyPlane", SpyTime);
        IronCurtainTime = ini.Get_Fixed(RECHARGE, "IronCurtain", IronCurtainTime);
        GPSTime = ini.Get_Fixed(RECHARGE, "GPS", GPSTime);
        NukeTime = ini.Get_Fixed(RECHARGE, "Nuke", NukeTime);
        return (true);
    }
    return (false);
}

/***********************************************************************************************
 * RulesClass::Heap_Maximums -- Fetch and process the heap override values.                    *
 *                                                                                             *
 *    This fetches the maximum heap sizes from the database specified. The heaps will be       *
 *    initialized by this routine as indicated.                                                *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the INI database.                                            *
 *                                                                                             *
 * OUTPUT:  bool; Was the maximum section found and processed?                                 *
 *                                                                                             *
 * WARNINGS:   This process is catastrophic to any data currently existing in the heaps        *
 *             modified. This should only be processed during the game initialization stage.   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/08/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool RulesClass::Heap_Maximums(CCINIClass& ini)
{
    Object_Maximums(ini);

    /*
    **	Any heaps that use the maximums that were just loaded, must
    **	be initialized as necessary.
    */
    Warheads.Set_Heap(WarheadMax);
    new WarheadTypeClass("SA");
    new WarheadTypeClass("HE");
    new WarheadTypeClass("AP");
    new WarheadTypeClass("Fire");
    new WarheadTypeClass("HollowPoint");
    new WarheadTypeClass("Super");
    new WarheadTypeClass("Organic");
    new WarheadTypeClass("Nuke");
#ifdef FIXIT_CSII //	checked - ajw 9/28/98
    new WarheadTypeClass("Mechanical");
#endif

    Weapons.Set_Heap(WeaponMax);
    new WeaponTypeClass("Colt45");
    new WeaponTypeClass("ZSU-23");
    new WeaponTypeClass("Vulcan");
    new WeaponTypeClass("Maverick");
    new WeaponTypeClass("Camera");
    new WeaponTypeClass("FireballLauncher");
    new WeaponTypeClass("Sniper");
    new WeaponTypeClass("ChainGun");
    new WeaponTypeClass("Pistol");
    new WeaponTypeClass("M1Carbine");
    new WeaponTypeClass("Dragon");
    new WeaponTypeClass("Hellfire");
    new WeaponTypeClass("Grenade");
    new WeaponTypeClass("75mm");
    new WeaponTypeClass("90mm");
    new WeaponTypeClass("105mm");
    new WeaponTypeClass("120mm");
    new WeaponTypeClass("TurretGun");
    new WeaponTypeClass("MammothTusk");
    new WeaponTypeClass("155mm");
    new WeaponTypeClass("M60mg");
    new WeaponTypeClass("Napalm");
    new WeaponTypeClass("TeslaZap");
    new WeaponTypeClass("Nike");
    new WeaponTypeClass("8Inch");
    new WeaponTypeClass("Stinger");
    new WeaponTypeClass("TorpTube");
    new WeaponTypeClass("2Inch");
    new WeaponTypeClass("DepthCharge");
    new WeaponTypeClass("ParaBomb");
    new WeaponTypeClass("DogJaw");
    new WeaponTypeClass("Heal");
    new WeaponTypeClass("SCUD");
    new WeaponTypeClass("Flamer");
    new WeaponTypeClass("RedEye");

#ifdef FIXIT_ANTS
    new WeaponTypeClass("Mandible");
#endif

#ifdef FIXIT_CSII //	checked - ajw 9/28/98
    new WeaponTypeClass("PortaTesla");
    new WeaponTypeClass("GoodWrench");
    new WeaponTypeClass("SubSCUD");
    new WeaponTypeClass("TTankZap");
    new WeaponTypeClass("APTusk");
    new WeaponTypeClass("Democharge");
#endif
#ifdef FIXIT_CARRIER //	checked - ajw 9/28/98
    new WeaponTypeClass("AirAssault");
#endif

    return (true);
}

/*
**	Applies a rules file of a replay on top of the rules that the game started with.
*/
void RulesClass::Playback_Rules(CCINIClass& ini)
{
    Object_Maximums(ini);
    General(ini);
    Recharge(ini);
    AI(ini);
    Powerups(ini);
    Land_Types(ini);
    Themes(ini);
    IQ(ini);
    Objects(ini);
    Difficulty(ini);
}

/*
**	Fetches the maximum heap sizes, without changing the heaps.
*/
void RulesClass::Object_Maximums(CCINIClass& ini)
{
    /*
    **	Heap maximum values.
    */
    static char const* const MAXIMUMS = "Maximums";
    if (ini.Is_Present(MAXIMUMS)) {
        /*
        **	"Players" is not used, because the original rules.ini has the old limit of eight players.
        */
        AircraftMax = ini.Get_Int(MAXIMUMS, "Aircraft", AircraftMax);
        AnimMax = ini.Get_Int(MAXIMUMS, "Anim", AnimMax);
        BuildingMax = ini.Get_Int(MAXIMUMS, "Building", BuildingMax);
        BulletMax = ini.Get_Int(MAXIMUMS, "Bullet", BulletMax);
        FactoryMax = ini.Get_Int(MAXIMUMS, "Factory", FactoryMax);
        InfantryMax = ini.Get_Int(MAXIMUMS, "Infantry", InfantryMax);
        OverlayMax = ini.Get_Int(MAXIMUMS, "Overlay", OverlayMax);
        SmudgeMax = ini.Get_Int(MAXIMUMS, "Smudge", SmudgeMax);
        TeamMax = ini.Get_Int(MAXIMUMS, "Team", TeamMax);
        TeamTypeMax = ini.Get_Int(MAXIMUMS, "TeamType", TeamTypeMax);
        TemplateMax = ini.Get_Int(MAXIMUMS, "Template", TemplateMax);
        TerrainMax = ini.Get_Int(MAXIMUMS, "Terrain", TerrainMax);
        TriggerMax = ini.Get_Int(MAXIMUMS, "Trigger", TriggerMax);
        UnitMax = ini.Get_Int(MAXIMUMS, "Unit", UnitMax);
        VesselMax = ini.Get_Int(MAXIMUMS, "Vessel", VesselMax);
        ProjectileMax = ini.Get_Int(MAXIMUMS, "Projectile", ProjectileMax);
        WeaponMax = ini.Get_Int(MAXIMUMS, "Weapon", WeaponMax);
        WarheadMax = ini.Get_Int(MAXIMUMS, "Warhead", WarheadMax);
        TrigTypeMax = ini.Get_Int(MAXIMUMS, "TrigType", TrigTypeMax);
    }

    /*
    **	Special case: double maximum animations to accomodate lots of action
    */
    AnimMax = max(AnimMax, 200);
}

/***********************************************************************************************
 * RulesClass::AI -- Processes the AI control constants from the database.                     *
 *                                                                                             *
 *    This will examine the database specified and set the AI override values accordingly.     *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the INI database that holds the AI overrides.                *
 *                                                                                             *
 * OUTPUT:  bool; Was the AI section found and processed?                                      *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/08/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool RulesClass::AI(CCINIClass& ini)
{
    static char const* const AI = "AI";
    if (ini.Is_Present(AI)) {
        AttackInterval = ini.Get_Fixed(AI, "AttackInterval", AttackInterval);
        AttackDelay = ini.Get_Fixed(AI, "AttackDelay", AttackDelay);
        PatrolTime = ini.Get_Fixed(AI, "PatrolScan", PatrolTime);
        RepairThreshhold = ini.Get_Int(AI, "CreditReserve", RepairThreshhold);
        PathDelay = ini.Get_Fixed(AI, "PathDelay", PathDelay);
        TiberiumShortScan = ini.Get_Lepton(AI, "OreNearScan", TiberiumShortScan);
        TiberiumLongScan = ini.Get_Lepton(AI, "OreFarScan", TiberiumLongScan);
        AutocreateTime = ini.Get_Fixed(AI, "AutocreateTime", AutocreateTime);
        InfantryReserve = ini.Get_Int(AI, "InfantryReserve", InfantryReserve);
        InfantryBaseMult = ini.Get_Int(AI, "InfantryBaseMult", InfantryBaseMult);
        PowerSurplus = ini.Get_Int(AI, "PowerSurplus", PowerSurplus);
        BaseSizeAdd = ini.Get_Int(AI, "BaseSizeAdd", BaseSizeAdd);
        RefineryRatio = ini.Get_Fixed(AI, "RefineryRatio", RefineryRatio);
        RefineryLimit = ini.Get_Int(AI, "RefineryLimit", RefineryLimit);
        BarracksRatio = ini.Get_Fixed(AI, "BarracksRatio", BarracksRatio);
        BarracksLimit = ini.Get_Int(AI, "BarracksLimit", BarracksLimit);
        WarRatio = ini.Get_Fixed(AI, "WarRatio", WarRatio);
        WarLimit = ini.Get_Int(AI, "WarLimit", WarLimit);
        DefenseRatio = ini.Get_Fixed(AI, "DefenseRatio", DefenseRatio);
        DefenseLimit = ini.Get_Int(AI, "DefenseLimit", DefenseLimit);
        AARatio = ini.Get_Fixed(AI, "AARatio", AARatio);
        AALimit = ini.Get_Int(AI, "AALimit", AALimit);
        TeslaRatio = ini.Get_Fixed(AI, "TeslaRatio", TeslaRatio);
        TeslaLimit = ini.Get_Int(AI, "TeslaLimit", TeslaLimit);
        HelipadRatio = ini.Get_Fixed(AI, "HelipadRatio", HelipadRatio);
        HelipadLimit = ini.Get_Int(AI, "HelipadLimit", HelipadLimit);
        AirstripRatio = ini.Get_Fixed(AI, "AirstripRatio", AirstripRatio);
        AirstripLimit = ini.Get_Int(AI, "AirstripLimit", AirstripLimit);
        IsCompEasyBonus = ini.Get_Bool(AI, "CompEasyBonus", IsCompEasyBonus);
        IsComputerParanoid = ini.Get_Bool(AI, "Paranoid", IsComputerParanoid);
        IsFixAIAlly = ini.Get_Bool(AI, "FixAIAlly", IsFixAIAlly);
        IsNoAirThreatCheck = ini.Get_Bool(AI, "RemoveAITechupCheck", IsNoAirThreatCheck);
        if (ini.Get_Bool(AI, "ReenableAITechUpCheck", false)) {
            IsNoAirThreatCheck = false;
        }
        IsFixTopLeft = ini.Get_Bool(AI, "FixAISendingTanksTopLeft", IsFixTopLeft);
        AIGoldValue[DIFF_EASY] = ini.Get_Int(AI, "EasyAIGoldValue", AIGoldValue[DIFF_EASY]);
        AIGemValue[DIFF_EASY] = ini.Get_Int(AI, "EasyAIGemValue", AIGemValue[DIFF_EASY]);
        AIGoldValue[DIFF_NORMAL] = ini.Get_Int(AI, "NormalAIGoldValue", AIGoldValue[DIFF_NORMAL]);
        AIGemValue[DIFF_NORMAL] = ini.Get_Int(AI, "NormalAIGemValue", AIGemValue[DIFF_NORMAL]);
        AIGoldValue[DIFF_HARD] = ini.Get_Int(AI, "HardAIGoldValue", AIGoldValue[DIFF_HARD]);
        AIGemValue[DIFF_HARD] = ini.Get_Int(AI, "HardAIGemValue", AIGemValue[DIFF_HARD]);
        PowerEmergencyFraction = ini.Get_Fixed(AI, "PowerEmergency", PowerEmergencyFraction);
        return (true);
    }
    return (false);
}

/***********************************************************************************************
 * RulesClass::Powerups -- Process the powerup values from the database.                       *
 *                                                                                             *
 *    This will examine the database and initialize the powerup override values accordingly.   *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the INI database the the powerup values are to be            *
 *                   initialized from.                                                         *
 *                                                                                             *
 * OUTPUT:  bool; Was the powerup section found and processed?                                 *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/08/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool RulesClass::Powerups(CCINIClass& ini)
{
    static char const* const POWERUPS = "Powerups";
    if (ini.Is_Present(POWERUPS)) {
        for (CrateType crate = CRATE_FIRST; crate < CRATE_COUNT; crate++) {
            char buffer[128];
            if (ini.Get_String(POWERUPS, CrateNames[crate], "0,NONE", buffer, sizeof(buffer))) {

                /*
                **	Share odds.
                */
                char* token = strtok(buffer, ",");
                if (token) {
                    strtrim(token);
                    CrateShares[crate] = atoi(token);
                }

                /*
                **	Animation to use.
                */
                token = strtok(NULL, ",");
                if (token) {
                    strtrim(token);
                    CrateAnims[crate] = Anim_From_Name(token);
                }

                /*
                **	Optional data number.
                */
                token = strtok(NULL, ",");
                if (token != NULL) {
                    if (strpbrk(token, ".%") != NULL) {
                        CrateData[crate] = fixed(token) * 256;
                    } else {
                        strtrim(token);
                        CrateData[crate] = atoi(token);
                    }
                }
            }
        }
        return (true);
    }
    return (false);
}

/***********************************************************************************************
 * RulesClass::Land_Types -- Inits the land type values.                                       *
 *                                                                                             *
 *    This will set the land movement attributes from the database specified.                  *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the database that has the land value overrides.              *
 *                                                                                             *
 * OUTPUT:  bool; Was the land type sections found and processed?                              *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/08/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool RulesClass::Land_Types(CCINIClass& ini)
{
    /*
    **	Fetch the movement characteristic data for terrain types.
    */
    for (LandType land = LAND_FIRST; land < LAND_COUNT; land++) {
        static char const* _lands[LAND_COUNT] = {
            "Clear", "Road", "Water", "Rock", "Wall", "Ore", "Beach", "Rough", "River"};

        GroundType* gptr = &Ground[land];

        if (ini.Is_Present(_lands[land])) {
            gptr->Cost[SPEED_FOOT] = ini.Get_Fixed(_lands[land], "Foot", 1);
            gptr->Cost[SPEED_TRACK] = ini.Get_Fixed(_lands[land], "Track", 1);
            gptr->Cost[SPEED_WHEEL] = ini.Get_Fixed(_lands[land], "Wheel", 1);
            gptr->Cost[SPEED_WINGED] = fixed(1);
            gptr->Cost[SPEED_FLOAT] = ini.Get_Fixed(_lands[land], "Float", 1);
            gptr->Build = ini.Get_Bool(_lands[land], "Buildable", false);
        }
    }
    return (true);
}

/***********************************************************************************************
 * RulesClass::Themes -- Fetches the theme control values from the INI database.               *
 *                                                                                             *
 *    The musical theme availability is controlled by the scenario and the player's house      *
 *    choice. These controls can be specified in the theme control section of the INI          *
 *    database.                                                                                *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the INI database to process.                                 *
 *                                                                                             *
 * OUTPUT:  bool; Was the theme section found and processed?                                   *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/11/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool RulesClass::Themes(CCINIClass& ini)
{
    static char const* const THEMECONTROL = "ThemeControl";

    if (ini.Is_Present(THEMECONTROL)) {
        for (ThemeType theme = THEME_FIRST; theme < Theme.Max_Themes(); theme++) {
            if (ini.Is_Present(THEMECONTROL, Theme.Base_Name(theme))) {

                char buffer[128];
                int scen = 1;
                int owners = HOUSEF_ALLIES | HOUSEF_SOVIET | HOUSEF_OTHERS;

                ini.Get_String(THEMECONTROL, Theme.Base_Name(theme), "", buffer, sizeof(buffer));
                char const* token = strtok(buffer, ",");
                if (token != NULL) {
                    scen = atoi(token);
                }

                token = strtok(NULL, ",");
                if (token != NULL) {
                    owners = Owner_From_Name(token);
                }

                Theme.Set_Theme_Data(theme, scen, owners);
            }
        }
        return (true);
    }
    return (false);
}

/***********************************************************************************************
 * RulesClass::IQ -- Fetches the IQ control values from the INI database.                      *
 *                                                                                             *
 *    This will scan the database specified and retrieve the IQ control values from it. These  *
 *    IQ control values are what gives the IQ rating meaning. It fundimentally controls how    *
 *    the computer behaves.                                                                    *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the INI database to read the IQ controls from.               *
 *                                                                                             *
 * OUTPUT:  bool; Was the IQ section found and processed?                                      *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/11/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool RulesClass::IQ(CCINIClass& ini)
{
    static char const* const IQCONTROL = "IQ";
    if (ini.Is_Present(IQCONTROL)) {
        MaxIQ = ini.Get_Int(IQCONTROL, "MaxIQLevels", MaxIQ);
        IQSuperWeapons = ini.Get_Int(IQCONTROL, "SuperWeapons", IQSuperWeapons);
        IQProduction = ini.Get_Int(IQCONTROL, "Production", IQProduction);
        IQGuardArea = ini.Get_Int(IQCONTROL, "GuardArea", IQGuardArea);
        IQRepairSell = ini.Get_Int(IQCONTROL, "RepairSell", IQRepairSell);
        IQCrush = ini.Get_Int(IQCONTROL, "AutoCrush", IQCrush);
        IQScatter = ini.Get_Int(IQCONTROL, "Scatter", IQScatter);
        IQContentScan = ini.Get_Int(IQCONTROL, "ContentScan", IQContentScan);
        IQAircraft = ini.Get_Int(IQCONTROL, "Aircraft", IQAircraft);
        IQHarvester = ini.Get_Int(IQCONTROL, "Harvester", IQHarvester);
        IQSellBack = ini.Get_Int(IQCONTROL, "SellBack", IQSellBack);

        return (true);
    }
    return (false);
}

/***********************************************************************************************
 * RulesClass::Objects -- Fetch all the object characteristic values.                          *
 *                                                                                             *
 *    This will parse the specified INI database and fetch all the object characteristic       *
 *    values specified therein.                                                                *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the ini database to scan.                                    *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/10/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool RulesClass::Objects(CCINIClass& ini)
{
    /*
    **	Fetch the game object values from the rules file.
    */
    for (int index = 0; index < Warheads.Count(); index++) {
        Warheads.Ptr(index)->Read_INI(ini);
    }

    for (int proj = 0; proj < BulletTypes.Count(); proj++) {
        BulletTypes.Ptr(proj)->Read_INI(ini);
    }

    for (int windex = 0; windex < Weapons.Count(); windex++) {
        Weapons.Ptr(windex)->Read_INI(ini);
    }

    for (int uindex = 0; uindex < UnitTypes.Count(); uindex++) {
        UnitTypeClass* type = UnitTypes.Ptr(uindex);
        type->Read_INI(ini);
        VisualPorts.Set_CameoOrder(RTTI_UNITTYPE,
                                  type->Type,
                                  ini.Get_Int(type->Name(),
                                              "CameoOrder",
                                              VisualPorts.Get_CameoOrder(RTTI_UNITTYPE, type->Type)));
    }

    for (int iindex = 0; iindex < InfantryTypes.Count(); iindex++) {
        InfantryTypeClass* type = InfantryTypes.Ptr(iindex);
        type->Read_INI(ini);
        VisualPorts.Set_CameoOrder(RTTI_INFANTRYTYPE,
                                  type->Type,
                                  ini.Get_Int(type->Name(),
                                              "CameoOrder",
                                              VisualPorts.Get_CameoOrder(RTTI_INFANTRYTYPE, type->Type)));
    }

    for (int vindex = 0; vindex < VesselTypes.Count(); vindex++) {
        VesselTypeClass* type = VesselTypes.Ptr(vindex);
        type->Read_INI(ini);
        VisualPorts.Set_CameoOrder(RTTI_VESSELTYPE,
                                  type->Type,
                                  ini.Get_Int(type->Name(),
                                              "CameoOrder",
                                              VisualPorts.Get_CameoOrder(RTTI_VESSELTYPE, type->Type)));
    }

    for (int aindex = 0; aindex < AircraftTypes.Count(); aindex++) {
        AircraftTypeClass* type = AircraftTypes.Ptr(aindex);
        type->Read_INI(ini);
        VisualPorts.Set_CameoOrder(RTTI_AIRCRAFTTYPE,
                                  type->Type,
                                  ini.Get_Int(type->Name(),
                                              "CameoOrder",
                                              VisualPorts.Get_CameoOrder(RTTI_AIRCRAFTTYPE, type->Type)));
    }

    for (int bindex = 0; bindex < BuildingTypes.Count(); bindex++) {
        BuildingTypeClass* btype = BuildingTypes.Ptr(bindex);
        btype->Read_INI(ini);

        /*
        **	Optional building income from the ports. The current value is the fallback, so a
        **	map's rules keep the values of the rules files for the types they don't change.
        */
        StructType stype = btype->Type;
        if (stype >= STRUCT_FIRST && stype < STRUCT_COUNT) {
            ExtrasBuildingIncome& cash = ExtrasPorts.Buildings[stype];
            char const* section = btype->Name();
            cash.ProvidesCredits = ini.Get_Bool(section, "ProvidesCredits", cash.ProvidesCredits);
            cash.ProduceCashStartup = ini.Get_Int(section, "ProduceCashStartup", cash.ProduceCashStartup);
            cash.ProduceCashAmount = ini.Get_Int(section, "ProduceCashAmount", cash.ProduceCashAmount);
            cash.ProduceCashDelay = ini.Get_Int(section, "ProduceCashDelay", cash.ProduceCashDelay);
            if (cash.ProduceCashStartup < 0) {
                cash.ProduceCashStartup = 0;
            }
            if (cash.ProduceCashStartup > 100000) {
                cash.ProduceCashStartup = 100000;
            }
            if (cash.ProduceCashAmount < 0) {
                cash.ProduceCashAmount = 0;
            }
            if (cash.ProduceCashAmount > 100000) {
                cash.ProduceCashAmount = 100000;
            }
            if (cash.ProduceCashDelay < 0) {
                cash.ProduceCashDelay = 0;
            }
            if (cash.ProduceCashDelay > 100000) {
                cash.ProduceCashDelay = 100000;
            }
        }
        VisualPorts.Set_CameoOrder(RTTI_BUILDINGTYPE,
                                  btype->Type,
                                  ini.Get_Int(btype->Name(),
                                              "CameoOrder",
                                              VisualPorts.Get_CameoOrder(RTTI_BUILDINGTYPE, btype->Type)));
    }

    /*
    **	Fetch the house attribute override values.
    */
    for (HousesType house = HOUSE_FIRST; house < HOUSE_COUNT; house++) {
        HouseTypeClass::As_Reference(house).Read_INI(ini);
    }

    /*
    **	Fetch the mission control values.
    */
    for (MissionType mission = MISSION_FIRST; mission < MISSION_COUNT; mission++) {
        MissionControlClass* miss = &MissionControl[mission];
        miss->Mission = mission;
        miss->Read_INI(ini);
    }

    return (true);
}

/***********************************************************************************************
 * RulesClass::Difficulty -- Fetch the various difficulty group settings.                      *
 *                                                                                             *
 *    This routine is used to fetch the various group settings for the difficulty levels.      *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the INI database that has the difficulty setting values.     *
 *                                                                                             *
 * OUTPUT:  bool; Was the difficulty section found and processed.                              *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/10/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool RulesClass::Difficulty(CCINIClass& ini)
{
#ifndef REMASTER_BUILD
    Difficulty_Get(ini, Diff[DIFF_EASY], "Easy");
    Difficulty_Get(ini, Diff[DIFF_NORMAL], "Normal");
    Difficulty_Get(ini, Diff[DIFF_HARD], "Difficult");
#endif
    return (true);
}

/***********************************************************************************************
 * Is_MCV_Deploy -- Check if MCV can be deployed.                                              *
 *                                                                                             *
 *    This routine is used to check if the Construction Yard can revert back into an MCV.      *
 *    It allows the special variables to override anything set by the rules.                   *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Can the Construction Yard revert back into an MCV.                           *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/24/2019 SKY : Created.                                                                 *
 *=============================================================================================*/
bool Is_MCV_Deploy()
{
    return Special.UseMCVDeploy ? Special.IsMCVDeploy : Rule.IsMCVDeploy;
}

/*
**	A copy of everything that the rules can change, made before the first scenario is read.
*/
static struct
{
    bool IsSaved;
    char* Warheads;
    char* Bullets;
    char* Weapons;
    char* Units;
    char* Infantry;
    char* Vessels;
    char* Aircraft;
    char* Buildings;
    char* Houses;
    int CrateShares[CRATE_COUNT];
    int CrateData[CRATE_COUNT];
    AnimType CrateAnims[CRATE_COUNT];
    char Ground[sizeof(::Ground)];
    char Missions[sizeof(::MissionControl)];
} _defaults;
static RulesClass _default_rules;

template <class T> static char* Save_Types(TFixedIHeapClass<T>& heap)
{
    char* saved = new char[heap.Count() * sizeof(T)];
    for (int index = 0; index < heap.Count(); index++) {
        memcpy(saved + index * sizeof(T), (void const*)heap.Ptr(index), sizeof(T));
    }
    return (saved);
}

template <class T> static void Restore_Types(TFixedIHeapClass<T>& heap, char const* saved)
{
    for (int index = 0; index < heap.Count(); index++) {
        memcpy((void*)heap.Ptr(index), saved + index * sizeof(T), sizeof(T));
    }
}

/*
**	The artwork pointers depend on the theater and don't come from the rules. They must keep
**	their current value.
*/
template <class T> static void Restore_Object_Type(T* type, char const* saved)
{
    void const* image = type->ImageData;
    Rect* dimensions = type->DimensionData;
    void const* radar = type->RadarIcon;

    memcpy((void*)type, saved, sizeof(T));

    type->ImageData = image;
    type->DimensionData = dimensions;
    type->RadarIcon = radar;
}

template <class T> static void Restore_Techno_Types(TFixedIHeapClass<T>& heap, char const* saved)
{
    for (int index = 0; index < heap.Count(); index++) {
        T* type = heap.Ptr(index);
        void const* cameo = type->CameoData;
        Restore_Object_Type(type, saved + index * sizeof(T));
        type->CameoData = cameo;
    }
}

/*
**	The artwork that an object type started with, and the name of what it has now.
*/
struct ArtworkType
{
    ArtworkType(TechnoTypeClass* type);
    void Load(TechnoTypeClass* type);

    std::string Name;
    std::string Current;
    void const* Image;
    void const* Cameo;
    void const* Buildup;
    BuildingTypeClass::AnimControlType Anim;
    int MaxSize;
};
static std::vector<ArtworkType> _artwork;

static void Set_Image(ObjectTypeClass* type, void const* image)
{
    if (type->ImageData != image) {
        type->ImageData = image;

        /*
        **	These are the sizes of the frames of the old image.
        */
        delete[] type->DimensionData;
        type->DimensionData = NULL;
    }
}

static void const* Find_Shape(std::string const& name, char const* suffix = "SHP")
{
    return (MFCD::Retrieve((name + "." + suffix).c_str()));
}

ArtworkType::ArtworkType(TechnoTypeClass* type)
    : Name(type->Graphic_Name())
    , Current(Name)
    , Image(type->ImageData)
    , Cameo(type->CameoData)
    , Buildup(NULL)
    , MaxSize(0)
{
    memset(&Anim, 0, sizeof(Anim));
    if (type->What_Am_I() == RTTI_BUILDINGTYPE) {
        Buildup = ((BuildingTypeClass*)type)->BuildupData;
        Anim = ((BuildingTypeClass*)type)->Anims[BSTATE_CONSTRUCTION];
    } else if (type->What_Am_I() == RTTI_UNITTYPE) {
        MaxSize = ((UnitTypeClass*)type)->MaxSize;
    }
}

/*
**	Gives the object type the artwork that belongs to its current name. It keeps the original artwork
**	for the files that don't exist.
*/
void ArtworkType::Load(TechnoTypeClass* type)
{
    std::string const name = type->Graphic_Name();
    BuildingTypeClass* building = type->What_Am_I() == RTTI_BUILDINGTYPE ? (BuildingTypeClass*)type : NULL;
    UnitTypeClass* unit = type->What_Am_I() == RTTI_UNITTYPE ? (UnitTypeClass*)type : NULL;
    bool const is_theater = building != NULL && building->IsTheater;

    /*
    **	The artwork of these buildings can have been loaded for another theater.
    */
    if (name == Current && !is_theater) {
        return;
    }
    Current = name;

    void const* image = NULL;
    void const* cameo = NULL;
    void const* buildup = NULL;
    if (is_theater) {
        char const* suffix = Theaters[Scen.Theater].Suffix;
        image = Find_Shape(name, suffix);
        buildup = Find_Shape(name + "MAKE", suffix);
        if (image == NULL && name != Name) {
            image = Find_Shape(name);
            if (image == NULL) {
                image = Find_Shape(Name, suffix);
                buildup = Find_Shape(Name + "MAKE", suffix);
            }
        }
    } else {
        if (name != Name) {
            image = Find_Shape(name);
        }
        if (image == NULL) {
            image = Image;
            buildup = Buildup;
        } else {
            buildup = Find_Shape(name + "MAKE");
            if (buildup == NULL) {
                buildup = Buildup;
            }
        }
    }
    if (name != Name) {
        std::string icon = (type->What_Am_I() == RTTI_INFANTRYTYPE ? name.substr(0, 4) : name) + "ICON";
        if (building != NULL && building->IsFake) {
            icon[3] = 'F';
        }
        cameo = Find_Shape(icon);
    }

    Set_Image(type, image);
    type->CameoData = cameo != NULL ? cameo : Cameo;

    if (unit != NULL) {
        unit->MaxSize = MaxSize;
        if (image != Image) {
            unit->MaxSize = max(max((int)Get_Build_Frame_Width(image), (int)Get_Build_Frame_Height(image)), 8);
        }
    }

    if (building != NULL) {
        building->BuildupData = buildup;
        if (buildup == Buildup && !is_theater) {
            building->Anims[BSTATE_CONSTRUCTION] = Anim;
        } else if (buildup != NULL) {
            int const count = Get_Build_Frame_Count(buildup);
            int const time = is_theater ? 5 * TICKS_PER_SECOND : (int)(Rule.BuildupTime * TICKS_PER_MINUTE);
            building->Init_Anim(BSTATE_CONSTRUCTION, 0, count, count > 0 ? time / count : 1);
        }
    }
}

template <class T> static void Save_Artworks(TFixedIHeapClass<T>& heap)
{
    for (int index = 0; index < heap.Count(); index++) {
        _artwork.push_back(ArtworkType(heap.Ptr(index)));
    }
}

template <class T> static void Load_Artworks(TFixedIHeapClass<T>& heap, size_t& entry)
{
    for (int index = 0; index < heap.Count(); index++) {
        _artwork[entry++].Load(heap.Ptr(index));
    }
}

/***********************************************************************************************
 * RulesClass::Load_Changed_Artwork -- Load the artwork that the scenario asks for.            *
 *                                                                                             *
 *    The artwork of the objects is loaded when the game starts. The rules of a scenario can   *
 *    change it with the "Image" setting. This also undoes the changes of an earlier scenario. *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Call this after the rules and the theater of the scenario are set.              *
 *=============================================================================================*/
void RulesClass::Load_Changed_Artwork(void)
{
    if (!_artwork.empty()) {
        size_t entry = 0;
        Load_Artworks(UnitTypes, entry);
        Load_Artworks(InfantryTypes, entry);
        Load_Artworks(VesselTypes, entry);
        Load_Artworks(AircraftTypes, entry);
        Load_Artworks(BuildingTypes, entry);
    }
}

/***********************************************************************************************
 * RulesClass::Save_Defaults -- Remember the current rules for Reset.                          *
 *                                                                                             *
 *    Call this once, when the rules files and the artwork are loaded.                         *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *=============================================================================================*/
void RulesClass::Save_Defaults(void)
{
    if (_defaults.IsSaved) {
        return;
    }

    _defaults.Warheads = Save_Types(Warheads);
    _defaults.Bullets = Save_Types(BulletTypes);
    _defaults.Weapons = Save_Types(Weapons);
    _defaults.Units = Save_Types(UnitTypes);
    _defaults.Infantry = Save_Types(InfantryTypes);
    _defaults.Vessels = Save_Types(VesselTypes);
    _defaults.Aircraft = Save_Types(AircraftTypes);
    _defaults.Buildings = Save_Types(BuildingTypes);
    _defaults.Houses = Save_Types(HouseTypes);
    memcpy(_defaults.CrateShares, CrateShares, sizeof(CrateShares));
    memcpy(_defaults.CrateData, CrateData, sizeof(CrateData));
    memcpy(_defaults.CrateAnims, CrateAnims, sizeof(CrateAnims));
    memcpy(_defaults.Ground, (void const*)Ground, sizeof(Ground));
    memcpy(_defaults.Missions, (void const*)MissionControl, sizeof(MissionControl));
    Theme.Save_Theme_Data();
    _default_rules = *this;
    _defaults.IsSaved = true;
}

/***********************************************************************************************
 * RulesClass::Reset -- Give all rules their value from the rules files.                       *
 *                                                                                             *
 *    A map can change a setting that the rules files don't have. Reading the rules files again*
 *    would keep that value, and players who played different maps before would lose sync.     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Read the rules of the scenario after this.                                      *
 *=============================================================================================*/
void RulesClass::Reset(void)
{
    /*
    **	A time quake queued on one map must not carry over to the next map.
    */
#ifdef FIXIT_CSII
    TimeQuake = false;
    TimeQuakeCenter = 0;
    TimeQuakeCount = 0;
    PendingTimeQuake = false;
    PendingTimeQuakeCount = 0;
    for (int index = 0; index < MAX_TIME_QUAKES; index++) {
        TimeQuakeCenters[index] = 0;
        PendingTimeQuakeCenters[index] = 0;
    }
#endif

    if (_defaults.IsSaved) {
        Restore_Types(Warheads, _defaults.Warheads);
        Restore_Types(Weapons, _defaults.Weapons);
        Restore_Types(HouseTypes, _defaults.Houses);
        for (int index = 0; index < BulletTypes.Count(); index++) {
            Restore_Object_Type(BulletTypes.Ptr(index), _defaults.Bullets + index * sizeof(BulletTypeClass));
        }
        Restore_Techno_Types(UnitTypes, _defaults.Units);
        Restore_Techno_Types(InfantryTypes, _defaults.Infantry);
        Restore_Techno_Types(VesselTypes, _defaults.Vessels);
        Restore_Techno_Types(AircraftTypes, _defaults.Aircraft);

        /*
        **	The construction animation of a building can depend on the theater too.
        */
        for (int index = 0; index < BuildingTypes.Count(); index++) {
            BuildingTypeClass* type = BuildingTypes.Ptr(index);
            void const* cameo = type->CameoData;
            void const* buildup = type->BuildupData;
            BuildingTypeClass::AnimControlType anim = type->Anims[BSTATE_CONSTRUCTION];
            Restore_Object_Type(type, _defaults.Buildings + index * sizeof(BuildingTypeClass));
            type->CameoData = cameo;
            type->BuildupData = buildup;
            type->Anims[BSTATE_CONSTRUCTION] = anim;
        }

        memcpy(CrateShares, _defaults.CrateShares, sizeof(CrateShares));
        memcpy(CrateData, _defaults.CrateData, sizeof(CrateData));
        memcpy(CrateAnims, _defaults.CrateAnims, sizeof(CrateAnims));
        memcpy((void*)Ground, _defaults.Ground, sizeof(Ground));
        memcpy((void*)MissionControl, _defaults.Missions, sizeof(MissionControl));
        Theme.Restore_Theme_Data();

        /*
        **	The health and resource bar modes are choices of the player, not rules.
        */
        eHealthBarDisplayMode healthbar = HealthBarDisplayMode;
        eResourceBarDisplayMode resourcebar = ResourceBarDisplayMode;
        *this = _default_rules;
        HealthBarDisplayMode = healthbar;
        ResourceBarDisplayMode = resourcebar;
    }

#ifdef FIXIT_NAME_OVERRIDE
    for (int index = 0; index < ARRAY_SIZE(NameOverride); index++) {
        if (NameOverride[index] != NULL) {
            free((void*)NameOverride[index]);
        }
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

    General(RuleINI);
    Recharge(RuleINI);
    AI(RuleINI);
    Powerups(RuleINI);
    Land_Types(RuleINI);
    Themes(RuleINI);
    IQ(RuleINI);
    Objects(RuleINI);
    Difficulty(RuleINI);
#ifdef FIXIT_CSII //	checked - ajw 9/28/98 - Except does this _change_ any rules, or just add to them? - Just adds.
    General(AftermathINI);
    Recharge(AftermathINI);
    AI(AftermathINI);
    Powerups(AftermathINI);
    Land_Types(AftermathINI);
    Themes(AftermathINI);
    IQ(AftermathINI);
    Objects(AftermathINI);
    Difficulty(AftermathINI);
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
    **	The first scenario hasn't changed the artwork yet.
    */
    if (_artwork.empty()) {
        Save_Artworks(UnitTypes);
        Save_Artworks(InfantryTypes);
        Save_Artworks(VesselTypes);
        Save_Artworks(AircraftTypes);
        Save_Artworks(BuildingTypes);
    }
}
