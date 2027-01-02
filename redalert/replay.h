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
** Opens the replay with the given name for reading its recorded frames from the start, without
** loading the scenario or playing it back, and without using Session.RecordFile. Used by the live
** rollback test, which records its own replay while it reads an earlier one.
*/
bool Open_Replay_Frames(char const* filename);

/*
** The file and the frames that Open_Replay_Frames read from.
*/
CCFileClass& Replay_Frame_File(void);
ReplayFrameType const* Next_Replay_Frame(void);
void Finish_Replay_Frame(void);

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

#endif
