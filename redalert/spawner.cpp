#include "function.h"
#include "spawner.h"
#include "chatfilter.h"
#include "classic-settings.h"
#include "msgbox.h"
#include "common/debugstring.h"
#include "common/xstraw.h"
#include "common/rawfile.h"
#ifdef _WIN32
#include <windows.h>
#include <tchar.h>
#include "common/utf.h"
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#ifdef NETWORKING
#include "common/wspudp.h"
#endif
#include <time.h>

SpawnerClass Spawner;

static const char* const SETTINGS = "Settings";
static const char* const SPAWN_INI = "SPAWN.INI";

/*
** Reads a whole number, and limits it to a range.
*/
static int Get_Int_In_Range(CCINIClass& ini, const char* section, const char* entry, int def, int low, int high)
{
    return Bound(ini.Get_Int(section, entry, def), low, high);
}

/*
** Reads a whole number, or returns -1 if it is missing or out of range.
*/
static int Get_Optional_Int(CCINIClass& ini, const char* section, const char* entry, int high)
{
    int value = ini.Get_Int(section, entry, -1);
    return (value < 0 || value > high) ? -1 : value;
}

SpawnerClass::HouseSettings::HouseSettings()
    : Color(-1)
    , Country(-1)
    , Handicap(-1)
    , StartWaypoint(-1)
    , IsSpectator(false)
    , Allies(0)
{
}

SpawnerClass::SpawnerClass()
    : IsRequested(false)
    , IsActive(false)
    , IsHost(true)
    , IsChatMuted(false)
    , IsIgnoredShortPhrases(false)
    , IsClientGame(false)
    , IsAftermath(false)
    , IsAftermathFastBuild(false)
    , IsAllyReveal(false)
    , IsBuildOffAlly(false)
    , IsDeadPlayersRadar(false)
    , IsFixAIAlly(false)
    , IsFixRangeExploit(false)
    , IsForcedAlliances(false)
    , IsNoScreenShake(false)
    , IsParabombsInMultiplayer(false)
    , IsQuickMatch(false)
    , IsSuperTeslaFix(false)
    , HasSouthAdvantageFix(false)
    , IsSouthAdvantageFix(false)
    , HumanCount(0)
    , HouseCount(0)
    , TrueGrayHouse(-1)
    , DirtyGreenHouse(-1)
    , IsStarted(false)
    , IsSinglePlayer(false)
    , HasPresetAllies(false)
    , IsRemovePlayerAddresses(false)
    , DidOverrideRangeInEveryDirection(false)
    , SavedRangeInEveryDirection(false)
    , GameID(0)
    , StartTime(0)
    , IsConnectionLost(false)
    , IsOutOfSync(false)
    , IsStatisticsWritten(false)
{
    memset(MapHash, 0, sizeof(MapHash));
    memset(Names, 0, sizeof(Names));
    memset(StartCells, 0, sizeof(StartCells));
    memset(ConnectionsLost, 0, sizeof(ConnectionsLost));
}

void SpawnerClass::Init()
{
    IsActive = IsRequested && CCFileClass(SPAWN_INI).Is_Available();
    IsClientGame = IsActive;
    if (IsRequested && !IsActive) {
        DBG_ERROR("No SPAWN.INI found, starting normally.");
    }
}

const char* SpawnerClass::Rules_Filename() const
{
    return IsClientGame && CCFileClass("SPAWN.XDP").Is_Available() ? "SPAWN.XDP" : "RULES.INI";
}

const char* SpawnerClass::Aftermath_Rules_Filename() const
{
    return IsClientGame && CCFileClass("SPAWNAM.XDP").Is_Available() ? "SPAWNAM.XDP" : "AFTRMATH.INI";
}

/*
** Tells the player why the game can't be started. Always returns false.
*/
bool SpawnerClass::Fail(const char* message) const
{
    DBG_ERROR("Spawner: %s", message);

    Hide_Mouse();
    Load_Title_Page(true);
    CCPalette.Set();
    Show_Mouse();
    WWMessageBox().Process(message);
    return false;
}


/*
** Replaces only the value of Ip= lines in [OtherN] sections. Every other byte, including line
** endings and whitespace, is kept as it is.
*/
static bool Is_Other_Section(std::string const& line, size_t first)
{
    size_t close = line.find(']', first);
    if (close == std::string::npos) {
        return false;
    }

    size_t const name_start = first + 1;
    size_t end = close;
    while (end > name_start && (line[end - 1] == ' ' || line[end - 1] == '\t')) {
        end--;
    }
    if (end - name_start < 6 || strnicmp(line.c_str() + name_start, "Other", 5) != 0) {
        return false;
    }
    for (size_t i = name_start + 5; i < end; i++) {
        if (line[i] < '0' || line[i] > '9') {
            return false;
        }
    }
    return true;
}

static std::string Redact_Player_Addresses(std::string const& text)
{
    static char const _no_ip[] = "0.0.0.0";
    std::string result;
    result.reserve(text.size());
    bool is_other = false;

    for (size_t start = 0; start < text.size();) {
        size_t end = text.find('\n', start);
        size_t const next = end == std::string::npos ? text.size() : end + 1;
        std::string line = text.substr(start, next - start);
        start = next;

        size_t const first = line.find_first_not_of(" \t");
        if (first != std::string::npos && line[first] == '[') {
            is_other = Is_Other_Section(line, first);
        } else if (is_other && first != std::string::npos && strnicmp(line.c_str() + first, "Ip", 2) == 0) {
            size_t const divider = line.find_first_not_of(" \t", first + 2);
            if (divider != std::string::npos && line[divider] == '=') {
                size_t const value = line.find_first_not_of(" \t", divider + 1);
                if (value != std::string::npos && line[value] != ';' && line[value] != '\r' && line[value] != '\n') {
                    size_t end = value;
                    while (end < line.size() && line[end] != ' ' && line[end] != '\t' && line[end] != ';'
                           && line[end] != '\r' && line[end] != '\n') {
                        end++;
                    }
                    if (end > value) {
                        line.replace(value, end - value, _no_ip);
                    }
                }
            }
        }
        result += line;
    }
    return result;
}

