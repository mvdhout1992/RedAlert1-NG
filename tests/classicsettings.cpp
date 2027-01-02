#include "../redalert/classic-settings.h"
#include <cstdio>

static int failures = 0;

static void Check(bool actual, bool expected, const char* name)
{
    if (actual != expected) {
        std::printf("FAIL %s: got %d expected %d\n", name, actual ? 1 : 0, expected ? 1 : 0);
        failures++;
    }
}

static void CheckInt(int actual, int expected, const char* name)
{
    if (actual != expected) {
        std::printf("FAIL %s: got %d expected %d\n", name, actual, expected);
        failures++;
    }
}

static void TestSpectatorAndColors()
{
    // P018: classic compact panel is the default; each extra view is opt-in; cards win.
    CheckInt(Classic_Spectator_View(false, false), CLASSIC_SPECTATOR_COMPACT, "stats default compact");
    CheckInt(Classic_Spectator_View(false, true), CLASSIC_SPECTATOR_TYPES, "stats types on");
    CheckInt(Classic_Spectator_View(true, false), CLASSIC_SPECTATOR_CARDS, "stats cards on");
    CheckInt(Classic_Spectator_View(true, true), CLASSIC_SPECTATOR_CARDS, "stats cards precedence");
    // Spectator houses are skipped in the statistics list; existing players are kept.
    Check(Classic_Spectator_Stat_Entry(true, false), true, "stats player listed");
    Check(Classic_Spectator_Stat_Entry(true, true), false, "stats spectator skipped");
    Check(Classic_Spectator_Stat_Entry(false, false), false, "stats missing house");
    // Breakdown order is Vehicle/Infantry/Building/Aircraft for owned and killed counts.
    {
        int const owned[CLASSIC_SPECTATOR_CATEGORY_COUNT] = {1, 2, 3, 4};
        int const killed[CLASSIC_SPECTATOR_CATEGORY_COUNT] = {5, 6, 7, 8};
        char line[64];
        Classic_Spectator_Category_Line(line, sizeof(line), owned);
        Check(strcmp(line, "1/2/3/4") == 0, true, "stats owned breakdown order");
        Classic_Spectator_Category_Line(line, sizeof(line), killed);
        Check(strcmp(line, "5/6/7/8") == 0, true, "stats killed breakdown order");
    }
    // P084: extra ramps replace only White and Bright Green, and only when enabled.
    int const white = 0;
    int const bright_green = 3;
    for (int row = 0; row < 8; row++) {
        CheckInt(Classic_Extra_Color_Ramp(row, false, white, bright_green), 0, "ramp classic off");
        int const expected = row == white ? 1 : (row == bright_green ? 2 : 0);
        CheckInt(Classic_Extra_Color_Ramp(row, true, white, bright_green), expected, "ramp extra on");
    }
    // Color names from scenario/house INI apply only with ExtraMapColors enabled.
    CheckInt(Classic_Extra_Color_Name(white, bright_green, false, "TrueGray"), -1, "name off TrueGray");
    CheckInt(Classic_Extra_Color_Name(white, bright_green, false, "Dirty Green"), -1, "name off DirtyGreen");
    CheckInt(Classic_Extra_Color_Name(white, bright_green, true, "TrueGray"), white, "name TrueGray");
    CheckInt(Classic_Extra_Color_Name(white, bright_green, true, "True Grey"), white, "name True Grey");
    CheckInt(Classic_Extra_Color_Name(white, bright_green, true, "TrueGrey"), white, "name TrueGrey");
    CheckInt(Classic_Extra_Color_Name(white, bright_green, true, "DirtyGreen"), bright_green, "name DirtyGreen");
    CheckInt(Classic_Extra_Color_Name(white, bright_green, true, "Dirty Green"), bright_green, "name Dirty Green");
    CheckInt(Classic_Extra_Color_Name(white, bright_green, true, "Red"), -1, "name unknown");
    // P084 local house remaps: disabled until configured, conflict resolves to True Gray.
    CheckInt(Classic_Extra_Color_House(0, -1, -1), 0, "house remap disabled");
    CheckInt(Classic_Extra_Color_House(0, 1, 2), 0, "house remap other");
    CheckInt(Classic_Extra_Color_House(1, 1, 2), 1, "house remap true gray");
    CheckInt(Classic_Extra_Color_House(2, 1, 2), 2, "house remap dirty green");
    CheckInt(Classic_Extra_Color_House(-1, -1, -1), 0, "house remap negative disabled");
    CheckInt(Classic_Extra_Color_House(-1, -1, 2), 0, "house remap negative never dirty green");
    CheckInt(Classic_Extra_Color_House(2, 2, 2), 1, "house remap conflict true gray wins");
}

