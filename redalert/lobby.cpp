#include "lobby.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

LobbyClass Lobby;

/*
** The last revision of any lobby since the game was started.
*/
static uint32_t LastRevision = 0;

/*
** Revisions and sequences can wrap around.
*/
static bool Is_Newer(uint32_t a, uint32_t b)
{
    return (int32_t)(a - b) > 0;
}

static bool Is_In_Range(int value, int low, int high)
{
    return value >= low && value <= high;
}

static void Copy_String(char* dest, char const* source, size_t size)
{
    size_t length = 0;
    while (length + 1 < size && source[length] != '\0') {
        length++;
    }
    memset(dest, 0, size);
    memcpy(dest, source, length);
}

/*
** Writes values with the lowest byte first, whatever the computer uses.
*/
class LobbyWriter
{
public:
    LobbyWriter(unsigned char* data)
        : Start(data)
        , Data(data)
    {
    }

    void Number(uint32_t value, int size)
    {
        for (int i = 0; i < size; i++) {
            *Data++ = (unsigned char)(value >> (i * 8));
        }
    }

    void String(char const* text, int size)
    {
        memcpy(Data, text, size);
        Data += size;
    }

    int Size() const
    {
        return (int)(Data - Start);
    }

private:
    unsigned char* Start;
    unsigned char* Data;
};

class LobbyReader
{
public:
    LobbyReader(unsigned char const* data)
        : Data(data)
    {
    }

    uint32_t Number(int size)
    {
        uint32_t value = 0;
        for (int i = 0; i < size; i++) {
            value |= (uint32_t)*Data++ << (i * 8);
        }
        return value;
    }

    int Signed()
    {
        return (int8_t)Number(1);
    }

    /*
    ** Everything after the end of the text becomes zero.
    */
    void String(char* text, int size)
    {
        char buffer[LOBBY_DESCRIPTION_MAX];
        memcpy(buffer, Data, size);
        Copy_String(text, buffer, size);
        Data += size;
    }

private:
    unsigned char const* Data;
};

LobbySlot::LobbySlot()
    : Type(LOBBY_OPEN)
    , Country(LOBBY_RANDOM)
    , Color(LOBBY_RANDOM)
    , Start(LOBBY_RANDOM)
    , Team(LOBBY_NO_TEAM)
    , IsReady(false)
    , Confirmed(0)
    , LastRequest(0)
{
    memset(Name, 0, sizeof(Name));
}

LobbySettings::LobbySettings()
    : FileLength(0)
    , IsOfficial(false)
    , Starts(0)
    , Seed(0)
    , Credits(0)
    , Options(0)
    , Special(0)
    , Version(0)
    , TechLevel(0)
    , UnitCount(0)
    , GameSpeed(0)
    , AIDifficulty(2)
    , TrueGrayHouse(-1)
    , DirtyGreenHouse(-1)
{
    memset(Description, 0, sizeof(Description));
    memset(Filename, 0, sizeof(Filename));
    memset(Digest, 0, sizeof(Digest));
}

LobbyRequest::LobbyRequest()
    : Revision(0)
    , Sequence(0)
    , IsReady(false)
    , IsChange(false)
    , Country(LOBBY_RANDOM)
    , Color(LOBBY_RANDOM)
    , Start(LOBBY_RANDOM)
    , Team(LOBBY_NO_TEAM)
{
}

void LobbyRequest::Write(unsigned char* data) const
{
    LobbyWriter writer(data);
    writer.Number(Revision, 4);
    writer.Number(Sequence, 4);
    writer.Number((IsReady ? 1 : 0) | (IsChange ? 2 : 0), 1);
    writer.Number(Country, 1);
    writer.Number(Color, 1);
    writer.Number(Start, 1);
    writer.Number(Team, 1);
    assert(writer.Size() == LOBBY_REQUEST_SIZE);
}