static bool Read_File_Bytes(std::string const& path, std::string& data)
{
    RawFileClass file(path.c_str());
    if (!file.Open(READ)) {
        return false;
    }
    int const size = file.Size();
    if (size < 0) {
        file.Close();
        return false;
    }
    data.assign((size_t)size, '\0');
    int const got = size > 0 ? file.Read(&data[0], size) : 0;
    file.Close();
    return got == size;
}

/*
** Creates a new file exclusively. An existing file with the same name is never touched.
*/
static bool Write_Exclusive_File_Bytes(std::string const& path, std::string const& data)
{
#ifdef _WIN32
    HANDLE file = CreateFile(UTF8ToTCHAR(path.c_str()), GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD wrote = 0;
    BOOL const ok = data.empty() ? TRUE : WriteFile(file, data.data(), (DWORD)data.size(), &wrote, NULL);
    CloseHandle(file);
    if (!ok || wrote != (DWORD)data.size()) {
        DeleteFile(UTF8ToTCHAR(path.c_str()));
        return false;
    }
    return true;
#else
    int const fd = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd < 0) {
        return false;
    }
    size_t written = 0;
    while (written < data.size()) {
        ssize_t const n = write(fd, data.data() + written, data.size() - written);
        if (n <= 0) {
            close(fd);
            unlink(path.c_str());
            return false;
        }
        written += (size_t)n;
    }
    if (close(fd) != 0) {
        unlink(path.c_str());
        return false;
    }
    return true;
#endif
}

static bool Redact_Spawn_Ini(std::string const& path, std::string const& original)
{
    if (path.empty()) {
        return false;
    }

    std::string const redacted = Redact_Player_Addresses(original);
    if (redacted == original) {
        return true;
    }

    /*
    ** Do not replace a file that changed after it was read.
    */
    std::string current;
    if (!Read_File_Bytes(path, current) || current != original) {
        return false;
    }

    std::string const temp = path + ".tmp";
    if (!Write_Exclusive_File_Bytes(temp, redacted)) {
        return false;
    }

    /*
    ** Verify the complete temporary file and the source before replacing the original.
    ** The temporary file exists, so it is safe to remove only our own file on failure.
    */
    std::string check;
    if (!Read_File_Bytes(temp, check) || check != redacted) {
        RawFileClass(temp.c_str()).Delete();
        return false;
    }
    if (!Read_File_Bytes(path, check) || check != original) {
        RawFileClass(temp.c_str()).Delete();
        return false;
    }
    if (!Rename_File(temp.c_str(), path.c_str())) {
        RawFileClass(temp.c_str()).Delete();
        return false;
    }
    return true;
}

bool SpawnerClass::Remove_Player_Addresses(std::string const& path) const
{
    return !IsRemovePlayerAddresses || Redact_Spawn_Ini(path, File);
}

void SpawnerClass::Apply_South_Advantage_Fix(void)
{
    if (!HasSouthAdvantageFix) {
        return;
    }
    if (!DidOverrideRangeInEveryDirection) {
        SavedRangeInEveryDirection = Rule.CombatPorts.RangeInEveryDirection;
        DidOverrideRangeInEveryDirection = true;
    }
    Rule.CombatPorts.RangeInEveryDirection = IsSouthAdvantageFix;
}

bool SpawnerClass::Start(bool& gameloaded)
{
    /*
    ** Back in the menu means that the match is over.
    */
    if (IsStarted) {
#ifdef NETWORKING
        delete PacketTransport;
        PacketTransport = NULL;
#endif
        return false;
    }
    IsStarted = true;

    /*
    ** Keep the contents, because the client can change the file during the game.
    */
    CCFileClass file(SPAWN_INI);
    std::string spawn_path;
    if (file.Open(READ)) {
        if (file.File_Name() != NULL) {
            spawn_path = file.File_Name();
        }
        File.assign(file.Size(), '\0');
        file.Read(&File[0], (int)File.size());
        file.Close();
    }

    CCINIClass ini;
    BufferStraw straw(File.data(), (int)File.size());
    if (!ini.Load(straw, false)) {
        return Fail("SPAWN.INI could not be read.");
    }

    if (!Read_Settings(ini)) {
        return false;
    }
    IsClientGame = true;
    Apply_South_Advantage_Fix();

    /*
    ** Continue a mission or a skirmish from a saved game.
    */
    if (ini.Get_Bool(SETTINGS, "LoadSaveGame", false)) {
        if (!IsSinglePlayer && ini.Is_Present("Other1")) {
            return Fail("Only saved missions and skirmish games can be loaded.");
        }
        if (!Load_Game(ini.Get_Int(SETTINGS, "SaveGameNumber", 1000))) {
            return Fail("The saved game could not be loaded.");
        }
        if (!Remove_Player_Addresses(spawn_path)) {
            return Fail("SPAWN.INI could not be updated.");
        }
        gameloaded = true;
        return true;
    }

    if (!CCFileClass(Scen.ScenarioName).Is_Available()) {
        return Fail("The map of this game could not be found.");
    }

    if (IsSinglePlayer) {
        if (!Remove_Player_Addresses(spawn_path)) {
            return Fail("SPAWN.INI could not be updated.");
        }
        return true;
    }

    if (!Read_Players(ini)) {
        return false;
    }
    Read_Houses(ini);

    Options.ScoreVolume = Options.MultiScoreVolume;
    if (Session.Type == GAME_INTERNET) {
        if (!Start_Network(ini)) {
            return false;
        }
    }
    if (!Remove_Player_Addresses(spawn_path)) {
        return Fail("SPAWN.INI could not be updated.");
    }
    return true;
}

