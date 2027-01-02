/*******************************************************************************
 *                                                                             *
 *  MS2_RUNTIME.H - Compiled MS2 map data shared by the validator and runtime. *
 *                                                                             *
 *  The M2 validator (ms2.cpp) fills MS2CompiledMap after a successful static  *
 *  validation. The R1 runtime (ms2_runtime.cpp) owns all mutable state.       *
 *                                                                             *
 ******************************************************************************/

#ifndef MS2_RUNTIME_H
#define MS2_RUNTIME_H

#include <map>
#include <string>
#include <vector>

#include "ms2_catalogue_generated.h"

struct MS2CompiledOp {
    MS2Catalogue::OperationDef const* def;
    bool edge;
    bool negated;
    int number;
    std::map<std::string, std::string> values; /*  canonical field name -> raw value */

    MS2CompiledOp()
        : def(NULL)
        , edge(false)
        , negated(false)
        , number(0)
    {
    }
};

struct MS2CompiledRule {
    std::string name;
    bool forPresent;
    std::string forHouse;
    bool whenAll;
    bool fireOnce;
    int cooldownSeconds;
    bool startDisabled;
    int priority;
    int declarationIndex;
    std::vector<MS2CompiledOp> conditions; /*  numeric condition order */
    std::vector<MS2CompiledOp> actions;    /*  numeric action order */

    MS2CompiledRule()
        : forPresent(false)
        , whenAll(true)
        , fireOnce(true)
        , cooldownSeconds(0)
        , startDisabled(false)
        , priority(0)
        , declarationIndex(0)
    {
    }
};

struct MS2CompiledRegion {
    std::string name;
    std::vector<int> cells;
};

struct MS2CompiledTag {
    std::string name;
    int cell;
};

struct MS2CompiledVariable {
    std::string name;
    bool houseScope;
    int initial;
    int minValue;
    int maxValue;
};

struct MS2CompiledTimer {
    std::string name;
    int seconds;
    bool startScenario;
};

struct MS2CompiledMessage {
    std::string name;
    std::string text;
};

struct MS2CompiledObjective {
    std::string name;
    std::string initial;
};

struct MS2CompiledOrder {
    MS2Catalogue::OperationDef const* def;
    int step;
    int sub; /*  order index inside its step, 1-based */
    std::map<std::string, std::string> values;

    MS2CompiledOrder()
        : def(NULL)
        , step(0)
        , sub(0)
    {
    }
};

struct MS2CompiledOrderStep {
    int number;
    std::vector<MS2CompiledOrder> orders;

    MS2CompiledOrderStep()
        : number(0)
    {
    }
};

struct MS2CompiledOrderSet {
    std::string name;
    bool loop;
    std::vector<MS2CompiledOrderStep> steps; /*  numeric step order */

    MS2CompiledOrderSet()
        : loop(false)
    {
    }
};

struct MS2CompiledTeamMember {
    std::string type;
    int count;

    MS2CompiledTeamMember()
        : count(0)
    {
    }
};

enum MS2TeamFlag {
    MS2_TEAM_RECRUITABLE = 0x01,
    MS2_TEAM_PREBUILT = 0x02,
    MS2_TEAM_AUTOCREATE = 0x04,
    MS2_TEAM_SUICIDE = 0x08,
    MS2_TEAM_ROUNDABOUT = 0x10
};

struct MS2CompiledTeam {
    std::string name;
    int owner;          /*  HousesType value */
    int originWaypoint; /*  Home is waypoint 98 */
    std::vector<MS2CompiledTeamMember> members;
    int maxCount;
    int priority;
    unsigned flags;
    std::string orders; /*  order set name */

    MS2CompiledTeam()
        : owner(0)
        , originWaypoint(98)
        , maxCount(1)
        , priority(0)
        , flags(0)
    {
    }
};

struct MS2CompiledMap {
    bool enabled;
    std::vector<MS2CompiledRegion> regions;
    std::vector<MS2CompiledTag> tags;
    std::vector<MS2CompiledVariable> variables;
    std::vector<MS2CompiledTimer> timers;
    std::vector<MS2CompiledMessage> messages;
    std::vector<MS2CompiledObjective> objectives;
    std::vector<MS2CompiledOrderSet> orderSets;
    std::vector<MS2CompiledTeam> teams;
    std::vector<MS2CompiledRule> rules;

    MS2CompiledMap()
        : enabled(false)
    {
    }
};

/*
**  Compile a map file for the runtime. Returns 0 for a legacy map (out.enabled
**  false) or a clean MS2 compile, and 1 when the map cannot be read or has MS2
**  validation errors. Diagnostics are printed when printDiagnostics is true.
*/
int MS2_Compile_Map_File(char const* path, MS2CompiledMap& out, bool printDiagnostics);

#endif // MS2_RUNTIME_H
