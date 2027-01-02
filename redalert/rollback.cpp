// TiberianDawn.DLL and RedAlert.dll and corresponding source code is free
// software: you can redistribute it and/or modify it under the terms of
// the GNU General Public License as published by the Free Software Foundation,
// either version 3 of the License, or (at your option) any later version.

/*
** Rollback netcode.
**
** The engine keeps a snapshot of the simulation at the start of every frame, taken through the
** existing Save_Snapshot/Load_Snapshot code. Each frame it executes every player's turn for that
** frame. A remote turn that has not arrived yet is predicted as an empty turn. When a real turn
** contradicts the prediction, the engine restores the newest snapshot at or before that frame,
** runs the game logic and the known turns forward to the present, and replaces the snapshots and
** frame hashes on the way. Confirmed frames are recorded to the replay and checked against the
** state hash sent by the other players.
**
** The model follows ShieldBattery's rollback engine (docs/rollback.md and game/src/rollback/):
** one turn per player per frame, empty-turn prediction, rollback from a snapshot before the
** mispredicted frame, and confirmed-only replay recording and game end.
*/

#include "function.h"
#include "rollback.h"
#include "spawner.h"
#include "replay.h"
#include "common/connect.h"
#include "common/debugstring.h"
#include "common/framelimit.h"
#include "common/xpipe.h"
#include "common/xstraw.h"
#include <algorithm>
#include <chrono>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <map>
#include <string>
#include <vector>

/* The deepest a client runs ahead of the newest frame whose turns are all known. */
static int const ROLLBACK_PREDICTION_LIMIT = 8;

/* Frames between state hash reports. */
static int const ROLLBACK_HASH_INTERVAL = 8;

/*
** Frames between snapshots. Frame CRCs and tactical coordinates are still computed every frame;
** only the expensive full-state snapshot is skipped. The first frame always takes one.
*/
static int const ROLLBACK_SNAPSHOT_INTERVAL = 4;

/* A live packet keeps the turn stream reliable but gives up a connection only after a long wait. */
static int const ROLLBACK_SEND_QUEUE_LIMIT = 24;

/* Dropped snapshot buffers kept for the next snapshot. */
static size_t const ROLLBACK_SPARE_BUFFERS = 4;
static int const ROLLBACK_STALL_TIMEOUT = 17 * TIMER_SECOND; // 17 seconds, like the spawner timeout.

namespace
{
    /*
** Snapshot bytes written by the rollback and replay engines. The buffer remembers its capacity
** and is handed from a dropped snapshot to the next one, so it is allocated once and never
** zero-filled.
*/
    struct SnapshotBuffer
    {
        SnapshotBuffer()
            : Length(0)
            , Capacity(0)
        {
        }

        char* Data(void)
        {
            return Bytes.get();
        }
        char const* Data(void) const
        {
            return Bytes.get();
        }
        size_t Size(void) const
        {
            return Length;
        }

        void Grow(size_t needed)
        {
            if (needed <= Capacity) {
                return;
            }
            size_t newCapacity = Capacity < 64 * 1024 ? 64 * 1024 : Capacity;
            while (newCapacity < needed) {
                size_t next = newCapacity + newCapacity / 2;
                if (next < needed) {
                    next = needed;
                }
                newCapacity = next;
            }
            std::unique_ptr<char[]> bytes(new char[newCapacity]);
            if (Length > 0) {
                memcpy(bytes.get(), Bytes.get(), Length);
            }
            Bytes = std::move(bytes);
            Capacity = newCapacity;
        }

        std::unique_ptr<char[]> Bytes;
        size_t Length;
        size_t Capacity;
    };

    class RollbackVectorPipe : public Pipe
    {
    public:
        RollbackVectorPipe(SnapshotBuffer& data)
            : Data(data)
        {
            Data.Length = 0;
        }
        using Pipe::Put;
        virtual int Put(void const* source, int slen)
        {
            if (slen <= 0) {
                return slen;
            }
            Data.Grow(Data.Length + (size_t)slen);
            memcpy(Data.Data() + Data.Length, source, (size_t)slen);
            Data.Length += (size_t)slen;
            return slen;
        }

    private:
        SnapshotBuffer& Data;
    };

    struct Snapshot
    {
        Snapshot()
            : Frame(0)
            , GameSpeed(0)
            , NumPlayers(0)
            , MaxAhead(0)
            , FrameSendRate(0)
            , DesiredFrameRate(0)
            , IsTimeQuake(false)
            , TimeQuakeCenter(TARGET_NONE)
            , IsPendingTimeQuake(false)
            , IsAutoSonarPulse(false)
        {
        }

        int Frame;
        SnapshotBuffer Data;

        /*
    ** State that is not part of Save_Snapshot, saved separately like the replay bar does.
    */
        SpecialClass Special;
        unsigned int GameSpeed;
        int NumPlayers;
        unsigned int MaxAhead;
        unsigned int FrameSendRate;
        int DesiredFrameRate;
        bool IsTimeQuake;
        TARGET TimeQuakeCenter;
        bool IsPendingTimeQuake;
        bool IsAutoSonarPulse;
    };

    struct Turn
    {
        Turn()
            : Complete(false)
        {
        }

        bool Complete;
        std::vector<EventClass> Events;
    };

    struct FrameState
    {
        FrameState()
            : Crc(0)
            , Coord(0)
            , Wins(false)
            , Loses(false)
            , Restarts(false)
        {
        }

        unsigned int Crc;
        COORDINATE Coord;
        std::vector<std::vector<EventClass>> Events;
        bool Wins;
        bool Loses;
        bool Restarts;
    };

    /*
** One replay frame, kept by the replay-driven test.
*/
    struct TestFrame
    {
        TestFrame()
            : HasCrc(false)
            , Crc(0)
        {
        }

        bool HasCrc;
        unsigned int Crc;
        std::vector<std::vector<EventClass>> Events;
    };

    class RollbackEngine
    {
    public:
        RollbackEngine()
        {
            Reset();
        }

        void Reset()
        {
            Running = false;
            TestMode = false;
            LiveReplay = false;
            Resimulating = false;
            LocalSlot = -1;
            Frontier = 0;
            Confirmed = 0;
            EarliestMispredicted = -1;
            PendingWins = false;
            PendingLoses = false;
            PendingRestarts = false;
            Finalized = false;
            Rollbacks = 0;
            MispredictedTurns = 0;
            ConfirmedPredictions = 0;
            PredictedSteps = 0;
            MaxRollbackDepth = 0;
            Mismatches = 0;
            FirstMismatchFrame = -1;
            FirstMismatchExpected = 0;
            FirstMismatchActual = 0;
            Snapshots.clear();
            Meta.clear();
            for (int slot = 0; slot < MAX_PLAYERS; slot++) {
                Turns[slot].clear();
                Partial[slot].clear();
                Required[slot] = false;
                KnownUntil[slot] = 0;
            }
            OwnReports.clear();
            for (int slot = 0; slot < MAX_PLAYERS; slot++) {
                RemoteReports[slot].clear();
            }
            NextSendFrame = 0;
            NextSendChunk = 0;
            LatestHashFrame = -1;
            LatestHash = 0;
            OutOfSync = false;
            LiveAnimInterval = 0;
            LiveFrameLimit = 0;
            LocalDelay = 0;
            LiveLatencyMs = 0;
            LiveLatencyJitterMs = 0;
            LatencySequence = 0;
            PacketsSent = 0;
            PacketsReceived = 0;
            StartTime = std::chrono::steady_clock::now();
            SnapshotTime = 0;
            SnapshotBytes = 0;
            SnapshotBytesMax = 0;
            SnapshotCount = 0;
            SpareSnapshotBuffers.clear();
            RestoreTime = 0;
            StepTime = 0;
            LogicTime = 0;
            LogicMax = 0;
            LogicFrames = 0;
            ResimulateTime = 0;
        }