static void TestNewBuildingAI()
{
    // P052: option off keeps the classic planner; each extra structure is independent.
    for (int type = 0; type < 4; type++) {
        Check(Classic_AI_Extra_Structure_Choice(false, 0, true, true, true), false, "new building off");
        Check(Classic_AI_Extra_Structure_Choice(true, 0, true, true, true), true, "new building on");
        Check(Classic_AI_Extra_Structure_Choice(true, 1, true, true, true), false, "new building already owned");
        Check(Classic_AI_Extra_Structure_Choice(true, 0, false, true, true), false, "new building prerequisite");
        Check(Classic_AI_Extra_Structure_Choice(true, 0, true, false, true), false, "new building unaffordable");
        Check(Classic_AI_Extra_Structure_Choice(true, 0, true, true, false), false, "new building low power");
    }
    // Repair depot urgency: high only when on and threatened or attacked.
    CheckInt(Classic_AI_Extra_Structure_Urgency(false, true, true), CLASSIC_AI_URGENCY_NONE, "repair off threatened");
    CheckInt(Classic_AI_Extra_Structure_Urgency(true, true, true), CLASSIC_AI_URGENCY_HIGH, "repair on threatened");
    CheckInt(Classic_AI_Extra_Structure_Urgency(true, true, false), CLASSIC_AI_URGENCY_MEDIUM, "repair on calm");
    CheckInt(Classic_AI_Extra_Structure_Urgency(true, false, true), CLASSIC_AI_URGENCY_MEDIUM, "other structure threatened");
    CheckInt(Classic_AI_Extra_Structure_Urgency(false, false, false), CLASSIC_AI_URGENCY_NONE, "other structure off");
}

static void TestMissionProduction()
{
    // P039: classic computer can build everything in solo; either key restores gates.
    Check(Classic_AI_Can_Build_Everything(false, true, false, false), true, "classic solo shortcut");
    Check(Classic_AI_Can_Build_Everything(false, true, true, false), false, "prereq key closes shortcut");
    Check(Classic_AI_Can_Build_Everything(false, true, false, true), false, "iq key closes shortcut");
    Check(Classic_AI_Can_Build_Everything(true, true, false, false), false, "human never shortcuts");
    Check(Classic_AI_Can_Build_Everything(false, false, false, false), false, "multiplayer no shortcut");
    // IQ production gate: FixAIProductionIQ stops solo auto base building from IQ only.
    Check(Classic_AI_Base_Building_From_IQ(false, false, true, true, false), true, "classic iq base building");
    Check(Classic_AI_Base_Building_From_IQ(false, true, false, true, true), true, "triggered base building kept");
    Check(Classic_AI_Base_Building_From_IQ(false, false, true, true, true), false, "iq gate off in solo");
    Check(Classic_AI_Base_Building_From_IQ(false, false, true, false, true), true, "multiplayer iq gate kept");
    Check(Classic_AI_Base_Building_From_IQ(true, false, true, true, false), false, "human never base builds");
    // Selling: expert strategies cannot sell or toggle power in solo with the key on.
    Check(Classic_AI_Strategy_Allowed(false, true, true), true, "classic sell allowed");
    Check(Classic_AI_Strategy_Allowed(true, true, true), false, "sell blocked in solo");
    Check(Classic_AI_Strategy_Allowed(true, true, false), true, "attack still allowed");
    Check(Classic_AI_Strategy_Allowed(true, false, true), true, "multiplayer sell allowed");
    // Scripted plan is authoritative in solo only with the key on and a plan node present.
    Check(Classic_AI_Scripted_Plan_Authoritative(false, true, true), false, "classic plan not authoritative");
    Check(Classic_AI_Scripted_Plan_Authoritative(true, true, true), true, "plan authoritative");
    Check(Classic_AI_Scripted_Plan_Authoritative(true, true, false), false, "no plan node");
    Check(Classic_AI_Scripted_Plan_Authoritative(true, false, true), false, "multiplayer plan not authoritative");
}


