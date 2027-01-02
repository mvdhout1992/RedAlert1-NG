//
// Copyright 2020 Electronic Arts Inc.
//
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

/* $Header: /CounterStrike/SCROLL.CPP 1     3/03/97 10:25a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : SCROLL.CPP                                                   *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : 01/08/95                                                     *
 *                                                                                             *
 *                  Last Update : August 25, 1995 [JLB]                                        *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   ScrollClass::AI -- Handles scroll AI processing.                                          *
 *   ScrollClass::ScrollClass -- Constructor for the scroll class object.                      *
 *   ScrollClass::Set_Autoscroll -- Turns autoscrolling on or off.                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include <chrono>
#include "function.h"

#define SCROLL_DELAY 1

CDTimerClass<SystemTimerClass> ScrollClass::Counter;

/***********************************************************************************************
 * ScrollClass::ScrollClass -- Constructor for the scroll class object.                        *
 *                                                                                             *
 *    This is the constructor for the scroll class object.                                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/10/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
ScrollClass::ScrollClass(void)
    : IsAutoScroll(true)
{
    Counter = SCROLL_DELAY;
    Inertia = 0;
    IsScrollCoastTracking = false;
    IsCoastScrollAllowed = false;
    IsDragOperation = false;
    RightPressX = 0;
    RightPressY = 0;
}

/***********************************************************************************************
 * ScrollClass::Init_Clear -- Resets the scroll state for a new scenario.                      *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/31/2026 : Added for right-button scroll coasting.                                      *
 *=============================================================================================*/
void ScrollClass::Init_Clear(void)
{
    HelpClass::Init_Clear();
    IsScrollCoastTracking = false;
    IsCoastScrollAllowed = false;
    IsDragOperation = false;
    RightPressX = 0;
    RightPressY = 0;
}

/***********************************************************************************************
 * ScrollClass::Start_Scroll_Coast -- Remembers where the right mouse button went down.        *
 *                                                                                             *
 *    Called for a right button press on the tactical map. The press is held as a possible    *
 *    drag until ScrollClass::AI sees the button come back up. If it was dragged, the map has *
 *    scrolled and the click does nothing. Otherwise it is handled as the usual right click.   *
 *                                                                                             *
 * INPUT:   x,y   -- Screen pixel position of the press.                                       *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/31/2026 : Ported from Yuri's Revenge's ScrollClass::Mouse_Right_Press.                 *
 *=============================================================================================*/
void ScrollClass::Start_Scroll_Coast(int x, int y)
{
    RightPressX = x;
    RightPressY = y;
    IsScrollCoastTracking = true;
    IsDragOperation = false;
    IsCoastScrollAllowed = false;
}

/* Steps from the scroll tables are paced off the clock, as in OpenTS, rather than off the
** number of input polls, so that scrolling does not grow faster on fast computers.
*/
#define SCROLL_STEPS_PER_SECOND TIMER_SECOND
#define MAX_SCROLL_STEPS_PER_POLL 1.0

static unsigned int LastScrollPollTick = 0;
static bool HasScrollPollTick = false;
static double ScrollStepsFraction = 0.0;
static double CoastRemainderX = 0.0;
static double CoastRemainderY = 0.0;

/***********************************************************************************************
 * ScrollClass::AI -- Handles scroll AI processing.                                            *
 *                                                                                             *
 *    This routine is called every game frame for purposes of input processing.                *
 *                                                                                             *
 * INPUT:   input    -- Reference to the keyboard/mouse event that just occurred.              *
 *                                                                                             *
 *          x,y      -- The mouse coordinates.                                                 *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/10/1995 JLB : Created.                                                                 *
 *   08/10/1995 JLB : Revamped for free smooth scrolling.                                      *
 *   08/25/1995 JLB : Handles new scrolling option.                                            *
 *=============================================================================================*/
