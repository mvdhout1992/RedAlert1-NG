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
    TestNewBuildingAI();
    TestMissionProduction();

    if (failures) {
        std::printf("%d failures\n", failures);
        return 1;
    }
    std::printf("classicsettings: all checks passed\n");
    return 0;
}
