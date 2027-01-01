// TiberianDawn.DLL and RedAlert.dll and corresponding source code is free
// software: you can redistribute it and/or modify it under the terms of
// the GNU General Public License as published by the Free Software Foundation,
// either version 3 of the License, or (at your option) any later version.

// TiberianDawn.DLL and RedAlert.dll and corresponding source code is distributed
// in the hope that it will be useful, but with permitted additional restrictions
// under Section 7 of the GPL. See the GNU General Public License in LICENSE.TXT
// distributed with this program. You should have received a copy of the
// GNU General Public License along with permitted additional restrictions
// with this program. If not, see https://github.com/electronicarts/CnC_Remastered_Collection

#include "function.h"
#include "replay.h"
#include "msglist.h"
#include "carry.h"
#include "event.h"
#include "list.h"
#include "msgbox.h"
#include "spawner.h"
#include "textbtn.h"
#include "common/debugstring.h"
#include "common/settings.h"
#include "common/file.h"
#include "common/framelimit.h"
#include "common/paths.h"
#include "common/xstraw.h"
#include "common/zipfile.h"
#include <stdlib.h>
#include <time.h>
#include <string>
#include <vector>

#define COMMAND_LINE_REPLAY_NAME "RECORD.BIN"

/*
** A replay is a zip archive. Besides these it has the map, under its own name.
*/
#define REPLAY_ENTRY          "replay.bin"
#define SPAWN_ENTRY           "spawn.ini"
#define RULES_ENTRY           "spawn.xdp"
#define AFTERMATH_RULES_ENTRY "spawnam.xdp"

struct ReplayHeaderType
{
    char Magic[4];
    unsigned int Version;
    unsigned int EventSize;
    unsigned int PlayerSize;
    char ScenarioName[_MAX_FNAME + _MAX_EXT];
    unsigned int MapCRC;
    unsigned int SpawnCRC; // Only if the game was started by the spawner.
    unsigned int IsSpawned;
    unsigned int RulesID;
    unsigned int AftermathRulesID;
};

static char const ReplayMagic[4] = {'R', 'A', 'R', 'P'};
static unsigned int const REPLAY_VERSION = 4;
static unsigned int const REPLAY_VERSION_CHAT = 5;
static char const ReplayChatEntry[] = "replay-chat.bin";
static char const ReplayChatMagic[4] = {'R', 'A', 'P', 'C'};
static unsigned int const REPLAY_CHAT_VERSION = 1;
struct ReplayChatRecord { unsigned int Frame; unsigned char Color; std::string Name; std::string Text; };
static std::vector<ReplayChatRecord> RecordedChat;
static std::vector<ReplayChatRecord> PlaybackChat;
static size_t PlaybackChatNext = 0;
static int PlaybackChatLastFrame = -1;
static bool Read_Header(CCFileClass& file, ZipEntriesType& entries, ReplayHeaderType& header);
static bool Add_Entry(char const* name, std::string const& data);
static void Put_U16(std::string& s, unsigned int v) { s.push_back((char)(v & 0xff)); s.push_back((char)((v >> 8) & 0xff)); }
static void Put_U32(std::string& s, unsigned int v) { Put_U16(s, v & 0xffff); Put_U16(s, v >> 16); }
static bool Get_U16(std::string const& s, size_t& p, unsigned int& v) { if (p + 2 > s.size()) return false; v = (unsigned char)s[p] | ((unsigned char)s[p+1] << 8); p += 2; return true; }
static bool Get_U32(std::string const& s, size_t& p, unsigned int& v) { unsigned int lo, hi; if (!Get_U16(s,p,lo) || !Get_U16(s,p,hi)) return false; v = lo | (hi << 16); return true; }
void Replay_Record_Chat(char const* name, char const* text, int color)
{
    if (!Session.Record || !Settings.Options.ReplayChat || text == NULL || *text == '\0') return;
    ReplayChatRecord r;
    r.Frame = (unsigned int)Frame;
    r.Color = (unsigned char)color;
    r.Name = name != NULL ? name : "";
    if (r.Name.size() > 1024 || r.Text.size() > 1024) return;
    r.Text = text;
    if (RecordedChat.size() >= 2000) RecordedChat.erase(RecordedChat.begin());
    RecordedChat.push_back(r);
}
static void Save_Recorded_Chat(void)
{
    if (RecordedChat.empty() || !Session.RecordFile.Is_Open()) return;
    std::string data(ReplayChatMagic, sizeof(ReplayChatMagic));
    Put_U32(data, REPLAY_CHAT_VERSION);
    Put_U32(data, (unsigned int)RecordedChat.size());
    for (size_t i = 0; i < RecordedChat.size(); ++i) {
        Put_U32(data, RecordedChat[i].Frame);
        data.push_back((char)RecordedChat[i].Color);
        Put_U16(data, (unsigned int)RecordedChat[i].Name.size());
        data.append(RecordedChat[i].Name);
        Put_U16(data, (unsigned int)RecordedChat[i].Text.size());
        data.append(RecordedChat[i].Text);
    }
    Add_Entry(ReplayChatEntry, data);
}
static void Load_Playback_Chat(void)
{
    PlaybackChat.clear();
    PlaybackChatNext = 0;
    PlaybackChatLastFrame = -1;
    CCFileClass archive(Session.RecordFile.File_Name());
    ZipEntriesType entries;
    ReplayHeaderType header;
    if (!archive.Open(READ) || !Read_Header(archive, entries, header)) return;
    std::string data;
    for (size_t i = 0; i < entries.size(); ++i) {
        if (strcmp(entries[i].Name.c_str(), ReplayChatEntry) != 0) continue;
        if (!Zip_Read_Entry(archive, entries[i], data) || data.size() < 12 || memcmp(data.data(), ReplayChatMagic, 4) != 0) return;
        size_t p = 4; unsigned int ver, count;
        if (!Get_U32(data, p, ver) || ver != REPLAY_CHAT_VERSION || !Get_U32(data, p, count)) return;
        if (count > 2000) return;
        for (unsigned int n = 0; n < count && p < data.size(); ++n) {
            ReplayChatRecord r; unsigned int frame, len; unsigned char color;
            if (!Get_U32(data, p, frame) || p >= data.size()) break;
            color = (unsigned char)data[p++];
            if (!Get_U16(data, p, len) || len > 1024 || p + len > data.size()) break;
            r.Name.assign(data, p, len); p += len;
            if (!Get_U16(data, p, len) || len > 1024 || p + len > data.size()) break;
            r.Text.assign(data, p, len); p += len;
            r.Frame = frame; r.Color = color;
            PlaybackChat.push_back(r);
        }
        return;
    }
}
static void Show_Playback_Chat(int frame)
{
    while (PlaybackChatNext < PlaybackChat.size() && (int)PlaybackChat[PlaybackChatNext].Frame <= frame) {
        ReplayChatRecord const& r = PlaybackChat[PlaybackChatNext++];
        if ((int)r.Frame > PlaybackChatLastFrame) {
            Session.Messages.Add_Message(r.Name.empty() ? NULL : r.Name.c_str(), 0, r.Text.c_str(), (PlayerColorType)r.Color, (TextPrintType)0, 300);
        }
    }
    PlaybackChatLastFrame = frame;
}