std::string SpawnerClass::Shareable_Settings() const
{
    static const char _no_ip[] = "0.0.0.0";

    std::string result;
    bool is_player = false;

    for (size_t start = 0; start < File.size();) {
        size_t end = File.find('\n', start);
        end = end == std::string::npos ? File.size() : end + 1;
        std::string line = File.substr(start, end - start);
        start = end;

        size_t first = line.find_first_not_of(" \t");
        if (first != std::string::npos && line[first] == '[') {
            is_player = strnicmp(line.c_str() + first, "[Other", 6) == 0;
        } else if (is_player && first != std::string::npos && strnicmp(line.c_str() + first, "Ip", 2) == 0) {
            size_t divider = line.find_first_not_of(" \t", first + 2);
            if (divider != std::string::npos && line[divider] == '=') {
                size_t value = line.find_first_not_of(" \t", divider + 1);
                size_t last = line.find_last_not_of(" \t\r\n");
                if (value != std::string::npos && value <= last) {
                    line.replace(value, last - value + 1, _no_ip);
                }
            }
        }
        result += line;
    }
    return result;
}

bool SpawnerClass::Start_Playback(std::string const& settings)
{
    IsActive = true;
    File = settings;

    CCINIClass ini;
    BufferStraw straw(File.data(), (int)File.size());
    if (!ini.Load(straw, false) || !Read_Settings(ini)) {
        return false;
    }
    Apply_South_Advantage_Fix();

    if (!IsSinglePlayer) {
        if (!Read_Players(ini)) {
            return false;
        }
        Read_Houses(ini);
    }
    return true;
}

bool SpawnerClass::Start_Lobby(std::string const& settings)
{
    /*
    ** The network code has already set these up.
    */
    GameType const type = Session.Type;
    bool const is_official = Session.ScenarioIsOfficial;
    int const custom_seed = CustomSeed;
    int const scenario = Scen.Scenario;
    std::string const filename = Scen.ScenarioName;

    Stop_Playback();
    IsActive = true;
    File = settings;

    /*
    ** Without this option the rules decide, even if the previous game had it on.
    */
    Special.UseMCVDeploy = false;
    Special.IsMCVDeploy = false;

    CCINIClass ini;
    BufferStraw straw(File.data(), (int)File.size());
    bool const is_valid = ini.Load(straw, false) && Read_Settings(ini) && !IsSinglePlayer;

    Session.Type = type;
    Session.ScenarioIsOfficial = is_official;
    CustomSeed = custom_seed;
    Scen.Set_Scenario_Name(filename.c_str());
    Scen.Scenario = scenario;
    IsClientGame = false;
    HasSouthAdvantageFix = false;
    IsSouthAdvantageFix = false;

    if (!is_valid || !Check_Players()) {
        Stop_Playback();
        return false;
    }
    Read_Houses(ini);
    return true;
}

int SpawnerClass::Extra_Color_House(int house_id, int true_gray_fallback, int dirty_green_fallback) const
{
    int true_gray = true_gray_fallback;
    int dirty_green = dirty_green_fallback;
    if (IsActive && !IsSinglePlayer && (TrueGrayHouse >= 0 || DirtyGreenHouse >= 0)) {
        true_gray = TrueGrayHouse;
        dirty_green = DirtyGreenHouse;
    }
    return Classic_Extra_Color_House(house_id, true_gray, dirty_green);
}

void SpawnerClass::Stop_Playback()
{
    bool const is_requested = IsRequested;
    if (DidOverrideRangeInEveryDirection) {
        Rule.CombatPorts.RangeInEveryDirection = SavedRangeInEveryDirection;
    }

    /*
    ** Nothing else turns these options of the lobby off again.
    */
    if (IsActive && !IsClientGame) {
        Special.UseMCVDeploy = false;
        Special.IsMCVDeploy = false;
        Special.IsEarlyWin = false;
    }

    *this = SpawnerClass();
    IsRequested = is_requested;
}

void SpawnerClass::Save_Skirmish(Pipe& pipe) const
{
    std::string const settings = IsActive && !IsSinglePlayer ? Shareable_Settings() : "";
    int const size = (int)settings.size();

    pipe.Put(&size, sizeof(size));
    if (size > 0) {
        pipe.Put(settings.data(), size);
        pipe.Put(&HasPresetAllies, sizeof(HasPresetAllies));
        pipe.Put(&StartTime, sizeof(StartTime));
        pipe.Put(Names, sizeof(Names));
        pipe.Put(StartCells, sizeof(StartCells));
    }
}

void SpawnerClass::Load_Skirmish(Straw& straw)
{
    On_Mission_Loaded();

    int size = 0;
    straw.Get(&size, sizeof(size));
    if (size <= 0) {
        return;
    }

    std::string settings(size, '\0');
    straw.Get(&settings[0], size);

    /*
    ** The player keeps their own name and game speed.
    */
    char handle[sizeof(Session.Handle)];
    memcpy(handle, Session.Handle, sizeof(handle));
    unsigned const speed = Options.GameSpeed;
    Start_Playback(settings);
    memcpy(Session.Handle, handle, sizeof(handle));
    Options.GameSpeed = speed;

    straw.Get(&HasPresetAllies, sizeof(HasPresetAllies));
    straw.Get(&StartTime, sizeof(StartTime));
    straw.Get(Names, sizeof(Names));
    straw.Get(StartCells, sizeof(StartCells));
}

