#include "function.h"
#include "netlobby.h"
#include "lobby.h"
#include "spawner.h"
#include "version.h"
#include <stddef.h>

extern bool bAftermathMultiplayer;

/*
** Time in ticks between messages with a newer lobby, and between messages with the same one.
*/
static unsigned const LOBBY_SEND_DELAY = 12;
static unsigned const LOBBY_RESEND_DELAY = 30;

/*
** What the host last sent to the player in each slot.
*/
static int Length_Of(int data_size);

struct LobbySentType
{
    uint32_t Revision;
    unsigned Time;
    uint32_t ExtensionRevision;
    unsigned ExtensionTime;
};
static LobbySentType Sent[LOBBY_SLOTS];

/*
** What each player has announced about the lobby extensions. Only the host reads this.
*/
struct LobbyHelloType
{
    char Name[64];
    bool Seen;
    unsigned char Features;
    uint32_t AppliedRevision;
};
static LobbyHelloType Hellos[LOBBY_SLOTS];
static unsigned HelloTime = 0;
static bool Hosting = false;

static LobbyHelloType* Find_Hello(char const* name)
{
    for (int i = 0; i < LOBBY_SLOTS; i++) {
        if (Hellos[i].Seen && strcmp(Hellos[i].Name, name) == 0) {
            return &Hellos[i];
        }
    }
    return NULL;
}

static LobbyHelloType& Slot_Hello(char const* name)
{
    LobbyHelloType* found = Find_Hello(name);
    if (found != NULL) {
        return *found;
    }
    for (int i = 0; i < LOBBY_SLOTS; i++) {
        if (!Hellos[i].Seen || strcmp(Hellos[i].Name, name) != 0) {
            if (!Hellos[i].Seen) {
                memset(&Hellos[i], 0, sizeof(Hellos[i]));
                strncpy(Hellos[i].Name, name, sizeof(Hellos[i].Name) - 1);
                Hellos[i].Seen = true;
                return Hellos[i];
            }
        }
    }
    return Hellos[0];
}

static void Send_Hello_To(IPXAddressClass& address)
{
    GlobalPacketType packet;
    memset(&packet, 0, sizeof(packet));
    packet.Command = NET_LOBBY_HELLO;
    strcpy(packet.Name, Session.Handle);
    LobbyHello hello;
    hello.Features = (unsigned char)LOBBY_FEATURES_SUPPORTED;
    hello.AppliedRevision = Lobby.Get_Applied_Extension();
    hello.Write(packet.LobbyData);
    Ipx.Send_Global_Message(&packet, Length_Of(LOBBY_HELLO_SIZE), 0, &address);
}

void Send_Lobby_Hello()
{
    /*
    ** Only a player in the join dialog calls this, so this computer is not hosting even if it hosted before.
    */
    Hosting = false;
    /*
    ** The host learns which players support the extension. Repeating it makes a lost hello harmless, and every
    ** extended revision is confirmed again after it has been applied.
    */
    unsigned const now = TickCount;
    if (HelloTime != 0 && now - HelloTime < LOBBY_RESEND_DELAY) {
        return;
    }
    HelloTime = now;
    Send_Hello_To(Session.HostAddress);
}

void Receive_Lobby_Hello(GlobalPacketType const& packet, int length, IPXAddressClass& address)
{
    if (!Hosting) {
        return;
    }
    LobbyHello hello;
    if (!hello.Read(packet.LobbyData, length - Length_Of(0))) {
        return;
    }
    for (int i = 1; i < Session.Players.Count(); i++) {
        if (Session.Players[i]->Address == address) {
            int const slot = Lobby.Find_Player(Session.Players[i]->Name);
            if (slot > 0) {
                LobbyHelloType& entry = Slot_Hello(Lobby.Slot(slot).Name);
                entry.Features = hello.Features;
                entry.AppliedRevision = hello.AppliedRevision;
            }
            break;
        }
    }
}

bool Receive_Lobby_Extension(GlobalPacketType const& packet, int length)
{
    if (Hosting) {
        return false;
    }
    if (!Lobby.Apply_Extension(packet.LobbyData, length - Length_Of(0))) {
        return false;
    }
    /*
    ** Confirm at once, so that the host can stop repeating the extension and start the game.
    */
    HelloTime = TickCount;
    Send_Hello_To(Session.HostAddress);
    return true;
}