std::string Time_Stamp(void)
{
    time_t now = time(NULL);
    char stamp[32];
    strftime(stamp, sizeof(stamp), "%Y-%m-%d-%H-%M-%S", localtime(&now));
    return stamp;
}

/*
** Is the current file one that was named by Start_Recording()?
*/
static bool IsAutoSaved = false;

static bool IsPlaybackContinued = false;
static bool IsPlaybackOutOfSync = false;
static bool HasPlaybackFrame = false;
static ReplayFrameType PlaybackFrame;

/*
** The frame of the first recorded REMOVE_PLAYER event of each house, or -1. Filled in by
** Find_Last_Playback_Frame.
*/
static int DepartureFrame[HOUSE_COUNT];
static bool HasDepartureFrames = false;

static void Reset_Departure_Frames(void)
{
    for (int house = 0; house < HOUSE_COUNT; house++) {
        DepartureFrame[house] = -1;
    }
    HasDepartureFrames = true;
}

/*
** What is in the replay that is being recorded.
*/
static ZipEntriesType RecordEntries;

/*
** The recorded data and the map of the replay that is being played back. The file reads from the data.
*/
static std::string PlaybackData;
static std::string PlaybackMapName;
static std::string PlaybackMap;

/*
** Did the replay come with its own rules or settings of the spawner?
*/
static bool HasPlaybackRules = false;
static bool HasPlaybackSpawner = false;

/*
** Settings of the user that a replay changes.
*/
static unsigned int SavedGameSpeed;
static SpecialClass SavedSpecial;
static bool SavedAntsEnabled;
static bool SavedAttract;
static int SavedCustomSeed;
static int SavedUnitBuildPenalty;

/*
** Reads or writes the state that a scenario is started with.
*/
template <class T> static bool Transfer(CCFileClass& file, bool write, T& value)
{
    if (write) {
        return file.Write(&value, sizeof(T)) == sizeof(T);
    }
    return file.Read(&value, sizeof(T)) == sizeof(T);
}