static void TestCarriersScatterSeeker()
{
    // P071: both carrier keys and both target classes.
    Check(Classic_Carrier_Hunt_Retreat(true, false, false, true, true), true, "carrier retreat keys off");
    Check(Classic_Carrier_Hunt_Retreat(true, false, true, true, true), false, "carrier hunt loaded");
    Check(Classic_Carrier_Hunt_Retreat(true, false, true, false, true), true, "carrier key non-carrier");
    Check(Classic_Carrier_Hunt_Retreat(true, false, true, true, false), true, "carrier key empty");
    Check(Classic_Carrier_Hunt_Retreat(true, true, false, true, true), false, "carrier armed no retreat");

    Check(Classic_Carrier_Hunt_Acquire(false, true, false, true, true, false), false, "carrier acquire off");
    Check(Classic_Carrier_Hunt_Acquire(true, true, false, true, true, false), true, "carrier acquire on");
    Check(Classic_Carrier_Hunt_Acquire(true, false, false, true, true, false), false, "carrier acquire non-carrier");
    Check(Classic_Carrier_Hunt_Acquire(true, true, true, true, true, false), false, "carrier acquire human");
    Check(Classic_Carrier_Hunt_Acquire(true, true, false, false, true, false), false, "carrier acquire empty");
    Check(Classic_Carrier_Hunt_Acquire(true, true, false, true, false, false), false, "carrier acquire not hunt");
    Check(Classic_Carrier_Hunt_Acquire(true, true, false, true, true, true), false, "carrier acquire has target");

    Check(Classic_Carrier_Acquire_Buildings(false), false, "carrier buildings off");
    Check(Classic_Carrier_Acquire_Buildings(true), true, "carrier buildings on");
    Check(Classic_Carrier_Use_Field_Fallback(false, true), true, "carrier class field only");
    Check(Classic_Carrier_Use_Field_Fallback(true, true), false, "carrier class building wins");
    Check(Classic_Carrier_Use_Field_Fallback(true, false), true, "carrier class field fallback");

    // P068: short, long and clamped scatter distances.
    CheckInt(Classic_Scatter_Distance(false, 3200, 16, 0, 1000), 136, "scatter classic mid");
    CheckInt(Classic_Scatter_Distance(false, 512, 16, 0, 1000), 0, "scatter classic short floor");
    CheckInt(Classic_Scatter_Distance(false, 3200, 16, 0, 50), 50, "scatter classic cap");
    CheckInt(Classic_Scatter_Distance(true, 1600, 16, 0, 1000), 100, "scatter long default");
    CheckInt(Classic_Scatter_Distance(true, 1600, 32, 0, 1000), 50, "scatter long divisor");
    CheckInt(Classic_Scatter_Distance(true, 1600, 16, 40, 1000), 60, "scatter long minimum");
    CheckInt(Classic_Scatter_Distance(true, 1600, 16, 20, 50), 50, "scatter long cap");
    CheckInt(Classic_Scatter_Distance(true, 1600, 16, 500, 1000), 0, "scatter long floor");
    CheckInt(Classic_Scatter_Distance(true, 1600, 0, -5, 4096), 1600, "scatter divisor min clamp");
    CheckInt(Classic_Scatter_Distance(true, 1600, 300, 0, 4096), 6, "scatter divisor max clamp");
    CheckInt(Classic_Scatter_Distance(true, 1600, 16, 99999, 4096), 0, "scatter minimum max clamp");
    CheckInt(Classic_Clamp_Scatter_Divisor(0), 1, "clamp divisor low");
    CheckInt(Classic_Clamp_Scatter_Divisor(999), 256, "clamp divisor high");
    CheckInt(Classic_Clamp_Scatter_Minimum(-1), 0, "clamp minimum low");
    CheckInt(Classic_Clamp_Scatter_Minimum(5000), 4096, "clamp minimum high");

    // P069: helicopter ammo, RTB and gates.
    Check(Classic_Seeker_Reacquire(true, 1, true, false, false), true, "seeker reacquire eligible");
    Check(Classic_Seeker_Reacquire(false, 1, true, false, false), false, "seeker gate off");
    Check(Classic_Seeker_Reacquire(true, 0, true, false, false), false, "seeker no ammo");
    Check(Classic_Seeker_Reacquire(true, 1, false, false, false), false, "seeker unarmed");
    Check(Classic_Seeker_Reacquire(true, 1, true, true, false), false, "seeker camera");
    Check(Classic_Seeker_Reacquire(true, 1, true, false, true), false, "seeker team");
    Check(Classic_Seeker_Keep_Attacking(true, 1), true, "seeker keep attacking");
    Check(Classic_Seeker_Keep_Attacking(true, 0), false, "seeker keep empty");
    Check(Classic_Seeker_Keep_Attacking(false, 1), false, "seeker keep off");
    Check(Classic_Seeker_Return_To_Base(true, 1, true, false, false), false, "seeker no rtb eligible");
    Check(Classic_Seeker_Return_To_Base(true, 0, true, false, false), true, "seeker rtb ammo");
    Check(Classic_Seeker_Return_To_Base(true, 1, false, false, false), true, "seeker rtb unarmed");
    Check(Classic_Seeker_Return_To_Base(true, 1, true, true, false), true, "seeker rtb camera");
    Check(Classic_Seeker_Return_To_Base(true, 1, true, false, true), true, "seeker rtb team");
    Check(Classic_Seeker_Return_To_Base(false, 1, true, false, false), true, "seeker rtb guard off");
}

static void TestMapTriggerActions()
{
    // P058: action 53 secondary color follows the map option; off keeps classic remap color.
    Check(Classic_Secondary_Color_Enabled(true, false), false, "action 53 option off");
    Check(Classic_Secondary_Color_Enabled(true, true), true, "action 53 option on");
    Check(Classic_Secondary_Color_Enabled(false, true), false, "primary color unaffected");
}

