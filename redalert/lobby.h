#ifndef LOBBY_H
#define LOBBY_H

#include <stdint.h>
#include <string>

/*
** The settings of a network game that is being set up. The host has the only real copy and sends all of it to the other
** players after every change. They never change their own copy, but ask the host to change it. A lost or late message can
** therefore not leave two players with different settings.
**
** This file doesn't use the rest of the game, so that it can be tested on its own.
*/
enum
{
    LOBBY_SLOTS = 16,
    LOBBY_NAME_MAX = 12,
    LOBBY_COUNTRIES = 8,
    LOBBY_COLORS = 16,
    LOBBY_TEAMS = 4,
    LOBBY_RANDOM = -1, // A country, color or start position that is picked when the game starts.
    LOBBY_NO_TEAM = -1,

    LOBBY_DESCRIPTION_MAX = 44,
    LOBBY_FILENAME_MAX = 13,
    LOBBY_DIGEST_MAX = 32,

    /*
    ** Size of the messages in bytes.
    */
    LOBBY_STATE_SIZE = 411,
    LOBBY_REQUEST_SIZE = 13,
    LOBBY_HELLO_SIZE = 10,
    LOBBY_EXTENSION_BASE_SIZE = 12,
    LOBBY_EXTENSION_SIZE = 14,
    LOBBY_EXTENSION_MAGIC = 0x314C5241,
    LOBBY_EXTENSION_VERSION = 1,
};

enum LobbySlotType
{
    LOBBY_OPEN,
    LOBBY_CLOSED,
    LOBBY_PLAYER,
    LOBBY_AI_EASY,
    LOBBY_AI_NORMAL,
    LOBBY_AI_HARD,
    LOBBY_SLOT_TYPES
};

/*
** Bits of LobbySettings::Options.
*/
enum LobbyOptionType
{
    LOBBY_BASES = 1 << 0,
    LOBBY_ORE_REGENERATES = 1 << 1,
    LOBBY_CRATES = 1 << 2,
    LOBBY_CAPTURE_THE_FLAG = 1 << 3,
    LOBBY_SHROUD_REGROWS = 1 << 4,
    LOBBY_SLOW_UNIT_BUILD = 1 << 5,
    LOBBY_AFTERMATH = 1 << 6,
    LOBBY_RANDOM_START = 1 << 7,
    LOBBY_MCV_UNDEPLOY = 1 << 8,
    LOBBY_FIX_KNOWN_BUGS = 1 << 9,
    LOBBY_ALLOW_AI_ALLIANCES = 1 << 10,
    LOBBY_ALLY_REVEAL = 1 << 11,
    LOBBY_BUILD_OFF_ALLY = 1 << 12,
    LOBBY_AFTERMATH_FAST_BUILD = 1 << 13,
    LOBBY_PARABOMBS = 1 << 14,
    LOBBY_SHORT_GAME = 1 << 15,
    LOBBY_FORCED_ALLIANCES = 1 << 16,
    LOBBY_ALL_OPTIONS = (1 << 17) - 1
};

/*
** Negotiated extensions of the lobby protocol. Features are a bit field so that
** later additions, such as extra colors, only need new bits and fields.
*/
enum LobbyFeatureType
{
    LOBBY_FEATURE_AI_DIFFICULTY = 1 << 0,
    LOBBY_FEATURE_EXTRA_COLORS = 1 << 1, // Independent TrueGrayHouse and DirtyGreenHouse slot assignments.
    LOBBY_FEATURES_KNOWN = (1 << 2) - 1,
    LOBBY_FEATURES_SUPPORTED = LOBBY_FEATURES_KNOWN
};

/*
** One row of the lobby. The host is always the first one.
*/
struct LobbySlot
{
    LobbySlot();

    bool Is_Computer() const
    {
        return Type >= LOBBY_AI_EASY;
    }

    char Name[LOBBY_NAME_MAX]; // Only for players.
    int Type;
    int Country;
    int Color; // Never random for players.
    int Start; // Waypoint to start at.
    int Team;
    bool IsReady;

    /*
    ** Only the host knows these.
    */
    uint32_t Confirmed;   // The last revision this player confirmed, or zero.
    uint32_t LastRequest; // Sequence of the last request of this player, or zero.
};

/*
** Everything that isn't about a single player.
*/
struct LobbySettings
{
    LobbySettings();

    char Description[LOBBY_DESCRIPTION_MAX]; // Name of the map.
    char Filename[LOBBY_FILENAME_MAX];       // File name of the map on the computer of the host.
    char Digest[LOBBY_DIGEST_MAX];           // Identifies the map.
    uint32_t FileLength;
    bool IsOfficial;
    unsigned Starts; // Bit field of the waypoints that players can start at.
    uint32_t Seed;
    uint32_t Credits;
    unsigned Options;
    uint32_t Special; // SpecialClass of the host.
    uint32_t Version; // The version number that all players have in common.
    int TechLevel;
    int UnitCount;
    int GameSpeed;
    int AIDifficulty; // Classic value 2 unless the host negotiated the extension.
    int TrueGrayHouse; // Lobby slot 0..LOBBY_SLOTS-1 shown in True Gray, or -1 for off.
    int DirtyGreenHouse; // Lobby slot 0..LOBBY_SLOTS-1 shown in Dirty Green, or -1 for off.
};