static bool Transfer_Scenario_State(CCFileClass& file, bool write, bool& is_continued)
{
    bool ok = Transfer(file, write, is_continued);

    if (ok) {
        if (write) {
            Session.Save(file);
        } else {
            Clear_Vector(&Session.Players);
            Session.Load(file);
        }
    }

    ok = ok && Transfer(file, write, Session.ScenarioIsOfficial);
    ok = ok && Transfer(file, write, bAftermathMultiplayer);
    ok = ok && Transfer(file, write, AntsEnabled);
    ok = ok && Transfer(file, write, BuildLevel);
    ok = ok && Transfer(file, write, Debug_Unshroud);
    ok = ok && Transfer(file, write, Seed);
    ok = ok && Transfer(file, write, Frame);
    ok = ok && Transfer(file, write, Whom);
    ok = ok && Transfer(file, write, Special);
    ok = ok && Transfer(file, write, Options.GameSpeed);

    /*
    ** The multiplayer dialogs set these rules directly.
    */
    bool is_growth = Rule.IsTGrowth;
    bool is_spread = Rule.IsTSpread;
    ok = ok && Transfer(file, write, is_growth);
    ok = ok && Transfer(file, write, is_spread);
    Rule.IsTGrowth = is_growth;
    Rule.IsTSpread = is_spread;

    ok = ok && Transfer(file, write, SaveTanya);
    ok = ok && Transfer(file, write, Scen.RandomNumber);
    ok = ok && Transfer(file, write, Scen.Scenario);
    ok = ok && Transfer(file, write, Scen.ScenarioName);
    ok = ok && Transfer(file, write, Scen.Difficulty);
    ok = ok && Transfer(file, write, Scen.CDifficulty);
    ok = ok && Transfer(file, write, Scen.CarryOverMoney);
    ok = ok && Transfer(file, write, Scen.CarryOverTimer);

    /*
    ** The objects carried over from the previous scenario.
    */
    int count = 0;
    if (write) {
        for (CarryoverClass* cptr = Carryover; cptr != NULL; cptr = (CarryoverClass*)cptr->Get_Next()) {
            count++;
        }
    } else {
        while (Carryover != NULL) {
            CarryoverClass* cptr = (CarryoverClass*)Carryover->Get_Next();
            Carryover->Remove();
            delete Carryover;
            Carryover = cptr;
        }
    }

    ok = ok && Transfer(file, write, count);
    CarryoverClass* cptr = Carryover;
    for (int index = 0; ok && index < count; index++) {
        if (!write) {
            cptr = new CarryoverClass;
        }
        ok = ok && Transfer(file, write, cptr->RTTI);
        ok = ok && Transfer(file, write, cptr->Type);
        ok = ok && Transfer(file, write, cptr->Cell);
        ok = ok && Transfer(file, write, cptr->Strength);
        ok = ok && Transfer(file, write, cptr->House);
        if (write) {
            cptr = (CarryoverClass*)cptr->Get_Next();
        } else if (Carryover == NULL) {
            Carryover = cptr;
        } else {
            cptr->Add_Tail(*Carryover);
        }
    }

    return ok;
}

/*
** Reads the list of files in a replay and its header.
*/
static bool Read_Header(CCFileClass& file, ZipEntriesType& entries, ReplayHeaderType& header)
{
    if (!Zip_Read_Entries(file, entries)) {
        return false;
    }

    ZipEntryType const* data = Zip_Find_Entry(entries, REPLAY_ENTRY);
    if (data == NULL) {
        return false;
    }

    if (!Zip_Read_Entry_Start(file, *data, &header, sizeof(header))
        || memcmp(header.Magic, ReplayMagic, sizeof(header.Magic)) != 0 || (header.Version != REPLAY_VERSION && header.Version != REPLAY_VERSION_CHAT)
        || header.EventSize != sizeof(EventClass) || header.PlayerSize != sizeof(NodeNameType)) {
        return false;
    }
    header.ScenarioName[sizeof(header.ScenarioName) - 1] = '\0';
    return true;
}

/*
** The name of a file in the replay has no path.
*/
static std::string Entry_Name(char const* filename)
{
    std::string name = filename;
    size_t slash = name.find_last_of("/\\:");
    return slash == std::string::npos ? name : name.substr(slash + 1);
}

static bool Read_Whole_File(char const* filename, std::string& data)
{
    CCFileClass file(filename);
    if (!file.Is_Available() || !file.Open(READ)) {
        return false;
    }
    int const size = file.Size();
    data.assign(size, '\0');
    return size > 0 && file.Read(&data[0], size) == size;
}

static bool Add_Entry(char const* name, std::string const& data)
{
    return Zip_Add_Entry(Session.RecordFile, RecordEntries, name, data.data(), (int)data.size());
}

/*
** Adds the rules that the client supplied for this game.
*/
static bool Add_Spawner_Rules(char const* filename, char const* entry)
{
    std::string data;
    return _stricmp(filename, entry) != 0 || (Read_Whole_File(filename, data) && Add_Entry(entry, data));
}

