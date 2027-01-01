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

#ifndef REMASTER_BUILD

#include "replaybar.h"
#include "replay.h"
#include "event.h"
#include "xpipe.h"
#include "xstraw.h"
#include "common/debugstring.h"
#include "common/fading.h"
#include "common/font.h"
#include "common/framelimit.h"
#include "common/paths.h"
#include "common/settings.h"
#include <chrono>
#include <vector>

void Color_Cycle(void);
void Keyboard_Process(KeyNumType& input);

/*
** The state of the game at the start of a frame.
*/
struct SnapshotType
{
    int GameFrame;
    std::vector<char> Data;
    PlaybackPositionType Position;
    QueueStateType Queue;

    /*
    ** What isn't part of a saved game.
    */
    SpecialClass Special;
    unsigned int GameSpeed;
    int NumPlayers;
    unsigned int MaxAhead;
    unsigned int FrameSendRate;
    int DesiredFrameRate;
    bool IsTimeQuake;
    TARGET TimeQuakeCenter;
    bool IsAutoSonarPulse;
};

class VectorPipe : public Pipe
{
public:
    VectorPipe(std::vector<char>& data)
        : Data(data)
    {
    }
    using Pipe::Put;
    virtual int Put(void const* source, int slen)
    {
        Data.insert(Data.end(), (char const*)source, (char const*)source + slen);
        return slen;
    }

private:
    std::vector<char>& Data;
};

enum
{
    SNAPSHOT_INTERVAL = 30 * TICKS_PER_SECOND, // Fewest frames between snapshots.
    MAX_SNAPSHOTS = 40,                        // These take about 2 MB each.
    SEEK_STEP = 15 * TICKS_PER_SECOND,         // Frames that the skip buttons go forward or back.
    SEEK_SHOW_TIME = 50,                       // Milliseconds between the frames shown while seeking.
    FAST_SHOW_TIME = 15                        // The same while playing at a high speed.
};

/*
** Playback speeds in quarters of the normal speed.
*/
static int const Speeds[] = {1, 2, 4, 8, 16, 32};
static char const* const SpeedNames[] = {"1/4x", "1/2x", "1x", "2x", "4x", "8x"};
static int const NORMAL_SPEED = 2;
static int const PLAY_SPEED_COUNT = sizeof(Speeds) / sizeof(Speeds[0]);

static std::vector<SnapshotType> Snapshots;
static int SnapshotInterval;
static int FirstFrame;
static int LastFrame;
static int SeekFrame; // The frame to go to, or -1.
static int SpeedIndex;
static int DelayRemainder; // Part of a timer tick that is left over, in units of 1/32 tick.
static bool IsPaused;
static bool IsToStep; // Play one frame while paused.
static bool IsAtEnd;
static int EndText; // What to announce at the end.
static bool IsBarShown;
static bool IsStatsShown;
static std::chrono::steady_clock::time_point LastShown;

struct RectType
{
    int X, Y, W, H;

    bool Contains(int x, int y) const
    {
        return x >= X && y >= Y && x < X + W && y < Y + H;
    }
};

/*
** The parts of the screen that were drawn over. The game only redraws what has changed, and scrolls
** the map by copying it from the visible page or the hidden page, so nothing may be left on either.
*/
struct CoveredType
{
    RectType Rect;
    std::vector<unsigned char> Pixels;
};
static std::vector<CoveredType> CoveredParts;

/*
** What the mouse button was pressed on.
*/
enum GrabType
{
    GRAB_NONE,
    GRAB_BUTTON,
    GRAB_TRACK
};
static GrabType Grab;
static int DragFrame;

bool Is_Replay_Controlled(void)
{
    return Session.Play && !Session.Attract;
}

bool Is_Replay_Seeking(void)
{
    return Is_Replay_Controlled() && SeekFrame != -1;
}

/***********************************************************************************************
 * Snapshots                                                                                   *
 *=============================================================================================*/