        void Start(bool test, int localSlot)
        {
            Reset();
            TestMode = test;
            LocalSlot = localSlot;
            Running = true;
            for (int slot = 0; slot < MAX_PLAYERS; slot++) {
                HousesType house = (HousesType)(HOUSE_MULTI1 + slot);
                HouseClass* hptr = HouseClass::As_Pointer(house);
                Required[slot] = hptr != NULL && hptr->IsHuman;
            }
            if (LocalSlot >= 0 && LocalSlot < MAX_PLAYERS) {
                Required[LocalSlot] = true;
            }
        }

        void InsertComplete(int slot, int frame, std::vector<EventClass> const& events)
        {
            if (slot < 0 || slot >= MAX_PLAYERS || frame < 0) {
                return;
            }
            if (Turns[slot].find(frame) != Turns[slot].end()) {
                return;
            }
            /*
        ** A repeated packet for a frame whose turn was already known must not reinsert it after
        ** its turn was pruned. A frame before KnownUntil is complete and has no snapshot to roll
        ** back to.
        */
            if (frame < KnownUntil[slot]) {
                return;
            }
            Turn turn;
            turn.Complete = true;
            turn.Events = events;
            Turns[slot][frame] = turn;

            if (frame < Frontier) {
                if (!events.empty()) {
                    MispredictedTurns++;
                    if (EarliestMispredicted < 0 || frame < EarliestMispredicted) {
                        EarliestMispredicted = frame;
                    }
                } else {
                    ConfirmedPredictions++;
                }
            }
            while (Turns[slot].find(KnownUntil[slot]) != Turns[slot].end() && Turns[slot][KnownUntil[slot]].Complete) {
                KnownUntil[slot]++;
            }
        }

        int KnownUntilForRequired(void) const
        {
            int known = INT_MAX;
            for (int slot = 0; slot < MAX_PLAYERS; slot++) {
                if (Required[slot] && KnownUntil[slot] < known) {
                    known = KnownUntil[slot];
                }
            }
            return known == INT_MAX ? Frontier + ROLLBACK_PREDICTION_LIMIT : known;
        }

        bool CanRun(int frame) const
        {
            int known = KnownUntilForRequired();
            return frame < known + ROLLBACK_PREDICTION_LIMIT;
        }

        std::vector<std::vector<EventClass>> Dispatch(int frame, int* predicted)
        {
            std::vector<std::vector<EventClass>> result(MAX_PLAYERS);
            int predictionCount = 0;
            for (int slot = 0; slot < MAX_PLAYERS; slot++) {
                if (!Required[slot]) {
                    continue;
                }
                std::map<int, Turn>::const_iterator it = Turns[slot].find(frame);
                if (it != Turns[slot].end() && it->second.Complete) {
                    result[slot] = it->second.Events;
                } else {
                    predictionCount++;
                }
            }
            if (predicted != NULL) {
                *predicted = predictionCount;
            }
            return result;
        }

        void TakeSnapshot(int frame)
        {
            std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
            Snapshot snapshot;
            snapshot.Frame = frame;
            snapshot.Special = Special;
            snapshot.GameSpeed = Options.GameSpeed;
            snapshot.NumPlayers = Session.NumPlayers;
            snapshot.MaxAhead = Session.MaxAhead;
            snapshot.FrameSendRate = Session.FrameSendRate;
            snapshot.DesiredFrameRate = Session.DesiredFrameRate;
            snapshot.IsTimeQuake = TimeQuake;
            snapshot.TimeQuakeCenter = TimeQuakeCenter;
            snapshot.IsPendingTimeQuake = PendingTimeQuake;
            snapshot.IsAutoSonarPulse = bAutoSonarPulse;

            /*
        ** Reuse the buffer of a dropped snapshot, or size a fresh one like the previous
        ** snapshot, so it is not reallocated while it grows.
        */
            if (!SpareSnapshotBuffers.empty()) {
                snapshot.Data = std::move(SpareSnapshotBuffers.back());
                SpareSnapshotBuffers.pop_back();
                snapshot.Data.Length = 0;
            } else if (!Snapshots.empty()) {
                snapshot.Data.Grow(Snapshots.rbegin()->second.Data.Capacity);
            }
            RollbackVectorPipe pipe(snapshot.Data);
            Save_Snapshot(pipe);
            SnapshotBytes += snapshot.Data.Size();
            if (snapshot.Data.Size() > (size_t)SnapshotBytesMax) {
                SnapshotBytesMax = snapshot.Data.Size();
            }
            SnapshotCount++;
            std::map<int, Snapshot>::iterator existing = Snapshots.find(frame);
            if (existing != Snapshots.end()) {
                RecycleBuffer(existing->second.Data);
                existing->second = std::move(snapshot);
            } else {
                Snapshots[frame] = std::move(snapshot);
            }
            PruneSnapshots();

            SnapshotTime +=
                std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count();
        }

        /*
    ** Drops snapshots that can no longer be restored. Every snapshot after Confirmed stays,
    ** because a mispredicted frame after Confirmed may need any of them. Before Confirmed only
    ** the newest snapshot is kept, so a rollback always has a snapshot at or before its first
    ** mispredicted frame.
    */
        void PruneSnapshots(void)
        {
            while (Snapshots.size() > 1) {
                std::map<int, Snapshot>::iterator oldest = Snapshots.begin();
                std::map<int, Snapshot>::iterator next = oldest;
                ++next;
                if (next->first > Confirmed) {
                    break;
                }
                RecycleBuffer(oldest->second.Data);
                Snapshots.erase(oldest);
            }
        }

        void RecycleBuffer(SnapshotBuffer& buffer)
        {
            if (!buffer.Bytes) {
                return;
            }
            buffer.Length = 0;
            if (SpareSnapshotBuffers.size() < ROLLBACK_SPARE_BUFFERS) {
                SpareSnapshotBuffers.push_back(std::move(buffer));
            }
        }

