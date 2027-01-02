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
** Zooming the tactical map in and out.
**
** Everything that belongs to the map is drawn at its normal size, at any zoom level. While the map is
** zoomed it is drawn to a page of its own, which is as large as the visible part of the map, and that
** page is then scaled to the area the map has on the screen. This gives two kinds of pixels:
**
**  - View pixels are the ones the map is drawn with. There are always 24 to a cell. TacLeptonWidth,
**    TacLeptonHeight and WINDOW_TACTICAL describe the view in these terms.
**  - Screen pixels are what the mouse and the rest of the interface use. TacScreenWidth and
**    TacScreenHeight are the size of the map on the screen.
**
** If the video backend can do it, the graphics card does the scaling. The hidden page then only gets a rough
** copy of the scaled map, which tells the backend where something else was drawn over the map.
**
** Both start at TacPixelX and TacPixelY. Without zoom they are the same and the map is drawn straight
** to the hidden page.
**
** The zoom only changes what the local player sees. Nothing in here may have an effect on the game logic.
*/

#include "function.h"
#include "common/video.h"
#include "common/gpurender.h"
#ifdef SDL3_BUILD
#include "common/gpurender_sdl3.h"
#endif
#include <algorithm>
#include <math.h>
#include <vector>

/*
** The levels from 1 to 2 are those of the Remastered Collection. The ones below 1 mirror these levels, up to
** the one of ZOOM_LEVEL_MIN. The scaler can't reduce the map to less than a third.
*/
static const float ZoomLevels[] =
    {1.0f, 1.15f, 1.30f, 1.45f, 1.60f, 1.75f, 1.87f, 2.0f, 2.25f, 2.5f, 2.75f, 3.0f, 3.5f, 4.0f};
static const int ZOOM_LEVEL_MAX = ARRAY_SIZE(ZoomLevels) - 1;
static const int ZOOM_LEVEL_MIN = -11;

int DisplayClass::TacScreenWidth = 0;
int DisplayClass::TacScreenHeight = 0;
int DisplayClass::ZoomLevel = 0;
float DisplayClass::ViewZoom = 1.0f;

#ifdef REMASTER_BUILD

/*
** The Remastered client does its own zooming.
*/
int DisplayClass::Screen_To_View(int pixels) const
{
    return (pixels);
}

int DisplayClass::View_To_Screen(int pixels) const
{
    return (pixels);
}

void DisplayClass::Show_Zoom_Layer(void)
{
}

void DisplayClass::Hide_Zoom_Layer(void)
{
}

void DisplayClass::Shift_Zoom_Layer(int)
{
}

#else

static GraphicBufferClass ZoomPage;
static std::vector<char> ZoomPageData;
static int ZoomPageWidth = 0;
static int ZoomPageHeight = 0;
static GraphicViewPortClass* ZoomOldPage = NULL;
static bool IsZoomRedraw = false;
static bool WasZoomed = false;

/*
** The map for the graphics card. It is only passed on with the frame it belongs to.
*/
static std::vector<unsigned char> ZoomCopy;
static std::vector<int> ZoomCopyColumns;
static bool IsZoomLayerPending = false;

/*
** The point that stays in place during a zoom. The screen position is relative to the map.
*/
static int AnchorX = 0;
static int AnchorY = 0;
static int AnchorWorldX = 0;
static int AnchorWorldY = 0;
static bool IsAnchorValid = false;
static COORDINATE AnchorCoord = 0;
static unsigned ZoomTick = 0;

static float Level_Zoom(int level)
{
    return (level >= 0 ? ZoomLevels[level] : 1.0f / ZoomLevels[-level]);
}

int DisplayClass::Screen_To_View(int pixels) const
{
    if (ViewZoom == 1.0f || TacScreenWidth <= 0) {
        return (pixels);
    }

    /*
    ** Rounds down for negative values as well, so that a position outside of the map stays outside.
    */
    int width = Lepton_To_Pixel(TacLeptonWidth);
    int scaled = pixels * width;
    return (scaled >= 0 ? scaled / TacScreenWidth : -((TacScreenWidth - 1 - scaled) / TacScreenWidth));
}

int DisplayClass::View_To_Screen(int pixels) const
{
    int width = Lepton_To_Pixel(TacLeptonWidth);
    if (ViewZoom == 1.0f || width <= 0) {
        return (pixels);
    }
    return ((pixels * TacScreenWidth + TacScreenWidth / 2) / width);
}

