#include "../redalert/lobby.h"
#include <map>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

static int Errors = 0;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "Line %d: %s is false\n", __LINE__, #condition);                                           \
            Errors++;                                                                                                  \
        }                                                                                                              \
    } while (0)

static LobbySettings Make_Settings()
{
    LobbySettings settings;
    strcpy(settings.Description, "Treasure Isle (Med)");
    strcpy(settings.Filename, "SCM01EA.INI");
    strcpy(settings.Digest, "abcdefghijklmnopqrstuvwxyz01234");
    settings.FileLength = 0x12345678;
    settings.IsOfficial = true;
    settings.Starts = 0xFFFF;
    settings.Seed = 0xFEDCBA98;
    settings.Credits = 10000;
    settings.Options = LOBBY_BASES | LOBBY_AFTERMATH;
    settings.Special = 0x80000001;
    settings.Version = 0x30004;
    settings.TechLevel = 10;
    settings.UnitCount = 6;
    settings.GameSpeed = 3;
    return settings;
}

static LobbyClass Make_Lobby(int players)
{
    LobbyClass lobby;
    lobby.Host_Game("Host", 2, 5, LOBBY_SLOTS);
    lobby.Set_Settings(Make_Settings());
    for (int i = 1; i < players; i++) {
        char name[LOBBY_NAME_MAX];
        sprintf(name, "Guest%d", i);
        lobby.Add_Player(name, i % LOBBY_COUNTRIES, i);
    }
    return lobby;
}

static LobbyRequest Confirm(LobbyClass const& lobby, uint32_t sequence)
{
    LobbyRequest request;
    request.Revision = lobby.Get_Revision();
    request.Sequence = sequence;
    request.IsReady = true;
    return request;
}

/*
** Reads a value from the text like the INI class does.
*/
static std::string Value(std::string const& text, char const* section, char const* key)
{
    std::string current;
    for (size_t start = 0; start < text.size();) {
        size_t const end = text.find("\r\n", start);
        std::string const line = text.substr(start, end - start);
        start = end + 2;
        if (!line.empty() && line[0] == '[') {
            current = line.substr(1, line.size() - 2);
        } else if (current == section && line.compare(0, strlen(key) + 1, std::string(key) + "=") == 0) {
            return line.substr(strlen(key) + 1);
        }
    }
    return "";
}

static void Test_State()
{
    LobbyClass host = Make_Lobby(LOBBY_SLOTS - 2);
    host.Set_Computer_Players(2, LOBBY_AI_HARD);
    host.Change_Slot(LOBBY_SLOTS - 1, 3, 15, 7, 2);

    unsigned char data[LOBBY_STATE_SIZE];
    unsigned char copy[LOBBY_STATE_SIZE];
    host.Write_State(data);

    LobbyClass guest;
    CHECK(guest.Read_State(data, sizeof(data)) == LobbyClass::READ_OK);
    guest.Write_State(copy);
    CHECK(memcmp(data, copy, sizeof(data)) == 0);
    CHECK(guest.Get_Revision() == host.Get_Revision());
    CHECK(guest.Has_Same_Settings(host));
    CHECK(guest.Settings().Seed == 0xFEDCBA98 && guest.Settings().Special == 0x80000001);
    CHECK(guest.Spawn_Settings("Guest3", "A.INI") == host.Spawn_Settings("Guest3", "A.INI"));

    /*
    ** The same state can arrive twice, but an older one changes nothing.
    */
    CHECK(guest.Read_State(data, sizeof(data)) == LobbyClass::READ_OK);
    host.Remove_Player("Guest1");
    host.Write_State(copy);
    CHECK(guest.Read_State(copy, sizeof(copy)) == LobbyClass::READ_OK);
    CHECK(guest.Read_State(data, sizeof(data)) == LobbyClass::READ_OLD);
    CHECK(guest.Find_Player("Guest1") == -1);

    CHECK(guest.Read_State(data, sizeof(data) - 1) == LobbyClass::READ_INVALID);
    CHECK(guest.Read_State(data, 0) == LobbyClass::READ_INVALID);
}