void SpawnerClass::On_Mission_Loaded()
{
    /*
    ** If the client started the game, it still exits after the match. Otherwise it returns to the menu.
    */
    bool const is_spawned = IsRequested && IsActive;
    bool const is_started = IsStarted;
    if (DidOverrideRangeInEveryDirection) {
        Rule.CombatPorts.RangeInEveryDirection = SavedRangeInEveryDirection;
    }

    *this = SpawnerClass();
    IsRequested = is_spawned;
    IsActive = is_spawned;
    IsClientGame = is_spawned;
    IsSinglePlayer = is_spawned;
    IsStarted = is_started;
    File = "[Settings]\r\nIsSinglePlayer=Yes\r\nScenario=SCG01EA.INI\r\n";
}

bool SpawnerClass::Read_Settings(CCINIClass& ini)
{
    IsSinglePlayer = ini.Get_Bool(SETTINGS, "IsSinglePlayer", false);
    IsClientGame = !ini.Get_Bool(SETTINGS, "Lobby", false);

    char scenario[sizeof(Scen.ScenarioName)];
    ini.Get_String(SETTINGS, "Scenario", "", scenario, sizeof(scenario));
    if (scenario[0] == '\0') {
        return Fail("SPAWN.INI does not name a scenario.");
    }
    Scen.Set_Scenario_Name(scenario);

    switch (ini.Get_Int(SETTINGS, "AIDifficulty", 2)) {
    case 0:
    case 1:
        Scen.Difficulty = DIFF_EASY;
        Scen.CDifficulty = DIFF_HARD;
        break;

    case 2:
        Scen.Difficulty = DIFF_NORMAL;
        Scen.CDifficulty = DIFF_NORMAL;
        break;

    default:
        Scen.Difficulty = DIFF_HARD;
        Scen.CDifficulty = DIFF_EASY;
        break;
    }

    IsHost = ini.Get_Bool(SETTINGS, "Host", true);
    IsChatMuted = ini.Get_Bool(SETTINGS, "Diff", false);
    IsIgnoredShortPhrases = ini.Get_Bool(SETTINGS, "IgnoredShortPhrases", false);
    Options.GameSpeed = Get_Int_In_Range(ini, SETTINGS, "GameSpeed", 1, 0, OptionsClass::MAX_SPEED_SETTING - 1);

    /*
    ** Skirmish games use the custom seed instead of the normal one, unless it is zero.
    */
    Seed = ini.Get_Int(SETTINGS, "Seed", 0);
    CustomSeed = Seed;
    IsSouthAdvantageFix = Classic_South_Advantage_Fix(ini, SETTINGS, HasSouthAdvantageFix);
    IsRemovePlayerAddresses = ini.Get_Bool(SETTINGS, "RemovePlayerAddresses", false);

    if (IsSinglePlayer) {
        Session.Type = GAME_NORMAL;
        Scen.CarryOverMoney = 0;
        IsTanyaDead = false;
        SaveTanya = false;
        return true;
    }

    Session.Type = GAME_SKIRMISH;
    Session.ScenarioIsOfficial = false;

    int const last_multi = HOUSE_MULTI1 + MAX_PLAYERS - 1;
    TrueGrayHouse = Get_Optional_Int(ini, SETTINGS, "TrueGrayHouse", last_multi);
    if (TrueGrayHouse < HOUSE_MULTI1) {
        TrueGrayHouse = -1;
    }
    DirtyGreenHouse = Get_Optional_Int(ini, SETTINGS, "DirtyGreenHouse", last_multi);
    if (DirtyGreenHouse < HOUSE_MULTI1) {
        DirtyGreenHouse = -1;
    }

    bool ctf = ini.Get_Bool(SETTINGS, "CaptureTheFlag", false);
    bool ore = ini.Get_Bool(SETTINGS, "OreRegenerates", false);

    Session.Options.Bases = ctf || ini.Get_Bool(SETTINGS, "Bases", true);
    Session.Options.Credits = max(ini.Get_Int(SETTINGS, "Credits", 10000), 0);
    Session.Options.Tiberium = ore;
    Session.Options.Goodies = ini.Get_Bool(SETTINGS, "Crates", false);
    Session.Options.UnitCount = Get_Int_In_Range(ini, SETTINGS, "UnitCount", 0, 0, 50);
    Session.Options.AIPlayers = Get_Int_In_Range(ini, SETTINGS, "AIPlayers", 0, 0, MAX_PLAYERS - 1);

    BuildLevel = Get_Int_In_Range(ini, SETTINGS, "TechLevel", 10, 0, 10);
    UnitBuildPenalty = ini.Get_Bool(SETTINGS, "SlowUnitBuild", false) ? 250 : 100;

    Special.IsCaptureTheFlag = ctf;
    Special.IsTGrowth = ore;
    Special.IsTSpread = ore;
    Special.IsShadowGrow = ini.Get_Bool(SETTINGS, "ShroudRegrows", false);
    Special.IsEarlyWin = ini.Get_Bool(SETTINGS, "ShortGame", false);
    if (ini.Get_Bool(SETTINGS, "MCVUndeploy", false)) {
        Special.UseMCVDeploy = true;
        Special.IsMCVDeploy = true;
    }

    GameID = ini.Get_Int(SETTINGS, "GameID", 0);
    StartTime = (unsigned)time(NULL);
    ini.Get_String(SETTINGS, "MapHash", "", MapHash, sizeof(MapHash));
    if (MapHash[0] == '\0') {
        ini.Get_String("Debug", "MapHash", "", MapHash, sizeof(MapHash));
    }

    IsAftermath = ini.Get_Bool(SETTINGS, "Aftermath", false);
    bAftermathMultiplayer = IsAftermath;
    NewUnitsEnabled = IsAftermath;

    IsAftermathFastBuild = ini.Get_Bool(SETTINGS, "AftermathFastBuildSpeed", false);
    IsAllyReveal = ini.Get_Bool(SETTINGS, "AllyReveal", false);
    IsBuildOffAlly = ini.Get_Bool(SETTINGS, "BuildOffAlly", false);
    IsDeadPlayersRadar = ini.Get_Bool(SETTINGS, "DeadPlayersRadar", false);
    IsFixAIAlly = ini.Get_Bool(SETTINGS, "FixAIAlly", false);
    IsFixRangeExploit = ini.Get_Bool(SETTINGS, "FixRangeExploit", false);
    IsForcedAlliances = ini.Get_Bool(SETTINGS, "ForcedAlliances", false);
    IsNoScreenShake = ini.Get_Bool(SETTINGS, "NoScreenShake", false);
    IsParabombsInMultiplayer = ini.Get_Bool(SETTINGS, "ParabombsInMultiplayer", false);
    IsQuickMatch = ini.Get_Bool(SETTINGS, "QuickMatch", false);
    IsSuperTeslaFix = ini.Get_Bool(SETTINGS, "SuperTeslaFix", true);

    return true;
}

