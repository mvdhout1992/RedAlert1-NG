/*******************************************************************************
 *                                                                             *
 *  MS2_RUNTIME.CPP - Mission Script 2 core runtime (gate R1).                 *
 *                                                                             *
 *  Owns the mutable MS2 state: regions, tags, variables, timers, objectives,  *
 *  messages, rule arming/cooldowns and the single tick phase. Notification    *
 *  hooks only append immutable records; all rule evaluation happens in        *
 *  MS2_Tick, called once from LogicClass::AI.                                 *
 *                                                                             *
 ******************************************************************************/

#include "function.h"
#include "ms2.h"
#include "ms2_runtime.h"
#include "sha.h"

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace
{

using namespace MS2Catalogue;

typedef std::string String;

/*******************************************************************************
 * Small helpers.
 */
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
    return a.size() == b.size() && Lower(a) == Lower(b);
}

int ParseInt(String const& text)
{
    return atoi(text.c_str());
}

bool HasField(MS2CompiledOp const& op, char const* name)
{
    return op.values.find(name) != op.values.end();
}

String Field(MS2CompiledOp const& op, char const* name)
{
    std::map<String, String>::const_iterator it = op.values.find(name);
    return it == op.values.end() ? String() : it->second;
}

int ClampInt(long long value, int lo, int hi)
{
    if (value < (long long)lo) {
        return lo;
    }
    if (value > (long long)hi) {
        return hi;
    }
    return (int)value;
}

int TicksFromSeconds(int seconds)
{
    long long ticks = (long long)seconds * TICKS_PER_SECOND;
    if (ticks < 0) {
        return 0;
    }
    if (ticks > 2147483647LL) {
        return 2147483647;
    }
    return (int)ticks;
}

/*******************************************************************************
 * Runtime state.
 */
struct RuntimeRegion {
    String name;
    std::vector<int> cells;

    bool Contains(int cell) const
    {
        return std::binary_search(cells.begin(), cells.end(), cell);
    }
};

struct RuntimeTag {
    String name;
    int cell;
    TARGET target;
    bool bound;
    bool dead;

    RuntimeTag()
        : cell(-1)
        , target(TARGET_NONE)
        , bound(false)
        , dead(false)
    {
    }
};

struct RuntimeVariable {
    String name;
    bool houseScope;
    int minValue;
    int maxValue;
    int globalValue;
    std::vector<int> houseValue;

    RuntimeVariable()
        : houseScope(false)
        , minValue(-2147483647 - 1)
        , maxValue(2147483647)
        , globalValue(0)
    {
    }
};

struct RuntimeTimer {
    String name;
    int remaining;
    bool active;
    bool startScenario;
    bool expiredThisTick;
    bool expiredPending;

    RuntimeTimer()
        : remaining(0)
        , active(false)
        , startScenario(false)
        , expiredThisTick(false)
        , expiredPending(false)
    {
    }
};

struct RuntimeObjective {
    String name;
    int state; /*  0 Hidden, 1 Active, 2 Complete, 3 Failed */
};

struct RuntimeMessage {
    String name;
    String text;
};

struct RuntimeRule {
    String name;
    bool forPresent;
    String forHouse;
    bool whenAll;
    bool fireOnce;
    int cooldownSeconds;
    bool startDisabled;
    int priority;
    int declarationIndex;
    bool enabled;
    bool armed;
    int cooldownRemaining;
    bool firedEver;
    std::vector<unsigned char> initialLatch; /*  per condition */
    std::vector<MS2CompiledOp> conditions;
    std::vector<MS2CompiledOp> actions;

    RuntimeRule()
        : forPresent(false)
        , whenAll(true)
        , fireOnce(true)
        , cooldownSeconds(0)
        , startDisabled(false)
        , priority(0)
        , declarationIndex(0)
        , enabled(true)
        , armed(true)
        , cooldownRemaining(0)
        , firedEver(false)
    {
    }
};

struct Notification {
    enum Kind { DESTROYED, CAPTURED, MOVED };
    Kind kind;
    TARGET target;
    int house; /*  credited house for DESTROYED, new owner for CAPTURED */
    int cell;  /*  new cell for MOVED */

    Notification()
        : kind(DESTROYED)
        , target(TARGET_NONE)
        , house(HOUSE_NONE)
        , cell(-1)
    {
    }
};

struct MoveEvent {
    TARGET target;
    int oldCell;
    int newCell;
};

struct PresentationItem {
    enum Kind { MSG, SOUND, SPEECH, MUSIC, REVEAL_REGION, REVEAL_MAP };
    Kind kind;
    String detail; /*  message name, sound/speech/theme name or region name */
    std::vector<int> houses;
    std::vector<int> cells;
    PresentationItem()
        : kind(MSG)
    {
    }
};

struct WorldCommand {
    enum Kind { CREATE_TEAM, REINFORCE_TEAM, DESTROY_TEAM, DESTROY_OBJECT, GIVE_CREDITS, WIN, LOSE };
    Kind kind;
    int teamIndex;
    int tagIndex;
    String target; /*  trace label: team/tag name or house list */
    String mode;
    std::vector<int> houses;
    int amount;
    WorldCommand()
        : kind(CREATE_TEAM)
        , teamIndex(-1)
        , tagIndex(-1)
        , amount(0)
    {
    }
};

struct RuntimeTeamInstance {
    int typeIndex;
    std::vector<TARGET> members;
    bool active;
    bool started;
    bool finished;
    int stepIndex; /*  0-based index into the order set steps, -1 when the set ended */
    int subIndex;  /*  0-based index into the current step orders */
    bool begun;    /*  begin action of the current order issued */
    int waitRemaining;
    int stepTicks;
    int leg; /*  Patrol leg toggle */
    int serial;
    int argCell;
    int argRegion;
    int argCell2;
    int argRegion2;
    TARGET argTarget;
    RuntimeTeamInstance()
        : typeIndex(-1)
        , active(true)
        , started(false)
        , finished(false)
        , stepIndex(-1)
        , subIndex(0)
        , begun(false)
        , waitRemaining(0)
        , stepTicks(0)
        , leg(0)
        , serial(0)
        , argCell(-1)
        , argRegion(-1)
        , argCell2(-1)
        , argRegion2(-1)
        , argTarget(TARGET_NONE)
    {
    }
};

struct RuntimeState {
    bool active;
    MS2CompiledMap map;
    int tick;
    std::vector<RuntimeRegion> regions;
    std::vector<RuntimeTag> tags;
    std::vector<RuntimeVariable> variables;
    std::vector<RuntimeTimer> timers;
    std::vector<RuntimeObjective> objectives;
    std::vector<RuntimeMessage> messages;
    std::vector<RuntimeRule> rules;
    std::map<String, int> regionIndex;
    std::map<String, int> tagIndex;
    std::map<String, int> variableIndex;
    std::map<String, int> timerIndex;
    std::map<String, int> objectiveIndex;
    std::map<String, int> messageIndex;
    std::map<String, int> ruleIndex;
    std::vector<int> evalOrder;
    std::vector<Notification> pending;
    std::vector<Notification> tickNotifications;
    std::vector<MoveEvent> tickMoves;
    std::map<TARGET, int> lastCell;
    std::vector<MS2CompiledTeam> teamTypes;
    std::vector<int> teamOrderSet; /*  team type index -> order set index or -1 */
    std::vector<RuntimeTeamInstance> teamInstances;
    std::map<String, int> teamTypeIndex;
    std::map<String, int> orderSetIndex;
    std::vector<WorldCommand> commandQueue;
    std::vector<PresentationItem> presentation;
    bool resultReported;
    int result; /*  0 none, 1 win, 2 lose; synchronized result state */
    std::vector<int> resultHouses;
    unsigned char mapDigest[20];
    unsigned long long actionHash;

    RuntimeState()
        : active(false)
        , tick(0)
        , resultReported(false)
        , result(0)
        , actionHash(14695981039346656037ULL)
    {
        memset(mapDigest, 0, sizeof(mapDigest));
    }
};

RuntimeState State;
FILE* TraceFile = NULL;
bool ChunkLoaded = false;

/*  FNV-1a 64-bit action hash; integer-only and incremental across save/load. */
static unsigned long long const kActionHashOffset = 14695981039346656037ULL;
static unsigned long long const kActionHashPrime = 1099511628211ULL;

void WriteTraceLine(char const* line)
{
    if (TraceFile == NULL) {
        return;
    }
    fputs(line, TraceFile);
    fputc('\n', TraceFile);
}

void Trace(char const* fmt, ...)
{
    if (TraceFile == NULL) {
        return;
    }
    char buffer[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);
    buffer[sizeof(buffer) - 1] = '\0';
    WriteTraceLine(buffer);
}

/*  Fold one canonical simulation line into the rolling action hash. */
void HashActionLine(char const* line)
{
    unsigned long long hash = State.actionHash;
    for (unsigned char const* p = (unsigned char const*)line; *p != 0; ++p) {
        hash ^= (unsigned long long)*p;
        hash *= kActionHashPrime;
    }
    hash ^= (unsigned long long)'\n';
    hash *= kActionHashPrime;
    State.actionHash = hash;
}

/*  Simulation trace line: written to the trace and folded into the action hash. */
void TraceSim(char const* fmt, ...)
{
    char buffer[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);
    buffer[sizeof(buffer) - 1] = '\0';
    HashActionLine(buffer);
    WriteTraceLine(buffer);
}

void CloseTrace(void)
{
    if (TraceFile != NULL) {
        fflush(TraceFile);
        fclose(TraceFile);
        TraceFile = NULL;
    }
}

/*******************************************************************************
 * House filters.
 */
bool HouseActive(int house)
{
    if (house < HOUSE_FIRST || house >= HOUSE_COUNT) {
        return false;
    }
    HouseClass* ptr = HouseClass::As_Pointer((HousesType)house);
    return ptr != NULL && ptr->IsActive;
}

void AddHouse(std::vector<int>& out, int house)
{
    if (!HouseActive(house)) {
        return;
    }
    if (std::find(out.begin(), out.end(), house) == out.end()) {
        out.push_back(house);
    }
}

std::vector<int> PlayersHouses(void)
{
    std::vector<int> out;
    for (int house = HOUSE_FIRST; house < HOUSE_COUNT; ++house) {
        HouseClass* ptr = HouseClass::As_Pointer((HousesType)house);
        if (ptr != NULL && ptr->IsActive && ptr->IsHuman) {
            out.push_back(house);
        }
    }
    return out;
}

std::vector<int> AllHouses(void)
{
    std::vector<int> out;
    for (int house = HOUSE_FIRST; house < HOUSE_COUNT; ++house) {
        AddHouse(out, house);
    }
    return out;
}

std::vector<int> ResolveFilter(RuntimeRule const& rule, String const& value, bool forContext);

std::vector<int> ForHouses(RuntimeRule const& rule)
{
    if (!rule.forPresent) {
        return std::vector<int>();
    }
    return ResolveFilter(rule, rule.forHouse, true);
}

std::vector<int> ResolveFilter(RuntimeRule const& rule, String const& value, bool forContext)
{
    String low = Lower(value);
    if (low == "players") {
        return PlayersHouses();
    }
    if (low == "any") {
        return AllHouses();
    }
    if (low == "allies" || low == "enemies") {
        std::vector<int> base;
        if (forContext) {
            base = PlayersHouses();
        } else {
            base = ForHouses(rule);
            if (base.empty()) {
                base = PlayersHouses();
            }
        }
        std::vector<int> out;
        bool wantAllies = (low == "allies");
        for (size_t b = 0; b < base.size(); ++b) {
            HouseClass* baseHouse = HouseClass::As_Pointer((HousesType)base[b]);
            if (baseHouse == NULL) {
                continue;
            }
            for (int house = HOUSE_FIRST; house < HOUSE_COUNT; ++house) {
                HouseClass* ptr = HouseClass::As_Pointer((HousesType)house);
                if (ptr == NULL || !ptr->IsActive) {
                    continue;
                }
                bool allied = (house == base[b]) || baseHouse->Is_Ally((HousesType)house);
                if (allied == wantAllies) {
                    AddHouse(out, house);
                }
            }
        }
        return out;
    }
    std::vector<int> out;
    HousesType house = HouseTypeClass::From_Name(value.c_str());
    if (house != HOUSE_NONE) {
        AddHouse(out, (int)house);
    }
    return out;
}

std::vector<int> ConditionHouses(RuntimeRule const& rule, MS2CompiledOp const& op, char const* field)
{
    if (HasField(op, field)) {
        return ResolveFilter(rule, Field(op, field), false);
    }
    return ForHouses(rule);
}

bool InHouses(std::vector<int> const& houses, int house)
{
    return std::find(houses.begin(), houses.end(), house) != houses.end();
}

/*******************************************************************************
 * Object helpers.
 */
bool IsLiveObject(ObjectClass const* obj)
{
    return obj != NULL && obj->IsActive && !obj->IsInLimbo;
}

bool IsCompletedBuilding(ObjectClass const* obj)
{
    if (obj->What_Am_I() != RTTI_BUILDING) {
        return true;
    }
    return ((BuildingClass const*)obj)->BState != BSTATE_CONSTRUCTION;
}

bool MatchesClass(ObjectClass const* obj, String const& classValue)
{
    if (classValue.empty() || SameNoCase(classValue, "Any")) {
        return true;
    }
    RTTIType rtti = obj->What_Am_I();
    if (SameNoCase(classValue, "Infantry")) {
        return rtti == RTTI_INFANTRY;
    }
    if (SameNoCase(classValue, "Unit")) {
        return rtti == RTTI_UNIT;
    }
    if (SameNoCase(classValue, "Aircraft")) {
        return rtti == RTTI_AIRCRAFT;
    }
    if (SameNoCase(classValue, "Building")) {
        return rtti == RTTI_BUILDING;
    }
    if (SameNoCase(classValue, "Vessel")) {
        return rtti == RTTI_VESSEL;
    }
    return false;
}

bool MatchesType(ObjectClass const* obj, String const& typeValue)
{
    if (typeValue.empty()) {
        return true;
    }
    return SameNoCase(String(obj->Class_Of().IniName), typeValue);
}

bool MatchesHouse(ObjectClass const* obj, std::vector<int> const& houses)
{
    if (!obj->Is_Techno()) {
        return false;
    }
    return InHouses(houses, (int)obj->Owner());
}

int ObjectCenterCell(ObjectClass const* obj)
{
    return Coord_Cell(obj->Center_Coord());
}

int ObjectAnchorCell(ObjectClass const* obj)
{
    return Coord_Cell(obj->Coord);
}

/*******************************************************************************
 * Condition evaluation.
 */
int TeamTypeIndexByName(String const& name);
int TeamLiveCount(int typeIndex);

int RegionIndexOf(MS2CompiledOp const& op)
{
    std::map<String, int>::const_iterator it = State.regionIndex.find(Lower(Field(op, "Region")));
    return it == State.regionIndex.end() ? -1 : it->second;
}

int TagIndexOf(MS2CompiledOp const& op)
{
    std::map<String, int>::const_iterator it = State.tagIndex.find(Lower(Field(op, "Tag")));
    return it == State.tagIndex.end() ? -1 : it->second;
}

