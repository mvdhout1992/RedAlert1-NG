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

/***************************************************************************
 **   C O N F I D E N T I A L --- W E S T W O O D   A S S O C I A T E S   **
 ***************************************************************************
 *                                                                         *
 *                 Project Name : Westwood Win32 Library                   *
 *                                                                         *
 *                    File Name : DDRAW.CPP                                *
 *                                                                         *
 *                   Programmer : Philip W. Gorrow                         *
 *                                                                         *
 *                   Start Date : October 10, 1995                         *
 *                                                                         *
 *                  Last Update : October 10, 1995   []                    *
 *                                                                         *
 *-------------------------------------------------------------------------*
 * Functions:                                                              *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

/*=========================================================================*/
/* The following PRIVATE functions are in this file:                       */
/*=========================================================================*/

/*= = = = = = = = = = = = = = = = = = = = = = = = = = = = = = = = = = = = =*/

#include "gbuffer.h"
#include "palette.h"
#include "video.h"
#include "wwkeyboard.h"
#include "wwmouse.h"
#include "settings.h"
#include "debugstring.h"
#include "gpurender.h"
#include "gpurender_sdl3.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

extern WWKeyboardClass* Keyboard;
static SDL_Window* window;
static SDL_Renderer* renderer;
static SDL_Palette* palette;
static SDL_PixelFormat pixel_format;
static SDL_ScaleMode scale_mode = SDL_SCALEMODE_NEAREST;
static bool palette_textures; // Can the graphics card look up the colors of the palette?
static bool gpu_renderer;     // The GPU renderer backend owns the 32-bit game surfaces.
static SDL_FRect render_dst;
static void Release_Video_Layer();

static struct
{
    int GameW;
    int GameH;
    bool Clip;
    float ScaleX{1.0f};
    float ScaleY{1.0f};
    void* Raw;
    int W;
    int H;
    int HotX;
    int HotY;
    float X;
    float Y;
    SDL_Cursor* Pending;
    SDL_Cursor* Current;
    SDL_Surface* Surface;
} hwcursor;

#define ARRAY_SIZE(x) int(sizeof(x) / sizeof(x[0]))
static SDL_PixelFormat SettingsPixelFormat()
{
    /*
    ** Known good RGB formats for both the surface and texture. The names are the ones used by SDL2 so that existing
    ** configuration files keep working.
    */
    static struct
    {
        SDL_PixelFormat format;
        std::string name;
    } formats[] = {
        {SDL_PIXELFORMAT_ARGB8888, "ARGB8888"},
        {SDL_PIXELFORMAT_RGBA8888, "RGBA8888"},
        {SDL_PIXELFORMAT_ABGR8888, "ABGR8888"},
        {SDL_PIXELFORMAT_BGRA8888, "BGRA8888"},
        {SDL_PIXELFORMAT_RGB24, "RGB24"},
        {SDL_PIXELFORMAT_BGR24, "BGR24"},
        {SDL_PIXELFORMAT_XRGB8888, "RGB888"},
        {SDL_PIXELFORMAT_XBGR8888, "BGR888"},
        {SDL_PIXELFORMAT_XRGB1555, "RGB555"},
        {SDL_PIXELFORMAT_XBGR1555, "BGR555"},
        {SDL_PIXELFORMAT_RGB565, "RGB565"},
        {SDL_PIXELFORMAT_BGR565, "BGR565"},
    };

    std::string str = Settings.Video.PixelFormat;

    for (auto& c : str) {
        c = toupper(c);
    }

    for (int i = 0; i < ARRAY_SIZE(formats); i++) {
        if (str.compare(formats[i].name) == 0) {
            return formats[i].format;
        }
    }

    return SDL_PIXELFORMAT_UNKNOWN;
}

/*
** Only packed RGB formats of 16 to 32 bits can be used for the window surface. Renderers can also list palette, YUV, 10 bit
** and floating point formats.
*/
static bool Is_Usable_Pixel_Format(SDL_PixelFormat format)
{
    return !SDL_ISPIXELFORMAT_FOURCC(format) && !SDL_ISPIXELFORMAT_INDEXED(format) && !SDL_ISPIXELFORMAT_FLOAT(format)
           && !SDL_ISPIXELFORMAT_10BIT(format) && SDL_BITSPERPIXEL(format) >= 15 && SDL_BYTESPERPIXEL(format) <= 4;
}

static SDL_ScaleMode SettingsScaleMode()
{
    std::string str = Settings.Video.Scaler;

    for (auto& c : str) {
        c = tolower(c);
    }

    if (str == "linear" || str == "best" || str == "1" || str == "2") {
        return SDL_SCALEMODE_LINEAR;
    }

    /*
    ** Sharp like nearest, but every pixel gets the same size when the scale isn't a whole number.
    */
    if (str == "pixelart") {
        return SDL_SCALEMODE_PIXELART;
    }

    if (str != "nearest" && str != "0") {
        DBG_WARN("  scaler '%s' is unsupported", Settings.Video.Scaler.c_str());
    }

    return SDL_SCALEMODE_NEAREST;
}

/*
** Switches to the configured fullscreen mode, or to the desktop mode if there is no usable one.
*/
static bool Enter_Fullscreen()
{
    SDL_DisplayMode mode;
    bool exclusive =
        Settings.Video.Width != 0 && Settings.Video.Height != 0
        && SDL_GetClosestFullscreenDisplayMode(
            SDL_GetDisplayForWindow(window), Settings.Video.Width, Settings.Video.Height, 0.0f, false, &mode);

    SDL_SetWindowFullscreenMode(window, exclusive ? &mode : nullptr);
    bool result = SDL_SetWindowFullscreen(window, true);

    /*
    ** Window changes are asynchronous and the caller needs the final size.
    */
    SDL_SyncWindow(window);
    return result;
}

static void Update_HWCursor();

