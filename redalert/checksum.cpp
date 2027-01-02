// RedAlert1-NG
//
// This program is free software: you can redistribute it and/or modify it under the terms of the GNU
// General Public License as published by the Free Software Foundation, either version 3 of the License,
// or (at your option) any later version.

#include "function.h"
#include "checksum.h"
#include "vortex.h"
#ifndef REMASTER_BUILD
#include "planning.h"
#endif

static unsigned int const START_VALUE = 0x811C9DC5u;

GameChecksumClass::GameChecksumClass(void)
    : Value(START_VALUE)
{
    memset(Sections, 0, sizeof(Sections));
}

char const* GameChecksumClass::Section_Name(int section)
{
    static char const* const _names[SECTION_COUNT] = {
        "Random",
        "Scenario",
        "House",
        "Team",
        "Trigger",
        "Factory",
        "Infantry",
        "Unit",
        "Vessel",
        "Aircraft",
        "Building",
        "Bullet",
        "Anim",
        "Terrain",
        "Cell",
        "Map",
        "Layer",
    };
    return _names[section];
}

void GameChecksumClass::End_Section(SectionType section)
{
    Sections[section] = Value;
    Value = START_VALUE;
}

void GameChecksumClass::Add(fixed const& value)
{
    unsigned int raw = 0;
    static_assert(sizeof(raw) == sizeof(value), "a fixed point number has another size");
    memcpy(&raw, (void const*)&value, sizeof(raw));
    Add(raw);
}

void GameChecksumClass::Add(FacingClass const& facing)
{
    Add((unsigned)facing.Current() | ((unsigned)facing.Desired() << 8));
}

void GameChecksumClass::Add_Target(AbstractClass const* object)
{
    Add(object != NULL ? object->As_Target() : TARGET_NONE);
}

void GameChecksumClass::Add_Stage(StageClass const& stage)
{
    Add(stage.Stage);
    Add_Timer(stage.Timer);
    Add(stage.Rate);
}

void GameChecksumClass::Add_Door(DoorClass const& door)
{
    Add_Stage(door.Control);
    Add(door.Stages);
    Add(door.State);
}

/*
**	Not included: IsToDisplay, IsSelected, IsSelectedMask.
*/
void GameChecksumClass::Add_Object(ObjectClass const& object)
{
    Add(object.As_Target());
    Add(object.Coord);
    Add(object.Height);
    Add(object.IsActive);
    Add(object.IsRecentlyCreated);
    Add(object.IsDown);
    Add(object.IsToDamage);
    Add(object.IsInLimbo);
    Add(object.IsAnimAttached);
    Add(object.IsFalling);
    Add(object.Riser);
    Add_Target(object.Next);
    Add(object.Trigger.Is_Valid() ? object.Trigger->As_Target() : TARGET_NONE);
    Add(object.Strength);
}

/*
**	Not included: IsOwnedByPlayer, IsDiscoveredByPlayer, IsDiscoveredByPlayerMask,
**	IsDiscoveredByComputer, the flashing after a click, and the old radio messages, which only the debug screen shows.
*/
void GameChecksumClass::Add_Techno(TechnoClass const& techno)
{
    Add_Object(techno);

    Add(techno.Mission);
    Add(techno.SuspendedMission);
    Add(techno.MissionQueue);
    Add(techno.Status);
    Add_Timer(techno.MissionClass::Timer);
    Add_Target(techno.Radio);

    Add_Stage(techno);
    Add(techno.Quantity);
    Add_Target(techno.CargoHold);
    Add_Door(techno);

    Add(techno.Crew.Kills);
    Add(techno.IsUseless);
    Add(techno.IsTickedOff);
    Add(techno.IsCloakable);
    Add(techno.IsLeader);
    Add(techno.IsALoaner);
    Add(techno.IsLocked);
    Add(techno.IsInRecoilState);
    Add(techno.IsTethered);
    Add(techno.IsALemon);
    Add(techno.IsSecondShot);
    Add(techno.ArmorBias);
    Add(techno.FirepowerBias);
    Add_Timer(techno.IdleTimer);
    Add_Timer(techno.IronCurtainCountDown);
    Add_Set(techno.SpiedBy);
    Add(techno.ArchiveTarget);
    Add(techno.Owner());
    Add(techno.Cloak);
    Add_Stage(techno.CloakingDevice);
    Add_Timer(techno.CloakDelay);
    Add(techno.TarCom);
    Add(techno.SuspendedTarCom);
    Add(techno.PrimaryFacing);
    Add_Timer(techno.Arm);
    Add(techno.Ammo);
    Add(techno.ElectricZapDelay);
    Add(techno.ElectricZapTarget);
    Add(techno.ElectricZapWhich);
    Add(techno.PurchasePrice);
}