int VariableIndexOf(MS2CompiledOp const& op)
{
    std::map<String, int>::const_iterator it = State.variableIndex.find(Lower(Field(op, "Variable")));
    return it == State.variableIndex.end() ? -1 : it->second;
}

int TimerIndexOf(MS2CompiledOp const& op)
{
    std::map<String, int>::const_iterator it = State.timerIndex.find(Lower(Field(op, "Timer")));
    return it == State.timerIndex.end() ? -1 : it->second;
}

int ObjectiveIndexOf(MS2CompiledOp const& op)
{
    std::map<String, int>::const_iterator it = State.objectiveIndex.find(Lower(Field(op, "Objective")));
    return it == State.objectiveIndex.end() ? -1 : it->second;
}

int MessageIndexOf(MS2CompiledOp const& op)
{
    std::map<String, int>::const_iterator it = State.messageIndex.find(Lower(Field(op, "Message")));
    return it == State.messageIndex.end() ? -1 : it->second;
}

int RuleIndexOf(MS2CompiledOp const& op)
{
    std::map<String, int>::const_iterator it = State.ruleIndex.find(Lower(Field(op, "Rule")));
    return it == State.ruleIndex.end() ? -1 : it->second;
}

int ObjectiveStateValue(String const& value)
{
    if (SameNoCase(value, "Hidden")) {
        return 0;
    }
    if (SameNoCase(value, "Active")) {
        return 1;
    }
    if (SameNoCase(value, "Complete")) {
        return 2;
    }
    if (SameNoCase(value, "Failed")) {
        return 3;
    }
    return 0;
}

bool CompareInt(int left, String const& op, int right)
{
    if (SameNoCase(op, "eq")) {
        return left == right;
    }
    if (SameNoCase(op, "ne")) {
        return left != right;
    }
    if (SameNoCase(op, "lt")) {
        return left < right;
    }
    if (SameNoCase(op, "le")) {
        return left <= right;
    }
    if (SameNoCase(op, "gt")) {
        return left > right;
    }
    if (SameNoCase(op, "ge")) {
        return left >= right;
    }
    return false;
}

bool EvaluateCondition(RuntimeRule& rule, MS2CompiledOp const& op, int condIndex, bool mutate)
{
    if (op.def == NULL) {
        return false;
    }
    String const type = op.def->name;

    if (type == "RegionEntered") {
        int regionIndex = RegionIndexOf(op);
        if (regionIndex < 0) {
            return false;
        }
        RuntimeRegion const& region = State.regions[regionIndex];
        std::vector<int> houses = ConditionHouses(rule, op, "House");
        String classValue = Field(op, "Class");
        bool entered = false;
        if (condIndex >= 0 && condIndex < (int)rule.initialLatch.size() && !rule.initialLatch[condIndex]) {
            /*  Initial presence on the first armed tick counts as entry exactly once. */
            for (int i = 0; i < Logic.Count(); ++i) {
                ObjectClass* obj = Logic[i];
                if (!IsLiveObject(obj) || !MatchesHouse(obj, houses) || !MatchesClass(obj, classValue)) {
                    continue;
                }
                if (region.Contains(ObjectCenterCell(obj))) {
                    entered = true;
                    break;
                }
            }
            if (mutate) {
                rule.initialLatch[condIndex] = 1;
            }
        }
        if (!entered) {
            for (size_t m = 0; m < State.tickMoves.size(); ++m) {
                MoveEvent const& move = State.tickMoves[m];
                ObjectClass* obj = As_Object(move.target, true);
                if (!IsLiveObject(obj) || !MatchesHouse(obj, houses) || !MatchesClass(obj, classValue)) {
                    continue;
                }
                if (!region.Contains(move.oldCell) && region.Contains(move.newCell)) {
                    entered = true;
                    break;
                }
            }
        }
        return entered;
    }

    if (type == "RegionOccupied" || type == "RegionClear") {
        int regionIndex = RegionIndexOf(op);
        if (regionIndex < 0) {
            return false;
        }
        RuntimeRegion const& region = State.regions[regionIndex];
        std::vector<int> houses = ConditionHouses(rule, op, "House");
        String classValue = Field(op, "Class");
        int count = 0;
        for (int i = 0; i < Logic.Count(); ++i) {
            ObjectClass* obj = Logic[i];
            if (!IsLiveObject(obj) || !MatchesHouse(obj, houses) || !MatchesClass(obj, classValue)) {
                continue;
            }
            if (region.Contains(ObjectCenterCell(obj))) {
                ++count;
            }
        }
        if (type == "RegionClear") {
            return count == 0;
        }
        int minValue = HasField(op, "Min") ? ParseInt(Field(op, "Min")) : 1;
        bool hasMax = HasField(op, "Max");
        int maxValue = hasMax ? ParseInt(Field(op, "Max")) : 0;
        return count >= minValue && (!hasMax || count <= maxValue);
    }

    if (type == "ObjectDestroyed") {
        int tagIndex = TagIndexOf(op);
        if (tagIndex < 0) {
            return false;
        }
        RuntimeTag const& tag = State.tags[tagIndex];
        if (!tag.bound) {
            return false;
        }
        bool hasBy = HasField(op, "By");
        std::vector<int> byHouses;
        if (hasBy) {
            byHouses = ResolveFilter(rule, Field(op, "By"), false);
        }
        for (size_t n = 0; n < State.tickNotifications.size(); ++n) {
            Notification const& note = State.tickNotifications[n];
            if (note.kind != Notification::DESTROYED || note.target != tag.target) {
                continue;
            }
            if (hasBy && !InHouses(byHouses, note.house)) {
                continue;
            }
            return true;
        }
        return false;
    }

    if (type == "ObjectCaptured") {
        int tagIndex = TagIndexOf(op);
        if (tagIndex < 0) {
            return false;
        }
        RuntimeTag const& tag = State.tags[tagIndex];
        if (!tag.bound) {
            return false;
        }
        bool hasBy = HasField(op, "By");
        std::vector<int> byHouses;
        if (hasBy) {
            byHouses = ResolveFilter(rule, Field(op, "By"), false);
        }
        for (size_t n = 0; n < State.tickNotifications.size(); ++n) {
            Notification const& note = State.tickNotifications[n];
            if (note.kind != Notification::CAPTURED || note.target != tag.target) {
                continue;
            }
            if (hasBy && !InHouses(byHouses, note.house)) {
                continue;
            }
            return true;
        }
        return false;
    }

    if (type == "ObjectOwnedBy") {
        int tagIndex = TagIndexOf(op);
        if (tagIndex < 0) {
            return false;
        }
        RuntimeTag& tag = State.tags[tagIndex];
        if (!tag.bound || tag.dead) {
            return false;
        }
        ObjectClass* obj = As_Object(tag.target, true);
        if (!IsLiveObject(obj)) {
            tag.dead = true;
            return false;
        }
        std::vector<int> houses = ConditionHouses(rule, op, "House");
        return obj->Is_Techno() && InHouses(houses, (int)obj->Owner());
    }

    if (type == "ObjectCount") {
        std::vector<int> houses = ConditionHouses(rule, op, "House");
        String classValue = Field(op, "Class");
        String typeValue = Field(op, "Type");
        int count = 0;
        for (int i = 0; i < Logic.Count(); ++i) {
            ObjectClass* obj = Logic[i];
            if (!IsLiveObject(obj) || !IsCompletedBuilding(obj) || !MatchesHouse(obj, houses)
                || !MatchesClass(obj, classValue) || !MatchesType(obj, typeValue)) {
                continue;
            }
            ++count;
        }
        bool hasMin = HasField(op, "Min");
        bool hasMax = HasField(op, "Max");
        int minValue = hasMin ? ParseInt(Field(op, "Min")) : (hasMax ? 0 : 1);
        int maxValue = hasMax ? ParseInt(Field(op, "Max")) : 0;
        return count >= minValue && (!hasMax || count <= maxValue);
    }

    if (type == "CreditsAtLeast") {
        std::vector<int> houses = ConditionHouses(rule, op, "House");
        int amount = ParseInt(Field(op, "Amount"));
        for (size_t h = 0; h < houses.size(); ++h) {
            HouseClass* ptr = HouseClass::As_Pointer((HousesType)houses[h]);
            if (ptr != NULL && ptr->Available_Money() >= amount) {
                return true;
            }
        }
        return false;
    }

    if (type == "VariableCompare") {
        int varIndex = VariableIndexOf(op);
        if (varIndex < 0) {
            return false;
        }
        RuntimeVariable const& var = State.variables[varIndex];
        String opName = Field(op, "Op");
        int value = ParseInt(Field(op, "Value"));
        if (!var.houseScope) {
            return CompareInt(var.globalValue, opName, value);
        }
        std::vector<int> houses = ConditionHouses(rule, op, "House");
        bool any = false;
        for (size_t h = 0; h < houses.size(); ++h) {
            int house = houses[h];
            if (house < 0 || house >= (int)var.houseValue.size()) {
                continue;
            }
            if (CompareInt(var.houseValue[house], opName, value)) {
                any = true;
                break;
            }
        }
        return any;
    }

    if (type == "TimerExpired") {
        int timerIndex = TimerIndexOf(op);
        if (timerIndex < 0) {
            return false;
        }
        return State.timers[timerIndex].expiredThisTick;
    }

    if (type == "ObjectiveState") {
        int objectiveIndex = ObjectiveIndexOf(op);
        if (objectiveIndex < 0) {
            return false;
        }
        int wanted = ObjectiveStateValue(Field(op, "State"));
        return State.objectives[objectiveIndex].state == wanted;
    }

    if (type == "TeamCount") {
        int teamIndex = TeamTypeIndexByName(Field(op, "Team"));
        if (teamIndex < 0) {
            return false;
        }
        int count = TeamLiveCount(teamIndex);
        bool hasMin = HasField(op, "Min");
        bool hasMax = HasField(op, "Max");
        int minValue = hasMin ? ParseInt(Field(op, "Min")) : 1;
        int maxValue = hasMax ? ParseInt(Field(op, "Max")) : 0;
        return count >= minValue && (!hasMax || count <= maxValue);
    }

    if (type == "AllDestroyed") {
        std::vector<int> houses = ConditionHouses(rule, op, "House");
        String category = Field(op, "Category");
        int count = 0;
        for (int i = 0; i < Logic.Count(); ++i) {
            ObjectClass* obj = Logic[i];
            if (!IsLiveObject(obj) || !MatchesHouse(obj, houses)) {
                continue;
            }
            RTTIType rtti = obj->What_Am_I();
            bool matches = false;
            if (SameNoCase(category, "All")) {
                matches = (rtti == RTTI_BUILDING || rtti == RTTI_UNIT || rtti == RTTI_INFANTRY
                           || rtti == RTTI_AIRCRAFT || rtti == RTTI_VESSEL);
            } else if (SameNoCase(category, "Buildings")) {
                matches = (rtti == RTTI_BUILDING);
            } else if (SameNoCase(category, "Units")) {
                matches = (rtti == RTTI_UNIT || rtti == RTTI_INFANTRY);
            } else if (SameNoCase(category, "Aircraft")) {
                matches = (rtti == RTTI_AIRCRAFT);
            } else if (SameNoCase(category, "Vessels")) {
                matches = (rtti == RTTI_VESSEL);
            }
            if (matches) {
                ++count;
            }
        }
        return count == 0;
    }

    if (type == "RuleFired") {
        int ruleIndex = RuleIndexOf(op);
        if (ruleIndex < 0) {
            return false;
        }
        return State.rules[ruleIndex].firedEver;
    }

    return false;
}

bool EvaluateRule(RuntimeRule& rule, bool mutate)
{
    if (rule.conditions.empty()) {
        return false;
    }
    bool all = true;
    bool any = false;
    for (size_t i = 0; i < rule.conditions.size(); ++i) {
        bool value = EvaluateCondition(rule, rule.conditions[i], (int)i, mutate);
        if (rule.conditions[i].negated) {
            value = !value;
        }
        if (!value) {
            all = false;
        }
        if (value) {
            any = true;
        }
    }
    return rule.whenAll ? all : any;
}

/*******************************************************************************
 * Action execution.
 */
String ActionEntry(MS2CompiledOp const& op)
{
    char buffer[128];
    snprintf(buffer, sizeof(buffer), "Action.%d.%s", op.number, op.def != NULL ? op.def->name : "?");
    return String(buffer);
}

/*******************************************************************************
 * Team, order and world command helpers (gate R2).
 */
static int const kTeamStepLimit = 16;      /*  order steps chained in one tick */
static int const kMoveTimeoutTicks = 120 * TICKS_PER_SECOND;
static int const kAttackTimeoutTicks = 300 * TICKS_PER_SECOND;

bool ValueHas(std::map<String, String> const& values, char const* name)
{
    return values.find(name) != values.end();
}

String ValueOf(std::map<String, String> const& values, char const* name)
{
    std::map<String, String>::const_iterator it = values.find(name);
    return it == values.end() ? String() : it->second;
}

int RegionIndexByName(String const& name)
{
    std::map<String, int>::const_iterator it = State.regionIndex.find(Lower(name));
    return it == State.regionIndex.end() ? -1 : it->second;
}

int TagIndexByName(String const& name)
{
    std::map<String, int>::const_iterator it = State.tagIndex.find(Lower(name));
    return it == State.tagIndex.end() ? -1 : it->second;
}

int TeamTypeIndexByName(String const& name)
{
    std::map<String, int>::const_iterator it = State.teamTypeIndex.find(Lower(name));
    return it == State.teamTypeIndex.end() ? -1 : it->second;
}

int OrderSetIndexByName(String const& name)
{
    std::map<String, int>::const_iterator it = State.orderSetIndex.find(Lower(name));
    return it == State.orderSetIndex.end() ? -1 : it->second;
}

ObjectClass* MemberAlive(TARGET target)
{
    ObjectClass* obj = As_Object(target, true);
    if (obj == NULL || !obj->IsActive) {
        return NULL;
    }
    return obj;
}

FootClass* MemberOnMap(TARGET target)
{
    ObjectClass* obj = MemberAlive(target);
    if (obj == NULL || obj->IsInLimbo || !obj->Is_Foot()) {
        return NULL;
    }
    return (FootClass*)obj;
}

void UnlockMembers(RuntimeTeamInstance& inst)
{
    for (size_t m = 0; m < inst.members.size(); ++m) {
        FootClass* foot = MemberOnMap(inst.members[m]);
        if (foot != NULL) {
            foot->IsLocked = false;
        }
    }
}

void PruneTeam(RuntimeTeamInstance& inst)
{
    for (size_t i = 0; i < inst.members.size();) {
        if (MemberAlive(inst.members[i]) == NULL) {
            inst.members.erase(inst.members.begin() + i);
        } else {
            ++i;
        }
    }
}

bool TargetInTeam(TARGET target)
{
    for (size_t i = 0; i < State.teamInstances.size(); ++i) {
        RuntimeTeamInstance const& inst = State.teamInstances[i];
        if (!inst.active) {
            continue;
        }
        for (size_t m = 0; m < inst.members.size(); ++m) {
            if (inst.members[m] == target) {
                return true;
            }
        }
    }
    return false;
}