static void Update_HWCursor_Settings()
{
    /*
    ** Update mouse scaling settings.
    */
    int win_w, win_h;
    SDL_GetRenderOutputSize(renderer, &win_w, &win_h);
    hwcursor.ScaleX = win_w / (float)hwcursor.GameW;
    hwcursor.ScaleY = win_h / (float)hwcursor.GameH;

    /*
    ** Update screen boxing settings.
    */
    float ar = (float)hwcursor.GameW / hwcursor.GameH;
    if (Settings.Video.Boxing) {
        size_t colonPos = Settings.Video.BoxingAspectRatio.find(":");
        std::string arW;
        std::string arH;

        /*
        ** If we don't have a valid string for aspect ratio, default back to 4:3.
        */
        if (colonPos == std::string::npos) {
            arW = "4";
            arH = "3";
        } else {
            size_t arLen = Settings.Video.BoxingAspectRatio.length();
            arW = Settings.Video.BoxingAspectRatio.substr(0, colonPos);
            arH = Settings.Video.BoxingAspectRatio.substr(colonPos + 1, arLen - colonPos);
        }

        ar = std::stof(arW) / std::stof(arH);

        /*
        ** The setting is the shape of the original 320x200 screen. Other game sizes keep the same pixel shape.
        */
        ar *= ((float)hwcursor.GameW / hwcursor.GameH) / (320.0f / 200.0f);

        render_dst.w = win_w;
        render_dst.h = render_dst.w / ar;
        if (render_dst.h > win_h) {
            render_dst.h = win_h;
            render_dst.w = render_dst.h * ar;
        }
        render_dst.x = (win_w - render_dst.w) / 2;
        render_dst.y = (win_h - render_dst.h) / 2;
    } else {
        render_dst.w = win_w;
        render_dst.h = win_h;
        render_dst.x = 0;
        render_dst.y = 0;
    }

    /*
    ** Ensure cursor clip is in the desired state.
    */
    Set_Video_Cursor_Clip(hwcursor.Clip);

    /*
    ** Update visible cursor scaling.
    */
    Update_HWCursor();
}

class SurfaceMonitorClassDummy : public SurfaceMonitorClass
{

public:
    SurfaceMonitorClassDummy()
    {
    }

    virtual void Restore_Surfaces()
    {
    }

    virtual void Set_Surface_Focus(bool in_focus)
    {
    }

    virtual void Release()
    {
    }
};

SurfaceMonitorClassDummy AllSurfacesDummy;           // List of all direct draw surfaces
SurfaceMonitorClass& AllSurfaces = AllSurfacesDummy; // List of all direct draw surfaces

/***********************************************************************************************
 * Set_Video_Mode -- Initializes Direct Draw and sets the required Video Mode                  *
 *                                                                                             *
 * INPUT:           int width           - the width of the video mode in pixels                *
 *                  int height          - the height of the video mode in pixels               *
 *                  int bits_per_pixel  - the number of bits per pixel the video mode supports *
 *                                                                                             *
 * OUTPUT:     none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/26/1995 PWG : Created.                                                                 *
 *=============================================================================================*/
