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

int main()
{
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
    if (failures) {
        std::printf("%d failures\n", failures);
        return 1;
    }
    std::printf("classicsettings: all checks passed\n");
    return 0;
}
