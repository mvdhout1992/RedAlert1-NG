// RedAlert1-NG
//
// This program is free software: you can redistribute it and/or modify it under the terms of the GNU
// General Public License as published by the Free Software Foundation, either version 3 of the License,
// or (at your option) any later version.

#ifndef CELLPACK_H
#define CELLPACK_H

#include <vector>

class CCINIClass;

/*
**	Map files up to NewINIFormat=3 have an overlay number of one byte for each cell, and lists of the terrain
**	objects and smudges. From NewINIFormat=4 on all three have two bytes for each cell. Older versions of the
**	game can't read that, so other maps keep the format that they have.
*/
int const CELL_PACK_FORMAT = 4;

/*
**	Maps with an older format only have this many globals. Some of the original missions use the next one, which can't
**	be changed there and always counts as set.
*/
int const OLD_GLOBAL_COUNT = 30;

/*
**	A type number for each cell of the map, or -1 for none. The section can also have a byte of data for each cell.
*/
struct CellPackClass
{
    CellPackClass(void);
    bool Read(CCINIClass const& ini, char const* section, bool is_wide, bool has_data);
    void Write(CCINIClass& ini, char const* section, bool is_wide, bool has_data) const;

    std::vector<int> Types;
    std::vector<unsigned char> Data;
};

int Map_Format_To_Write(void);
int Written_Map_Format(CCINIClass const& ini);

#endif