/*
** Writes everything up to the events.
*/
static bool Begin_Replay(std::string const& map, bool is_continued)
{
    std::string const spawn_ini = Spawner.IsActive ? Spawner.Shareable_Settings() : "";

    ReplayHeaderType header;
    memset(&header, 0, sizeof(header));
    memcpy(header.Magic, ReplayMagic, sizeof(header.Magic));
    header.Version = Settings.Options.ReplayChat ? REPLAY_VERSION_CHAT : REPLAY_VERSION;
    header.EventSize = sizeof(EventClass);
    header.PlayerSize = sizeof(NodeNameType);
    strncpy(header.ScenarioName, Scen.ScenarioName, sizeof(header.ScenarioName) - 1);
    header.MapCRC = Zip_CRC(map.data(), (int)map.size());
    header.SpawnCRC = Zip_CRC(spawn_ini.data(), (int)spawn_ini.size());
    header.IsSpawned = Spawner.IsActive;
    header.RulesID = RuleINI.Get_Unique_ID();
    header.AftermathRulesID = AftermathINI.Get_Unique_ID();

    RecordEntries.clear();
    if (!Session.RecordFile.Open(WRITE) || !Add_Entry(Entry_Name(Scen.ScenarioName).c_str(), map)) {
        return false;
    }
    if (Spawner.IsActive
        && (!Add_Entry(SPAWN_ENTRY, spawn_ini) || !Add_Spawner_Rules(Spawner.Rules_Filename(), RULES_ENTRY)
            || !Add_Spawner_Rules(Spawner.Aftermath_Rules_Filename(), AFTERMATH_RULES_ENTRY))) {
        return false;
    }
    return Zip_Begin_Entry(Session.RecordFile, RecordEntries, REPLAY_ENTRY)
           && Transfer(Session.RecordFile, true, header)
           && Transfer_Scenario_State(Session.RecordFile, true, is_continued);
}

static bool Copy_Replay(char const* from, char const* to)
{
    CCFileClass source(from);
    CCFileClass target(to);
    ZipEntriesType entries;
    ZipEntriesType copies;

    if (!source.Open(READ) || !Zip_Read_Entries(source, entries) || !target.Open(WRITE)) {
        return false;
    }
    for (size_t index = 0; index < entries.size(); index++) {
        std::string data;
        if (!Zip_Read_Entry(source, entries[index], data)
            || !Zip_Add_Entry(target, copies, entries[index].Name.c_str(), data.data(), (int)data.size())) {
            return false;
        }
    }
    if (!Zip_Finish(target, copies)) {
        return false;
    }
    target.Close();

    /*
    ** Make sure that it was really written, because it replaces the original.
    */
    std::string data;
    return target.Open(READ) && Zip_Read_Entries(target, entries) && entries.size() == copies.size()
           && entries.back().IsFinished && Zip_Read_Entry(target, entries.back(), data);
}

/*
** Replaces the recorded file by a complete zip archive with the recorded data compressed. If that fails or never
** happens, the game can still play it back.
*/
static void Finish_Replay(void)
{
    std::string const name = Session.RecordFile.File_Name();
    std::string const copy = name + ".tmp";

    Session.RecordFile.Close();
    if (!Copy_Replay(name.c_str(), copy.c_str()) || !Rename_File(copy.c_str(), name.c_str())) {
        DBG_WARN("Could not finish replay '%s'", name.c_str());
        RawFileClass(copy.c_str()).Delete();
    }
}

void Start_Recording(bool is_continued)
{
#ifndef REMASTER_BUILD
    if (Session.Play) {
        return;
    }

    /*
    ** A game recorded from the command line always uses the same file, so only the first scenario can
    ** be kept.
    */
    if (Session.Record && !IsAutoSaved && is_continued) {
        Stop_Recording();
        return;
    }

    if (!Session.Record || IsAutoSaved) {
        Stop_Recording();
        if (!Options.AutoSaveReplays) {
            return;
        }

        std::string name = std::string("game-") + Time_Stamp() + ".replay";
        Session.RecordFile.Set_Name(name.c_str());
        Session.Record = true;
        IsAutoSaved = true;
    }

    /*
    ** Finish the replay too if the player closes the window.
    */
    static bool _is_registered = false;
    if (!_is_registered) {
        _is_registered = true;
        atexit(Stop_Recording);
    }

    std::string map;
    if (!Read_Whole_File(Scen.ScenarioName, map) || !Begin_Replay(map, is_continued)) {
        DBG_WARN("Could not write replay '%s'", Session.RecordFile.File_Name());
        Stop_Recording();
    }
#endif
}

void Stop_Recording(void)
{
    if (Session.Record) {
        if (Session.RecordFile.Is_Open()) {
            if (Settings.Options.ReplayChat) Save_Recorded_Chat();
            Finish_Replay();
        }
        RecordEntries.clear();
        RecordedChat.clear();
        Session.RecordFile.Close();
        Session.RecordFile.Set_Name(COMMAND_LINE_REPLAY_NAME);
        Session.Record = false;
        IsAutoSaved = false;
    }
}