        void RestoreSnapshot(Snapshot const& snapshot)
        {
            std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();

            /*
        ** Keep the camera, sidebar and local selection, which belong to the person and not to the
        ** simulation.
        */
            COORDINATE view = Map.DesiredTacticalCoord;
            bool sidebar = Map.IsSidebarActive;
            std::vector<std::vector<TARGET>> selection(HOUSE_COUNT);
            for (int context = HOUSE_FIRST; context < HOUSE_COUNT; context++) {
                DynamicVectorClass<ObjectClass*>& objects = CurrentObject.Raw(context);
                for (int index = 0; index < objects.Count(); index++) {
                    ObjectClass* object = objects[index];
                    if (object != NULL) {
                        selection[context].push_back(object->As_Target());
                    }
                }
            }

            BufferStraw straw(snapshot.Data.Data(), (int)snapshot.Data.Size());
            Load_Snapshot(straw);

            Special = snapshot.Special;
            Options.GameSpeed = snapshot.GameSpeed;
            Session.NumPlayers = snapshot.NumPlayers;
            Session.MaxAhead = snapshot.MaxAhead;
            Session.FrameSendRate = snapshot.FrameSendRate;
            Session.DesiredFrameRate = snapshot.DesiredFrameRate;
            TimeQuake = snapshot.IsTimeQuake;
            PendingTimeQuake = snapshot.IsPendingTimeQuake;
            TimeQuakeCenter = snapshot.TimeQuakeCenter;
            bAutoSonarPulse = snapshot.IsAutoSonarPulse;

            Frame = snapshot.Frame;
            PlayerWins = false;
            PlayerLoses = false;
            PlayerRestarts = false;

            Map.Activate(sidebar ? 1 : 0);
            Map.Set_Tactical_Position(view);
            Session.Messages.Reset();

            CurrentObject.Clear_All();
            for (int context = HOUSE_FIRST; context < HOUSE_COUNT; context++) {
                HouseClass* house = HouseClass::As_Pointer((HousesType)context);
                for (size_t index = 0; index < selection[context].size(); index++) {
                    ObjectClass* object = As_Object(selection[context][index]);
                    if (object != NULL && object->IsActive) {
                        object->Set_Selected_By_Player(house);
                    }
                }
            }
            if (PlayerPtr != NULL) {
                CurrentObject.Set_Active_Context(PlayerPtr->Class->House);
            }
            Map.Flag_To_Redraw(true);

            RestoreTime +=
                std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count();
        }

        void UpdateFrameState(int frame)
        {
            if (frame == 0 || (frame % ROLLBACK_SNAPSHOT_INTERVAL) == 0) {
                TakeSnapshot(frame);
            }

            unsigned int crc = Rollback_Queue_Compute_CRC();
            COORDINATE coord = Map.DesiredTacticalCoord;

            /*
        ** A frame before Confirmed was already confirmed, recorded and erased. Re-simulating it
        ** after a rollback must not bring its Meta entry back.
        */
            if (frame >= Confirmed) {
                FrameState& state = Meta[frame];
                state.Crc = crc;
                state.Coord = coord;
            }
        }

        void ExecuteFrame(int frame, std::vector<std::vector<EventClass>> const& events, bool addElapsed)
        {
            FrameState* state = NULL;
            if (frame >= Confirmed) {
                state = &Meta[frame];
                state->Events = events;
            }
            std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
            Rollback_Queue_Execute_Frame(frame, events);
            StepTime +=
                std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count();
            if (state != NULL) {
                state->Wins = PlayerWins;
                state->Loses = PlayerLoses;
                state->Restarts = PlayerRestarts;
            }
            if (!TestMode) {
                /*
            ** Main_Loop reads the outcome of a confirmed frame through
            ** Rollback_Take_Confirmed_Outcome. Clearing them here keeps a prediction's victory
            ** from leaking into the next frame's outcome.
            */
                PlayerWins = false;
                PlayerLoses = false;
                PlayerRestarts = false;
            }
            if (addElapsed) {
                Score.ElapsedTime += TIMER_SECOND / TICKS_PER_SECOND;
            }
        }

        /*
    ** Runs Logic.AI for the next frame, the same way Main_Loop does between two Queue_AI calls.
    */
        void AdvanceLogic(int nextFrame)
        {
            Frame = nextFrame;
            DisplayClass::Layer[LAYER_GROUND].Sort();
            TimeQuake = PendingTimeQuake;
            PendingTimeQuake = false;
            std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
            Logic.AI();
            long long elapsed =
                std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count();
            LogicTime += elapsed;
            LogicMax = elapsed > LogicMax ? elapsed : LogicMax;
            LogicFrames++;
            TimeQuake = false;
            if (!PendingTimeQuake) {
                TimeQuakeCenter = 0;
            }
        }

        Snapshot const* FindSnapshotAtOrBefore(int frame) const
        {
            if (Snapshots.empty()) {
                return NULL;
            }
            std::map<int, Snapshot>::const_iterator it = Snapshots.upper_bound(frame);
            if (it == Snapshots.begin()) {
                return NULL;
            }
            --it;
            return &it->second;
        }

        /*
    ** Restores a snapshot before target and simulates forward to the start of frame
    ** currentFrame (after its Logic.AI, before its events). The current frame itself is left for
    ** the normal tick.
    */
        bool ResimulateLive(int target, int currentFrame)
        {
            Snapshot const* restored = FindSnapshotAtOrBefore(target);
            if (restored == NULL) {
                DBG_WARN("Rollback: no snapshot at or before frame %d (confirmed %d, frontier %d)",
                         target,
                         Confirmed,
                         Frontier);
                return false;
            }
            int restoredFrame = restored->Frame;
            int depth = currentFrame - restoredFrame;
            if (depth > MaxRollbackDepth) {
                MaxRollbackDepth = depth;
            }
            Rollbacks++;
            RestoreSnapshot(*restored);
            Resimulating = true;
            std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();

            for (int frame = restoredFrame; frame < currentFrame; frame++) {
                std::vector<std::vector<EventClass>> events = Dispatch(frame, NULL);
                ExecuteFrame(frame, events, true);
                AdvanceLogic(frame + 1);
                UpdateFrameState(frame + 1);
            }
            ResimulateTime +=
                std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count();
            Resimulating = false;
            Map.Flag_To_Redraw(true);
            return true;
        }

        /*
    ** Restores a snapshot before target and simulates through lastFrame, inclusive. Used when
    ** the replay test receives the last late turns after the last frame has already run.
    */
        bool ResimulateInclusive(int target, int lastFrame)
        {
            Snapshot const* restored = FindSnapshotAtOrBefore(target);
            if (restored == NULL) {
                DBG_WARN("Rollback: no snapshot at or before frame %d (confirmed %d, frontier %d)",
                         target,
                         Confirmed,
                         Frontier);
                return false;
            }
            int restoredFrame = restored->Frame;
            int depth = lastFrame - restoredFrame + 1;
            if (depth > MaxRollbackDepth) {
                MaxRollbackDepth = depth;
            }
            Rollbacks++;
            RestoreSnapshot(*restored);
            Resimulating = true;
            std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();

            for (int frame = restoredFrame; frame <= lastFrame; frame++) {
                std::vector<std::vector<EventClass>> events = Dispatch(frame, NULL);
                ExecuteFrame(frame, events, frame < lastFrame);
                if (frame < lastFrame) {
                    AdvanceLogic(frame + 1);
                    UpdateFrameState(frame + 1);
                }
            }
            ResimulateTime +=
                std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count();
            Resimulating = false;
            Map.Flag_To_Redraw(true);
            return true;
        }

        void TickFrame(int frame)
        {
            if (EarliestMispredicted >= 0) {
                int target = EarliestMispredicted;
                EarliestMispredicted = -1;
                if (target < frame) {
                    if (ResimulateLive(target, frame)) {
                        /*
                    ** ResimulateLive left the state at the start of frame, already snapshotted
                    ** and hashed.
                    */
                    } else {
                        UpdateFrameState(frame);
                    }
                } else {
                    UpdateFrameState(frame);
                }
            } else {
                UpdateFrameState(frame);
            }

            int predicted = 0;
            std::vector<std::vector<EventClass>> events = Dispatch(frame, &predicted);
            if (predicted != 0) {
                PredictedSteps++;
            }
            ExecuteFrame(frame, events, false);
            Frontier = frame + 1;
            ConfirmFrames();
        }