/*
** The smallest zoom allowed. Zooming out ends when the view is as large as the map in one direction,
** since the rest of the screen would stay black.
*/
float DisplayClass::Minimum_Zoom(void) const
{
    if (MapCellWidth <= 0 || MapCellHeight <= 0) {
        return (1.0f);
    }
    float zoom = std::max((float)TacScreenWidth / (MapCellWidth * CELL_PIXEL_W),
                          (float)TacScreenHeight / (MapCellHeight * CELL_PIXEL_H));
    return (Bound(zoom, Level_Zoom(ZOOM_LEVEL_MIN), 1.0f));
}

float DisplayClass::Target_Zoom(void) const
{
    return (std::max(Level_Zoom(ZoomLevel), Minimum_Zoom()));
}

/*
** Works out the size of the view in view pixels from its size on the screen.
*/
void DisplayClass::Get_Zoomed_View_Size(int& width, int& height)
{
    if (ViewZoom < 1.0f) {
        ViewZoom = std::max(ViewZoom, Minimum_Zoom());
    }
    if (ViewZoom == 1.0f) {
        return;
    }

    /*
    ** Both directions use the scale of the width, see Screen_To_View.
    */
    width = max((int)(TacScreenWidth / ViewZoom), 1);
    height = (TacScreenHeight * width + TacScreenWidth - 1) / TacScreenWidth;
}

bool DisplayClass::Is_Over_Tactical(int x, int y) const
{
    x -= TacPixelX;
    y -= TacPixelY;
    return (x >= 0 && y >= 0 && x < TacScreenWidth && y < TacScreenHeight);
}

/*
** Goes one level in (1) or out (-1). The point under the mouse stays where it is.
*/
void DisplayClass::Zoom_View(int direction)
{
    if (IsRubberBand) {
        return;
    }

    float current = Target_Zoom();
    float minimum = Minimum_Zoom();
    int level = ZoomLevel;
    if (direction > 0) {
        while (level < ZOOM_LEVEL_MAX && Level_Zoom(level) <= current) {
            level++;
        }
    } else if (current > minimum && level > ZOOM_LEVEL_MIN) {
        level--;
    }
    if (level == ZoomLevel) {
        return;
    }

    ZoomLevel = level;
    ZoomTick = TickCount;

    int x = Get_Mouse_X();
    int y = Get_Mouse_Y();
    if (Is_Over_Tactical(x, y)) {
        AnchorX = x - TacPixelX;
        AnchorY = y - TacPixelY;
    } else {
        AnchorX = TacScreenWidth / 2;
        AnchorY = TacScreenHeight / 2;
    }
    IsAnchorValid = false;
}

/*
** Moves the zoom towards the chosen level.
*/
void DisplayClass::Zoom_AI(void)
{
    float target = Target_Zoom();
    if (ViewZoom == target) {
        return;
    }

    unsigned now = TickCount;
    int ticks = (int)(now - ZoomTick);

    /*
    ** The selection box is kept in view pixels, so the scale can't change under it.
    */
    if (IsRubberBand || IsTentative) {
        ZoomTick = now;
        return;
    }
    if (ticks <= 0) {
        return;
    }
    ZoomTick = now;

    /*
    ** Find the map position to keep in place, unless it is still known from the previous step.
    */
    if (!IsAnchorValid || AnchorCoord != DesiredTacticalCoord) {
        AnchorWorldX = Coord_X(DesiredTacticalCoord) + Pixel_To_Lepton(Screen_To_View(AnchorX));
        AnchorWorldY = Coord_Y(DesiredTacticalCoord) + Pixel_To_Lepton(Screen_To_View(AnchorY));
        IsAnchorValid = true;
    }

    float ratio = target / ViewZoom;
    if (ratio > 0.995f && ratio < 1.005f) {
        ViewZoom = target;
    } else {
        ViewZoom *= powf(ratio, 1.0f - powf(0.72f, (float)min(ticks, 30)));
    }
    Set_View_Dimensions_By_Pixels(TacPixelX, TacPixelY, TacScreenWidth, TacScreenHeight);

    Set_View_Origin(AnchorWorldX - Pixel_To_Lepton(Screen_To_View(AnchorX)),
                    AnchorWorldY - Pixel_To_Lepton(Screen_To_View(AnchorY)));
    AnchorCoord = DesiredTacticalCoord;
}