int main()

{
    TestSpectatorAndColors();
    // P001: expansion switches, absent -> classic default true.
    {
        INIClass ini;
        Check(Classic_Expansion_Enabled(ini, "CounterstrikeEnabled", "Expansions", "Options", true), true, "cs absent");
        Check(Classic_Expansion_Enabled(ini, "AftermathEnabled", "Expansions", "Options", true), true, "am absent");
        ini.Put_Bool("Options", "CounterstrikeEnabled", false);
        ini.Put_Bool("Options", "AftermathEnabled", false);
        Check(Classic_Expansion_Enabled(ini, "CounterstrikeEnabled", "Expansions", "Options", true), false, "cs alias");
        Check(Classic_Expansion_Enabled(ini, "AftermathEnabled", "Expansions", "Options", true), false, "am alias");
        ini.Put_Bool("Expansions", "CounterstrikeEnabled", true);
        ini.Put_Bool("Expansions", "AftermathEnabled", true);
        Check(Classic_Expansion_Enabled(ini, "CounterstrikeEnabled", "Expansions", "Options", true), true, "cs expansions wins");
        Check(Classic_Expansion_Enabled(ini, "AftermathEnabled", "Expansions", "Options", true), true, "am expansions wins");
    }
    // P001: a present [Expansions] entry wins over the [Options] alias, either value.
    {
        INIClass ini;
        ini.Put_Bool("Options", "CounterstrikeEnabled", true);
        ini.Put_Bool("Options", "AftermathEnabled", true);
        ini.Put_Bool("Expansions", "CounterstrikeEnabled", false);
        ini.Put_Bool("Expansions", "AftermathEnabled", false);
        Check(Classic_Expansion_Enabled(ini, "CounterstrikeEnabled", "Expansions", "Options", true), false, "cs expansions false wins");
        Check(Classic_Expansion_Enabled(ini, "AftermathEnabled", "Expansions", "Options", true), false, "am expansions false wins");
    }
    // P007: TechcenterBugFix canonical, alias fallback, canonical precedence.
    {
        INIClass ini;
        Check(Classic_Techcenter_Bug_Fix(ini, "General", false), false, "tech default off");
        ini.Put_Bool("General", "UseLiveBuildingPrerequisites", true);
        Check(Classic_Techcenter_Bug_Fix(ini, "General", false), true, "tech alias fallback");
        ini.Put_Bool("General", "TechcenterBugFix", false);
        Check(Classic_Techcenter_Bug_Fix(ini, "General", true), false, "tech canonical false wins");
        ini.Put_Bool("General", "UseLiveBuildingPrerequisites", false);
        ini.Put_Bool("General", "TechcenterBugFix", true);
        Check(Classic_Techcenter_Bug_Fix(ini, "General", false), true, "tech canonical true wins");
    }
    // P007: SouthAdvantageFix tri-state.
    {
        INIClass ini;
        bool present = true;
        Check(Classic_South_Advantage_Fix(ini, "Settings", present), false, "south absent value");
        Check(!present, true, "south absent flag");
        ini.Put_Bool("Settings", "SouthAdvantageFix", false);
        Check(Classic_South_Advantage_Fix(ini, "Settings", present), false, "south no value");
        Check(present, true, "south no flag");
        ini.Put_Bool("Settings", "SouthAdvantageFix", true);
        Check(Classic_South_Advantage_Fix(ini, "Settings", present), true, "south yes value");
        Check(present, true, "south yes flag");
    }
    // P003/P004: local options default off, parse independently.
    {
        INIClass ini;
        Classic_LocalOptions o = Classic_Read_Local_Options(ini, "Options", Classic_Default_Local_Options());
        Check(o.FrameSkip, false, "framemax off");
        Check(o.LimitCpuUsage, false, "cpu off");
        Check(o.ScrollFix, false, "scrollfix off");
        Check(o.LowCpuUsageScroll, false, "lowcpu off");
        ini.Put_Bool("Options", "FrameSkip", true);
        ini.Put_Bool("Options", "ScrollFix", true);
        o = Classic_Read_Local_Options(ini, "Options", Classic_Default_Local_Options());
        Check(o.FrameSkip, true, "frame skip on");
        Check(o.LimitCpuUsage, false, "cpu still off");
        Check(o.ScrollFix, true, "scrollfix on");
        Check(o.LowCpuUsageScroll, false, "lowcpu still off");
    }

    TestMapTriggerActions();
    TestNewBuildingAI();
    TestMissionProduction();
    TestCarriersScatterSeeker();

    if (failures) {
        std::printf("%d failures\n", failures);
        return 1;
    }
    std::printf("classicsettings: all checks passed\n");
    return 0;
}
