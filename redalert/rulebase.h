// RedAlert1-NG
//
// This program is free software: you can redistribute it and/or modify it under the terms of the GNU
// General Public License as published by the Free Software Foundation, either version 3 of the License,
// or (at your option) any later version.

#ifndef RULEBASE_H
#define RULEBASE_H

class CCINIClass;

/*
**	Remembers the rules and the object types as they are at the start of the program, before any
**	scenario has changed them.
*/
void Save_Rule_Defaults(void);

/*
**	Undoes the changes of earlier scenarios, and reads the rules again followed by the changes in the
**	scenario file. Starting a scenario and loading a savegame both use this, so that they have the same
**	rules whatever was played before.
*/
void Read_Scenario_Rules(CCINIClass& ini);

/*
**	Reads the rules from one file.
*/
void Read_Rules(CCINIClass& ini);

#endif