/*
** What a player asks the host for. It also tells the host which revision of the lobby the player has.
*/
struct LobbyRequest
{
    LobbyRequest();

    void Write(unsigned char* data) const;
    bool Read(unsigned char const* data, int size);

    uint32_t Revision;
    uint32_t Sequence; // Goes up with every request, because messages can arrive in another order.
    bool IsReady;
    bool IsChange; // Does the player want the values below?
    int Country;
    int Color;
    int Start;
    int Team;
};

/*
** What a player tells the host about the extensions it supports, and which
** extended lobby revision it has applied.
*/
struct LobbyHello
{
    LobbyHello();

    void Write(unsigned char* data) const;
    bool Read(unsigned char const* data, int size);

    unsigned char Features;
    uint32_t AppliedRevision;
};

class LobbyClass
{
public:
    enum ReadResult
    {
        READ_INVALID, // Damaged, so nothing changed.
        READ_OLD,     // Older than the current state, so nothing changed.
        READ_OK
    };

    LobbyClass();

    /*
    ** Forgets everything. The revisions keep going up, so that a late message of the previous lobby is never taken for one
    ** of the next.
    */
    void Clear();

    /*
    ** Starts a new lobby with the host as the only player.
    */
    void Host_Game(char const* name, int country, int color, int max_players);

    /*
    ** Changes the map and the options. All players have to be ready again if anything is different.
    */
    void Set_Settings(LobbySettings const& settings);

    LobbySettings const& Settings() const
    {
        return Current;
    }

    /*
    ** Puts a player in the first open slot. The player gets the first free color if someone else has the wanted one.
    ** Returns the slot, or -1 if there is no room.
    */
    int Add_Player(char const* name, int country, int color);
    void Remove_Player(char const* name);

    /*
    ** Opens or closes a slot, or gives it to a computer player. Returns false for the slot of the host.
    */
    bool Set_Slot_Type(int index, LobbySlotType type);

    /*
    ** Fills open slots with computer players, or opens slots again, until there are this many.
    */
    void Set_Computer_Players(int count, LobbySlotType type);

    /*
    ** Gives a player or computer player other values. Those that aren't possible are ignored.
    */
    void Change_Slot(int index, int country, int color, int start, int team);

    /*
    ** Does what a player asks for. Returns false if the request is damaged, late or from someone else.
    */
    bool Apply_Request(char const* name, LobbyRequest const& request);

    /*
    ** Name of the first player who isn't ready or doesn't have the latest revision yet, or NULL if the game can start.
    */
    char const* Waiting_For() const;

    /*
    ** Does this player have the latest revision?
    */
    bool Is_Up_To_Date(char const* name) const;

    /*
    ** The message with the whole lobby.
    */
    void Write_State(unsigned char* data) const;
    ReadResult Read_State(unsigned char const* data, int size);

    /*
    ** Extension values for the current revision. They travel in their own
    ** message so that the classic state and packet size stay unchanged.
    */
    int Write_Extension(unsigned char* data) const;
    bool Apply_Extension(unsigned char const* data, int size);

    /*
    ** Slot of a player, or -1.
    */
    int Find_Player(char const* name) const;
    int Player_Count() const;
    int Computer_Count() const;

    LobbySlot const& Slot(int index) const
    {
        return Slots[index];
    }

    uint32_t Get_Revision() const
    {
        return Revision;
    }

    uint32_t Get_Applied_Extension() const
    {
        return AppliedExtension;
    }

    bool Has_Extra_Colors() const
    {
        return Current.TrueGrayHouse >= 0 || Current.DirtyGreenHouse >= 0;
    }

    bool Has_Extension() const
    {
        return Current.AIDifficulty != 2 || Has_Extra_Colors();
    }

    /*
    ** Features a guest has to announce before the host may start the game.
    */
    unsigned Required_Features() const
    {
        unsigned features = Has_Extension() ? LOBBY_FEATURE_AI_DIFFICULTY : 0;
        if (Has_Extra_Colors()) {
            features |= LOBBY_FEATURE_EXTRA_COLORS;
        }
        return features;
    }

    bool Is_Extended() const
    {
        return Extended;
    }

    /*
    ** Do these lobbies have the same map, options and number of computer players?
    */
    bool Has_Same_Settings(LobbyClass const& other) const;

    /*
    ** Country that a slot plays as. Every computer picks the same one if it is random.
    */
    int Country_Of(int index) const;

    /*
    ** The slots in the order in which they get their houses: players by color, and then the computer players. Returns the
    ** number of them.
    */
    int House_Order(int* order) const;

    /*
    ** Describes the game like SPAWN.INI does, for SpawnerClass. "name" is the player of this computer, and "filename" the
    ** file name of the map on it. "ai_difficulty" is the AIDifficulty value, clamped to 0..2; it defaults to 2.
    */
    std::string Spawn_Settings(char const* name, char const* filename, int ai_difficulty = 2) const;

private:
    void Bump();
    bool Is_Valid() const;
    unsigned Hash(unsigned value) const;
    void Resolve_Colors(int* colors) const;

    uint32_t Revision;         // Goes up with every change. Zero without a lobby.
    uint32_t SettingsRevision; // When the settings last changed. Only the host knows it.
    uint32_t AppliedExtension; // Revision of the extension values in Current.
    bool Extended;
    LobbySettings Current;
    LobbySlot Slots[LOBBY_SLOTS];
};

extern LobbyClass Lobby;

#endif