/*
**	Not included: Group, XFormOffset and YFormOffset, which the team keys change for the local player only.
*/
void GameChecksumClass::Add_Foot(FootClass const& foot)
{
    Add_Techno(foot);

    Add(foot.IsScanLimited);
    Add(foot.IsInitiated);
    Add(foot.IsNewNavCom);
    Add(foot.IsPlanningToLook);
    Add(foot.IsDeploying);
    Add(foot.IsFiring);
    Add(foot.IsRotating);
    Add(foot.IsDriving);
    Add(foot.IsUnloading);
    Add(foot.IsFormationMove);
    Add(foot.IsNavQueueLoop);
    Add(foot.IsScattering);
    Add(foot.IsMovingOntoBridge);
    Add(foot.Speed);
    Add(foot.SpeedBias);
    Add(foot.NavCom);
    Add(foot.SuspendedNavCom);
    for (int index = 0; index < ARRAY_SIZE(foot.NavQueue); index++) {
        Add(foot.NavQueue[index]);
    }
    Add(foot.Team.Is_Valid() ? foot.Team->As_Target() : TARGET_NONE);
    Add_Target(foot.Member);

    /*
    **	What comes after the end of a path is not used.
    */
    for (int index = 0; index < ARRAY_SIZE(foot.Path); index++) {
        Add(foot.Path[index]);
        if (foot.Path[index] == FACING_NONE) {
            break;
        }
    }
    Add(foot.PathThreshhold);
    Add_Timer(foot.PathDelay);
    Add(foot.TryTryAgain);
    Add_Timer(foot.BaseAttackTimer);
    Add(foot.FormationSpeed);
    Add(foot.FormationMaxSpeed);
    Add(foot.HeadToCoord);
}

void GameChecksumClass::Add_Drive(DriveClass const& drive)
{
    Add_Foot(drive);

    Add(drive.IsHarvesting);
    Add(drive.IsMoebius);
    Add_Timer(drive.MoebiusCountDown);
    Add(drive.MoebiusCell);
    Add(drive.IsTurretLockedDown);
    Add(drive.IsOnShortTrack);
    Add(drive.SpeedAccum);
    Add(drive.TrackNumber);
    Add(drive.TrackIndex);
}

void GameChecksumClass::Add_Fly(FlyClass const& fly)
{
    Add(fly.SpeedAccum);
    Add(fly.SpeedAdd);
}

