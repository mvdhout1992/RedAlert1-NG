#ifndef CLASSIC_SETTINGS_H
#define CLASSIC_SETTINGS_H

#include "ini.h"
#include <cstdio>
#include <cstring>
#include <stddef.h>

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


/*
** P018: Spectator live statistics helpers shared by the game and the focused tests.
** The classic compact panel stays the default; the cards and per-type views are
** opt-in local options and statistics entries skip spectator houses.
*/
enum ClassicSpectatorView {
    CLASSIC_SPECTATOR_COMPACT = 0,
    CLASSIC_SPECTATOR_CARDS = 1,
    CLASSIC_SPECTATOR_TYPES = 2
};

inline ClassicSpectatorView Classic_Spectator_View(bool spectator_cards, bool spectator_types)
{
    if (spectator_cards) {
        return CLASSIC_SPECTATOR_CARDS;
    }
    if (spectator_types) {
        return CLASSIC_SPECTATOR_TYPES;
    }
    return CLASSIC_SPECTATOR_COMPACT;
}

inline bool Classic_Spectator_Stat_Entry(bool house_exists, bool house_is_spectator)
{
    return house_exists && !house_is_spectator;
}

// Category order for the statistics breakdown: Vehicle/Infantry/Building/Aircraft.
enum ClassicSpectatorCategory {
    CLASSIC_SPECTATOR_VEHICLE = 0,
    CLASSIC_SPECTATOR_INFANTRY = 1,
    CLASSIC_SPECTATOR_BUILDING = 2,
    CLASSIC_SPECTATOR_AIRCRAFT = 3,
    CLASSIC_SPECTATOR_CATEGORY_COUNT = 4
};

inline void Classic_Spectator_Category_Line(char* buffer, size_t size, int const counts[CLASSIC_SPECTATOR_CATEGORY_COUNT])
{
    snprintf(buffer, size, "%d/%d/%d/%d", counts[0], counts[1], counts[2], counts[3]);
}

/*
** P084: Extra color ramps are replacements for the existing White and Bright Green
** ramps, not new color numbers. Returns 0 for the classic ramp, 1 for True Gray and
** 2 for Dirty Green; with the option off every color keeps its classic ramp.
*/
inline int Classic_Extra_Color_Ramp(int row, bool extra, int white_row, int bright_green_row)
{
    if (extra) {
        if (row == white_row) {
            return 1;
        }
        if (row == bright_green_row) {
            return 2;
        }
    }
    return 0;
}

// Returns the replacement color number for a named extra color, or -1 when the option is
// off or the name is unknown.
inline int Classic_Extra_Color_Name(int white_color, int bright_green_color, bool extra, char const* name)
{
    if (!extra || name == NULL) {
        return -1;
    }
    if (!stricmp(name, "TrueGray") || !stricmp(name, "True Gray") || !stricmp(name, "TrueGrey") || !stricmp(name, "True Grey")) {
        return white_color;
    }
    if (!stricmp(name, "DirtyGreen") || !stricmp(name, "Dirty Green")) {
        return bright_green_color;
    }
    return -1;
}

#endif