bool Set_Video_Mode(int w, int h, int bits_per_pixel)
{
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        DBG_ERROR("SDL_Init failed: %s", SDL_GetError());
        return false;
    }
    SDL_HideCursor();

    int win_w = w;
    int win_h = h;
    SDL_PixelFormat requested_pixel_format = SettingsPixelFormat();

    if (!Settings.Video.Windowed) {
        /*
        ** Native fullscreen if no proper width and height set.
        */
        if (Settings.Video.Width < w || Settings.Video.Height < h) {
            Settings.Video.Width = 0;
            Settings.Video.Height = 0;
        } else {
            win_w = Settings.Video.Width;
            win_h = Settings.Video.Height;
        }
    } else if (Settings.Video.WindowWidth > w || Settings.Video.WindowHeight > h) {
        win_w = Settings.Video.WindowWidth;
        win_h = Settings.Video.WindowHeight;
    } else {
        Settings.Video.WindowWidth = win_w;
        Settings.Video.WindowHeight = win_h;
    }

    SDL_WindowFlags win_flags = 0;
    if (Settings.Startup.Minimized) {
        /*
        ** Without the hint the window takes the focus from the active application before it is minimized.
        */
        SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
        win_flags |= SDL_WINDOW_MINIMIZED;
    }

    window = SDL_CreateWindow("Vanilla Conquer", win_w, win_h, win_flags);
    if (window == nullptr) {
        DBG_ERROR("SDL_CreateWindow failed: %s", SDL_GetError());
        Reset_Video_Mode();
        return false;
    }

    if (!Settings.Video.Windowed && !Enter_Fullscreen()) {
        DBG_WARN("SDL_SetWindowFullscreen failed: %s", SDL_GetError());
    }

    SDL_GetWindowSize(window, &win_w, &win_h);
    DBG_INFO("Created SDL3 %s window in %dx%d", (Settings.Video.Windowed ? "windowed" : "fullscreen"), win_w, win_h);

    pixel_format = SDL_GetWindowPixelFormat(window);
    if (pixel_format == SDL_PIXELFORMAT_UNKNOWN || SDL_BITSPERPIXEL(pixel_format) < 16) {
        DBG_ERROR("SDL3 window pixel format unsupported: %s (%d bpp)",
                  SDL_GetPixelFormatName(pixel_format),
                  SDL_BITSPERPIXEL(pixel_format));
        Reset_Video_Mode();
        return false;
    }

    DBG_INFO("  pixel format: %s (%d bpp)", SDL_GetPixelFormatName(pixel_format), SDL_BITSPERPIXEL(pixel_format));

    DBG_INFO("SDL3 drivers available: (user preference '%s')", Settings.Video.Driver.c_str());
    bool prefer_gpu =
        Settings.Video.Driver.empty() || Settings.Video.Driver == "default" || Settings.Video.Driver == "gpu";
    const char* renderer_name = prefer_gpu ? "gpu" : nullptr;
    for (int i = 0; i < SDL_GetNumRenderDrivers(); i++) {
        const char* name = SDL_GetRenderDriver(i);
        bool selected = Settings.Video.Driver.compare(name) == 0;
        if (selected) {
            renderer_name = name;
        }

        DBG_INFO(" %s%s%s",
                 name,
                 (selected ? " (selected)" : ""),
                 (prefer_gpu && strcmp(name, "gpu") == 0 && !selected ? " (GPU rendering preferred)" : ""));
    }

    renderer = SDL_CreateRenderer(window, renderer_name);
    if (renderer == nullptr && prefer_gpu && Settings.Video.Driver != "gpu") {
        const char* fallback = Settings.Video.Driver == "default" ? nullptr : Settings.Video.Driver.c_str();
        DBG_WARN("SDL_CreateRenderer(\"gpu\") failed: %s, falling back", SDL_GetError());
        renderer = SDL_CreateRenderer(window, fallback);
    }
    if (renderer == nullptr) {
        DBG_ERROR("SDL_CreateRenderer failed: %s", SDL_GetError());
        Reset_Video_Mode();
        return false;
    }

    const char* driver_name = SDL_GetRendererName(renderer);
    DBG_INFO("Initialized SDL3 driver '%s'", driver_name);
    gpu_renderer = driver_name != nullptr && strcmp(driver_name, "gpu") == 0 && GpuSDL3_Init(renderer, w, h);
    if (gpu_renderer) {
        DBG_INFO("  using the 32-bit GPU renderer");
    }

    /*
    ** Pick the first usable pixel format or the user requested one.
    */
    const SDL_PixelFormat* texture_formats = (const SDL_PixelFormat*)SDL_GetPointerProperty(
        SDL_GetRendererProperties(renderer), SDL_PROP_RENDERER_TEXTURE_FORMATS_POINTER, nullptr);

    DBG_INFO("  texture formats supported: (user preference '%s')", SDL_GetPixelFormatName(requested_pixel_format));

    pixel_format = SDL_PIXELFORMAT_UNKNOWN;
    palette_textures = false;
    for (int i = 0; texture_formats != nullptr && texture_formats[i] != SDL_PIXELFORMAT_UNKNOWN; i++) {
        if (Is_Usable_Pixel_Format(texture_formats[i])
            && (pixel_format == SDL_PIXELFORMAT_UNKNOWN || texture_formats[i] == requested_pixel_format)) {
            pixel_format = texture_formats[i];
        }
        if (texture_formats[i] == SDL_PIXELFORMAT_INDEX8) {
            palette_textures = true;
        }

        DBG_INFO("    %s", SDL_GetPixelFormatName(texture_formats[i]));
    }

    if (pixel_format == SDL_PIXELFORMAT_UNKNOWN) {
        DBG_ERROR("SDL3 renderer has no usable texture format");
        Reset_Video_Mode();
        return false;
    }

    DBG_INFO("  selected texture format: %s", SDL_GetPixelFormatName(pixel_format));

    /*
    ** Set requested scaling algorithm.
    */
    scale_mode = SettingsScaleMode();

    if (palette == nullptr) {
        palette = SDL_CreatePalette(256);
    }

    /*
    ** Set mouse scaling options.
    */
    hwcursor.GameW = w;
    hwcursor.GameH = h;
    hwcursor.X = w / 2;
    hwcursor.Y = h / 2;
    Update_HWCursor_Settings();

    /*
    ** Init gamepad.
    */
    if (Settings.Mouse.ControllerEnabled) {
        SDL_Init(SDL_INIT_GAMEPAD);
        Keyboard->Open_Controller();
    }

    return true;
}

void Toggle_Video_Fullscreen()
{
    Settings.Video.Windowed = !Settings.Video.Windowed;

    if (!Settings.Video.Windowed) {
        Enter_Fullscreen();
    } else {
        SDL_SetWindowFullscreen(window, false);
        SDL_SyncWindow(window);
        SDL_SetWindowSize(window, Settings.Video.WindowWidth, Settings.Video.WindowHeight);
        SDL_SyncWindow(window);
    }

    Update_HWCursor_Settings();
}

void Get_Video_Scale(float& x, float& y)
{
    x = hwcursor.ScaleX;
    y = hwcursor.ScaleY;
}

void Set_Video_Cursor_Clip(bool clipped)
{
    hwcursor.Clip = clipped;

    if (window) {
        bool relative;

        if (Settings.Video.Windowed) {
            SDL_SetWindowMouseGrab(window, hwcursor.Clip);
            relative = SDL_SetWindowRelativeMouseMode(
                window, Settings.Mouse.ControllerEnabled || (Settings.Mouse.RawInput && hwcursor.Clip));

            /*
            ** When grabbing with raw input, move in-game cursor where the real cursor was and vice versa.
            */
            if (Settings.Mouse.RawInput) {
                if (hwcursor.Clip) {
                    float x, y;
                    SDL_GetMouseState(&x, &y);
                    hwcursor.X = x / hwcursor.ScaleX;
                    hwcursor.Y = y / hwcursor.ScaleY;
                } else {
                    SDL_WarpMouseInWindow(window, hwcursor.X * hwcursor.ScaleX, hwcursor.Y * hwcursor.ScaleY);
                }
            }
        } else {
            SDL_SetWindowMouseGrab(window, true);
            relative = SDL_SetWindowRelativeMouseMode(window, Settings.Mouse.RawInput);
        }

        if (!relative) {
            DBG_ERROR("Raw input not supported, disabling.");
            Settings.Mouse.RawInput = false;
        }
    }
}

void Move_Video_Mouse(float xrel, float yrel)
{
    if (Keyboard->Is_Gamepad_Active() || hwcursor.Clip || !Settings.Video.Windowed) {
        hwcursor.X += xrel * (Settings.Mouse.Sensitivity / 100.0f);
        hwcursor.Y += yrel * (Settings.Mouse.Sensitivity / 100.0f);
    }

    if (hwcursor.X >= hwcursor.GameW) {
        hwcursor.X = hwcursor.GameW - 1;
    } else if (hwcursor.X < 0) {
        hwcursor.X = 0;
    }

    if (hwcursor.Y >= hwcursor.GameH) {
        hwcursor.Y = hwcursor.GameH - 1;
    } else if (hwcursor.Y < 0) {
        hwcursor.Y = 0;
    }
}