bool LobbyRequest::Read(unsigned char const* data, int size)
{
    if (size != LOBBY_REQUEST_SIZE) {
        return false;
    }

    LobbyReader reader(data);
    Revision = reader.Number(4);
    Sequence = reader.Number(4);
    unsigned const flags = reader.Number(1);
    IsReady = (flags & 1) != 0;
    IsChange = (flags & 2) != 0;
    Country = reader.Signed();
    Color = reader.Signed();
    Start = reader.Signed();
    Team = reader.Signed();

    return flags <= 3 && Sequence != 0 && Is_In_Range(Country, LOBBY_RANDOM, LOBBY_COUNTRIES - 1)
           && Is_In_Range(Color, LOBBY_RANDOM, LOBBY_COLORS - 1) && Is_In_Range(Start, LOBBY_RANDOM, LOBBY_SLOTS - 1)
           && Is_In_Range(Team, LOBBY_NO_TEAM, LOBBY_TEAMS - 1);
}

LobbyHello::LobbyHello()
    : Features(0)
    , AppliedRevision(0)
{
}

void LobbyHello::Write(unsigned char* data) const
{
    LobbyWriter writer(data);
    writer.Number(LOBBY_EXTENSION_MAGIC, 4);
    writer.Number(LOBBY_EXTENSION_VERSION, 1);
    writer.Number(Features, 1);
    writer.Number(AppliedRevision, 4);
    assert(writer.Size() == LOBBY_HELLO_SIZE);
}

bool LobbyHello::Read(unsigned char const* data, int size)
{
    if (size != LOBBY_HELLO_SIZE) {
        return false;
    }
    LobbyReader reader(data);
    uint32_t const magic = reader.Number(4);
    unsigned const version = reader.Number(1);
    Features = (unsigned char)(reader.Number(1) & LOBBY_FEATURES_KNOWN);
    AppliedRevision = reader.Number(4);
    return magic == LOBBY_EXTENSION_MAGIC && version == LOBBY_EXTENSION_VERSION;
}

/*
** Everything the players need to know about the settings.
*/
static void Write_Settings(LobbyWriter& writer, LobbySettings const& settings)
{
    writer.String(settings.Description, sizeof(settings.Description));
    writer.String(settings.Filename, sizeof(settings.Filename));
    writer.String(settings.Digest, sizeof(settings.Digest));
    writer.Number(settings.FileLength, 4);
    writer.Number(settings.IsOfficial, 1);
    writer.Number(settings.Starts, 2);
    writer.Number(settings.Seed, 4);
    writer.Number(settings.Credits, 4);
    writer.Number(settings.Options, 4);
    writer.Number(settings.Special, 4);
    writer.Number(settings.Version, 4);
    writer.Number(settings.TechLevel, 1);
    writer.Number(settings.UnitCount, 1);
    writer.Number(settings.GameSpeed, 1);
}

static void Read_Settings(LobbyReader& reader, LobbySettings& settings)
{
    reader.String(settings.Description, sizeof(settings.Description));
    reader.String(settings.Filename, sizeof(settings.Filename));
    reader.String(settings.Digest, sizeof(settings.Digest));
    settings.FileLength = reader.Number(4);
    settings.IsOfficial = reader.Number(1) != 0;
    settings.Starts = reader.Number(2);
    settings.Seed = reader.Number(4);
    settings.Credits = reader.Number(4);
    settings.Options = reader.Number(4);
    settings.Special = reader.Number(4);
    settings.Version = reader.Number(4);
    settings.TechLevel = reader.Number(1);
    settings.UnitCount = reader.Number(1);
    settings.GameSpeed = reader.Number(1);
}

static bool Are_Same(LobbySettings const& a, LobbySettings const& b)
{
    if (a.AIDifficulty != b.AIDifficulty || a.TrueGrayHouse != b.TrueGrayHouse
        || a.DirtyGreenHouse != b.DirtyGreenHouse) {
        return false;
    }
    unsigned char data[2][LOBBY_STATE_SIZE];
    memset(data, 0, sizeof(data));

    LobbyWriter first(data[0]);
    LobbyWriter second(data[1]);
    Write_Settings(first, a);
    Write_Settings(second, b);
    return memcmp(data[0], data[1], sizeof(data[0])) == 0;
}

