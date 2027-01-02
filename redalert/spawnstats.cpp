#include "function.h"
#include "spawner.h"
#include "common/endianness.h"
#include "common/gitinfo.h"
#include "common/internet.h"
#include "common/packet.h"
#include <time.h>

/*
** Writes the results of a spawned game to STATS.DMP, for the client to read. The format is the internet statistics packet
** of the original game, with the fields that the CnCNet patches add to it. The order of the fields and their types match
** those of the patched game too.
*/

/*
** Values of the CMPL field, for games between two human players.
*/
enum CompletionType
{
    COMPLETION_UNKNOWN = -1,
    COMPLETION_CONNECTION_LOST = 0,
    COMPLETION_PLAYER_1_WON = 1,
    COMPLETION_PLAYER_2_WON = 4,

    /*
    ** Added to the values above to tell how the player won.
    */
    COMPLETION_BY_RESIGNATION = 1,
    COMPLETION_BY_DISCONNECTION = 2,
};

extern int GameEndTime;
extern bool GameTimerInUse;

static const char* On_Off(bool value)
{
    return value ? "ON" : "OFF";
}

/*
** Adds the number of the house to the name of a field.
*/
static const char* Field_Name(const char* prefix, int house)
{
    static char name[5];
    sprintf(name, "%s%c", prefix, "123456789ABCDEFG"[house]);
    return name;
}

template <class T> static void Add_Totals(PacketClass& stats, const char* prefix, int house, T& totals)
{
    totals.To_Network_Format();
    stats.Add_Field(Field_Name(prefix, house), (void*)totals.Get_All_Totals(), totals.Get_Unit_Count() * sizeof(int));
    totals.To_PC_Format();
}

/*
** Adds how many objects of each type the house has left.
*/
template <class T, int N>
static void Add_Remaining(PacketClass& stats, const char* prefix, int house, HouseClass const* player, T& heap)
{
    UnitTrackerClass<N> totals;
    for (int i = 0; i < heap.Count(); i++) {
        if (heap.Ptr(i)->House == player) {
            totals.Increment_Unit_Total(heap.Ptr(i)->Class->Type);
        }
    }
    Add_Totals(stats, prefix, house, totals);
}

int SpawnerClass::Completion() const
{
    HouseClass const* players[2] = {NULL, NULL};
    int count = 0;

    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (Names[i][0] != '\0' && !Houses[i].IsSpectator) {
            if (count < 2) {
                players[count] = HouseClass::As_Pointer((HousesType)(HOUSE_MULTI1 + i));
            }
            count++;
        }
    }

    if (count != 2 || players[0] == NULL || players[1] == NULL) {
        return COMPLETION_UNKNOWN;
    }
    if (IsConnectionLost) {
        return COMPLETION_CONNECTION_LOST;
    }

    for (int i = 0; i < 2; i++) {
        HouseClass const* loser = players[1 - i];
        int won = (i == 0) ? COMPLETION_PLAYER_1_WON : COMPLETION_PLAYER_2_WON;

        if (loser->IsResigner) {
            return won + COMPLETION_BY_RESIGNATION;
        }
        if (loser->IsGiverUpper) {
            return won + COMPLETION_BY_DISCONNECTION;
        }
        if (loser->IsDefeated) {
            return won;
        }
    }
    return COMPLETION_UNKNOWN;
}