/*
** Damaged messages may only be refused or give a lobby that is safe to use.
*/
static void Test_Damaged_State()
{
    LobbyClass host = Make_Lobby(9);
    host.Set_Computer_Players(3, LOBBY_AI_EASY);
    unsigned char good[LOBBY_STATE_SIZE];
    host.Write_State(good);

    int accepted = 0;
    srand(1);
    for (int i = 0; i < 300000; i++) {
        unsigned char data[LOBBY_STATE_SIZE];
        memcpy(data, good, sizeof(data));
        int const changes = 1 + rand() % 4;
        for (int j = 0; j < changes; j++) {
            data[rand() % sizeof(data)] = (unsigned char)rand();
        }

        LobbyClass guest;
        if (guest.Read_State(data, sizeof(data)) != LobbyClass::READ_OK) {
            CHECK(guest.Get_Revision() == 0);
            continue;
        }
        accepted++;

        bool colors[LOBBY_COLORS] = {false};
        for (int k = 0; k < LOBBY_SLOTS; k++) {
            LobbySlot const& slot = guest.Slot(k);
            CHECK(memchr(slot.Name, '\0', sizeof(slot.Name)) != NULL);
            CHECK(guest.Country_Of(k) >= 0 && guest.Country_Of(k) < LOBBY_COUNTRIES);
            if (slot.Color != LOBBY_RANDOM) {
                CHECK(slot.Color < LOBBY_COLORS && !colors[slot.Color]);
                colors[slot.Color] = true;
            }
        }
        CHECK(memchr(guest.Settings().Description, '\0', LOBBY_DESCRIPTION_MAX) != NULL);
        CHECK(memchr(guest.Settings().Digest, '\0', LOBBY_DIGEST_MAX) != NULL);
        CHECK(strpbrk(guest.Settings().Filename, "\\/:") == NULL);
        if (i % 50 == 0) {
            CHECK(!guest.Spawn_Settings("Host", guest.Settings().Filename).empty());
        }
    }
    printf("%d damaged messages were still valid\n", accepted);

    static char const* const _names[] = {"..\\A.INI", "/A.INI", "C:A.INI", "..", "A B.INI", "A.INI\n", ""};
    for (int i = 0; i < (int)(sizeof(_names) / sizeof(_names[0])); i++) {
        LobbySettings settings = Make_Settings();
        memset(settings.Filename, 0, sizeof(settings.Filename));
        strcpy(settings.Filename, _names[i]);
        host.Set_Settings(settings);
        host.Write_State(good);
        LobbyClass guest;
        CHECK(guest.Read_State(good, sizeof(good)) == LobbyClass::READ_INVALID);
    }
}

static void Test_Players()
{
    LobbyClass lobby = Make_Lobby(1);
    CHECK(lobby.Player_Count() == 1);
    CHECK(lobby.Waiting_For() == NULL);

    /*
    ** Someone who wants a used color gets the first free one.
    */
    CHECK(lobby.Add_Player("A", 1, 5) == 1 && lobby.Slot(1).Color == 0);
    CHECK(lobby.Add_Player("B", 1, 0) == 2 && lobby.Slot(2).Color == 1);
    CHECK(lobby.Add_Player("C", 99, 99) == 3 && lobby.Slot(3).Color == 2 && lobby.Slot(3).Country == LOBBY_RANDOM);
    CHECK(lobby.Add_Player("A", 1, 9) == -1);
    CHECK(lobby.Add_Player("", 1, 9) == -1);

    lobby.Remove_Player("A");
    CHECK(lobby.Find_Player("A") == -1);
    CHECK(lobby.Add_Player("D", 1, 0) == 1 && lobby.Slot(1).Color == 0);
    lobby.Remove_Player("Host");
    CHECK(lobby.Find_Player("Host") == 0);

    /*
    ** Computer players fill the rest, and make room again.
    */
    lobby.Set_Computer_Players(20, LOBBY_AI_NORMAL);
    CHECK(lobby.Computer_Count() == 12);
    CHECK(lobby.Add_Player("E", 1, 9) == -1);
    lobby.Set_Computer_Players(11, LOBBY_AI_NORMAL);
    CHECK(lobby.Add_Player("E", 1, 9) == LOBBY_SLOTS - 1);

    lobby.Host_Game("Host", 0, 0, 8);
    lobby.Set_Computer_Players(16, LOBBY_AI_EASY);
    CHECK(lobby.Computer_Count() == 7);

    uint32_t const revision = lobby.Get_Revision();
    lobby.Set_Computer_Players(7, LOBBY_AI_EASY);
    CHECK(lobby.Get_Revision() == revision);
}