LobbyClass::LobbyClass()
    : Revision(0)
    , SettingsRevision(0)
    , AppliedExtension(0)
    , Extended(false)
{
}

void LobbyClass::Clear()
{
    *this = LobbyClass();
}

void LobbyClass::Bump()
{
    LastRevision++;
    if (LastRevision == 0) {
        LastRevision++;
    }
    Revision = LastRevision;
}

void LobbyClass::Host_Game(char const* name, int country, int color, int max_players)
{
    Clear();

    Slots[0].Type = LOBBY_PLAYER;
    Slots[0].Country = country;
    Slots[0].Color = color;
    Slots[0].IsReady = true;
    Copy_String(Slots[0].Name, name, sizeof(Slots[0].Name));

    for (int i = max_players; i < LOBBY_SLOTS; i++) {
        Slots[i].Type = LOBBY_CLOSED;
    }

    Bump();
    SettingsRevision = Revision;
}

void LobbyClass::Set_Settings(LobbySettings const& settings)
{
    LobbySettings value = settings;
    if (!Is_In_Range(value.TrueGrayHouse, -1, LOBBY_SLOTS - 1)) {
        value.TrueGrayHouse = -1;
    }
    if (!Is_In_Range(value.DirtyGreenHouse, -1, LOBBY_SLOTS - 1)) {
        value.DirtyGreenHouse = -1;
    }
    if (Are_Same(value, Current)) {
        return;
    }
    Current = value;

    for (int i = 0; i < LOBBY_SLOTS; i++) {
        if (i != 0) {
            Slots[i].IsReady = false;
        }
        if (Slots[i].Start != LOBBY_RANDOM && (Current.Starts & (1u << Slots[i].Start)) == 0) {
            Slots[i].Start = LOBBY_RANDOM;
        }
    }

    Bump();
    SettingsRevision = Revision;
}

int LobbyClass::Add_Player(char const* name, int country, int color)
{
    int index = 1;
    while (index < LOBBY_SLOTS && Slots[index].Type != LOBBY_OPEN) {
        index++;
    }
    if (index == LOBBY_SLOTS || name[0] == '\0' || Find_Player(name) != -1) {
        return -1;
    }

    bool is_used[LOBBY_COLORS] = {false};
    for (int i = 0; i < LOBBY_SLOTS; i++) {
        if (Slots[i].Color != LOBBY_RANDOM) {
            is_used[Slots[i].Color] = true;
        }
    }
    if (!Is_In_Range(color, 0, LOBBY_COLORS - 1) || is_used[color]) {
        color = 0;
        while (is_used[color]) {
            color++;
        }
    }

    Slots[index] = LobbySlot();
    Slots[index].Type = LOBBY_PLAYER;
    Slots[index].Country = Is_In_Range(country, 0, LOBBY_COUNTRIES - 1) ? country : LOBBY_RANDOM;
    Slots[index].Color = color;
    Copy_String(Slots[index].Name, name, sizeof(Slots[index].Name));
    Bump();
    return index;
}

void LobbyClass::Remove_Player(char const* name)
{
    int const index = Find_Player(name);
    if (index > 0) {
        Set_Slot_Type(index, LOBBY_OPEN);
    }
}

bool LobbyClass::Set_Slot_Type(int index, LobbySlotType type)
{
    if (index == 0 || type == LOBBY_PLAYER) {
        return false;
    }

    LobbySlot& slot = Slots[index];
    if (slot.Type != type) {
        /*
        ** Another difficulty doesn't change the rest of a computer player.
        */
        if (!slot.Is_Computer() || type < LOBBY_AI_EASY) {
            slot = LobbySlot();
        }
        slot.Type = type;
        Bump();
    }
    return true;
}

