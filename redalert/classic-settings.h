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

// P007: TechcenterBugFix is the canonical spelling; UseLiveBuildingPrerequisites is
// kept as an alias. The canonical key takes precedence when both are present.
inline bool Classic_Techcenter_Bug_Fix(INIClass const& ini, char const* general_section, bool defvalue)
{
    if (ini.Is_Present(general_section, "TechcenterBugFix")) {
        return ini.Get_Bool(general_section, "TechcenterBugFix", defvalue);
    }
    if (ini.Is_Present(general_section, "UseLiveBuildingPrerequisites")) {
        return ini.Get_Bool(general_section, "UseLiveBuildingPrerequisites", defvalue);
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

// P084 local house remaps: select the True Gray or Dirty Green table by house ID.
// Returns 1 for True Gray, 2 for Dirty Green and 0 for the classic remap. Negative house
// IDs never match; if both options name the same house, True Gray wins.
inline int Classic_Extra_Color_House(int house_id, int true_gray_house, int dirty_green_house)
{
    if (house_id < 0) {
        return 0;
    }
    if (house_id == true_gray_house) {
        return 1;
    }
    if (house_id == dirty_green_house) {
        return 2;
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

/*
** P071: Helicarrier targeting. A weaponless hunting ship retreats unless the opt-in
** key keeps loaded computer carriers hunting. Buildings are only considered when
** HelicarriersFindBuildings is also on; otherwise the juicy field target helper runs.
** Both keys default off, preserving classic behaviour.
*/
inline bool Classic_Carrier_Hunt_Retreat(bool mission_hunt, bool weapon_equipped, bool find_targets, bool is_carrier, bool has_helicopters)
{
    return mission_hunt && !weapon_equipped && !(find_targets && is_carrier && has_helicopters);
}

inline bool Classic_Carrier_Hunt_Acquire(bool find_targets, bool is_carrier, bool is_human, bool has_helicopters, bool mission_hunt, bool target_legal)
{
    return find_targets && is_carrier && !is_human && has_helicopters && mission_hunt && !target_legal;
}

inline bool Classic_Carrier_Acquire_Buildings(bool find_buildings)
{
    return find_buildings;
}

// With buildings enabled and a legal building found, the building class wins;
// otherwise the juicy field target helper is the fallback class.
inline bool Classic_Carrier_Use_Field_Fallback(bool find_buildings, bool building_legal)
{
    return !(find_buildings && building_legal);
}

/*
** P068: Inaccurate projectile scatter distance before the existing cap and zero floor.
** Classic divides by 16 and subtracts the 64-lepton dead zone; the opt-in path uses the
** clamped divisor/minimum. Random calls remain in the caller so RNG order is unchanged.
*/
inline int Classic_Clamp_Scatter_Divisor(int divisor)
{
    if (divisor < 1) return 1;
    if (divisor > 256) return 256;
    return divisor;
}

inline int Classic_Clamp_Scatter_Minimum(int minimum)
{
    if (minimum < 0) return 0;
    if (minimum > 4096) return 4096;
    return minimum;
}

inline int Classic_Scatter_Distance(bool long_range, int distance, int divisor, int minimum, int cap)
{
    int scatterdist;
    if (long_range) {
        scatterdist = distance / Classic_Clamp_Scatter_Divisor(divisor) - Classic_Clamp_Scatter_Minimum(minimum);
    } else {
        scatterdist = distance / 16 - 0x0040;
    }
    if (scatterdist > cap) scatterdist = cap;
    if (scatterdist < 0) scatterdist = 0;
    return scatterdist;
}

/*
** P069: SeekerGuard gates. Reacquire only with guard on, ammo left, a real non-camera
** weapon and no team; keep attacking only with guard on and ammo left. Ammo and rate
** of fire are never changed.
*/
inline bool Classic_Seeker_Reacquire(bool seeker_guard, int ammo, bool weapon_equipped, bool is_camera, bool in_team)
{
    return seeker_guard && ammo > 0 && weapon_equipped && !is_camera && !in_team;
}

inline bool Classic_Seeker_Keep_Attacking(bool seeker_guard, int ammo)
{
    return seeker_guard && ammo > 0;
}

// Empty, unarmed, camera or team aircraft land to rearm instead of reacquiring.
inline bool Classic_Seeker_Return_To_Base(bool seeker_guard, int ammo, bool weapon_equipped, bool is_camera, bool in_team)
{
    return !Classic_Seeker_Reacquire(seeker_guard, ammo, weapon_equipped, is_camera, in_team);
}


// P058: action 53 secondary color follows the opt-in map option; off keeps classic remap.
inline bool Classic_Secondary_Color_Enabled(bool secondary_action, bool map_option)
{
    return secondary_action && map_option;
}
#endif