/*
** Jumps to a position given in leptons, which may be off the map.
*/
void DisplayClass::Set_View_Origin(int x, int y)
{
    x = max(x, (int)Cell_To_Lepton(MapCellX));
    y = max(y, (int)Cell_To_Lepton(MapCellY));

    /*
    ** With this set the position changes right away, instead of when the map is drawn next.
    */
    ScenarioInit++;
    Set_Tactical_Position(XY_Coord(x, y));
    ScenarioInit--;
    IsZoomRedraw = true;
}

/*
** Works out the view again after the map or the state of the sidebar changed.
*/
void DisplayClass::Refit_View(bool sidebar)
{
    ViewZoom = 1.0f;
    TacScreenWidth = LAYOUT_WIDTH - (sidebar ? 80 * RESFACTOR : 0);
    TacScreenHeight = LAYOUT_HEIGHT - 8 * RESFACTOR;
    ViewZoom = Target_Zoom();
    IsAnchorValid = false;
    IsZoomRedraw = true;
    Set_View_Dimensions_By_Pixels(0, 8 * RESFACTOR, TacScreenWidth, TacScreenHeight);
}

/*
** Shows the given position, in leptons, in the middle of the view.
*/
void DisplayClass::Center_View(int x, int y)
{
    Set_View_Origin(x - TacLeptonWidth / 2, y - TacLeptonHeight / 2);
}

/*
** Has the map drawn to the page for the zoomed map, if it is zoomed. Returns true if all of the map has to
** be drawn.
*/
bool DisplayClass::Begin_Zoomed_Draw(void)
{
    bool zoomed = ViewZoom != 1.0f;
    bool redraw = IsZoomRedraw || zoomed != WasZoomed;
    IsZoomRedraw = false;
    WasZoomed = zoomed;
    ZoomOldPage = NULL;

    if (zoomed) {
        int width = TacPixelX + Lepton_To_Pixel(TacLeptonWidth);
        int height = TacPixelY + Lepton_To_Pixel(TacLeptonHeight);
        if (width > ZoomPageWidth || height > ZoomPageHeight) {
            ZoomPageWidth = max((width + 255) & ~255, ZoomPageWidth);
            ZoomPageHeight = max((height + 255) & ~255, ZoomPageHeight);
            ZoomPageData.assign((size_t)ZoomPageWidth * ZoomPageHeight, 0);
            ZoomPage.Init(ZoomPageWidth, ZoomPageHeight, &ZoomPageData[0], (int)ZoomPageData.size(), (GBC_Enum)0);
            redraw = true;
        }
        ZoomOldPage = Set_Logic_Page(ZoomPage);
    }
    return (redraw);
}

/*
** Scales an 8 bit picture with interpolation. The interpolated colors are replaced with the closest ones
** of the palette.
*/
class ZoomScalerClass
{
public:
    void Set_Palette(PaletteClass const& palette);
    void Scale(unsigned char const* source,
               int source_width,
               int source_height,
               int source_stride,
               unsigned char* dest,
               int dest_width,
               int dest_height,
               int dest_stride);

private:
    void Reduce(unsigned char const* source,
                int source_width,
                int source_height,
                int source_stride,
                unsigned char* dest,
                int dest_width,
                int dest_height,
                int dest_stride);

    /*
    ** The weights of four pixels add up to this.
    */
    enum
    {
        WEIGHT_ONE = 16
    };

    struct SampleStruct
    {
        int Near;   // First of the two source pixels.
        int Weight; // Weight of the second one.
    };

    static bool Is_Animated(int color)
    {
        return ((color >= CYCLE_COLOR_START && color < CYCLE_COLOR_START + CYCLE_COLOR_COUNT) || color == CC_EMBER_COLOR
                || color == CC_PULSE_COLOR);
    }

    static void
    Build_Samples(std::vector<SampleStruct>& samples, int source_size, int dest_size, int source_scale, int dest_scale);
    unsigned char Closest(unsigned rgb);

    unsigned char Gun[256][3];
    unsigned long long Packed[256]; // The three guns, 16 bits apart.
    bool Animated[256];
    bool IsPaletteSet = false;
    std::vector<short> Lookup; // Palette index by 18 bit color, -1 if not known yet.
    std::vector<SampleStruct> Columns;
    std::vector<SampleStruct> Rows;
    std::vector<int> Taps;
};

static ZoomScalerClass ZoomScaler;