/*
** Reads a file from the replay and checks it. Returns false if it is missing or damaged.
*/
static bool Read_Playback_Entry(ZipEntriesType const& entries, char const* name, std::string& data)
{
    ZipEntryType const* entry = Zip_Find_Entry(entries, name);
    return entry != NULL && Zip_Read_Entry(Session.RecordFile, *entry, data);
}

/*
** Uses the rules in the replay, if it has any. Returns false if they are damaged.
*/
static bool Use_Playback_Rules(ZipEntriesType const& entries)
{
    std::string rules;
    std::string aftermath;
    bool const has_rules = Zip_Find_Entry(entries, RULES_ENTRY) != NULL;
    bool const has_aftermath = Zip_Find_Entry(entries, AFTERMATH_RULES_ENTRY) != NULL;

    if ((has_rules && !Read_Playback_Entry(entries, RULES_ENTRY, rules))
        || (has_aftermath && !Read_Playback_Entry(entries, AFTERMATH_RULES_ENTRY, aftermath))) {
        return false;
    }

    if (has_rules || has_aftermath) {
        HasPlaybackRules = true;
        if (has_rules) {
            BufferStraw straw(rules.data(), (int)rules.size());
            RuleINI.Clear();
            RuleINI.Load(straw, false);
        }
        if (has_aftermath && Is_Aftermath_Installed()) {
            BufferStraw straw(aftermath.data(), (int)aftermath.size());
            AftermathINI.Clear();
            AftermathINI.Load(straw, false);
        }
        Update_Object_Heaps();
    }
    return true;
}

/*
** Loads everything in the replay. Returns the reason if that fails.
*/
static char const* Load_Replay(void)
{
    static char const* const DAMAGED = "This replay is damaged.";

    CCFileClass& file = Session.RecordFile;
    ZipEntriesType entries;
    ReplayHeaderType header;

    if (!file.Is_Available() || !file.Open(READ) || !Read_Header(file, entries, header)) {
        return "The replay could not be loaded.";
    }

    /*
    ** Only a replay that wasn't finished has no checksum of the recorded data.
    */
    if (!Read_Playback_Entry(entries, REPLAY_ENTRY, PlaybackData)) {
        return DAMAGED;
    }

    PlaybackMapName = header.ScenarioName;
    if (!Read_Playback_Entry(entries, Entry_Name(header.ScenarioName).c_str(), PlaybackMap)
        || Zip_CRC(PlaybackMap.data(), (int)PlaybackMap.size()) != header.MapCRC) {
        return "The map in this replay is missing or was changed.";
    }

    if (header.IsSpawned) {
        std::string spawn_ini;
        if (!Read_Playback_Entry(entries, SPAWN_ENTRY, spawn_ini)
            || Zip_CRC(spawn_ini.data(), (int)spawn_ini.size()) != header.SpawnCRC) {
            return "The spawn.ini in this replay is missing or was changed.";
        }
        if (!Use_Playback_Rules(entries)) {
            return DAMAGED;
        }
        HasPlaybackSpawner = true;
        if (!Spawner.Start_Playback(spawn_ini)) {
            return DAMAGED;
        }
    }

    file.Open_Data(&PlaybackData[0], (int)PlaybackData.size());
    file.Seek(sizeof(header), SEEK_SET);
    if (!Transfer_Scenario_State(file, false, IsPlaybackContinued)) {
        return DAMAGED;
    }

    if (header.RulesID != (unsigned int)RuleINI.Get_Unique_ID()
        || header.AftermathRulesID != (unsigned int)AftermathINI.Get_Unique_ID()) {
        DBG_WARN("The rules differ from those of the replay");
        if (!Session.Attract) {
            WWMessageBox().Process("This replay was recorded with other rules. It may not play back correctly.");
        }
    }
    return NULL;
}

bool Has_Playback_Rules(void)
{
    return HasPlaybackRules;
}

bool Get_Playback_Map(char const* filename, void const*& data, int& size)
{
    if (!Session.Play || PlaybackMap.empty() || _stricmp(filename, PlaybackMapName.c_str()) != 0) {
        return false;
    }
    data = PlaybackMap.data();
    size = (int)PlaybackMap.size();
    return true;
}

bool Start_Playback(void)
{
    Stop_Recording();
    SavedGameSpeed = Options.GameSpeed;
    SavedSpecial = Special;
    SavedAntsEnabled = AntsEnabled;
    SavedAttract = Session.Attract;
    SavedCustomSeed = CustomSeed;
    SavedUnitBuildPenalty = UnitBuildPenalty;
    IsPlaybackOutOfSync = false;
    HasPlaybackFrame = false;
    Reset_Departure_Frames();
    Session.Play = true;

    char const* error = Load_Replay();
    if (error != NULL) {
        Stop_Playback();
        WWMessageBox().Process(error);
        return false;
    }
    Load_Playback_Chat();
    return true;
}

