/*******************************************************************************
 *                                                                             *
 *  MS2.CPP - Mission Script 2 static map compiler and validator (gate M2).    *
 *                                                                             *
 *  Functions:                                                                 *
 *  - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -*
 *  MS2_Validate_Map_File -- Statically validate one map file.                 *
 *                                                                             *
 ******************************************************************************/

#include "function.h"
#include "ms2.h"
#include "ms2_runtime.h"
#include "ms2_catalogue_generated.h"
#include "sha.h"

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

char const* MS2ValidateMapPath = NULL;
char const* MS2TracePath = NULL;
int MS2RunTicks = 0;
bool MS2LoadFailed = false;
char const* MS2SavePath = NULL;
int MS2SaveAtTick = -1;
char const* MS2LoadPath = NULL;
int MS2RunExitCode = 0;

namespace
{

using namespace MS2Catalogue;

typedef std::string String;
typedef MS2Catalogue::OperationDef OpDef;
typedef MS2Catalogue::FieldDef FieldDef;
typedef MS2Catalogue::EnumDef EnumDef;

/*******************************************************************************
 * Small text helpers.
 */
String Trim(String const& text)
{
    size_t first = 0;
    size_t last = text.size();
    while (first < last && (text[first] == ' ' || text[first] == '\t' || text[first] == '\r')) {
        ++first;
    }
    while (last > first && (text[last - 1] == ' ' || text[last - 1] == '\t' || text[last - 1] == '\r')) {
        --last;
    }
    return text.substr(first, last - first);
}

String Lower(String const& text)
{
    String out(text);
    for (size_t i = 0; i < out.size(); ++i) {
        unsigned char c = (unsigned char)out[i];
        if (c >= 'A' && c <= 'Z') {
            out[i] = (char)(c - 'A' + 'a');
        }
    }
    return out;
}

bool SameNoCase(String const& a, String const& b)
{
    if (a.size() != b.size()) {
        return false;
    }
    return Lower(a) == Lower(b);
}

String Fmt(char const* fmt, ...)
{
    char buffer[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);
    buffer[sizeof(buffer) - 1] = '\0';
    return String(buffer);
}

/*  Identifiers: ASCII [A-Za-z_][A-Za-z0-9_]*, at most 63 characters. */
bool IsIdentifier(String const& text)
{
    if (text.empty() || text.size() > 63) {
        return false;
    }
    for (size_t i = 0; i < text.size(); ++i) {
        unsigned char c = (unsigned char)text[i];
        bool alpha = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
        bool digit = (c >= '0' && c <= '9');
        if (i == 0 ? !alpha : !(alpha || digit)) {
            return false;
        }
    }
    return true;
}

/*  Strict signed 32-bit decimal integer: optional sign, digits only. */
bool ParseInt32(String const& text, int& out)
{
    if (text.empty() || text.size() > 12) {
        return false;
    }
    size_t i = 0;
    bool negative = false;
    if (text[0] == '+' || text[0] == '-') {
        negative = text[0] == '-';
        i = 1;
    }
    if (i >= text.size()) {
        return false;
    }
    long long value = 0;
    for (; i < text.size(); ++i) {
        if (text[i] < '0' || text[i] > '9') {
            return false;
        }
        value = value * 10 + (text[i] - '0');
    }
    if (negative) {
        value = -value;
    }
    if (value < -2147483647LL - 1 || value > 2147483647LL) {
        return false;
    }
    out = (int)value;
    return true;
}

/*  Unsigned decimal digits only, used for entry numbers and step keys. */
bool ParseNumber(String const& text, int& out)
{
    if (text.empty() || text.size() > 9) {
        return false;
    }
    int value = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] < '0' || text[i] > '9') {
            return false;
        }
        value = value * 10 + (text[i] - '0');
    }
    out = value;
    return true;
}

/*  Split on a separator, trimming every token; empty tokens are kept. */
std::vector<String> Split(String const& text, char separator)
{
    std::vector<String> tokens;
    size_t start = 0;
    for (;;) {
        size_t pos = text.find(separator, start);
        if (pos == String::npos) {
            tokens.push_back(Trim(text.substr(start)));
            break;
        }
        tokens.push_back(Trim(text.substr(start, pos - start)));
        start = pos + 1;
    }
    return tokens;
}

/*  Split on runs of spaces and tabs. */
std::vector<String> SplitWords(String const& text)
{
    std::vector<String> words;
    size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && (text[i] == ' ' || text[i] == '\t')) {
            ++i;
        }
        if (i >= text.size()) {
            break;
        }
        size_t start = i;
        while (i < text.size() && text[i] != ' ' && text[i] != '\t') {
            ++i;
        }
        words.push_back(text.substr(start, i - start));
    }
    return words;
}

String JoinComma(std::vector<String> const& items)
{
    String out;
    for (size_t i = 0; i < items.size(); ++i) {
        if (i != 0) {
            out += ", ";
        }
        out += items[i];
    }
    return out;
}

/*******************************************************************************
 * Raw map INI reader. Keeps duplicate keys and original key spelling so the
 * validator can report them, unlike the forgiving engine INI database.
 */
struct RawEntry {
    String key;
    String value;
    int line;
    bool malformed;
};

struct RawSection {
    String name;
    std::vector<RawEntry> entries;
};

class RawIni
{
public:
    bool Load(char const* path, String& error)
    {
        FILE* file = fopen(path, "rb");
        if (file == NULL) {
            error = "cannot open map file";
            return false;
        }
        String text;
        char buffer[4096];
        size_t got;
        while ((got = fread(buffer, 1, sizeof(buffer), file)) > 0) {
            text.append(buffer, got);
        }
        fclose(file);

        /*  Skip a UTF-8 byte order mark. */
        size_t start = 0;
        if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB
            && (unsigned char)text[2] == 0xBF) {
            start = 3;
        }

        int lineNumber = 0;
        while (start <= text.size()) {
            size_t end = text.find('\n', start);
            String line;
            if (end == String::npos) {
                line = text.substr(start);
            } else {
                line = text.substr(start, end - start);
            }
            ++lineNumber;
            if (end == String::npos) {
                if (line.empty()) {
                    break;
                }
                start = text.size() + 1;
            } else {
                start = end + 1;
            }
            line = Trim(line);
            if (line.empty() || line[0] == ';' || line[0] == '#') {
                continue;
            }
            if (line[0] == '[') {
                size_t close = line.rfind(']');
                if (close != String::npos && close > 0) {
                    String name = Trim(line.substr(1, close - 1));
                    Section(name); /* create or reuse */
                    current = &sections.back();
                    continue;
                }
            }
            if (current == NULL) {
                continue;
            }
            RawEntry entry;
            entry.line = lineNumber;
            entry.malformed = false;
            size_t equals = line.find('=');
            if (equals == String::npos) {
                entry.key = line;
                entry.value = String();
                entry.malformed = true;
            } else {
                entry.key = Trim(line.substr(0, equals));
                entry.value = Trim(line.substr(equals + 1));
            }
            current->entries.push_back(entry);
        }
        return true;
    }

    RawSection const* Find(char const* name) const
    {
        String wanted = Lower(name);
        for (size_t i = 0; i < sections.size(); ++i) {
            if (Lower(sections[i].name) == wanted) {
                return &sections[i];
            }
        }
        return NULL;
    }

    std::vector<RawSection> const& Sections() const
    {
        return sections;
    }

private:
    RawSection* Section(String const& name)
    {
        String wanted = Lower(name);
        for (size_t i = 0; i < sections.size(); ++i) {
            if (Lower(sections[i].name) == wanted) {
                return &sections[i];
            }
        }
        RawSection section;
        section.name = name;
        sections.push_back(section);
        return &sections.back();
    }

    std::vector<RawSection> sections;
    RawSection* current = NULL;
};

/*******************************************************************************
 * Diagnostics.
 */
struct Diagnostic {
    bool isError;
    String section;
    String key;
    String reason;
};

/*******************************************************************************
 * Catalogue helpers.
 */
OpDef const* FindOp(OpDef const* table, int count, String const& name)
{
    for (int i = 0; i < count; ++i) {
        if (SameNoCase(table[i].name, name)) {
            return &table[i];
        }
    }
    return NULL;
}

OpDef const* FindCondition(String const& name)
{
    return FindOp(Conditions, ConditionCount, name);
}

OpDef const* FindAction(String const& name)
{
    return FindOp(Actions, ActionCount, name);
}

OpDef const* FindOrder(String const& name)
{
    return FindOp(Orders, OrderCount, name);
}

int FindEnumIndex(char const* name)
{
    String wanted = Lower(name);
    for (int i = 0; i < EnumCount; ++i) {
        if (Lower(Enums[i].name) == wanted) {
            return i;
        }
    }
    return -1;
}

int FindEnumValue(int enumIndex, String const& value)
{
    if (enumIndex < 0 || enumIndex >= EnumCount) {
        return -1;
    }
    for (int i = 0; i < Enums[enumIndex].count; ++i) {
        if (SameNoCase(Enums[enumIndex].values[i], value)) {
            return i;
        }
    }
    return -1;
}

FieldDef const* FindField(OpDef const* def, String const& name)
{
    if (def == NULL) {
        return NULL;
    }
    for (int i = 0; i < def->fieldCount; ++i) {
        if (SameNoCase(def->fields[i].name, name)) {
            return &def->fields[i];
        }
    }
    return NULL;
}

int CapValue(char const* name)
{
    for (int i = 0; i < CapCount; ++i) {
        if (stricmp(Caps[i].name, name) == 0) {
            return Caps[i].value;
        }
    }
    return 0;
}

/*******************************************************************************
 * Engine name tables used for reference resolution. They are the same tables
 * the scenario loaders use, initialised without any asset files or game state.
 */
bool TablesReady = false;

void Ensure_Tables(void)
{
    if (TablesReady) {
        return;
    }
    TablesReady = true;

    /*
    **  Offline validation (--validate-map) runs before Init_Game and needs the
    **  type name tables, which start empty. Inside a running game Init_Game has
    **  already built those heaps and filled them from rules.ini and the map
    **  overrides; clearing and rebuilding them here would zero every type value
    **  and leave the type pointers held by loaded objects dangling.
    */
    if (HouseTypes.Count() > 0 || InfantryTypes.Count() > 0 || UnitTypes.Count() > 0
        || BuildingTypes.Count() > 0) {
        return;
    }

    HouseTypes.Set_Heap(HOUSE_COUNT);
    BuildingTypes.Set_Heap(STRUCT_COUNT);
    AircraftTypes.Set_Heap(AIRCRAFT_COUNT);
    InfantryTypes.Set_Heap(INFANTRY_COUNT);
    BulletTypes.Set_Heap(BULLET_COUNT);
    AnimTypes.Set_Heap(ANIM_COUNT);
    UnitTypes.Set_Heap(UNIT_COUNT);
    VesselTypes.Set_Heap(VESSEL_COUNT);
    TemplateTypes.Set_Heap(TEMPLATE_COUNT);
    TerrainTypes.Set_Heap(TERRAIN_COUNT);
    OverlayTypes.Set_Heap(OVERLAY_COUNT);
    SmudgeTypes.Set_Heap(SMUDGE_COUNT);

    HouseTypeClass::Init_Heap();
    BuildingTypeClass::Init_Heap();
    AircraftTypeClass::Init_Heap();
    InfantryTypeClass::Init_Heap();
    BulletTypeClass::Init_Heap();
    AnimTypeClass::Init_Heap();
    UnitTypeClass::Init_Heap();
    VesselTypeClass::Init_Heap();
    TemplateTypeClass::Init_Heap();
    TerrainTypeClass::Init_Heap();
    OverlayTypeClass::Init_Heap();
    SmudgeTypeClass::Init_Heap();
}

/*  Symbolic names of the RA1 special weapons (SpecialWeaponType). */
char const* const SpecialWeaponNames[] = {
    "SonarPulse",
    "NuclearBomb",
    "Chronosphere",
    "ParaBomb",
    "ParaInfantry",
    "SpyMission",
    "IronCurtain",
    "GPS",
};

bool IsSpecialWeaponName(String const& value)
{
    for (size_t i = 0; i < ARRAY_SIZE(SpecialWeaponNames); ++i) {
        if (SameNoCase(SpecialWeaponNames[i], value)) {
            return true;
        }
    }
    return false;
}

bool IsSpeechName(String const& value)
{
    for (int voice = 0; voice < VOX_COUNT; ++voice) {
        if (SameNoCase(Speech_Name((VoxType)voice), value)) {
            return true;
        }
    }
    return false;
}

bool IsThemeName(String const& value)
{
    for (int theme = 0; theme < THEME_COUNT; ++theme) {
        if (SameNoCase(Theme.Base_Name((ThemeType)theme), value)) {
            return true;
        }
    }
    return false;
}

bool IsMovieName(String const& value)
{
    for (int movie = 0; movie < VQ_COUNT; ++movie) {
        if (SameNoCase(VQName[movie], value)) {
            return true;
        }
    }
    return false;
}

bool IsObjectTypeName(String const& value)
{
    return InfantryTypeClass::From_Name(value.c_str()) != INFANTRY_NONE
        || UnitTypeClass::From_Name(value.c_str()) != UNIT_NONE
        || VesselTypeClass::From_Name(value.c_str()) != VESSEL_NONE
        || AircraftTypeClass::From_Name(value.c_str()) != AIRCRAFT_NONE
        || BuildingTypeClass::From_Name(value.c_str()) != STRUCT_NONE;
}

bool IsBuildingTypeName(String const& value)
{
    return BuildingTypeClass::From_Name(value.c_str()) != STRUCT_NONE;
}

