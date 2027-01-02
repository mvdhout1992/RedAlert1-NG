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

struct PresentationMessage {
    String text;
    std::vector<int> houses;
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
    std::vector<PresentationMessage> presentation;

    RuntimeState()
        : active(false)
        , tick(0)
    {
    }
};

RuntimeState State;
FILE* TraceFile = NULL;

void Trace(char const* fmt, ...)
{
    if (TraceFile == NULL) {
        return;
    }
    va_list args;
    va_start(args, fmt);
    vfprintf(TraceFile, fmt, args);
    va_end(args);
    fputc('\n', TraceFile);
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
        /*  R1 has no MS2 team instances yet (team runtime is gate R2). */
        int count = 0;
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
        PresentationMessage message;
        message.text = State.messages[messageIndex].text;
        message.houses = houses;
        State.presentation.push_back(message);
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
    };
    for (size_t i = 0; i < ARRAY_SIZE(SUPPORTED); ++i) {
        if (type == SUPPORTED[i]) {
            return true;
        }
    }
    return false;
}

void FlushPresentation(void)
{
    if (State.presentation.empty()) {
        return;
    }
    int localHouse = (int)PlayerPtr->Class->House;
    for (size_t i = 0; i < State.presentation.size(); ++i) {
        PresentationMessage const& message = State.presentation[i];
        if (!InHouses(message.houses, localHouse)) {
            continue;
        }
        Session.Messages.Add_Message(NULL, 0, message.text.c_str(), PCOLOR_GREEN,
                                     TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW,
                                     Rule.MessageDelay * TICKS_PER_MINUTE);
    }
    State.presentation.clear();
}

} // namespace

/*******************************************************************************
 * Public runtime API.
 */
void MS2_Scenario_Reset(void)
{
    CloseTrace();
    State = RuntimeState();
}

int MS2_Scenario_Load(char const* mapPath)
{
    MS2_Scenario_Reset();
    MS2LoadFailed = false;

    MS2CompiledMap compiled;
    int result = MS2_Compile_Map_File(mapPath, compiled, true);
    if (result != 0) {
        MS2LoadFailed = true;
        return 1;
    }
    if (!compiled.enabled) {
        return 0; /*  legacy map: no MS2 state and no trace file */
    }

    State.active = true;
    State.map = compiled;
    State.tick = 0;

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
    for (size_t i = 0; i < compiled.rules.size(); ++i) {
        MS2CompiledRule const& src = compiled.rules[i];
        for (size_t c = 0; c < src.conditions.size(); ++c) {
            if (src.conditions[c].def == NULL || !IsSupportedCondition(src.conditions[c].def->name)) {
                printf("%s: error: MS2.Rule.%s/Condition.%d.Type: unsupported in R1 runtime: %s\n", mapPath,
                       src.name.c_str(), src.conditions[c].number,
                       src.conditions[c].def != NULL ? src.conditions[c].def->name : "?");
                MS2LoadFailed = true;
                State = RuntimeState();
                return 1;
            }
        }
        for (size_t a = 0; a < src.actions.size(); ++a) {
            if (src.actions[a].def == NULL || !IsSupportedAction(src.actions[a].def->name)) {
                printf("%s: error: MS2.Rule.%s/Action.%d.Type: unsupported in R1 runtime: %s\n", mapPath,
                       src.name.c_str(), src.actions[a].number,
                       src.actions[a].def != NULL ? src.actions[a].def->name : "?");
                MS2LoadFailed = true;
                State = RuntimeState();
                return 1;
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
    for (int i = 0; i < Logic.Count(); ++i) {
        ObjectClass* obj = Logic[i];
        if (IsLiveObject(obj)) {
            State.lastCell[obj->As_Target()] = ObjectCenterCell(obj);
        }
    }

    if (MS2TracePath != NULL && MS2TracePath[0] != '\0') {
        TraceFile = fopen(MS2TracePath, "w");
    }
    return 0;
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
                Trace("tick=%d skip rule=%s reason=%s", State.tick, rule.name.c_str(), reason);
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
        Trace("tick=%d fired rule=%s", State.tick, rule.name.c_str());
        for (size_t a = 0; a < rule.actions.size(); ++a) {
            String skipReason;
            bool ok = ExecuteAction(rule, rule.actions[a], skipReason);
            String entry = ActionEntry(rule.actions[a]);
            if (ok) {
                Trace("tick=%d action rule=%s entry=%s result=ok", State.tick, rule.name.c_str(), entry.c_str());
            } else {
                Trace("tick=%d action rule=%s entry=%s result=skipped reason=%s", State.tick, rule.name.c_str(),
                      entry.c_str(), skipReason.c_str());
            }
        }
        rule.firedEver = true;
        if (rule.fireOnce) {
            rule.armed = false;
        } else {
            rule.cooldownRemaining = TicksFromSeconds(rule.cooldownSeconds);
        }
    }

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
    FlushPresentation();
    if (TraceFile != NULL) {
        fflush(TraceFile);
    }
}

void MS2_Finish_Scripted_Run(int exitCode)
{
    CloseTrace();
    fflush(NULL);
    exit(exitCode);
}