bool Lobby_Extension_Synced()
{
    return Lobby_Extension_Waiting_For() == NULL;
}

char const* Lobby_Extension_Waiting_For()
{
    if (!Hosting || !Lobby.Has_Extension()) {
        return NULL;
    }
    for (int i = 1; i < LOBBY_SLOTS; i++) {
        LobbySlot const& slot = Lobby.Slot(i);
        if (slot.Type != LOBBY_PLAYER) {
            continue;
        }
        LobbyHelloType const* hello = Find_Hello(slot.Name);
        unsigned const required = Lobby.Required_Features();
        if (hello == NULL || (hello->Features & required) != required
            || hello->AppliedRevision != Lobby.Get_Revision()) {
            return slot.Name;
        }
    }
    return NULL;
}

/*
** Goes up with every request, and isn't reset. The host may still know the last one if this player leaves and returns.
*/
static uint32_t RequestSequence = 0;

static int Length_Of(int data_size);

static NodeNameType* Find_Session_Player(char const* name)
{
    for (int i = 0; i < Session.Players.Count(); i++) {
        if (strcmp(Session.Players[i]->Name, name) == 0) {
            return Session.Players[i];
        }
    }
    return NULL;
}

/*
** The host decides the countries and colors of the players.
*/
static void Copy_Players_From_Lobby()
{
    for (int i = 0; i < LOBBY_SLOTS; i++) {
        LobbySlot const& slot = Lobby.Slot(i);
        NodeNameType* player = slot.Type == LOBBY_PLAYER ? Find_Session_Player(slot.Name) : NULL;
        if (player == NULL) {
            continue;
        }

        if (slot.Country != LOBBY_RANDOM) {
            player->Player.House = (HousesType)slot.Country;
        }
        player->Player.Color = (PlayerColorType)slot.Color;

        if (player == Session.Players[0]) {
            Session.House = player->Player.House;
            Session.ColorIdx = player->Player.Color;
        }
    }
}

static int Length_Of(int data_size)
{
    return (int)offsetof(GlobalPacketType, LobbyData) + data_size;
}

void Host_Lobby()
{
    Hosting = true;
    HelloTime = 0;
    memset(Hellos, 0, sizeof(Hellos));
    memset(Sent, 0, sizeof(Sent));
    Lobby.Host_Game(Session.Handle, Session.House, Session.ColorIdx, Rule.MaxPlayers);
}