/*******************************************************************************
 * The validator. One instance validates one map; passes run in the section
 * 2.8 order: header, declarations, regions, tags, variables, timers,
 * messages, objectives, order sets, team types, rules.
 */
struct Named {
    String name;
    String section; /*  body section, e.g. MS2.Region.Beach */
};

struct RegionInfo {
    String name;
    std::vector<int> cells;
};

struct TagInfo {
    String name;
    int cell;
    bool resolved;
};

struct VarInfo {
    String name;
    bool houseScope;
    int initial;
    int minValue;
    int maxValue;
};

struct TimerInfo {
    String name;
    int seconds;
    bool startScenario;
    TimerInfo()
        : seconds(0)
        , startScenario(false)
    {
    }
};

struct ObjInfo {
    String name;
    String initial; /*  "hidden" or "active" */
    bool valid;
};

struct ParsedOp {
    OpDef const* def;
    String typeName;
    String section;
    String prefix;
    std::map<String, String> values; /*  canonical field name -> raw value */
    bool negated;
    int number; /*  Condition.N / Action.N number, 0 for order steps */
    ParsedOp()
        : def(NULL)
        , negated(false)
        , number(0)
    {
    }
};

struct TeamMemberInfo {
    String type;
    int count;
    TeamMemberInfo()
        : count(0)
    {
    }
};

struct TeamInfo {
    String name;
    int owner;
    int originWaypoint;
    std::vector<TeamMemberInfo> members;
    int maxCount;
    int priority;
    unsigned flags;
    String orders;
    TeamInfo()
        : owner(0)
        , originWaypoint(WAYPT_HOME)
        , maxCount(1)
        , priority(0)
        , flags(0)
    {
    }
};

struct OrderSetInfo {
    String name;
    bool loop;
    std::set<int> steps;                             /*  existing step numbers */
    std::map<int, std::vector<String> > stepOrders;  /*  step -> order type names */
    std::map<int, std::vector<ParsedOp> > stepOps;    /*  step -> parsed orders */
    std::map<int, std::vector<int> > stepSeconds;    /*  Wait/Guard seconds per step */
    struct GotoRef {
        int from;
        int target;
        String key;
    };
    std::vector<GotoRef> gotos;
    std::set<int> breakSteps; /*  steps with a Wait, Guard (positive seconds) or Stop */
};

struct RuleFieldSet {
    std::map<String, std::pair<String, String> > fields; /*  lower-case field -> (original field, value) */
};

struct RuleInfo {
    Named named;
    bool forPresent;
    String forHouse;
    bool whenAll;
    bool fireOnce;
    int cooldown;
    bool startDisabled;
    int priority;
    std::vector<ParsedOp> conditions; /*  numeric order */
    std::vector<ParsedOp> actions;    /*  numeric order */
    bool parsed;
    RuleInfo()
        : forPresent(false)
        , whenAll(true)
        , fireOnce(true)
        , cooldown(0)
        , startDisabled(false)
        , priority(0)
        , parsed(false)
    {
    }
};

class Validator
{
public:
    Validator(String const& path, RawIni const& ini)
        : path(path)
        , ini(ini)
        , errorCount(0)
        , warningCount(0)
    {
    }

    int Run(void);
    void BuildCompiled(MS2CompiledMap& out) const;
    bool Enabled(void) const
    {
        return enabled;
    }

    void PrintDiagnostics(FILE* out) const
    {
        for (size_t i = 0; i < diags.size(); ++i) {
            Diagnostic const& d = diags[i];
            String location = d.key.empty() ? d.section : (d.section + "/" + d.key);
            fprintf(out, "%s: %s: %s: %s\n", path.c_str(), d.isError ? "error" : "warning", location.c_str(),
                    d.reason.c_str());
        }
    }

    int ErrorCount(void) const
    {
        return errorCount;
    }

    int WarningCount(void) const
    {
        return warningCount;
    }

private:
    /*  diagnostics */
    void Raise(bool isError, String const& section, String const& key, String const& reason);
    void Error(String const& section, String const& key, String const& reason)
    {
        Raise(true, section, key, reason);
    }
    void Warning(String const& section, String const& key, String const& reason)
    {
        Raise(false, section, key, reason);
    }

    /*  INI access on the trusted raw reader */
    RawSection const* Find(String const& section) const
    {
        return ini.Find(section.c_str());
    }
    bool HasSection(char const* section) const
    {
        return ini.Find(section) != NULL;
    }
    /*  Report malformed lines in an MS2 section and return the usable entries. */
    std::vector<RawEntry> Entries(String const& section);
    bool Lookup(String const& section, String const& key, String& value) const;

    /*  map context */
    void LoadMapContext(void);
    bool CellInMap(int x, int y) const
    {
        return x >= mapX && x < mapX + mapW && y >= mapY && y < mapY + mapH;
    }
    bool CellNumberInMap(int cell) const
    {
        return cell >= 0 && CellInMap(cell & 127, cell >> 7);
    }
    bool WaypointDefined(int number) const
    {
        return waypoints.find(number) != waypoints.end();
    }
    int WaypointCell(int number) const
    {
        std::map<int, int>::const_iterator it = waypoints.find(number);
        return it == waypoints.end() ? -1 : it->second;
    }

    /*  declarations */
    void DeclareIndexed(char const* kindLabel, char const* bodyPrefix, char const* indexSection,
                        char const* indexWord, char const* capName, std::map<String, Named>& out,
                        std::vector<Named>& order);
    void DeclareKeyed(char const* kindLabel, char const* section, char const* capName,
                      std::map<String, Named>& out, std::vector<Named>& order);
    void CheckOrphanBodies(char const* kindLabel, char const* bodyPrefix, char const* indexSection,
                           std::map<String, Named> const& registry);

    /*  passes */
    void PassHeader(void);
    void PassRegions(void);
    void PassTags(void);
    void PassVariables(void);
    void PassTimers(void);
    void PassMessages(void);
    void PassObjectives(void);
    void PassOrderSets(void);
    void PassTeams(void);
    void PassRules(void);
    void BuildRuleOps(RuleInfo& info, std::map<int, RuleFieldSet> const& groups, bool condition);
    int ConstCondition(ParsedOp const& op) const;
    void AnalyzeRules(void);

    /*  operation parsing and reference resolution */
    bool ParseOperation(int category, String const& section, String const& prefix, String const& typeName,
                        std::vector<std::pair<String, String> > const& rawFields, ParsedOp& out);
    void ResolveOperation(ParsedOp const& op, int category, RuleInfo const* rule);
    void ResolveHouse(String const& section, String const& key, String const& value, bool concreteOnly);
    void ResolveReference(String const& section, String const& key, String const& kind, String const& value);
    bool KnownHouse(String const& value, bool concreteOnly) const;
    String JoinEnum(int enumIndex) const;

    /*  helpers for values */
    bool ParseYesNo(String const& section, String const& key, String const& value, bool& out);
    void ParseKvList(String const& section, String const& key, String const& text,
                     std::vector<std::pair<String, String> >& out, bool& ok);
    int ParseIntValue(String const& section, String const& key, String const& fieldLabel, String const& value,
                      int minValue, int maxValue, bool& ok, bool& outOfBounds);

    String path;
    RawIni const& ini;
    std::vector<Diagnostic> diags;
    int errorCount;
    int warningCount;
    bool enabled;

    /*  map context */
    int mapX, mapY, mapW, mapH;
    std::map<int, int> waypoints; /*  waypoint number -> cell */
    std::set<int> cellTriggerCells;
    std::vector<int> objectAnchors; /*  anchor cell of every pre-placed object */
    std::set<String> localHouses;   /*  lower-case IniName of houses listed in [Houses] */

    /*  registries */
    std::map<String, Named> regionNames, tagNames, variableNames, timerNames, messageNames, objectiveNames,
        orderSetNames, teamNames, ruleNames;
    std::vector<Named> regionOrder, tagOrder, variableOrder, timerOrder, messageOrder, objectiveOrder,
        orderSetOrder, teamOrder, ruleOrder;

    std::map<String, RegionInfo> regionInfo;
    std::map<String, TagInfo> tagInfo;
    std::map<String, VarInfo> varInfo;
    std::map<String, TimerInfo> timerInfo;
    std::map<String, ObjInfo> objInfo;
    std::map<String, OrderSetInfo> orderSetInfo;
    std::map<String, TeamInfo> teamInfo;
    std::map<String, String> messageTexts;
    std::vector<RuleInfo> rules;

    /*  cross-rule facts gathered while parsing rules */
    std::set<String> objectivesWritten; /*  lower-case names targeted by SetObjective */
    std::map<String, std::set<String> > objectivesWrittenStates;
    std::map<String, std::vector<String> > enableSources; /*  rule -> sections that EnableRule it */
};

void Validator::Raise(bool isError, String const& section, String const& key, String const& reason)
{
    Diagnostic d;
    d.isError = isError;
    d.section = section;
    d.key = key;
    d.reason = reason;
    diags.push_back(d);
    if (isError) {
        ++errorCount;
    } else {
        ++warningCount;
    }
}

std::vector<RawEntry> Validator::Entries(String const& section)
{
    std::vector<RawEntry> out;
    RawSection const* sec = Find(section);
    if (sec == NULL) {
        return out;
    }
    for (size_t i = 0; i < sec->entries.size(); ++i) {
        RawEntry const& entry = sec->entries[i];
        if (entry.malformed) {
            Error(section, String(),
                  Fmt("malformed line '%s' on line %d (expected key=value)", entry.key.c_str(), entry.line));
            continue;
        }
        out.push_back(entry);
    }
    return out;
}

bool Validator::Lookup(String const& section, String const& key, String& value) const
{
    RawSection const* sec = Find(section);
    if (sec == NULL) {
        return false;
    }
    for (size_t i = 0; i < sec->entries.size(); ++i) {
        RawEntry const& entry = sec->entries[i];
        if (!entry.malformed && SameNoCase(entry.key, key)) {
            value = entry.value;
            return true;
        }
    }
    return false;
}

void Validator::LoadMapContext(void)
{
    mapX = 0;
    mapY = 0;
    mapW = 128;
    mapH = 128;
    String value;
    if (Lookup("Map", "X", value)) {
        int v;
        if (ParseInt32(value, v)) {
            mapX = v;
        }
    }
    if (Lookup("Map", "Y", value)) {
        int v;
        if (ParseInt32(value, v)) {
            mapY = v;
        }
    }
    if (Lookup("Map", "Width", value)) {
        int v;
        if (ParseInt32(value, v) && v > 0) {
            mapW = v;
        }
    }
    if (Lookup("Map", "Height", value)) {
        int v;
        if (ParseInt32(value, v) && v > 0) {
            mapH = v;
        }
    }

    RawSection const* sec = Find("Waypoints");
    if (sec != NULL) {
        for (size_t i = 0; i < sec->entries.size(); ++i) {
            RawEntry const& entry = sec->entries[i];
            int number, cell;
            if (!entry.malformed && ParseNumber(entry.key, number) && ParseInt32(entry.value, cell)) {
                if (waypoints.find(number) == waypoints.end()) {
                    waypoints[number] = cell;
                }
            }
        }
    }

    sec = Find("CellTriggers");
    if (sec != NULL) {
        for (size_t i = 0; i < sec->entries.size(); ++i) {
            RawEntry const& entry = sec->entries[i];
            int cell;
            if (!entry.malformed && ParseInt32(entry.key, cell)) {
                cellTriggerCells.insert(cell);
            }
        }
    }

    static char const* const OBJECT_SECTIONS[] = {"STRUCTURES", "INFANTRY", "UNITS", "SHIPS", "AIRCRAFT"};
    for (size_t s = 0; s < ARRAY_SIZE(OBJECT_SECTIONS); ++s) {
        sec = Find(OBJECT_SECTIONS[s]);
        if (sec == NULL) {
            continue;
        }
        for (size_t i = 0; i < sec->entries.size(); ++i) {
            RawEntry const& entry = sec->entries[i];
            if (entry.malformed) {
                continue;
            }
            std::vector<String> tokens = Split(entry.value, ',');
            int cell;
            if (tokens.size() > 3 && ParseInt32(tokens[3], cell)) {
                objectAnchors.push_back(cell);
            }
        }
    }

    sec = Find("Houses");
    if (sec != NULL) {
        for (size_t i = 0; i < sec->entries.size(); ++i) {
            if (!sec->entries[i].malformed) {
                localHouses.insert(Lower(sec->entries[i].key));
            }
        }
    }
}

void Validator::DeclareIndexed(char const* kindLabel, char const* bodyPrefix, char const* indexSection,
                               char const* indexWord, char const* capName, std::map<String, Named>& out,
                               std::vector<Named>& order)
{
    int cap = CapValue(capName);
    RawSection const* sec = Find(indexSection);
    if (sec == NULL) {
        return;
    }
    std::vector<RawEntry> entries = Entries(indexSection);
    for (size_t i = 0; i < entries.size(); ++i) {
        RawEntry const& entry = entries[i];
        String name = entry.key;
        String low = Lower(name);
        if (!IsIdentifier(name)) {
            Error(indexSection, name, Fmt("invalid %s name '%s'", kindLabel, name.c_str()));
            continue;
        }
        if (out.find(low) != out.end()) {
            Error(indexSection, name, Fmt("duplicate %s name '%s'", kindLabel, name.c_str()));
            continue;
        }
        if ((int)out.size() >= cap) {
            Error(indexSection, name, Fmt("%s count exceeds cap %d", kindLabel, cap));
            continue;
        }
        if (!SameNoCase(entry.value, indexWord)) {
            Error(indexSection, name,
                  Fmt("index entry for %s '%s' must be '%s', got '%s'", kindLabel, name.c_str(), indexWord,
                      entry.value.c_str()));
        }
        Named n;
        n.name = name;
        n.section = String(bodyPrefix) + "." + name;
        out[low] = n;
        order.push_back(n);
    }
}