int TeamLiveCount(int typeIndex)
{
    int count = 0;
    for (size_t i = 0; i < State.teamInstances.size(); ++i) {
        if (State.teamInstances[i].active && State.teamInstances[i].typeIndex == typeIndex) {
            ++count;
        }
    }
    return count;
}

String HousesLabel(std::vector<int> const& houses)
{
    String out;
    for (size_t i = 0; i < houses.size(); ++i) {
        char buffer[16];
        snprintf(buffer, sizeof(buffer), "%s%d", i == 0 ? "" : ",", houses[i]);
        out += buffer;
    }
    return out;
}

int RegionCenterCell(int regionIndex)
{
    if (regionIndex < 0 || regionIndex >= (int)State.regions.size()) {
        return -1;
    }
    std::vector<int> const& cells = State.regions[regionIndex].cells;
    return cells.empty() ? -1 : cells[cells.size() / 2];
}

bool CellInRegion(int regionIndex, int cell)
{
    if (regionIndex < 0 || regionIndex >= (int)State.regions.size()) {
        return false;
    }
    return State.regions[regionIndex].Contains(cell);
}

bool HousesHostile(int a, int b)
{
    if (a == b) {
        return false;
    }
    HouseClass* ha = HouseClass::As_Pointer((HousesType)a);
    return ha != NULL && !ha->Is_Ally((HousesType)b);
}

bool MatchesQuarry(ObjectClass const* obj, String const& quarry)
{
    RTTIType rtti = obj->What_Am_I();
    String low = Lower(quarry);
    if (low.empty() || low == "anything" || low == "threat") {
        return true;
    }
    if (low == "infantry") {
        return rtti == RTTI_INFANTRY;
    }
    if (low == "vehicles") {
        return rtti == RTTI_UNIT;
    }
    if (low == "harvesters") {
        return rtti == RTTI_UNIT && SameNoCase(String(obj->Class_Of().IniName), "HARV");
    }
    return rtti == RTTI_BUILDING;
}

int FindSpawnCell(int baseCell, int attempt)
{
    if (baseCell < 0 || baseCell >= MAP_CELL_TOTAL || !Map.In_Radar(baseCell)) {
        return -1;
    }
    int bx = baseCell % MAP_CELL_W;
    int by = baseCell / MAP_CELL_W;
    int found = 0;
    for (int r = 0; r <= 8; ++r) {
        for (int dy = -r; dy <= r; ++dy) {
            for (int dx = -r; dx <= r; ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != r) {
                    continue;
                }
                int x = bx + dx;
                int y = by + dy;
                if (x < 0 || y < 0 || x >= MAP_CELL_W || y >= MAP_CELL_H) {
                    continue;
                }
                int cell = x + y * MAP_CELL_W;
                if (!Map.In_Radar(cell)) {
                    continue;
                }
                if (found == attempt) {
                    return cell;
                }
                ++found;
            }
        }
    }
    return -1;
}

FootClass* SpawnFoot(String const& typeName, int ownerHouse, int attempt, int baseCell)
{
    if (ownerHouse < HOUSE_FIRST || ownerHouse >= HOUSE_COUNT) {
        return NULL;
    }
    if (HouseClass::As_Pointer((HousesType)ownerHouse) == NULL) {
        return NULL;
    }
    int cell = FindSpawnCell(baseCell, attempt);
    if (cell < 0) {
        return NULL;
    }
    ObjectClass* obj = NULL;
    InfantryType infantry = InfantryTypeClass::From_Name(typeName.c_str());
    if (infantry != INFANTRY_NONE) {
        obj = new InfantryClass(infantry, (HousesType)ownerHouse);
    } else {
        UnitType unit = UnitTypeClass::From_Name(typeName.c_str());
        if (unit != UNIT_NONE) {
            obj = new UnitClass(unit, (HousesType)ownerHouse);
        } else {
            VesselType vessel = VesselTypeClass::From_Name(typeName.c_str());
            if (vessel != VESSEL_NONE) {
                obj = new VesselClass(vessel, (HousesType)ownerHouse);
            } else {
                AircraftType aircraft = AircraftTypeClass::From_Name(typeName.c_str());
                if (aircraft != AIRCRAFT_NONE) {
                    obj = new AircraftClass(aircraft, (HousesType)ownerHouse);
                }
            }
        }
    }
    if (obj == NULL) {
        return NULL;
    }
    if (!obj->Is_Foot()) {
        delete obj;
        return NULL;
    }
    FootClass* foot = (FootClass*)obj;
    ScenarioInit++;
    bool ok = foot->Unlimbo(Cell_Coord(cell), DIR_N);
    if (ok && obj->What_Am_I() != RTTI_AIRCRAFT) {
        foot->Assign_Mission(MISSION_GUARD);
        foot->Commence();
    }
    ScenarioInit--;
    if (!ok) {
        delete obj;
        return NULL;
    }
    return foot;
}

int SpawnTeamMembers(int typeIndex, RuntimeTeamInstance& inst)
{
    MS2CompiledTeam const& team = State.teamTypes[typeIndex];
    int baseCell = -1;
    if (team.originWaypoint >= 0 && team.originWaypoint < 100) {
        baseCell = Scen.Waypoint[team.originWaypoint];
    }
    if (baseCell < 0) {
        return 0;
    }
    int spawned = 0;
    for (size_t m = 0; m < team.members.size(); ++m) {
        for (int c = 0; c < team.members[m].count; ++c) {
            FootClass* foot = SpawnFoot(team.members[m].type, team.owner, spawned, baseCell);
            if (foot == NULL) {
                continue;
            }
            inst.members.push_back(foot->As_Target());
            ++spawned;
        }
    }
    return spawned;
}

int RecruitTeamMembers(int typeIndex, RuntimeTeamInstance& inst)
{
    MS2CompiledTeam const& team = State.teamTypes[typeIndex];
    HouseClass* house = HouseClass::As_Pointer((HousesType)team.owner);
    if (house == NULL) {
        return 0;
    }
    int recruited = 0;
    for (size_t m = 0; m < team.members.size(); ++m) {
        int wanted = team.members[m].count;
        for (int i = 0; i < Logic.Count() && wanted > 0; ++i) {
            ObjectClass* obj = Logic[i];
            if (!IsLiveObject(obj) || !obj->Is_Foot()) {
                continue;
            }
            if ((int)obj->Owner() != team.owner) {
                continue;
            }
            if (!SameNoCase(String(obj->Class_Of().IniName), team.members[m].type)) {
                continue;
            }
            TARGET target = obj->As_Target();
            if (TargetInTeam(target)) {
                continue;
            }
            FootClass* foot = (FootClass*)obj;
            if (!foot->Is_Recruitable(house)) {
                continue;
            }
            inst.members.push_back(target);
            --wanted;
            ++recruited;
        }
    }
    return recruited;
}

void StartTeamInstance(RuntimeTeamInstance const& source, int typeIndex)
{
    RuntimeTeamInstance inst = source;
    inst.typeIndex = typeIndex;
    inst.active = true;
    inst.started = false;
    inst.finished = false;
    inst.stepIndex = -1;
    inst.subIndex = 0;
    inst.begun = false;
    inst.waitRemaining = 0;
    inst.stepTicks = 0;
    inst.leg = 0;
    inst.serial = (int)State.teamInstances.size();
    State.teamInstances.push_back(inst);
    TraceSim("tick=%d team=%s instance=%d members=%d started", State.tick,
          State.teamTypes[typeIndex].name.c_str(), inst.serial, (int)inst.members.size());
}

void TracePresentation(char const* kind, std::vector<int> const& houses, String const& detail)
{
    Trace("tick=%d presentation kind=%s houses=%s detail=%s", State.tick, kind, HousesLabel(houses).c_str(),
          detail.c_str());
}

void TraceOrder(RuntimeTeamInstance const& inst, MS2CompiledTeam const& team, MS2CompiledOrder const& order,
                char const* result, char const* reason = NULL, char const* detail = NULL)
{
    (void)inst;
    TraceSim("tick=%d team=%s step=%d order=%d:%s result=%s%s%s%s%s", State.tick, team.name.c_str(), order.step, order.sub,
          order.def != NULL ? order.def->name : "?", result, reason != NULL ? " reason=" : "",
          reason != NULL ? reason : "", detail != NULL ? " " : "", detail != NULL ? detail : "");
}

bool IsTransportObject(ObjectClass* obj);

/*  Passenger count of a team's transports and the number of its other members still on the map. */
int TeamPassengerCount(RuntimeTeamInstance const& inst)
{
    int total = 0;
    for (size_t m = 0; m < inst.members.size(); ++m) {
        ObjectClass* obj = MemberAlive(inst.members[m]);
        if (obj != NULL && IsTransportObject(obj)) {
            total += ((TechnoClass*)obj)->How_Many();
        }
    }
    return total;
}

int TeamFootOnMap(RuntimeTeamInstance const& inst)
{
    int total = 0;
    for (size_t m = 0; m < inst.members.size(); ++m) {
        ObjectClass* obj = MemberAlive(inst.members[m]);
        if (obj == NULL || IsTransportObject(obj)) {
            continue;
        }
        if (MemberOnMap(inst.members[m]) != NULL) {
            ++total;
        }
    }
    return total;
}

void IssueTeamMove(RuntimeTeamInstance const& inst, int cell)
{
    for (size_t m = 0; m < inst.members.size(); ++m) {
        FootClass* foot = MemberOnMap(inst.members[m]);
        if (foot == NULL) {
            continue;
        }
        foot->Assign_Mission(MISSION_MOVE);
        foot->Assign_Destination(::As_Target((CELL)cell));
    }
}

bool TeamInsideRegion(RuntimeTeamInstance const& inst, int regionIndex)
{
    bool any = false;
    for (size_t m = 0; m < inst.members.size(); ++m) {
        FootClass* foot = MemberOnMap(inst.members[m]);
        if (foot == NULL) {
            continue;
        }
        any = true;
        if (!CellInRegion(regionIndex, Coord_Cell(foot->Center_Coord()))) {
            return false;
        }
    }
    return any;
}

bool TeamAtCell(RuntimeTeamInstance const& inst, int cell)
{
    bool any = false;
    for (size_t m = 0; m < inst.members.size(); ++m) {
        FootClass* foot = MemberOnMap(inst.members[m]);
        if (foot == NULL) {
            continue;
        }
        any = true;
        if (Coord_Cell(foot->Center_Coord()) != cell && Coord_Cell(foot->Coord) != cell) {
            return false;
        }
    }
    return any;
}

bool HostileRemains(int ownerHouse, String const& quarry, int regionIndex)
{
    for (int i = 0; i < Logic.Count(); ++i) {
        ObjectClass* obj = Logic[i];
        if (!IsLiveObject(obj) || !obj->Is_Techno() || !IsCompletedBuilding(obj)) {
            continue;
        }
        if (!HousesHostile(ownerHouse, (int)obj->Owner())) {
            continue;
        }
        if (!MatchesQuarry(obj, quarry)) {
            continue;
        }
        if (regionIndex >= 0 && !CellInRegion(regionIndex, ObjectCenterCell(obj))) {
            continue;
        }
        return true;
    }
    return false;
}

bool CellEnterable(RuntimeTeamInstance const& inst, int cell)
{
    for (size_t m = 0; m < inst.members.size(); ++m) {
        FootClass* foot = MemberOnMap(inst.members[m]);
        if (foot != NULL) {
            return foot->Can_Enter_Cell((CELL)cell) != MOVE_NO;
        }
    }
    return true;
}

bool IsTransportObject(ObjectClass* obj)
{
    return obj != NULL && obj->What_Am_I() == RTTI_UNIT && ((UnitClass*)obj)->Class->Max_Passengers() > 0;
}

enum OrderOutcome { OUTCOME_RUNNING, OUTCOME_STEP_DONE, OUTCOME_SET_DONE, OUTCOME_GOTO };