void LobbyClass::Set_Computer_Players(int count, LobbySlotType type)
{
    int current = Computer_Count();
    for (int i = LOBBY_SLOTS - 1; i > 0 && current > count; i--) {
        if (Slots[i].Is_Computer()) {
            Set_Slot_Type(i, LOBBY_OPEN);
            current--;
        }
    }
    for (int i = 1; i < LOBBY_SLOTS && current < count; i++) {
        if (Slots[i].Type == LOBBY_OPEN) {
            Set_Slot_Type(i, type);
            current++;
        }
    }
}

void LobbyClass::Change_Slot(int index, int country, int color, int start, int team)
{
    LobbySlot& slot = Slots[index];
    if (slot.Type != LOBBY_PLAYER && !slot.Is_Computer()) {
        return;
    }
    LobbySlot const old = slot;

    slot.Country = country;
    slot.Team = team;

    /*
    ** A computer player gives up its color or start position, but a player keeps it.
    */
    if (color == LOBBY_RANDOM) {
        if (slot.Is_Computer()) {
            slot.Color = color;
        }
    } else if (color != slot.Color) {
        LobbySlot* other = NULL;
        for (int i = 0; i < LOBBY_SLOTS; i++) {
            if (Slots[i].Color == color) {
                other = &Slots[i];
            }
        }
        if (other == NULL || other->Is_Computer()) {
            if (other != NULL) {
                other->Color = slot.Color;
            }
            slot.Color = color;
        }
    }

    if (start == LOBBY_RANDOM) {
        slot.Start = start;
    } else if (start != slot.Start && (Current.Starts & (1u << start)) != 0) {
        LobbySlot* other = NULL;
        for (int i = 0; i < LOBBY_SLOTS; i++) {
            if (Slots[i].Start == start) {
                other = &Slots[i];
            }
        }
        if (other == NULL || other->Is_Computer()) {
            if (other != NULL) {
                other->Start = LOBBY_RANDOM;
            }
            slot.Start = start;
        }
    }

    if (slot.Country != old.Country || slot.Color != old.Color || slot.Start != old.Start || slot.Team != old.Team) {
        Bump();
    }
}

bool LobbyClass::Apply_Request(char const* name, LobbyRequest const& request)
{
    int const index = Find_Player(name);
    if (index <= 0) {
        return false;
    }

    LobbySlot& slot = Slots[index];
    if ((slot.LastRequest != 0 && !Is_Newer(request.Sequence, slot.LastRequest))
        || Is_Newer(request.Revision, Revision)) {
        return false;
    }
    slot.LastRequest = request.Sequence;
    slot.Confirmed = request.Revision;

    if (request.IsChange) {
        Change_Slot(index, request.Country, request.Color, request.Start, request.Team);
    }

    /*
    ** Being ready only counts for the settings that the player has seen.
    */
    bool const is_ready = request.IsReady && !Is_Newer(SettingsRevision, request.Revision);
    if (slot.IsReady != is_ready) {
        slot.IsReady = is_ready;
        Bump();
    }
    return true;
}

char const* LobbyClass::Waiting_For() const
{
    for (int i = 1; i < LOBBY_SLOTS; i++) {
        if (Slots[i].Type == LOBBY_PLAYER && (!Slots[i].IsReady || Slots[i].Confirmed != Revision)) {
            return Slots[i].Name;
        }
    }
    return NULL;
}

bool LobbyClass::Is_Up_To_Date(char const* name) const
{
    int const index = Find_Player(name);
    return index == 0 || (index > 0 && Slots[index].Confirmed == Revision);
}

void LobbyClass::Write_State(unsigned char* data) const
{
    LobbyWriter writer(data);
    writer.Number(Revision, 4);
    Write_Settings(writer, Current);
    for (int i = 0; i < LOBBY_SLOTS; i++) {
        LobbySlot const& slot = Slots[i];
        writer.String(slot.Name, sizeof(slot.Name));
        writer.Number(slot.Type, 1);
        writer.Number(slot.Country, 1);
        writer.Number(slot.Color, 1);
        writer.Number(slot.Start, 1);
        writer.Number(slot.Team, 1);
        writer.Number(slot.IsReady, 1);
    }
    assert(writer.Size() == LOBBY_STATE_SIZE);
}