void Update_Hosted_Lobby()
{
    /*
    ** Players who left make room for others.
    */
    for (int i = LOBBY_SLOTS - 1; i > 0; i--) {
        if (Lobby.Slot(i).Type == LOBBY_PLAYER && Find_Session_Player(Lobby.Slot(i).Name) == NULL) {
            Lobby.Set_Slot_Type(i, LOBBY_OPEN);
        }
    }

    /*
    ** The dialog can't set the difficulty, so this is the one that computer players always had in network games.
    */
    Lobby.Set_Computer_Players(Session.Options.AIPlayers, Rule.IsCompEasyBonus ? LOBBY_AI_HARD : LOBBY_AI_NORMAL);

    for (int i = 1; i < Session.Players.Count(); i++) {
        NodeNameType const* player = Session.Players[i];
        if (Lobby.Find_Player(player->Name) == -1) {
            Lobby.Add_Player(player->Name, player->Player.House, player->Player.Color);
        }
    }

    MultiMission* mission = Session.Scenarios[Session.Options.ScenarioIndex];
    CCFileClass file(mission->Get_Filename());

    LobbySettings settings;
    strncpy(settings.Description, mission->Description(), sizeof(settings.Description) - 1);
    strncpy(settings.Filename, mission->Get_Filename(), sizeof(settings.Filename) - 1);
    strncpy(settings.Digest, mission->Get_Digest(), sizeof(settings.Digest) - 1);
    settings.FileLength = file.Size();
    settings.IsOfficial = mission->Get_Official();
    settings.Starts = 0;
    settings.Seed = Seed;
    settings.Credits = Session.Options.Credits;
    settings.Options =
        (Session.Options.Bases ? LOBBY_BASES : 0) | (Session.Options.Tiberium ? LOBBY_ORE_REGENERATES : 0)
        | (Session.Options.Goodies ? LOBBY_CRATES : 0) | (Special.IsCaptureTheFlag ? LOBBY_CAPTURE_THE_FLAG : 0)
        | (Special.IsShadowGrow ? LOBBY_SHROUD_REGROWS : 0) | (bAftermathMultiplayer ? LOBBY_AFTERMATH : 0);
    settings.Special = Special.Bitfield;
    settings.Version = VerNum.Get_Clipped_Version();
    settings.TechLevel = Bound((int)BuildLevel, 1, MPLAYER_BUILD_LEVEL_MAX);
    settings.UnitCount = Bound((int)Session.Options.UnitCount, 0, 50);
    settings.AIDifficulty = Rule.NetworkPorts.MPDefaultAIDifficulty >= 0
                                ? Bound(Rule.NetworkPorts.MPDefaultAIDifficulty, 0, 2)
                                : 2;
    settings.TrueGrayHouse = Rule.NetworkPorts.MPDefaultTrueGrayHouse >= 0
                                     && Rule.NetworkPorts.MPDefaultTrueGrayHouse < LOBBY_SLOTS
                                 ? Rule.NetworkPorts.MPDefaultTrueGrayHouse
                                 : -1;
    settings.DirtyGreenHouse = Rule.NetworkPorts.MPDefaultDirtyGreenHouse >= 0
                                       && Rule.NetworkPorts.MPDefaultDirtyGreenHouse < LOBBY_SLOTS
                                   ? Rule.NetworkPorts.MPDefaultDirtyGreenHouse
                                   : -1;
    settings.GameSpeed = Bound((int)Options.GameSpeed, 0, OptionsClass::MAX_SPEED_SETTING - 1);
    Lobby.Set_Settings(settings);
}

void Send_Lobby()
{
    unsigned const now = TickCount;

    for (int i = 1; i < LOBBY_SLOTS; i++) {
        LobbySlot const& slot = Lobby.Slot(i);
        if (slot.Type != LOBBY_PLAYER || (slot.IsReady && Lobby.Is_Up_To_Date(slot.Name))) {
            continue;
        }

        /*
        ** The answer of the player confirms that the message arrived, so it is only sent again without one.
        */
        LobbySentType& sent = Sent[i];
        unsigned const delay = sent.Revision == Lobby.Get_Revision() ? LOBBY_RESEND_DELAY : LOBBY_SEND_DELAY;
        NodeNameType* player = Find_Session_Player(slot.Name);
        if (player == NULL || (sent.Revision != 0 && now - sent.Time < delay)) {
            continue;
        }
        sent.Revision = Lobby.Get_Revision();
        sent.Time = now;

        GlobalPacketType packet;
        memset(&packet, 0, sizeof(packet));
        packet.Command = NET_LOBBY_STATE;
        strcpy(packet.Name, Session.Handle);
        Lobby.Write_State(packet.LobbyData);
        Ipx.Send_Global_Message(&packet, Length_Of(LOBBY_STATE_SIZE), 0, &player->Address);
    }

    /*
    ** A non-classic AI difficulty is only sent to players that announced support for it, and only confirmed by
    ** their hello for the current revision. Repeats cover lost messages.
    */
    for (int i = 1; i < LOBBY_SLOTS; i++) {
        LobbySlot const& slot = Lobby.Slot(i);
        if (slot.Type != LOBBY_PLAYER) {
            continue;
        }
        LobbyHelloType const* hello = Find_Hello(slot.Name);
        unsigned const required = Lobby.Required_Features();
        if (hello == NULL || (hello->Features & required) != required
            || hello->AppliedRevision == Lobby.Get_Revision()) {
            continue;
        }
        LobbySentType& sent = Sent[i];
        unsigned const delay =
            sent.ExtensionRevision == Lobby.Get_Revision() ? LOBBY_RESEND_DELAY : LOBBY_SEND_DELAY;
        NodeNameType* player = Find_Session_Player(slot.Name);
        if (player == NULL || (sent.ExtensionRevision != 0 && now - sent.ExtensionTime < delay)) {
            continue;
        }
        sent.ExtensionRevision = Lobby.Get_Revision();
        sent.ExtensionTime = now;

        GlobalPacketType packet;
        memset(&packet, 0, sizeof(packet));
        packet.Command = NET_LOBBY_EXTENSION;
        strcpy(packet.Name, Session.Handle);
        int const extension_size = Lobby.Write_Extension(packet.LobbyData);
        Ipx.Send_Global_Message(&packet, Length_Of(extension_size), 0, &player->Address);
    }
}