void Stop_Playback(void)
{
    if (Session.Play) {
        Session.RecordFile.Close();
        Session.RecordFile.Set_Name(COMMAND_LINE_REPLAY_NAME);
        Session.Play = false;
        Session.Type = GAME_NORMAL;
        Options.GameSpeed = SavedGameSpeed;
        Special = SavedSpecial;
        AntsEnabled = SavedAntsEnabled;
        Session.Attract = SavedAttract;
        CustomSeed = SavedCustomSeed;
        UnitBuildPenalty = SavedUnitBuildPenalty;
        IsPlaybackContinued = false;
        Reset_Departure_Frames();
        PlaybackMapName.clear();
        std::string().swap(PlaybackMap);
        std::string().swap(PlaybackData);

        if (HasPlaybackSpawner) {
            HasPlaybackSpawner = false;
            Spawner.Stop_Playback();
        }
        if (HasPlaybackRules) {
            HasPlaybackRules = false;
            Load_Rules();
            Update_Object_Heaps();
        }

        /*
        ** Playing back replaced the user's name, color and side.
        */
        Session.Read_MultiPlayer_Settings();
    }
}

ReplayFrameType const* Next_Playback_Frame(void)
{
    if (!HasPlaybackFrame) {
        HasPlaybackFrame = Transfer(Session.RecordFile, false, PlaybackFrame);
    }
    if (HasPlaybackFrame) {
        Show_Playback_Chat((int)PlaybackFrame.Frame);
    }
    return HasPlaybackFrame ? &PlaybackFrame : NULL;
}

void Finish_Playback_Frame(void)
{
    HasPlaybackFrame = false;
}

void Check_Playback_Sync(unsigned int crc)
{
    if (!IsPlaybackOutOfSync && crc != PlaybackFrame.CRC) {
        IsPlaybackOutOfSync = true;
        DBG_WARN("Replay is out of sync since frame %d", Frame);
    }
}

void Get_Playback_Position(PlaybackPositionType& position)
{
    position.FilePosition = Session.RecordFile.Seek(0, SEEK_CUR);
    position.NextFrame = PlaybackFrame;
    position.HasNextFrame = HasPlaybackFrame;
    position.IsOutOfSync = IsPlaybackOutOfSync;
}

void Set_Playback_Position(PlaybackPositionType const& position)
{
    Session.RecordFile.Seek(position.FilePosition, SEEK_SET);
    PlaybackFrame = position.NextFrame;
    HasPlaybackFrame = position.HasNextFrame;
    IsPlaybackOutOfSync = position.IsOutOfSync;
    PlaybackChatNext = 0;
    PlaybackChatLastFrame = HasPlaybackFrame ? (int)PlaybackFrame.Frame : -1;
    while (PlaybackChatNext < PlaybackChat.size() && (int)PlaybackChat[PlaybackChatNext].Frame <= PlaybackChatLastFrame) ++PlaybackChatNext;
}

int Find_Last_Playback_Frame(void)
{
    PlaybackPositionType position;
    int const size = Session.RecordFile.Size();
    int last = -1;

    Reset_Departure_Frames();
    Get_Playback_Position(position);
    while (Next_Playback_Frame() != NULL) {
        /*
        ** The last events may be missing if the game was interrupted.
        */
        int next = Session.RecordFile.Seek(0, SEEK_CUR);
        if (PlaybackFrame.EventCount < 0 || PlaybackFrame.EventCount > (size - next) / (int)sizeof(EventClass)) {
            break;
        }
        last = PlaybackFrame.Frame;

        if (!Settings.Options.ReplayDepartures) {
            Session.RecordFile.Seek(PlaybackFrame.EventCount * (int)sizeof(EventClass), SEEK_CUR);
            Finish_Playback_Frame();
            continue;
        }

        /*
        ** Note the first frame that names each house in a REMOVE_PLAYER event. The events are
        ** only read here; nothing is executed, and the position is put back at the end.
        */
        bool ok = true;
        for (int index = 0; index < PlaybackFrame.EventCount; index++) {
            EventClass event;
            if (Session.RecordFile.Read(&event, sizeof(EventClass)) != sizeof(EventClass)) {
                ok = false;
                break;
            }
            if (event.Type == EventClass::REMOVE_PLAYER) {
                int house = event.Data.General.Value;
                if (house >= 0 && house < HOUSE_COUNT && DepartureFrame[house] == -1) {
                    DepartureFrame[house] = PlaybackFrame.Frame;
                }
            }
        }
        Finish_Playback_Frame();
        if (!ok) {
            break;
        }
    }
    Set_Playback_Position(position);
    return last;
}