void ZoomScalerClass::Set_Palette(PaletteClass const& palette)
{
    /*
    ** The colors that keep changing during play are no reason to start over. They are never the result of an
    ** interpolation.
    */
    unsigned char const* guns = (unsigned char const*)palette.Get_Data();
    bool changed = !IsPaletteSet;
    for (int index = 0; index < 256 && !changed; index++) {
        changed = !Animated[index] && memcmp(Gun[index], guns + index * 3, 3) != 0;
    }
    if (!changed) {
        return;
    }

    for (int index = 0; index < 256; index++) {
        for (int gun = 0; gun < 3; gun++) {
            Gun[index][gun] = guns[index * 3 + gun] & 0x3F;
        }
        Packed[index] =
            ((unsigned long long)Gun[index][0] << 32) | ((unsigned long long)Gun[index][1] << 16) | Gun[index][2];
        Animated[index] = Is_Animated(index);
    }
    Lookup.assign(1 << 18, -1);
    IsPaletteSet = true;
}

unsigned char ZoomScalerClass::Closest(unsigned rgb)
{
    short& entry = Lookup[rgb];
    if (entry < 0) {
        int red = (rgb >> 12) & 0x3F;
        int green = (rgb >> 6) & 0x3F;
        int blue = rgb & 0x3F;
        int best = -1;

        /*
        ** Color zero is transparent, so it isn't used either.
        */
        for (int index = 1; index < 256; index++) {
            if (Animated[index]) {
                continue;
            }
            int r = Gun[index][0] - red;
            int g = Gun[index][1] - green;
            int b = Gun[index][2] - blue;
            int difference = 3 * r * r + 6 * g * g + b * b;
            if (best < 0 || difference < best) {
                best = difference;
                entry = (short)index;
            }
        }
    }
    return ((unsigned char)entry);
}

void ZoomScalerClass::Build_Samples(std::vector<SampleStruct>& samples,
                                    int source_size,
                                    int dest_size,
                                    int source_scale,
                                    int dest_scale)
{
    float step = (float)source_scale / dest_scale;

    /*
    ** Enlarged pixels stay sharp. Only the screen pixels on the border of two of them are mixed.
    */
    float sharpness = std::max(1.0f / step, 1.0f);

    samples.resize(dest_size);
    for (int index = 0; index < dest_size; index++) {
        float position = std::max((index + 0.5f) * step - 0.5f, 0.0f);
        int whole = (int)position;
        float fraction = (position - whole - 0.5f) * sharpness + 0.5f;
        int weight = (int)(Bound(fraction, 0.0f, 1.0f) * WEIGHT_ONE + 0.5f);
        if (whole >= source_size - 1) {
            whole = source_size - 1;
            weight = 0;
        }
        samples[index].Near = whole;
        samples[index].Weight = weight;
    }
}

/*
** Used when the picture gets smaller than half its size. Mixing two pixels in each direction would skip some
** of them then, so this mixes three.
*/
void ZoomScalerClass::Reduce(unsigned char const* source,
                             int source_width,
                             int source_height,
                             int source_stride,
                             unsigned char* dest,
                             int dest_width,
                             int dest_height,
                             int dest_stride)
{
    static const int _weights[3] = {1, 2, 1};
    float step = (float)source_width / dest_width;

    Taps.resize(dest_width * 3);
    for (int index = 0; index < dest_width * 3; index++) {
        Taps[index] = min((int)((index + 0.5f) * step / 3), source_width - 1);
    }

    for (int y = 0; y < dest_height; y++) {
        unsigned char const* rows[3];
        for (int row = 0; row < 3; row++) {
            rows[row] = source + min((int)((y * 3 + row + 0.5f) * step / 3), source_height - 1) * source_stride;
        }
        unsigned char* out = dest + y * dest_stride;

        for (int x = 0; x < dest_width; x++) {
            int const* taps = &Taps[x * 3];
            int nearest = rows[1][taps[1]];
            if (Animated[nearest]) {
                out[x] = nearest;
                continue;
            }

            unsigned long long sum = 0x008000800080ULL;
            for (int row = 0; row < 3; row++) {
                for (int column = 0; column < 3; column++) {
                    sum += Packed[rows[row][taps[column]]] * (_weights[row] * _weights[column] * 16);
                }
            }
            unsigned rgb =
                ((unsigned)(sum >> 28) & 0x3F000) | ((unsigned)(sum >> 18) & 0xFC0) | ((unsigned)(sum >> 8) & 0x3F);
            short color = Lookup[rgb];
            out[x] = color >= 0 ? (unsigned char)color : Closest(rgb);
        }
    }
}