static void Take_Snapshot(void)
{
    Snapshots.emplace_back();
    SnapshotType& snapshot = Snapshots.back();
    snapshot.GameFrame = Frame;
    Get_Playback_Position(snapshot.Position);
    Get_Queue_State(snapshot.Queue);
    snapshot.Special = Special;
    snapshot.GameSpeed = Options.GameSpeed;
    snapshot.NumPlayers = Session.NumPlayers;
    snapshot.MaxAhead = Session.MaxAhead;
    snapshot.FrameSendRate = Session.FrameSendRate;
    snapshot.DesiredFrameRate = Session.DesiredFrameRate;
    snapshot.IsTimeQuake = TimeQuake;
    snapshot.TimeQuakeCenter = TimeQuakeCenter;
    snapshot.IsAutoSonarPulse = bAutoSonarPulse;

    if (Snapshots.size() > 1) {
        snapshot.Data.reserve(Snapshots[Snapshots.size() - 2].Data.size() * 5 / 4);
    }
    VectorPipe pipe(snapshot.Data);
    Save_Snapshot(pipe);
}

static void Restore_Snapshot(SnapshotType const& snapshot)
{
    /*
    ** Keep what the user is looking at.
    */
    COORDINATE position = Map.DesiredTacticalCoord;
    bool is_sidebar_active = Map.IsSidebarActive;

    BufferStraw straw(snapshot.Data.data(), (int)snapshot.Data.size());
    Load_Snapshot(straw);

    Set_Playback_Position(snapshot.Position);
    Set_Queue_State(snapshot.Queue);
    Special = snapshot.Special;
    Options.GameSpeed = snapshot.GameSpeed;
    Session.NumPlayers = snapshot.NumPlayers;
    Session.MaxAhead = snapshot.MaxAhead;
    Session.FrameSendRate = snapshot.FrameSendRate;
    Session.DesiredFrameRate = snapshot.DesiredFrameRate;
    TimeQuake = snapshot.IsTimeQuake;
    PendingTimeQuake = false;
    TimeQuakeCenter = snapshot.TimeQuakeCenter;
    bAutoSonarPulse = snapshot.IsAutoSonarPulse;

    PlayerWins = false;
    PlayerLoses = false;
    PlayerRestarts = false;

    Map.Activate(is_sidebar_active ? 1 : 0);
    Map.Set_Tactical_Position(position);
    Session.Messages.Reset();
}

/***********************************************************************************************
 * Playback control                                                                            *
 *=============================================================================================*/
static void Redraw_Controls(void)
{
    Map.Flag_To_Redraw(false);
}

static void Export_World_State(void);

static void Seek_To(int frame)
{
    frame = Bound(frame, FirstFrame, LastFrame);
    if (frame != Frame) {
        SeekFrame = frame;
    }
}

static void Toggle_Pause(void)
{
    if (IsAtEnd || (IsPaused && SeekFrame == -1 && Frame >= LastFrame)) {
        SeekFrame = FirstFrame;
        IsPaused = false;
    } else {
        IsPaused = !IsPaused;
    }
    Redraw_Controls();
}

static void Change_Speed(int change)
{
    SpeedIndex = Bound(SpeedIndex + change, 0, PLAY_SPEED_COUNT - 1);
    DelayRemainder = 0;
    Redraw_Controls();
}

static void Skip_Forward(void)
{
    if (IsPaused && !IsAtEnd && SeekFrame == -1) {
        IsToStep = true;
    } else {
        Seek_To((SeekFrame != -1 ? SeekFrame : Frame) + SEEK_STEP);
    }
}

static void Skip_Back(void)
{
    Seek_To((SeekFrame != -1 ? SeekFrame : Frame) - SEEK_STEP);
}

void Start_Replay_Bar(void)
{
    if (!Is_Replay_Controlled()) {
        return;
    }

    Snapshots.clear();
    Snapshots.reserve(MAX_SNAPSHOTS + 2);
    FirstFrame = Frame;
    LastFrame = Find_Last_Playback_Frame();
    if (LastFrame < FirstFrame) {
        LastFrame = FirstFrame;
    }
    SnapshotInterval = (LastFrame - FirstFrame) / MAX_SNAPSHOTS + 1;
    if (SnapshotInterval < SNAPSHOT_INTERVAL) {
        SnapshotInterval = SNAPSHOT_INTERVAL;
    }

    SeekFrame = -1;
    SpeedIndex = NORMAL_SPEED;
    DelayRemainder = 0;
    IsPaused = false;
    IsToStep = false;
    IsAtEnd = false;
    EndText = TXT_NONE;
    IsBarShown = true;
    IsStatsShown = Session.Type != GAME_NORMAL;
    Grab = GRAB_NONE;
    CoveredParts.clear();
}