void Validator::DeclareKeyed(char const* kindLabel, char const* section, char const* capName,
                             std::map<String, Named>& out, std::vector<Named>& order)
{
    int cap = CapValue(capName);
    if (!HasSection(section)) {
        return;
    }
    std::vector<RawEntry> entries = Entries(section);
    for (size_t i = 0; i < entries.size(); ++i) {
        RawEntry const& entry = entries[i];
        String name = entry.key;
        String low = Lower(name);
        if (!IsIdentifier(name)) {
            Error(section, name, Fmt("invalid %s name '%s'", kindLabel, name.c_str()));
            continue;
        }
        if (out.find(low) != out.end()) {
            Error(section, name, Fmt("duplicate %s name '%s'", kindLabel, name.c_str()));
            continue;
        }
        if ((int)out.size() >= cap) {
            Error(section, name, Fmt("%s count exceeds cap %d", kindLabel, cap));
            continue;
        }
        Named n;
        n.name = name;
        n.section = section;
        out[low] = n;
        order.push_back(n);
    }
}

void Validator::CheckOrphanBodies(char const* kindLabel, char const* bodyPrefix, char const* indexSection,
                                  std::map<String, Named> const& registry)
{
    String prefix = String(bodyPrefix) + ".";
    std::vector<RawSection> const& sections = ini.Sections();
    for (size_t i = 0; i < sections.size(); ++i) {
        String const& name = sections[i].name;
        if (name.size() <= prefix.size() || !SameNoCase(name.substr(0, prefix.size()), prefix)) {
            continue;
        }
        String body = name.substr(prefix.size());
        if (registry.find(Lower(body)) == registry.end()) {
            Error(name, String(), Fmt("%s '%s' is not listed in [%s]", kindLabel, body.c_str(), indexSection));
        }
    }
}

bool Validator::ParseYesNo(String const& section, String const& key, String const& value, bool& out)
{
    if (SameNoCase(value, "yes")) {
        out = true;
        return true;
    }
    if (SameNoCase(value, "no")) {
        out = false;
        return true;
    }
    Error(section, key, Fmt("'%s' is not a boolean (expected yes or no)", value.c_str()));
    return false;
}

void Validator::ParseKvList(String const& section, String const& key, String const& text,
                            std::vector<std::pair<String, String> >& out, bool& ok)
{
    std::vector<String> tokens = Split(text, ',');
    for (size_t i = 0; i < tokens.size(); ++i) {
        String token = tokens[i];
        if (token.empty()) {
            Error(section, key, "empty token in key=value list");
            ok = false;
            continue;
        }
        size_t equals = token.find('=');
        if (equals == String::npos || equals == 0) {
            Error(section, key, Fmt("expected Key=Value, got '%s'", token.c_str()));
            ok = false;
            continue;
        }
        String name = Trim(token.substr(0, equals));
        String value = Trim(token.substr(equals + 1));
        if (value.empty()) {
            Error(section, key, Fmt("missing value for '%s'", name.c_str()));
            ok = false;
            continue;
        }
        for (size_t j = 0; j < out.size(); ++j) {
            if (SameNoCase(out[j].first, name)) {
                Error(section, key, Fmt("duplicate key '%s'", name.c_str()));
                ok = false;
            }
        }
        out.push_back(std::make_pair(name, value));
    }
}

int Validator::ParseIntValue(String const& section, String const& key, String const& fieldLabel, String const& value,
                             int minValue, int maxValue, bool& ok, bool& outOfBounds)
{
    int parsed = 0;
    if (!ParseInt32(value, parsed)) {
        Error(section, key, Fmt("'%s' is not an integer for %s", value.c_str(), fieldLabel.c_str()));
        ok = false;
        return 0;
    }
    if (parsed < minValue || parsed > maxValue) {
        if (parsed < minValue) {
            Error(section, key, Fmt("bad numeric bounds: integer %d is below minimum %d for %s", parsed, minValue,
                                    fieldLabel.c_str()));
        } else {
            Error(section, key, Fmt("bad numeric bounds: integer %d is above maximum %d for %s", parsed, maxValue,
                                    fieldLabel.c_str()));
        }
        ok = false;
        outOfBounds = true;
        return parsed;
    }
    return parsed;
}

/*******************************************************************************
 * Pass 0: [MS2] header. Absent section means the map is a legacy map.
 */
void Validator::PassHeader(void)
{
    enabled = false;
    RawSection const* sec = Find("MS2");
    if (sec == NULL) {
        return;
    }
    enabled = true;
    std::vector<RawEntry> entries = Entries("MS2");
    bool versionSeen = false;
    for (size_t i = 0; i < entries.size(); ++i) {
        RawEntry const& entry = entries[i];
        if (!SameNoCase(entry.key, "Version")) {
            Error("MS2", entry.key, Fmt("unknown key '%s' in [MS2] (expected only Version)", entry.key.c_str()));
            continue;
        }
        if (versionSeen) {
            Error("MS2", entry.key, "duplicate key 'Version'");
            continue;
        }
        versionSeen = true;
        int version;
        if (!ParseInt32(entry.value, version)) {
            Error("MS2", "Version", Fmt("'%s' is not an integer version", entry.value.c_str()));
        } else if (version != 1) {
            Error("MS2", "Version", Fmt("unsupported version %d (expected 1)", version));
        }
    }
    if (!versionSeen) {
        Error("MS2", "Version", "missing required key Version");
    }
}

/*******************************************************************************
 * Pass 1: regions.
 */
void Validator::PassRegions(void)
{
    for (size_t index = 0; index < regionOrder.size(); ++index) {
        Named const& named = regionOrder[index];
        String low = Lower(named.name);
        String body = named.section;
        RawSection const* sec = Find(body);
        if (sec == NULL) {
            Error(body, String(), Fmt("missing section %s for region '%s'", body.c_str(), named.name.c_str()));
            continue;
        }
        int errorsBefore = errorCount;
        std::set<int> cells;
        std::set<int> numbers;
        bool capHit = false;
        std::vector<RawEntry> entries = Entries(body);
        for (size_t i = 0; i < entries.size() && !capHit; ++i) {
            RawEntry const& entry = entries[i];
            static char const* const SHAPE = "Shape.";
            if (entry.key.size() <= strlen(SHAPE) || !SameNoCase(entry.key.substr(0, strlen(SHAPE)), SHAPE)) {
                Error(body, entry.key, Fmt("unknown key '%s' in region (expected Shape.N)", entry.key.c_str()));
                continue;
            }
            int number;
            if (!ParseNumber(entry.key.substr(strlen(SHAPE)), number) || number < 1) {
                Error(body, entry.key, Fmt("shape number in '%s' must be a positive integer", entry.key.c_str()));
                continue;
            }
            if (numbers.find(number) != numbers.end()) {
                Error(body, entry.key, Fmt("duplicate shape number %d", number));
                continue;
            }
            numbers.insert(number);

            std::vector<String> words = SplitWords(entry.value);
            if (words.empty()) {
                Error(body, entry.key, "expected 'Rect x,y,w,h', 'Cells c,...' or 'Waypoints n,...'");
                continue;
            }
            String keyword = Lower(words[0]);
            String rest;
            for (size_t w = 1; w < words.size(); ++w) {
                if (w > 1) {
                    rest += " ";
                }
                rest += words[w];
            }
            if (keyword == "rect") {
                std::vector<String> tokens = Split(rest, ',');
                int v[4];
                bool good = (tokens.size() == 4);
                for (size_t t = 0; good && t < 4; ++t) {
                    good = ParseInt32(tokens[t], v[t]);
                }
                if (!good) {
                    Error(body, entry.key, Fmt("Rect needs four integers x,y,w,h, got '%s'", rest.c_str()));
                    continue;
                }
                if (v[2] <= 0 || v[3] <= 0) {
                    Error(body, entry.key, Fmt("bad numeric bounds: Rect width and height must be positive, got %d,%d",
                                               v[2], v[3]));
                    continue;
                }
                int x0 = std::max(v[0], mapX);
                int y0 = std::max(v[1], mapY);
                long long x1 = (long long)v[0] + v[2] - 1;
                long long y1 = (long long)v[1] + v[3] - 1;
                int cx1 = (int)std::min<long long>(x1, mapX + mapW - 1);
                int cy1 = (int)std::min<long long>(y1, mapY + mapH - 1);
                if (x0 > cx1 || y0 > cy1) {
                    Error(body, entry.key, Fmt("Rect %d,%d,%d,%d lies outside the playable map", v[0], v[1], v[2], v[3]));
                    continue;
                }
                for (int y = y0; y <= cy1 && !capHit; ++y) {
                    for (int x = x0; x <= cx1; ++x) {
                        cells.insert(x + 128 * y);
                        if ((int)cells.size() > CapValue("cellsPerRegion")) {
                            Error(body, entry.key,
                                  Fmt("region has more than %d cells, exceeds cap %d", CapValue("cellsPerRegion"),
                                      CapValue("cellsPerRegion")));
                            capHit = true;
                            break;
                        }
                    }
                }
            } else if (keyword == "cells") {
                std::vector<String> tokens = Split(rest, ',');
                if (tokens.empty() || (tokens.size() == 1 && tokens[0].empty())) {
                    Error(body, entry.key, "Cells needs a comma list of cell numbers");
                    continue;
                }
                for (size_t t = 0; t < tokens.size() && !capHit; ++t) {
                    int cell;
                    if (!ParseInt32(tokens[t], cell)) {
                        Error(body, entry.key, Fmt("cell '%s' is not an integer", tokens[t].c_str()));
                        continue;
                    }
                    if (!CellNumberInMap(cell)) {
                        Error(body, entry.key, Fmt("cell %d is outside the playable map", cell));
                        continue;
                    }
                    cells.insert(cell);
                    if ((int)cells.size() > CapValue("cellsPerRegion")) {
                        Error(body, entry.key,
                              Fmt("region has more than %d cells, exceeds cap %d", CapValue("cellsPerRegion"),
                                  CapValue("cellsPerRegion")));
                        capHit = true;
                    }
                }
            } else if (keyword == "waypoints") {
                std::vector<String> tokens = Split(rest, ',');
                if (tokens.empty() || (tokens.size() == 1 && tokens[0].empty())) {
                    Error(body, entry.key, "Waypoints needs a comma list of waypoint numbers");
                    continue;
                }
                for (size_t t = 0; t < tokens.size() && !capHit; ++t) {
                    int number;
                    if (!ParseInt32(tokens[t], number)) {
                        Error(body, entry.key, Fmt("waypoint '%s' is not an integer", tokens[t].c_str()));
                        continue;
                    }
                    if (number < 0 || number > 99) {
                        Error(body, entry.key,
                              Fmt("waypoint %d is outside the waypoint range 0..99", number));
                        continue;
                    }
                    if (!WaypointDefined(number)) {
                        Error(body, entry.key, Fmt("waypoint %d is not defined in [Waypoints]", number));
                        continue;
                    }
                    int cell = WaypointCell(number);
                    if (!CellNumberInMap(cell)) {
                        Error(body, entry.key,
                              Fmt("waypoint %d cell %d is outside the playable map", number, cell));
                        continue;
                    }
                    cells.insert(cell);
                    if ((int)cells.size() > CapValue("cellsPerRegion")) {
                        Error(body, entry.key,
                              Fmt("region has more than %d cells, exceeds cap %d", CapValue("cellsPerRegion"),
                                  CapValue("cellsPerRegion")));
                        capHit = true;
                    }
                }
            } else {
                Error(body, entry.key,
                      Fmt("unknown shape '%s' (expected Rect, Cells or Waypoints)", words[0].c_str()));
            }
        }
        if (errorCount == errorsBefore && cells.empty()) {
            Error(body, String(), Fmt("region '%s' is empty", named.name.c_str()));
        }
        RegionInfo info;
        info.name = named.name;
        info.cells.assign(cells.begin(), cells.end());
        regionInfo[low] = info;
    }
}

/*******************************************************************************
 * Pass 2: tags. A tag names a cell whose single pre-placed object it follows.
 */
void Validator::PassTags(void)
{
    for (size_t index = 0; index < tagOrder.size(); ++index) {
        Named const& named = tagOrder[index];
        String low = Lower(named.name);
        String value;
        TagInfo info;
        info.name = named.name;
        info.cell = -1;
        info.resolved = false;
        tagInfo[low] = info;
        if (!Lookup("MS2.Tags", named.name, value)) {
            continue;
        }
        if (value.size() <= 5 || !SameNoCase(value.substr(0, 5), "Cell=")) {
            Error("MS2.Tags", named.name, Fmt("expected Cell=x,y, got '%s'", value.c_str()));
            continue;
        }
        std::vector<String> coords = Split(value.substr(5), ',');
        int x, y;
        if (coords.size() != 2 || !ParseInt32(coords[0], x) || !ParseInt32(coords[1], y)) {
            Error("MS2.Tags", named.name, Fmt("expected Cell=x,y with two integers, got '%s'", value.c_str()));
            continue;
        }
        if (!CellInMap(x, y)) {
            Error("MS2.Tags", named.name,
                  Fmt("anchor cell %d,%d is outside the playable map", x, y));
            continue;
        }
        int cell = x + 128 * y;
        if (cellTriggerCells.find(cell) != cellTriggerCells.end()) {
            Error("MS2.Tags", named.name,
                  Fmt("tag '%s' points at a cell trigger at cell %d (%d,%d)", named.name.c_str(), cell, x, y));
            continue;
        }
        int matches = 0;
        for (size_t a = 0; a < objectAnchors.size(); ++a) {
            if (objectAnchors[a] == cell) {
                ++matches;
            }
        }
        if (matches == 0) {
            Error("MS2.Tags", named.name,
                  Fmt("unresolved tag '%s': no pre-placed object at cell %d (%d,%d)", named.name.c_str(), cell, x,
                      y));
            continue;
        }
        if (matches > 1) {
            Error("MS2.Tags", named.name,
                  Fmt("ambiguous tag '%s': %d pre-placed objects at cell %d (%d,%d)", named.name.c_str(), matches,
                      cell, x, y));
            continue;
        }
        info.cell = cell;
        info.resolved = true;
        tagInfo[low] = info;
    }
}