void Get_Video_Mouse(int& x, int& y)
{
    /*
    ** The mouse is never over a minimized window. SDL would report the last known position, which starts out in the top
    ** left corner and scrolls the map.
    */
    if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) {
        x = hwcursor.GameW / 2;
        y = hwcursor.GameH / 2;
        return;
    }

    if (Keyboard->Is_Gamepad_Active() || (Settings.Mouse.RawInput && (hwcursor.Clip || !Settings.Video.Windowed))) {
        x = hwcursor.X;
        y = hwcursor.Y;
    } else {
        float scale_x, scale_y;
        float mouse_x, mouse_y;
        Get_Video_Scale(scale_x, scale_y);
        SDL_GetMouseState(&mouse_x, &mouse_y);
        x = mouse_x / scale_x;
        y = mouse_y / scale_y;
    }

    /*
    ** Without the focus the last known position can be at the edge of the screen, which would keep scrolling the map.
    */
    if (!(SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS)) {
        x = std::max(1, std::min(x, hwcursor.GameW - 2));
        y = std::max(1, std::min(y, hwcursor.GameH - 2));
    }
}

/***********************************************************************************************
 * Reset_Video_Mode -- Resets video mode and deletes Direct Draw Object                        *
 *                                                                                             *
 * INPUT:		none                                                                            *
 *                                                                                             *
 * OUTPUT:     none                                                                            *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/26/1995 PWG : Created.                                                                 *
 *=============================================================================================*/
void Reset_Video_Mode(void)
{
    if (hwcursor.Pending) {
        SDL_DestroyCursor(hwcursor.Pending);
        hwcursor.Pending = nullptr;
    }

    if (hwcursor.Current) {
        SDL_DestroyCursor(hwcursor.Current);
        hwcursor.Current = nullptr;
    }

    if (hwcursor.Surface) {
        SDL_DestroySurface(hwcursor.Surface);
        hwcursor.Surface = nullptr;
    }

    Release_Video_Layer();
    if (gpu_renderer) {
        GpuSDL3_Shutdown();
        gpu_renderer = false;
    }
    SDL_DestroyRenderer(renderer);
    renderer = nullptr;

    SDL_DestroyPalette(palette);
    palette = nullptr;

    SDL_DestroyWindow(window);
    window = nullptr;

    Keyboard->Close_Controller();
}

static void Update_HWCursor()
{
    float scale_x = 1.0f;
    float scale_y = 1.0f;
    int scaled_w = hwcursor.W;
    int scaled_h = hwcursor.H;

    /*
    ** Pre-scale cursor *only* if we are not emulating a hw cursor.
    */
    if (Settings.Video.HardwareCursor) {
        scale_x = hwcursor.ScaleX;
        scale_y = hwcursor.ScaleY;
        scaled_w *= scale_x;
        scaled_h *= scale_y;
    }

    /*
    ** Allocate or reallocate surface if it has the wrong size.
    */
    if (hwcursor.Surface == nullptr || hwcursor.Surface->w != scaled_w || hwcursor.Surface->h != scaled_h) {
        if (hwcursor.Surface) {
            SDL_DestroySurface(hwcursor.Surface);
        }

        /*
        ** Real HW cursor needs to be scaled up. Emulated can use original cursor data.
        */
        if (Settings.Video.HardwareCursor) {
            hwcursor.Surface = SDL_CreateSurface(scaled_w, scaled_h, SDL_PIXELFORMAT_INDEX8);
        } else {
            hwcursor.Surface =
                SDL_CreateSurfaceFrom(hwcursor.W, hwcursor.H, SDL_PIXELFORMAT_INDEX8, hwcursor.Raw, hwcursor.W);
        }

        SDL_SetSurfacePalette(hwcursor.Surface, palette);
        SDL_SetSurfaceColorKey(hwcursor.Surface, true, 0);
    }

    /*
    ** Prepare HW cursor by scaling up and creating the SDL version.
    */
    if (Settings.Video.HardwareCursor) {
        uint8_t* src = (uint8_t*)hwcursor.Raw;
        uint8_t* dst = (uint8_t*)hwcursor.Surface->pixels;
        int src_pitch = hwcursor.W;
        int dst_pitch = hwcursor.Surface->pitch;

        for (int y = 0; y < scaled_h; y++) {
            for (int x = 0; x < scaled_w; x++) {
                dst[dst_pitch * y + x] = src[src_pitch * (int)(y / scale_y) + (int)(x / scale_x)];
            }
        }

        if (hwcursor.Pending) {
            SDL_DestroyCursor(hwcursor.Pending);
        }

        /*
        ** Queue new cursor to be set during frame flip.
        */
        hwcursor.Pending =
            SDL_CreateColorCursor(hwcursor.Surface, hwcursor.HotX * hwcursor.ScaleX, hwcursor.HotY * hwcursor.ScaleY);
    }
}

void Set_Video_Cursor(void* cursor, int w, int h, int hotx, int hoty)
{
    hwcursor.Raw = cursor;
    hwcursor.W = w;
    hwcursor.H = h;
    hwcursor.HotX = hotx;
    hwcursor.HotY = hoty;

    Update_HWCursor();
}

/***********************************************************************************************
 * Get_Free_Video_Memory -- returns amount of free video memory                                *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Nothing                                                                           *
 *                                                                                             *
 * OUTPUT:   bytes of available video RAM                                                      *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    11/29/95 12:52PM ST : Created                                                            *
 *=============================================================================================*/
unsigned int Get_Free_Video_Memory(void)
{
    return 1000000000;
}

/***********************************************************************************************
 * Get_Video_Hardware_Caps -- returns bitmask of direct draw video hardware support            *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Nothing                                                                           *
 *                                                                                             *
 * OUTPUT:   hardware flags                                                                    *
 *                                                                                             *
 * WARNINGS: Must call Set_Video_Mode 1st to create the direct draw object                     *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    1/12/96 9:14AM ST : Created                                                              *
 *=============================================================================================*/