/*
**	Not included: IsPlayerControl, IsRecalcNeeded, IsToLook, IsMaxedOut, IsDiscovered, IsVisionary, the
**	speech and screen shake timers, the names, the counters for the score screen, and the credits and
**	radar on the sidebar.
*/
void GameChecksumClass::Add_House(HouseClass const& house)
{
    int index;

    Add(house.Class->House);
    Add(house.ActLike);
    Add(house.Difficulty);
    Add(house.RemapColor);
    Add(house.FirepowerBias);
    Add(house.GroundspeedBias);
    Add(house.AirspeedBias);
    Add(house.ArmorBias);
    Add(house.ROFBias);
    Add(house.CostBias);
    Add(house.BuildSpeedBias);
    Add(house.RepairDelay);
    Add(house.BuildDelay);

    Add(house.Control.IQ);
    Add(house.Control.TechLevel);
    Add_Set(house.Control.Allies);
    Add(house.Control.MaxUnit);
    Add(house.Control.MaxBuilding);
    Add(house.Control.MaxInfantry);
    Add(house.Control.MaxVessel);
    Add(house.Control.MaxAircraft);
    Add(house.Control.InitialCredits);
    Add(house.Control.Edge);

    Add(house.IsActive);
    Add(house.IsHuman);
    Add(house.WasHuman);
    Add(house.IsStarted);
    Add(house.IsAlerted);
    Add(house.IsBaseBuilding);
    Add(house.IsDefeated);
    Add(house.IsToDie);
    Add(house.IsToWin);
    Add(house.IsToLose);
    Add(house.IsCivEvacuated);
    Add(house.IsTiberiumShort);
    Add(house.IsSpied);
    Add(house.IsThieved);
    Add(house.DidRepair);
    Add(house.IsGPSActive);
    Add(house.IsBuiltSomething);
    Add(house.IsResigner);
    Add(house.IsGiverUpper);
    Add(house.IsParanoid);
    Add(house.IsQueuedMovementToggle);
    Add(house.IQ);
    Add(house.State);
    for (index = 0; index < SPC_COUNT; index++) {
        Add_Super(house.SuperWeapon[index]);
    }

    Add(house.JustBuiltStructure);
    Add(house.JustBuiltInfantry);
    Add(house.JustBuiltUnit);
    Add(house.JustBuiltAircraft);
    Add(house.JustBuiltVessel);
    Add(house.Blockage);
    Add_Timer(house.RepairTimer);
    Add_Timer(house.AlertTime);
    Add_Timer(house.BorrowedTime);

    Add_Set(house.Tracking().BScan);
    Add_Set(house.Tracking().ActiveBScan);
    Add_Set(house.Tracking().OldBScan);
    Add_Set(house.Tracking().UScan);
    Add_Set(house.Tracking().ActiveUScan);
    Add_Set(house.Tracking().OldUScan);
    Add_Set(house.Tracking().IScan);
    Add_Set(house.Tracking().ActiveIScan);
    Add_Set(house.Tracking().OldIScan);
    Add_Set(house.Tracking().AScan);
    Add_Set(house.Tracking().ActiveAScan);
    Add_Set(house.Tracking().OldAScan);
    Add_Set(house.Tracking().VScan);
    Add_Set(house.Tracking().ActiveVScan);
    Add_Set(house.Tracking().OldVScan);

    Add(house.CreditsSpent);
    Add(house.HarvestedCredits);
    Add(house.StolenBuildingsCredits);
    Add(house.CurUnits);
    Add(house.CurBuildings);
    Add(house.CurInfantry);
    Add(house.CurVessels);
    Add(house.CurAircraft);
    Add(house.Tiberium);
    Add(house.Credits);
    Add(house.Capacity);
    Add(house.AircraftFactories);
    Add(house.InfantryFactories);
    Add(house.UnitFactories);
    Add(house.VesselFactories);
    Add(house.BuildingFactories);
    Add(house.Power);
    Add(house.Drain);
    Add(house.AircraftFactory);
    Add(house.InfantryFactory);
    Add(house.UnitFactory);
    Add(house.VesselFactory);
    Add(house.BuildingFactory);

    Add(house.FlagLocation);
    Add(house.FlagHome);
    for (index = 0; index < HOUSE_LIMIT; index++) {
        Add(house.UnitsKilled[index]);
        Add(house.BuildingsKilled[index]);
    }
    Add(house.UnitsLost);
    Add(house.BuildingsLost);
    Add(house.WhoLastHurtMe);
    Add(house.StartLocationOverride);
    Add(house.Center);
    Add(house.Radius);
    for (index = 0; index < ZONE_COUNT; index++) {
        Add(house.ZoneInfo[index].AirDefense);
        Add(house.ZoneInfo[index].ArmorDefense);
        Add(house.ZoneInfo[index].InfantryDefense);
    }
    Add(house.LATime);
    Add(house.LAType);
    Add(house.LAZone);
    Add(house.LAEnemy);
    Add(house.ToCapture);
    Add_Set(house.RadarSpied);
    Add(house.PointTotal);
    Add(house.PreferredTarget);
    for (index = 0; index < STRUCT_COUNT; index++) {
        Add(const_cast<HouseClass&>(house).Get_Quantity((StructType)index));
    }
    for (index = 0; index < UNIT_COUNT; index++) {
        Add(house.Tracking().UQuantity[index]);
    }
    for (index = 0; index < INFANTRY_COUNT; index++) {
        Add(house.Tracking().IQuantity[index]);
    }
    for (index = 0; index < AIRCRAFT_COUNT; index++) {
        Add(house.Tracking().AQuantity[index]);
    }
    for (index = 0; index < VESSEL_COUNT; index++) {
        Add(house.Tracking().VQuantity[index]);
    }
    Add_Timer(house.Attack);
    Add(house.Enemy);
    Add_Timer(house.AITimer);
    Add(house.UnitToTeleport);
    Add(house.BuildStructure);
    Add(house.BuildUnit);
    Add(house.BuildInfantry);
    Add(house.BuildAircraft);
    Add(house.BuildVessel);
    Add(house.NukeDest);
    Add_Set(house.Allies);
    Add_Timer(house.DamageTime);
    Add_Timer(house.TeamTime);
    Add_Timer(house.TriggerTime);
    for (index = 0; index < MAP_TOTAL_REGIONS; index++) {
        Add(house.Regions[index].Threat_Value());
    }

    /*
    **	The triggers of a house run in the order of this list.
    */
    DynamicVectorClass<TriggerClass*> const& triggers = HouseTriggers[house.Class->House];
    for (index = 0; index < triggers.Count(); index++) {
        Add(triggers[index]->As_Target());
    }
}