void Stop_Replay_Bar(void)
{
    CoveredParts.clear();
    Snapshots.clear();
    SeekFrame = -1;
}

void End_Replay(void)
{
    if (PlayerWins) {
        EndText = TXT_SCENARIO_WON;
    } else if (PlayerLoses) {
        EndText = TXT_SCENARIO_LOST;
    } else {
        EndText = TXT_NONE;
    }
    PlayerWins = false;
    PlayerLoses = false;
    PlayerRestarts = false;

    LastFrame = Frame > LastFrame ? LastFrame : Frame;
    IsAtEnd = true;
    SeekFrame = -1;
    Map.Flag_To_Redraw(true);
}

bool Hold_Replay_Frame(void)
{
    if (!Is_Replay_Controlled()) {
        return false;
    }

    if (SeekFrame != -1 && SeekFrame < Frame) {
        for (int index = (int)Snapshots.size() - 1; index >= 0; index--) {
            if (Snapshots[index].GameFrame <= SeekFrame) {
                Restore_Snapshot(Snapshots[index]);
                IsAtEnd = false;
                break;
            }
        }
    }
    if (SeekFrame != -1 && (IsAtEnd || Frame >= SeekFrame)) {
        SeekFrame = -1;
        Map.Flag_To_Redraw(true);
    }
    if (Frame > LastFrame && !IsAtEnd) {
        End_Replay();
    }

    Redraw_Controls();

    if (IsAtEnd || (IsPaused && !IsToStep && SeekFrame == -1)) {
        /*
        ** The frame that this belongs to is still to be played.
        */
        if (TimeQuake) {
            PendingTimeQuake = true;
        }

        Color_Cycle();
        Call_Back();
        if (SpecialDialog == SDLG_NONE) {
            WWMouse->Erase_Mouse(&HidPage, true);
            KeyNumType input = KN_NONE;
            int x, y;
            Map.Input(input, x, y);
            if (input) {
                Keyboard_Process(input);
            }
            Map.Render();
        }
        Frame_Limiter();
        return true;
    }
    IsToStep = false;

    if (Snapshots.empty() || Frame >= Snapshots.back().GameFrame + SnapshotInterval) {
        Take_Snapshot();
    }
    return false;
}

bool Adjust_Replay_Delay(void)
{
    if (!Is_Replay_Controlled()) {
        return false;
    }

    int show_time = FAST_SHOW_TIME;
    if (SeekFrame != -1) {
        FrameTimer = 0;
        show_time = SEEK_SHOW_TIME;
    } else if (SpeedIndex != NORMAL_SPEED) {
        /*
        ** At the highest game speed there is no delay that could be made longer.
        */
        int delay = FrameTimer;
        if (delay == 0 && SpeedIndex < NORMAL_SPEED) {
            delay = 1;
        }
        delay = delay * Speeds[NORMAL_SPEED] * 32 / Speeds[SpeedIndex] + DelayRemainder;
        DelayRemainder = delay % 32;
        FrameTimer = delay / 32;
    }

    if (SeekFrame == -1 && (SpeedIndex <= NORMAL_SPEED || FrameTimer != 0)) {
        return false;
    }
    std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    if (now - LastShown < std::chrono::milliseconds(show_time)) {
        return true;
    }
    LastShown = now;
    return false;
}

/***********************************************************************************************
 * Layout                                                                                      *
 *=============================================================================================*/
enum BarButtonType
{
    BAR_START,
    BAR_BACK,
    BAR_PLAY,
    BAR_FORWARD,
    BAR_SLOWER,
    BAR_FASTER,
    BAR_STATS,
    BAR_BUTTON_COUNT
};

struct BarLayoutType
{
    RectType Bar;
    RectType Buttons[BAR_BUTTON_COUNT];
    RectType Speed;
    RectType Track;
};

enum
{
    TEXT_STYLE = (int)TPF_6PT_GRAD | (int)TPF_USE_GRAD_PAL | (int)TPF_NOSHADOW,
    BAR_HEIGHT = 25,
    BAR_MAX_WIDTH = 320,
    BUTTON_HEIGHT = 11,
    CARD_WIDTH = 88,
    CARD_ROW_HEIGHT = 7
};

static int View_Width(void)
{
    return LAYOUT_WIDTH - (Map.IsSidebarActive ? SidebarClass::SIDE_WIDTH * RESFACTOR : 0);
}