OrderOutcome TickOrder(RuntimeTeamInstance& inst, MS2CompiledTeam const& team, MS2CompiledOrder const& order)
{
    String type = order.def != NULL ? order.def->name : String();
    PruneTeam(inst);
    UnlockMembers(inst);

    if (!inst.begun) {
        inst.begun = true;
        inst.stepTicks = 0;
        inst.waitRemaining = 0;
        if (type == "Move" || type == "Retreat") {
            int destCell = -1;
            int regionIndex = -1;
            if (ValueHas(order.values, "Region")) {
                regionIndex = RegionIndexByName(ValueOf(order.values, "Region"));
                destCell = RegionCenterCell(regionIndex);
                if (destCell >= 0 && !CellEnterable(inst, destCell)) {
                    destCell = -1;
                    if (regionIndex >= 0 && regionIndex < (int)State.regions.size()) {
                        std::vector<int> const& cells = State.regions[regionIndex].cells;
                        for (size_t c = 0; c < cells.size(); ++c) {
                            if (CellEnterable(inst, cells[c])) {
                                destCell = cells[c];
                                break;
                            }
                        }
                    }
                }
            } else if (ValueHas(order.values, "Waypoint")) {
                int waypoint = ParseInt(ValueOf(order.values, "Waypoint"));
                if (waypoint >= 0 && waypoint < 100) {
                    destCell = Scen.Waypoint[waypoint];
                }
            }
            inst.argCell = destCell;
            inst.argRegion = regionIndex;
            if (destCell < 0 || destCell >= MAP_CELL_TOTAL || !Map.In_Radar(destCell)
                || !CellEnterable(inst, destCell)) {
                TraceOrder(inst, team, order, "unreachable");
                return OUTCOME_STEP_DONE;
            }
            IssueTeamMove(inst, destCell);
            TraceOrder(inst, team, order, "started");
        } else if (type == "Wait") {
            inst.waitRemaining = TicksFromSeconds(ParseInt(ValueOf(order.values, "Seconds")));
            if (inst.waitRemaining <= 0) {
                TraceOrder(inst, team, order, "timeout");
                return OUTCOME_STEP_DONE;
            }
        } else if (type == "Guard" || type == "Patrol") {
            if (type == "Guard") {
                inst.argRegion = RegionIndexByName(ValueOf(order.values, "Region"));
                inst.argCell = RegionCenterCell(inst.argRegion);
                inst.waitRemaining = TicksFromSeconds(ParseInt(ValueOf(order.values, "Seconds")));
            } else {
                inst.argRegion = RegionIndexByName(ValueOf(order.values, "From"));
                inst.argRegion2 = RegionIndexByName(ValueOf(order.values, "To"));
                inst.leg = 0;
                inst.argCell = RegionCenterCell(inst.argRegion);
                inst.argCell2 = RegionCenterCell(inst.argRegion2);
            }
            if (inst.argCell < 0 || (type == "Patrol" && inst.argCell2 < 0)) {
                TraceOrder(inst, team, order, "unreachable");
                return OUTCOME_STEP_DONE;
            }
            for (size_t m = 0; m < inst.members.size(); ++m) {
                FootClass* foot = MemberOnMap(inst.members[m]);
                if (foot == NULL) {
                    continue;
                }
                if (type == "Guard" && CellInRegion(inst.argRegion, Coord_Cell(foot->Center_Coord()))) {
                    foot->Assign_Mission(MISSION_GUARD);
                    foot->Commence();
                } else {
                    foot->Assign_Mission(MISSION_MOVE);
                    foot->Assign_Destination(::As_Target((CELL)inst.argCell));
                }
            }
            if (type == "Guard" && inst.waitRemaining <= 0) {
                TraceOrder(inst, team, order, "timeout");
                return OUTCOME_STEP_DONE;
            }
        } else if (type == "Stop") {
            for (size_t m = 0; m < inst.members.size(); ++m) {
                FootClass* foot = MemberOnMap(inst.members[m]);
                if (foot != NULL) {
                    foot->Assign_Mission(MISSION_STOP);
                    foot->Commence();
                }
            }
            TraceOrder(inst, team, order, "done");
            return OUTCOME_SET_DONE;
        } else if (type == "Hunt") {
            for (size_t m = 0; m < inst.members.size(); ++m) {
                FootClass* foot = MemberOnMap(inst.members[m]);
                if (foot != NULL) {
                    foot->Assign_Mission(MISSION_HUNT);
                    foot->Commence();
                }
            }
        } else if (type == "Attack") {
            inst.argRegion = -1;
            inst.argTarget = TARGET_NONE;
            String quarry = ValueHas(order.values, "Quarry") ? ValueOf(order.values, "Quarry") : String("Anything");
            if (ValueHas(order.values, "Tag")) {
                int tagIndex = TagIndexByName(ValueOf(order.values, "Tag"));
                if (tagIndex >= 0) {
                    RuntimeTag const& tag = State.tags[tagIndex];
                    if (tag.bound && !tag.dead && IsLiveObject(As_Object(tag.target, true))) {
                        inst.argTarget = tag.target;
                    }
                }
                if (inst.argTarget == TARGET_NONE) {
                    TraceOrder(inst, team, order, "done", "no-target");
                    return OUTCOME_STEP_DONE;
                }
                for (size_t m = 0; m < inst.members.size(); ++m) {
                    FootClass* foot = MemberOnMap(inst.members[m]);
                    if (foot == NULL) {
                        continue;
                    }
                    bool engineer = false;
                    if (foot->What_Am_I() == RTTI_INFANTRY) {
                        InfantryTypeClass const& itype = *(InfantryTypeClass const*)&foot->Class_Of();
                        engineer = (itype.Type == INFANTRY_RENOVATOR || itype.Type == INFANTRY_THIEF || itype.IsBomber);
                    }
                    foot->Assign_Target(inst.argTarget);
                    if (engineer) {
                        /*
                        **  Engineers, thieves and bombers walk into the building and capture it
                        **  through the native MISSION_CAPTURE path.
                        */
                        foot->Assign_Destination(inst.argTarget);
                        foot->Assign_Mission(MISSION_CAPTURE);
                    } else {
                        foot->Assign_Mission(MISSION_ATTACK);
                    }
                    foot->Commence();
                }
            } else {
                if (ValueHas(order.values, "Region")) {
                    inst.argRegion = RegionIndexByName(ValueOf(order.values, "Region"));
                }
                if (!HostileRemains(team.owner, quarry, inst.argRegion)) {
                    TraceOrder(inst, team, order, "done", "no-target");
                    return OUTCOME_STEP_DONE;
                }
                for (size_t m = 0; m < inst.members.size(); ++m) {
                    FootClass* foot = MemberOnMap(inst.members[m]);
                    if (foot == NULL) {
                        continue;
                    }
                    foot->Assign_Mission(MISSION_HUNT);
                    foot->Commence();
                }
            }
        } else if (type == "Deploy") {
            bool any = false;
            bool started = false;
            for (size_t m = 0; m < inst.members.size(); ++m) {
                FootClass* foot = MemberOnMap(inst.members[m]);
                if (foot == NULL || foot->What_Am_I() != RTTI_UNIT) {
                    continue;
                }
                if (!SameNoCase(String(foot->Class_Of().IniName), "MCV")) {
                    continue;
                }
                any = true;
                UnitClass* unit = (UnitClass*)foot;
                /*  Try_To_Deploy can delete the unit; do not use the pointer again. */
                if (unit->Try_To_Deploy()) {
                    started = true;
                }
            }
            if (!any) {
                TraceOrder(inst, team, order, "done", "no-deployable");
                return OUTCOME_STEP_DONE;
            }
            if (!started) {
                TraceOrder(inst, team, order, "done", "deploy-failed");
                return OUTCOME_STEP_DONE;
            }
            TraceOrder(inst, team, order, "started");
        } else if (type == "Unload") {
            bool transport = false;
            bool cargo = false;
            for (size_t m = 0; m < inst.members.size(); ++m) {
                ObjectClass* obj = MemberAlive(inst.members[m]);
                if (obj == NULL || !obj->Is_Techno()) {
                    continue;
                }
                TechnoClass* techno = (TechnoClass*)obj;
                if (!IsTransportObject(obj)) {
                    continue;
                }
                transport = true;
                if (techno->How_Many() > 0) {
                    cargo = true;
                    /*
                    **  A transport whose door is still open from loading cannot
                    **  start a new unload cycle (Mission_Unload waits for an
                    **  opening that will not happen). Wait for the door to close
                    **  instead of changing the legacy unit code.
                    */
                    if (techno->Is_Door_Closed() && techno->Mission != MISSION_UNLOAD) {
                        techno->Assign_Mission(MISSION_UNLOAD);
                        techno->Commence();
                    }
                }
            }
            if (!transport) {
                TraceOrder(inst, team, order, "done", "no-transport");
                return OUTCOME_STEP_DONE;
            }
            if (!cargo) {
                char detail[64];
                snprintf(detail, sizeof(detail), "passengers=%d onmap=%d", TeamPassengerCount(inst), TeamFootOnMap(inst));
                TraceOrder(inst, team, order, "done", NULL, detail);
                return OUTCOME_STEP_DONE;
            }
        } else if (type == "Load") {
            TARGET transportTarget = TARGET_NONE;
            for (size_t m = 0; m < inst.members.size(); ++m) {
                ObjectClass* obj = MemberAlive(inst.members[m]);
                if (IsTransportObject(obj)) {
                    transportTarget = inst.members[m];
                    break;
                }
            }
            if (transportTarget == TARGET_NONE) {
                TraceOrder(inst, team, order, "done", "no-transport");
                return OUTCOME_STEP_DONE;
            }
            for (size_t m = 0; m < inst.members.size(); ++m) {
                if (inst.members[m] == transportTarget) {
                    continue;
                }
                FootClass* foot = MemberOnMap(inst.members[m]);
                if (foot != NULL) {
                    foot->Assign_Mission(MISSION_ENTER);
                    foot->Assign_Destination(transportTarget);
                    foot->Commence();
                }
            }
        } else if (type == "Goto") {
            TraceOrder(inst, team, order, "goto");
            return OUTCOME_GOTO;
        } else {
            TraceOrder(inst, team, order, "skipped", "unsupported-order");
            return OUTCOME_STEP_DONE;
        }
    }

    /*  Progress of an order that was issued on this or an earlier tick. */
    ++inst.stepTicks;
    if (type == "Deploy") {
        /*  The order finishes when the MCV has become a building or is gone. */
        bool remaining = false;
        for (size_t m = 0; m < inst.members.size(); ++m) {
            FootClass* foot = MemberOnMap(inst.members[m]);
            if (foot != NULL && foot->What_Am_I() == RTTI_UNIT
                && SameNoCase(String(foot->Class_Of().IniName), "MCV")) {
                remaining = true;
                break;
            }
        }
        if (remaining) {
            if (inst.stepTicks >= kMoveTimeoutTicks) {
                TraceOrder(inst, team, order, "timeout");
                return OUTCOME_STEP_DONE;
            }
            return OUTCOME_RUNNING;
        }
        BuildingClass* yard = NULL;
        for (int i = 0; i < Logic.Count(); ++i) {
            ObjectClass* obj = Logic[i];
            if (!IsLiveObject(obj) || obj->What_Am_I() != RTTI_BUILDING) {
                continue;
            }
            BuildingClass* building = (BuildingClass*)obj;
            if ((int)obj->Owner() == team.owner && building->Class->Type == STRUCT_CONST) {
                yard = building;
                break;
            }
        }
        if (yard != NULL) {
            char detail[64];
            snprintf(detail, sizeof(detail), "building=%s", yard->Class->IniName);
            TraceOrder(inst, team, order, "done", NULL, detail);
        } else {
            TraceOrder(inst, team, order, "done", "no-building");
        }
        return OUTCOME_STEP_DONE;
    }
    if (type == "Move" || type == "Retreat") {
        bool arrived = (inst.argRegion >= 0) ? TeamInsideRegion(inst, inst.argRegion) : TeamAtCell(inst, inst.argCell);
        if (arrived) {
            TraceOrder(inst, team, order, type == "Retreat" ? "retreated" : "arrived");
            return type == "Retreat" ? OUTCOME_SET_DONE : OUTCOME_STEP_DONE;
        }
        if (inst.stepTicks >= kMoveTimeoutTicks) {
            TraceOrder(inst, team, order, "timeout");
            return OUTCOME_STEP_DONE;
        }
        return OUTCOME_RUNNING;
    }
    if (type == "Wait" || type == "Guard") {
        --inst.waitRemaining;
        if (inst.waitRemaining <= 0) {
            TraceOrder(inst, team, order, "timeout");
            return OUTCOME_STEP_DONE;
        }
        return OUTCOME_RUNNING;
    }
    if (type == "Patrol") {
        int currentRegion = inst.leg == 0 ? inst.argRegion : inst.argRegion2;
        int nextCell = inst.leg == 0 ? inst.argCell2 : inst.argCell;
        if (TeamInsideRegion(inst, currentRegion)) {
            TraceOrder(inst, team, order, "arrived");
            inst.leg = 1 - inst.leg;
            IssueTeamMove(inst, nextCell);
        }
        return OUTCOME_RUNNING;
    }
    if (type == "Hunt") {
        if (!HostileRemains(team.owner, "Anything", -1)) {
            TraceOrder(inst, team, order, "done");
            return OUTCOME_STEP_DONE;
        }
        if (inst.stepTicks >= kAttackTimeoutTicks) {
            TraceOrder(inst, team, order, "timeout");
            return OUTCOME_STEP_DONE;
        }
        return OUTCOME_RUNNING;
    }
    if (type == "Attack") {
        bool targetRemains = false;
        if (inst.argTarget != TARGET_NONE) {
            ObjectClass* target = MemberAlive(inst.argTarget);
            targetRemains = target != NULL && IsLiveObject(target) && target->Is_Techno()
                && HousesHostile(team.owner, (int)target->Owner());
        } else {
            String quarry = ValueHas(order.values, "Quarry") ? ValueOf(order.values, "Quarry") : String("Anything");
            targetRemains = HostileRemains(team.owner, quarry, inst.argRegion);
        }
        if (!targetRemains) {
            TraceOrder(inst, team, order, "done");
            return OUTCOME_STEP_DONE;
        }
        if (inst.stepTicks >= kAttackTimeoutTicks) {
            TraceOrder(inst, team, order, "timeout");
            return OUTCOME_STEP_DONE;
        }
        return OUTCOME_RUNNING;
    }
    if (type == "Unload") {
        bool cargo = false;
        for (size_t m = 0; m < inst.members.size(); ++m) {
            ObjectClass* obj = MemberAlive(inst.members[m]);
            if (obj == NULL || !IsTransportObject(obj)) {
                continue;
            }
            TechnoClass* techno = (TechnoClass*)obj;
            if (techno->How_Many() <= 0) {
                continue;
            }
            cargo = true;
            /*  Wait for a door left open by loading to close before unloading. */
            if (techno->Is_Door_Closed() && techno->Mission != MISSION_UNLOAD) {
                techno->Assign_Mission(MISSION_UNLOAD);
                techno->Commence();
            }
        }
        if (!cargo) {
            char detail[64];
            snprintf(detail, sizeof(detail), "passengers=%d onmap=%d", TeamPassengerCount(inst), TeamFootOnMap(inst));
            TraceOrder(inst, team, order, "done", NULL, detail);
            return OUTCOME_STEP_DONE;
        }
        if (inst.stepTicks >= kMoveTimeoutTicks) {
            TraceOrder(inst, team, order, "timeout");
            return OUTCOME_STEP_DONE;
        }
        return OUTCOME_RUNNING;
    }
    if (type == "Load") {
        bool remaining = false;
        for (size_t m = 0; m < inst.members.size(); ++m) {
            ObjectClass* obj = MemberAlive(inst.members[m]);
            if (obj == NULL || IsTransportObject(obj)) {
                continue;
            }
            if (MemberOnMap(inst.members[m]) != NULL) {
                remaining = true;
                break;
            }
        }
        if (!remaining) {
            char detail[64];
            snprintf(detail, sizeof(detail), "passengers=%d onmap=%d", TeamPassengerCount(inst), TeamFootOnMap(inst));
            TraceOrder(inst, team, order, "done", NULL, detail);
            return OUTCOME_STEP_DONE;
        }
        if (inst.stepTicks >= kMoveTimeoutTicks) {
            TraceOrder(inst, team, order, "timeout");
            return OUTCOME_STEP_DONE;
        }
        return OUTCOME_RUNNING;
    }
    /*  Unknown orders always complete in their begin action. */
    return OUTCOME_STEP_DONE;
}

void TeamTick(void)
{
    for (size_t i = 0; i < State.teamInstances.size(); ++i) {
        RuntimeTeamInstance& inst = State.teamInstances[i];
        if (!inst.active || inst.finished) {
            continue;
        }
        int typeIndex = inst.typeIndex;
        MS2CompiledTeam const& team = State.teamTypes[typeIndex];
        int setIndex = State.teamOrderSet[typeIndex];
        if (setIndex < 0 || setIndex >= (int)State.map.orderSets.size()) {
            inst.finished = true;
            continue;
        }
        MS2CompiledOrderSet const& set = State.map.orderSets[setIndex];
        if (!inst.started) {
            inst.started = true;
            inst.stepIndex = set.steps.empty() ? -1 : 0;
            inst.subIndex = 0;
            inst.begun = false;
        }
        int hops = 0;
        while (inst.stepIndex >= 0 && !inst.finished) {
            if (inst.stepIndex >= (int)set.steps.size()) {
                inst.finished = true;
                break;
            }
            MS2CompiledOrderStep const& step = set.steps[inst.stepIndex];
            if (inst.subIndex >= (int)step.orders.size()) {
                ++inst.stepIndex;
                inst.subIndex = 0;
                inst.begun = false;
                inst.stepTicks = 0;
                inst.waitRemaining = 0;
                continue;
            }
            MS2CompiledOrder const& order = step.orders[inst.subIndex];
            OrderOutcome outcome = TickOrder(inst, team, order);
            if (outcome == OUTCOME_RUNNING) {
                break;
            }
            if (outcome == OUTCOME_STEP_DONE) {
                ++inst.subIndex;
                if (inst.subIndex >= (int)step.orders.size()) {
                    ++inst.stepIndex;
                    inst.subIndex = 0;
                }
                inst.begun = false;
                inst.stepTicks = 0;
                inst.waitRemaining = 0;
                ++hops;
            } else if (outcome == OUTCOME_SET_DONE) {
                inst.finished = true;
                break;
            } else if (outcome == OUTCOME_GOTO) {
                int target = ParseInt(ValueOf(order.values, "Step"));
                int found = -1;
                for (size_t s = 0; s < set.steps.size(); ++s) {
                    if (set.steps[s].number == target) {
                        found = (int)s;
                        break;
                    }
                }
                ++hops;
                if (found < 0) {
                    TraceOrder(inst, team, order, "skipped", "bad-step");
                    ++inst.stepIndex;
                    inst.subIndex = 0;
                } else {
                    inst.stepIndex = found;
                    inst.subIndex = 0;
                }
                inst.begun = false;
                inst.stepTicks = 0;
                inst.waitRemaining = 0;
            }
            if (hops > kTeamStepLimit) {
                TraceOrder(inst, team, order, "skipped", "step-limit");
                inst.finished = true;
                break;
            }
        }
    }
}