/*******************************************************************************
 * Pass 3: variables.
 */
void Validator::PassVariables(void)
{
    for (size_t index = 0; index < variableOrder.size(); ++index) {
        Named const& named = variableOrder[index];
        String low = Lower(named.name);
        VarInfo info;
        info.name = named.name;
        info.houseScope = false;
        info.initial = 0;
        info.minValue = -2147483647 - 1;
        info.maxValue = 2147483647;
        varInfo[low] = info;

        String value;
        if (!Lookup("MS2.Variables", named.name, value)) {
            continue;
        }
        std::vector<std::pair<String, String> > fields;
        bool ok = true;
        ParseKvList("MS2.Variables", named.name, value, fields, ok);
        bool scopeSeen = false;
        bool boundsOk = true;
        for (size_t i = 0; i < fields.size(); ++i) {
            String const& key = fields[i].first;
            String const& raw = fields[i].second;
            if (SameNoCase(key, "Scope")) {
                scopeSeen = true;
                if (SameNoCase(raw, "Global")) {
                    info.houseScope = false;
                } else if (SameNoCase(raw, "House")) {
                    info.houseScope = true;
                } else {
                    Error("MS2.Variables", named.name, Fmt("Scope must be Global or House, got '%s'", raw.c_str()));
                    ok = false;
                }
            } else if (SameNoCase(key, "Initial") || SameNoCase(key, "Min") || SameNoCase(key, "Max")) {
                int parsed;
                if (!ParseInt32(raw, parsed)) {
                    Error("MS2.Variables", named.name,
                          Fmt("'%s' is not an integer for %s", raw.c_str(), key.c_str()));
                    ok = false;
                    boundsOk = false;
                    continue;
                }
                if (SameNoCase(key, "Initial")) {
                    info.initial = parsed;
                } else if (SameNoCase(key, "Min")) {
                    info.minValue = parsed;
                } else {
                    info.maxValue = parsed;
                }
            } else {
                Error("MS2.Variables", named.name,
                      Fmt("unknown key '%s' for variable (expected Scope, Initial, Min, Max)", key.c_str()));
                ok = false;
            }
        }
        if (!scopeSeen) {
            Error("MS2.Variables", named.name, "missing required key Scope (Global or House)");
            ok = false;
        }
        if (boundsOk && info.minValue > info.maxValue) {
            Error("MS2.Variables", named.name,
                  Fmt("bad numeric bounds: Min %d exceeds Max %d", info.minValue, info.maxValue));
            ok = false;
        } else if (boundsOk && (info.initial < info.minValue || info.initial > info.maxValue)) {
            Error("MS2.Variables", named.name,
                  Fmt("bad numeric bounds: Initial %d is outside Min %d..Max %d", info.initial, info.minValue,
                      info.maxValue));
            ok = false;
        }
        info.houseScope = ok && info.houseScope;
        varInfo[low] = info;
    }
}

/*******************************************************************************
 * Pass 4: timers.
 */
void Validator::PassTimers(void)
{
    for (size_t index = 0; index < timerOrder.size(); ++index) {
        Named const& named = timerOrder[index];
        TimerInfo info;
        info.name = named.name;
        timerInfo[Lower(named.name)] = info;

        String value;
        if (!Lookup("MS2.Timers", named.name, value)) {
            continue;
        }
        std::vector<std::pair<String, String> > fields;
        bool ok = true;
        ParseKvList("MS2.Timers", named.name, value, fields, ok);
        bool secondsSeen = false;
        for (size_t i = 0; i < fields.size(); ++i) {
            String const& key = fields[i].first;
            String const& raw = fields[i].second;
            if (SameNoCase(key, "Seconds")) {
                secondsSeen = true;
                bool bounds = false;
                info.seconds = ParseIntValue("MS2.Timers", named.name, "Seconds", raw, 0, 2147483647, ok, bounds);
            } else if (SameNoCase(key, "Start")) {
                if (SameNoCase(raw, "Scenario")) {
                    info.startScenario = true;
                } else if (!SameNoCase(raw, "Manual")) {
                    Error("MS2.Timers", named.name,
                          Fmt("Start must be Manual or Scenario, got '%s'", raw.c_str()));
                }
            } else if (SameNoCase(key, "Visible")) {
                bool visible = false;
                if (ParseYesNo("MS2.Timers", named.name, raw, visible) && visible) {
                    Warning("MS2.Timers", named.name,
                            Fmt("visible timer '%s' has no display support in this version; it is treated as not "
                                "visible",
                                named.name.c_str()));
                }
            } else {
                Error("MS2.Timers", named.name,
                      Fmt("unknown key '%s' for timer (expected Seconds, Start, Visible)", key.c_str()));
            }
        }
        if (!secondsSeen) {
            Error("MS2.Timers", named.name, "missing required key Seconds");
        }
        timerInfo[Lower(named.name)] = info;
    }
}

/*******************************************************************************
 * Pass 5: messages.
 */
void Validator::PassMessages(void)
{
    if (!HasSection("MS2.Messages")) {
        return;
    }
    std::vector<RawEntry> entries = Entries("MS2.Messages");
    for (size_t i = 0; i < entries.size(); ++i) {
        RawEntry const& entry = entries[i];
        if (messageNames.find(Lower(entry.key)) == messageNames.end()) {
            continue;
        }
        if (Trim(entry.value).empty()) {
            Error("MS2.Messages", entry.key, Fmt("message '%s' has empty text", entry.key.c_str()));
        }
        messageTexts[Lower(entry.key)] = Trim(entry.value);
    }
}

/*******************************************************************************
 * Pass 6: objectives.
 */
void Validator::PassObjectives(void)
{
    for (size_t index = 0; index < objectiveOrder.size(); ++index) {
        Named const& named = objectiveOrder[index];
        String low = Lower(named.name);
        String body = named.section;
        ObjInfo info;
        info.name = named.name;
        info.initial = "hidden";
        info.valid = false;
        objInfo[low] = info;
        RawSection const* sec = Find(body);
        if (sec == NULL) {
            Error(body, String(), Fmt("missing section %s for objective '%s'", body.c_str(), named.name.c_str()));
            continue;
        }
        std::vector<RawEntry> entries = Entries(body);
        std::set<String> seen;
        bool kindSeen = false, titleSeen = false;
        bool good = true;
        String initialRaw = "Hidden";
        bool initialSeen = false;
        for (size_t i = 0; i < entries.size(); ++i) {
            RawEntry const& entry = entries[i];
            String keyLow = Lower(entry.key);
            if (seen.find(keyLow) != seen.end()) {
                Error(body, entry.key, Fmt("duplicate key '%s'", entry.key.c_str()));
                good = false;
                continue;
            }
            seen.insert(keyLow);
            if (SameNoCase(entry.key, "Kind")) {
                kindSeen = true;
                if (!SameNoCase(entry.value, "Primary") && !SameNoCase(entry.value, "Secondary")) {
                    Error(body, entry.key,
                          Fmt("unknown objective kind '%s' (expected Primary or Secondary)", entry.value.c_str()));
                    good = false;
                }
            } else if (SameNoCase(entry.key, "For")) {
                ResolveHouse(body, entry.key, entry.value, false);
            } else if (SameNoCase(entry.key, "Title")) {
                titleSeen = true;
                if (Trim(entry.value).empty()) {
                    Error(body, entry.key, "Title must not be empty");
                    good = false;
                }
            } else if (SameNoCase(entry.key, "Text")) {
                /*  free display text */
            } else if (SameNoCase(entry.key, "Initial")) {
                initialSeen = true;
                initialRaw = entry.value;
                if (SameNoCase(entry.value, "Hidden") || SameNoCase(entry.value, "Active")) {
                    info.initial = Lower(entry.value);
                } else if (FindEnumValue(FindEnumIndex("objectiveState"), entry.value) >= 0) {
                    Error(body, entry.key,
                          Fmt("initial objective state must be Hidden or Active, got '%s'", entry.value.c_str()));
                    good = false;
                } else {
                    Error(body, entry.key, Fmt("unknown objective state '%s'", entry.value.c_str()));
                    good = false;
                }
            } else {
                Error(body, entry.key,
                      Fmt("unknown key '%s' for objective (expected Kind, For, Title, Text, Initial)", entry.key.c_str()));
                good = false;
            }
        }
        if (!kindSeen) {
            Error(body, "Kind", "missing required key Kind");
            good = false;
        }
        if (!titleSeen) {
            Error(body, "Title", "missing required key Title");
            good = false;
        }
        (void)initialSeen;
        info.valid = good;
        objInfo[low] = info;
    }
}

/*******************************************************************************
 * Operation parsing: the catalogue-driven part shared by rule conditions,
 * rule actions and order steps.
 */
bool Validator::ParseOperation(int category, String const& section, String const& prefix, String const& typeName,
                               std::vector<std::pair<String, String> > const& rawFields, ParsedOp& out)
{
    out.def = NULL;
    out.typeName = typeName;
    out.section = section;
    out.prefix = prefix;
    out.values.clear();

    char const* label = category == CAT_CONDITION ? "condition" : (category == CAT_ACTION ? "action" : "order");
    char const* labelPhrase = category == CAT_CONDITION ? "a condition" : (category == CAT_ACTION ? "an action" : "an order");
    OpDef const* table = category == CAT_CONDITION ? Conditions : (category == CAT_ACTION ? Actions : Orders);
    int count = category == CAT_CONDITION ? ConditionCount : (category == CAT_ACTION ? ActionCount : OrderCount);

    std::vector<std::pair<String, String> > const& fields = rawFields;
    (void)fields;

    OpDef const* def = FindOp(table, count, typeName);
    if (def == NULL) {
        /*  An operation of another kind is a wrong reference kind. */
        if (category != CAT_CONDITION && FindCondition(typeName) != NULL) {
            Error(section, prefix + ".Type", Fmt("wrong reference kind: '%s' is a condition, not %s", typeName.c_str(), labelPhrase));
        } else if (category != CAT_ACTION && FindAction(typeName) != NULL) {
            Error(section, prefix + ".Type", Fmt("wrong reference kind: '%s' is an action, not %s", typeName.c_str(), labelPhrase));
        } else if (category != CAT_ORDER && FindOrder(typeName) != NULL) {
            Error(section, prefix + ".Type", Fmt("wrong reference kind: '%s' is an order, not %s", typeName.c_str(), labelPhrase));
        } else {
            Error(section, prefix + ".Type", Fmt("unknown %s '%s'", label, typeName.c_str()));
        }
        return false;
    }
    out.def = def;

    /*  Field names, duplicates and unknown fields. */
    for (size_t i = 0; i < rawFields.size(); ++i) {
        String const& rawName = rawFields[i].first;
        String const& rawValue = rawFields[i].second;
        FieldDef const* field = FindField(def, rawName);
        if (field == NULL) {
            Error(section, prefix + "." + rawName,
                  Fmt("unknown field '%s' for %s %s", rawName.c_str(), label, def->name));
            continue;
        }
        if (out.values.find(field->name) != out.values.end()) {
            Error(section, prefix + "." + field->name, Fmt("duplicate field '%s'", field->name));
            continue;
        }
        out.values[field->name] = rawValue;
    }

    /*  Required fields. */
    for (int i = 0; i < def->fieldCount; ++i) {
        FieldDef const& field = def->fields[i];
        if (field.required && out.values.find(field.name) == out.values.end()) {
            Error(section, prefix + "." + field.name,
                  Fmt("missing required field '%s' for %s %s", field.name, label, def->name));
        }
    }

    /*  Values. */
    int houseEnum = FindEnumIndex("houseFilter");
    for (int i = 0; i < def->fieldCount; ++i) {
        FieldDef const& field = def->fields[i];
        std::map<String, String>::const_iterator it = out.values.find(field.name);
        if (it == out.values.end()) {
            continue;
        }
        String const& value = it->second;
        String key = prefix + "." + field.name;
        if (field.type == FIELD_INTEGER) {
            int parsed;
            if (!ParseInt32(value, parsed)) {
                Error(section, key, Fmt("'%s' is not an integer for %s", value.c_str(), field.name));
                continue;
            }
            if (field.hasMin && parsed < field.minValue) {
                Error(section, key,
                      Fmt("bad numeric bounds: integer %d is below minimum %d for %s", parsed, field.minValue,
                          field.name));
            } else if (field.hasMax && parsed > field.maxValue) {
                Error(section, key,
                      Fmt("bad numeric bounds: integer %d is above maximum %d for %s", parsed, field.maxValue,
                          field.name));
            }
        } else if (field.type == FIELD_BOOLEAN) {
            if (!SameNoCase(value, "yes") && !SameNoCase(value, "no")) {
                Error(section, key, Fmt("'%s' is not a boolean (expected yes or no)", value.c_str()));
            }
        } else if (field.type == FIELD_ENUM) {
            if (field.enumIndex == houseEnum) {
                continue; /*  concrete house names are checked by ResolveHouse */
            }
            if (FindEnumValue(field.enumIndex, value) >= 0) {
                continue;
            }
            char const* enumName = Enums[field.enumIndex].name;
            if (strcmp(enumName, "objectiveState") == 0) {
                Error(section, key, Fmt("unknown objective state '%s'", value.c_str()));
            } else if (strcmp(enumName, "formation") == 0) {
                Error(section, key, Fmt("illegal formation '%s' (expected one of: %s)", value.c_str(),
                                        JoinEnum(field.enumIndex).c_str()));
            } else if (strcmp(enumName, "quarry") == 0) {
                Error(section, key, Fmt("illegal quarry '%s' (expected one of: %s)", value.c_str(),
                                        JoinEnum(field.enumIndex).c_str()));
            } else {
                Error(section, key,
                      Fmt("'%s' is not a valid %s value (expected one of: %s)", value.c_str(), enumName,
                          JoinEnum(field.enumIndex).c_str()));
            }
        }
    }

    /*  Mutually exclusive argument groups (oneOf). */
    for (int g = 0; g < def->oneOfCount; ++g) {
        char const* group = def->oneOf[g];
        std::vector<String> present;
        std::vector<String> members;
        for (int i = 0; i < def->fieldCount; ++i) {
            FieldDef const& field = def->fields[i];
            if (field.group == NULL || strcmp(field.group, group) != 0) {
                continue;
            }
            members.push_back(field.name);
            if (out.values.find(field.name) != out.values.end()) {
                present.push_back(field.name);
            }
        }
        if (present.empty()) {
            Error(section, prefix + "." + members[0],
                  Fmt("missing argument: exactly one of %s is required for %s %s", JoinComma(members).c_str(), label,
                      def->name));
        } else if (present.size() > 1) {
            for (size_t p = 1; p < present.size(); ++p) {
                Error(section, prefix + "." + present[p],
                      Fmt("mutually exclusive arguments: %s and %s cannot be combined in %s %s", present[0].c_str(),
                          present[p].c_str(), label, def->name));
            }
        }
    }
    return true;
}