#define EVA_WIDTH 80
/*
**	Legacy ScrollFix / LowCpuUsageScroll (local options, default off). Limit how often the
**	edge scroll runs: at most once every 5 ms, or every 50 ms with LowCpuUsageScroll.
**	The first call always scrolls.
*/
static bool Scroll_Fix_Allow(void)
{
    if (!Options.ScrollFix) {
        return true;
    }
    static bool started = false;
    static auto last = std::chrono::steady_clock::now();
    auto now = std::chrono::steady_clock::now();
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now - last).count();
    long min_ms = Options.LowCpuUsageScroll ? 50 : 5;
    if (started && ms < min_ms) {
        return false;
    }
    started = true;
    last = now;
    return true;
}

void ScrollClass::AI(KeyNumType& input, int x, int y)
{
#ifndef REMASTER_BUILD
    bool player_scrolled = false;
    static DirType direction;
    int rate;

    /*
    **	How many of the sixty scroll steps per second have passed since the last input poll.
    **	Coasting in method 0 keeps moving while the button is held, so it is paced off the
    **	clock below. A poll that covers more time, such as a slow frame while zooming, still
    **	moves at most one step so the map does not jump.
    */
    ScrollStepsFraction = 0.0;
    int const coast_method = Options.Get_Scroll_Method();
    if (coast_method >= 0 && coast_method <= 2) {
        unsigned int now = TickCount;
        if (HasScrollPollTick) {
            ScrollStepsFraction = (double)(now - LastScrollPollTick);
            if (ScrollStepsFraction > MAX_SCROLL_STEPS_PER_POLL) {
                ScrollStepsFraction = MAX_SCROLL_STEPS_PER_POLL;
            }
        }
        LastScrollPollTick = now;
        HasScrollPollTick = true;
    }

    /*
    **	Right mouse button scrolling from Yuri's Revenge. While the button is held down,
    **	Scroll_Coast moves the map away from the press point. Once the button is released,
    **	a drag only puts the cursor back; a plain click cancels as a right click always did.
    */
    bool coasting = false;
    if (IsScrollCoastTracking) {
        if (Keyboard->Down(KN_RMOUSE)) {
            Scroll_Coast(x, y);
            coasting = IsDragOperation;
        } else {
            bool was_drag = IsDragOperation;
            coasting = was_drag;
            IsScrollCoastTracking = false;
            IsDragOperation = false;
            IsCoastScrollAllowed = false;
            if (was_drag) {
                Set_Default_Mouse(MOUSE_NORMAL, Map.IsSmall);
            } else {
                Mouse_Right_Press();
            }
        }
    }

    /*
	**	If rubber band mode is in progress, then don't allow scrolling of the tactical map.
	*/
    if (!IsRubberBand && !coasting /*&& !IsTentative*/) {

        /*
		**	Special check to not scroll within the special no-scroll regions.
		*/
        bool noscroll = false;

#if defined(SDL2_BUILD) || defined(SDL3_BUILD)
        if (Keyboard->Is_Analog_Scroll_Active()) {
            unsigned char scrollDirection = Keyboard->Get_Scroll_Direction();
            int scrollDistance = max(Screen_To_View((7 - Options.ScrollRate) * 20), 1);
            Scroll_Map((DirType)scrollDirection, scrollDistance, true);
        }
#endif

        if (!noscroll) {
            bool at_screen_edge = (y == 0 || x == 0 || x >= SeenBuff.Get_Width() - 1 || y >= SeenBuff.Get_Height() - 1);

            /*
			**	Verify that the mouse is over a scroll region.
			*/
            if ((Inertia || at_screen_edge) && (!at_screen_edge || Scroll_Fix_Allow())) {
                if (at_screen_edge) {

                    player_scrolled = true;

                    /*
					**	Adjust the mouse coordinates to emphasize the
					**	cardinal directions over the diagonals.
					*/
                    const int width = SeenBuff.Get_Width();
                    const int height = SeenBuff.Get_Height();
                    int altx = x;
                    if (altx < 50 * RESFACTOR)
                        altx -= ((50 * RESFACTOR) - altx);
                    altx = max(altx, 0);
                    if (altx > width - 50 * RESFACTOR)
                        altx += altx - (width - 50 * RESFACTOR);
                    altx = min(altx, width);
                    if (altx > (50 * RESFACTOR) && altx < width - 50 * RESFACTOR) {
                        altx += (width / 2 - altx) / 2;
                    }

                    int alty = y;
                    if (alty < (50 * RESFACTOR))
                        alty -= (50 * RESFACTOR) - alty;
                    alty = max(alty, 0);
                    if (alty > height - 50 * RESFACTOR)
                        alty += alty - (height - 50 * RESFACTOR);
                    alty = min(alty, height);

                    direction = (DirType)Desired_Facing256(width / 2, height / 2, altx, alty);
                }

                int control = Dir_Facing(direction);

                /*
				**	The mouse is over a scroll region so set the mouse shape accordingly if the map
				**	can be scrolled in the direction indicated.
				*/
                static int _rate[9] = {0x00E0 * RESFACTOR,
                                       0x00C0 * RESFACTOR,
                                       0x00A0 * RESFACTOR,
                                       0x0080 * RESFACTOR,
                                       0x0060 * RESFACTOR,
                                       0x0040 * RESFACTOR,
                                       0x0020 * RESFACTOR,
                                       0x0010 * RESFACTOR,
                                       0x0008 * RESFACTOR};
                rate = 8 - Inertia;

                if (rate < Options.ScrollRate + 1) {
                    rate = Options.ScrollRate + 1;
                    Inertia = 8 - rate;
                }

                /*
				**	Increase the scroll rate if the mouse button is held down.
				*/
                //			if (Keyboard->Down(KN_LMOUSE)) {
                //				rate = Bound(rate-3, 0, 4);
                //			}
                if (Keyboard->Down(KN_RMOUSE)) {
                    rate = Bound(rate + 1, 4, (int)(sizeof(_rate) / sizeof(_rate[0])) - 1);
                }

                /*
				**	If options indicate that scrolling should be forced to
				**	one of the 8 facings, then adjust the direction value
				**	accordingly.
				*/
                direction = Facing_Dir(Dir_Facing(direction));

                /*
				**	The rates are for the normal size, so that the map moves over the screen at the same speed
				**	when it is zoomed.
				*/
                /*
                **	ScrollFix + LowCpuUsageScroll: scroll less often, so take a larger step:
                **	(_rate[rate] + 8) * 3, at most 500.
                */
                int step = _rate[rate] / 2;
                if (Options.ScrollFix && Options.LowCpuUsageScroll) {
                    step = (_rate[rate] + 8) * 3;
                    if (step > 500) {
                        step = 500;
                    }
                }
                int distance = max(Screen_To_View(step), 1);

                if (!Scroll_Map(direction, distance, false)) {
                    Override_Mouse_Shape((MouseType)(MOUSE_NO_N + control), false);
                } else {
                    Override_Mouse_Shape((MouseType)(MOUSE_N + control), false);

                    /*
					**	If the mouse button is pressed or auto scrolling is active, then scroll
					**	the map if the delay counter indicates.
					*/
                    if (Keyboard->Down(KN_LMOUSE) || IsAutoScroll) {
                        distance = max(Screen_To_View(_rate[rate]), 1);
                        Scroll_Map(direction, distance, true);

                        if (Counter == 0 && player_scrolled) {
                            Counter = SCROLL_DELAY;
                            Inertia++;
                        }
                    }
                }
            }

            if (!player_scrolled) {
                if (!Counter) {
                    Inertia--;
                    if (Inertia < 0)
                        Inertia++;
                    Counter = SCROLL_DELAY;
                }
            }
        }
    }
#endif
    HelpClass::AI(input, x, y);
}