int Get_Playback_Departure_Frame(int house)
{
    if (!HasDepartureFrames || house < 0 || house >= HOUSE_COUNT) {
        return -1;
    }
    return DepartureFrame[house];
}

bool Is_Playback_Continued(void)
{
    return Session.Play && IsPlaybackContinued;
}

unsigned int User_Game_Speed(void)
{
    return Session.Play ? SavedGameSpeed : Options.GameSpeed;
}

/***********************************************************************************************
 * Select_Load_Menu_Type -- Asks whether to load a saved game or a replay.                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  What the user chose to load.                                                       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *=============================================================================================*/
LoadMenuType Select_Load_Menu_Type(void)
{
    enum
    {
        BUTTON_LOAD_GAME = 100,
        BUTTON_LOAD_REPLAY,
        BUTTON_CANCEL,
        NUM_OF_BUTTONS = 3
    };

    int const dialog_w = 190 * RESFACTOR;
    int const dialog_h = 78 * RESFACTOR;
    int const dialog_x = (SeenBuff.Get_Width() - dialog_w) / 2;
    int const dialog_y = 90 * RESFACTOR + HIRES_ADJ_H;
    int const margin = 7 * RESFACTOR;
    int const button_w = 80 * RESFACTOR;
    int const cancel_w = 60 * RESFACTOR;
    int const button_h = 9 * RESFACTOR;
    int const center_x = dialog_x + dialog_w / 2;
    int const game_y = dialog_y + margin * 3;
    int const replay_y = game_y + button_h + 2 * RESFACTOR;
    int const cancel_y = replay_y + button_h + margin;

    TextButtonClass gamebtn(
        BUTTON_LOAD_GAME, "Load Game", TPF_BUTTON, center_x - button_w / 2, game_y, button_w, button_h);
    TextButtonClass replaybtn(
        BUTTON_LOAD_REPLAY, "Load Replay", TPF_BUTTON, center_x - button_w / 2, replay_y, button_w, button_h);
    TextButtonClass cancelbtn(
        BUTTON_CANCEL, TXT_CANCEL, TPF_BUTTON, center_x - cancel_w / 2, cancel_y, cancel_w, button_h);
    TextButtonClass* buttons[NUM_OF_BUTTONS] = {&gamebtn, &replaybtn, &cancelbtn};

    ControlClass* commands = &gamebtn;
    replaybtn.Add_Tail(*commands);
    cancelbtn.Add_Tail(*commands);

    int current = 0;
    buttons[current]->Turn_On();

    Set_Logic_Page(SeenBuff);
    Keyboard->Clear();
    Fancy_Text_Print(TXT_NONE, 0, 0, GadgetClass::Get_Color_Scheme(), TBLACK, TPF_CENTER | TPF_TEXT);

    bool display = true;
    int selection = -1;
    while (selection == -1) {
        if (AllSurfaces.SurfacesRestored) {
            AllSurfaces.SurfacesRestored = false;
            display = true;
        }

        Call_Back();

        if (display) {
            Hide_Mouse();
            Load_Title_Page(true);
            CCPalette.Set();
            Dialog_Box(dialog_x, dialog_y, dialog_w, dialog_h);
            Draw_Caption("Load Game/Replay", dialog_x, dialog_y, dialog_w);
            commands->Flag_List_To_Redraw();
            Show_Mouse();
            display = false;
        }

        KeyNumType input = commands->Input();
        int next = current;

        switch (input) {
        case (BUTTON_LOAD_GAME | KN_BUTTON):
        case (BUTTON_LOAD_REPLAY | KN_BUTTON):
        case (BUTTON_CANCEL | KN_BUTTON):
            selection = (input & ~KN_BUTTON) - BUTTON_LOAD_GAME;
            next = selection;
            break;

        case KN_ESC:
            selection = BUTTON_CANCEL - BUTTON_LOAD_GAME;
            next = selection;
            break;

        case KN_RETURN:
            selection = current;
            break;

        case KN_UP:
            next = (current + NUM_OF_BUTTONS - 1) % NUM_OF_BUTTONS;
            break;

        case KN_DOWN:
            next = (current + 1) % NUM_OF_BUTTONS;
            break;

        default:
            break;
        }

        if (next != current) {
            buttons[current]->Turn_Off();
            buttons[current]->Flag_To_Redraw();
            current = next;
            buttons[current]->Turn_On();
            buttons[current]->Flag_To_Redraw();
        }

        if (selection != -1) {
            buttons[current]->IsPressed = true;
            buttons[current]->Draw_Me(true);
        }

        Frame_Limiter();
    }

    switch (selection + BUTTON_LOAD_GAME) {
    case BUTTON_LOAD_GAME:
        return SELECT_LOAD_SAVEGAME;

    case BUTTON_LOAD_REPLAY:
        return SELECT_LOAD_REPLAY;

    default:
        return SELECT_CANCEL;
    }
}