String Validator::JoinEnum(int enumIndex) const
{
    std::vector<String> values;
    for (int i = 0; i < Enums[enumIndex].count; ++i) {
        values.push_back(Enums[enumIndex].values[i]);
    }
    return JoinComma(values);
}

bool Validator::KnownHouse(String const& value, bool concreteOnly) const
{
    int houseEnum = FindEnumIndex("houseFilter");
    if (FindEnumValue(houseEnum, value) >= 0) {
        return !concreteOnly;
    }
    HousesType house = HouseTypeClass::From_Name(value.c_str());
    if (house == HOUSE_NONE) {
        return false;
    }
    String iniName = Lower(HouseTypeClass::As_Reference(house).IniName);
    return localHouses.find(iniName) != localHouses.end();
}

void Validator::ResolveHouse(String const& section, String const& key, String const& value, bool concreteOnly)
{
    int houseEnum = FindEnumIndex("houseFilter");
    int filter = FindEnumValue(houseEnum, value);
    if (filter >= 0) {
        if (concreteOnly) {
            Error(section, key,
                  Fmt("wrong reference kind: '%s' must be a concrete house, got filter '%s'", key.c_str(),
                      value.c_str()));
        }
        return;
    }
    if (!KnownHouse(value, true)) {
        Error(section, key, Fmt("unknown house '%s'", value.c_str()));
    }
}

void Validator::ResolveReference(String const& section, String const& key, String const& kind, String const& value)
{
    String low = Lower(value);
    if (kind == "region") {
        if (regionNames.find(low) == regionNames.end()) {
            Error(section, key, Fmt("unresolved region '%s'", value.c_str()));
        }
    } else if (kind == "tag") {
        if (tagNames.find(low) == tagNames.end()) {
            Error(section, key, Fmt("unresolved tag '%s'", value.c_str()));
        }
    } else if (kind == "variable") {
        if (variableNames.find(low) == variableNames.end()) {
            Error(section, key, Fmt("unresolved variable '%s'", value.c_str()));
        }
    } else if (kind == "timer") {
        if (timerNames.find(low) == timerNames.end()) {
            Error(section, key, Fmt("unresolved timer '%s'", value.c_str()));
        }
    } else if (kind == "objective") {
        if (objectiveNames.find(low) == objectiveNames.end()) {
            Error(section, key, Fmt("unresolved objective '%s'", value.c_str()));
        }
    } else if (kind == "message") {
        if (messageNames.find(low) == messageNames.end()) {
            Error(section, key, Fmt("unresolved message '%s'", value.c_str()));
        }
    } else if (kind == "team") {
        if (teamNames.find(low) == teamNames.end()) {
            Error(section, key, Fmt("unresolved team '%s'", value.c_str()));
        }
    } else if (kind == "orderSet") {
        if (orderSetNames.find(low) == orderSetNames.end()) {
            Error(section, key, Fmt("unresolved order set '%s'", value.c_str()));
        }
    } else if (kind == "rule") {
        if (ruleNames.find(low) == ruleNames.end()) {
            Error(section, key, Fmt("unresolved rule '%s'", value.c_str()));
        }
    } else if (kind == "sound") {
        if (Voc_From_Name(value.c_str()) == VOC_NONE) {
            Error(section, key, Fmt("unknown sound '%s'", value.c_str()));
        }
    } else if (kind == "speech") {
        if (!IsSpeechName(value)) {
            Error(section, key, Fmt("unknown speech '%s'", value.c_str()));
        }
    } else if (kind == "theme") {
        if (!IsThemeName(value)) {
            Error(section, key, Fmt("unknown theme '%s'", value.c_str()));
        }
    } else if (kind == "movie") {
        if (!IsMovieName(value)) {
            Error(section, key, Fmt("unknown movie '%s'", value.c_str()));
        }
    } else if (kind == "special") {
        if (!IsSpecialWeaponName(value)) {
            Error(section, key, Fmt("unknown special weapon '%s'", value.c_str()));
        }
    } else if (kind == "type") {
        if (!IsObjectTypeName(value)) {
            Error(section, key, Fmt("unknown type '%s'", value.c_str()));
        }
    } else if (kind == "buildingType") {
        if (!IsBuildingTypeName(value)) {
            Error(section, key, Fmt("unknown building type '%s'", value.c_str()));
        }
    } else if (kind == "stream") {
        if (!IsIdentifier(value)) {
            Error(section, key, Fmt("'%s' is not a valid stream name", value.c_str()));
        }
    } else {
        Error(section, key, Fmt("internal: unknown reference kind '%s'", kind.c_str()));
    }
}

void Validator::ResolveOperation(ParsedOp const& op, int category, RuleInfo const* rule)
{
    (void)category;
    if (op.def == NULL) {
        return;
    }
    int houseEnum = FindEnumIndex("houseFilter");
    for (int i = 0; i < op.def->fieldCount; ++i) {
        FieldDef const& field = op.def->fields[i];
        std::map<String, String>::const_iterator it = op.values.find(field.name);
        if (it == op.values.end()) {
            continue;
        }
        String key = op.prefix + "." + field.name;
        String const& value = it->second;
        if (field.type == FIELD_ENUM && field.enumIndex == houseEnum) {
            ResolveHouse(op.section, key, value, false);
        } else if (field.type == FIELD_REFERENCE) {
            ResolveReference(op.section, key, field.referenceKind, value);
            if (strcmp(field.referenceKind, "variable") == 0) {
                std::map<String, VarInfo>::const_iterator var = varInfo.find(Lower(value));
                if (var != varInfo.end() && var->second.houseScope && op.values.find("House") == op.values.end()
                    && (rule == NULL || !rule->forPresent)) {
                    Error(op.section, key,
                          Fmt("house-scoped variable '%s' needs For or an explicit House", value.c_str()));
                }
            }
        }
    }
}

/*******************************************************************************
 * Pass 7: order sets.
 */
void Validator::PassOrderSets(void)
{
    int stepCap = CapValue("stepsPerOrderSet");
    int actionCap = CapValue("actionsPerOrderStep");
    for (size_t index = 0; index < orderSetOrder.size(); ++index) {
        Named const& named = orderSetOrder[index];
        String low = Lower(named.name);
        String body = named.section;
        OrderSetInfo info;
        info.name = named.name;
        info.loop = false;
        orderSetInfo[low] = info;

        RawSection const* sec = Find(body);
        if (sec == NULL) {
            Error(body, String(), Fmt("missing section %s for order set '%s'", body.c_str(), named.name.c_str()));
            continue;
        }
        std::vector<RawEntry> entries = Entries(body);
        std::map<int, String> stepKeys;
        for (size_t i = 0; i < entries.size(); ++i) {
            RawEntry const& entry = entries[i];
            if (SameNoCase(entry.key, "Loop")) {
                bool loop = false;
                if (ParseYesNo(body, entry.key, entry.value, loop)) {
                    info.loop = loop;
                }
                continue;
            }
            int stepNumber;
            if (!ParseNumber(entry.key, stepNumber) || stepNumber < 1) {
                Error(body, entry.key,
                      Fmt("unknown key '%s' in order set (expected a step number or Loop)", entry.key.c_str()));
                continue;
            }
            if (stepKeys.find(stepNumber) != stepKeys.end()) {
                Error(body, entry.key, Fmt("duplicate step number %d", stepNumber));
                continue;
            }
            if ((int)stepKeys.size() >= stepCap) {
                Error(body, entry.key, Fmt("order set has more than %d steps, exceeds cap %d", stepCap, stepCap));
                continue;
            }
            stepKeys[stepNumber] = entry.key;
            info.steps.insert(stepNumber);

            std::vector<String> parts = Split(entry.value, ';');
            if ((int)parts.size() > actionCap) {
                Error(body, entry.key,
                      Fmt("step '%s' has %d orders, exceeds cap %d", entry.key.c_str(), (int)parts.size(), actionCap));
            }
            for (size_t p = 0; p < parts.size(); ++p) {
                std::vector<String> words = SplitWords(parts[p]);
                String prefix = parts.size() > 1 ? Fmt("%s.%d", entry.key.c_str(), (int)p + 1) : entry.key;
                if (words.empty()) {
                    Error(body, entry.key, Fmt("step '%s' is empty", entry.key.c_str()));
                    continue;
                }
                std::vector<std::pair<String, String> > rawFields;
                bool syntaxOk = true;
                for (size_t w = 1; w < words.size(); ++w) {
                    size_t equals = words[w].find('=');
                    if (equals == String::npos || equals == 0) {
                        Error(body, entry.key,
                              Fmt("step '%s': expected Key=Value, got '%s'", entry.key.c_str(), words[w].c_str()));
                        syntaxOk = false;
                        continue;
                    }
                    rawFields.push_back(std::make_pair(Trim(words[w].substr(0, equals)), Trim(words[w].substr(equals + 1))));
                }
                if (!syntaxOk) {
                    continue;
                }
                ParsedOp op;
                if (!ParseOperation(CAT_ORDER, body, prefix, words[0], rawFields, op) || op.def == NULL) {
                    continue;
                }
                ResolveOperation(op, CAT_ORDER, NULL);
                op.number = stepNumber;
                op.prefix = prefix;
                info.stepOrders[stepNumber].push_back(Lower(op.def->name));
                info.stepOps[stepNumber].push_back(op);
                if (SameNoCase(op.def->name, "Goto")) {
                    std::map<String, String>::const_iterator it = op.values.find("Step");
                    int target = 0;
                    if (it != op.values.end() && ParseInt32(it->second, target)) {
                        OrderSetInfo::GotoRef ref;
                        ref.from = stepNumber;
                        ref.target = target;
                        ref.key = prefix + ".Step";
                        info.gotos.push_back(ref);
                        if (parts.size() > 1) {
                            Error(body, prefix + ".Type", "Goto must be the only order in its step");
                        }
                    }
                } else if (SameNoCase(op.def->name, "Wait") || SameNoCase(op.def->name, "Guard")) {
                    std::map<String, String>::const_iterator it = op.values.find("Seconds");
                    int seconds = 0;
                    if (it != op.values.end() && ParseInt32(it->second, seconds) && seconds > 0) {
                        info.breakSteps.insert(stepNumber);
                    }
                } else if (SameNoCase(op.def->name, "Stop")) {
                    info.breakSteps.insert(stepNumber);
                }
            }
        }

        /*  Goto must stay inside the order set. */
        for (size_t g = 0; g < info.gotos.size(); ++g) {
            OrderSetInfo::GotoRef const& ref = info.gotos[g];
            if (info.steps.find(ref.target) == info.steps.end()) {
                Error(body, ref.key,
                      Fmt("Goto Step=%d is outside order set '%s': there is no step %d", ref.target,
                          named.name.c_str(), ref.target));
            }
        }
        /*  Backward jumps need a Wait, Guard or Stop on the cycle unless Loop=yes. */
        if (!info.loop) {
            for (size_t g = 0; g < info.gotos.size(); ++g) {
                OrderSetInfo::GotoRef const& ref = info.gotos[g];
                if (ref.target >= ref.from) {
                    continue;
                }
                bool canBreak = false;
                for (int s = ref.target; s <= ref.from && !canBreak; ++s) {
                    if (info.breakSteps.find(s) != info.breakSteps.end()) {
                        canBreak = true;
                    }
                }
                /*  Steps skipped because they hold their own Goto elsewhere do not break the loop. */
                if (!canBreak) {
                    Warning(body, ref.key,
                            Fmt("order set '%s' cannot terminate: Goto Step=%d loops back to step %d without a "
                                "positive Wait, Guard or Stop (add Loop=yes if intended)",
                                named.name.c_str(), ref.target, ref.target));
                }
            }
        }
        orderSetInfo[low] = info;
    }
}

