// TiberianDawn.DLL and RedAlert.dll and corresponding source code is free
// software: you can redistribute it and/or modify it under the terms of
// the GNU General Public License as published by the Free Software Foundation,
// either version 3 of the License, or (at your option) any later version.

#ifndef ROLLBACK_H
#define ROLLBACK_H

/*
** Rollback netcode for Red Alert.
**
** Every player sends the commands of a frame as that frame's turn. A client that has not received a
** remote turn yet still simulates the frame with an empty turn and, when the real turn arrives and
** is different, restores a snapshot from before that frame and simulates forward again. Snapshots
** reuse the serialization of Save_Snapshot, so the game itself only has to supply its normal input
** events. See docs/rollback.md.
*/

#include "defines.h"
#include "event.h"
#include <vector>

/*
** Forgets everything about a rollback session. Called when a new game starts and when playback
** ends.
*/
void Rollback_Reset(void);

/*
** True while a live rollback session or a replay rollback test is running.
*/
bool Rollback_Is_Active(void);
bool Rollback_Is_Live(void);
bool Rollback_Is_Resimulating(void);

/*
** Starts a live rollback session once the normal network handshake has finished and simulates the
** current frame. Queue_AI routes every following frame to Rollback_Tick_Live.
*/
void Rollback_Start_Live(void);
void Rollback_Tick_Live(void);

/*
** The outcome of confirmed frames, for Main_Loop. Predicted victories wait until their frame is
** confirmed and no later rollback can undo them.
*/
void Rollback_Take_Confirmed_Outcome(bool& wins, bool& loses, bool& restarts);
void Rollback_Finalize_Confirmed_End(void);

/*
** Replay-driven test of the engine. REDALERT_ROLLBACK_TEST_DELAY selects the simulated lateness in
** frames. Rollback_Playback_Test_Start is called by Start_Playback; Queue_Playback then calls
** Rollback_Playback_Test_Frame instead of executing the recorded events normally.
*/
bool Rollback_Playback_Test_Is_Active(void);
bool Rollback_Playback_Test_Start(void);
void Rollback_Playback_Test_Frame(void);

/*
** The parts of the queue that the engine drives. The queue owns the event lists and the replay
** recorder, so the engine asks it to capture the local turn, execute one frame, compute its CRC
** and record a confirmed frame.
*/
void Rollback_Queue_Capture_Local(std::vector<EventClass>& events);
void Rollback_Queue_Execute_Frame(int frame, std::vector<std::vector<EventClass>> const& events);
unsigned int Rollback_Queue_Compute_CRC(void);
void Rollback_Queue_Record_Frame(int frame,
                                 unsigned int crc,
                                 COORDINATE coord,
                                 std::vector<std::vector<EventClass>> const& events);
void Rollback_Queue_Stop_Game(void);

#ifdef NETWORKING
bool Rollback_Is_Packet(void const* data, int length);
void Rollback_Defer_Packet(void const* data, int length, int id);
#endif

#endif