/*
**	Not included: what is shown and said about it.
*/
void GameChecksumClass::Add_Super(SuperClass const& super)
{
    Add(super.IsPowered);
    Add(super.IsPresent);
    Add(super.IsOneTime);
    Add(super.IsReady);
    Add_Timer(super.Control);
    Add(super.RechargeTime);
}

void GameChecksumClass::Add_Team(TeamClass const& team)
{
    Add(team.As_Target());
    Add(team.Class->As_Target());
    Add(team.House->Class->House);
    Add(team.IsForcedActive);
    Add(team.IsHasBeen);
    Add(team.IsFullStrength);
    Add(team.IsUnderStrength);
    Add(team.IsReforming);
    Add(team.IsLagging);
    Add(team.IsAltered);
    Add(team.JustAltered);
    Add(team.IsMoving);
    Add(team.IsNextMission);
    Add(team.IsLeaveMap);
    Add(team.Suspended);
    Add(team.Zone);
    Add(team.ClosestMember);
    Add(team.MissionTarget);
    Add(team.Target);
    Add(team.Total);
    Add(team.Risk);
    Add(team.Formation);
    Add_Timer(team.SuspendTimer);
    Add(team.Trigger.Is_Valid() ? team.Trigger->As_Target() : TARGET_NONE);
    Add(team.CurrentMission);
    Add_Timer(team.TimeOut);
    Add_Target(team.Member);
    for (int index = 0; index < ARRAY_SIZE(team.Quantity); index++) {
        Add(team.Quantity[index]);
    }
}

void GameChecksumClass::Add_Trigger(TriggerClass const& trigger)
{
    Add(trigger.As_Target());
    Add(trigger.Class->As_Target());
    Add(trigger.Event1.IsTripped);
    Add_Timer(trigger.Event1.Timer);
    Add(trigger.Event2.IsTripped);
    Add_Timer(trigger.Event2.Timer);
    Add(trigger.IsActive);
    Add(trigger.AttachCount);
    Add(trigger.Cell);
}