struct ReplayFileType
{
    std::string Name;
    std::string Description;
    unsigned int DateTime;
    bool IsValid;
};

/*
** Finds all replays, with the newest first.
*/
static std::vector<ReplayFileType> Find_Replays(void)
{
    std::vector<ReplayFileType> files;
    Find_File_Data* ff = nullptr;
    std::string path = Paths.Concatenate_Paths(Paths.User_Path(), "*.replay");

    bool found = Find_First(path.c_str(), 0, &ff);
    while (found) {
        ReplayFileType entry;
        ReplayHeaderType header;
        ZipEntriesType entries;
        CCFileClass file(ff->GetName());

        entry.Name = ff->GetName();
        entry.DateTime = ff->GetTime();
        entry.IsValid = file.Open(READ) && Read_Header(file, entries, header);
        file.Close();
        entry.Description = entry.IsValid ? entry.Name + "  (" + header.ScenarioName + ")" : "(old) " + entry.Name;

        size_t index = 0;
        while (index < files.size()
               && (files[index].DateTime > entry.DateTime
                   || (files[index].DateTime == entry.DateTime && files[index].Name > entry.Name))) {
            index++;
        }
        files.insert(files.begin() + index, entry);

        found = Find_Next(ff);
    }
    if (ff) {
        Find_Close(ff);
    }

    return files;
}

/***********************************************************************************************
 * Select_Replay -- Lets the user choose a replay to play back.                                *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Was a replay chosen? Session.RecordFile is set to it then.                   *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *=============================================================================================*/
bool Select_Replay(void)
{
    enum
    {
        BUTTON_LOAD = 100,
        BUTTON_CANCEL,
        BUTTON_LIST
    };

    std::vector<ReplayFileType> files = Find_Replays();
    if (files.empty()) {
        WWMessageBox().Process("There are no replays to load.");
        return false;
    }

    int const dialog_w = 250 * RESFACTOR;
    int const dialog_h = 156 * RESFACTOR;
    int const dialog_x = (SeenBuff.Get_Width() - dialog_w) / 2;
    int const dialog_y = (SeenBuff.Get_Height() - dialog_h) / 2;
    int const margin = 7 * RESFACTOR;
    int const list_margin = 16 * RESFACTOR;
    int const list_y = dialog_y + margin * 2 + 11 * RESFACTOR;
    int const button_w = 50 * RESFACTOR;
    int const button_y = dialog_y + dialog_h - 13 * RESFACTOR - margin;
    int const center_x = dialog_x + dialog_w / 2;

    TextButtonClass loadbtn(BUTTON_LOAD, TXT_LOAD_BUTTON, TPF_BUTTON, center_x - button_w - margin, button_y, button_w);
    TextButtonClass cancelbtn(BUTTON_CANCEL, TXT_CANCEL, TPF_BUTTON, center_x + margin, button_y, button_w);
    ListClass listbtn(BUTTON_LIST,
                      dialog_x + list_margin,
                      list_y,
                      dialog_w - list_margin * 2,
                      104 * RESFACTOR,
                      TPF_6PT_GRAD | TPF_NOSHADOW,
                      MFCD::Retrieve("BTN-UP.SHP"),
                      MFCD::Retrieve("BTN-DN.SHP"));

    for (size_t index = 0; index < files.size(); index++) {
        listbtn.Add_Item(files[index].Description.c_str());
    }

    ControlClass* commands = &loadbtn;
    cancelbtn.Add_Tail(*commands);
    listbtn.Add_Tail(*commands);

    Set_Logic_Page(SeenBuff);
    Keyboard->Clear();

    bool display = true;
    for (;;) {
        Call_Back();

        if (AllSurfaces.SurfacesRestored) {
            AllSurfaces.SurfacesRestored = false;
            display = true;
        }

        if (display) {
            Hide_Mouse();
            Dialog_Box(dialog_x, dialog_y, dialog_w, dialog_h);
            Draw_Caption("Load Replay", dialog_x, dialog_y, dialog_w);
            commands->Flag_List_To_Redraw();
            Show_Mouse();
            display = false;
        }

        switch (commands->Input()) {
        case KN_RETURN:
        case (BUTTON_LOAD | KN_BUTTON): {
            ReplayFileType const& file = files[listbtn.Current_Index()];
            if (file.IsValid) {
                Session.RecordFile.Set_Name(file.Name.c_str());
                return true;
            }
            WWMessageBox().Process("This replay was made by another version of the game.");
            loadbtn.Turn_Off();
            loadbtn.IsPressed = false;
            display = true;
        } break;

        case KN_ESC:
        case (BUTTON_CANCEL | KN_BUTTON):
            return false;

        default:
            break;
        }

        Frame_Limiter();
    }
}