char const* CommandKindName(WorldCommand::Kind kind)
{
    switch (kind) {
    case WorldCommand::CREATE_TEAM:
        return "CreateTeam";
    case WorldCommand::REINFORCE_TEAM:
        return "ReinforceTeam";
    case WorldCommand::DESTROY_TEAM:
        return "DestroyTeam";
    case WorldCommand::DESTROY_OBJECT:
        return "DestroyObject";
    case WorldCommand::GIVE_CREDITS:
        return "GiveCredits";
    case WorldCommand::WIN:
        return "Win";
    case WorldCommand::LOSE:
        return "Lose";
    }
    return "?";
}

void ExecuteWorldCommands(void)
{
    std::vector<WorldCommand> queue;
    queue.swap(State.commandQueue);
    for (size_t i = 0; i < queue.size(); ++i) {
        WorldCommand const& cmd = queue[i];
        char const* reason = NULL;
        switch (cmd.kind) {
        case WorldCommand::CREATE_TEAM: {
            if (cmd.teamIndex < 0 || cmd.teamIndex >= (int)State.teamTypes.size()) {
                reason = "unresolved-team";
                break;
            }
            MS2CompiledTeam const& team = State.teamTypes[cmd.teamIndex];
            if (TeamLiveCount(cmd.teamIndex) >= team.maxCount) {
                reason = "team-max";
                break;
            }
            RuntimeTeamInstance inst;
            RecruitTeamMembers(cmd.teamIndex, inst);
            StartTeamInstance(inst, cmd.teamIndex);
            break;
        }
        case WorldCommand::REINFORCE_TEAM: {
            if (cmd.teamIndex < 0 || cmd.teamIndex >= (int)State.teamTypes.size()) {
                reason = "unresolved-team";
                break;
            }
            MS2CompiledTeam const& team = State.teamTypes[cmd.teamIndex];
            if (TeamLiveCount(cmd.teamIndex) >= team.maxCount) {
                reason = "team-max";
                break;
            }
            RuntimeTeamInstance inst;
            if (SpawnTeamMembers(cmd.teamIndex, inst) == 0) {
                reason = "spawn-failed";
                break;
            }
            StartTeamInstance(inst, cmd.teamIndex);
            break;
        }
        case WorldCommand::DESTROY_TEAM: {
            if (cmd.teamIndex < 0 || cmd.teamIndex >= (int)State.teamTypes.size()) {
                reason = "unresolved-team";
                break;
            }
            bool kill = SameNoCase(cmd.mode, "Kill");
            for (size_t t = 0; t < State.teamInstances.size(); ++t) {
                RuntimeTeamInstance& inst = State.teamInstances[t];
                if (!inst.active || inst.typeIndex != cmd.teamIndex) {
                    continue;
                }
                for (size_t m = 0; m < inst.members.size(); ++m) {
                    ObjectClass* obj = MemberAlive(inst.members[m]);
                    if (obj == NULL) {
                        continue;
                    }
                    if (kill) {
                        int damage = obj->Strength;
                        obj->Take_Damage(damage, 0, WARHEAD_AP, 0, true);
                    } else if (obj->Is_Foot()) {
                        FootClass* foot = MemberOnMap(inst.members[m]);
                        if (foot != NULL) {
                            foot->Assign_Mission(MISSION_STOP);
                        }
                    }
                }
                inst.members.clear();
                inst.active = false;
                inst.finished = true;
            }
            break;
        }
        case WorldCommand::DESTROY_OBJECT: {
            if (cmd.tagIndex < 0 || cmd.tagIndex >= (int)State.tags.size()) {
                reason = "unresolved-tag";
                break;
            }
            RuntimeTag& tag = State.tags[cmd.tagIndex];
            ObjectClass* obj = (tag.bound && !tag.dead) ? MemberAlive(tag.target) : NULL;
            if (obj == NULL) {
                tag.dead = true;
                reason = "tag-dead";
                break;
            }
            int damage = obj->Strength;
            obj->Take_Damage(damage, 0, WARHEAD_AP, 0, true);
            break;
        }
        case WorldCommand::GIVE_CREDITS: {
            int applied = 0;
            for (size_t h = 0; h < cmd.houses.size(); ++h) {
                HouseClass* ptr = HouseClass::As_Pointer((HousesType)cmd.houses[h]);
                if (ptr == NULL) {
                    continue;
                }
                if (cmd.amount >= 0) {
                    ptr->Refund_Money((unsigned)cmd.amount);
                } else {
                    unsigned want = (unsigned)(-(long long)cmd.amount);
                    int available = ptr->Available_Money();
                    if (available < 0) {
                        available = 0;
                    }
                    ptr->Spend_Money(std::min<unsigned>(want, (unsigned)available));
                }
                ++applied;
            }
            if (applied == 0) {
                reason = "no-house";
            }
            break;
        }
        case WorldCommand::WIN:
        case WorldCommand::LOSE: {
            if (cmd.houses.empty()) {
                reason = "no-house";
                break;
            }
            /*
            **  The result is synchronized simulation state: the action kind and
            **  its target houses, never the local PlayerPtr. The local win/lose
            **  flags are a display projection applied at the end of the tick.
            */
            if (State.result == 0) {
                State.result = (cmd.kind == WorldCommand::WIN) ? 1 : 2;
                State.resultHouses = cmd.houses;
            }
            break;
        }
        }
        if (reason == NULL) {
            TraceSim("tick=%d command kind=%s target=%s result=ok", State.tick, CommandKindName(cmd.kind),
                     cmd.target.c_str());
        } else {
            TraceSim("tick=%d command kind=%s target=%s result=skipped reason=%s", State.tick, CommandKindName(cmd.kind),
                     cmd.target.c_str(), reason);
        }
    }
}

bool IsPresentationAction(String const& type)
{
    return type == "Message" || type == "PlaySound" || type == "PlaySpeech" || type == "PlayMusic"
        || type == "RevealRegion" || type == "RevealMap";
}

bool ExecuteAction(RuntimeRule& rule, MS2CompiledOp const& op, String& skipReason)
{
    skipReason.clear();
    if (op.def == NULL) {
        skipReason = "unknown-action";
        return false;
    }
    String const type = op.def->name;

    if (type == "SetVariable" || type == "AddVariable") {
        int varIndex = VariableIndexOf(op);
        if (varIndex < 0) {
            skipReason = "unresolved-variable";
            return false;
        }
        RuntimeVariable& var = State.variables[varIndex];
        int operand = ParseInt(Field(op, type == "SetVariable" ? "Value" : "Delta"));
        if (!var.houseScope) {
            long long result = (type == "SetVariable") ? (long long)operand : (long long)var.globalValue + operand;
            var.globalValue = ClampInt(result, var.minValue, var.maxValue);
            return true;
        }
        std::vector<int> houses = ConditionHouses(rule, op, "House");
        if (houses.empty()) {
            skipReason = "no-house";
            return false;
        }
        for (size_t h = 0; h < houses.size(); ++h) {
            int house = houses[h];
            if (house < 0 || house >= (int)var.houseValue.size()) {
                continue;
            }
            long long result = (type == "SetVariable") ? (long long)operand : (long long)var.houseValue[house] + operand;
            var.houseValue[house] = ClampInt(result, var.minValue, var.maxValue);
        }
        return true;
    }

    if (type == "SetObjective") {
        int objectiveIndex = ObjectiveIndexOf(op);
        if (objectiveIndex < 0) {
            skipReason = "unresolved-objective";
            return false;
        }
        RuntimeObjective& objective = State.objectives[objectiveIndex];
        int wanted = ObjectiveStateValue(Field(op, "State"));
        bool currentTerminal = objective.state >= 2;
        if (currentTerminal && wanted != objective.state) {
            skipReason = "terminal-objective";
            return false;
        }
        objective.state = wanted;
        return true;
    }

    if (type == "StartTimer") {
        int timerIndex = TimerIndexOf(op);
        if (timerIndex < 0) {
            skipReason = "unresolved-timer";
            return false;
        }
        RuntimeTimer& timer = State.timers[timerIndex];
        if (timer.remaining > 0) {
            timer.active = true;
        }
        return true;
    }

    if (type == "StopTimer") {
        int timerIndex = TimerIndexOf(op);
        if (timerIndex < 0) {
            skipReason = "unresolved-timer";
            return false;
        }
        State.timers[timerIndex].active = false;
        return true;
    }

    if (type == "SetTimer") {
        int timerIndex = TimerIndexOf(op);
        if (timerIndex < 0) {
            skipReason = "unresolved-timer";
            return false;
        }
        RuntimeTimer& timer = State.timers[timerIndex];
        int seconds = ParseInt(Field(op, "Seconds"));
        if (seconds <= 0) {
            timer.remaining = 0;
            timer.active = false;
            timer.expiredPending = false;
        } else {
            timer.remaining = TicksFromSeconds(seconds);
            timer.active = true;
            timer.expiredPending = false;
        }
        return true;
    }

    if (type == "AddTimer") {
        int timerIndex = TimerIndexOf(op);
        if (timerIndex < 0) {
            skipReason = "unresolved-timer";
            return false;
        }
        RuntimeTimer& timer = State.timers[timerIndex];
        int seconds = ParseInt(Field(op, "Seconds"));
        long long delta = (long long)seconds * TICKS_PER_SECOND;
        long long next = (long long)timer.remaining + delta;
        if (next < 0) {
            next = 0;
        }
        if (next > 2147483647LL) {
            next = 2147483647LL;
        }
        bool wasActive = timer.active;
        timer.remaining = (int)next;
        if (wasActive && timer.remaining == 0) {
            timer.active = false;
            timer.expiredPending = true;
        } else if (wasActive) {
            timer.active = true;
        } else {
            timer.active = false;
        }
        return true;
    }

    if (type == "EnableRule") {
        int ruleIndex = RuleIndexOf(op);
        if (ruleIndex < 0) {
            skipReason = "unresolved-rule";
            return false;
        }
        RuntimeRule& target = State.rules[ruleIndex];
        bool wasDisabled = !target.enabled;
        target.enabled = true;
        if (wasDisabled) {
            std::fill(target.initialLatch.begin(), target.initialLatch.end(), 0);
        }
        return true;
    }

    if (type == "DisableRule") {
        int ruleIndex = RuleIndexOf(op);
        if (ruleIndex < 0) {
            skipReason = "unresolved-rule";
            return false;
        }
        State.rules[ruleIndex].enabled = false;
        return true;
    }

    if (type == "RearmRule") {
        int ruleIndex = RuleIndexOf(op);
        if (ruleIndex < 0) {
            skipReason = "unresolved-rule";
            return false;
        }
        RuntimeRule& target = State.rules[ruleIndex];
        if (target.fireOnce) {
            target.armed = true;
        } else {
            target.cooldownRemaining = 0;
        }
        std::fill(target.initialLatch.begin(), target.initialLatch.end(), 0);
        return true;
    }

    if (type == "Message") {
        int messageIndex = MessageIndexOf(op);
        if (messageIndex < 0) {
            skipReason = "unresolved-message";
            return false;
        }
        std::vector<int> houses = HasField(op, "House") ? ResolveFilter(rule, Field(op, "House"), false)
                                                         : ResolveFilter(rule, "Players", false);
        if (houses.empty()) {
            skipReason = "no-house";
            return false;
        }
        PresentationItem item;
        item.kind = PresentationItem::MSG;
        item.detail = State.messages[messageIndex].name;
        item.houses = houses;
        State.presentation.push_back(item);
        TracePresentation("Message", houses, item.detail);
        return true;
    }

    if (type == "PlaySound") {
        String sound = Field(op, "Sound");
        if (Voc_From_Name(sound.c_str()) == VOC_NONE) {
            skipReason = "unresolved-sound";
            return false;
        }
        PresentationItem item;
        item.kind = PresentationItem::SOUND;
        item.detail = sound;
        State.presentation.push_back(item);
        TracePresentation("PlaySound", item.houses, item.detail);
        return true;
    }

    if (type == "PlaySpeech") {
        String speech = Field(op, "Speech");
        bool found = false;
        for (int voice = 0; voice < VOX_COUNT && !found; ++voice) {
            if (SameNoCase(Speech_Name((VoxType)voice), speech)) {
                found = true;
            }
        }
        if (!found) {
            skipReason = "unresolved-speech";
            return false;
        }
        PresentationItem item;
        item.kind = PresentationItem::SPEECH;
        item.detail = speech;
        State.presentation.push_back(item);
        TracePresentation("PlaySpeech", item.houses, item.detail);
        return true;
    }

    if (type == "PlayMusic") {
        String themeName = Field(op, "Theme");
        bool found = false;
        for (int theme = 0; theme < THEME_COUNT && !found; ++theme) {
            if (SameNoCase(Theme.Base_Name((ThemeType)theme), themeName)) {
                found = true;
            }
        }
        if (!found) {
            skipReason = "unresolved-theme";
            return false;
        }
        PresentationItem item;
        item.kind = PresentationItem::MUSIC;
        item.detail = themeName;
        State.presentation.push_back(item);
        TracePresentation("PlayMusic", item.houses, item.detail);
        return true;
    }

    if (type == "RevealRegion" || type == "RevealMap") {
        std::vector<int> houses = HasField(op, "House") ? ResolveFilter(rule, Field(op, "House"), false)
                                                         : ResolveFilter(rule, "Players", false);
        if (houses.empty()) {
            skipReason = "no-house";
            return false;
        }
        PresentationItem item;
        item.houses = houses;
        if (type == "RevealRegion") {
            int regionIndex = RegionIndexOf(op);
            if (regionIndex < 0) {
                skipReason = "unresolved-region";
                return false;
            }
            item.kind = PresentationItem::REVEAL_REGION;
            item.detail = State.regions[regionIndex].name;
            item.cells = State.regions[regionIndex].cells;
            State.presentation.push_back(item);
            TracePresentation("RevealRegion", houses, item.detail);
        } else {
            item.kind = PresentationItem::REVEAL_MAP;
            item.detail = "Map";
            State.presentation.push_back(item);
            TracePresentation("RevealMap", houses, item.detail);
        }
        return true;
    }

    if (type == "Win" || type == "Lose") {
        std::vector<int> houses = ResolveFilter(rule, Field(op, "House"), false);
        if (houses.empty()) {
            skipReason = "no-house";
            return false;
        }
        WorldCommand cmd;
        cmd.kind = (type == "Win") ? WorldCommand::WIN : WorldCommand::LOSE;
        cmd.houses = houses;
        cmd.target = Field(op, "House");
        State.commandQueue.push_back(cmd);
        return true;
    }

    if (type == "GiveCredits") {
        std::vector<int> houses = ResolveFilter(rule, Field(op, "House"), false);
        if (houses.empty()) {
            skipReason = "no-house";
            return false;
        }
        WorldCommand cmd;
        cmd.kind = WorldCommand::GIVE_CREDITS;
        cmd.houses = houses;
        cmd.amount = ParseInt(Field(op, "Amount"));
        cmd.target = Field(op, "House");
        State.commandQueue.push_back(cmd);
        return true;
    }

    if (type == "CreateTeam" || type == "ReinforceTeam" || type == "DestroyTeam") {
        String teamName = Field(op, "Team");
        int teamIndex = TeamTypeIndexByName(teamName);
        if (teamIndex < 0) {
            skipReason = "unresolved-team";
            return false;
        }
        WorldCommand cmd;
        cmd.kind = (type == "CreateTeam") ? WorldCommand::CREATE_TEAM
            : (type == "ReinforceTeam" ? WorldCommand::REINFORCE_TEAM : WorldCommand::DESTROY_TEAM);
        cmd.teamIndex = teamIndex;
        cmd.target = teamName;
        if (type == "DestroyTeam") {
            cmd.mode = Field(op, "Mode");
        }
        State.commandQueue.push_back(cmd);
        return true;
    }

    if (type == "DestroyObject") {
        String tagName = Field(op, "Tag");
        int tagIndex = TagIndexByName(tagName);
        if (tagIndex < 0) {
            skipReason = "unresolved-tag";
            return false;
        }
        WorldCommand cmd;
        cmd.kind = WorldCommand::DESTROY_OBJECT;
        cmd.tagIndex = tagIndex;
        cmd.target = tagName;
        State.commandQueue.push_back(cmd);
        return true;
    }

    skipReason = "unsupported-action";
    return false;
}