LobbyClass::ReadResult LobbyClass::Read_State(unsigned char const* data, int size)
{
    if (size != LOBBY_STATE_SIZE) {
        return READ_INVALID;
    }

    LobbyClass next;
    LobbyReader reader(data);
    next.Revision = reader.Number(4);
    Read_Settings(reader, next.Current);
    for (int i = 0; i < LOBBY_SLOTS; i++) {
        LobbySlot& slot = next.Slots[i];
        reader.String(slot.Name, sizeof(slot.Name));
        slot.Type = reader.Number(1);
        slot.Country = reader.Signed();
        slot.Color = reader.Signed();
        slot.Start = reader.Signed();
        slot.Team = reader.Signed();
        slot.IsReady = reader.Number(1) != 0;
    }

    if (!next.Is_Valid()) {
        return READ_INVALID;
    }
    if (Revision != 0 && Is_Newer(Revision, next.Revision)) {
        return READ_OLD;
    }
    next.AppliedExtension = AppliedExtension;
    next.Extended = Extended || next.Extended;
    if (next.Revision == Revision) {
        next.Current.AIDifficulty = Current.AIDifficulty;
    }
    *this = next;
    return READ_OK;
}

int LobbyClass::Write_Extension(unsigned char* data) const
{
    LobbyWriter writer(data);
    unsigned const extra = Has_Extra_Colors() ? LOBBY_FEATURE_EXTRA_COLORS : 0;
    writer.Number(LOBBY_EXTENSION_MAGIC, 4);
    writer.Number(LOBBY_EXTENSION_VERSION, 1);
    writer.Number(LOBBY_FEATURE_AI_DIFFICULTY | extra, 1);
    writer.Number(Current.AIDifficulty, 1);
    writer.Number(0, 1);
    writer.Number(Revision, 4);
    if (extra != 0) {
        writer.Number((uint32_t)Current.TrueGrayHouse, 1);
        writer.Number((uint32_t)Current.DirtyGreenHouse, 1);
    }
    assert(writer.Size() == (extra != 0 ? LOBBY_EXTENSION_SIZE : LOBBY_EXTENSION_BASE_SIZE));
    return writer.Size();
}

bool LobbyClass::Apply_Extension(unsigned char const* data, int size)
{
    if (size != LOBBY_EXTENSION_BASE_SIZE && size != LOBBY_EXTENSION_SIZE) {
        return false;
    }
    LobbyReader reader(data);
    uint32_t const magic = reader.Number(4);
    unsigned const version = reader.Number(1);
    unsigned const flags = reader.Number(1);
    int const difficulty = reader.Signed();
    unsigned const reserved = reader.Number(1);
    uint32_t const revision = reader.Number(4);
    bool const extra = size == LOBBY_EXTENSION_SIZE;
    if (magic != LOBBY_EXTENSION_MAGIC || version != LOBBY_EXTENSION_VERSION
        || (flags & LOBBY_FEATURE_AI_DIFFICULTY) == 0 || (flags & ~(unsigned)LOBBY_FEATURES_KNOWN) != 0
        || ((flags & LOBBY_FEATURE_EXTRA_COLORS) != 0) != extra
        || !Is_In_Range(difficulty, 0, 2) || reserved != 0 || revision != Revision) {
        return false;
    }
    int true_gray = -1;
    int dirty_green = -1;
    if (extra) {
        true_gray = reader.Signed();
        dirty_green = reader.Signed();
        if (!Is_In_Range(true_gray, -1, LOBBY_SLOTS - 1) || !Is_In_Range(dirty_green, -1, LOBBY_SLOTS - 1)) {
            return false;
        }
    }
    Current.AIDifficulty = difficulty;
    Current.TrueGrayHouse = true_gray;
    Current.DirtyGreenHouse = dirty_green;
    AppliedExtension = Revision;
    Extended = true;
    return true;
}