void ZoomScalerClass::Scale(unsigned char const* source,
                            int source_width,
                            int source_height,
                            int source_stride,
                            unsigned char* dest,
                            int dest_width,
                            int dest_height,
                            int dest_stride)
{
    if (source_width > dest_width * 2) {
        Reduce(source, source_width, source_height, source_stride, dest, dest_width, dest_height, dest_stride);
        return;
    }

    Build_Samples(Columns, source_width, dest_width, source_width, dest_width);
    Build_Samples(Rows, source_height, dest_height, source_width, dest_width);

    for (int y = 0; y < dest_height; y++) {
        int bottom = Rows[y].Weight;
        int top = WEIGHT_ONE - bottom;
        unsigned char const* upper = source + Rows[y].Near * source_stride;
        unsigned char const* lower = bottom != 0 ? upper + source_stride : upper;
        unsigned char* out = dest + y * dest_stride;

        for (int x = 0; x < dest_width; x++) {
            int near_x = Columns[x].Near;
            int right = Columns[x].Weight;
            int far_x = right != 0 ? near_x + 1 : near_x;
            int a = upper[near_x];
            int b = upper[far_x];
            int c = lower[near_x];
            int d = lower[far_x];

            if (a == b && a == c && a == d) {
                out[x] = a;
                continue;
            }

            /*
            ** Water and other animated colors have to stay as they are to remain animated.
            */
            int nearest =
                (bottom * 2 >= WEIGHT_ONE) ? (right * 2 >= WEIGHT_ONE ? d : c) : (right * 2 >= WEIGHT_ONE ? b : a);
            if (Animated[nearest]) {
                out[x] = nearest;
                continue;
            }

            int left = WEIGHT_ONE - right;
            unsigned long long sum = Packed[a] * (top * left) + Packed[b] * (top * right) + Packed[c] * (bottom * left)
                                     + Packed[d] * (bottom * right) + 0x008000800080ULL;
            unsigned rgb =
                ((unsigned)(sum >> 28) & 0x3F000) | ((unsigned)(sum >> 18) & 0xFC0) | ((unsigned)(sum >> 8) & 0x3F);
            short color = Lookup[rgb];
            out[x] = color >= 0 ? (unsigned char)color : Closest(rgb);
        }
    }
}

#ifdef SDL3_BUILD
/*
** Puts the zoomed map on the hidden page without interpolation, for when the graphics card scales it.
*/
static bool Copy_Zoomed_Map_CPU(void)
{
    int width = Map.TacScreenWidth;
    int height = Map.TacScreenHeight;
    if (!Is_Video_Layer_Supported() || width + Map.TacPixelX > LogicPage->Get_Width()
        || height + Map.TacPixelY > LogicPage->Get_Height() || !LogicPage->Lock_CPU()) {
        return (false);
    }

    GpuRender_SyncToCPU(&ZoomPage);
    int view_width = Lepton_To_Pixel(Map.TacLeptonWidth);
    int view_height = Lepton_To_Pixel(Map.TacLeptonHeight);
    int source_stride = ZoomPage.Get_Width() + ZoomPage.Get_XAdd() + ZoomPage.Get_Pitch();
    int dest_stride = LogicPage->Get_Width() + LogicPage->Get_XAdd() + LogicPage->Get_Pitch();
    unsigned char const* source =
        (unsigned char const*)ZoomPage.Get_Offset() + Map.TacPixelY * source_stride + Map.TacPixelX;
    unsigned char* dest = (unsigned char*)LogicPage->Get_Offset() + Map.TacPixelY * dest_stride + Map.TacPixelX;

    ZoomCopy.resize((size_t)width * height);
    ZoomCopyColumns.resize(width);
    for (int x = 0; x < width; x++) {
        ZoomCopyColumns[x] = (2 * x + 1) * view_width / (2 * width);
    }

    int const* columns = &ZoomCopyColumns[0];
    int last = -1;
    for (int y = 0; y < height; y++) {
        int line = min((2 * y + 1) * view_width / (2 * width), view_height - 1);
        unsigned char* copy = &ZoomCopy[(size_t)y * width];
        if (line == last) {
            memcpy(copy, copy - width, width);
        } else {
            unsigned char const* row = source + line * source_stride;
            int x = 0;
            for (; x + 4 <= width; x += 4) {
                int const* column = columns + x;
                copy[x] = row[column[0]];
                copy[x + 1] = row[column[1]];
                copy[x + 2] = row[column[2]];
                copy[x + 3] = row[column[3]];
            }
            for (; x < width; x++) {
                copy[x] = row[columns[x]];
            }
            last = line;
        }
        memcpy(dest + y * dest_stride, copy, width);
    }
    LogicPage->Unlock_CPU();
    return (true);
}