        void ConfirmFrames(void)
        {
            while (Confirmed < Frontier) {
                int known = KnownUntilForRequired();
                if (Confirmed >= known) {
                    break;
                }
                std::map<int, FrameState>::iterator it = Meta.find(Confirmed);
                if (it == Meta.end()) {
                    break;
                }
                FrameState& state = it->second;

                if (TestMode || LiveReplay) {
                    std::map<int, TestFrame>::const_iterator expected = TestFrames.find(Confirmed);
                    if (expected != TestFrames.end() && expected->second.HasCrc && expected->second.Crc != state.Crc) {
                        if (Mismatches == 0) {
                            FirstMismatchFrame = Confirmed;
                            FirstMismatchExpected = expected->second.Crc;
                            FirstMismatchActual = state.Crc;
                            if (LiveReplay) {
                                DBG_WARN("Rollback live replay: CRC mismatch at frame %d (expected %08x, actual %08x)",
                                         Confirmed,
                                         expected->second.Crc,
                                         state.Crc);
                            }
                        }
                        Mismatches++;
                    }
                }
                if (!TestMode) {
                    if (Session.Record) {
                        Rollback_Queue_Record_Frame(Confirmed, state.Crc, state.Coord, state.Events);
                    }
                    if (state.Wins) {
                        PendingWins = true;
                    }
                    if (state.Loses) {
                        PendingLoses = true;
                    }
                    if (state.Restarts) {
                        PendingRestarts = true;
                    }
                    if (Confirmed > 0 && (Confirmed % ROLLBACK_HASH_INTERVAL) == 0) {
                        OwnReports[Confirmed] = state.Crc;
                        CheckHashReports(Confirmed, state.Crc);
                        LatestHashFrame = Confirmed;
                        LatestHash = state.Crc;
                    }
                }

                Meta.erase(it);
                Confirmed++;
            }

            PruneSnapshots();

            /*
        ** Re-simulating from the oldest kept snapshot needs the turns of every frame from there
        ** on, including frames that are already confirmed.
        */
            int keepFrom = Snapshots.empty() ? Confirmed : Snapshots.begin()->first;
            for (int slot = 0; slot < MAX_PLAYERS; slot++) {
                for (std::map<int, Turn>::iterator it = Turns[slot].begin(); it != Turns[slot].end();) {
                    if (it->first < keepFrom) {
                        Turns[slot].erase(it++);
                    } else {
                        ++it;
                    }
                }
            }
        }

        void CheckHashReports(int frame, unsigned int hash)
        {
            for (int slot = 0; slot < MAX_PLAYERS; slot++) {
                std::map<int, unsigned int>::const_iterator it = RemoteReports[slot].find(frame);
                if (it != RemoteReports[slot].end() && it->second != hash && !OutOfSync) {
                    OutOfSync = true;
                    DBG_WARN("Rollback: state hash mismatch for frame %d from slot %d (ours %08x, theirs %08x)",
                             frame,
                             slot,
                             hash,
                             it->second);
                    Spawner.On_Out_Of_Sync();
                }
            }
            while (!OwnReports.empty() && OwnReports.begin()->first < frame - ROLLBACK_HASH_INTERVAL * 4) {
                OwnReports.erase(OwnReports.begin());
            }
            for (int slot = 0; slot < MAX_PLAYERS; slot++) {
                while (!RemoteReports[slot].empty()
                       && RemoteReports[slot].begin()->first < frame - ROLLBACK_HASH_INTERVAL * 4) {
                    RemoteReports[slot].erase(RemoteReports[slot].begin());
                }
            }
        }

        void ReceiveHashReport(int slot, int frame, unsigned int hash)
        {
            if (slot < 0 || slot >= MAX_PLAYERS || frame <= 0 || (frame % ROLLBACK_HASH_INTERVAL) != 0) {
                return;
            }
            RemoteReports[slot][frame] = hash;
            std::map<int, unsigned int>::const_iterator own = OwnReports.find(frame);
            if (own != OwnReports.end() && own->second != hash && !OutOfSync) {
                OutOfSync = true;
                DBG_WARN("Rollback: state hash mismatch for frame %d from slot %d (ours %08x, theirs %08x)",
                         frame,
                         slot,
                         own->second,
                         hash);
                Spawner.On_Out_Of_Sync();
            }
        }

        int LocalSlot;
        bool Running;
        bool TestMode;
        bool LiveReplay;
        bool Resimulating;
        bool Required[MAX_PLAYERS];
        std::map<int, Turn> Turns[MAX_PLAYERS];
        std::map<int, Turn> Partial[MAX_PLAYERS];
        int KnownUntil[MAX_PLAYERS];
        int Frontier;
        int Confirmed;
        int EarliestMispredicted;

        std::map<int, Snapshot> Snapshots;
        std::vector<SnapshotBuffer> SpareSnapshotBuffers;
        std::map<int, FrameState> Meta;

        bool PendingWins;
        bool PendingLoses;
        bool PendingRestarts;
        bool Finalized;

        /* Statistics. */
        int Rollbacks;
        int MispredictedTurns;
        int ConfirmedPredictions;
        int PredictedSteps;
        int MaxRollbackDepth;
        int Mismatches;
        int FirstMismatchFrame;
        unsigned int FirstMismatchExpected;
        unsigned int FirstMismatchActual;
        std::chrono::steady_clock::time_point StartTime;
        long long SnapshotTime;
        long long SnapshotBytes;
        long long SnapshotBytesMax;
        int SnapshotCount;
        long long RestoreTime;
        long long StepTime;
        long long LogicTime; // Logic.AI of the re-simulated frames.
        long long LogicMax;
        int LogicFrames;
        long long ResimulateTime; // Re-simulated frames in full, including their snapshots and CRCs.

        /* Live transport state. */
        int NextSendFrame;
        int NextSendChunk;
        int LatestHashFrame;
        unsigned int LatestHash;
        bool OutOfSync;
        int LiveAnimInterval;
        int LiveFrameLimit;
        int LocalDelay;
        int LiveLatencyMs;
        int LiveLatencyJitterMs;
        int LatencySequence;
        int PacketsSent;
        int PacketsReceived;
        std::map<int, unsigned int> OwnReports;
        std::map<int, unsigned int> RemoteReports[MAX_PLAYERS];

        /* Replay-driven test data. */
        std::map<int, TestFrame> TestFrames;
        int TestLastFrame;
        int TestLocalSlot;
        int TestDelay;
        int TestJitter;
        std::vector<int> TestArrival[MAX_PLAYERS];
        int TestNextArrival[MAX_PLAYERS];
        bool TestPrepared;
    };

    RollbackEngine Engine;

    /*
** Replay test state.
*/
    bool TestRequested = false;
    std::string TestLogName;

    std::vector<EventClass> const EmptyEvents;

    void WriteTestProgress(char const* stage)
    {
        if (TestLogName.empty()) {
            return;
        }
        std::string name = TestLogName + ".progress";
        FILE* file = fopen(name.c_str(), "wt");
        if (file != NULL) {
            fprintf(file,
                    "stage=%s frame=%d last=%d frontier=%d confirmed=%d rollbacks=%d mispred=%d prepared=%d\n",
                    stage,
                    Frame,
                    Engine.TestLastFrame,
                    Engine.Frontier,
                    Engine.Confirmed,
                    Engine.Rollbacks,
                    Engine.EarliestMispredicted,
                    Engine.TestPrepared ? 1 : 0);
            fclose(file);
        }
    }