static BarLayoutType Bar_Layout(void)
{
    static int const widths[BAR_BUTTON_COUNT] = {14, 14, 18, 14, 11, 11, 28};
    BarLayoutType layout;

    RectType& bar = layout.Bar;
    bar.W = min(View_Width() - 8 * RESFACTOR, BAR_MAX_WIDTH * RESFACTOR);
    bar.H = BAR_HEIGHT * RESFACTOR;
    bar.X = (View_Width() - bar.W) / 2;
    bar.Y = LAYOUT_HEIGHT - bar.H - 4 * RESFACTOR;

    int x = bar.X + 4 * RESFACTOR;
    for (int button = 0; button < BAR_BUTTON_COUNT; button++) {
        RectType& rect = layout.Buttons[button];
        rect.Y = bar.Y + 3 * RESFACTOR;
        rect.W = widths[button] * RESFACTOR;
        rect.H = BUTTON_HEIGHT * RESFACTOR;

        if (button == BAR_SLOWER) {
            x += 4 * RESFACTOR;
        } else if (button == BAR_FASTER) {
            layout.Speed = rect;
            layout.Speed.X = x;
            layout.Speed.W = 24 * RESFACTOR;
            x += layout.Speed.W + RESFACTOR;
        } else if (button == BAR_STATS) {
            x = bar.X + bar.W - 4 * RESFACTOR - rect.W;
        }
        rect.X = x;
        x += rect.W + RESFACTOR;
    }

    layout.Track.X = bar.X + 6 * RESFACTOR;
    layout.Track.Y = bar.Y + 18 * RESFACTOR;
    layout.Track.W = bar.W - 12 * RESFACTOR;
    layout.Track.H = 3 * RESFACTOR;
    return layout;
}

static int Track_Frame(BarLayoutType const& layout, int x)
{
    int offset = Bound(x - layout.Track.X, 0, layout.Track.W - 1);
    return FirstFrame + (int)((long long)(LastFrame - FirstFrame) * offset / (layout.Track.W - 1));
}

static int Track_Offset(BarLayoutType const& layout, int frame)
{
    if (LastFrame == FirstFrame) {
        return 0;
    }
    frame = Bound(frame, FirstFrame, LastFrame);
    return (int)((long long)(layout.Track.W - 1) * (frame - FirstFrame) / (LastFrame - FirstFrame));
}

/***********************************************************************************************
 * Input                                                                                       *
 *=============================================================================================*/
static void Press_Button(int button)
{
    switch (button) {
    case BAR_START:
        Seek_To(FirstFrame);
        break;

    case BAR_BACK:
        Skip_Back();
        break;

    case BAR_PLAY:
        Toggle_Pause();
        break;

    case BAR_FORWARD:
        Skip_Forward();
        break;

    case BAR_SLOWER:
        Change_Speed(-1);
        break;

    case BAR_FASTER:
        Change_Speed(1);
        break;

    case BAR_STATS:
        IsStatsShown = !IsStatsShown;
        Redraw_Controls();
        break;
    }
}

bool Replay_Bar_Mouse(int x, int y)
{
    if (!Is_Replay_Controlled()) {
        return false;
    }

    BarLayoutType layout = Bar_Layout();
    KeyNumType key = Keyboard->Check();

    /*
    ** Everything belongs to the bar until the button that was pressed on it is released.
    */
    if (Grab != GRAB_NONE) {
        Keyboard->Peek_Mouse_Position(x, y);
        if (key != KN_NONE) {
            Keyboard->Get();
        }
        if (Grab == GRAB_TRACK) {
            DragFrame = Track_Frame(layout, x);
            Redraw_Controls();
        }
        if (key == (KN_LMOUSE | KN_RLSE_BIT) || (key == KN_NONE && !Keyboard->Down(KN_LMOUSE))) {
            if (Grab == GRAB_TRACK) {
                Seek_To(DragFrame);
            }
            Grab = GRAB_NONE;
        }
        return true;
    }

    if (!IsBarShown) {
        return false;
    }

    if (key == KN_LMOUSE || key == KN_RMOUSE) {
        Keyboard->Peek_Mouse_Position(x, y);
        if (!layout.Bar.Contains(x, y)) {
            return false;
        }
        Keyboard->Get();
        if (key == KN_RMOUSE) {
            return true;
        }

        Grab = GRAB_BUTTON;
        if (y >= layout.Track.Y - 2 * RESFACTOR) {
            Grab = GRAB_TRACK;
            DragFrame = Track_Frame(layout, x);
            Redraw_Controls();
        } else {
            for (int button = 0; button < BAR_BUTTON_COUNT; button++) {
                if (layout.Buttons[button].Contains(x, y)) {
                    Press_Button(button);
                }
            }
        }
        return true;
    }

    /*
    ** Don't let the map react to a mouse that is over the bar, unless the button was pressed there.
    */
    if (key == KN_NONE && layout.Bar.Contains(x, y) && !Keyboard->Down(KN_LMOUSE)) {
        Map.Set_Default_Mouse(MOUSE_NORMAL);
        return true;
    }
    return false;
}

