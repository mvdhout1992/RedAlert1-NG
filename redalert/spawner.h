#ifndef SPAWNER_H
#define SPAWNER_H

#include "defines.h"
#include <string>

class HouseClass;
class CCINIClass;

/*
** Lets an external client, such as the CnCNet client, start a game directly. The client describes the game in SPAWN.INI
** and runs the game with the -SPAWN parameter. The menus are skipped and the game exits after the match.
**
** Every setting that affects the simulation must be the same in the SPAWN.INI of all players, or the game goes out of
** sync.
*/
class SpawnerClass
{
public:
    /*
    ** Settings for one of the multiplayer houses. Multi1 is the player with the lowest color, and the computer players
    ** come after the human players.
    */
    struct HouseSettings
    {
        HouseSettings();

        int Color;         // Color to use, or -1 to keep the assigned one.
        int Country;       // Country to act like, or -1 to keep the assigned one.
        int Handicap;      // Difficulty to play at, or -1 to keep the assigned one.
        int StartWaypoint; // Waypoint to start at, or -1 for a random one.
        bool IsSpectator;  // Only watches the game?
        unsigned Allies;   // Bit field of the houses this one is allied with from the start.
    };

    SpawnerClass();

    /*
    ** Call once the game can read files. Turns the spawner on if -SPAWN was given and there is a SPAWN.INI.
    */
    void Init();

    /*
    ** Prepares the session that SPAWN.INI describes. If a saved game was loaded, "gameloaded" is set. Returns false if
    ** the game should exit, either because the match is over or because it can't be started.
    */
    bool Start(bool& gameloaded);

    /*
    ** Returns the contents of SPAWN.INI for a replay, without the IP addresses of the other players.
    */
    std::string Shareable_Settings() const;

    /*
    ** Applies the settings from a replay. Returns false if they aren't valid.
    */
    bool Start_Playback(std::string const& settings);
    void Stop_Playback();

    /*
    ** Applies the settings of the lobby to the network game that is about to start. The players of the session stay as they
    ** are. Returns false if the settings aren't valid.
    */
    bool Start_Lobby(std::string const& settings);

    /*
    ** Stores the settings of a skirmish in a saved game, and applies those of the one that is loaded.
    */
    void Save_Skirmish(Pipe& pipe) const;
    void Load_Skirmish(Straw& straw);

    /*
    ** Call if a saved mission was loaded during a skirmish. Turns off the settings of the skirmish.
    */
    void On_Mission_Loaded();

    /*
    ** Applies the settings of the houses, once the players have been assigned to them.
    */
    void Setup_Houses();

    /*
    ** Call once the houses have their starting locations. Tells whether the AutoAllyWaypoints section of the map allied any
    ** of them.
    */
    void On_Houses_Placed(bool are_allied);

    /*
    ** Writes STATS.DMP, with the results of the match. Only the first call does anything.
    */
    void Write_Statistics();

    /*
    ** Does the game have to keep the counts that the statistics need?
    */
    bool Is_Tracking_Statistics() const;

    /*
    ** Remembers events for the statistics.
    */
    void On_Connection_Lost(HousesType house);
    void On_Out_Of_Sync();

    /*
    ** The rules files to load. The client can supply its own.
    */
    const char* Rules_Filename() const;
    const char* Aftermath_Rules_Filename() const;

    /*
    ** Valid waypoint this house has to start at, or -1 if it gets a random one.
    */
    int Start_Waypoint(HousesType house) const;

    bool Is_Spectator(HousesType house) const;
    bool Has_Spectators() const;

    /*
    ** Can this house see the whole radar map because it no longer takes part in the game?
    */
    bool Has_Observer_Radar(HouseClass const* house) const;

    /*
    ** Can this house place buildings next to the ones of the other house?
    */
    bool Can_Build_Off(HousesType house, HouseClass const* other) const;

    /*
    ** Can this house ally with computer players?
    */
    bool Can_Ally_With_Computer() const;

    /*
    ** Must this player leave the game speed to the host?
    */
    bool Is_Speed_Locked() const;

    /*
    ** Does the base of a player who leaves blow up, instead of going to the computer?
    */
    bool Is_Auto_Resign() const;

    /*
    ** The name to show for a player. QuickMatch games hide them.
    */
    const char* Shown_Name(const char* name) const;

    /*
    ** Can this player send the message, without the name of the receiver?
    */
    bool Can_Send_Chat(const char* text) const;

    const char* Map_Hash() const
    {
        return MapHash;
    }

    /*
    ** Do the computer players keep their alliances, instead of all turning against the human players?
    */
    bool Is_Paranoia_Disabled() const;

