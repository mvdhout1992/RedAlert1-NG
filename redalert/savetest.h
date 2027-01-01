// RedAlert1-NG savegame test driver. Only part of builds that have the SAVEGAME_TEST option.
//
// This program is free software: you can redistribute it and/or modify it under the terms of the GNU
// General Public License as published by the Free Software Foundation, either version 3 of the License,
// or (at your option) any later version.

#ifndef SAVETEST_H
#define SAVETEST_H

#ifdef SAVEGAME_TEST

/*
**	Plays a scenario without the menus, gives the player's objects repeatable orders, and writes a
**	checksum of the complete game state for each frame. tests/savegame/run.py compares those of a game
**	that was saved and loaded with those of a game that was not.
*/
class SaveTestClass
{
public:
    bool IsActive;

    void Init(char const* filename);
    bool Start(bool& gameloaded);
    void Before_Frame(void);
    void After_Frame(void);
    void Finish(char const* reason);
    void Hide_Radio(class RadioClass* radio);
    void Hide_Redraw(class FactoryClass* factory);
};

extern SaveTestClass SaveTest;

#endif

#endif