void GameChecksumClass::Add_Factory(FactoryClass const& factory)
{
    Add(factory.ID);
    Add_Stage(factory);
    Add(factory.IsSuspended);
    Add(factory.IsBlocked);
    Add(factory.Balance);
    Add(factory.OriginalBalance);
    Add_Target(factory.Object);
    Add(factory.SpecialItem);
    Add(factory.House != NULL ? factory.House->Class->House : HOUSE_NONE);
}

/*
**	Not included: what the local player has mapped, the cursor and the radar, and the objects that overlap
**	the cell, since a selected object overlaps more cells.
*/
void GameChecksumClass::Add_Cell(CellClass const& cell)
{
    Add((unsigned)cell.TType | ((unsigned)cell.TIcon << 16));
    Add((unsigned char)cell.Overlay | ((unsigned)cell.OverlayData << 8) | ((unsigned)(unsigned char)cell.Smudge << 16)
        | ((unsigned)cell.SmudgeData << 24));
    Add((unsigned char)cell.Owner | ((unsigned)(unsigned char)cell.InfType << 8)
        | ((unsigned)cell.Flag.Composite << 16) | ((unsigned)cell.IsFlagged << 24));
    Add((unsigned char)cell.Land | ((unsigned)(unsigned char)cell.OverrideLand << 8));
    Add_Set(cell.Jammed);

    unsigned int zones = 0;
    for (int index = 0; index < MZONE_COUNT; index++) {
        zones = zones * 257 + cell.Zones[index];
    }
    Add(zones);

    if (cell.Trigger.Is_Valid()) {
        Add(cell.Trigger->As_Target());
    }
    if (cell.OccupierPtr != NULL) {
        Add_Target(cell.OccupierPtr);
    }
}

/*
**	Not included: the texts, movies, fading, which player made an offer for a draw, and the home waypoint,
**	which is where the view of the local player starts in a multiplayer game.
*/
void GameChecksumClass::Add_Scenario(void)
{
    int index;

    Add(Scen.Difficulty);
    Add(Scen.CDifficulty);
    Add_Timer(Scen.Timer);
    for (index = 0; index < WAYPT_COUNT; index++) {
        if (index != WAYPT_HOME) {
            Add(Scen.Waypoint[index]);
        }
    }
    Add_Timer(Scen.MissionTimer);
    Add_Timer(Scen.ShroudTimer);
    Add_Timer(Scen.AutoSonarTimer);
    Add(Scen.Scenario);
    Add(Scen.Theater);
    for (index = 0; index < ARRAY_SIZE(Scen.GlobalFlags); index++) {
        Add(Scen.GlobalFlags[index]);
    }
    Add(Scen.BridgeCount);
    Add(Scen.IsBridgeChanged);
    Add(Scen.IsGlobalChanged);
    Add(Scen.IsTanyaEvac);
    Add(Scen.IsNoSpyPlane);
    Add(Scen.IsTruckCrate);
    Add(Scen.IsMoneyTiberium);
    Add(Scen.EnableEvac);
    Add(Scen.IsCoopMode);

    Add(Special.IsShadowGrow);
    Add(Special.IsSpeedBuild);
    Add(Special.IsCaptureTheFlag);
    Add(Special.IsInert);
    Add(Special.IsThreePoint);
    Add(Special.IsTGrowth);
    Add(Special.IsTSpread);
    Add(Special.UseMCVDeploy);
    Add(Special.IsMCVDeploy);
    Add(Special.IsEarlyWin);

    Add(Frame);
    Add(BuildLevel);
    Add(IsTanyaDead);
    Add(SaveTanya);
#ifdef FIXIT_CSII
    Add(NewUnitsEnabled);
    Add(SecretUnitsEnabled);
    Add(PendingTimeQuake);
    Add(TimeQuakeCenter);
#endif
#ifdef FIXIT_VERSION_3
    Add(bAutoSonarPulse);
#endif

    Add(Base.House);
    for (index = 0; index < Base.Nodes.Count(); index++) {
        Add(Base.Nodes[index].Type);
        Add(Base.Nodes[index].Cell);
    }

    Add(ChronalVortex.Active);
    if (ChronalVortex.Active) {
        Add(ChronalVortex.Position);
        Add(ChronalVortex.AnimateDir);
        Add(ChronalVortex.AnimateFrame);
        Add(ChronalVortex.Animate);
        Add(ChronalVortex.State);
        Add(ChronalVortex.StartShutdown);
        Add(ChronalVortex.StartHiding);
        Add(ChronalVortex.Hidden);
        Add(ChronalVortex.LastAttackFrame);
        Add(ChronalVortex.ZapFrame);
        Add(ChronalVortex.TargetObject);
        Add(ChronalVortex.TargetDistance);
        Add(ChronalVortex.HiddenFrame);
        Add(ChronalVortex.XDir);
        Add(ChronalVortex.YDir);
        Add(ChronalVortex.DesiredXDir);
        Add(ChronalVortex.DesiredYDir);
        Add(ChronalVortex.Range);
        Add(ChronalVortex.Speed);
        Add(ChronalVortex.Damage);
    }
}

