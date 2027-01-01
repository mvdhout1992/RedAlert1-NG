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

#ifndef REPLAY_H
#define REPLAY_H

#include <string>

/*
** Recording and playing back games. A replay is a zip archive. It holds the state a scenario was
** started with, followed by the events that were executed in each game frame. It also holds the map,
** and the settings and rules of the spawner if that started the game.
*/

/*
** Starts recording the scenario that is about to be started, into a new file. Does nothing if games
** aren't being recorded. The scenario follows on from another one if it was started by winning,
** losing or restarting that.
*/
void Start_Recording(bool is_continued);
void Stop_Recording(void);

/*
** The current date and time as it is used in the names of replay and screenshot files.
*/
std::string Time_Stamp(void);

/*
** Loads the state for the scenario in the file set in Session.RecordFile and enables playback. Tells
** the user what is wrong if that fails.
*/
bool Start_Playback(void);
void Stop_Playback(void);

/*
** Returns the contents of the given scenario file if it is part of the replay that is being played
** back.
*/
bool Get_Playback_Map(char const* filename, void const*& data, int& size);

/*
** True if the replay that is being played back has its own rules. RuleINI and AftermathINI hold them.
*/
bool Has_Playback_Rules(void);

/*
** True if the replay that is being played back is of a scenario that followed on from another one.
*/
bool Is_Playback_Continued(void);

/*
** The game speed the user has set. While playing back, Options.GameSpeed is that of the replay since
** it affects the game logic.
*/
unsigned int User_Game_Speed(void);

/*
** What is recorded for a game frame, followed by its events.
*/
struct ReplayFrameType
{
    int Frame;
    unsigned int CRC;         // Of the game, before the events are executed.
    COORDINATE TacticalCoord; // Location of the map view.
    int EventCount;
};

/*
** Returns the next recorded frame, or NULL at the end of the replay. It stays the same until it is
** finished.
*/
ReplayFrameType const* Next_Playback_Frame(void);
void Finish_Playback_Frame(void);

/*
** Logs a warning the first time that the game differs from the next recorded frame.
*/
void Check_Playback_Sync(unsigned int crc);

/*
** The position in the replay, to be able to go back to it.
*/
struct PlaybackPositionType
{
    int FilePosition;
    ReplayFrameType NextFrame;
    bool HasNextFrame;
    bool IsOutOfSync;
};

void Get_Playback_Position(PlaybackPositionType& position);
void Set_Playback_Position(PlaybackPositionType const& position);

/*
** Returns the number of the last frame in the replay, or -1 if there are none left.
*/
int Find_Last_Playback_Frame(void);

/*
** The number of the frame in which a recorded REMOVE_PLAYER event first named the given house
** (a HousesType value), or -1 if the replay has no such event for it. Find_Last_Playback_Frame
** fills in the index while it scans the replay, and Start_Playback and Stop_Playback clear it.
** The index is only read; it does not change the game or the houses.
*/
int Get_Playback_Departure_Frame(int house);

/*
** The state of the event queue that later frames depend on, see queue.cpp.
*/
struct QueueStateType
{
    unsigned int CRC[32];
    int NewMaxAheadFrame1;
    int NewMaxAheadFrame2;
};

void Get_Queue_State(QueueStateType& state);
void Set_Queue_State(QueueStateType const& state);

enum LoadMenuType
{
    SELECT_LOAD_SAVEGAME,
    SELECT_LOAD_REPLAY,
    SELECT_CANCEL
};

LoadMenuType Select_Load_Menu_Type(void);

/*
** Lets the user choose a replay and sets Session.RecordFile to it.
*/
bool Select_Replay(void);

/*
** Records one non-private chat line at the current game frame when ReplayChat is enabled.
*/
void Replay_Record_Chat(char const* name, char const* text, int color);

#endif
