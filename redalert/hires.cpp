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

/*
** Helpers for showing 320x200 and 640x400 screens on a larger game screen.
*/

#include "function.h"
#include "common/interpal.h"
#include "common/winstub.h"

CenteredScreenClass::CenteredScreenClass()
    : Active(true)
{
#ifndef REMASTER_BUILD
    SeenBuff.Attach(&VisiblePage, HIRES_ADJ_W, HIRES_ADJ_H, 320 * RESFACTOR, 200 * RESFACTOR);
    HidPage.Attach(&HiddenPage, HIRES_ADJ_W, HIRES_ADJ_H, 320 * RESFACTOR, 200 * RESFACTOR);
    WindowList[WINDOW_MAIN][WINDOWWIDTH] = 320 * RESFACTOR;
    WindowList[WINDOW_MAIN][WINDOWHEIGHT] = 200 * RESFACTOR;
#endif
}

CenteredScreenClass::~CenteredScreenClass()
{
    Restore();
}

void CenteredScreenClass::Restore()
{
#ifndef REMASTER_BUILD
    if (Active) {
        SeenBuff.Attach(&VisiblePage, 0, 0, ScreenWidth, ScreenHeight);
        HidPage.Attach(&HiddenPage, 0, 0, ScreenWidth, ScreenHeight);
        WindowList[WINDOW_MAIN][WINDOWWIDTH] = ScreenWidth;
        WindowList[WINDOW_MAIN][WINDOWHEIGHT] = ScreenHeight;
    }
#endif
    Active = false;
}

/*
** Loads a title picture into the middle of the hidden page and clears the rest of it.
*/
void Load_Centered_Title_Screen(const char* name, unsigned char* palette)
{
    Map.Hide_Zoom_Layer();
    HidPage.Clear();
    GraphicViewPortClass view(&HiddenPage, HIRES_ADJ_W, HIRES_ADJ_H, 320 * RESFACTOR, 200 * RESFACTOR);
    Load_Title_Screen(name, &view, palette);
}

/*
** Scales a 320x200 picture up into the middle of the visible page.
*/
void Interpolate_2X_Scale_Centered(GraphicBufferClass* source, int mode)
{
    GraphicViewPortClass view(&VisiblePage, HIRES_ADJ_W, HIRES_ADJ_H, 320 * RESFACTOR, 200 * RESFACTOR);
    Hide_Mouse();
    Interpolate_2X_Scale(source, &view, NULL, mode);
    Show_Mouse();
}

/*
** Converts between the cell in the middle of the tactical view and the one in its upper left corner,
** with the sidebar open and at the current zoom. Pass 1 to get the middle and -1 to get the corner.
*/
CELL View_Center_Offset(CELL cell, int direction)
{
    int x = Cell_X(cell) + direction * (Map.Screen_To_View(LAYOUT_WIDTH - 80 * RESFACTOR) / ICON_PIXEL_W / 2);
    int y = Cell_Y(cell) + direction * (Map.Screen_To_View(LAYOUT_HEIGHT) / ICON_PIXEL_H / 2);
    return XY_Cell(Bound(x, 0, MAP_CELL_W - 1), Bound(y, 0, MAP_CELL_H - 1));
}