bool Replay_Bar_Key(KeyNumType input)
{
    if (!Is_Replay_Controlled()) {
        return false;
    }

    switch ((int)input & ~WWKEY_VK_BIT) {
    case KN_SPACE:
        Toggle_Pause();
        break;

    case KN_MINUS:
    case KN_LBRACKET:
        Change_Speed(-1);
        break;

    case KN_EQUAL:
    case KN_RBRACKET:
        Change_Speed(1);
        break;

    case KN_COMMA:
        Skip_Back();
        break;

    case KN_PERIOD:
        Skip_Forward();
        break;

    case KN_HOME:
        Seek_To(FirstFrame);
        break;

    case KN_END:
        Seek_To(LastFrame);
        break;

    case KN_H:
        IsBarShown = !IsBarShown;
        Redraw_Controls();
        break;

    case KN_T:
        IsStatsShown = !IsStatsShown;
        Redraw_Controls();
        break;

    case KN_F5:
        Export_World_State();
        break;

    default:
        return false;
    }
    return true;
}

/***********************************************************************************************
 * Drawing                                                                                     *
 *=============================================================================================*/

static void Draw_Panel(RectType const& rect, int border)
{
    static unsigned char table[256];
    static PaletteClass palette;
    static bool is_built = false;

    if (!is_built || memcmp(&palette, &GamePalette, sizeof(palette)) != 0) {
        palette = GamePalette;
        Build_Fading_Table(GamePalette.Get_Data(), table, BLACK, 215);
        is_built = true;
    }

    CoveredParts.emplace_back();
    CoveredType& covered = CoveredParts.back();
    covered.Rect = rect;
    covered.Pixels.resize(rect.W * rect.H);
    HidPage.To_Buffer(rect.X, rect.Y, rect.W, rect.H, &covered.Pixels[0], (int)covered.Pixels.size());

    HidPage.Remap(rect.X, rect.Y, rect.W, rect.H, table);
    HidPage.Draw_Rect(rect.X, rect.Y, rect.X + rect.W - 1, rect.Y + rect.H - 1, border);
}

static void Fill(int x, int y, int w, int h, int color)
{
    if (w > 0 && h > 0) {
        HidPage.Fill_Rect(x, y, x + w - 1, y + h - 1, color);
    }
}

/*
** Draws a triangle that is twice as high as wide and points to the left or right.
*/
static void Draw_Arrow(int x, int y, int w, bool is_right, int color)
{
    for (int column = 0; column < w; column++) {
        int inset = is_right ? column : w - 1 - column;
        Fill(x + column, y + inset, 1, (w - inset) * 2 - 1, color);
    }
}