/*
** Checks a lobby that came from another computer.
*/
bool LobbyClass::Is_Valid() const
{
    if (Revision == 0 || Slots[0].Type != LOBBY_PLAYER || (Current.Options & ~(unsigned)LOBBY_ALL_OPTIONS) != 0
        || !Is_In_Range(Current.TechLevel, 1, 10) || !Is_In_Range(Current.UnitCount, 0, 50)
        || !Is_In_Range(Current.GameSpeed, 0, 6) || !Is_In_Range(Current.AIDifficulty, 0, 2)
        || Current.Credits > 1000000000) {
        return false;
    }

    /*
    ** The map is saved under this name if this computer doesn't have it, so it can't point to another folder.
    */
    if (Current.Filename[0] == '\0' || Current.Filename[0] == '.') {
        return false;
    }
    for (char const* ptr = Current.Filename; *ptr != '\0'; ptr++) {
        if ((unsigned char)*ptr <= ' ' || strchr("\\/:*?\"<>|", *ptr) != NULL) {
            return false;
        }
    }

    for (int i = 0; i < LOBBY_SLOTS; i++) {
        LobbySlot const& slot = Slots[i];
        bool const is_player = slot.Type == LOBBY_PLAYER;

        if (!Is_In_Range(slot.Type, 0, LOBBY_SLOT_TYPES - 1)
            || !Is_In_Range(slot.Country, LOBBY_RANDOM, LOBBY_COUNTRIES - 1)
            || !Is_In_Range(slot.Color, is_player ? 0 : LOBBY_RANDOM, LOBBY_COLORS - 1)
            || !Is_In_Range(slot.Start, LOBBY_RANDOM, LOBBY_SLOTS - 1)
            || !Is_In_Range(slot.Team, LOBBY_NO_TEAM, LOBBY_TEAMS - 1) || is_player != (slot.Name[0] != '\0')) {
            return false;
        }
        for (int j = 0; j < i; j++) {
            if ((slot.Color != LOBBY_RANDOM && slot.Color == Slots[j].Color)
                || (slot.Start != LOBBY_RANDOM && slot.Start == Slots[j].Start)
                || (is_player && strcmp(slot.Name, Slots[j].Name) == 0)) {
                return false;
            }
        }
    }
    return true;
}

int LobbyClass::Find_Player(char const* name) const
{
    for (int i = 0; i < LOBBY_SLOTS; i++) {
        if (Slots[i].Type == LOBBY_PLAYER && strncmp(Slots[i].Name, name, LOBBY_NAME_MAX - 1) == 0) {
            return i;
        }
    }
    return -1;
}

int LobbyClass::Player_Count() const
{
    int count = 0;
    for (int i = 0; i < LOBBY_SLOTS; i++) {
        count += Slots[i].Type == LOBBY_PLAYER;
    }
    return count;
}

int LobbyClass::Computer_Count() const
{
    int count = 0;
    for (int i = 0; i < LOBBY_SLOTS; i++) {
        count += Slots[i].Is_Computer();
    }
    return count;
}

bool LobbyClass::Has_Same_Settings(LobbyClass const& other) const
{
    return Are_Same(Current, other.Current) && Computer_Count() == other.Computer_Count();
}

/*
** A random number that is the same on all computers.
*/
unsigned LobbyClass::Hash(unsigned value) const
{
    unsigned hash = Current.Seed * 0x9E3779B1u + value * 0x85EBCA77u;
    hash ^= hash >> 15;
    hash *= 0x2C1B3C6Du;
    hash ^= hash >> 12;
    hash *= 0x297A2D39u;
    return hash ^ (hash >> 15);
}

int LobbyClass::Country_Of(int index) const
{
    return Slots[index].Country != LOBBY_RANDOM ? Slots[index].Country : (int)(Hash(index) % LOBBY_COUNTRIES);
}

int LobbyClass::House_Order(int* order) const
{
    int count = 0;
    for (int color = 0; color < LOBBY_COLORS; color++) {
        for (int i = 0; i < LOBBY_SLOTS; i++) {
            if (Slots[i].Type == LOBBY_PLAYER && Slots[i].Color == color) {
                order[count++] = i;
            }
        }
    }
    for (int i = 0; i < LOBBY_SLOTS; i++) {
        if (Slots[i].Is_Computer()) {
            order[count++] = i;
        }
    }
    return count;
}