/*
** Reads a player from the given section. Returns NULL if there is none.
*/
static NodeNameType* Read_Player(CCINIClass& ini, const char* section)
{
    char name[MPLAYER_NAME_MAX];
    ini.Get_String(section, "Name", "", name, sizeof(name));
    if (name[0] == '\0') {
        return NULL;
    }

    NodeNameType* who = new NodeNameType;
    memset(who->Name, 0, sizeof(who->Name));
    strncpy(who->Name, name, sizeof(who->Name) - 1);
    who->Player.House = (HousesType)Get_Int_In_Range(ini, section, "Side", HOUSE_GREECE, HOUSE_FIRST, HOUSE_TURKEY);
    who->Player.Color = (PlayerColorType)ini.Get_Int(section, "Color", 0);
    who->Player.ID = HOUSE_NONE;
    who->Player.ProcessTime = -1;
    return who;
}

bool SpawnerClass::Read_Players(CCINIClass& ini)
{
    Clear_Vector(&Session.Players);

    /*
    ** The local player always comes first.
    */
    NodeNameType* who = Read_Player(ini, SETTINGS);
    if (who == NULL) {
        return Fail("SPAWN.INI does not name the player.");
    }
    Session.Players.Add(who);

    memset(Session.Handle, 0, sizeof(Session.Handle));
    strncpy(Session.Handle, who->Name, sizeof(Session.Handle) - 1);
    Session.House = who->Player.House;
    Session.ColorIdx = who->Player.Color;

    for (int i = 1; i < MAX_PLAYERS; i++) {
        char section[16];
        sprintf(section, "Other%d", i);
        who = Read_Player(ini, section);
        if (who == NULL) {
            break;
        }
        Session.Players.Add(who);
        Session.Type = GAME_INTERNET;
    }

    Session.MaxPlayers = Rule.MaxPlayers;
    if (!Check_Players()) {
        return false;
    }

    /*
    ** A network game needs timing settings too.
    */
    if (Session.Type == GAME_INTERNET) {
        Session.CommProtocol = (CommProtocolType)Get_Int_In_Range(
            ini, SETTINGS, "NetworkVersionProtocol", 0, COMM_PROTOCOL_SINGLE_NO_COMP, COMM_PROTOCOL_MULTI_E_COMP);
        Session.FrameSendRate = Get_Int_In_Range(ini, SETTINGS, "FrameSendRate", 4, 1, 20);
        Session.MaxAhead = Session.FrameSendRate * 5;
    }

    return true;
}

/*
** Checks and counts the players of the session.
*/
bool SpawnerClass::Check_Players()
{
    /*
    ** All players have to assign everybody to the same houses. That goes by color, and then by name.
    */
    for (int i = 0; i < Session.Players.Count(); i++) {
        NodeNameType const* a = Session.Players[i];
        if (a->Player.Color < 0 || a->Player.Color >= MAX_PLAYERS) {
            return Fail("SPAWN.INI has a player with an invalid color.");
        }
        for (int j = 0; j < i; j++) {
            NodeNameType const* b = Session.Players[j];
            if (a->Player.Color == b->Player.Color && !stricmp(a->Name, b->Name)) {
                return Fail("SPAWN.INI has two players with the same name and color.");
            }
        }
    }

    Session.NumPlayers = Session.Players.Count();
    if (Session.NumPlayers > Rule.MaxPlayers) {
        return Fail("SPAWN.INI has too many players.");
    }
    Session.Options.AIPlayers = min(Session.Options.AIPlayers, Rule.MaxPlayers - Session.NumPlayers);

    /*
    ** The session forgets players that leave during the game.
    */
    HumanCount = Session.NumPlayers;
    HouseCount = HumanCount + Session.Options.AIPlayers;
    return true;
}