    void PrepareTestAtFirstFrame()
    {
        Engine.LocalSlot = PlayerPtr->ID - HOUSE_MULTI1;
        Engine.TestLocalSlot = Engine.LocalSlot;
        Engine.Running = true;
        Engine.TestMode = true;
        for (int slot = 0; slot < MAX_PLAYERS; slot++) {
            HousesType house = (HousesType)(HOUSE_MULTI1 + slot);
            HouseClass* hptr = HouseClass::As_Pointer(house);
            Engine.Required[slot] = hptr != NULL && hptr->IsHuman;
            Engine.TestNextArrival[slot] = 0;
        }
        if (Engine.LocalSlot >= 0 && Engine.LocalSlot < MAX_PLAYERS) {
            Engine.Required[Engine.LocalSlot] = true;
        }

        /*
    ** Schedule each remote turn's arrival, with ordered arrivals so frame n+1 never reaches the
    ** test client before frame n. Every required slot sends a turn each frame, even an empty one.
    */
        for (int slot = 0; slot < MAX_PLAYERS; slot++) {
            Engine.TestArrival[slot].assign(Engine.TestLastFrame + 1, 0);
            if (!Engine.Required[slot] || slot == Engine.LocalSlot) {
                continue;
            }
            int previous = -1;
            for (int frame = 0; frame <= Engine.TestLastFrame; frame++) {
                unsigned int h = 2166136261u;
                h = (h ^ (unsigned int)slot) * 16777619u;
                h = (h ^ (unsigned int)frame) * 16777619u;
                int jitter = Engine.TestJitter > 0 ? (int)(h % (unsigned int)(Engine.TestJitter + 1)) : 0;
                int arrival = frame + Engine.TestDelay + jitter;
                if (arrival < previous) {
                    arrival = previous;
                }
                Engine.TestArrival[slot][frame] = arrival;
                previous = arrival;
            }
        }
        Engine.TestPrepared = true;
    }

    std::vector<EventClass> const& TestEvents(int slot, int frame)
    {
        std::map<int, TestFrame>::const_iterator it = Engine.TestFrames.find(frame);
        if (it == Engine.TestFrames.end() || slot < 0 || slot >= MAX_PLAYERS) {
            return EmptyEvents;
        }
        return it->second.Events[slot];
    }

    void TestFeedArrivals(int frame, bool all)
    {
        for (int slot = 0; slot < MAX_PLAYERS; slot++) {
            if (!Engine.Required[slot] || slot == Engine.LocalSlot) {
                continue;
            }
            while (Engine.TestNextArrival[slot] <= Engine.TestLastFrame) {
                int next = Engine.TestNextArrival[slot];
                if (!all && Engine.TestArrival[slot][next] > frame) {
                    break;
                }
                Engine.InsertComplete(slot, next, TestEvents(slot, next));
                Engine.TestNextArrival[slot]++;
            }
        }
    }

    void FinishTest(void)
    {
        bool passed = Engine.Confirmed >= Engine.TestLastFrame + 1 && Engine.Mismatches == 0 && !Engine.OutOfSync;
        FILE* file = fopen(TestLogName.c_str(), "wt");
        if (file != NULL) {
            double seconds = std::chrono::duration_cast<std::chrono::duration<double>>(std::chrono::steady_clock::now()
                                                                                       - Engine.StartTime)
                                 .count();
            fprintf(file, "%s\n", passed ? "ROLLBACK TEST PASS" : "ROLLBACK TEST FAIL");
            fprintf(file,
                    "frames=%d confirmed=%d delay=%d jitter=%d\n",
                    Engine.TestLastFrame + 1,
                    Engine.Confirmed,
                    Engine.TestDelay,
                    Engine.TestJitter);
            fprintf(file,
                    "rollbacks=%d max_depth=%d predicted_steps=%d mispredicted_turns=%d confirmed_predictions=%d\n",
                    Engine.Rollbacks,
                    Engine.MaxRollbackDepth,
                    Engine.PredictedSteps,
                    Engine.MispredictedTurns,
                    Engine.ConfirmedPredictions);
            fprintf(file, "crc_mismatches=%d", Engine.Mismatches);
            if (Engine.Mismatches != 0) {
                fprintf(file,
                        " first_frame=%d expected=%08x actual=%08x",
                        Engine.FirstMismatchFrame,
                        Engine.FirstMismatchExpected,
                        Engine.FirstMismatchActual);
            }
            fprintf(file, "\n");
            fprintf(file,
                    "logic_frames=%d logic_ms=%.1f logic_max_ms=%.2f resimulate_ms=%.1f\n",
                    Engine.LogicFrames,
                    Engine.LogicTime / 1000.0,
                    Engine.LogicMax / 1000.0,
                    Engine.ResimulateTime / 1000.0);
            fprintf(file,
                    "snapshot_ms=%.1f restore_ms=%.1f step_ms=%.1f wall_s=%.1f\n",
                    Engine.SnapshotTime / 1000.0,
                    Engine.RestoreTime / 1000.0,
                    Engine.StepTime / 1000.0,
                    seconds);
            fprintf(file,
                    "snapshot_bytes=%lld average=%lld max=%lld\n",
                    Engine.SnapshotBytes,
                    Engine.SnapshotCount > 0 ? Engine.SnapshotBytes / Engine.SnapshotCount : 0,
                    Engine.SnapshotBytesMax);
            fclose(file);
        }
        fflush(stdout);
        fflush(stderr);
        std::exit(passed ? 0 : 1);
    }

#ifdef NETWORKING
#pragma pack(push, 1)
    struct RollbackPacketHeader
    {
        unsigned int Magic;
        int Frame;
        int Chunk;
        int HashFrame;
        unsigned int StateHash;
        unsigned short SenderSlot;
        unsigned short EventCount;
        unsigned short Flags;
        unsigned short Reserved;
        unsigned int Reserved2;
    };
#pragma pack(pop)

    static unsigned int const ROLLBACK_MAGIC = 0x314C4252; // "RBL1"
    static unsigned short const ROLLBACK_FLAG_LAST = 1;

    /*
** Rollback packets that arrived while the lockstep handshake was still waiting for a FRAMESYNC.
** They are kept here and processed once the rollback session starts.
*/
    std::vector<std::pair<int, std::string>> DeferredPackets;

    struct DelayedPacket
    {
        int Id;
        std::string Data;
        std::chrono::steady_clock::time_point Release;
    };
    std::vector<DelayedPacket> DelayedPackets;

    int MaxPacketEvents(void)
    {
        int maxPacket = ((546 - (int)sizeof(CommHeaderType)) / (int)sizeof(EventClass)) * (int)sizeof(EventClass);
        int room = maxPacket - (int)sizeof(RollbackPacketHeader);
        return room > 0 ? room / (int)sizeof(EventClass) : 0;
    }

    void WriteLiveProgress(char const* stage)
    {
        char const* env = getenv("REDALERT_ROLLBACK_LIVE_PROGRESS");
        if (env == NULL || env[0] == '\0') {
            return;
        }
        FILE* file = fopen(env, "wt");
        if (file != NULL) {
            fprintf(file,
                    "stage=%s frame=%d frontier=%d confirmed=%d rollbacks=%d mispred=%d sent=%d received=%d queue=%d "
                    "local=%d req=%d%d k0=%d k1=%d t0=%d t1=%d\n",
                    stage,
                    Frame,
                    Engine.Frontier,
                    Engine.Confirmed,
                    Engine.Rollbacks,
                    Engine.EarliestMispredicted,
                    Engine.PacketsSent,
                    Engine.PacketsReceived,
                    Ipx.Private_Num_Send(),
                    Engine.LocalSlot,
                    Engine.Required[0] ? 1 : 0,
                    Engine.Required[1] ? 1 : 0,
                    Engine.KnownUntil[0],
                    Engine.KnownUntil[1],
                    (int)Engine.Turns[0].size(),
                    (int)Engine.Turns[1].size());
            fclose(file);
        }
    }