/*******************************************************************************
 * Supported R1 feature guard.
 */
bool IsSupportedCondition(String const& type)
{
    static char const* const SUPPORTED[] = {
        "RegionEntered", "RegionOccupied", "RegionClear", "ObjectDestroyed", "ObjectCaptured",
        "ObjectOwnedBy", "ObjectCount", "CreditsAtLeast", "VariableCompare", "TimerExpired",
        "ObjectiveState", "TeamCount", "AllDestroyed", "RuleFired",
    };
    for (size_t i = 0; i < ARRAY_SIZE(SUPPORTED); ++i) {
        if (type == SUPPORTED[i]) {
            return true;
        }
    }
    return false;
}

bool IsSupportedAction(String const& type)
{
    static char const* const SUPPORTED[] = {
        "SetVariable", "AddVariable", "SetObjective", "StartTimer", "StopTimer", "SetTimer",
        "AddTimer", "EnableRule", "DisableRule", "RearmRule", "Message",
        "PlaySound", "PlaySpeech", "PlayMusic", "Win", "Lose", "CreateTeam", "ReinforceTeam",
        "DestroyTeam", "RevealRegion", "RevealMap", "GiveCredits", "DestroyObject",
    };
    for (size_t i = 0; i < ARRAY_SIZE(SUPPORTED); ++i) {
        if (type == SUPPORTED[i]) {
            return true;
        }
    }
    return false;
}

void ApplyResultLocal(void)
{
    if (State.result == 0) {
        return;
    }
    int localHouse = PlayerPtr != NULL ? (int)PlayerPtr->Class->House : HOUSE_NONE;
    bool targeted = InHouses(State.resultHouses, localHouse);
    bool coop = In_Coop_Mode();
    bool win = (State.result == 1) ? (coop || targeted) : (!coop && !targeted);
    PlayerWins = win;
    PlayerLoses = !win;
}

void FlushPresentation(void)
{
    if (State.presentation.empty()) {
        return;
    }
    std::vector<PresentationItem> items;
    items.swap(State.presentation);
    if (PlayerPtr == NULL) {
        return;
    }
    int localHouse = (int)PlayerPtr->Class->House;
    for (size_t i = 0; i < items.size(); ++i) {
        PresentationItem const& item = items[i];
        switch (item.kind) {
        case PresentationItem::MSG: {
            if (!InHouses(item.houses, localHouse)) {
                break;
            }
            std::map<String, int>::const_iterator it = State.messageIndex.find(Lower(item.detail));
            if (it == State.messageIndex.end()) {
                break;
            }
            String const& text = State.messages[it->second].text;
            Session.Messages.Add_Message(NULL, 0, text.c_str(), PCOLOR_GREEN,
                                         TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW,
                                         Rule.MessageDelay * TICKS_PER_MINUTE);
            break;
        }
        case PresentationItem::SOUND: {
            VocType voc = Voc_From_Name(item.detail.c_str());
            if (voc != VOC_NONE) {
                Sound_Effect(voc, 0, 1, HOUSE_NONE);
            }
            break;
        }
        case PresentationItem::SPEECH: {
            for (int voice = 0; voice < VOX_COUNT; ++voice) {
                if (SameNoCase(Speech_Name((VoxType)voice), item.detail)) {
                    Speak((VoxType)voice, NULL, 0);
                    break;
                }
            }
            break;
        }
        case PresentationItem::MUSIC: {
            for (int theme = 0; theme < THEME_COUNT; ++theme) {
                if (SameNoCase(Theme.Base_Name((ThemeType)theme), item.detail)) {
                    Theme.Queue_Song((ThemeType)theme);
                    break;
                }
            }
            break;
        }
        case PresentationItem::REVEAL_REGION: {
            if (!InHouses(item.houses, localHouse) || PlayerPtr->IsVisionary) {
                break;
            }
            for (size_t c = 0; c < item.cells.size(); ++c) {
                Map.Map_Cell((CELL)item.cells[c], PlayerPtr);
            }
            break;
        }
        case PresentationItem::REVEAL_MAP: {
            if (!InHouses(item.houses, localHouse) || PlayerPtr->IsVisionary) {
                break;
            }
            PlayerPtr->IsVisionary = true;
            for (CELL cell = 0; cell < MAP_CELL_TOTAL; ++cell) {
                Map.Map_Cell(cell, PlayerPtr);
            }
            break;
        }
        }
    }
}


/*******************************************************************************
 * Save chunk state (gate R3).
 */
struct PendingChunk {
    bool valid;
    MS2CompiledMap compiled;
    int tick;
    int result;
    bool resultReported;
    std::vector<int> resultHouses;
    unsigned long long actionHash;
    struct RuleState {
        bool enabled;
        bool armed;
        bool firedEver;
        int cooldownRemaining;
        std::vector<unsigned char> latch;
        RuleState() : enabled(true), armed(true), firedEver(false), cooldownRemaining(0) {}
    };
    std::vector<RuleState> rules;
    struct VariableState {
        int globalValue;
        std::vector<int> houseValue;
        VariableState() : globalValue(0) {}
    };
    std::vector<VariableState> variables;
    struct TimerState {
        int remaining;
        bool active;
        bool startScenario;
        bool expiredPending;
        TimerState() : remaining(0), active(false), startScenario(false), expiredPending(false) {}
    };
    std::vector<TimerState> timers;
    std::vector<int> objectives;
    std::vector<RuntimeTeamInstance> teams;
    struct TagState {
        bool bound;
        bool dead;
        TARGET target;
        TagState() : bound(false), dead(false), target(TARGET_NONE) {}
    };
    std::vector<TagState> tags;

    PendingChunk()
        : valid(false)
        , tick(0)
        , result(0)
        , resultReported(false)
        , actionHash(14695981039346656037ULL)
    {
    }
};

PendingChunk Pending;

void PutU8(Pipe& pipe, uint8_t value)
{
    pipe.Put(&value, sizeof(value));
}
void PutU32(Pipe& pipe, uint32_t value)
{
    pipe.Put(&value, sizeof(value));
}
void PutI32(Pipe& pipe, int32_t value)
{
    pipe.Put(&value, sizeof(value));
}
void PutU64(Pipe& pipe, uint64_t value)
{
    pipe.Put(&value, sizeof(value));
}
bool GetU8(Straw& straw, uint8_t& value)
{
    return straw.Get(&value, sizeof(value)) == (int)sizeof(value);
}
bool GetU32(Straw& straw, uint32_t& value)
{
    return straw.Get(&value, sizeof(value)) == (int)sizeof(value);
}
bool GetI32(Straw& straw, int32_t& value)
{
    return straw.Get(&value, sizeof(value)) == (int)sizeof(value);
}
bool GetU64(Straw& straw, uint64_t& value)
{
    return straw.Get(&value, sizeof(value)) == (int)sizeof(value);
}

/*
**  Build the base runtime state from a compiled map. No scenario-start team
**  instantiation and no trace file: the fresh-load path and the save-load path
**  add those themselves.
*/
bool InitializeState(MS2CompiledMap const& compiled, char const* mapPath)
{
    State = RuntimeState();
    State.active = true;
    State.map = compiled;
    State.tick = 0;
    State.actionHash = kActionHashOffset;

    for (size_t i = 0; i < compiled.regions.size(); ++i) {
        RuntimeRegion region;
        region.name = compiled.regions[i].name;
        region.cells = compiled.regions[i].cells;
        std::sort(region.cells.begin(), region.cells.end());
        State.regionIndex[Lower(region.name)] = (int)State.regions.size();
        State.regions.push_back(region);
    }
    for (size_t i = 0; i < compiled.tags.size(); ++i) {
        RuntimeTag tag;
        tag.name = compiled.tags[i].name;
        tag.cell = compiled.tags[i].cell;
        State.tagIndex[Lower(tag.name)] = (int)State.tags.size();
        State.tags.push_back(tag);
    }
    for (size_t i = 0; i < compiled.variables.size(); ++i) {
        RuntimeVariable var;
        var.name = compiled.variables[i].name;
        var.houseScope = compiled.variables[i].houseScope;
        var.minValue = compiled.variables[i].minValue;
        var.maxValue = compiled.variables[i].maxValue;
        var.globalValue = compiled.variables[i].initial;
        var.houseValue.assign(HOUSE_COUNT, compiled.variables[i].initial);
        State.variableIndex[Lower(var.name)] = (int)State.variables.size();
        State.variables.push_back(var);
    }
    for (size_t i = 0; i < compiled.timers.size(); ++i) {
        RuntimeTimer timer;
        timer.name = compiled.timers[i].name;
        timer.remaining = TicksFromSeconds(compiled.timers[i].seconds);
        timer.startScenario = compiled.timers[i].startScenario;
        timer.active = timer.startScenario && timer.remaining > 0;
        State.timerIndex[Lower(timer.name)] = (int)State.timers.size();
        State.timers.push_back(timer);
    }
    for (size_t i = 0; i < compiled.messages.size(); ++i) {
        RuntimeMessage message;
        message.name = compiled.messages[i].name;
        message.text = compiled.messages[i].text;
        State.messageIndex[Lower(message.name)] = (int)State.messages.size();
        State.messages.push_back(message);
    }
    for (size_t i = 0; i < compiled.objectives.size(); ++i) {
        RuntimeObjective objective;
        objective.name = compiled.objectives[i].name;
        objective.state = SameNoCase(compiled.objectives[i].initial, "active") ? 1 : 0;
        State.objectiveIndex[Lower(objective.name)] = (int)State.objectives.size();
        State.objectives.push_back(objective);
    }
    for (size_t i = 0; i < compiled.orderSets.size(); ++i) {
        State.orderSetIndex[Lower(compiled.orderSets[i].name)] = (int)i;
    }
    State.teamTypes = compiled.teams;
    State.teamOrderSet.assign(State.teamTypes.size(), -1);
    for (size_t i = 0; i < State.teamTypes.size(); ++i) {
        State.teamTypeIndex[Lower(State.teamTypes[i].name)] = (int)i;
        State.teamOrderSet[i] = OrderSetIndexByName(State.teamTypes[i].orders);
    }
    for (size_t i = 0; i < compiled.rules.size(); ++i) {
        MS2CompiledRule const& src = compiled.rules[i];
        for (size_t c = 0; c < src.conditions.size(); ++c) {
            if (src.conditions[c].def == NULL || !IsSupportedCondition(src.conditions[c].def->name)) {
                printf("%s: error: MS2.Rule.%s/Condition.%d.Type: unsupported in MS2 runtime: %s\n",
                       mapPath != NULL ? mapPath : "map", src.name.c_str(), src.conditions[c].number,
                       src.conditions[c].def != NULL ? src.conditions[c].def->name : "?");
                State = RuntimeState();
                return false;
            }
        }
        for (size_t a = 0; a < src.actions.size(); ++a) {
            if (src.actions[a].def == NULL || !IsSupportedAction(src.actions[a].def->name)) {
                printf("%s: error: MS2.Rule.%s/Action.%d.Type: unsupported in MS2 runtime: %s\n",
                       mapPath != NULL ? mapPath : "map", src.name.c_str(), src.actions[a].number,
                       src.actions[a].def != NULL ? src.actions[a].def->name : "?");
                State = RuntimeState();
                return false;
            }
        }
        RuntimeRule rule;
        rule.name = src.name;
        rule.forPresent = src.forPresent;
        rule.forHouse = src.forHouse;
        rule.whenAll = src.whenAll;
        rule.fireOnce = src.fireOnce;
        rule.cooldownSeconds = src.cooldownSeconds;
        rule.startDisabled = src.startDisabled;
        rule.priority = src.priority;
        rule.declarationIndex = src.declarationIndex;
        rule.enabled = !src.startDisabled;
        rule.armed = true;
        rule.cooldownRemaining = 0;
        rule.firedEver = false;
        rule.conditions = src.conditions;
        rule.actions = src.actions;
        rule.initialLatch.assign(rule.conditions.size(), 0);
        State.ruleIndex[Lower(rule.name)] = (int)State.rules.size();
        State.rules.push_back(rule);
    }

    /*  Evaluation order: priority descending, then declaration order. */
    State.evalOrder.resize(State.rules.size());
    for (size_t i = 0; i < State.rules.size(); ++i) {
        State.evalOrder[i] = (int)i;
    }
    for (size_t i = 0; i + 1 < State.evalOrder.size(); ++i) {
        for (size_t j = 0; j + 1 < State.evalOrder.size() - i; ++j) {
            RuntimeRule const& a = State.rules[State.evalOrder[j]];
            RuntimeRule const& b = State.rules[State.evalOrder[j + 1]];
            bool swap = (a.priority < b.priority)
                || (a.priority == b.priority && a.declarationIndex > b.declarationIndex);
            if (swap) {
                std::swap(State.evalOrder[j], State.evalOrder[j + 1]);
            }
        }
    }
    return true;
}

