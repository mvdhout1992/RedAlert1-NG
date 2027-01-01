#ifndef CLASSIC_SETTINGS_H
#define CLASSIC_SETTINGS_H

#include "ini.h"

/*
** Classic ports settings helpers shared by the game and the focused tests.
** All helpers preserve classic defaults; the ra-patches spellings are fallbacks only.
*/

// P001: [Expansions] <entry> is the classic switch (default true). ra-patches uses
// [Options] <entry>; accept that spelling only when [Expansions] has no entry.
inline bool Classic_Expansion_Enabled(INIClass const& ini, char const* entry, char const* expansions_section, char const* options_section, bool defvalue)
{
    if (ini.Is_Present(expansions_section, entry)) {
        return ini.Get_Bool(expansions_section, entry, defvalue);
    }
    if (ini.Is_Present(options_section, entry)) {
        return ini.Get_Bool(options_section, entry, defvalue);
    }
    return defvalue;
}

// P007: SouthAdvantageFix is tri-state: absent leaves ranges untouched.
inline bool Classic_South_Advantage_Fix(INIClass const& ini, char const* settings_section, bool& present)
{
    present = ini.Is_Present(settings_section, "SouthAdvantageFix");
    return present && ini.Get_Bool(settings_section, "SouthAdvantageFix", false);
}

// P003/P004: local option booleans, all default off.
struct Classic_LocalOptions {
    bool FrameSkip;
    bool LimitCpuUsage;
    bool ScrollFix;
    bool LowCpuUsageScroll;
};

inline Classic_LocalOptions Classic_Default_Local_Options(void)
{
    Classic_LocalOptions o = {false, false, false, false};
    return o;
}

inline Classic_LocalOptions Classic_Read_Local_Options(INIClass const& ini, char const* section, Classic_LocalOptions current)
{
    current.FrameSkip = ini.Get_Bool(section, "FrameSkip", current.FrameSkip);
    current.LimitCpuUsage = ini.Get_Bool(section, "LimitCpuUsage", current.LimitCpuUsage);
    current.ScrollFix = ini.Get_Bool(section, "ScrollFix", current.ScrollFix);
    current.LowCpuUsageScroll = ini.Get_Bool(section, "LowCpuUsageScroll", current.LowCpuUsageScroll);
    return current;
}

#endif