void SpawnerClass::Read_Houses(CCINIClass& ini)
{
    static const char* const _ally_entries[MAX_PLAYERS - 1] = {
        "HouseAllyOne",
        "HouseAllyTwo",
        "HouseAllyThree",
        "HouseAllyFour",
        "HouseAllyFive",
        "HouseAllySix",
        "HouseAllySeven",
#ifndef REMASTER_BUILD
        "HouseAllyEight",
        "HouseAllyNine",
        "HouseAllyTen",
        "HouseAllyEleven",
        "HouseAllyTwelve",
        "HouseAllyThirteen",
        "HouseAllyFourteen",
        "HouseAllyFifteen",
#endif
    };

    HasPresetAllies = false;

    for (int i = 0; i < MAX_PLAYERS; i++) {
        HouseSettings& settings = Houses[i];
        char name[32];

        settings = HouseSettings();
        sprintf(name, "Multi%d", i + 1);

        /*
        ** Clients have used both spellings for the colors.
        */
        settings.Color = Get_Optional_Int(ini, "HouseColors", name, MAX_PLAYERS - 1);
        if (settings.Color == -1) {
            settings.Color = Get_Optional_Int(ini, "HouseColours", name, MAX_PLAYERS - 1);
        }
        settings.Country = Get_Optional_Int(ini, "HouseCountries", name, HOUSE_TURKEY);
        settings.Handicap = Get_Optional_Int(ini, "HouseHandicaps", name, DIFF_COUNT - 1);
        settings.StartWaypoint = Get_Optional_Int(ini, "SpawnLocations", name, MAX_PLAYERS - 1);
        settings.IsSpectator = ini.Get_Bool("IsSpectator", name, false);

        /*
        ** Alliances are listed by house number, where Multi1 is 12.
        */
        sprintf(name, "Multi%d_Alliances", i + 1);
        for (int j = 0; j < ARRAY_SIZE(_ally_entries); j++) {
            int ally = ini.Get_Int(name, _ally_entries[j], 0);
            if (ally >= HOUSE_MULTI1 && ally < HOUSE_MULTI1 + MAX_PLAYERS && ally != HOUSE_MULTI1 + i) {
                settings.Allies |= 1u << ally;
                HasPresetAllies = true;
            }
        }
    }

    /*
    ** The player of a skirmish game is always the first house. In a network game the other players have to know who
    ** the spectators are, so only the section above counts.
    */
    if (Session.Type == GAME_SKIRMISH && ini.Get_Bool(SETTINGS, "IsSpectator", false)) {
        Houses[0].IsSpectator = true;
    }
}

SpawnerClass::HouseSettings const* SpawnerClass::Settings_For(HousesType house) const
{
    int index = house - HOUSE_MULTI1;
    if (!IsActive || IsSinglePlayer || index < 0 || index >= HouseCount) {
        return NULL;
    }
    return &Houses[index];
}

void SpawnerClass::Setup_Houses()
{
    for (int i = 0; i < MAX_PLAYERS; i++) {
        HousesType house = (HousesType)(HOUSE_MULTI1 + i);
        HouseSettings const* settings = Settings_For(house);
        HouseClass* hptr = HouseClass::As_Pointer(house);
        if (settings == NULL || hptr == NULL) {
            continue;
        }

        if (settings->Color != -1) {
            hptr->RemapColor = (PlayerColorType)settings->Color;
        }

        /*
        ** The handicap includes the bonuses of the country, so set it again if either changes.
        */
        if (settings->Country != -1) {
            hptr->ActLike = (HousesType)settings->Country;
        }
        if (settings->Country != -1 || settings->Handicap != -1) {
            hptr->Assign_Handicap(settings->Handicap != -1 ? (DiffType)settings->Handicap : hptr->Difficulty);
        }

        for (HousesType ally = HOUSE_MULTI1; ally < HOUSE_COUNT; ally++) {
            if ((settings->Allies & (1u << ally)) != 0 && Settings_For(ally) != NULL) {
                hptr->Make_Ally(ally);
            }
        }

        /*
        ** Spectators count as defeated from the start. Showing them the map only changes the display.
        */
        if (settings->IsSpectator) {
            hptr->IsDefeated = true;
            if (hptr == PlayerPtr) {
                Session.ObiWan = true;
                Debug_Unshroud = true;
            }
        }
    }

    Session.ColorIdx = PlayerPtr->RemapColor;

    memset(Names, 0, sizeof(Names));
    for (int i = 0; i < Session.Players.Count(); i++) {
        int index = Session.Players[i]->Player.ID - HOUSE_MULTI1;
        strncpy(Names[index], Session.Players[i]->Name, sizeof(Names[index]) - 1);
    }
}

void SpawnerClass::On_Houses_Placed(bool are_allied)
{
    if (!IsActive || IsSinglePlayer) {
        return;
    }

    if (are_allied) {
        HasPresetAllies = true;
    }

    for (int i = 0; i < MAX_PLAYERS; i++) {
        HousesType house = (HousesType)(HOUSE_MULTI1 + i);
        HouseClass const* hptr = HouseClass::As_Pointer(house);

        StartCells[i] = 0;
        if (hptr != NULL && Settings_For(house) != NULL && !Is_Spectator(house)) {
            StartCells[i] = Coord_Cell(hptr->Center);
        }
    }
}

int SpawnerClass::Start_Waypoint(HousesType house) const
{
    HouseSettings const* settings = Settings_For(house);
    if (settings == NULL || settings->StartWaypoint == -1 || Scen.Waypoint[settings->StartWaypoint] == -1) {
        return -1;
    }

    /*
    ** Two houses can't start in the same place. The first one gets it.
    */
    for (HousesType other = HOUSE_MULTI1; other < house; other++) {
        HouseSettings const* others = Settings_For(other);
        if (others != NULL && !others->IsSpectator && others->StartWaypoint == settings->StartWaypoint) {
            return -1;
        }
    }
    return settings->StartWaypoint;
}

bool SpawnerClass::Is_Spectator(HousesType house) const
{
    HouseSettings const* settings = Settings_For(house);
    return settings != NULL && settings->IsSpectator;
}

bool SpawnerClass::Has_Spectators() const
{
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (Is_Spectator((HousesType)(HOUSE_MULTI1 + i))) {
            return true;
        }
    }
    return false;
}

bool SpawnerClass::Has_Observer_Radar(HouseClass const* house) const
{
    return house->IsDefeated && (IsDeadPlayersRadar || Is_Spectator(house->Class->House));
}

bool SpawnerClass::Can_Build_Off(HousesType house, HouseClass const* other) const
{
    return other->Class->House == house
           || ((IsBuildOffAlly || (Session.Type == GAME_NORMAL && Rule.MissionPorts.BuildOffAlly))
               && other->Is_Ally(house));
}