void RefreshLastCells(void)
{
    State.lastCell.clear();
    for (int i = 0; i < Logic.Count(); ++i) {
        ObjectClass* obj = Logic[i];
        if (IsLiveObject(obj)) {
            State.lastCell[obj->As_Target()] = ObjectCenterCell(obj);
        }
    }
}

void OpenTraceFresh(void)
{
    if (MS2TracePath != NULL && MS2TracePath[0] != '\0') {
        TraceFile = fopen(MS2TracePath, "w");
    }
}

} // namespace

/*******************************************************************************
 * Public runtime API.
 */

void MS2_Scenario_Reset(void)
{
    CloseTrace();
    State = RuntimeState();
    Pending = PendingChunk();
    ChunkLoaded = false;
}

bool MS2_Active(void)
{
    return State.active;
}

bool MS2_Chunk_Loaded(void)
{
    return ChunkLoaded;
}

int MS2_Tick_Count(void)
{
    return State.active ? State.tick : 0;
}

unsigned long long MS2_Action_Hash(void)
{
    return State.active ? State.actionHash : 0;
}

int MS2_Scenario_Load(char const* mapPath)
{
    MS2_Scenario_Reset();
    MS2LoadFailed = false;

    /*
    **  The engine type tables are already built and filled from rules.ini and the
    **  map overrides when the scenario reaches this point (Init_Game, then
    **  Read_Scenario_INI). MS2_Compile_Map_File validates the map without touching
    **  them, so no rule data is reloaded here.
    */
    char resolved[1024];
    char const* compilePath = mapPath;
    if (mapPath != NULL && MS2_Resolve_Map_Path(mapPath, resolved, sizeof(resolved))) {
        FILE* direct = fopen(mapPath, "rb");
        if (direct != NULL) {
            fclose(direct);
        } else {
            compilePath = resolved;
        }
    }
    MS2CompiledMap compiled;
    int result = MS2_Compile_Map_File(compilePath, compiled, true);
    if (result != 0) {
        MS2LoadFailed = true;
        return 1;
    }
    if (!compiled.enabled) {
        return 0; /*  legacy map: no MS2 state and no trace file */
    }

    if (!InitializeState(compiled, mapPath)) {
        MS2LoadFailed = true;
        return 1;
    }

    unsigned char digest[20];
    if (mapPath != NULL && MS2_Compute_Map_Digest(mapPath, digest) == 0) {
        memcpy(State.mapDigest, digest, sizeof(State.mapDigest));
    }

    /*  Bind tags to the single pre-placed object at their anchor cell. */
    for (size_t t = 0; t < State.tags.size(); ++t) {
        RuntimeTag& tag = State.tags[t];
        int matches = 0;
        ObjectClass* found = NULL;
        for (int i = 0; i < Logic.Count(); ++i) {
            ObjectClass* obj = Logic[i];
            if (!IsLiveObject(obj)) {
                continue;
            }
            if (ObjectAnchorCell(obj) == tag.cell) {
                ++matches;
                found = obj;
            }
        }
        if (matches == 1 && found != NULL) {
            tag.target = found->As_Target();
            tag.bound = true;
            tag.dead = false;
        } else {
            tag.bound = false;
            tag.dead = true;
        }
    }

    /*  Remember every live object's current cell for region-entry edges. */
    RefreshLastCells();

    /*  Scenario-start instantiation: Prebuilt teams recruit free matching map units, Max enforced. */
    for (size_t t = 0; t < State.teamTypes.size(); ++t) {
        if ((State.teamTypes[t].flags & MS2_TEAM_PREBUILT) == 0) {
            continue;
        }
        if (TeamLiveCount((int)t) >= State.teamTypes[t].maxCount) {
            TraceSim("tick=0 command kind=CreateTeam target=%s result=skipped reason=team-max",
                     State.teamTypes[t].name.c_str());
            continue;
        }
        RuntimeTeamInstance inst;
        int recruited = RecruitTeamMembers((int)t, inst);
        if (recruited == 0) {
            continue;
        }
        StartTeamInstance(inst, (int)t);
        TraceSim("tick=0 command kind=CreateTeam target=%s result=ok members=%d", State.teamTypes[t].name.c_str(),
                 recruited);
    }

    OpenTraceFresh();
    return 0;
}

void MS2_Save_Chunk(Pipe& pipe)
{
    if (!State.active) {
        return; /*  legacy map: no MS2 chunk, legacy save layout unchanged */
    }
    pipe.Put(MS2_SAVE_MAGIC, MS2_SAVE_MAGIC_SIZE);
    PutU32(pipe, MS2_SAVE_CHUNK_VERSION);
    PutU32(pipe, MS2_CATALOGUE_VERSION);
    pipe.Put(State.mapDigest, sizeof(State.mapDigest));
    PutI32(pipe, State.tick);
    PutI32(pipe, State.result);
    PutU8(pipe, State.resultReported ? 1 : 0);
    PutU32(pipe, (uint32_t)State.resultHouses.size());
    for (size_t i = 0; i < State.resultHouses.size(); ++i) {
        PutI32(pipe, State.resultHouses[i]);
    }
    PutU64(pipe, (uint64_t)State.actionHash);

    PutU32(pipe, (uint32_t)State.rules.size());
    for (size_t i = 0; i < State.rules.size(); ++i) {
        RuntimeRule const& rule = State.rules[i];
        PutU8(pipe, rule.enabled ? 1 : 0);
        PutU8(pipe, rule.armed ? 1 : 0);
        PutU8(pipe, rule.firedEver ? 1 : 0);
        PutI32(pipe, rule.cooldownRemaining);
        PutU32(pipe, (uint32_t)rule.initialLatch.size());
        for (size_t l = 0; l < rule.initialLatch.size(); ++l) {
            PutU8(pipe, rule.initialLatch[l]);
        }
    }

    PutU32(pipe, (uint32_t)State.variables.size());
    for (size_t i = 0; i < State.variables.size(); ++i) {
        RuntimeVariable const& var = State.variables[i];
        PutI32(pipe, var.globalValue);
        PutU32(pipe, (uint32_t)var.houseValue.size());
        for (size_t h = 0; h < var.houseValue.size(); ++h) {
            PutI32(pipe, var.houseValue[h]);
        }
    }

    PutU32(pipe, (uint32_t)State.timers.size());
    for (size_t i = 0; i < State.timers.size(); ++i) {
        RuntimeTimer const& timer = State.timers[i];
        PutI32(pipe, timer.remaining);
        PutU8(pipe, timer.active ? 1 : 0);
        PutU8(pipe, timer.startScenario ? 1 : 0);
        PutU8(pipe, timer.expiredPending ? 1 : 0);
    }

    PutU32(pipe, (uint32_t)State.objectives.size());
    for (size_t i = 0; i < State.objectives.size(); ++i) {
        PutI32(pipe, State.objectives[i].state);
    }

    /*  Core v1 has no MS2 random streams; the legacy Scen RNG state is in Scen. */
    PutU32(pipe, 0);

    PutU32(pipe, (uint32_t)State.teamInstances.size());
    for (size_t i = 0; i < State.teamInstances.size(); ++i) {
        RuntimeTeamInstance const& inst = State.teamInstances[i];
        PutI32(pipe, inst.typeIndex);
        PutU8(pipe, inst.active ? 1 : 0);
        PutU8(pipe, inst.started ? 1 : 0);
        PutU8(pipe, inst.finished ? 1 : 0);
        PutI32(pipe, inst.stepIndex);
        PutI32(pipe, inst.subIndex);
        PutU8(pipe, inst.begun ? 1 : 0);
        PutI32(pipe, inst.waitRemaining);
        PutI32(pipe, inst.stepTicks);
        PutI32(pipe, inst.leg);
        PutI32(pipe, inst.serial);
        PutI32(pipe, inst.argCell);
        PutI32(pipe, inst.argRegion);
        PutI32(pipe, inst.argCell2);
        PutI32(pipe, inst.argRegion2);
        PutI32(pipe, inst.argTarget);
        PutU32(pipe, (uint32_t)inst.members.size());
        for (size_t m = 0; m < inst.members.size(); ++m) {
            PutI32(pipe, inst.members[m]);
        }
    }

    PutU32(pipe, (uint32_t)State.tags.size());
    for (size_t i = 0; i < State.tags.size(); ++i) {
        RuntimeTag const& tag = State.tags[i];
        PutU8(pipe, tag.bound ? 1 : 0);
        PutU8(pipe, tag.dead ? 1 : 0);
        PutI32(pipe, tag.target);
    }
}

bool MS2_Load_Chunk(Straw& straw)
{
    Pending = PendingChunk();
    uint32_t chunkVersion = 0;
    uint32_t catalogueVersion = 0;
    unsigned char savedDigest[20];
    if (!GetU32(straw, chunkVersion) || !GetU32(straw, catalogueVersion)
        || straw.Get(savedDigest, sizeof(savedDigest)) != (int)sizeof(savedDigest)) {
        printf("error: MS2 save rejected: truncated MS2 save chunk header\n");
        return false;
    }
    if (chunkVersion != MS2_SAVE_CHUNK_VERSION) {
        printf("error: MS2 save rejected: unsupported MS2 save chunk version %u (expected %d)\n", chunkVersion,
               MS2_SAVE_CHUNK_VERSION);
        return false;
    }
    if (catalogueVersion != MS2_CATALOGUE_VERSION) {
        printf("error: MS2 save rejected: MS2 catalogue version %u does not match %d\n", catalogueVersion,
               MS2_CATALOGUE_VERSION);
        return false;
    }

    char const* mapName = Scen.ScenarioName;
    char resolved[1024];
    if (mapName == NULL || mapName[0] == '\0' || !MS2_Resolve_Map_Path(mapName, resolved, sizeof(resolved))) {
        printf("error: MS2 save rejected: map file not found: %s\n", mapName != NULL ? mapName : "");
        return false;
    }
    unsigned char mapDigest[20];
    if (MS2_Compute_Map_Digest(resolved, mapDigest) != 0) {
        printf("error: MS2 save rejected: cannot read map file: %s\n", mapName);
        return false;
    }
    if (memcmp(savedDigest, mapDigest, sizeof(mapDigest)) != 0) {
        char savedHex[41];
        char mapHex[41];
        MS2_Digest_Hex(savedDigest, savedHex);
        MS2_Digest_Hex(mapDigest, mapHex);
        printf("error: MS2 save rejected: map digest mismatch: save=%s map=%s (%s)\n", savedHex, mapHex, mapName);
        return false;
    }

    MS2CompiledMap compiled;
    if (MS2_Compile_Map_File(resolved, compiled, true) != 0 || !compiled.enabled) {
        printf("error: MS2 save rejected: map script is not a valid MS2 map: %s\n", mapName);
        return false;
    }
    Pending.compiled = compiled;

    uint32_t value32 = 0;
    uint8_t value8 = 0;
    int32_t valueI32 = 0;
    uint64_t value64 = 0;

    if (!GetI32(straw, valueI32)) {
        printf("error: MS2 save rejected: truncated MS2 save chunk\n");
        return false;
    }
    Pending.tick = valueI32;
    if (!GetI32(straw, valueI32)) {
        printf("error: MS2 save rejected: truncated MS2 save chunk\n");
        return false;
    }
    Pending.result = valueI32;
    if (Pending.result < 0 || Pending.result > 2 || !GetU8(straw, value8)) {
        printf("error: MS2 save rejected: bad MS2 result state\n");
        return false;
    }
    Pending.resultReported = value8 != 0;
    if (!GetU32(straw, value32) || value32 > (uint32_t)HOUSE_COUNT) {
        printf("error: MS2 save rejected: bad MS2 result house count\n");
        return false;
    }
    for (uint32_t i = 0; i < value32; ++i) {
        if (!GetI32(straw, valueI32)) {
            printf("error: MS2 save rejected: truncated MS2 save chunk\n");
            return false;
        }
        Pending.resultHouses.push_back(valueI32);
    }
    if (!GetU64(straw, value64)) {
        printf("error: MS2 save rejected: truncated MS2 save chunk\n");
        return false;
    }
    Pending.actionHash = (unsigned long long)value64;

    /*  Rules. */
    if (!GetU32(straw, value32) || value32 != (uint32_t)compiled.rules.size()) {
        printf("error: MS2 save rejected: rule count does not match the map script\n");
        return false;
    }
    Pending.rules.resize(value32);
    for (uint32_t i = 0; i < value32; ++i) {
        PendingChunk::RuleState& rule = Pending.rules[i];
        if (!GetU8(straw, value8)) {
            printf("error: MS2 save rejected: truncated MS2 save chunk\n");
            return false;
        }
        rule.enabled = value8 != 0;
        if (!GetU8(straw, value8)) {
            printf("error: MS2 save rejected: truncated MS2 save chunk\n");
            return false;
        }
        rule.armed = value8 != 0;
        if (!GetU8(straw, value8)) {
            printf("error: MS2 save rejected: truncated MS2 save chunk\n");
            return false;
        }
        rule.firedEver = value8 != 0;
        if (!GetI32(straw, valueI32)) {
            printf("error: MS2 save rejected: truncated MS2 save chunk\n");
            return false;
        }
        rule.cooldownRemaining = valueI32;
        uint32_t latchCount = 0;
        if (!GetU32(straw, latchCount) || latchCount != (uint32_t)compiled.rules[i].conditions.size()) {
            printf("error: MS2 save rejected: rule condition count does not match the map script\n");
            return false;
        }
        rule.latch.resize(latchCount);
        for (uint32_t l = 0; l < latchCount; ++l) {
            if (!GetU8(straw, value8)) {
                printf("error: MS2 save rejected: truncated MS2 save chunk\n");
                return false;
            }
            rule.latch[l] = value8;
        }
    }

    /*  Variables. */
    if (!GetU32(straw, value32) || value32 != (uint32_t)compiled.variables.size()) {
        printf("error: MS2 save rejected: variable count does not match the map script\n");
        return false;
    }
    Pending.variables.resize(value32);
    for (uint32_t i = 0; i < value32; ++i) {
        PendingChunk::VariableState& var = Pending.variables[i];
        if (!GetI32(straw, valueI32)) {
            printf("error: MS2 save rejected: truncated MS2 save chunk\n");
            return false;
        }
        var.globalValue = valueI32;
        uint32_t houseCount = 0;
        if (!GetU32(straw, houseCount) || houseCount != (uint32_t)HOUSE_COUNT) {
            printf("error: MS2 save rejected: variable house count does not match\n");
            return false;
        }
        var.houseValue.resize(houseCount);
        for (uint32_t h = 0; h < houseCount; ++h) {
            if (!GetI32(straw, valueI32)) {
                printf("error: MS2 save rejected: truncated MS2 save chunk\n");
                return false;
            }
            var.houseValue[h] = valueI32;
        }
    }

    /*  Timers. */
    if (!GetU32(straw, value32) || value32 != (uint32_t)compiled.timers.size()) {
        printf("error: MS2 save rejected: timer count does not match the map script\n");
        return false;
    }
    Pending.timers.resize(value32);
    for (uint32_t i = 0; i < value32; ++i) {
        PendingChunk::TimerState& timer = Pending.timers[i];
        if (!GetI32(straw, valueI32)) {
            printf("error: MS2 save rejected: truncated MS2 save chunk\n");
            return false;
        }
        timer.remaining = valueI32;
        if (!GetU8(straw, value8)) {
            printf("error: MS2 save rejected: truncated MS2 save chunk\n");
            return false;
        }
        timer.active = value8 != 0;
        if (!GetU8(straw, value8)) {
            printf("error: MS2 save rejected: truncated MS2 save chunk\n");
            return false;
        }
        timer.startScenario = value8 != 0;
        if (!GetU8(straw, value8)) {
            printf("error: MS2 save rejected: truncated MS2 save chunk\n");
            return false;
        }
        timer.expiredPending = value8 != 0;
    }

    /*  Objectives. */
    if (!GetU32(straw, value32) || value32 != (uint32_t)compiled.objectives.size()) {
        printf("error: MS2 save rejected: objective count does not match the map script\n");
        return false;
    }
    Pending.objectives.resize(value32);
    for (uint32_t i = 0; i < value32; ++i) {
        if (!GetI32(straw, valueI32)) {
            printf("error: MS2 save rejected: truncated MS2 save chunk\n");
            return false;
        }
        Pending.objectives[i] = valueI32;
    }

    /*  RNG streams (core v1 has none). */
    if (!GetU32(straw, value32)) {
        printf("error: MS2 save rejected: truncated MS2 save chunk\n");
        return false;
    }
    if (value32 != 0) {
        printf("error: MS2 save rejected: unsupported MS2 RNG stream count %u\n", value32);
        return false;
    }

    /*  Team instances and order cursors. */
    if (!GetU32(straw, value32) || value32 > 4096) {
        printf("error: MS2 save rejected: bad team instance count\n");
        return false;
    }
    Pending.teams.resize(value32);
    for (uint32_t i = 0; i < value32; ++i) {
        RuntimeTeamInstance& inst = Pending.teams[i];
        if (!GetI32(straw, valueI32)) {
            printf("error: MS2 save rejected: truncated MS2 save chunk\n");
            return false;
        }
        inst.typeIndex = valueI32;
        if (inst.typeIndex < 0 || inst.typeIndex >= (int)compiled.teams.size()) {
            printf("error: MS2 save rejected: team instance type does not match the map script\n");
            return false;
        }
        if (!GetU8(straw, value8)) {
            printf("error: MS2 save rejected: truncated MS2 save chunk\n");
            return false;
        }
        inst.active = value8 != 0;
        if (!GetU8(straw, value8)) {
            printf("error: MS2 save rejected: truncated MS2 save chunk\n");
            return false;
        }
        inst.started = value8 != 0;
        if (!GetU8(straw, value8)) {
            printf("error: MS2 save rejected: truncated MS2 save chunk\n");
            return false;
        }
        inst.finished = value8 != 0;
        if (!GetI32(straw, valueI32)) {
            printf("error: MS2 save rejected: truncated MS2 save chunk\n");
            return false;
        }
        inst.stepIndex = valueI32;
        if (!GetI32(straw, valueI32)) {
            printf("error: MS2 save rejected: truncated MS2 save chunk\n");
            return false;
        }
        inst.subIndex = valueI32;
        if (!GetU8(straw, value8)) {
            printf("error: MS2 save rejected: truncated MS2 save chunk\n");
            return false;
        }
        inst.begun = value8 != 0;
        int32_t* fields[] = {&inst.waitRemaining, &inst.stepTicks, &inst.leg, &inst.serial, &inst.argCell,
                             &inst.argRegion, &inst.argCell2, &inst.argRegion2, &inst.argTarget};
        for (size_t f = 0; f < ARRAY_SIZE(fields); ++f) {
            if (!GetI32(straw, valueI32)) {
                printf("error: MS2 save rejected: truncated MS2 save chunk\n");
                return false;
            }
            *fields[f] = valueI32;
        }
        uint32_t memberCount = 0;
        if (!GetU32(straw, memberCount) || memberCount > 64) {
            printf("error: MS2 save rejected: bad team member count\n");
            return false;
        }
        inst.members.resize(memberCount);
        for (uint32_t m = 0; m < memberCount; ++m) {
            if (!GetI32(straw, valueI32)) {
                printf("error: MS2 save rejected: truncated MS2 save chunk\n");
                return false;
            }
            inst.members[m] = valueI32;
        }
    }

    /*  Tags. */
    if (!GetU32(straw, value32) || value32 != (uint32_t)compiled.tags.size()) {
        printf("error: MS2 save rejected: tag count does not match the map script\n");
        return false;
    }
    Pending.tags.resize(value32);
    for (uint32_t i = 0; i < value32; ++i) {
        PendingChunk::TagState& tag = Pending.tags[i];
        if (!GetU8(straw, value8)) {
            printf("error: MS2 save rejected: truncated MS2 save chunk\n");
            return false;
        }
        tag.bound = value8 != 0;
        if (!GetU8(straw, value8)) {
            printf("error: MS2 save rejected: truncated MS2 save chunk\n");
            return false;
        }
        tag.dead = value8 != 0;
        if (!GetI32(straw, valueI32)) {
            printf("error: MS2 save rejected: truncated MS2 save chunk\n");
            return false;
        }
        tag.target = valueI32;
    }

    Pending.valid = true;
    return true;
}