/*******************************************************************************
 * Pass 8: team types.
 */
void Validator::PassTeams(void)
{
    int memberCap = CapValue("memberEntriesPerTeam");
    int flagsEnum = FindEnumIndex("teamFlags");
    for (size_t index = 0; index < teamOrder.size(); ++index) {
        Named const& named = teamOrder[index];
        String low = Lower(named.name);
        String body = named.section;
        TeamInfo info;
        info.name = named.name;
        teamInfo[low] = info;

        RawSection const* sec = Find(body);
        if (sec == NULL) {
            Error(body, String(), Fmt("missing section %s for team '%s'", body.c_str(), named.name.c_str()));
            continue;
        }
        std::vector<RawEntry> entries = Entries(body);
        std::set<String> seen;
        for (size_t i = 0; i < entries.size(); ++i) {
            RawEntry const& entry = entries[i];
            String keyLow = Lower(entry.key);
            if (seen.find(keyLow) != seen.end()) {
                Error(body, entry.key, Fmt("duplicate key '%s'", entry.key.c_str()));
                continue;
            }
            seen.insert(keyLow);
            String const& value = entry.value;
            if (SameNoCase(entry.key, "Owner")) {
                ResolveHouse(body, entry.key, value, true);
                HousesType ownerHouse = HouseTypeClass::From_Name(value.c_str());
                if (ownerHouse != HOUSE_NONE) {
                    info.owner = (int)ownerHouse;
                }
            } else if (SameNoCase(entry.key, "Origin")) {
                if (SameNoCase(value, "Home")) {
                    /*  Home is waypoint 98 (WAYPT_HOME). */
                    info.originWaypoint = WAYPT_HOME;
                } else if (value.size() > 9 && SameNoCase(value.substr(0, 9), "Waypoint=")) {
                    int number;
                    if (!ParseInt32(Trim(value.substr(9)), number)) {
                        Error(body, entry.key, Fmt("'%s' is not an integer for Origin waypoint", value.c_str()));
                    } else if (number < 0 || number > 99) {
                        Error(body, entry.key,
                              Fmt("waypoint %d is outside the waypoint range 0..99", number));
                    } else if (!WaypointDefined(number)) {
                        Error(body, entry.key, Fmt("waypoint %d is not defined in [Waypoints]", number));
                    } else {
                        info.originWaypoint = number;
                    }
                } else {
                    Error(body, entry.key, Fmt("Origin must be Home or Waypoint=<n>, got '%s'", value.c_str()));
                }
            } else if (SameNoCase(entry.key, "Members")) {
                std::vector<String> tokens = Split(value, ',');
                int count = 0;
                bool capped = false;
                for (size_t t = 0; t < tokens.size(); ++t) {
                    String token = tokens[t];
                    if (token.empty()) {
                        Error(body, entry.key, "empty member entry (expected Type:Count)");
                        continue;
                    }
                    ++count;
                    if (count > memberCap && !capped) {
                        Error(body, entry.key,
                              Fmt("team has more than %d member entries, exceeds cap %d", memberCap, memberCap));
                        capped = true;
                        break;
                    }
                    size_t colon = token.find(':');
                    if (colon == String::npos) {
                        Error(body, entry.key, Fmt("member '%s' must be Type:Count", token.c_str()));
                        continue;
                    }
                    String typeName = Trim(token.substr(0, colon));
                    String countText = Trim(token.substr(colon + 1));
                    int quantity;
                    if (!ParseInt32(countText, quantity)) {
                        Error(body, entry.key,
                              Fmt("'%s' is not an integer for member count of '%s'", countText.c_str(), typeName.c_str()));
                    } else if (quantity < 1) {
                        Error(body, entry.key,
                              Fmt("bad numeric bounds: member count %d for '%s' must be at least 1", quantity,
                                  typeName.c_str()));
                    }
                    if (!IsObjectTypeName(typeName)) {
                        Error(body, entry.key, Fmt("unknown type '%s' in Members", typeName.c_str()));
                    } else if (quantity >= 1) {
                        TeamMemberInfo member;
                        member.type = typeName;
                        member.count = quantity;
                        info.members.push_back(member);
                    }
                }
            } else if (SameNoCase(entry.key, "Max")) {
                bool ok = true, bounds = false;
                info.maxCount = ParseIntValue(body, entry.key, "Max", value, 1, 2147483647, ok, bounds);
            } else if (SameNoCase(entry.key, "Priority")) {
                bool ok = true, bounds = false;
                info.priority = ParseIntValue(body, entry.key, "Priority", value, -2147483647 - 1, 2147483647, ok, bounds);
            } else if (SameNoCase(entry.key, "Flags")) {
                std::vector<String> tokens = Split(value, ',');
                for (size_t t = 0; t < tokens.size(); ++t) {
                    String flag = tokens[t];
                    if (flag.empty() || FindEnumValue(flagsEnum, flag) >= 0 || SameNoCase(flag, "Reinforcable")) {
                        if (flag.empty()) {
                            Error(body, entry.key, "empty team flag");
                        } else if (SameNoCase(flag, "Recruitable")) {
                            info.flags |= MS2_TEAM_RECRUITABLE;
                        } else if (SameNoCase(flag, "Prebuilt")) {
                            info.flags |= MS2_TEAM_PREBUILT;
                        } else if (SameNoCase(flag, "Autocreate")) {
                            info.flags |= MS2_TEAM_AUTOCREATE;
                        } else if (SameNoCase(flag, "Suicide")) {
                            info.flags |= MS2_TEAM_SUICIDE;
                        } else if (SameNoCase(flag, "RoundAbout")) {
                            info.flags |= MS2_TEAM_ROUNDABOUT;
                        }
                        continue;
                    }
                    Error(body, entry.key,
                          Fmt("unknown team flag '%s' (expected one of: %s, Reinforcable)", flag.c_str(),
                              JoinEnum(flagsEnum).c_str()));
                }
            } else if (SameNoCase(entry.key, "Orders")) {
                ResolveReference(body, entry.key, "orderSet", value);
                info.orders = value;
            } else {
                Error(body, entry.key,
                      Fmt("unknown key '%s' for team (expected %s)", entry.key.c_str(), JoinEnum(FindEnumIndex("teamBodyField")).c_str()));
            }
        }
        static char const* const REQUIRED[] = {"Owner", "Origin", "Members", "Max", "Orders"};
        for (size_t r = 0; r < ARRAY_SIZE(REQUIRED); ++r) {
            if (seen.find(Lower(REQUIRED[r])) == seen.end()) {
                Error(body, REQUIRED[r], Fmt("missing required key %s for team '%s'", REQUIRED[r], named.name.c_str()));
            }
        }
        teamInfo[low] = info;
    }
}

/*******************************************************************************
 * Pass 9: rules.
 */
void Validator::BuildRuleOps(RuleInfo& info, std::map<int, RuleFieldSet> const& groups, bool condition)
{
    String const& body = info.named.section;
    char const* label = condition ? "conditions" : "actions";
    char const* prefix = condition ? "Condition" : "Action";
    int cap = CapValue(condition ? "conditionsPerRule" : "actionsPerRule");

    if ((int)groups.size() > cap) {
        int seen = 0;
        std::map<int, RuleFieldSet>::const_iterator it = groups.begin();
        for (; it != groups.end(); ++it) {
            if (seen == cap) {
                break;
            }
            ++seen;
        }
        int number = it == groups.end() ? 0 : it->first;
        Error(body, Fmt("%s.%d.Type", prefix, number),
              Fmt("rule '%s' has %d %s, exceeds cap %d", info.named.name.c_str(), (int)groups.size(), label, cap));
    }

    for (std::map<int, RuleFieldSet>::const_iterator it = groups.begin(); it != groups.end(); ++it) {
        int number = it->first;
        RuleFieldSet const& group = it->second;
        String loc = Fmt("%s.%d", prefix, number);
        std::map<String, std::pair<String, String> >::const_iterator type = group.fields.find("type");
        if (type == group.fields.end()) {
            Error(body, loc + ".Type", Fmt("missing required key %s.Type", loc.c_str()));
            continue;
        }
        ParsedOp op;
        op.number = number;
        std::vector<std::pair<String, String> > rawFields;
        for (std::map<String, std::pair<String, String> >::const_iterator f = group.fields.begin(); f != group.fields.end();
             ++f) {
            if (f->first == "type") {
                continue;
            }
            if (condition && f->first == "not") {
                if (SameNoCase(f->second.second, "yes")) {
                    op.negated = true;
                } else if (!SameNoCase(f->second.second, "no")) {
                    Error(body, loc + "." + f->second.first,
                          Fmt("'%s' is not a boolean (expected yes or no)", f->second.second.c_str()));
                }
                continue;
            }
            rawFields.push_back(f->second);
        }
        bool known = ParseOperation(condition ? CAT_CONDITION : CAT_ACTION, body, loc, type->second.second, rawFields, op);
        if (known && op.def != NULL) {
            if (condition && op.negated && op.def->edge) {
                Error(body, loc + ".Not", Fmt("cannot negate edge condition '%s': an edge is not a level test", op.def->name));
            }
            ResolveOperation(op, condition ? CAT_CONDITION : CAT_ACTION, &info);
        }
        if (condition) {
            info.conditions.push_back(op);
        } else {
            info.actions.push_back(op);
        }
    }
}

void Validator::PassRules(void)
{
    for (size_t index = 0; index < ruleOrder.size(); ++index) {
        Named const& named = ruleOrder[index];
        RuleInfo info;
        info.named = named;
        String body = named.section;
        RawSection const* sec = Find(body);
        if (sec == NULL) {
            Error(body, String(), Fmt("missing section %s for rule '%s'", body.c_str(), named.name.c_str()));
            rules.push_back(info);
            continue;
        }
        std::vector<RawEntry> entries = Entries(body);
        std::map<int, RuleFieldSet> condGroups, actGroups;
        std::set<String> simpleSeen;
        for (size_t i = 0; i < entries.size(); ++i) {
            RawEntry const& entry = entries[i];
            String key = entry.key;
            String keyLow = Lower(key);
            String const& value = entry.value;
            bool simple = SameNoCase(key, "For") || SameNoCase(key, "When") || SameNoCase(key, "Fire")
                || SameNoCase(key, "CooldownSeconds") || SameNoCase(key, "Start") || SameNoCase(key, "Priority");
            if (simple) {
                if (!simpleSeen.insert(keyLow).second) {
                    Error(body, key, Fmt("duplicate key '%s'", key.c_str()));
                    continue;
                }
                if (SameNoCase(key, "For")) {
                    info.forPresent = true;
                    info.forHouse = value;
                    ResolveHouse(body, key, value, false);
                } else if (SameNoCase(key, "When")) {
                    if (SameNoCase(value, "All")) {
                        info.whenAll = true;
                    } else if (SameNoCase(value, "Any")) {
                        info.whenAll = false;
                    } else {
                        Error(body, key, Fmt("When must be All or Any, got '%s'", value.c_str()));
                    }
                } else if (SameNoCase(key, "Fire")) {
                    if (SameNoCase(value, "Once")) {
                        info.fireOnce = true;
                    } else if (SameNoCase(value, "Repeat")) {
                        info.fireOnce = false;
                    } else {
                        Error(body, key, Fmt("Fire must be Once or Repeat, got '%s'", value.c_str()));
                    }
                } else if (SameNoCase(key, "CooldownSeconds")) {
                    bool ok = true, bounds = false;
                    info.cooldown = ParseIntValue(body, key, "CooldownSeconds", value, 0, 2147483647, ok, bounds);
                } else if (SameNoCase(key, "Start")) {
                    if (SameNoCase(value, "Armed")) {
                        info.startDisabled = false;
                    } else if (SameNoCase(value, "Disabled")) {
                        info.startDisabled = true;
                    } else {
                        Error(body, key, Fmt("Start must be Armed or Disabled, got '%s'", value.c_str()));
                    }
                } else if (SameNoCase(key, "Priority")) {
                    bool ok = true, bounds = false;
                    info.priority = ParseIntValue(body, key, "Priority", value, -2147483647 - 1, 2147483647, ok, bounds);
                }
                continue;
            }
            bool isCond = keyLow.size() > 10 && keyLow.substr(0, 10) == "condition.";
            bool isAct = keyLow.size() > 7 && keyLow.substr(0, 7) == "action.";
            if (!isCond && !isAct) {
                Error(body, key, Fmt("unknown key '%s' in rule '%s'", key.c_str(), named.name.c_str()));
                continue;
            }
            String rest = key.substr(isCond ? 10 : 7);
            size_t dot = rest.find('.');
            if (dot == String::npos) {
                Error(body, key,
                      Fmt("invalid key '%s' (expected %s.N.Field)", key.c_str(), isCond ? "Condition" : "Action"));
                continue;
            }
            int number;
            if (!ParseNumber(rest.substr(0, dot), number) || number < 1) {
                Error(body, key,
                      Fmt("invalid %s number in '%s' (must be a positive integer)", isCond ? "condition" : "action",
                          key.c_str()));
                continue;
            }
            String fieldName = rest.substr(dot + 1);
            if (fieldName.empty() || fieldName.find('.') != String::npos) {
                Error(body, key,
                      Fmt("invalid key '%s' (expected %s.N.Field)", key.c_str(), isCond ? "Condition" : "Action"));
                continue;
            }
            RuleFieldSet& group = (isCond ? condGroups : actGroups)[number];
            String fieldLow = Lower(fieldName);
            if (group.fields.find(fieldLow) != group.fields.end()) {
                Error(body, key, Fmt("duplicate key '%s' for %s %d", fieldName.c_str(), isCond ? "condition" : "action",
                                     number));
                continue;
            }
            group.fields[fieldLow] = std::make_pair(fieldName, value);
        }

        BuildRuleOps(info, condGroups, true);
        BuildRuleOps(info, actGroups, false);
        info.parsed = true;

        /*  Facts other rules need: objectives written and rules enabled. */
        for (size_t a = 0; a < info.actions.size(); ++a) {
            ParsedOp const& op = info.actions[a];
            if (op.def == NULL) {
                continue;
            }
            if (strcmp(op.def->name, "SetObjective") == 0) {
                std::map<String, String>::const_iterator obj = op.values.find("Objective");
                std::map<String, String>::const_iterator state = op.values.find("State");
                if (obj != op.values.end() && state != op.values.end()
                    && objectiveNames.find(Lower(obj->second)) != objectiveNames.end()) {
                    String objLow = Lower(obj->second);
                    objectivesWritten.insert(objLow);
                    objectivesWrittenStates[objLow].insert(Lower(state->second));
                }
            } else if (strcmp(op.def->name, "EnableRule") == 0) {
                std::map<String, String>::const_iterator rule = op.values.find("Rule");
                if (rule != op.values.end()) {
                    enableSources[Lower(rule->second)].push_back(body);
                }
            }
        }
        rules.push_back(info);
    }
}