/*
**	Not included: LookCell, which also changes when the local player gets to see more of the map.
*/
void GameChecksumClass::Add_Infantry(void)
{
    for (int index = 0; index < Infantry.Count(); index++) {
        InfantryClass const& infantry = *Infantry.Ptr(index);
        Add(infantry.Class->Type);
        Add_Foot(infantry);
        Add(infantry.Doing);
        Add_Timer(infantry.Comment);
        Add(infantry.IsTechnician);
        Add(infantry.IsStoked);
        Add(infantry.IsProne);
        Add(infantry.IsZoneCheat);
        Add(infantry.Fear);
        Add(infantry.StopDriverFrame);
    }
}

void GameChecksumClass::Add_Units(void)
{
    for (int index = 0; index < Units.Count(); index++) {
        UnitClass const& unit = *Units.Ptr(index);
        Add(unit.Class->Type);
        Add_Drive(unit);
        Add(unit.Flagged);
        Add(unit.IsDumping);
        Add(unit.Gold);
        Add(unit.Gems);
        Add(unit.IsToScatter);
        Add(unit.Tiberium);
        Add(unit.ShroudBits);
        Add(unit.ShroudCenter);
        Add_Timer(unit.Reload);
        Add(unit.SecondaryFacing);
        Add(unit.TiberiumUnloadRefinery);
    }
}

void GameChecksumClass::Add_Vessels(void)
{
    for (int index = 0; index < Vessels.Count(); index++) {
        VesselClass const& vessel = *Vessels.Ptr(index);
        Add(vessel.Class->Type);
        Add_Drive(vessel);
        Add(vessel.IsToSelfRepair);
        Add(vessel.IsSelfRepairing);
        Add_Timer(vessel.DoorShutCountDown);
        Add_Timer(vessel.PulseCountDown);
        Add(vessel.SecondaryFacing);
    }
}

void GameChecksumClass::Add_Aircraft(void)
{
    for (int index = 0; index < Aircraft.Count(); index++) {
        AircraftClass const& aircraft = *Aircraft.Ptr(index);
        Add(aircraft.Class->Type);
        Add_Foot(aircraft);
        Add_Fly(aircraft);
        Add(aircraft.SecondaryFacing);
        Add(aircraft.Passenger);
        Add(aircraft.IsLanding);
        Add(aircraft.IsTakingOff);
        Add(aircraft.IsHoming);
        Add(aircraft.IsHovering);
        Add_Timer(aircraft.SightTimer);
        Add(aircraft.AttacksRemaining);
    }
}