    /*
    ** Apply the explicit SouthAdvantageFix setting to the combat rule, remembering the
    ** rule value so Stop_Playback and On_Mission_Loaded can restore it.
    */
    void Apply_South_Advantage_Fix(void);

    /*
    ** Returns 1 for True Gray, 2 for Dirty Green and 0 for the normal remap.
    */
    int Extra_Color_House(int house_id, int true_gray_fallback, int dirty_green_fallback) const;

    bool IsRequested; // Was -SPAWN given?
    bool IsActive;    // Are the settings of the spawner in use?
    bool IsHost;      // Is this player the host of the game?
    bool IsChatMuted; // Allow only a fixed list of messages?
    bool IsIgnoredShortPhrases; // Let ignored peers through only for the original short phrases?

    /*
    ** Was the game set up by a client? It then has its own rules files, timeouts and statistics, and the base of a player
    ** who leaves blows up. A game from the lobby only uses the settings, and otherwise works like any network game.
    */
    bool IsClientGame;

    /*
    ** Gameplay options. All are off when the spawner isn't active.
    */
    bool IsAftermath;              // Enable the Aftermath units?
    bool IsAftermathFastBuild;     // Don't limit the multiple factory bonus with Aftermath units enabled?
    bool IsAllyReveal;             // Share the explored map between allies?
    bool IsBuildOffAlly;           // Allow placing buildings next to the ones of allies?
    bool IsDeadPlayersRadar;       // Give defeated players the radar map?
    bool IsFixAIAlly;              // Allow alliances with computer players?
    bool IsFixRangeExploit;        // Check the range again when infantry fires?
    bool IsForcedAlliances;        // Don't allow alliances to change during the game?
    bool IsNoScreenShake;          // Don't shake the screen?
    bool IsParabombsInMultiplayer; // Allow the parabomb super weapon?
    bool IsQuickMatch;             // Hide names, lock the speed, and don't count ships and aircraft for survival?
    bool IsSuperTeslaFix;          // Do full damage to small buildings when infantry stands on them?
    bool HasSouthAdvantageFix;     // Did SPAWN.INI set SouthAdvantageFix explicitly?
    bool IsSouthAdvantageFix;      // Measure weapon ranges in every direction in spawned games?

private:
    bool Read_Settings(CCINIClass& ini);
    bool Read_Players(CCINIClass& ini);
    bool Check_Players();
    void Read_Houses(CCINIClass& ini);
    bool Start_Network(CCINIClass& ini);
    bool Fail(const char* message) const;
    bool Remove_Player_Addresses(std::string const& path) const;

    int Completion() const;

    HouseSettings const* Settings_For(HousesType house) const;

    std::string File; // The contents of SPAWN.INI.
    HouseSettings Houses[MAX_PLAYERS];
    int HumanCount;       // Number of human players at the start, including spectators.
    int HouseCount;       // Number of human and computer players at the start.
    int TrueGrayHouse;   // House ID from spawn.ini, or -1 for off.
    int DirtyGreenHouse; // House ID from spawn.ini, or -1 for off.
    bool IsStarted;       // Has the match been started already?
    bool IsSinglePlayer;  // Is this a mission instead of a multiplayer game?
    bool HasPresetAllies; // Are there alliances from the start?
    bool IsRemovePlayerAddresses; // Remove Ip= from [OtherN] of SPAWN.INI after reading it?
    bool DidOverrideRangeInEveryDirection; // Did this spawner change the rule value?
    bool SavedRangeInEveryDirection;       // Rule value to restore when the spawner stops.

    /*
    ** Only used for the statistics.
    */
    unsigned GameID;                         // Identifies the match.
    unsigned StartTime;                      // When the match started, in seconds since 1970.
    char MapHash[64];                        // Identifies the map.
    char Names[MAX_PLAYERS][HOUSE_NAME_MAX]; // Names of the human players at the start.
    CELL StartCells[MAX_PLAYERS];            // Where the houses started.
    bool ConnectionsLost[MAX_PLAYERS];       // Did the connection to the player of this house fail?
    bool IsConnectionLost;                   // Did any connection fail?
    bool IsOutOfSync;                        // Did the game go out of sync?
    bool IsStatisticsWritten;                // Has STATS.DMP been written already?
};

extern SpawnerClass Spawner;

#ifdef NETWORKING
class IPXAddressClass;

/*
** Has the client asked to ignore the chat messages from this address?
*/
bool Spawner_Is_Muted(IPXAddressClass& address, const char* text, PlayerColorType senderColor);
#endif

#endif