/*******************************************************************************
 * Static condition evaluation: 0 unknown, 1 always false, 2 always true.
 * Only level conditions with declarations known at compile time qualify.
 */
int Validator::ConstCondition(ParsedOp const& op) const
{
    if (op.def == NULL || op.def->edge) {
        return 0;
    }
    int result = 0;
    String const& name = op.def->name;
    int enumState = FindEnumIndex("objectiveState");
    if (name == "VariableCompare") {
        std::map<String, String>::const_iterator variable = op.values.find("Variable");
        std::map<String, String>::const_iterator operation = op.values.find("Op");
        std::map<String, String>::const_iterator target = op.values.find("Value");
        if (variable != op.values.end() && operation != op.values.end() && target != op.values.end()) {
            std::map<String, VarInfo>::const_iterator var = varInfo.find(Lower(variable->second));
            int value;
            if (var != varInfo.end() && ParseInt32(target->second, value)) {
                String o = Lower(operation->second);
                int lo = var->second.minValue;
                int hi = var->second.maxValue;
                bool outside = value < lo || value > hi;
                if (o == "eq") {
                    if (outside) {
                        result = 1;
                    } else if (lo == hi && lo == value) {
                        result = 2;
                    }
                } else if (o == "ne") {
                    if (lo == hi && lo == value) {
                        result = 1;
                    } else if (outside) {
                        result = 2;
                    }
                } else if (o == "lt") {
                    if (lo >= value) {
                        result = 1;
                    } else if (hi < value) {
                        result = 2;
                    }
                } else if (o == "le") {
                    if (lo > value) {
                        result = 1;
                    } else if (hi <= value) {
                        result = 2;
                    }
                } else if (o == "gt") {
                    if (hi <= value) {
                        result = 1;
                    } else if (lo > value) {
                        result = 2;
                    }
                } else if (o == "ge") {
                    if (hi < value) {
                        result = 1;
                    } else if (lo >= value) {
                        result = 2;
                    }
                }
            }
        }
    } else if (name == "ObjectiveState") {
        std::map<String, String>::const_iterator objective = op.values.find("Objective");
        std::map<String, String>::const_iterator state = op.values.find("State");
        if (objective != op.values.end() && state != op.values.end()) {
            String objLow = Lower(objective->second);
            std::map<String, ObjInfo>::const_iterator obj = objInfo.find(objLow);
            int stateIndex = FindEnumValue(enumState, state->second);
            if (obj != objInfo.end() && obj->second.valid && stateIndex >= 0
                && objectivesWritten.find(objLow) == objectivesWritten.end()) {
                String wanted = Enums[enumState].values[stateIndex]; /*  canonical case */
                String wantedLow = Lower(wanted);
                if (obj->second.initial == "hidden") {
                    result = wantedLow == "hidden" ? 2 : 1;
                } else if (obj->second.initial == "active") {
                    if (wantedLow == "active") {
                        result = 2;
                    } else if (wantedLow == "hidden") {
                        result = 1;
                    }
                }
            }
        }
    } else if (name == "RegionOccupied") {
        std::map<String, String>::const_iterator region = op.values.find("Region");
        std::map<String, String>::const_iterator minValue = op.values.find("Min");
        std::map<String, String>::const_iterator maxValue = op.values.find("Max");
        std::map<String, RegionInfo>::const_iterator info = regionInfo.find(region == op.values.end() ? String() : Lower(region->second));
        if (info != regionInfo.end()) {
            int cells = (int)info->second.cells.size();
            int minV = 1;
            int maxV = 0;
            bool hasMin = false, hasMax = false, minOk = true, maxOk = true;
            if (minValue != op.values.end()) {
                hasMin = true;
                minOk = ParseInt32(minValue->second, minV);
            }
            if (maxValue != op.values.end()) {
                hasMax = true;
                maxOk = ParseInt32(maxValue->second, maxV);
            }
            if (minOk && maxOk) {
                if (hasMin && minV > cells) {
                    result = 1;
                } else if (hasMin && minV == 0 && !hasMax) {
                    result = 2;
                }
            }
        }
    } else if (name == "CreditsAtLeast") {
        std::map<String, String>::const_iterator amount = op.values.find("Amount");
        int value;
        if (amount != op.values.end() && ParseInt32(amount->second, value) && value == 0) {
            result = 2;
        }
    } else if (name == "ObjectCount" || name == "TeamCount") {
        std::map<String, String>::const_iterator minValue = op.values.find("Min");
        std::map<String, String>::const_iterator maxValue = op.values.find("Max");
        int minV;
        if (minValue != op.values.end() && maxValue == op.values.end() && ParseInt32(minValue->second, minV)
            && minV == 0) {
            result = 2;
        }
    }
    if (result != 0 && op.negated) {
        result = result == 1 ? 2 : 1;
    }
    return result;
}

void Validator::AnalyzeRules(void)
{
    int houseEnum = FindEnumIndex("houseFilter");
    int stateEnum = FindEnumIndex("objectiveState");

    struct ResultUse {
        bool haveGroup;
        String groupFilter;
        bool haveConcrete;
        String concreteHouse;
        ResultUse()
            : haveGroup(false)
            , haveConcrete(false)
        {
        }
    };
    std::map<String, ResultUse> resultUse;

    for (size_t r = 0; r < rules.size(); ++r) {
        RuleInfo const& info = rules[r];
        String const& body = info.named.section;
        if (Find(body) == NULL) {
            continue;
        }

        /*  Warning: no For while the rule uses more than one house group. */
        std::set<String> groups;
        for (int pass = 0; pass < 2; ++pass) {
            std::vector<ParsedOp> const& ops = pass == 0 ? info.conditions : info.actions;
            for (size_t i = 0; i < ops.size(); ++i) {
                if (ops[i].def == NULL) {
                    continue;
                }
                for (int f = 0; f < ops[i].def->fieldCount; ++f) {
                    FieldDef const& field = ops[i].def->fields[f];
                    if (field.type != FIELD_ENUM || field.enumIndex != houseEnum) {
                        continue;
                    }
                    std::map<String, String>::const_iterator value = ops[i].values.find(field.name);
                    if (value == ops[i].values.end()) {
                        continue;
                    }
                    int index = FindEnumValue(houseEnum, value->second);
                    if (index >= 0) {
                        groups.insert(Enums[houseEnum].values[index]);
                    }
                }
            }
        }
        if (!info.forPresent && groups.size() > 1) {
            std::vector<String> names(groups.begin(), groups.end());
            Warning(body, "For", Fmt("missing For: rule uses house groups %s", JoinComma(names).c_str()));
        }

        /*  Trigger analysis: constant conditions and edges. */
        bool hasEdge = false;
        bool anyUnknown = false, anyFalse = false, anyTrue = false;
        for (size_t i = 0; i < info.conditions.size(); ++i) {
            ParsedOp const& op = info.conditions[i];
            if (op.def == NULL) {
                anyUnknown = true;
                continue;
            }
            if (op.def->edge) {
                hasEdge = true;
                anyUnknown = true;
                continue;
            }
            int v = ConstCondition(op);
            if (v == 0) {
                anyUnknown = true;
            } else if (v == 1) {
                anyFalse = true;
            } else {
                anyTrue = true;
            }
        }
        int combined;
        if (info.whenAll) {
            combined = anyFalse ? 1 : (anyUnknown ? 0 : 2);
        } else {
            combined = anyTrue ? 2 : (anyUnknown ? 0 : 1);
        }

        if (!hasEdge && combined == 1) {
            if (info.fireOnce) {
                Error(body, String(),
                      Fmt("rule '%s' has no possible trigger: no edge condition and all conditions are impossible",
                          info.named.name.c_str()));
            } else {
                Warning(body, String(),
                        Fmt("rule '%s' is unreachable: no edge condition and all conditions are impossible",
                            info.named.name.c_str()));
            }
        } else if (!info.fireOnce && info.cooldown == 0 && !hasEdge) {
            Warning(body, "CooldownSeconds",
                    Fmt("repeat rule '%s' has only level conditions and CooldownSeconds=0; it can execute every tick",
                        info.named.name.c_str()));
        }

        /*  Disabled start: who can enable this rule? */
        if (info.startDisabled) {
            std::map<String, std::vector<String> >::const_iterator it = enableSources.find(Lower(info.named.name));
            if (it == enableSources.end() || it->second.empty()) {
                Warning(body, "Start",
                        Fmt("rule '%s' is unreachable: it starts Disabled and no action enables it",
                            info.named.name.c_str()));
            } else {
                bool other = false;
                for (size_t s = 0; s < it->second.size(); ++s) {
                    if (!SameNoCase(it->second[s], body)) {
                        other = true;
                    }
                }
                if (!other) {
                    Warning(body, "Start",
                            Fmt("rule '%s' can only be enabled by itself", info.named.name.c_str()));
                }
            }
        }

        /*  Redundant conditions: duplicates and always-true level tests. */
        std::map<String, int> signatures;
        for (size_t i = 0; i < info.conditions.size(); ++i) {
            ParsedOp const& op = info.conditions[i];
            if (op.def == NULL) {
                continue;
            }
            String signature = Lower(op.def->name) + "|" + (op.negated ? "not|" : "");
            for (std::map<String, String>::const_iterator kv = op.values.begin(); kv != op.values.end(); ++kv) {
                signature += Lower(kv->first) + "=" + Lower(kv->second) + ";";
            }
            std::map<String, int>::const_iterator seen = signatures.find(signature);
            if (seen != signatures.end()) {
                Warning(body, Fmt("Condition.%d.Type", op.number),
                        Fmt("redundant condition: duplicates Condition.%d", seen->second));
            } else {
                signatures[signature] = op.number;
            }
            if (!op.def->edge && ConstCondition(op) == 2) {
                Warning(body, Fmt("Condition.%d.Type", op.number),
                        Fmt("redundant condition: %s is always true with these arguments", op.def->name));
            }
        }

        /*  Actions. */
        std::map<String, std::pair<String, String> > objectiveStates; /*  objective -> (canonical state, loc) */
        for (size_t i = 0; i < info.actions.size(); ++i) {
            ParsedOp const& op = info.actions[i];
            if (op.def == NULL) {
                continue;
            }
            if (strcmp(op.def->name, "SetObjective") == 0) {
                std::map<String, String>::const_iterator objective = op.values.find("Objective");
                std::map<String, String>::const_iterator state = op.values.find("State");
                if (objective == op.values.end() || state == op.values.end()) {
                    continue;
                }
                int stateIndex = FindEnumValue(stateEnum, state->second);
                if (stateIndex < 0) {
                    continue;
                }
                String stateName = Enums[stateEnum].values[stateIndex];
                String objLow = Lower(objective->second);
                std::map<String, std::pair<String, String> >::const_iterator seen = objectiveStates.find(objLow);
                bool newTerminal = stateIndex >= 2; /*  Complete or Failed */
                if (seen == objectiveStates.end()) {
                    objectiveStates[objLow] = std::make_pair(stateName, Fmt("Action.%d", op.number));
                } else {
                    String const& oldState = seen->second.first;
                    int oldIndex = FindEnumValue(stateEnum, oldState);
                    bool oldTerminal = oldIndex >= 2;
                    if (!SameNoCase(oldState, stateName) && (oldTerminal || newTerminal)) {
                        std::map<String, Named>::const_iterator named = objectiveNames.find(objLow);
                        String display = named == objectiveNames.end() ? objective->second : named->second.name;
                        Error(body, Fmt("Action.%d.State", op.number),
                              Fmt("terminal objective transition: objective '%s' is set to %s by %s and cannot change to "
                                  "%s",
                                  display.c_str(), oldState.c_str(), seen->second.second.c_str(), stateName.c_str()));
                    }
                }
            } else if (strcmp(op.def->name, "Win") == 0 || strcmp(op.def->name, "Lose") == 0) {
                std::map<String, String>::const_iterator house = op.values.find("House");
                if (house == op.values.end()) {
                    continue;
                }
                ResultUse& use = resultUse[Lower(op.def->name)];
                int filter = FindEnumValue(houseEnum, house->second);
                if (filter >= 0) {
                    String filterName = Enums[houseEnum].values[filter];
                    if (use.haveConcrete) {
                        Warning(body, Fmt("Action.%d.House", op.number),
                                Fmt("%s mixes group House=%s with concrete house '%s' for the same side", op.def->name,
                                    filterName.c_str(), use.concreteHouse.c_str()));
                    }
                    use.haveGroup = true;
                    use.groupFilter = filterName;
                } else {
                    if (use.haveGroup) {
                        Warning(body, Fmt("Action.%d.House", op.number),
                                Fmt("%s mixes group House=%s with concrete house '%s' for the same side", op.def->name,
                                    use.groupFilter.c_str(), house->second.c_str()));
                    }
                    use.haveConcrete = true;
                    use.concreteHouse = house->second;
                }
            }
        }
    }
}