static void Draw_Bar_Button(BarLayoutType const& layout, int button)
{
    RectType const& rect = layout.Buttons[button];
    bool is_over = Grab != GRAB_TRACK && rect.Contains(Get_Mouse_X(), Get_Mouse_Y());
    int color = is_over ? WHITE : LTGREY;
    int const r = RESFACTOR;
    int x = rect.X + rect.W / 2;
    int y = rect.Y + rect.H / 2;

    HidPage.Draw_Rect(rect.X, rect.Y, rect.X + rect.W - 1, rect.Y + rect.H - 1, is_over ? WHITE : GREY);

    switch (button) {
    case BAR_START:
        Fill(x - 4 * r, y - 3 * r, r, 6 * r, color);
        Draw_Arrow(x - 2 * r, y - 3 * r, 3 * r, false, color);
        break;

    case BAR_BACK:
        Draw_Arrow(x - 4 * r, y - 3 * r, 3 * r, false, color);
        Draw_Arrow(x, y - 3 * r, 3 * r, false, color);
        break;

    case BAR_PLAY:
        if (IsPaused || IsAtEnd) {
            Draw_Arrow(x - r, y - 3 * r, 3 * r, true, color);
        } else {
            Fill(x - 3 * r, y - 3 * r, 2 * r, 6 * r, color);
            Fill(x + r, y - 3 * r, 2 * r, 6 * r, color);
        }
        break;

    case BAR_FORWARD:
        Draw_Arrow(x - 3 * r, y - 3 * r, 3 * r, true, color);
        Draw_Arrow(x + r, y - 3 * r, 3 * r, true, color);
        break;

    case BAR_FASTER:
        Fill(x - r / 2, y - 2 * r - r / 2, r, 5 * r, color);
        /* fall through */
    case BAR_SLOWER:
        Fill(x - 2 * r - r / 2, y - r / 2, 5 * r, r, color);
        break;

    case BAR_STATS:
        Fancy_Text_Print("STATS",
                         x,
                         rect.Y + 2 * r,
                         &ColorRemaps[IsStatsShown ? PCOLOR_GREEN : PCOLOR_GREY],
                         TBLACK,
                         (TextPrintType)(TEXT_STYLE | TPF_CENTER));
        break;
    }
}