    void SendLocalTurns(void)
    {
        int maxEvents = MaxPacketEvents();
        if (maxEvents <= 0) {
            return;
        }
        while (Engine.NextSendFrame < Engine.KnownUntil[Engine.LocalSlot]) {
            int frame = Engine.NextSendFrame;
            if (Engine.LocalSlot < 0 || Engine.LocalSlot >= MAX_PLAYERS) {
                return;
            }
            std::map<int, Turn>::const_iterator it = Engine.Turns[Engine.LocalSlot].find(frame);
            if (it == Engine.Turns[Engine.LocalSlot].end() || !it->second.Complete) {
                return;
            }
            std::vector<EventClass> const& events = it->second.Events;
            int totalChunks = events.empty() ? 1 : ((int)events.size() + maxEvents - 1) / maxEvents;
            while (Engine.NextSendChunk < totalChunks) {
                if (Ipx.Private_Num_Send() >= ROLLBACK_SEND_QUEUE_LIMIT) {
                    return;
                }
                int first = Engine.NextSendChunk * maxEvents;
                int count = 0;
                if (!events.empty()) {
                    count = (int)events.size() - first;
                    if (count > maxEvents) {
                        count = maxEvents;
                    }
                }
                char buffer[1024];
                memset(buffer, 0, sizeof(buffer));
                RollbackPacketHeader* header = (RollbackPacketHeader*)buffer;
                header->Magic = ROLLBACK_MAGIC;
                header->Frame = frame;
                header->Chunk = Engine.NextSendChunk;
                header->HashFrame = Engine.LatestHashFrame;
                header->StateHash = Engine.LatestHash;
                header->SenderSlot = (unsigned short)Engine.LocalSlot;
                header->EventCount = (unsigned short)count;
                header->Flags = Engine.NextSendChunk == totalChunks - 1 ? ROLLBACK_FLAG_LAST : 0;
                int length = (int)sizeof(RollbackPacketHeader) + count * (int)sizeof(EventClass);
                for (int i = 0; i < count; i++) {
                    EventClass event = events[first + i];
                    event.Frame = frame;
                    event.ID = PlayerPtr->ID;
                    event.IsExecuted = 0;
                    memcpy(buffer + sizeof(RollbackPacketHeader) + i * sizeof(EventClass), &event, sizeof(EventClass));
                }
                if (!Ipx.Send_Private_Message(buffer, length, 1)) {
                    return;
                }
                Engine.PacketsSent++;
                Engine.NextSendChunk++;
            }
            Engine.NextSendFrame++;
            Engine.NextSendChunk = 0;
        }
    }

    void ProcessRollbackPacket(char const* buffer, int length, int senderId)
    {
        if (length < (int)sizeof(RollbackPacketHeader)) {
            return;
        }
        RollbackPacketHeader header;
        memcpy(&header, buffer, sizeof(header));
        if (header.Magic != ROLLBACK_MAGIC || header.Frame < 0 || header.SenderSlot >= MAX_PLAYERS
            || header.EventCount > (length - (int)sizeof(RollbackPacketHeader)) / (int)sizeof(EventClass)) {
            return;
        }
        Engine.PacketsReceived++;
        int slot = header.SenderSlot;
        if (header.HashFrame > 0) {
            Engine.ReceiveHashReport(slot, header.HashFrame, header.StateHash);
        }

        std::vector<EventClass> events;
        events.reserve(header.EventCount);
        for (int i = 0; i < header.EventCount; i++) {
            EventClass event;
            memcpy(&event, buffer + sizeof(RollbackPacketHeader) + i * (int)sizeof(EventClass), sizeof(EventClass));
            event.Frame = header.Frame;
            event.ID = (HousesType)(HOUSE_MULTI1 + slot);
            event.IsExecuted = 0;
            events.push_back(event);
        }

        if ((header.Flags & ROLLBACK_FLAG_LAST) == 0) {
            Turn& partial = Engine.Partial[slot][header.Frame];
            partial.Complete = false;
            partial.Events.insert(partial.Events.end(), events.begin(), events.end());
        } else {
            std::map<int, Turn>::iterator partial = Engine.Partial[slot].find(header.Frame);
            if (partial != Engine.Partial[slot].end()) {
                partial->second.Events.insert(partial->second.Events.end(), events.begin(), events.end());
                events = partial->second.Events;
                Engine.Partial[slot].erase(partial);
            }
            Engine.InsertComplete(slot, header.Frame, events);
        }
    }

    void PollNetwork(void)
    {
        Ipx.Service();
        std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();

        /*
    ** Packets held for the simulated latency, then those deferred during the handshake.
    */
        for (size_t i = 0; i < DelayedPackets.size();) {
            if (DelayedPackets[i].Release <= now) {
                if (DelayedPackets[i].Data.size() >= sizeof(RollbackPacketHeader)) {
                    ProcessRollbackPacket(
                        DelayedPackets[i].Data.data(), (int)DelayedPackets[i].Data.size(), DelayedPackets[i].Id);
                }
                DelayedPackets.erase(DelayedPackets.begin() + i);
            } else {
                i++;
            }
        }
        if (!DeferredPackets.empty()) {
            std::vector<std::pair<int, std::string>> deferred;
            deferred.insert(deferred.end(), DeferredPackets.begin(), DeferredPackets.end());
            DeferredPackets.clear();
            for (size_t i = 0; i < deferred.size(); i++) {
                if (deferred[i].second.size() >= sizeof(RollbackPacketHeader)) {
                    ProcessRollbackPacket(deferred[i].second.data(), (int)deferred[i].second.size(), deferred[i].first);
                }
            }
        }
        char buffer[1024];
        int length = 0;
        int id = 0;
        int messages = 0;
        while (Ipx.Get_Private_Message(buffer, &length, &id) && messages++ < 256) {
            if (length >= (int)sizeof(RollbackPacketHeader)) {
                RollbackPacketHeader header;
                memcpy(&header, buffer, sizeof(header));
                if (header.Magic == ROLLBACK_MAGIC) {
                    if (Engine.LiveLatencyMs > 0 || Engine.LiveLatencyJitterMs > 0) {
                        DelayedPacket delayed;
                        delayed.Id = id;
                        delayed.Data.assign(buffer, length);
                        int delay = Engine.LiveLatencyMs;
                        if (Engine.LiveLatencyJitterMs > 0) {
                            unsigned int h = 2166136261u;
                            h = (h ^ (unsigned int)Engine.LatencySequence++) * 16777619u;
                            delay += (int)(h % (unsigned int)(Engine.LiveLatencyJitterMs + 1));
                        }
                        delayed.Release = now + std::chrono::milliseconds(delay);
                        /*
                    ** Packets stay in the order they arrived, so jitter never releases a later packet
                    ** before an earlier one.
                    */
                        if (!DelayedPackets.empty() && delayed.Release < DelayedPackets.back().Release) {
                            delayed.Release = DelayedPackets.back().Release;
                        }
                        DelayedPackets.push_back(delayed);
                    } else {
                        ProcessRollbackPacket(buffer, length, id);
                    }
                }
            }
            Ipx.Service();
        }
    }