void MS2_Load_Chunk_Apply(void)
{
    if (!Pending.valid) {
        return;
    }
    MS2CompiledMap compiled = Pending.compiled;
    if (!InitializeState(compiled, Scen.ScenarioName)) {
        Pending = PendingChunk();
        return;
    }
    State.tick = Pending.tick;
    State.result = Pending.result;
    State.resultReported = Pending.resultReported;
    State.resultHouses = Pending.resultHouses;
    State.actionHash = Pending.actionHash;

    for (size_t i = 0; i < State.rules.size() && i < Pending.rules.size(); ++i) {
        RuntimeRule& rule = State.rules[i];
        PendingChunk::RuleState const& saved = Pending.rules[i];
        rule.enabled = saved.enabled;
        rule.armed = saved.armed;
        rule.firedEver = saved.firedEver;
        rule.cooldownRemaining = saved.cooldownRemaining;
        rule.initialLatch = saved.latch;
    }
    for (size_t i = 0; i < State.variables.size() && i < Pending.variables.size(); ++i) {
        RuntimeVariable& var = State.variables[i];
        PendingChunk::VariableState const& saved = Pending.variables[i];
        var.globalValue = saved.globalValue;
        if (saved.houseValue.size() == var.houseValue.size()) {
            var.houseValue = saved.houseValue;
        }
    }
    for (size_t i = 0; i < State.timers.size() && i < Pending.timers.size(); ++i) {
        RuntimeTimer& timer = State.timers[i];
        PendingChunk::TimerState const& saved = Pending.timers[i];
        timer.remaining = saved.remaining;
        timer.active = saved.active;
        timer.startScenario = saved.startScenario;
        timer.expiredPending = saved.expiredPending;
        timer.expiredThisTick = false;
    }
    for (size_t i = 0; i < State.objectives.size() && i < Pending.objectives.size(); ++i) {
        State.objectives[i].state = Pending.objectives[i];
    }
    State.teamInstances = Pending.teams;
    for (size_t i = 0; i < State.tags.size() && i < Pending.tags.size(); ++i) {
        RuntimeTag& tag = State.tags[i];
        tag.bound = Pending.tags[i].bound;
        tag.dead = Pending.tags[i].dead;
        tag.target = Pending.tags[i].target;
    }

    RefreshLastCells();
    ApplyResultLocal();
    OpenTraceFresh();
    Pending = PendingChunk();
    ChunkLoaded = true;
}

void MS2_Notify_ObjectDestroyed(ObjectClass* object, HousesType by)
{
    if (!State.active || object == NULL) {
        return;
    }
    Notification note;
    note.kind = Notification::DESTROYED;
    note.target = object->As_Target();
    note.house = (int)by;
    State.pending.push_back(note);
}

void MS2_Notify_ObjectCaptured(ObjectClass* object, HousesType newOwner)
{
    if (!State.active || object == NULL) {
        return;
    }
    Notification note;
    note.kind = Notification::CAPTURED;
    note.target = object->As_Target();
    note.house = (int)newOwner;
    State.pending.push_back(note);
}

void MS2_Notify_ObjectMoved(ObjectClass* object, CELL cell)
{
    if (!State.active || object == NULL) {
        return;
    }
    Notification note;
    note.kind = Notification::MOVED;
    note.target = object->As_Target();
    note.cell = (int)cell;
    State.pending.push_back(note);
}

void MS2_Tick(void)
{
    if (!State.active) {
        return;
    }
    ++State.tick;
    /*  1. Advance timers and collect expiry notifications. */
    for (size_t i = 0; i < State.timers.size(); ++i) {
        RuntimeTimer& timer = State.timers[i];
        timer.expiredThisTick = false;
        if (timer.expiredPending) {
            timer.expiredThisTick = true;
            timer.expiredPending = false;
        }
        if (timer.active && timer.remaining > 0) {
            --timer.remaining;
            if (timer.remaining == 0) {
                timer.active = false;
                timer.expiredThisTick = true;
            }
        }
    }

    /*  2. Drain the notification buffer. */
    State.tickNotifications.swap(State.pending);
    State.pending.clear();
    State.tickMoves.clear();
    std::vector<Notification> usable;
    for (size_t i = 0; i < State.tickNotifications.size(); ++i) {
        Notification const& note = State.tickNotifications[i];
        if (note.kind == Notification::MOVED) {
            MoveEvent move;
            move.target = note.target;
            std::map<TARGET, int>::const_iterator it = State.lastCell.find(note.target);
            move.oldCell = it == State.lastCell.end() ? note.cell : it->second;
            move.newCell = note.cell;
            State.tickMoves.push_back(move);
            State.lastCell[note.target] = note.cell;
            usable.push_back(note);
        } else if (note.kind == Notification::DESTROYED) {
            /*
            **  Capture also records a kill internally. A destroyed notification
            **  is only real when the object is gone or has no strength left.
            */
            ObjectClass* obj = As_Object(note.target, true);
            bool dead = (obj == NULL || !obj->IsActive || obj->Strength <= 0);
            if (dead) {
                usable.push_back(note);
                for (size_t t = 0; t < State.tags.size(); ++t) {
                    if (State.tags[t].bound && State.tags[t].target == note.target) {
                        State.tags[t].dead = true;
                    }
                }
            }
        } else {
            usable.push_back(note);
        }
    }
    State.tickNotifications.swap(usable);

    /*  3. Evaluate armed rules against the pre-action snapshot. */
    std::vector<int> due;
    for (size_t o = 0; o < State.evalOrder.size(); ++o) {
        int ruleIndex = State.evalOrder[o];
        RuntimeRule& rule = State.rules[ruleIndex];
        bool eligible = rule.enabled && (!rule.fireOnce || rule.armed) && rule.cooldownRemaining == 0;
        if (!eligible) {
            if (EvaluateRule(rule, false)) {
                char const* reason = !rule.enabled ? "disabled"
                    : (rule.fireOnce && !rule.armed ? "already-fired" : "cooldown");
                TraceSim("tick=%d skip rule=%s reason=%s", State.tick, rule.name.c_str(), reason);
            }
            continue;
        }
        if (EvaluateRule(rule, true)) {
            due.push_back(ruleIndex);
        }
    }

    /*  4. Execute collected actions in deterministic rule order. */
    for (size_t d = 0; d < due.size(); ++d) {
        RuntimeRule& rule = State.rules[due[d]];
        TraceSim("tick=%d fired rule=%s", State.tick, rule.name.c_str());
        for (size_t a = 0; a < rule.actions.size(); ++a) {
            String skipReason;
            bool ok = ExecuteAction(rule, rule.actions[a], skipReason);
            String entry = ActionEntry(rule.actions[a]);
            String actionName = rule.actions[a].def != NULL ? String(rule.actions[a].def->name) : String("?");
            bool presentationAction = rule.actions[a].def != NULL && IsPresentationAction(actionName);
            if (ok) {
                Trace("tick=%d action rule=%s entry=%s result=ok", State.tick, rule.name.c_str(), entry.c_str());
            } else {
                Trace("tick=%d action rule=%s entry=%s result=skipped reason=%s", State.tick, rule.name.c_str(),
                      entry.c_str(), skipReason.c_str());
            }
            if (!presentationAction) {
                /*
                **  Action numbers are normalised to the action type so removing a
                **  presentation action does not change the simulation action hash.
                */
                char hashLine[512];
                if (ok) {
                    snprintf(hashLine, sizeof(hashLine), "tick=%d action rule=%s type=%s result=ok", State.tick,
                             rule.name.c_str(), actionName.c_str());
                } else {
                    snprintf(hashLine, sizeof(hashLine),
                             "tick=%d action rule=%s type=%s result=skipped reason=%s", State.tick,
                             rule.name.c_str(), actionName.c_str(), skipReason.c_str());
                }
                HashActionLine(hashLine);
            }
        }
        rule.firedEver = true;
        if (rule.fireOnce) {
            rule.armed = false;
        } else {
            rule.cooldownRemaining = TicksFromSeconds(rule.cooldownSeconds);
        }
    }

    /*  4b. Apply the ordered world command queue, then advance team orders. */
    ExecuteWorldCommands();
    TeamTick();

    /*  5. Clear transient state, advance cooldowns, refresh last-cell map. */
    State.tickNotifications.clear();
    State.tickMoves.clear();
    for (size_t i = 0; i < State.rules.size(); ++i) {
        if (State.rules[i].cooldownRemaining > 0) {
            --State.rules[i].cooldownRemaining;
        }
    }
    State.lastCell.clear();
    for (int i = 0; i < Logic.Count(); ++i) {
        ObjectClass* obj = Logic[i];
        if (IsLiveObject(obj)) {
            State.lastCell[obj->As_Target()] = ObjectCenterCell(obj);
        }
    }
    ApplyResultLocal();
    FlushPresentation();
    if (!State.resultReported && State.result != 0) {
        State.resultReported = true;
        TraceSim("tick=%d result=%s", State.tick, State.result == 1 ? "win" : "lose");
    }
    if (TraceFile != NULL) {
        fflush(TraceFile);
    }
}

void MS2_Finish_Scripted_Run(int exitCode)
{
    if (State.active && exitCode == 0) {
        char line[128];
        snprintf(line, sizeof(line), "ms2 actionhash=%016llx tick=%d", State.actionHash, State.tick);
        if (TraceFile != NULL) {
            WriteTraceLine(line);
            fflush(TraceFile);
        }
        printf("MS2 actionhash=%016llx tick=%d exit=%d\n", State.actionHash, State.tick, exitCode);
        fflush(stdout);
    }
    CloseTrace();
    fflush(NULL);
    exit(exitCode);
}

int MS2_Result_State(void)
{
    if (!State.active || State.result == 0) {
        return 0;
    }
    return State.result;
}