static void Format_Time(char* buffer, int frames)
{
    int seconds = frames / TICKS_PER_SECOND;
    if (seconds >= 3600) {
        sprintf(buffer, "%d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60);
    } else {
        sprintf(buffer, "%d:%02d", seconds / 60, seconds % 60);
    }
}

static void Draw_Bar(void)
{
    BarLayoutType layout = Bar_Layout();
    int const r = RESFACTOR;

    Draw_Panel(layout.Bar, GREY);
    for (int button = 0; button < BAR_BUTTON_COUNT; button++) {
        Draw_Bar_Button(layout, button);
    }

    Fancy_Text_Print(SpeedNames[SpeedIndex],
                     layout.Speed.X + layout.Speed.W / 2,
                     layout.Speed.Y + 2 * r,
                     &ColorRemaps[PCOLOR_GOLD],
                     TBLACK,
                     (TextPrintType)(TEXT_STYLE | TPF_CENTER));

    int frame = Frame;
    if (Grab == GRAB_TRACK) {
        frame = DragFrame;
    } else if (SeekFrame != -1) {
        frame = SeekFrame;
    }

    char current[32];
    char total[32];
    Format_Time(current, Bound(frame, FirstFrame, LastFrame) - FirstFrame);
    Format_Time(total, LastFrame - FirstFrame);
    int left = layout.Buttons[BAR_FASTER].X + layout.Buttons[BAR_FASTER].W;
    Fancy_Text_Print("%s/%s",
                     (left + layout.Buttons[BAR_STATS].X) / 2,
                     layout.Speed.Y + 2 * r,
                     &ColorRemaps[PCOLOR_GREY],
                     TBLACK,
                     (TextPrintType)(TEXT_STYLE | TPF_CENTER),
                     current,
                     total);

    /*
    ** The played part of the track is lit. The thumb is where the user wants to go.
    */
    RectType const& track = layout.Track;
    Fill(track.X, track.Y, track.W, track.H, GREY);
    Fill(track.X, track.Y, Track_Offset(layout, Frame), track.H, GREEN);
    int thumb = track.X + Track_Offset(layout, frame);
    Fill(thumb - r, track.Y - 2 * r, 2 * r + 1, track.H + 4 * r, WHITE);
}

static int Kills(HouseClass const* house)
{
    int total = 0;
    for (int index = 0; index < HOUSE_COUNT; index++) {
        total += house->UnitsKilled[index];
    }
    return total;
}

/*
** True if a recorded REMOVE_PLAYER event named this house on or before the current frame. This only
** reads the departure index of the replay; it does not change the house or anything else.
*/
static bool Is_Departed_By_Replay(HouseClass const* house)
{
    if (!Settings.Options.ReplayDepartures) {
        return false;
    }
    int frame = Get_Playback_Departure_Frame((int)house->Class->House);
    return frame >= 0 && Frame >= frame;
}

/*
** Writes the state of the game at the current frame to a text file in the user's folder.
*/
static void Export_World_State(void)
{
    enum
    {
        MAX_EXPORTED_HOUSES = MAX_PLAYERS,
        MAX_EXPORT_SIZE = 64 * 1024
    };

    std::string const name = "world-" + Time_Stamp() + ".txt";
    std::string const path = Paths.Concatenate_Paths(Paths.User_Path(), name.c_str());
    char buffer[512];
    int size = 0;
    std::string text;

    size = snprintf(buffer, sizeof(buffer), "Red Alert replay world state\r\nFrame: %d\r\n", Frame);
    if (size > 0) {
        if (size >= (int)sizeof(buffer)) {
            size = (int)sizeof(buffer) - 1;
        }
        text.append(buffer, size);
    }

    int exported = 0;
    for (int index = 0; index < Houses.Count() && exported < MAX_EXPORTED_HOUSES; index++) {
        HouseClass const* house = Houses.Ptr(index);
        if (house == NULL || !house->IsActive || house->Class->House == HOUSE_NEUTRAL) {
            continue;
        }
        exported++;
        int const units = house->CurUnits + house->CurInfantry + house->CurVessels + house->CurAircraft;
        size = snprintf(buffer,
                        sizeof(buffer),
                        "\r\nHouse %d: %s%s\r\n  money: %d\r\n  units: %d\r\n  buildings: %d\r\n  kills: %d\r\n",
                        (int)house->Class->House,
                        house->IniName,
                        (house->IsDeparted || Is_Departed_By_Replay(house))
                            ? " (departed)"
                            : (house->IsDefeated ? " (defeated)" : (house->IsHuman ? "" : " (computer)")),
                        house->Available_Money(),
                        units,
                        house->CurBuildings,
                        Kills(house));
        if (size > 0) {
            if (size >= (int)sizeof(buffer)) {
                size = (int)sizeof(buffer) - 1;
            }
            if (text.size() + (size_t)size > MAX_EXPORT_SIZE) {
                break;
            }
            text.append(buffer, size);
        }
    }

    FILE* file = fopen(path.c_str(), "wb");
    bool ok = file != NULL && fwrite(text.data(), 1, text.size(), file) == text.size();
    if (file != NULL && fclose(file) != 0) {
        ok = false;
    }

    char message[160];
    snprintf(message, sizeof(message), ok ? "Saved world state to %s" : "Could not save world state", name.c_str());
    Session.Messages.Add_Message(
        NULL, 0, message, ok ? PCOLOR_GOLD : PCOLOR_RED, TPF_TEXT, Rule.MessageDelay * TICKS_PER_MINUTE);
    Map.Flag_To_Redraw(false);
}

static void Draw_Stats(void)
{
    enum
    {
        MAX_CARDS = MAX_PLAYERS
    };
    HouseClass const* houses[MAX_CARDS];
    int count = 0;

    for (int index = 0; index < Houses.Count() && count < MAX_CARDS; index++) {
        HouseClass const* house = Houses.Ptr(index);
        if (house == NULL || !house->IsActive) {
            continue;
        }

        /*
        ** Missions define many houses that take no part.
        */
        bool is_player = house->Class->House >= HOUSE_MULTI1;
        if (Session.Type == GAME_NORMAL) {
            is_player = house->IsHuman
                        || (house->Class->House != HOUSE_NEUTRAL
                            && house->CurUnits + house->CurInfantry + house->CurVessels + house->CurAircraft
                                       + house->CurBuildings
                                   > 0);
        }
        if (is_player) {
            houses[count++] = house;
        }
    }
    if (count == 0) {
        return;
    }

    int const r = RESFACTOR;
    int const top = 10 * r;
    int const available = LAYOUT_HEIGHT - top - (BAR_HEIGHT + 8) * r;
    int rows = 4;
    if (count * (rows * CARD_ROW_HEIGHT + 6) * r > available) {
        rows = 2;
    }

    RectType card;
    card.H = (rows * CARD_ROW_HEIGHT + 4) * r;

    /*
    ** Cards that don't fit below each other go in more columns. Those are narrower if there is no room for them.
    */
    int const per_column = max((available + 2 * r) / (card.H + 2 * r), 1);
    int const columns = (count + per_column - 1) / per_column;
    card.W = min(CARD_WIDTH * r, (View_Width() - 2 * r) / columns - 2 * r);
    card.X = View_Width() - card.W - 2 * r;
    card.Y = top;

    for (int index = 0; index < count; index++) {
        HouseClass const* house = houses[index];
        bool const is_departed = Is_Departed_By_Replay(house);
        RemapControlType* color = &ColorRemaps[(house->IsDefeated || is_departed) ? PCOLOR_GREY : house->RemapColor];
        int units = house->CurUnits + house->CurInfantry + house->CurVessels + house->CurAircraft;
        int left = card.X + 3 * r;
        int right = card.X + card.W - 3 * r;
        int y = card.Y + 2 * r;
        TextPrintType const style = (TextPrintType)TEXT_STYLE;

        Draw_Panel(card, color->Color);

        static char const departs_text[] = " (left)";
        char const* const base_name =
            Session.Type == GAME_NORMAL ? Text_String(house->Class->Full_Name()) : house->IniName;
        std::string name = base_name != NULL ? base_name : "";
        if (is_departed) {
            name += departs_text;
        }
        char money[16];
        sprintf(money, "$%d", house->Available_Money());

        /*
        ** Shorten a name that would run into the money, keeping the departure mark.
        */
        Fancy_Text_Print(TXT_NONE, 0, 0, color, TBLACK, style);
        size_t const suffix = is_departed && name.size() > sizeof(departs_text) - 1 ? sizeof(departs_text) - 1 : 0;
        while (!name.empty()
               && (int)(String_Pixel_Width(name.c_str()) + String_Pixel_Width(money)) > right - left - 2 * r) {
            if (name.size() <= suffix) {
                name.erase(0, 1);
            } else if (name.size() - suffix <= 1) {
                break;
            } else {
                name.erase(name.size() - suffix - 1, 1);
            }
        }

        Fancy_Text_Print("%s", left, y, color, TBLACK, style, name.c_str());
        Fancy_Text_Print("%s", right, y, color, TBLACK, (TextPrintType)(style | TPF_RIGHT), money);
        y += CARD_ROW_HEIGHT * r;
        if (rows == 2) {
            Fancy_Text_Print(
                "K%d U%d B%d", left, y, color, TBLACK, style, Kills(house), units, (int)house->CurBuildings);
        } else {
            Fancy_Text_Print("%d Kills", left, y, color, TBLACK, style, Kills(house));
            y += CARD_ROW_HEIGHT * r;
            Fancy_Text_Print("%d Units", left, y, color, TBLACK, style, units);
            y += CARD_ROW_HEIGHT * r;
            Fancy_Text_Print("%d Buildings", left, y, color, TBLACK, style, (int)house->CurBuildings);
        }
        card.Y += card.H + 2 * r;
        if ((index + 1) % per_column == 0) {
            card.X -= card.W + 2 * r;
            card.Y = top;
        }
    }
}

void Draw_Replay_Bar(void)
{
    if (!Is_Replay_Controlled()) {
        return;
    }

    if (IsStatsShown) {
        Draw_Stats();
    }
    if (IsBarShown) {
        Draw_Bar();
    }
    if (IsAtEnd && EndText != TXT_NONE) {
        RectType rect;
        rect.W = 200 * RESFACTOR;
        rect.H = 20 * RESFACTOR;
        rect.X = (View_Width() - rect.W) / 2;
        rect.Y = LAYOUT_HEIGHT - 60 * RESFACTOR;
        Draw_Panel(rect, GREY);
        Fancy_Text_Print(EndText,
                         rect.X + rect.W / 2,
                         rect.Y + 5 * RESFACTOR,
                         &ColorRemaps[PCOLOR_RED],
                         TBLACK,
                         TPF_CENTER | TPF_VCR | TPF_USE_GRAD_PAL | TPF_DROPSHADOW);
    }
}

void Undraw_Replay_Bar(void)
{
    /*
    ** In reverse order, since they may overlap.
    */
    while (!CoveredParts.empty()) {
        CoveredType& covered = CoveredParts.back();
        HidPage.Blit(covered.Pixels.data(), covered.Rect.X, covered.Rect.Y, covered.Rect.W, covered.Rect.H);
        SeenBuff.Blit(covered.Pixels.data(), covered.Rect.X, covered.Rect.Y, covered.Rect.W, covered.Rect.H);
        CoveredParts.pop_back();
    }
}

#endif