static void Test_Requests()
{
    LobbyClass lobby = Make_Lobby(3);
    CHECK(strcmp(lobby.Waiting_For(), "Guest1") == 0);
    CHECK(!lobby.Is_Up_To_Date("Guest1"));
    CHECK(lobby.Is_Up_To_Date("Host"));

    /*
    ** Being ready is a change, so everybody has to confirm once more.
    */
    for (uint32_t sequence = 1; sequence <= 3; sequence++) {
        LobbyRequest const request = Confirm(lobby, sequence);
        CHECK(lobby.Apply_Request("Guest1", request));
        CHECK(lobby.Apply_Request("Guest2", request));
    }
    CHECK(lobby.Waiting_For() == NULL);

    /*
    ** Late, repeated and impossible requests do nothing.
    */
    CHECK(!lobby.Apply_Request("Guest1", Confirm(lobby, 3)));
    CHECK(!lobby.Apply_Request("Guest1", Confirm(lobby, 2)));
    CHECK(!lobby.Apply_Request("Nobody", Confirm(lobby, 9)));
    CHECK(!lobby.Apply_Request("Host", Confirm(lobby, 9)));
    LobbyRequest future = Confirm(lobby, 9);
    future.Revision++;
    CHECK(!lobby.Apply_Request("Guest1", future));
    CHECK(lobby.Waiting_For() == NULL);

    /*
    ** Being ready for older settings doesn't count.
    */
    LobbyRequest const old = Confirm(lobby, 10);
    LobbySettings settings = Make_Settings();
    settings.Credits = 5000;
    lobby.Set_Settings(settings);
    CHECK(!lobby.Slot(1).IsReady && !lobby.Slot(2).IsReady && lobby.Slot(0).IsReady);
    CHECK(lobby.Apply_Request("Guest1", old));
    CHECK(!lobby.Slot(1).IsReady);
    CHECK(lobby.Apply_Request("Guest1", Confirm(lobby, 11)));
    CHECK(lobby.Slot(1).IsReady);

    /*
    ** Guest1 has color 1 and Guest2 color 2.
    */
    LobbyRequest change = Confirm(lobby, 12);
    change.IsChange = true;
    change.Country = LOBBY_RANDOM;
    change.Color = 9;
    change.Start = 4;
    change.Team = 1;
    CHECK(lobby.Apply_Request("Guest1", change));
    CHECK(lobby.Slot(1).Color == 9 && lobby.Slot(1).Start == 4 && lobby.Slot(1).Team == 1);
    CHECK(lobby.Slot(1).Country == LOBBY_RANDOM);

    change.Revision = lobby.Get_Revision();
    CHECK(lobby.Apply_Request("Guest2", change));
    CHECK(lobby.Slot(2).Color == 2 && lobby.Slot(2).Start == LOBBY_RANDOM && lobby.Slot(2).Team == 1);

    change.Sequence = 13;
    change.Color = LOBBY_RANDOM;
    CHECK(lobby.Apply_Request("Guest1", change));
    CHECK(lobby.Slot(1).Color == 9);

    /*
    ** A computer player makes way.
    */
    lobby.Set_Slot_Type(3, LOBBY_AI_HARD);
    lobby.Change_Slot(3, 1, 12, 6, LOBBY_NO_TEAM);
    CHECK(lobby.Slot(3).Color == 12 && lobby.Slot(3).Start == 6);
    change.Sequence = 14;
    change.Color = 12;
    change.Start = 6;
    CHECK(lobby.Apply_Request("Guest1", change));
    CHECK(lobby.Slot(1).Color == 12 && lobby.Slot(3).Color == 9);
    CHECK(lobby.Slot(1).Start == 6 && lobby.Slot(3).Start == LOBBY_RANDOM);

    /*
    ** Another map can have fewer start positions.
    */
    settings.Starts = 0x000F;
    lobby.Set_Settings(settings);
    CHECK(lobby.Slot(1).Start == LOBBY_RANDOM);
    lobby.Change_Slot(1, 1, 12, 6, LOBBY_NO_TEAM);
    CHECK(lobby.Slot(1).Start == LOBBY_RANDOM);

    /*
    ** Messages.
    */
    unsigned char data[LOBBY_REQUEST_SIZE];
    change.Start = LOBBY_RANDOM;
    change.Write(data);
    LobbyRequest copy;
    CHECK(copy.Read(data, sizeof(data)));
    CHECK(copy.Revision == change.Revision && copy.Sequence == 14 && copy.IsReady && copy.IsChange);
    CHECK(copy.Country == LOBBY_RANDOM && copy.Color == 12 && copy.Start == LOBBY_RANDOM && copy.Team == 1);
    CHECK(!copy.Read(data, sizeof(data) - 1));
    for (int i = 8; i < LOBBY_REQUEST_SIZE; i++) {
        unsigned char const old_value = data[i];
        data[i] = 100;
        CHECK(!copy.Read(data, sizeof(data)));
        data[i] = old_value;
    }
}