/*
** Picks a free color for every slot with a random one.
*/
void LobbyClass::Resolve_Colors(int* colors) const
{
    bool is_used[LOBBY_COLORS] = {false};
    for (int i = 0; i < LOBBY_SLOTS; i++) {
        colors[i] = Slots[i].Color;
        if (colors[i] != LOBBY_RANDOM) {
            is_used[colors[i]] = true;
        }
    }
    for (int i = 0; i < LOBBY_SLOTS; i++) {
        if (Slots[i].Is_Computer() && colors[i] == LOBBY_RANDOM) {
            int color = Hash(LOBBY_SLOTS + i) % LOBBY_COLORS;
            while (is_used[color]) {
                color = (color + 1) % LOBBY_COLORS;
            }
            is_used[color] = true;
            colors[i] = color;
        }
    }
}

static void Add_Line(std::string& text, char const* key, int value)
{
    char line[64];
    snprintf(line, sizeof(line), "%s=%d\r\n", key, value);
    text += line;
}

/*
** An INI file can't hold every name.
*/
static std::string Safe_Name(char const* name)
{
    std::string result;
    for (; *name != '\0'; name++) {
        result += (unsigned char)*name < ' ' || *name == ';' ? '_' : *name;
    }
    return result.find_first_not_of(' ') == std::string::npos ? "Player" : result;
}