static bool Copy_Zoomed_Map(void)
{
    if (GpuRender_Active() && GpuSDL3_ZoomSupported() && LogicPage != nullptr) {
        int width = Map.TacScreenWidth;
        int height = Map.TacScreenHeight;
        if (width + Map.TacPixelX > LogicPage->Get_Width() || height + Map.TacPixelY > LogicPage->Get_Height()) {
            Hide_Video_Layer();
            return (false);
        }
        int view_width = Lepton_To_Pixel(Map.TacLeptonWidth);
        int view_height = Lepton_To_Pixel(Map.TacLeptonHeight);
        if (GpuSDL3_ZoomCopyMap(&ZoomPage,
                                *LogicPage,
                                Map.TacPixelX,
                                Map.TacPixelY,
                                view_width,
                                view_height,
                                Map.TacPixelX,
                                Map.TacPixelY,
                                width,
                                height)) {
            return (true);
        }
        Hide_Video_Layer();
        return (false);
    }
    return (Copy_Zoomed_Map_CPU());
}
#endif

/*
** Has the graphics card show the map that was just copied to the visible page.
*/
void DisplayClass::Show_Zoom_Layer(void)
{
#ifdef SDL3_BUILD
    if (!WasZoomed) {
        Hide_Video_Layer();
    } else if (IsZoomLayerPending) {
        int stride = ZoomPage.Get_Width() + ZoomPage.Get_XAdd() + ZoomPage.Get_Pitch();
        VideoLayerType layer;
        layer.Picture = (unsigned char const*)ZoomPage.Get_Offset() + Map.TacPixelY * stride + Map.TacPixelX;
        layer.PictureWidth = Lepton_To_Pixel(Map.TacLeptonWidth);
        layer.PictureHeight = Lepton_To_Pixel(Map.TacLeptonHeight);
        layer.PicturePitch = stride;
        layer.Area = Rect(Map.TacPixelX, Map.TacPixelY, TacScreenWidth, TacScreenHeight);
        layer.Page = &ZoomPage;
        layer.PageX = Map.TacPixelX;
        layer.PageY = Map.TacPixelY;
        layer.Copy = (!ZoomCopy.empty()) ? &ZoomCopy[0] : nullptr;
        if (!Show_Video_Layer(layer)) {
            Hide_Video_Layer();
            IsZoomRedraw = true;
        }
    }
    IsZoomLayerPending = false;
#endif
}

/*
** Has to be called when something else than the map gets shown.
*/
void DisplayClass::Hide_Zoom_Layer(void)
{
#ifdef SDL3_BUILD
    IsZoomLayerPending = false;
    Hide_Video_Layer();
#endif
}

/*
** Moves the map up or down with the rest of the picture while the screen shakes.
*/
void DisplayClass::Shift_Zoom_Layer(int y)
{
#ifdef SDL3_BUILD
    Shift_Video_Layer(y);
#endif
}

/*
** Scales the zoomed map to the hidden page.
*/
void DisplayClass::End_Zoomed_Draw(void)
{
    if (ZoomOldPage == NULL) {
        return;
    }
    Set_Logic_Page(ZoomOldPage);
    ZoomOldPage = NULL;

#ifdef SDL3_BUILD
    if (Copy_Zoomed_Map()) {
        IsZoomLayerPending = true;
        return;
    }
    Hide_Video_Layer();
#endif

    if (LogicPage->Lock_CPU()) {
        int width = min(TacScreenWidth, LogicPage->Get_Width() - TacPixelX);
        int height = min(TacScreenHeight, LogicPage->Get_Height() - TacPixelY);
        int source_stride = ZoomPage.Get_Width() + ZoomPage.Get_XAdd() + ZoomPage.Get_Pitch();
        int dest_stride = LogicPage->Get_Width() + LogicPage->Get_XAdd() + LogicPage->Get_Pitch();

        GpuRender_SyncToCPU(&ZoomPage);
        ZoomScaler.Set_Palette(InGamePalette);
        ZoomScaler.Scale((unsigned char const*)ZoomPage.Get_Offset() + TacPixelY * source_stride + TacPixelX,
                         Lepton_To_Pixel(TacLeptonWidth),
                         Lepton_To_Pixel(TacLeptonHeight),
                         source_stride,
                         (unsigned char*)LogicPage->Get_Offset() + TacPixelY * dest_stride + TacPixelX,
                         width,
                         height,
                         dest_stride);
        LogicPage->Unlock_CPU();
    }
}

#endif