    bool Rollback_Is_Packet_Internal(void const* data, int length)
    {
        if (length < 4) {
            return false;
        }
        unsigned int magic = 0;
        memcpy(&magic, data, 4);
        return magic == ROLLBACK_MAGIC;
    }

    void Rollback_Defer_Packet_Internal(void const* data, int length, int id)
    {
        DeferredPackets.push_back(std::make_pair(id, std::string((char const*)data, length)));
    }
#endif // NETWORKING
} // namespace

#ifdef NETWORKING
bool Rollback_Is_Packet(void const* data, int length)
{
    return Rollback_Is_Packet_Internal(data, length);
}

void Rollback_Defer_Packet(void const* data, int length, int id)
{
    Rollback_Defer_Packet_Internal(data, length, id);
}
#endif

void Rollback_Reset(void)
{
    Engine.Reset();
    TestRequested = false;
#ifdef NETWORKING
    DeferredPackets.clear();
#endif
}

bool Rollback_Is_Active(void)
{
    return Engine.Running;
}

bool Rollback_Is_Live(void)
{
    return Engine.Running && !Engine.TestMode;
}

bool Rollback_Is_Resimulating(void)
{
    return Engine.Resimulating;
}

bool Rollback_Playback_Test_Is_Active(void)
{
    return Engine.Running && Engine.TestMode;
}

/*
** Live rollback games never receive the lockstep TIMING events, so Main_Loop would keep the
** initial DesiredFrameRate of 30. Pace them from Options.GameSpeed like lockstep's specified
** frame rate: speeds 0 and 1 run at 60 FPS, otherwise 60 / GameSpeed FPS, which Main_Loop turns
** into one frame per GameSpeed ticks of 1/60 second.
*/
static void UpdateLiveFrameRate(void)
{
    int rate = Options.GameSpeed > 1 ? 60 / (int)Options.GameSpeed : 60;
    if (rate < 1) {
        rate = 1;
    }
    Session.DesiredFrameRate = rate;
}

/*
** Reads every frame of a replay into the engine while its file is at the first frame. Used by the
** replay-driven test and by the live replay test.
*/
static bool
LoadTestFrames(CCFileClass& file, ReplayFrameType const* (*nextFrame)(void), void (*finishFrame)(void), bool honorLimit)
{
    Engine.TestLastFrame = -1;
    Engine.TestFrames.clear();

    for (;;) {
        ReplayFrameType const* header = nextFrame();
        if (header == NULL) {
            break;
        }
        if (header->Frame < 0 || header->EventCount < 0) {
            break;
        }
        TestFrame frame;
        frame.HasCrc = true;
        frame.Crc = header->CRC;
        frame.Events.resize(MAX_PLAYERS);
        bool ok = true;
        for (int i = 0; i < header->EventCount; i++) {
            EventClass event;
            if (file.Read(&event, (int)sizeof(EventClass)) != (int)sizeof(EventClass)) {
                ok = false;
                break;
            }
            int slot = (int)event.ID - (int)HOUSE_MULTI1;
            if (slot >= 0 && slot < MAX_PLAYERS) {
                frame.Events[slot].push_back(event);
            }
        }
        finishFrame();
        if (!ok) {
            break;
        }
        Engine.TestFrames[header->Frame] = frame;
        if (header->Frame > Engine.TestLastFrame) {
            Engine.TestLastFrame = header->Frame;
        }
        if (honorLimit) {
            char const* limitEnv = getenv("REDALERT_ROLLBACK_TEST_FRAMES");
            if (limitEnv != NULL && limitEnv[0] != '\0' && Engine.TestLastFrame >= atoi(limitEnv)) {
                break;
            }
        }
    }
    return Engine.TestLastFrame >= 0;
}

void Rollback_Start_Live(void)
{
    Engine.Start(false, PlayerPtr->ID - HOUSE_MULTI1);
    UpdateLiveFrameRate();
    char const* anim = getenv("REDALERT_ROLLBACK_TEST_ANIM");
    if (anim != NULL && anim[0] != '\0') {
        Engine.LiveAnimInterval = atoi(anim);
        if (Engine.LiveAnimInterval < 1) {
            Engine.LiveAnimInterval = 0;
        }
    }
    char const* limit = getenv("REDALERT_ROLLBACK_TEST_LIVE_FRAMES");
    if (limit != NULL && limit[0] != '\0') {
        Engine.LiveFrameLimit = atoi(limit);
    }
    char const* delayEnv = getenv("REDALERT_ROLLBACK_INPUT_DELAY");
    Engine.LocalDelay = delayEnv != NULL && delayEnv[0] != '\0' ? atoi(delayEnv) : 2;
    if (Engine.LocalDelay < 0) {
        Engine.LocalDelay = 0;
    }
    if (Engine.LocalDelay > ROLLBACK_PREDICTION_LIMIT) {
        Engine.LocalDelay = ROLLBACK_PREDICTION_LIMIT;
    }
    char const* latencyEnv = getenv("REDALERT_ROLLBACK_TEST_LATENCY_MS");
    if (latencyEnv != NULL && latencyEnv[0] != '\0') {
        Engine.LiveLatencyMs = atoi(latencyEnv);
        if (Engine.LiveLatencyMs < 0) {
            Engine.LiveLatencyMs = 0;
        }
    }
    char const* jitterMsEnv = getenv("REDALERT_ROLLBACK_TEST_LATENCY_JITTER_MS");
    if (jitterMsEnv != NULL && jitterMsEnv[0] != '\0') {
        Engine.LiveLatencyJitterMs = atoi(jitterMsEnv);
        if (Engine.LiveLatencyJitterMs < 0) {
            Engine.LiveLatencyJitterMs = 0;
        }
    }
    /*
    ** The live replay test plays the local player's recorded commands of an earlier match instead
    ** of the captured local input.
    */
    char const* liveReplay = getenv("REDALERT_ROLLBACK_TEST_LIVE_REPLAY");
    if (liveReplay != NULL && liveReplay[0] != '\0') {
        if (Open_Replay_Frames(liveReplay)
            && LoadTestFrames(Replay_Frame_File(), Next_Replay_Frame, Finish_Replay_Frame, false)) {
            Engine.LiveReplay = true;
            for (int frame = 0; frame < Engine.LocalDelay; frame++) {
                if (!TestEvents(Engine.LocalSlot, frame).empty()) {
                    DBG_ERROR(
                        "Rollback live replay: recorded frame %d has events of the local slot before input delay %d",
                        frame,
                        Engine.LocalDelay);
                }
            }
        } else {
            DBG_ERROR("Rollback live replay: could not load replay '%s'", liveReplay);
        }
    }
    /*
    ** The first frames use empty local turns, since their inputs are collected LocalDelay frames
    ** later. This is the input delay half of the latency budget.
    */
    std::vector<EventClass> empty;
    for (int frame = 0; frame < Engine.LocalDelay; frame++) {
        Engine.InsertComplete(Engine.LocalSlot, frame, empty);
    }
    DBG_WARN("Rollback live start: frame=%d slot=%d delay=%d", Frame, Engine.LocalSlot, Engine.LocalDelay);
#ifdef NETWORKING
    WriteLiveProgress("start");
#endif
}