std::string LobbyClass::Spawn_Settings(char const* name, char const* filename, int ai_difficulty) const
{
    static struct
    {
        char const* Key;
        unsigned Option;
    } const _options[] = {
        {"Bases", LOBBY_BASES},
        {"OreRegenerates", LOBBY_ORE_REGENERATES},
        {"Crates", LOBBY_CRATES},
        {"CaptureTheFlag", LOBBY_CAPTURE_THE_FLAG},
        {"ShroudRegrows", LOBBY_SHROUD_REGROWS},
        {"SlowUnitBuild", LOBBY_SLOW_UNIT_BUILD},
        {"Aftermath", LOBBY_AFTERMATH},
        {"MCVUndeploy", LOBBY_MCV_UNDEPLOY},
        {"FixRangeExploit", LOBBY_FIX_KNOWN_BUGS},
        {"SuperTeslaFix", LOBBY_FIX_KNOWN_BUGS},
        {"FixAIAlly", LOBBY_ALLOW_AI_ALLIANCES},
        {"AllyReveal", LOBBY_ALLY_REVEAL},
        {"BuildOffAlly", LOBBY_BUILD_OFF_ALLY},
        {"AftermathFastBuildSpeed", LOBBY_AFTERMATH_FAST_BUILD},
        {"ParabombsInMultiplayer", LOBBY_PARABOMBS},
        {"ShortGame", LOBBY_SHORT_GAME},
        {"ForcedAlliances", LOBBY_FORCED_ALLIANCES},
    };
    static char const* const _ally_entries[LOBBY_SLOTS - 1] = {
        "HouseAllyOne",
        "HouseAllyTwo",
        "HouseAllyThree",
        "HouseAllyFour",
        "HouseAllyFive",
        "HouseAllySix",
        "HouseAllySeven",
        "HouseAllyEight",
        "HouseAllyNine",
        "HouseAllyTen",
        "HouseAllyEleven",
        "HouseAllyTwelve",
        "HouseAllyThirteen",
        "HouseAllyFourteen",
        "HouseAllyFifteen",
    };
    int const FIRST_HOUSE = 12; // Multi1 has this number in SPAWN.INI.

    int order[LOBBY_SLOTS];
    int const count = House_Order(order);
    int const local = Find_Player(name);
    char line[64];

    std::string text = "[Settings]\r\nLobby=Yes\r\nScenario=";
    text += filename;
    text += "\r\n";
    for (int i = 0; i < (int)(sizeof(_options) / sizeof(_options[0])); i++) {
        text += _options[i].Key;
        text += (Current.Options & _options[i].Option) != 0 ? "=Yes\r\n" : "=No\r\n";
    }
    Add_Line(text, "Credits", (int)Current.Credits);
    Add_Line(text, "UnitCount", Current.UnitCount);
    Add_Line(text, "TechLevel", Current.TechLevel);
    Add_Line(text, "GameSpeed", Current.GameSpeed);
    Add_Line(text, "Seed", (int)Current.Seed);
    Add_Line(text, "AIPlayers", Computer_Count());
    int const difficulty = ai_difficulty < 0 ? 0 : (ai_difficulty > 2 ? 2 : ai_difficulty);
    Add_Line(text, "AIDifficulty", difficulty);
    int extra_colors[2] = {-1, -1};
    int const assigned[2] = {Current.TrueGrayHouse, Current.DirtyGreenHouse};
    for (int j = 0; j < 2; j++) {
        if (assigned[j] < 0) {
            continue;
        }
        for (int i = 0; i < count; i++) {
            if (order[i] == assigned[j]) {
                extra_colors[j] = FIRST_HOUSE + i;
                break;
            }
        }
    }
    if (extra_colors[0] >= 0) {
        Add_Line(text, "TrueGrayHouse", extra_colors[0]);
    }
    if (extra_colors[1] >= 0) {
        Add_Line(text, "DirtyGreenHouse", extra_colors[1]);
    }

    /*
    ** The player of this computer goes in the first section, and the others in their own.
    */
    int others = 0;
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < LOBBY_SLOTS; i++) {
            if (Slots[i].Type != LOBBY_PLAYER || (i == local) != (pass == 0)) {
                continue;
            }
            if (pass != 0) {
                snprintf(line, sizeof(line), "\r\n[Other%d]\r\n", ++others);
                text += line;
            }
            text += "Name=" + Safe_Name(Slots[i].Name) + "\r\n";
            Add_Line(text, "Side", Country_Of(i));
            Add_Line(text, "Color", Slots[i].Color);
        }
    }

    /*
    ** The game picks the colors of the computer players if all of them are random.
    */
    bool has_colors = false;
    for (int i = 0; i < count; i++) {
        has_colors = has_colors || (Slots[order[i]].Is_Computer() && Slots[order[i]].Color != LOBBY_RANDOM);
    }
    int colors[LOBBY_SLOTS];
    Resolve_Colors(colors);

    std::string house_colors;
    std::string countries;
    std::string handicaps;
    std::string starts;
    std::string alliances;
    for (int i = 0; i < count; i++) {
        LobbySlot const& slot = Slots[order[i]];
        char house[16];
        snprintf(house, sizeof(house), "Multi%d", i + 1);

        if (slot.Is_Computer()) {
            if (has_colors) {
                Add_Line(house_colors, house, colors[order[i]]);
            }
            if (slot.Country != LOBBY_RANDOM) {
                Add_Line(countries, house, slot.Country);
            }

            /*
            ** An easy opponent is one that finds the game hard.
            */
            Add_Line(handicaps, house, LOBBY_AI_HARD - slot.Type);
        }
        if (slot.Start != LOBBY_RANDOM && (Current.Options & LOBBY_RANDOM_START) == 0) {
            Add_Line(starts, house, slot.Start);
        }

        int allies = 0;
        for (int j = 0; j < count; j++) {
            if (j != i && slot.Team != LOBBY_NO_TEAM && Slots[order[j]].Team == slot.Team) {
                if (allies == 0) {
                    snprintf(line, sizeof(line), "\r\n[%s_Alliances]\r\n", house);
                    alliances += line;
                }
                Add_Line(alliances, _ally_entries[allies++], FIRST_HOUSE + j);
            }
        }
    }

    text += "\r\n[HouseColors]\r\n" + house_colors;
    text += "\r\n[HouseCountries]\r\n" + countries;
    text += "\r\n[HouseHandicaps]\r\n" + handicaps;
    text += "\r\n[SpawnLocations]\r\n" + starts;
    return text + alliances;
}
