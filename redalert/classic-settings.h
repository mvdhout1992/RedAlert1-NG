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

/*
** P052: UseNewBuildingAI decision helpers. The extra structures (service depot,
** missile silo, Iron Curtain, Chronosphere) are only considered when the option is
** on and only when the house owns none; Can_Build() still decides ownership,
** prerequisites and tech level. Only a service depot is high urgency, and only
** while the house is threatened or attacked; every other case is medium urgency.
*/
enum ClassicAiUrgency {
    CLASSIC_AI_URGENCY_NONE = 0,
    CLASSIC_AI_URGENCY_MEDIUM = 2,
    CLASSIC_AI_URGENCY_HIGH = 3
};

inline bool Classic_AI_Extra_Structure_Choice(bool use_new_building_ai, int quantity, bool can_build, bool affordable, bool power_ok)
{
    return use_new_building_ai && quantity == 0 && can_build && affordable && power_ok;
}

inline int Classic_AI_Extra_Structure_Urgency(bool use_new_building_ai, bool is_repair_depot, bool threatened_or_attacked)
{
    if (!use_new_building_ai) {
        return CLASSIC_AI_URGENCY_NONE;
    }
    if (is_repair_depot && threatened_or_attacked) {
        return CLASSIC_AI_URGENCY_HIGH;
    }
    return CLASSIC_AI_URGENCY_MEDIUM;
}

/*
** P039: Computer production in missions. All helpers preserve the classic result
** when both keys are off.
*/
inline bool Classic_AI_Can_Build_Everything(bool is_human, bool solo, bool obey_prerequisites, bool fix_production_iq)
{
    return !is_human && solo && !obey_prerequisites && !fix_production_iq;
}

inline bool Classic_AI_Base_Building_From_IQ(bool is_human, bool is_base_building, bool iq_high_enough, bool solo, bool fix_production_iq)
{
    return !is_human && (is_base_building || (iq_high_enough && !(fix_production_iq && solo)));
}

// Selling, raising money and power toggle strategies are disabled for the computer
// in solo missions when FixAIProductionIQ is on.
inline bool Classic_AI_Strategy_Allowed(bool fix_production_iq, bool solo, bool is_sell_or_power_strategy)
{
    return !(fix_production_iq && solo && is_sell_or_power_strategy);
}

// A scripted base plan wins outright in solo missions when FixAIProductionIQ is on.
inline bool Classic_AI_Scripted_Plan_Authoritative(bool fix_production_iq, bool solo, bool plan_has_node)
{
    return fix_production_iq && solo && plan_has_node;
}

#endif