/*
**	Not included: the wrench, and whether the sidebar has to be updated.
*/
void GameChecksumClass::Add_Buildings(void)
{
    for (int index = 0; index < Buildings.Count(); index++) {
        BuildingClass const& building = *Buildings.Ptr(index);
        Add(building.Class->Type);
        Add_Techno(building);
        Add(building.Factory.Is_Valid() ? Factories.ID(building.Factory) : -1);
        Add(building.ActLike);
        Add(building.IsToRebuild);
        Add(building.IsToRepair);
        Add(building.IsAllowedToSell);
        Add(building.IsReadyToCommence);
        Add(building.IsRepairing);
        Add(building.IsGoingToBlow);
        Add(building.IsSurvivorless);
        Add(building.IsCharging);
        Add(building.IsCharged);
        Add(building.IsCaptured);
        Add(building.IsJamming);
        Add(building.IsJammed);
        Add(building.HasFired);
        Add(building.HasOpened);
        Add_Timer(building.CountDown);
        Add(building.BState);
        Add(building.QueueBState);
        Add(building.WhoLastHurtMe);
        Add(building.WhomToRepay);
        Add(building.LastStrength);
        Add(building.AnimToTrack);
        Add_Timer(building.PlacementDelay);
    }
}

void GameChecksumClass::Add_Bullets(void)
{
    for (int index = 0; index < Bullets.Count(); index++) {
        BulletClass const& bullet = *Bullets.Ptr(index);
        Add(bullet.Class->Type);
        Add_Object(bullet);
        Add_Fly(bullet);
        Add(bullet.FuseClass::Timer);
        Add(bullet.Arming);
        Add(bullet.HeadTo);
        Add(bullet.Proximity);
        Add_Target(bullet.Payback);
        Add(bullet.PrimaryFacing);
        Add(bullet.IsInaccurate);
        Add(bullet.IsToAnimate);
        Add(bullet.IsLocked);
        Add(bullet.TarCom);
        Add(bullet.MaxSpeed);
        Add(bullet.Warhead);
    }
}

/*
**	Animations do damage and start fires, and they take a place in the lists of objects. Not included is
**	which players can see them.
*/
void GameChecksumClass::Add_Anims(void)
{
    for (int index = 0; index < Anims.Count(); index++) {
        AnimClass const& anim = *Anims.Ptr(index);
        Add(anim.Class->Type);
        Add_Object(anim);
        Add_Stage(anim);
        Add(anim.xObject);
        Add(anim.SortTarget);
        Add(anim.OwnerHouse);
        Add(anim.Loops);
        Add(anim.IsToDelete);
        Add(anim.IsBrandNew);
        Add(anim.Delay);
        Add(anim.Accum);
        Add(anim.AttachLayer);
        Add(anim.VirtualAnimTarget);
    }
}

void GameChecksumClass::Add_Terrain(void)
{
    for (int index = 0; index < Terrains.Count(); index++) {
        TerrainClass const& terrain = *Terrains.Ptr(index);
        Add(terrain.Class->Type);
        Add_Object(terrain);
        Add_Stage(terrain);
        Add(terrain.IsOnFire);
        Add(terrain.IsCrumbling);
    }
}

void GameChecksumClass::Add_Map(void)
{
    MapClass const& map = Map;
    int index;

    Add(map.MapCellX);
    Add(map.MapCellY);
    Add(map.MapCellWidth);
    Add(map.MapCellHeight);
    Add(map.TotalValue);
    for (index = 0; index < ARRAY_SIZE(map.Crates); index++) {
        if (map.Crates[index].Is_Valid()) {
            Add(index);
            Add(map.Crates[index].Cell);
            Add_Timer(map.Crates[index].Timer);
        }
    }

    /*
    **	The ore that is about to grow and spread.
    */
    Add(map.TiberiumGrowthCount);
    Add(map.TiberiumGrowthExcess);
    for (index = 0; index < map.TiberiumGrowthCount; index++) {
        Add(map.TiberiumGrowth[index]);
    }
    Add(map.TiberiumSpreadCount);
    Add(map.TiberiumSpreadExcess);
    for (index = 0; index < map.TiberiumSpreadCount; index++) {
        Add(map.TiberiumSpread[index]);
    }
    Add(map.TiberiumScan);

    for (index = 0; index < MapTriggers.Count(); index++) {
        Add(MapTriggers[index]->As_Target());
    }
}

