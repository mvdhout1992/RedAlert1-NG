// RedAlert1-NG
//
// This program is free software: you can redistribute it and/or modify it under the terms of the GNU
// General Public License as published by the Free Software Foundation, either version 3 of the License,
// or (at your option) any later version.

#ifndef TYPETABLE_H
#define TYPETABLE_H

/*
**	The name of the file with all types and rules.
*/
#define TYPE_TABLE_FILE_NAME "TYPES.TXT"

/*
**	Computes a number from the rules and the types that the match is played with. Players with another
**	number would lose sync. Values that only change picture, sound or messages don't count.
*/
unsigned int Type_Table_Checksum(void);

/*
**	Computes a number from the active rules files, the theater files and the registered types.
**	Players with another number must not join or start a match together.
*/
unsigned int Rules_Fingerprint(void);

/*
**	The same for a match on this map. The players compare it before the first frame.
*/
unsigned int Match_Checksum(char const* map_name);

/*
**	Writes all types and rules with the values that they have now to a file, for modders and to
**	compare the rules of two players.
*/
bool Write_Type_Table(char const* filename);

/*
**	Makes a text that identifies the contents of a file. Returns false if the file can't be read.
*/
#define FILE_FINGERPRINT_SIZE 32
bool File_Fingerprint(char const* filename, char* fingerprint);

#endif