void SpawnerClass::Write_Statistics()
{
    static const char* const _countries[] = {"SPA", "GRE", "USS", "ENG", "ITA", "GER", "FRA", "TKY"};

    if (!Is_Tracking_Statistics() || IsStatisticsWritten || Session.Play) {
        return;
    }
    IsStatisticsWritten = true;

    /*
    ** The timer keeps running until now if the game ended normally.
    */
    if (GameTimerInUse) {
        Register_Game_End_Time();
    }

    PacketClass stats;
    int seconds = GameEndTime / TIMER_SECOND;

    stats.Add_Field("SDFX", (unsigned char)IsConnectionLost);
    stats.Add_Field("OOSY", (unsigned char)IsOutOfSync);
    stats.Add_Field("IDNO", (unsigned)GameID);
    stats.Add_Field("NUMP", (unsigned)HumanCount);
    stats.Add_Field("REMN", (unsigned)Session.Players.Count());
    stats.Add_Field("CRED", (unsigned)Session.Options.Credits);
    stats.Add_Field("BASE", On_Off(Session.Options.Bases));
    stats.Add_Field("TIBR", On_Off(Session.Options.Tiberium));
    stats.Add_Field("CRAT", On_Off(Session.Options.Goodies));
    stats.Add_Field("AIPL", (unsigned)Session.Options.AIPlayers);
    stats.Add_Field("SHAD", On_Off(Special.IsShadowGrow));
    stats.Add_Field("FLAG", On_Off(Special.IsCaptureTheFlag));
    stats.Add_Field("UNIT", (unsigned)Session.Options.UnitCount);
    stats.Add_Field("MYID", (unsigned)(PlayerPtr->Class->House - HOUSE_MULTI1));
    stats.Add_Field("TECH", (unsigned)BuildLevel);
    stats.Add_Field("HASH", (const char*)MapHash);
    stats.Add_Field("SCEN", (const char*)Scen.Description);
    stats.Add_Field("CMPL", (char)Completion());
    stats.Add_Field("TIME", (int)StartTime);
    stats.Add_Field("DURA", seconds);
    stats.Add_Field("AFPS", seconds > 0 ? (int)Frame / seconds : 0);
    stats.Add_Field("PROC", (char)0);
    stats.Add_Field("MEMO", 0);
    stats.Add_Field("VIDM", 0);
    stats.Add_Field("SPED", (char)Options.GameSpeed);
    stats.Add_Field("VERS", "V3.0");

    /*
    ** The build time counts units of 100 nanoseconds since 1601, with the low half first.
    */
    uint64_t build_time = ((uint64_t)GitCommitTimeStamp + 11644473600ULL) * 10000000ULL;
    uint32_t build_date[2] = {hton32((uint32_t)build_time), hton32((uint32_t)(build_time >> 32))};
    stats.Add_Field("DATE", (void*)build_date, sizeof(build_date));

    for (int i = 0; i < MAX_PLAYERS; i++) {
        HousesType house = (HousesType)(HOUSE_MULTI1 + i);
        HouseClass* player = HouseClass::As_Pointer(house);
        if (player == NULL || Settings_For(house) == NULL) {
            continue;
        }

        /*
        ** Computer players have no name, and count as houses that the computer took over.
        */
        stats.Add_Field(Field_Name("NAM", i), (const char*)Names[i]);
        stats.Add_Field("QUIT", (unsigned char)(player->IsDeparted || strcmp(Names[i], player->IniName) != 0));
        stats.Add_Field(Field_Name("SID", i), _countries[Bound((int)player->ActLike, 0, ARRAY_SIZE(_countries) - 1)]);
        stats.Add_Field(Field_Name("COL", i), (unsigned char)player->RemapColor);
        stats.Add_Field(Field_Name("CRD", i), (int)(player->Credits + player->Tiberium));

        /*
        ** What the house built, has left, and destroyed.
        */
        Add_Totals(stats, "INB", i, player->InfantryTotals);
        Add_Totals(stats, "UNB", i, player->UnitTotals);
        Add_Totals(stats, "PLB", i, player->AircraftTotals);
        Add_Totals(stats, "BLB", i, player->BuildingTotals);
        Add_Totals(stats, "VSB", i, player->VesselTotals);

        Add_Remaining<TFixedIHeapClass<InfantryClass>, INFANTRY_COUNT>(stats, "INL", i, player, Infantry);
        Add_Remaining<TFixedIHeapClass<UnitClass>, UNIT_COUNT>(stats, "UNL", i, player, Units);
        Add_Remaining<TFixedIHeapClass<AircraftClass>, AIRCRAFT_COUNT>(stats, "PLL", i, player, Aircraft);
        Add_Remaining<TFixedIHeapClass<BuildingClass>, STRUCT_COUNT>(stats, "BLL", i, player, Buildings);
        Add_Remaining<TFixedIHeapClass<VesselClass>, VESSEL_COUNT>(stats, "VSL", i, player, Vessels);

        Add_Totals(stats, "INK", i, player->DestroyedInfantry);
        Add_Totals(stats, "UNK", i, player->DestroyedUnits);
        Add_Totals(stats, "PLK", i, player->DestroyedAircraft);
        Add_Totals(stats, "BLK", i, player->DestroyedBuildings);
        Add_Totals(stats, "VSK", i, player->DestroyedVessels);
        Add_Totals(stats, "BLC", i, player->CapturedBuildings);

        stats.Add_Field(Field_Name("ALY", i), player->Get_Allies().First_Houses());
        stats.Add_Field(Field_Name("CON", i), (unsigned)(ConnectionsLost[i] ? 1 : 0));
        stats.Add_Field(Field_Name("RSG", i), (unsigned)(player->IsResigner || player->IsGiverUpper ? 1 : 0));
        stats.Add_Field(Field_Name("SPA", i), (unsigned)StartCells[i]);
        stats.Add_Field(Field_Name("DED", i), (unsigned)(player->IsDefeated ? 1 : 0));
        stats.Add_Field(Field_Name("SPC", i), (unsigned)(Houses[i].IsSpectator ? 1 : 0));

        Add_Totals(stats, "CRA", i, player->TotalCrates);
        stats.Add_Field(Field_Name("HRV", i), (unsigned)player->HarvestedCredits);
    }

    int size = 0;
    char* packet = stats.Create_Comms_Packet(size);
    CCFileClass file("STATS.DMP");
    file.Write(packet, size);
    delete[] packet;
}