int Validator::Run(void)
{
    PassHeader();
    if (!enabled) {
        return 0;
    }
    Ensure_Tables();
    LoadMapContext();

    /*  Declarations in section 2.8 order. */
    DeclareIndexed("region", "MS2.Region", "MS2.Regions", "Region", "regions", regionNames, regionOrder);
    DeclareKeyed("tag", "MS2.Tags", "tags", tagNames, tagOrder);
    DeclareKeyed("variable", "MS2.Variables", "variables", variableNames, variableOrder);
    DeclareKeyed("timer", "MS2.Timers", "timers", timerNames, timerOrder);
    DeclareKeyed("message", "MS2.Messages", "messages", messageNames, messageOrder);
    DeclareIndexed("objective", "MS2.Objective", "MS2.Objectives", "Objective", "objectives", objectiveNames,
                   objectiveOrder);
    DeclareIndexed("order set", "MS2.OrderSet", "MS2.OrderSets", "OrderSet", "orderSets", orderSetNames,
                   orderSetOrder);
    DeclareIndexed("team", "MS2.Team", "MS2.Teams", "Team", "teamTypes", teamNames, teamOrder);
    DeclareIndexed("rule", "MS2.Rule", "MS2.Rules", "Rule", "rules", ruleNames, ruleOrder);

    CheckOrphanBodies("region", "MS2.Region", "MS2.Regions", regionNames);
    CheckOrphanBodies("objective", "MS2.Objective", "MS2.Objectives", objectiveNames);
    CheckOrphanBodies("order set", "MS2.OrderSet", "MS2.OrderSets", orderSetNames);
    CheckOrphanBodies("team", "MS2.Team", "MS2.Teams", teamNames);
    CheckOrphanBodies("rule", "MS2.Rule", "MS2.Rules", ruleNames);

    /*  Resolution passes. */
    PassRegions();
    PassTags();
    PassVariables();
    PassTimers();
    PassMessages();
    PassObjectives();
    PassOrderSets();
    PassTeams();
    PassRules();
    AnalyzeRules();
    return errorCount > 0 ? 1 : 0;
}

void Validator::BuildCompiled(MS2CompiledMap& out) const
{
    out = MS2CompiledMap();
    out.enabled = true;

    for (size_t i = 0; i < regionOrder.size(); ++i) {
        String low = Lower(regionOrder[i].name);
        std::map<String, RegionInfo>::const_iterator it = regionInfo.find(low);
        if (it == regionInfo.end()) {
            continue;
        }
        MS2CompiledRegion region;
        region.name = regionOrder[i].name;
        region.cells = it->second.cells;
        out.regions.push_back(region);
    }
    for (size_t i = 0; i < tagOrder.size(); ++i) {
        String low = Lower(tagOrder[i].name);
        std::map<String, TagInfo>::const_iterator it = tagInfo.find(low);
        if (it == tagInfo.end()) {
            continue;
        }
        MS2CompiledTag tag;
        tag.name = tagOrder[i].name;
        tag.cell = it->second.cell;
        out.tags.push_back(tag);
    }
    for (size_t i = 0; i < variableOrder.size(); ++i) {
        String low = Lower(variableOrder[i].name);
        std::map<String, VarInfo>::const_iterator it = varInfo.find(low);
        if (it == varInfo.end()) {
            continue;
        }
        MS2CompiledVariable var;
        var.name = variableOrder[i].name;
        var.houseScope = it->second.houseScope;
        var.initial = it->second.initial;
        var.minValue = it->second.minValue;
        var.maxValue = it->second.maxValue;
        out.variables.push_back(var);
    }
    for (size_t i = 0; i < timerOrder.size(); ++i) {
        String low = Lower(timerOrder[i].name);
        std::map<String, TimerInfo>::const_iterator it = timerInfo.find(low);
        if (it == timerInfo.end()) {
            continue;
        }
        MS2CompiledTimer timer;
        timer.name = timerOrder[i].name;
        timer.seconds = it->second.seconds;
        timer.startScenario = it->second.startScenario;
        out.timers.push_back(timer);
    }
    for (size_t i = 0; i < messageOrder.size(); ++i) {
        String low = Lower(messageOrder[i].name);
        MS2CompiledMessage message;
        message.name = messageOrder[i].name;
        std::map<String, String>::const_iterator it = messageTexts.find(low);
        if (it != messageTexts.end()) {
            message.text = it->second;
        }
        out.messages.push_back(message);
    }
    for (size_t i = 0; i < objectiveOrder.size(); ++i) {
        String low = Lower(objectiveOrder[i].name);
        std::map<String, ObjInfo>::const_iterator it = objInfo.find(low);
        if (it == objInfo.end()) {
            continue;
        }
        MS2CompiledObjective objective;
        objective.name = objectiveOrder[i].name;
        objective.initial = it->second.initial;
        out.objectives.push_back(objective);
    }
    for (size_t i = 0; i < orderSetOrder.size(); ++i) {
        String low = Lower(orderSetOrder[i].name);
        std::map<String, OrderSetInfo>::const_iterator it = orderSetInfo.find(low);
        if (it == orderSetInfo.end()) {
            continue;
        }
        MS2CompiledOrderSet set;
        set.name = orderSetOrder[i].name;
        set.loop = it->second.loop;
        for (std::map<int, std::vector<ParsedOp> >::const_iterator s = it->second.stepOps.begin();
             s != it->second.stepOps.end(); ++s) {
            MS2CompiledOrderStep step;
            step.number = s->first;
            for (size_t o = 0; o < s->second.size(); ++o) {
                ParsedOp const& src = s->second[o];
                MS2CompiledOrder order;
                order.def = src.def;
                order.step = s->first;
                order.sub = (int)o + 1;
                order.values = src.values;
                step.orders.push_back(order);
            }
            set.steps.push_back(step);
        }
        out.orderSets.push_back(set);
    }
    for (size_t i = 0; i < teamOrder.size(); ++i) {
        String low = Lower(teamOrder[i].name);
        std::map<String, TeamInfo>::const_iterator it = teamInfo.find(low);
        if (it == teamInfo.end()) {
            continue;
        }
        MS2CompiledTeam team;
        team.name = teamOrder[i].name;
        team.owner = it->second.owner;
        team.originWaypoint = it->second.originWaypoint;
        for (size_t m = 0; m < it->second.members.size(); ++m) {
            MS2CompiledTeamMember member;
            member.type = it->second.members[m].type;
            member.count = it->second.members[m].count;
            team.members.push_back(member);
        }
        team.maxCount = it->second.maxCount;
        team.priority = it->second.priority;
        team.flags = it->second.flags;
        team.orders = it->second.orders;
        out.teams.push_back(team);
    }
    for (size_t i = 0; i < rules.size(); ++i) {
        RuleInfo const& src = rules[i];
        MS2CompiledRule rule;
        rule.name = src.named.name;
        rule.forPresent = src.forPresent;
        rule.forHouse = src.forHouse;
        rule.whenAll = src.whenAll;
        rule.fireOnce = src.fireOnce;
        rule.cooldownSeconds = src.cooldown;
        rule.startDisabled = src.startDisabled;
        rule.priority = src.priority;
        rule.declarationIndex = (int)i;
        for (size_t c = 0; c < src.conditions.size(); ++c) {
            MS2CompiledOp op;
            op.def = src.conditions[c].def;
            op.edge = src.conditions[c].def != NULL ? src.conditions[c].def->edge : false;
            op.negated = src.conditions[c].negated;
            op.number = src.conditions[c].number;
            op.values = src.conditions[c].values;
            rule.conditions.push_back(op);
        }
        for (size_t a = 0; a < src.actions.size(); ++a) {
            MS2CompiledOp op;
            op.def = src.actions[a].def;
            op.edge = false;
            op.negated = false;
            op.number = src.actions[a].number;
            op.values = src.actions[a].values;
            rule.actions.push_back(op);
        }
        out.rules.push_back(rule);
    }
}

} // namespace


/***********************************************************************************************
 * Map digest and map path helpers (gate R3).                                                  *
 *                                                                                             *
 * The digest is the SHA-1 of the whole map INI file as stored on disk, including every        *
 * legacy section and every [MS2] section. It is independent of parse order and of the        *
 * engine's INI database, so any peer with a different script (or any other INI change)        *
 * computes a different digest before the match starts.                                        *
 *=============================================================================================*/
void MS2_Digest_Hex(unsigned char const digest[20], char out[41])
{
    static char const hex[] = "0123456789abcdef";
    for (int i = 0; i < 20; ++i) {
        out[i * 2] = hex[(digest[i] >> 4) & 0xF];
        out[i * 2 + 1] = hex[digest[i] & 0xF];
    }
    out[40] = '\0';
}

bool MS2_Resolve_Map_Path(char const* name, char* out, int outSize)
{
    if (name == NULL || name[0] == '\0' || out == NULL || outSize <= 0) {
        return false;
    }
    FILE* file = fopen(name, "rb");
    if (file != NULL) {
        fclose(file);
        strncpy(out, name, (size_t)outSize - 1);
        out[outSize - 1] = '\0';
        return true;
    }
    for (int index = 0;; ++index) {
        char const* search = CDFileClass::Get_Search_Path(index);
        if (search == NULL) {
            break;
        }
        if (search[0] == '\0') {
            continue;
        }
        char candidate[1024];
        size_t length = strlen(search);
        char const* separator = (search[length - 1] == '/' || search[length - 1] == '\\') ? "" : "/";
        snprintf(candidate, sizeof(candidate), "%s%s%s", search, separator, name);
        file = fopen(candidate, "rb");
        if (file != NULL) {
            fclose(file);
            strncpy(out, candidate, (size_t)outSize - 1);
            out[outSize - 1] = '\0';
            return true;
        }
    }
    return false;
}

int MS2_Compute_Map_Digest(char const* path, unsigned char digest[20])
{
    if (path == NULL || path[0] == '\0') {
        return 1;
    }
    char resolved[1024];
    char const* use = path;
    FILE* file = fopen(path, "rb");
    if (file == NULL) {
        if (!MS2_Resolve_Map_Path(path, resolved, sizeof(resolved))) {
            return 1;
        }
        use = resolved;
        file = fopen(use, "rb");
    }
    if (file == NULL) {
        return 1;
    }
    SHAEngine sha;
    unsigned char buffer[4096];
    size_t got;
    while ((got = fread(buffer, 1, sizeof(buffer), file)) > 0) {
        sha.Hash(buffer, (int32_t)got);
    }
    fclose(file);
    sha.Result(digest);
    return 0;
}

int MS2_Compile_Map_File(char const* path, MS2CompiledMap& out, bool printDiagnostics)
{
    out = MS2CompiledMap();
    if (path == NULL || path[0] == '\0') {
        return 1;
    }
    RawIni ini;
    String loadError;
    if (!ini.Load(path, loadError)) {
        if (printDiagnostics) {
            printf("%s: error: %s\n", path, loadError.c_str());
        }
        return 1;
    }
    Validator validator(path, ini);
    int result = validator.Run();
    if (!validator.Enabled()) {
        return 0;
    }
    if (printDiagnostics) {
        validator.PrintDiagnostics(stdout);
    }
    if (result != 0) {
        return 1;
    }
    validator.BuildCompiled(out);
    return 0;
}

/***********************************************************************************************
 * MS2_Validate_Map_File -- Statically validate the [MS2] sections of one map file.            *
 *                                                                                             *
 * INPUT:   path  -- Path of the map INI file to read.                                         *
 *                                                                                             *
 * OUTPUT:  Returns 0 when the map is clean or has warnings only, 1 when it has errors or      *
 *          cannot be read. Diagnostics and a summary line are printed to stdout.              *
 *                                                                                             *
 * WARNINGS:   Does not initialise the game, load assets or touch simulation state.            *
 *=============================================================================================*/
int MS2_Validate_Map_File(char const* path)
{
    if (path == NULL || path[0] == '\0') {
        printf("error: --validate-map needs a map file path\n");
        return 1;
    }
    RawIni ini;
    String loadError;
    if (!ini.Load(path, loadError)) {
        printf("%s: error: %s\n", path, loadError.c_str());
        return 1;
    }
    Validator validator(path, ini);
    int result = validator.Run();
    if (!validator.Enabled()) {
        printf("%s: legacy map (no [MS2] section): nothing to validate\n", path);
        return 0;
    }
    validator.PrintDiagnostics(stdout);
    printf("%s: MS2 validation %s: %d error(s), %d warning(s)\n", path, result ? "failed" : "passed",
           validator.ErrorCount(), validator.WarningCount());
    return result;
}