/***********************************************************************************************
 * ScrollClass::Scroll_Coast -- Scrolls the map while the right mouse button is dragged.       *
 *                                                                                             *
 *    This is the scroll coasting of Yuri's Revenge. A right button press on the tactical map  *
 *    is remembered by Start_Scroll_Coast(). Once the pointer has moved far enough from that   *
 *    point to count as a drag, the map moves as follows, until the button is released:        *
 *                                                                                             *
 *      method 0 (the default): the map keeps moving away from the press point, faster the     *
 *                further the pointer is from it. This is the "Scroll Coasting" checkbox.      *
 *      method 1: the map moves only when the pointer moves, by twelve times the movement,     *
 *                and the pointer is put back on the press point.                             *
 *      method 2: the same as 1, but the map moves the other way, as if the ground were        *
 *                dragged along with the pointer.                                             *
 *                                                                                             *
 *    ScrollRate slows every method down. Pressing near the edge of the screen and dragging    *
 *    outward moves faster. The cursor shows directions in which the map cannot move.          *
 *                                                                                             *
 * INPUT:   x,y   -- Current mouse position in screen pixels.                                  *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/31/2026 : Ported from Yuri's Revenge's ScrollClass::Scroll_Coast.                      *
 *=============================================================================================*/
void ScrollClass::Scroll_Coast(int x, int y)
{
    if (!GameActive) {
        return;
    }

    int const method = Options.Get_Scroll_Method();
    if (method < 0 || method > 2) {
        return;
    }

    /*
    **	The right press only becomes a drag after the mouse has moved a little, so that an
    **	ordinary right click still cancels. Yuri's Revenge uses twice the system drag size,
    **	which is eight pixels with the default settings.
    */
    if (!IsDragOperation) {
        if (abs(x - RightPressX) > 8 || abs(y - RightPressY) > 8) {
            IsDragOperation = true;
        }
    }

    if (!IsDragOperation) {
        return;
    }

    if (!IsCoastScrollAllowed) {
        /*
        **	Like Yuri's Revenge, a drag does not scroll while a rubber band selection is in
        **	progress. The drag is dropped instead, so that the selection can finish.
        */
        if (IsRubberBand) {
            Set_Default_Mouse(MOUSE_NORMAL, Map.IsSmall);
            IsDragOperation = false;
            return;
        }
        IsCoastScrollAllowed = true;
        CoastRemainderX = 0.0;
        CoastRemainderY = 0.0;
    }

    int posx = x - RightPressX;
    int posy = y - RightPressY;

    /*
    **	The edge checks below work in the tactical map, which starts at TacPixelX and TacPixelY
    **	and does not reach under the sidebar or the tabs.
    */
    int width = TacScreenWidth;
    int height = TacScreenHeight;
    int pressx = RightPressX - TacPixelX;
    int pressy = RightPressY - TacPixelY;

    /*
    **	These are the edge checks from Yuri's Revenge's Scroll_Coast. Starting the drag at
    **	the edge of the screen and pulling outward counts more, so that a small drag there
    **	gets the view moving quickly.
    */
    if (posx == 0) {
        if (pressx == 0) {
            posx = -1;
        } else if (pressx >= width - 1) {
            posx = 1;
        }
    }
    if (posy == 0) {
        if (pressy == 0) {
            posy = -1;
        } else if (pressy >= height - 1) {
            posy = 1;
        }
    }

    if ((pressx < 10 && posx < 0) || (pressx > width - 10 && posx > 0)) {
        if (posx < 0 && posx > -5) {
            posx = -5;
        }
        if (posx > 0 && posx < 5) {
            posx = 5;
        }
        posx *= 4;
    }
    if ((pressy < 10 && posy < 0) || (pressy > height - 10 && posy > 0)) {
        if (posy < 0 && posy > -5) {
            posy = -5;
        }
        if (posy > 0 && posy < 5) {
            posy = 5;
        }
        posy *= 4;
    }

    int distx = 0;
    int disty = 0;
    int rate = Options.ScrollRate + 1;
    if (rate < 1) {
        rate = 1;
    }

    switch (method) {
    case 0: {
        /*
        **	The pointer offset stays until the hand moves. The step is paced off the clock,
        **	so that the coast has the same speed at any frame rate.
        */
        int stepx = abs((int)((double)posx * (1.0 / (double)rate)));
        int stepy = abs((int)((double)posy * (1.0 / (double)rate)));
        double scaledx = stepx * ScrollStepsFraction + CoastRemainderX;
        double scaledy = stepy * ScrollStepsFraction + CoastRemainderY;
        distx = (int)scaledx;
        disty = (int)scaledy;
        CoastRemainderX = scaledx - distx;
        CoastRemainderY = scaledy - disty;
        break;
    }

    case 1:
        distx = abs((int)((double)posx * (12.0 / (double)rate)));
        disty = abs((int)((double)posy * (12.0 / (double)rate)));
        if (distx + disty > 0) {
            Set_Video_Mouse(RightPressX, RightPressY);
        }
        break;

    case 2:
        posx = -posx;
        posy = -posy;
        distx = abs((int)((double)posx * (12.0 / (double)rate)));
        disty = abs((int)((double)posy * (12.0 / (double)rate)));
        if (distx + disty > 0) {
            Set_Video_Mouse(RightPressX, RightPressY);
        }
        break;
    }

    /*
    **	Find which directions cannot be scrolled, so the cursor can show them.
    */
    int index = 0;
    for (int direction = FACING_FIRST; direction < FACING_COUNT; direction += 2) {
        int dist = 1;
        DirType facing = Facing_Dir((FacingType)direction);
        if (!Scroll_Map(facing, dist, false)) {
            index |= 1 << (direction / 2);
        }
    }

    /*
    **	The distances above are in screen pixels. Scroll_Map works in leptons, and when the
    **	map is zoomed the same screen distance is fewer view pixels. The conversion is done
    **	in a wider type and clipped, since a long drag while zoomed far out can otherwise
    **	overflow the short lepton distance that Scroll_Map is given.
    */
    long long lepton_x = ((long long)distx * ICON_LEPTON_W + (ICON_PIXEL_W / 2)) / ICON_PIXEL_W;
    long long lepton_y = ((long long)disty * ICON_LEPTON_H + (ICON_PIXEL_H / 2)) / ICON_PIXEL_H;
    if (lepton_x > 0x7FFF) {
        lepton_x = 0x7FFF;
    }
    if (lepton_y > 0x7FFF) {
        lepton_y = 0x7FFF;
    }
    int distance_x = Bound(Screen_To_View((int)lepton_x), 0, 0x7FFF);
    int distance_y = Bound(Screen_To_View((int)lepton_y), 0, 0x7FFF);

    if (posx > 0) {
        int distance = distance_x;
        Scroll_Map(DIR_E, distance, true);
    } else if (posx < 0) {
        int distance = distance_x;
        Scroll_Map(DIR_W, distance, true);
    }
    if (posy > 0) {
        int distance = distance_y;
        Scroll_Map(DIR_S, distance, true);
    } else if (posy < 0) {
        int distance = distance_y;
        Scroll_Map(DIR_N, distance, true);
    }
    /*
    **	Yuri's Revenge has special coasting cursors. Red Alert's mouse shapes only have the
    **	ordinary and blocked direction arrows, so use the blocked ones where it applies.
    */
    static MouseType _mouse[FACING_COUNT * 2] = {
        MOUSE_NORMAL,
        MOUSE_NO_N,
        MOUSE_NO_E,
        MOUSE_NO_NE,
        MOUSE_NO_S,
        MOUSE_NORMAL,
        MOUSE_NO_SE,
        MOUSE_NORMAL,
        MOUSE_NO_W,
        MOUSE_NO_NW,
        MOUSE_NORMAL,
        MOUSE_NORMAL,
        MOUSE_NO_SW,
        MOUSE_NORMAL,
        MOUSE_NORMAL,
        MOUSE_NORMAL,
    };

    Set_Default_Mouse(_mouse[index], true);
}

/***********************************************************************************************
 * ScrollClass::Set_Autoscroll -- Turns autoscrolling on or off.                               *
 *                                                                                             *
 *    This routine controls the autoscrolling setting. Autoscroll, when active, will cause the *
 *    map to scroll if the mouse is held over the scroll region. This is regardless of whether *
 *    any mouse button is held down or not.                                                    *
 *                                                                                             *
 * INPUT:   control  -- Should the autoscroll be turned on?                                    *
 *                      0  = turn off                                                          *
 *                      1  = turn on                                                           *
 *                      -1 = toggle current setting                                            *
 *                                                                                             *
 * OUTPUT:  Returns with the old setting of the autoscroll flag.                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/10/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool ScrollClass::Set_Autoscroll(int control)
{
    bool old = IsAutoScroll;

    switch (control) {
    case -1:
        IsAutoScroll = !IsAutoScroll;
        break;

    default:
        IsAutoScroll = control;
        break;
    }
    return (old);
}