static void Test_Spawn_Settings()
{
    LobbyClass lobby;
    lobby.Host_Game("Host", 2, 5, LOBBY_SLOTS);
    lobby.Set_Settings(Make_Settings());
    lobby.Add_Player("Low", 1, 0);
    lobby.Add_Player("High;\n", LOBBY_RANDOM, 9);
    lobby.Set_Computer_Players(3, LOBBY_AI_NORMAL);
    lobby.Set_Slot_Type(3, LOBBY_AI_EASY);
    lobby.Set_Slot_Type(5, LOBBY_AI_HARD);

    int order[LOBBY_SLOTS];
    CHECK(lobby.House_Order(order) == 6);
    CHECK(order[0] == 1 && order[1] == 0 && order[2] == 2 && order[3] == 3 && order[4] == 4 && order[5] == 5);

    LobbySettings colored = Make_Settings();
    colored.TrueGrayHouse = 0;
    colored.DirtyGreenHouse = 3;
    lobby.Set_Settings(colored);
    std::string text = lobby.Spawn_Settings("Low", "OTHER.INI");
    CHECK(Value(text, "Settings", "TrueGrayHouse") == "13");
    CHECK(Value(text, "Settings", "DirtyGreenHouse") == "15");
    CHECK(Value(text, "Settings", "Lobby") == "Yes");
    CHECK(Value(text, "Settings", "Scenario") == "OTHER.INI");
    CHECK(Value(text, "Settings", "Name") == "Low");
    CHECK(Value(text, "Settings", "Color") == "0");
    CHECK(Value(text, "Settings", "Side") == "1");
    CHECK(Value(text, "Settings", "AIPlayers") == "3");
    CHECK(Value(text, "Settings", "Bases") == "Yes");
    CHECK(Value(text, "Settings", "Crates") == "No");
    CHECK(Value(text, "Settings", "SuperTeslaFix") == "No");
    CHECK(Value(text, "Other1", "Name") == "Host");
    CHECK(Value(text, "Other2", "Name") == "High__");
    CHECK(Value(text, "Other3", "Name") == "");
    CHECK(Value(text, "HouseColors", "Multi4") == "");
    CHECK(Value(text, "HouseHandicaps", "Multi3") == "");
    CHECK(Value(text, "HouseHandicaps", "Multi4") == "2");
    CHECK(Value(text, "HouseHandicaps", "Multi5") == "1");
    CHECK(Value(text, "HouseHandicaps", "Multi6") == "0");
    CHECK(text.find("_Alliances") == std::string::npos);
    lobby.Set_Settings(Make_Settings());
    CHECK(Value(lobby.Spawn_Settings("Low", "OTHER.INI"), "Settings", "TrueGrayHouse") == "");

    /*
    ** The rows and the houses have another order: Host is Multi2 and Low is Multi1.
    */
    lobby.Change_Slot(0, 2, 5, 3, 0);
    lobby.Change_Slot(1, 1, 0, 8, 1);
    lobby.Change_Slot(5, 4, 7, 11, 0);
    text = lobby.Spawn_Settings("Host", "SCM01EA.INI");
    CHECK(Value(text, "SpawnLocations", "Multi1") == "8");
    CHECK(Value(text, "SpawnLocations", "Multi2") == "3");
    CHECK(Value(text, "SpawnLocations", "Multi3") == "");
    CHECK(Value(text, "SpawnLocations", "Multi6") == "11");
    CHECK(Value(text, "Multi2_Alliances", "HouseAllyOne") == "17");
    CHECK(Value(text, "Multi2_Alliances", "HouseAllyTwo") == "");
    CHECK(Value(text, "Multi6_Alliances", "HouseAllyOne") == "13");
    CHECK(Value(text, "Multi1_Alliances", "HouseAllyOne") == "");
    CHECK(Value(text, "HouseCountries", "Multi6") == "4");
    CHECK(Value(text, "HouseColors", "Multi6") == "7");

    /*
    ** Once one computer player has a color, all of them get one that is free.
    */
    std::map<std::string, int> colors;
    colors["0"]++;
    colors["5"]++;
    colors["9"]++;
    colors[Value(text, "HouseColors", "Multi4")]++;
    colors[Value(text, "HouseColors", "Multi5")]++;
    colors[Value(text, "HouseColors", "Multi6")]++;
    CHECK(colors.size() == 6 && colors.count("") == 0);

    LobbySettings settings = lobby.Settings();
    settings.Options = LOBBY_ALL_OPTIONS;
    lobby.Set_Settings(settings);
    text = lobby.Spawn_Settings("Host", "SCM01EA.INI");
    CHECK(text.find("=No") == std::string::npos);
    CHECK(Value(text, "SpawnLocations", "Multi1") == "");
}