void Receive_Lobby_Request(GlobalPacketType const& packet, int length, IPXAddressClass& address)
{
    LobbyRequest request;
    if (!request.Read(packet.LobbyData, length - Length_Of(0))) {
        return;
    }

    for (int i = 1; i < Session.Players.Count(); i++) {
        if (Session.Players[i]->Address == address) {
            if (Lobby.Apply_Request(Session.Players[i]->Name, request)) {
                Copy_Players_From_Lobby();
            }
            break;
        }
    }
}

bool Receive_Lobby_State(GlobalPacketType const& packet, int length)
{
    LobbyClass const previous = Lobby;
    if (Lobby.Read_State(packet.LobbyData, length - Length_Of(0)) != LobbyClass::READ_OK) {
        return false;
    }
    Copy_Players_From_Lobby();

    /*
    ** This player can only start the game once it has the addresses of all others. The host repeats the message until then.
    */
    bool is_complete = Session.Players.Count() > 0 && Lobby.Find_Player(Session.Players[0]->Name) != -1;
    for (int i = 0; i < LOBBY_SLOTS; i++) {
        if (Lobby.Slot(i).Type == LOBBY_PLAYER && Find_Session_Player(Lobby.Slot(i).Name) == NULL) {
            is_complete = false;
        }
    }

    if (is_complete) {
        LobbyRequest request;
        request.Revision = Lobby.Get_Revision();
        request.Sequence = ++RequestSequence;
        request.IsReady = true;

        GlobalPacketType reply;
        memset(&reply, 0, sizeof(reply));
        reply.Command = NET_LOBBY_REQUEST;
        strcpy(reply.Name, Session.Players[0]->Name);
        request.Write(reply.LobbyData);
        Ipx.Send_Global_Message(&reply, Length_Of(LOBBY_REQUEST_SIZE), 0, &Session.HostAddress);
    }

    return previous.Get_Revision() == 0 || !Lobby.Has_Same_Settings(previous);
}

bool Start_Lobby_Game()
{
    /*
    ** A non-classic AI difficulty must match on every computer. The host waits for every player to confirm the
    ** current extension, and a player only starts once it has applied it. Lost or reordered messages delay the
    ** start instead of letting the game begin with different difficulty values.
    */
    if (Hosting) {
        if (!Lobby_Extension_Synced()) {
            return false;
        }
    } else if (Lobby.Has_Extension() && Lobby.Get_Applied_Extension() != Lobby.Get_Revision()) {
        return false;
    }

    /*
    ** A player who has left may still be in the list if their message was lost.
    */
    for (int i = Session.Players.Count() - 1; i > 0; i--) {
        if (Lobby.Find_Player(Session.Players[i]->Name) == -1) {
            delete Session.Players[i];
            Session.Players.Delete(i);
        }
    }
    if (Session.Players.Count() != Lobby.Player_Count()) {
        return false;
    }

    Copy_Players_From_Lobby();
    for (int i = 0; i < LOBBY_SLOTS; i++) {
        if (Lobby.Slot(i).Type == LOBBY_PLAYER) {
            Find_Session_Player(Lobby.Slot(i).Name)->Player.House = (HousesType)Lobby.Country_Of(i);
        }
    }
    Session.House = Session.Players[0]->Player.House;

    Special.Bitfield = Lobby.Settings().Special;
    /*
    ** The classic lobby state always means AI difficulty 2. Anything else was negotiated through the extension,
    ** and every player has applied the same value before the game starts.
    */
    int const difficulty = Lobby.Has_Extension() ? Lobby.Settings().AIDifficulty : 2;
    if (!Spawner.Start_Lobby(Lobby.Spawn_Settings(Session.Players[0]->Name, Scen.ScenarioName, difficulty))) {
        return false;
    }
    Rule.IsTGrowth = Special.IsTGrowth;
    Rule.IsTSpread = Special.IsTSpread;
    return true;
}