unsigned Get_Video_Hardware_Capabilities(void)
{
    return VIDEO_BLITTER;
}

/***********************************************************************************************
 * Wait_Vert_Blank -- Waits for the start (leading edge) of a vertical blank                   *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *=============================================================================================*/
void Wait_Vert_Blank(void)
{
}

/***********************************************************************************************
 * Set_Palette -- set a direct draw palette                                                    *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    ptr to 768 rgb palette bytes                                                      *
 *                                                                                             *
 * OUTPUT:   Nothing                                                                           *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    10/11/95 3:33PM ST : Created                                                             *
 *=============================================================================================*/
void Set_DD_Palette(void* rpalette)
{
    SDL_Color colors[256];

    unsigned char* rcolors = (unsigned char*)rpalette;
    for (int i = 0; i < 256; i++) {
        colors[i].r = (unsigned char)rcolors[i * 3] << 2;
        colors[i].g = (unsigned char)rcolors[i * 3 + 1] << 2;
        colors[i].b = (unsigned char)rcolors[i * 3 + 2] << 2;
        colors[i].a = 0xFF;
    }

    /*
    ** First color is transparent. This needs to be set so that hardware cursor has transparent
    ** surroundings when converting from 8-bit to 32-bit.
    */
    colors[0].a = 0;

    SDL_SetPaletteColors(palette, colors, 0, 256);

    if (gpu_renderer) {
        GpuSDL3_UpdatePalette(rcolors);
    }

    /*
    ** Cursor needs to be updated when palette changes.
    */
    Update_HWCursor();
}

/***********************************************************************************************
 * Wait_Blit -- waits for the DirectDraw blitter to become idle                                *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Nothing                                                                           *
 *                                                                                             *
 * OUTPUT:   Nothing                                                                           *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07-25-95 03:53pm ST : Created                                                             *
 *=============================================================================================*/

void Wait_Blit(void)
{
}

/***********************************************************************************************
 * SMC::SurfaceMonitorClass -- constructor for surface monitor class                           *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Nothing                                                                           *
 *                                                                                             *
 * OUTPUT:   Nothing                                                                           *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    11/3/95 3:23PM ST : Created                                                              *
 *=============================================================================================*/

SurfaceMonitorClass::SurfaceMonitorClass()
{
    SurfacesRestored = false;
}

/*
** The layer, see VideoLayerType. It is drawn over the frame, so whatever the game drew over the copy of the picture is
** drawn once more over the layer. That part is the overlay.
*/
class VideoLayerSDL3
{
public:
    bool Show(const VideoLayerType& layer)
    {
        if (!Is_Supported() || layer.PictureWidth <= 0 || layer.PictureHeight <= 0 || layer.Area.Width <= 0
            || layer.Area.Height <= 0) {
            return false;
        }

        /*
        ** The last row and column are repeated, because the card also uses the pixels next to the picture.
        */
        int width = layer.PictureWidth + 2;
        int height = layer.PictureHeight + 2;
        if (!Fit_Texture(picture, SDL_PIXELFORMAT_INDEX8, SDL_TEXTUREACCESS_STREAMING, width, height)
            || !Fit_Texture(
                overlay, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, layer.Area.Width, layer.Area.Height)) {
            return Fail();
        }

        SDL_Rect rect = {0, 0, width, height};
        void* pixels;
        int pitch;
        if (!SDL_SetTexturePalette(picture, palette) || !SDL_LockTexture(picture, &rect, &pixels, &pitch)) {
            return Fail();
        }
        for (int y = 0; y < height; y++) {
            const unsigned char* source = layer.Picture + std::min(y, layer.PictureHeight - 1) * layer.PicturePitch;
            unsigned char* dest = (unsigned char*)pixels + y * pitch;
            memcpy(dest, source, layer.PictureWidth);
            dest[layer.PictureWidth] = dest[layer.PictureWidth + 1] = source[layer.PictureWidth - 1];
        }
        SDL_UnlockTexture(picture);

        pictureWidth = layer.PictureWidth;
        pictureHeight = (float)layer.PictureWidth * layer.Area.Height / layer.Area.Width;
        area = layer.Area;
        copy.assign(layer.Copy, layer.Copy + (size_t)area.Width * area.Height);
        shift = 0;
        shown = true;
        return true;
    }

    void Hide()
    {
        shown = false;
    }

    void Shift(int y)
    {
        shift = y;
    }

    bool Is_Supported() const
    {
        /*
        ** Without this SDL would convert the picture for every change of the palette. The game scales it faster by
        ** itself then.
        */
        return renderer != nullptr && !failed && palette_textures;
    }

    bool Is_Shown() const
    {
        return shown && !failed;
    }

    /*
    ** Draws the layer on the frame, which was drawn before.
    */
    void Render(SDL_Surface* frame)
    {
        if (!shown || area.X < 0 || area.Y + shift < 0 || area.X + area.Width > frame->w || !Update_Overlay(frame)) {
            return;
        }

        float scale_x = render_dst.w / frame->w;
        float scale_y = render_dst.h / frame->h;
        SDL_FRect dest = {render_dst.x + area.X * scale_x,
                          render_dst.y + (area.Y + shift) * scale_y,
                          area.Width * scale_x,
                          area.Height * scale_y};
        SDL_FRect source = {0.0f, 0.0f, pictureWidth, pictureHeight};
        SDL_Texture* texture = picture;

        SDL_Rect clip = {(int)render_dst.x, (int)render_dst.y, (int)ceilf(render_dst.w), (int)ceilf(render_dst.h)};
        float scale = dest.w / source.w;

        if (scale < 0.5f && Reduce()) {
            /*
            ** Mixing two pixels in each direction would skip some of them, so start from half the size.
            */
            texture = half;
            source.w /= 2;
            source.h /= 2;
        }
        SDL_SetTextureScaleMode(texture, scale > 1.0f ? SDL_SCALEMODE_PIXELART : SDL_SCALEMODE_LINEAR);
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
        SDL_SetRenderClipRect(renderer, &clip);
        SDL_RenderTexture(renderer, texture, &source, &dest);

        SDL_SetTextureScaleMode(overlay, scale_mode);
        SDL_SetTextureBlendMode(overlay, SDL_BLENDMODE_BLEND);
        for (const SDL_Rect& part : parts) {
            SDL_FRect from = {(float)part.x, (float)part.y, (float)part.w, (float)part.h};
            SDL_FRect to = {dest.x + part.x * scale_x, dest.y + part.y * scale_y, part.w * scale_x, part.h * scale_y};
            SDL_RenderTexture(renderer, overlay, &from, &to);
        }
        SDL_SetRenderClipRect(renderer, nullptr);
    }