/*
** A host and 15 guests over a network that loses, repeats and reorders messages.
*/
static void Test_Network()
{
    struct Message
    {
        int To; // 0 is the host.
        int From;
        std::vector<unsigned char> Data;
    };

    for (int seed = 0; seed < 200; seed++) {
        srand(seed);
        LobbyClass host = Make_Lobby(LOBBY_SLOTS);
        std::vector<LobbyClass> guests(LOBBY_SLOTS);
        std::vector<Message> network;
        uint32_t sequences[LOBBY_SLOTS] = {0};
        bool is_quiet = false;
        int step = 0;

        for (; step < 5000; step++) {
            is_quiet = step >= 300;

            if (!is_quiet && rand() % 10 == 0) {
                LobbySettings settings = host.Settings();
                settings.Credits = rand() % 10000;
                settings.Starts = rand() & 0xFFFF;
                host.Set_Settings(settings);
            }
            for (int i = 1; i < LOBBY_SLOTS; i++) {
                Message message;
                char name[LOBBY_NAME_MAX];
                sprintf(name, "Guest%d", i);
                message.From = 0;
                message.To = i;
                if (!host.Is_Up_To_Date(name) || !host.Slot(i).IsReady) {
                    message.Data.resize(LOBBY_STATE_SIZE);
                    host.Write_State(&message.Data[0]);
                    network.push_back(message);
                }
                if (!is_quiet && rand() % 10 == 0 && guests[i].Get_Revision() != 0) {
                    LobbyRequest request = Confirm(guests[i], ++sequences[i]);
                    request.IsChange = true;
                    request.Color = rand() % LOBBY_COLORS;
                    request.Start = rand() % LOBBY_SLOTS;
                    request.Team = rand() % LOBBY_TEAMS;
                    message.From = i;
                    message.To = 0;
                    message.Data.resize(LOBBY_REQUEST_SIZE);
                    request.Write(&message.Data[0]);
                    network.push_back(message);
                }
            }

            for (int count = (int)network.size(); count > 0 && !network.empty(); count--) {
                int const index = rand() % network.size();
                Message const message = network[index];
                if (rand() % 5 != 0) {
                    network.erase(network.begin() + index);
                }
                if (rand() % 4 == 0) {
                    continue;
                }
                if (message.To == 0) {
                    char name[LOBBY_NAME_MAX];
                    LobbyRequest request;
                    sprintf(name, "Guest%d", message.From);
                    CHECK(request.Read(&message.Data[0], (int)message.Data.size()));
                    host.Apply_Request(name, request);
                } else {
                    LobbyClass& guest = guests[message.To];
                    if (guest.Read_State(&message.Data[0], (int)message.Data.size()) == LobbyClass::READ_OK) {
                        Message reply;
                        reply.From = message.To;
                        reply.To = 0;
                        reply.Data.resize(LOBBY_REQUEST_SIZE);
                        Confirm(guest, ++sequences[message.To]).Write(&reply.Data[0]);
                        network.push_back(reply);
                    }
                }
            }
            if (is_quiet && host.Waiting_For() == NULL) {
                break;
            }
        }

        CHECK(host.Waiting_For() == NULL);
        for (int i = 1; i < LOBBY_SLOTS; i++) {
            CHECK(guests[i].Get_Revision() == host.Get_Revision());
            CHECK(guests[i].Spawn_Settings("Host", "A.INI") == host.Spawn_Settings("Host", "A.INI"));
        }
    }
}