bool SpawnerClass::Is_Tracking_Statistics() const
{
    return IsClientGame && !IsSinglePlayer;
}

void SpawnerClass::On_Connection_Lost(HousesType house)
{
    IsConnectionLost = true;
    if (Settings_For(house) != NULL) {
        ConnectionsLost[house - HOUSE_MULTI1] = true;
    }
}

void SpawnerClass::On_Out_Of_Sync()
{
    IsOutOfSync = true;

    /*
    **	The snapshots of the players can be compared to find out what went wrong.
    */
    if (IsClientGame) {
        Write_Map_Snapshot();
    }
}

bool SpawnerClass::Can_Ally_With_Computer() const
{
    return IsActive && !IsSinglePlayer && (IsFixAIAlly || Session.Type == GAME_SKIRMISH);
}

bool SpawnerClass::Is_Speed_Locked() const
{
    return IsClientGame && (!IsHost || IsQuickMatch) && !Session.Play
           && (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) && Session.NumPlayers > 1;
}

bool SpawnerClass::Is_Auto_Resign() const
{
    return IsClientGame && !IsSinglePlayer && !In_Coop_Mode();
}

const char* SpawnerClass::Shown_Name(const char* name) const
{
    return IsQuickMatch ? "Player" : name;
}

bool SpawnerClass::Can_Send_Chat(const char* text) const
{
    static const char* const _allowed[] = {
        "f",        "b",         "fb",         "fb?",        "front",      "back",     "base",      "home",
        "help",     "chinook",   "cy",         "nook",       "heli",       "south",    "north",     "east",
        "west",     "bottom",    "top",        "left",       "right",      "ally",     "a",         "yellow",
        "blue",     "red",       "green",      "orange",     "grey",       "gray",     "teal",      "brown",
        "go",       "gogo",      "attack",     "ally me",    "go south",   "go north", "i tank",    "i build",
        "you tank", "you build", "make tanks", "make helis", "tank",       "build",    "ref",       "refinery",
        "ore",      "ore space", "ref space",  "space",      "make depot", "depot",    "v2",        "make v2",
        "make cy",  "take cy",   "take depot", "repair",     "engi",       "use engi", "send cy",   "need cy",
        "wait",     "spec",      "specs",      "n",          "s",          "apc",      "transport", "make boats",
        "boats",    "cruisers",  "gg",
    };

    if (!IsChatMuted) {
        return true;
    }
    if (PlayerPtr->IsDefeated) {
        return false;
    }

    size_t length = strlen(text);
    while (length > 0 && text[length - 1] == ' ') {
        length--;
    }
    for (int i = 0; i < ARRAY_SIZE(_allowed); i++) {
        if (strlen(_allowed[i]) == length && strnicmp(_allowed[i], text, length) == 0) {
            return true;
        }
    }
    return false;
}

bool SpawnerClass::Is_Paranoia_Disabled() const
{
    return IsActive && !IsSinglePlayer && (HasPresetAllies || Can_Ally_With_Computer());
}

#ifdef NETWORKING
/*
** The IP address and port of a player.
*/
struct SpawnerPeer
{
    uint32_t IP;   // In network byte order.
    uint16_t Port; // In network byte order.
    bool IsMuted;
};

/*
** Sends the packets of a spawned game over UDP. Players are known to the game by their number instead of by their IP
** address, because several of them can share one. The packets go straight to the other players, or through a CnCNet
** tunnel server. A tunnel identifies players by the port in SPAWN.INI, and every packet starts with the numbers of the
** sender and the receiver.
*/
class SpawnerInterfaceClass : public UDPInterfaceClass
{
public:
    SpawnerInterfaceClass()
        : IsTunneled(false)
        , PeerCount(0)
    {
        memset(&Tunnel, 0, sizeof(Tunnel));
        memset(&Local, 0, sizeof(Local));
        memset(Peers, 0, sizeof(Peers));
    }

    virtual void Broadcast(void* buffer, int buffer_len)
    {
        for (int i = 0; i < PeerCount; i++) {
            unsigned char address[64] = {0};
            address[4] = i + 1;
            WriteTo(buffer, buffer_len, address);
        }
    }

    /*
    ** Adds the next player, and returns the address that the game knows them by.
    */
    IPXAddressClass Add_Peer(SpawnerPeer const& peer)
    {
        NetNumType net = {0};
        NetNodeType node = {0};

        Peers[PeerCount++] = peer;
        node[0] = PeerCount;
        return IPXAddressClass(net, node);
    }

    SpawnerPeer const* Find_Peer(int number) const
    {
        return number >= 1 && number <= PeerCount ? &Peers[number - 1] : NULL;
    }

    bool IsTunneled;
    SpawnerPeer Tunnel;
    SpawnerPeer Local;

protected:
    enum
    {
        TUNNEL_HEADER = 4
    };

    virtual unsigned short Local_Port(void) const
    {
        return IsTunneled ? 0 : ntoh16(Local.Port);
    }

    virtual int Encode_Packet(const WinsockBufferType& packet, unsigned char* datagram, sockaddr_in& to) const
    {
        SpawnerPeer const* peer = Find_Peer(packet.Address[4]);
        if (peer == NULL) {
            return 0;
        }

        SpawnerPeer const& target = IsTunneled ? Tunnel : *peer;
        memset(&to, 0, sizeof(to));
        to.sin_family = AF_INET;
        to.sin_port = target.Port;
        to.sin_addr.s_addr = target.IP;

        int header = 0;
        if (IsTunneled) {
            memcpy(datagram, &Local.Port, 2);
            memcpy(datagram + 2, &peer->Port, 2);
            header = TUNNEL_HEADER;
        }
        memcpy(datagram + header, packet.Buffer, packet.BufferLen);
        return packet.BufferLen + header;
    }