    /*
    ** Draws the mouse if there is no hardware cursor.
    */
    void Render_Cursor(float scale_x, float scale_y)
    {
        if (Settings.Video.HardwareCursor || Get_Mouse_State() || hwcursor.Surface == nullptr) {
            return;
        }
        int width = hwcursor.Surface->w;
        int height = hwcursor.Surface->h;
        void* data;
        int pitch;
        if (!Fit_Texture(cursor, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, width, height)
            || !SDL_LockTexture(cursor, nullptr, &data, &pitch)) {
            return;
        }
        for (int y = 0; y < height; y++) {
            const unsigned char* row = (const unsigned char*)hwcursor.Surface->pixels + y * hwcursor.Surface->pitch;
            Uint32* dest = (Uint32*)((char*)data + y * pitch);
            for (int x = 0; x < width; x++) {
                const SDL_Color& color = palette->colors[row[x]];
                dest[x] = row[x] == 0 ? 0 : 0xFF000000 | ((Uint32)color.r << 16) | ((Uint32)color.g << 8) | color.b;
            }
        }
        SDL_UnlockTexture(cursor);

        int x, y;
        Get_Video_Mouse(x, y);
        SDL_FRect dest = {render_dst.x + (x - hwcursor.HotX) * scale_x,
                          render_dst.y + (y - hwcursor.HotY) * scale_y,
                          width * scale_x,
                          height * scale_y};
        SDL_SetTextureScaleMode(cursor, scale_mode);

        /*
        ** Scaling mixes the edge with the transparent pixels around it. Those are all zero, so this keeps the edge from
        ** getting darker.
        */
        SDL_SetTextureBlendMode(cursor, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
        SDL_RenderTexture(renderer, cursor, nullptr, &dest);
    }

    /*
    ** Has to be called before the renderer goes away.
    */
    void Release()
    {
        SDL_DestroyTexture(picture);
        SDL_DestroyTexture(overlay);
        SDL_DestroyTexture(half);
        SDL_DestroyTexture(cursor);
        picture = overlay = half = cursor = nullptr;
        shown = false;
        failed = false;
    }

private:
    enum
    {
        BAND_HEIGHT = 32, // The overlay is updated in bands, since it often is only at the top or the bottom.
        RUN = 4           // Number of pixels that are compared at once.
    };

    bool Fail()
    {
        DBG_WARN("Can't scale the map with the graphics card: %s", SDL_GetError());
        failed = true;
        shown = false;
        return false;
    }

    /*
    ** Makes sure that a texture is large enough. The overlay needs its exact size, the others may be larger.
    */
    bool Fit_Texture(SDL_Texture*& texture, SDL_PixelFormat format, SDL_TextureAccess access, int width, int height)
    {
        bool exact = &texture == &overlay || &texture == &cursor;
        if (texture != nullptr
            && (exact ? texture->w == width && texture->h == height : texture->w >= width && texture->h >= height)) {
            return true;
        }
        if (!exact) {
            width = (width + 255) & ~255;
            height = (height + 255) & ~255;
            if (texture != nullptr) {
                width = std::max(width, texture->w);
                height = std::max(height, texture->h);
            }
        }
        SDL_DestroyTexture(texture);
        texture = SDL_CreateTexture(renderer, format, access, width, height);
        return texture != nullptr;
    }

    /*
    ** Draws the picture at half its size.
    */
    bool Reduce()
    {
        int width = ((int)pictureWidth + 1) / 2 + 1;
        int height = ((int)ceilf(pictureHeight) + 1) / 2 + 1;
        width = std::min(width, ((int)picture->w) / 2);
        height = std::min(height, ((int)picture->h) / 2);
        if (!Fit_Texture(half, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, width, height)
            || !SDL_SetRenderTarget(renderer, half)) {
            return false;
        }
        SDL_FRect source = {0.0f, 0.0f, width * 2.0f, height * 2.0f};
        SDL_FRect dest = {0.0f, 0.0f, (float)width, (float)height};
        SDL_SetTextureScaleMode(picture, SDL_SCALEMODE_LINEAR);
        SDL_SetTextureBlendMode(picture, SDL_BLENDMODE_NONE);
        SDL_RenderTexture(renderer, picture, &source, &dest);
        SDL_SetRenderTarget(renderer, nullptr);
        return true;
    }

    static bool Is_Same(const unsigned char* a, const unsigned char* b)
    {
        unsigned x, y;
        memcpy(&x, a, sizeof(x));
        memcpy(&y, b, sizeof(y));
        return x == y;
    }

    /*
    ** Finds what was drawn over the copy of the picture and puts it in the overlay. A few pixels in a row have to be the
    ** same as in the copy to count as part of it, as single ones are the same by accident. Returns false if hardly
    ** anything of the copy is left, as in a menu or a movie.
    */
    bool Update_Overlay(SDL_Surface* frame)
    {
        parts.clear();
        int width = area.Width;
        int height = std::min(area.Height, frame->h - area.Y - shift);
        int runs = width / RUN; // The pixels after the last run belong to that run.
        int different = 0;
        if (runs == 0 || height <= 0) {
            return false;
        }

        const unsigned char* pixels = (const unsigned char*)frame->pixels + (area.Y + shift) * frame->pitch + area.X;
        const unsigned char* original = copy.data();

        Uint32 colors[256];
        for (int i = 0; i < 256; i++) {
            const SDL_Color& color = palette->colors[i];
            colors[i] = ((Uint32)color.r << 16) | ((Uint32)color.g << 8) | color.b;
        }

        for (int top = 0; top < height; top += BAND_HEIGHT) {
            int bottom = std::min(top + BAND_HEIGHT, height);
            int left = runs;
            int right = -1;
            int first = bottom;
            int last = -1;
            for (int y = top; y < bottom; y++) {
                const unsigned char* row = pixels + y * frame->pitch;
                const unsigned char* old = original + y * width;
                if (memcmp(row, old, width) == 0) {
                    continue;
                }
                first = std::min(first, y);
                last = y;
                for (int run = 0; run < runs; run++) {
                    if (!Is_Run_Same(row, old, run, runs, width)) {
                        left = std::min(left, run);
                        right = std::max(right, run);
                        different++;
                    }
                }
            }
            if (right < 0) {
                continue;
            }

            SDL_Rect part;
            part.x = left * RUN;
            part.y = first;
            part.w = (right == runs - 1 ? width : (right + 1) * RUN) - part.x;
            part.h = last - first + 1;

            void* data;
            int pitch;
            if (!SDL_LockTexture(overlay, &part, &data, &pitch)) {
                return false;
            }
            for (int y = 0; y < part.h; y++) {
                const unsigned char* row = pixels + (first + y) * frame->pitch;
                const unsigned char* old = original + (first + y) * width;
                Uint32* dest = (Uint32*)((char*)data + y * pitch);
                for (int run = left; run <= right; run++) {
                    Uint32 alpha = Is_Run_Same(row, old, run, runs, width) ? 0 : 0xFF000000;
                    int end = run == runs - 1 ? width : (run + 1) * RUN;
                    for (int x = run * RUN; x < end; x++) {
                        *dest++ = colors[row[x]] | alpha;
                    }
                }
            }
            SDL_UnlockTexture(overlay);
            parts.push_back(part);
        }
        return different < (runs * height) / 8 * 7;
    }

    static bool Is_Run_Same(const unsigned char* row, const unsigned char* old, int run, int runs, int width)
    {
        int x = run * RUN;
        return Is_Same(row + x, old + x) && (run < runs - 1 || memcmp(row + x, old + x, width - x) == 0);
    }

    SDL_Texture* picture = nullptr; // The picture in the colors of the game.
    SDL_Texture* overlay = nullptr; // What was drawn over it.
    SDL_Texture* half = nullptr;    // The picture at half its size.
    SDL_Texture* cursor = nullptr;
    float pictureWidth = 0;
    float pictureHeight = 0;
    Rect area;
    int shift = 0;
    bool shown = false;
    bool failed = false;
    std::vector<unsigned char> copy;
    std::vector<SDL_Rect> parts; // The parts of the overlay that are in use.
};

static VideoLayerSDL3 videoLayer;

bool Is_Video_Layer_Supported()
{
    return videoLayer.Is_Supported();
}

bool Show_Video_Layer(const VideoLayerType& layer)
{
    if (gpu_renderer && GpuSDL3_ZoomSupported() && layer.Page != nullptr) {
        videoLayer.Hide();
        return GpuSDL3_ZoomShowLayer(layer.Page,
                                     layer.PageX,
                                     layer.PageY,
                                     layer.PictureWidth,
                                     layer.PictureHeight,
                                     layer.Area.X,
                                     layer.Area.Y,
                                     layer.Area.Width,
                                     layer.Area.Height);
    }
    GpuSDL3_ZoomHideLayer();
    return videoLayer.Show(layer);
}

void Hide_Video_Layer()
{
    videoLayer.Hide();
    GpuSDL3_ZoomHideLayer();
}

void Shift_Video_Layer(int y)
{
    videoLayer.Shift(y);
    GpuSDL3_ZoomShiftLayer(y);
}

static void Release_Video_Layer()
{
    videoLayer.Release();
}

/*
** A screenshot is taken while a frame is drawn, since the renderer is the only place where the whole
** picture exists.
*/
static bool screenshotPending = false;
static bool screenshotSaved = false;
static std::string screenshotFile;

static bool Save_Screenshot()
{
    /*
    ** Only the picture of the game, without the black bars around it.
    */
    SDL_Rect const rect = {(int)render_dst.x, (int)render_dst.y, (int)render_dst.w, (int)render_dst.h};
    SDL_Surface* surface = SDL_RenderReadPixels(renderer, &rect);
    if (surface == nullptr) {
        return false;
    }
    bool const saved = SDL_SavePNG(surface, screenshotFile.c_str());
    SDL_DestroySurface(surface);
    if (!saved) {
        remove(screenshotFile.c_str());
    }
    return saved;
}

/*
** VideoSurfaceSDL3
*/
class VideoSurfaceSDL3;
static VideoSurfaceSDL3* frontSurface = nullptr;

class VideoSurfaceSDL3 : public VideoSurface
{
public:
    VideoSurfaceSDL3(int w, int h, GBC_Enum flags)
        : flags(flags)
        , windowSurface(nullptr)
        , texture(nullptr)
    {
        surface = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_INDEX8);
        SDL_SetSurfacePalette(surface, palette);