void Rollback_Tick_Live(void)
{
    if (!Rollback_Is_Live()) {
        return;
    }
#ifdef NETWORKING
    PollNetwork();

    int frame = Frame;
    WriteLiveProgress("tick");
    if (!Engine.CanRun(frame)) {
        WriteLiveProgress("stall");
        /*
        ** Past the prediction limit: wait for a turn, still servicing the network and sending our
        ** own turns so the other players are not held up. This mirrors the lockstep wait.
        */
        CDTimerClass<SystemTimerClass> timeout;
        timeout = ROLLBACK_STALL_TIMEOUT;
        while (!Engine.CanRun(frame) && timeout > 0) {
            Keyboard->Check();
            Ipx.Service();
            SendLocalTurns();
            PollNetwork();
            Frame_Limiter(FL_NONE);
        }
        if (!Engine.CanRun(frame)) {
            DBG_ERROR("Rollback: timed out waiting for remote turns at frame %d", frame);
            Rollback_Queue_Stop_Game();
            return;
        }
    }

    int scheduledFrame = frame + Engine.LocalDelay;
    std::vector<EventClass> localEvents;
    if (Engine.LiveReplay) {
        localEvents = TestEvents(Engine.LocalSlot, scheduledFrame);
    } else {
        Rollback_Queue_Capture_Local(localEvents);
        if (Engine.LiveAnimInterval > 0 && frame > 0 && (frame % Engine.LiveAnimInterval) == 0) {
            /*
            ** A harmless local event that touches the simulation, so that two unattended test clients
            ** send non-empty turns and make each other roll back.
            */
            EventClass animation(
                ANIM_MOVE_FLASH, PlayerPtr->Class->House, Map.DesiredTacticalCoord, 1 << PlayerPtr->Class->House);
            animation.Frame = scheduledFrame;
            animation.ID = PlayerPtr->ID;
            animation.IsExecuted = 0;
            localEvents.push_back(animation);
        }
    }
    Engine.InsertComplete(Engine.LocalSlot, scheduledFrame, localEvents);
    SendLocalTurns();

    if (!Engine.CanRun(frame)) {
        /*
        ** The turn we just inserted was our own, so this can only happen if the network stalled
        ** between the wait above and here. Wait again.
        */
        CDTimerClass<SystemTimerClass> timeout;
        timeout = ROLLBACK_STALL_TIMEOUT;
        while (!Engine.CanRun(frame) && timeout > 0) {
            Keyboard->Check();
            Ipx.Service();
            SendLocalTurns();
            PollNetwork();
            Frame_Limiter(FL_NONE);
        }
        if (!Engine.CanRun(frame)) {
            DBG_ERROR("Rollback: timed out waiting for remote turns at frame %d", frame);
            Rollback_Queue_Stop_Game();
            return;
        }
    }

    Engine.TickFrame(frame);
    UpdateLiveFrameRate();
    SendLocalTurns();
    PollNetwork();
    WriteLiveProgress("done");

    if (Engine.LiveFrameLimit > 0 && frame + 1 >= Engine.LiveFrameLimit) {
        if (Engine.LiveReplay) {
            DBG_WARN("Rollback live replay: confirmed=%d rollbacks=%d max_depth=%d crc_mismatches=%d "
                     "first_mismatch_frame=%d snapshot_ms=%.1f restore_ms=%.1f step_ms=%.1f",
                     Engine.Confirmed,
                     Engine.Rollbacks,
                     Engine.MaxRollbackDepth,
                     Engine.Mismatches,
                     Engine.FirstMismatchFrame,
                     Engine.SnapshotTime / 1000.0,
                     Engine.RestoreTime / 1000.0,
                     Engine.StepTime / 1000.0);
        }
        GameActive = false;
    }
#endif
}

void Rollback_Take_Confirmed_Outcome(bool& wins, bool& loses, bool& restarts)
{
    wins = Engine.PendingWins;
    loses = Engine.PendingLoses;
    restarts = Engine.PendingRestarts;
    Engine.PendingWins = false;
    Engine.PendingLoses = false;
    Engine.PendingRestarts = false;
}

void Rollback_Finalize_Confirmed_End(void)
{
    if (Engine.Finalized) {
        return;
    }
    Engine.Finalized = true;

    PlayerPtr->Tally_Score();
#ifdef NETWORKING
    if (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) {
        int i = 0;
        while (Ipx.Num_Connections() && (i++ < 1000)) {
            Ipx.Delete_Connection(Ipx.Connection_ID(0));
        }
        Session.NumPlayers = 0;
    }
#endif
}

bool Rollback_Playback_Test_Start(void)
{
    char const* delayEnv = getenv("REDALERT_ROLLBACK_TEST_DELAY");
    if (delayEnv == NULL) {
        return false;
    }
    TestRequested = true;
    char const* logEnv = getenv("REDALERT_ROLLBACK_TEST_LOG");
    TestLogName = logEnv != NULL && logEnv[0] != '\0' ? logEnv : "rollback-test.txt";
    char const* jitterEnv = getenv("REDALERT_ROLLBACK_TEST_JITTER");
    int delay = delayEnv[0] != '\0' ? atoi(delayEnv) : 3;
    if (delay < 0) {
        delay = 0;
    }
    if (delay > ROLLBACK_PREDICTION_LIMIT) {
        delay = ROLLBACK_PREDICTION_LIMIT;
    }
    int jitter = jitterEnv != NULL ? atoi(jitterEnv) : 0;
    if (jitter < 0) {
        jitter = 0;
    }

    Engine.Reset();
    Engine.TestMode = true;
    Engine.TestDelay = delay;
    Engine.TestJitter = jitter;
    Engine.TestPrepared = false;

    /*
    ** Read every recorded frame now, while the replay file is at the first frame. The test feeds
    ** the turns to the engine in its own order and does not use the sequential playback cursor.
    */
    if (LoadTestFrames(Session.RecordFile, Next_Playback_Frame, Finish_Playback_Frame, true)) {
        Engine.Running = true;
        WriteTestProgress("loaded");
        return true;
    }
    Engine.Reset();
    return false;
}

void Rollback_Playback_Test_Frame(void)
{
    if (!TestRequested || Engine.TestLastFrame < 0) {
        return;
    }
    if (!Engine.TestPrepared) {
        PrepareTestAtFirstFrame();
    }
    WriteTestProgress("frame");
    int frame = Frame;
    if (frame > Engine.TestLastFrame) {
        FinishTest();
        return;
    }

    TestFeedArrivals(frame, false);
    Engine.InsertComplete(Engine.LocalSlot, frame, TestEvents(Engine.LocalSlot, frame));

    if (!Engine.CanRun(frame)) {
        FinishTest();
        return;
    }
    Engine.TickFrame(frame);

    if (frame == Engine.TestLastFrame) {
        /*
        ** Everything that is still in flight arrives now. Feed all of it and roll back once to the
        ** earliest frame a late non-empty turn contradicts, so the final state is the confirmed
        ** one and every confirmed frame's hash can be checked against the recording.
        */
        TestFeedArrivals(frame, true);
        if (Engine.EarliestMispredicted >= 0) {
            int target = Engine.EarliestMispredicted;
            Engine.EarliestMispredicted = -1;
            Engine.ResimulateInclusive(target, Engine.TestLastFrame);
        }
        Engine.ConfirmFrames();
        FinishTest();
    }
}
