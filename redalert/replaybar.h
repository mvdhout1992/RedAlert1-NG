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

#ifndef REPLAYBAR_H
#define REPLAYBAR_H

/*
** The controls that are shown while a replay is played back: a bar to pause, change the speed and
** go to another time, and statistics of the players. The look and the keys follow the replay
** controls that CO2 made for the CnCNet version, see https://github.com/CO2-code/ra-patches.
**
** Going forward plays the frames without showing them. Going back first loads a snapshot of the
** game that was made earlier in the playback.
*/

#ifdef REMASTER_BUILD

inline bool Is_Replay_Controlled(void)
{
    return false;
}
inline bool Is_Replay_Seeking(void)
{
    return false;
}

#else

void Start_Replay_Bar(void);
void Stop_Replay_Bar(void);

/*
** True if a replay is played back that the user can control.
*/
bool Is_Replay_Controlled(void);

/*
** True while playing frames to get to another time. Nothing should make a sound or wait then.
*/
bool Is_Replay_Seeking(void);

/*
** Must be called before each game frame. Returns true if the frame must not be played now, because
** the replay is paused or at its end.
*/
bool Hold_Replay_Frame(void);

/*
** Adjusts FrameTimer to the playback speed. Returns true if the frame that is about to be played
** should not be shown.
*/
bool Adjust_Replay_Delay(void);

/*
** Stops at the current frame, since there is nothing after it.
*/
void End_Replay(void);

#ifdef SAVEGAME_TEST
/*
** Goes to a frame, like a click on the bar.
*/
void Seek_Replay(int frame);
#endif

/*
** These process the user's input. They return true if nothing else should process it.
*/
bool Replay_Bar_Mouse(int x, int y);
bool Replay_Bar_Key(KeyNumType input);

/*
** Draw_Replay_Bar draws the controls on the hidden page, before it is shown. Undraw_Replay_Bar must
** be called before anything else is drawn after that, to remove them again.
*/
void Draw_Replay_Bar(void);
void Undraw_Replay_Bar(void);

#endif

#endif
