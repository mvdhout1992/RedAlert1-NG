// RedAlert1-NG
//
// This program is free software: you can redistribute it and/or modify it under the terms of the GNU
// General Public License as published by the Free Software Foundation, either version 3 of the License,
// or (at your option) any later version.

#include "function.h"
#include "replay.h"
#include "rulebase.h"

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
#ifdef FIXIT_CSII
    /*
    **	Only the rules and the scenario decide this in a mission. In other games it was set before.
    */
    if (Session.Type == GAME_NORMAL) {
        NewUnitsEnabled = SecretUnitsEnabled = false;
    }
#endif

    Rule.Reset();

    /*
    **	A replay can have its own rules files. Those aren't part of the rules that the game started with.
    */
    if (Has_Playback_Rules()) {
        Rule.Playback_Rules(RuleINI);
#ifdef FIXIT_CSII
        Rule.Playback_Rules(AftermathINI);
#endif

        /*
        **	For civilians, remove the graphics name override from the base rules (can still be overridden in
        **	scenario-specific INI).
        */
        for (int index = 0; index < InfantryTypes.Count(); index++) {
            InfantryTypeClass* type = InfantryTypes.Ptr(index);
            if (type->IsCivilian) {
                type->GraphicName[0] = '\0';
            }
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