static void Test_Extension()
{
    /*
    ** The host applies its configured AI difficulty instead of keeping the classic default.
    */
    LobbyClass host;
    host.Host_Game("Host", 2, 5, LOBBY_SLOTS);
    host.Add_Player("Guest1", 0, 1);
    host.Add_Player("Guest2", 0, 0);
    host.Add_Player("Guest3", 0, 3);
    LobbySettings settings = Make_Settings();
    settings.AIDifficulty = 0;
    host.Set_Settings(settings);
    CHECK(host.Settings().AIDifficulty == 0);
    CHECK(host.Has_Extension());
    CHECK(host.Get_Applied_Extension() == 0);

    /*
    ** Changing another setting keeps the difficulty.
    */
    settings.Credits += 100;
    host.Set_Settings(settings);
    CHECK(host.Settings().AIDifficulty == 0);
    uint32_t const revision = host.Get_Revision();
    CHECK(revision != 0);

    unsigned char extension[LOBBY_EXTENSION_SIZE];
    unsigned char state[LOBBY_STATE_SIZE];
    int const extension_length = host.Write_Extension(extension);
    CHECK(extension_length == LOBBY_EXTENSION_BASE_SIZE);
    host.Write_State(state);

    /*
    ** A guest keeps the classic value until it has applied the host's extension.
    */
    LobbyClass guest;
    CHECK(guest.Read_State(state, sizeof(state)) == LobbyClass::READ_OK);
    CHECK(guest.Settings().AIDifficulty == 2);
    CHECK(!guest.Has_Extension());
    CHECK(guest.Get_Applied_Extension() != revision);

    unsigned char truncated[LOBBY_EXTENSION_BASE_SIZE - 1];
    memcpy(truncated, extension, sizeof(truncated));
    CHECK(!guest.Apply_Extension(truncated, sizeof(truncated)));
    CHECK(guest.Settings().AIDifficulty == 2);

    CHECK(guest.Apply_Extension(extension, extension_length));
    CHECK(guest.Settings().AIDifficulty == 0);
    CHECK(guest.Has_Extension());
    CHECK(guest.Get_Applied_Extension() == revision);
    CHECK(guest.Spawn_Settings("Host", "A.INI") == host.Spawn_Settings("Host", "A.INI"));

    /*
    ** The classic defaults are unchanged when the host keeps difficulty 2.
    */
    LobbySettings classic = Make_Settings();
    host.Set_Settings(classic);
    CHECK(!host.Has_Extension());
    CHECK(host.Settings().AIDifficulty == 2);
    host.Write_State(state);
    LobbyClass classic_guest;
    CHECK(classic_guest.Read_State(state, sizeof(state)) == LobbyClass::READ_OK);
    CHECK(classic_guest.Settings().AIDifficulty == 2);

    /*
    ** An extension for an older revision is rejected and leaves the guest unchanged.
    */
    LobbyClass second = Make_Lobby(1);
    settings = Make_Settings();
    settings.AIDifficulty = 1;
    second.Set_Settings(settings);
    unsigned char old_extension[LOBBY_EXTENSION_SIZE];
    int const old_length = second.Write_Extension(old_extension);
    unsigned char old_state[LOBBY_STATE_SIZE];
    second.Write_State(old_state);

    LobbyClass stale;
    CHECK(stale.Read_State(old_state, sizeof(old_state)) == LobbyClass::READ_OK);
    CHECK(stale.Apply_Extension(old_extension, old_length));
    CHECK(stale.Settings().AIDifficulty == 1);

    settings.Credits += 50;
    second.Set_Settings(settings);
    CHECK(second.Get_Revision() != stale.Get_Revision());
    second.Write_State(state);
    CHECK(stale.Read_State(state, sizeof(state)) == LobbyClass::READ_OK);
    CHECK(stale.Settings().AIDifficulty == 2);
    CHECK(!stale.Has_Extension());
    CHECK(!stale.Apply_Extension(old_extension, old_length));
    CHECK(stale.Get_Applied_Extension() != stale.Get_Revision());

    /*
    ** A hello announces support and the applied revision, and rejects other data.
    */
    LobbyHello hello;
    hello.Features = LOBBY_FEATURES_SUPPORTED;
    hello.AppliedRevision = stale.Get_Revision();
    unsigned char hello_data[LOBBY_HELLO_SIZE];
    hello.Write(hello_data);
    LobbyHello read;
    CHECK(read.Read(hello_data, sizeof(hello_data)));
    CHECK(read.Features == LOBBY_FEATURES_SUPPORTED);
    CHECK(read.AppliedRevision == stale.Get_Revision());
    CHECK(!read.Read(hello_data, sizeof(hello_data) - 1));
    hello_data[0] ^= 0xFF;
    CHECK(!read.Read(hello_data, sizeof(hello_data)));

    /*
    ** Independent TrueGrayHouse and DirtyGreenHouse assignments travel in the extension,
    ** are validated, keep the revision gate and leave the classic state bytes unchanged.
    */
    LobbySettings colored = Make_Settings();
    colored.TrueGrayHouse = 1;
    colored.DirtyGreenHouse = 3;
    host.Set_Settings(colored);
    CHECK(host.Has_Extra_Colors());
    CHECK(host.Has_Extension());
    CHECK(host.Required_Features() == (LOBBY_FEATURE_AI_DIFFICULTY | LOBBY_FEATURE_EXTRA_COLORS));
    unsigned char colored_extension[LOBBY_EXTENSION_SIZE];
    unsigned char colored_state[LOBBY_STATE_SIZE];
    int const colored_length = host.Write_Extension(colored_extension);
    CHECK(colored_length == LOBBY_EXTENSION_SIZE);
    host.Write_State(colored_state);
    /*
    ** Set_Settings bumps the revision, so compare against a classic lobby at the same
    ** revision: the classic state bytes do not carry the extra colors.
    */
    LobbyClass plain_colors;
    CHECK(plain_colors.Read_State(colored_state, sizeof(colored_state)) == LobbyClass::READ_OK);
    unsigned char plain_state[LOBBY_STATE_SIZE];
    plain_colors.Write_State(plain_state);
    CHECK(memcmp(colored_state, plain_state, sizeof(colored_state)) == 0);

    LobbyClass colored_guest;
    CHECK(colored_guest.Read_State(colored_state, sizeof(colored_state)) == LobbyClass::READ_OK);
    CHECK(colored_guest.Settings().TrueGrayHouse == -1);
    CHECK(colored_guest.Settings().DirtyGreenHouse == -1);
    CHECK(colored_guest.Apply_Extension(colored_extension, colored_length));
    CHECK(colored_guest.Settings().TrueGrayHouse == 1);
    CHECK(colored_guest.Settings().DirtyGreenHouse == 3);
    CHECK(colored_guest.Get_Applied_Extension() == host.Get_Revision());
    CHECK(colored_guest.Spawn_Settings("Host", "A.INI") == host.Spawn_Settings("Host", "A.INI"));
    CHECK(colored_guest.Spawn_Settings("Host", "A.INI").find("TrueGrayHouse=") != std::string::npos);
    CHECK(colored_guest.Spawn_Settings("Host", "A.INI").find("DirtyGreenHouse=") != std::string::npos);

    /*
    ** A slot out of range is turned off, and a damaged extra value is rejected.
    */
    LobbySettings invalid = Make_Settings();
    invalid.TrueGrayHouse = LOBBY_SLOTS;
    invalid.DirtyGreenHouse = -2;
    host.Set_Settings(invalid);
    CHECK(host.Settings().TrueGrayHouse == -1);
    CHECK(host.Settings().DirtyGreenHouse == -1);
    invalid.TrueGrayHouse = 2;
    invalid.DirtyGreenHouse = -1;
    host.Set_Settings(invalid);
    unsigned char one_state[LOBBY_STATE_SIZE];
    host.Write_State(one_state);
    int const one_length = host.Write_Extension(colored_extension);
    CHECK(one_length == LOBBY_EXTENSION_SIZE);
    LobbyClass damaged;
    CHECK(damaged.Read_State(one_state, sizeof(one_state)) == LobbyClass::READ_OK);
    colored_extension[12] = 16;
    CHECK(!damaged.Apply_Extension(colored_extension, one_length));
    CHECK(damaged.Settings().TrueGrayHouse == -1);
    CHECK(!damaged.Has_Extension());
}

int main()
{
    Test_Extension();
    Test_State();
    Test_Damaged_State();
    Test_Players();
    Test_Requests();
    Test_Spawn_Settings();
    Test_Network();
    if (Errors == 0) {
        printf("All lobby tests passed\n");
    }
    return Errors != 0;
}