/*
**	The game logic handles objects in the order of these lists. The objects are included elsewhere.
*/
void GameChecksumClass::Add_Layers(void)
{
    for (int layer = 0; layer < LAYER_COUNT; layer++) {
        Add(Map.Layer[layer].Count());
        for (int index = 0; index < Map.Layer[layer].Count(); index++) {
            Add_Target(Map.Layer[layer][index]);
        }
    }
    Add(Logic.Count());
    for (int index = 0; index < Logic.Count(); index++) {
        Add_Target(Logic[index]);
    }
    for (int index = 0; index < LogicTriggers.Count(); index++) {
        Add(LogicTriggers[index]->As_Target());
    }
#ifndef REMASTER_BUILD
    /*
    **	Waypoint routes. Only added when there are any, as in the old checksum.
    */
    if (Plan_Route_Count() > 0) {
        std::vector<PlanRoute> const& routes = Plan_Routes();
        for (size_t index = 0; index < routes.size(); index++) {
            PlanRoute const& route = routes[index];
            Add((unsigned int)route.Unit);
            Add((unsigned int)route.House);
            Add((unsigned int)route.OrderCount);
            Add((unsigned int)route.Committed);
            Add((unsigned int)route.LoopStart);
            Add((unsigned int)(route.IsRunning ? 1 : 0));
            for (int order = 0; order < route.OrderCount; order++) {
                PlanOrder const& item = route.Orders[order];
                Add((unsigned int)item.Mission);
                Add((unsigned int)item.Target);
                Add((unsigned int)item.Destination);
            }
        }
    }
#endif
}

unsigned int GameChecksumClass::Compute(void)
{
    int index;

    Value = START_VALUE;

    /*
    **	Don't take a random number, since that changes the game.
    */
    Add(Scen.RandomNumber.Seed);
    End_Section(SECTION_RANDOM);

    Add_Scenario();
    End_Section(SECTION_SCENARIO);

    for (index = 0; index < Houses.Count(); index++) {
        Add_House(*Houses.Ptr(index));
    }
    End_Section(SECTION_HOUSE);

    for (index = 0; index < Teams.Count(); index++) {
        Add_Team(*Teams.Ptr(index));
    }
    End_Section(SECTION_TEAM);

    for (index = 0; index < Triggers.Count(); index++) {
        Add_Trigger(*Triggers.Ptr(index));
    }
    End_Section(SECTION_TRIGGER);

    for (index = 0; index < Factories.Count(); index++) {
        Add_Factory(*Factories.Ptr(index));
    }
    End_Section(SECTION_FACTORY);

    Add_Infantry();
    End_Section(SECTION_INFANTRY);
    Add_Units();
    End_Section(SECTION_UNIT);
    Add_Vessels();
    End_Section(SECTION_VESSEL);
    Add_Aircraft();
    End_Section(SECTION_AIRCRAFT);
    Add_Buildings();
    End_Section(SECTION_BUILDING);
    Add_Bullets();
    End_Section(SECTION_BULLET);
    Add_Anims();
    End_Section(SECTION_ANIM);
    Add_Terrain();
    End_Section(SECTION_TERRAIN);

    for (CELL cell = 0; cell < MAP_CELL_TOTAL; cell++) {
        Add_Cell(Map[cell]);
    }
    End_Section(SECTION_CELL);

    Add_Map();
    End_Section(SECTION_MAP);
    Add_Layers();
    End_Section(SECTION_LAYER);

    for (index = 0; index < SECTION_COUNT; index++) {
        Add(Sections[index]);
    }
    return Value;
}