    virtual int Decode_Packet(unsigned char* datagram, int length, const sockaddr_in& from, unsigned char* address)
    {
        int number = 0;

        if (IsTunneled) {
            if (length <= TUNNEL_HEADER || from.sin_addr.s_addr != Tunnel.IP || from.sin_port != Tunnel.Port
                || memcmp(datagram + 2, &Local.Port, 2) != 0) {
                return 0;
            }
            for (int i = 0; i < PeerCount; i++) {
                if (memcmp(datagram, &Peers[i].Port, 2) == 0) {
                    number = i + 1;
                    break;
                }
            }
            length -= TUNNEL_HEADER;
            memmove(datagram, datagram + TUNNEL_HEADER, length);
        } else {
            int same_ip = 0;
            int last = 0;
            for (int i = 0; i < PeerCount; i++) {
                if (Peers[i].IP == from.sin_addr.s_addr) {
                    if (Peers[i].Port == from.sin_port) {
                        number = i + 1;
                        break;
                    }
                    same_ip++;
                    last = i + 1;
                }
            }

            /*
            ** A router can change the port of a player. Reply to the one they really use.
            */
            if (number == 0 && same_ip == 1) {
                number = last;
                Peers[number - 1].Port = from.sin_port;
            }
        }

        if (number == 0) {
            return 0;
        }
        address[4] = number;
        return length;
    }

private:
    SpawnerPeer Peers[MAX_PLAYERS - 1];
    int PeerCount;
};

/*
** Reads the IP address and port of a player or a tunnel. Returns false if there is no valid one.
*/
static bool Read_Peer(CCINIClass& ini, const char* section, SpawnerPeer& peer)
{
    char text[32];
    unsigned char ip[4];
    char extra;

    ini.Get_String(section, "Ip", "", text, sizeof(text));
    if (sscanf(text, "%hhu.%hhu.%hhu.%hhu%c", &ip[0], &ip[1], &ip[2], &ip[3], &extra) != 4) {
        return false;
    }

    int port = ini.Get_Int(section, "Port", 1234);
    if (port <= 0 || port > 65535) {
        return false;
    }

    memcpy(&peer.IP, ip, sizeof(peer.IP));
    peer.Port = hton16(port);
    peer.IsMuted = ini.Get_Bool(section, "Ignored", false);
    return true;
}

static bool Is_Ignored_Sender_Blocked(PlayerColorType senderColor)
{
    for (HousesType house = HOUSE_MULTI1; house < HOUSE_COUNT; house++) {
        HouseClass* hptr = HouseClass::As_Pointer(house);
        if (hptr != NULL && hptr->RemapColor == senderColor) {
            return hptr->IsDefeated;
        }
    }
    return false;
}

bool Spawner_Is_Muted(IPXAddressClass& address, const char* text, PlayerColorType senderColor)
{
    if (!Spawner.IsClientGame || Session.Type != GAME_INTERNET || PacketTransport == NULL) {
        return false;
    }

    NetNumType net;
    NetNodeType node;
    address.Get_Address(net, node);
    SpawnerPeer const* peer = static_cast<SpawnerInterfaceClass*>(PacketTransport)->Find_Peer(node[0]);
    bool const isIgnored = peer != NULL && peer->IsMuted;
    bool const senderBlocked = isIgnored && Is_Ignored_Sender_Blocked(senderColor);
    return !Chat_Ignored_Message_Allowed(isIgnored, Spawner.IsIgnoredShortPhrases, senderBlocked, text);
}
#endif

bool SpawnerClass::Start_Network(CCINIClass& ini)
{
#ifdef NETWORKING
    delete PacketTransport;
    PacketTransport = NULL;

    SpawnerInterfaceClass* transport = new SpawnerInterfaceClass;
    PacketTransport = transport;

    int port = ini.Get_Int(SETTINGS, "Port", 1234);
    if (port <= 0 || port > 65535) {
        return Fail("SPAWN.INI has an invalid port.");
    }
    transport->Local.Port = hton16(port);

    /*
    ** The client leaves the section empty when no tunnel is used.
    */
    char tunnel[32];
    ini.Get_String("Tunnel", "Ip", "", tunnel, sizeof(tunnel));
    if (tunnel[0] != '\0' && strcmp(tunnel, "0.0.0.0") != 0) {
        if (!Read_Peer(ini, "Tunnel", transport->Tunnel)) {
            return Fail("SPAWN.INI has an invalid tunnel address.");
        }
        transport->IsTunneled = true;
    }

    for (int i = 1; i < Session.Players.Count(); i++) {
        char section[16];
        SpawnerPeer peer;

        sprintf(section, "Other%d", i);
        memset(&peer, 0, sizeof(peer));

        /*
        ** The tunnel only needs the number of the player, which is in the port.
        */
        if (!Read_Peer(ini, section, peer)) {
            int id = ini.Get_Int(section, "Port", 0);
            if (!transport->IsTunneled || id <= 0 || id > 65535) {
                return Fail("SPAWN.INI has a player with an invalid address.");
            }
            peer.Port = hton16(id);
            peer.IsMuted = ini.Get_Bool(section, "Ignored", false);
        }
        Session.Players[i]->Address = transport->Add_Peer(peer);
    }

    /*
    ** Internet games manage the socket outside of the connection manager.
    */
    if (!transport->Init() || !transport->Open_Socket(0) || !transport->Start_Listening()) {
        return Fail("The network connection could not be opened.");
    }
    transport->Discard_In_Buffers();
    transport->Discard_Out_Buffers();

    if (!Init_Network()) {
        return Fail("The network could not be set up.");
    }
    Ipx.Set_Timing(30, (unsigned)-1, 600);
    return true;
#else
    return Fail("This version of the game has no network support.");
#endif
}
