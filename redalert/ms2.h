/*******************************************************************************
 *                                                                             *
 *  MS2.H - Mission Script 2 static map compiler and validator (gate M2).      *
 *                                                                             *
 *  This module implements the static half of design/map-scripting.md: it      *
 *  parses the [MS2] sections of a map, resolves names in the section 2.8 pass  *
 *  order, enforces the section 2.10 caps and reports the section 2.11 errors   *
 *  and warnings as structured diagnostics. It changes no simulation state.     *
 *                                                                             *
 ******************************************************************************/

#ifndef MS2_H
#define MS2_H

/*
**  Set by the --validate-map <map.ini> developer switch. When it is not null,
**  startup validates the map statically and exits without starting a match.
*/
extern char const* MS2ValidateMapPath;

/*
**  Statically validate the map file at path. Prints one diagnostic per line:
**      <path>: error|warning: <Section>/<Key>: <reason>
**  and a final summary line. Returns 0 when the map is clean or has warnings
**  only, and 1 when it has errors or cannot be read.
*/
int MS2_Validate_Map_File(char const* path);

#endif // MS2_H