        if (flags & GBC_VISIBLE) {
            if (!gpu_renderer) {
                if (palette_textures) {
                    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_INDEX8, SDL_TEXTUREACCESS_STREAMING, w, h);
                    if (texture == nullptr || !SDL_SetTexturePalette(texture, palette)) {
                        SDL_DestroyTexture(texture);
                        texture = nullptr;
                        palette_textures = false;
                    }
                }
                if (texture == nullptr) {
                    windowSurface = SDL_CreateSurface(w, h, pixel_format);
                    texture = SDL_CreateTexture(renderer, pixel_format, SDL_TEXTUREACCESS_STREAMING, w, h);
                }

                /*
                ** The first palette entry is transparent for the cursor's sake, so don't blend the frame.
                */
                SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
                SDL_SetTextureScaleMode(texture, scale_mode);
            }
            frontSurface = this;
        }
    }

    virtual ~VideoSurfaceSDL3()
    {
        if (frontSurface == this) {
            frontSurface = nullptr;
        }

        SDL_DestroySurface(surface);

        if (texture) {
            SDL_DestroyTexture(texture);
        }

        if (windowSurface) {
            SDL_DestroySurface(windowSurface);
        }
    }

    virtual void* GetData() const
    {
        return surface->pixels;
    }
    virtual int GetPitch() const
    {
        return surface->pitch;
    }
    virtual bool IsAllocated() const
    {
        return false;
    }

    virtual void AddAttachedSurface(VideoSurface* surface)
    {
    }

    virtual bool IsReadyToBlit()
    {
        return true;
    }

    virtual bool LockWait()
    {
        return SDL_LockSurface(surface);
    }

    virtual bool Unlock()
    {
        SDL_UnlockSurface(surface);
        return true;
    }

    virtual void Blt(const Rect& destRect, VideoSurface* src, const Rect& srcRect, bool mask)
    {
        SDL_BlitSurface(((VideoSurfaceSDL3*)src)->surface, (SDL_Rect*)(&srcRect), surface, (SDL_Rect*)&destRect);
    }

    virtual void FillRect(const Rect& rect, unsigned char color)
    {
        SDL_Rect rectSDL = {rect.X, rect.Y, rect.Width + 1, rect.Height + 1};
        SDL_FillSurfaceRect(surface, &rectSDL, color);
    }

    void RenderSurface()
    {
        bool const screenshot = screenshotPending;
        screenshotPending = false;

        if (Settings.Video.HardwareCursor) {
            /*
            ** Swap cursor before a frame is drawn. This reduces flickering when it's done only once per frame.
            */
            if (hwcursor.Pending) {
                SDL_SetCursor(hwcursor.Pending);

                if (hwcursor.Current) {
                    SDL_DestroyCursor(hwcursor.Current);
                }

                hwcursor.Current = hwcursor.Pending;
                hwcursor.Pending = nullptr;
            }

            /*
            ** Update hardware cursor visibility.
            */
            if (Get_Mouse_State()) {
                SDL_HideCursor();
            } else {
                SDL_ShowCursor();
            }
        }

        if (gpu_renderer) {
            bool layer_visible = videoLayer.Is_Shown();
            if (layer_visible) {
                /*
                ** The CPU zoom overlay compares the frame that was drawn over the rough copy of the map. Make the
                ** CPU copy of the visible page current before the overlay is examined. The GPU zoom layer uses the
                ** page texture directly and does not need this readback.
                */
                GpuSDL3_SyncSurfaceToCPU(surface->pixels);
            }
            bool rendered = GpuSDL3_RenderFrame(surface->pixels, surface->w, surface->h, render_dst, scale_mode);
            if (rendered) {
                if (layer_visible) {
                    videoLayer.Render(surface);
                }
                if (GpuSDL3_ZoomIsShown()) {
                    if (!GpuSDL3_RenderZoomLayer(surface->pixels, render_dst, surface->w, surface->h, scale_mode)) {
                        GpuSDL3_ZoomHideLayer();
                    }
                }
            } else {
                SDL_SetRenderTarget(renderer, nullptr);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
                SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
                SDL_RenderClear(renderer);
            }
            if (!screenshot) {
                videoLayer.Render_Cursor(render_dst.w / surface->w, render_dst.h / surface->h);
            } else if (rendered) {
                screenshotSaved = Save_Screenshot();
            }
            SDL_RenderPresent(renderer);
            return;
        }

        if (windowSurface != nullptr) {
            SDL_BlitSurface(surface, NULL, windowSurface, NULL);
        }

        if (!Settings.Video.HardwareCursor && !screenshot && windowSurface != nullptr && !Get_Mouse_State()
            && hwcursor.Surface != nullptr) {
            /*
            ** Draw software emulated cursor. It is left out of a screenshot.
            */
            int x, y;
            SDL_Rect dst;

            Get_Video_Mouse(x, y);

            dst.x = x - hwcursor.HotX;
            dst.y = y - hwcursor.HotY;
            dst.w = hwcursor.Surface->w;
            dst.h = hwcursor.Surface->h;

            SDL_BlitSurface(hwcursor.Surface, nullptr, windowSurface, &dst);
        }

        /*
        ** The graphics card converts the colors if it can.
        */
        SDL_Surface* source = windowSurface != nullptr ? windowSurface : surface;
        SDL_UpdateTexture(texture, NULL, source->pixels, source->pitch);
        SDL_RenderClear(renderer);
        SDL_RenderTexture(renderer, texture, NULL, &render_dst);
        videoLayer.Render(surface);
        if (windowSurface == nullptr && !screenshot) {
            videoLayer.Render_Cursor(render_dst.w / surface->w, render_dst.h / surface->h);
        }
        if (screenshot) {
            screenshotSaved = Save_Screenshot();
        }
        SDL_RenderPresent(renderer);
    }

private:
    SDL_Surface* surface;
    SDL_Surface* windowSurface;
    SDL_Texture* texture;
    GBC_Enum flags;
};

void Video_Render_Frame()
{
    if (frontSurface) {
        frontSurface->RenderSurface();
    }
}

bool Save_Video_Screenshot(const char* file_name)
{
    if (renderer == nullptr || window == nullptr || frontSurface == nullptr || file_name == nullptr
        || file_name[0] == '\0') {
        return false;
    }
    /*
    ** A minimized or hidden window can have nothing to read.
    */
    if (SDL_GetWindowFlags(window) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)) {
        return false;
    }
    screenshotFile = file_name;
    screenshotSaved = false;
    screenshotPending = true;
    Video_Render_Frame();
    screenshotPending = false;
    return screenshotSaved;
}

/*
** Video
*/

Video::Video()
{
}

Video::~Video()
{
}

Video& Video::Shared()
{
    static Video video;
    return video;
}

VideoSurface* Video::CreateSurface(int w, int h, GBC_Enum flags)
{
    return new VideoSurfaceSDL3(w, h, flags);
}
