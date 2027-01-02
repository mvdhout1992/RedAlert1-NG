#ifndef VIDEO_H
#define VIDEO_H

#include "rect.h"
#include <cstdint>

enum GBC_Enum
{
    GBC_NONE = 0,
    GBC_VIDEOMEM = 1,
    GBC_VISIBLE = 2,
};

class VideoSurface;
class GraphicBufferClass;

class Video
{
public:
    Video();
    virtual ~Video();

    static Video& Shared();

    VideoSurface* CreateSurface(int w, int h, GBC_Enum flags);
};

class VideoSurface
{
public:
    virtual ~VideoSurface()
    {
    }

    virtual void* GetData() const = 0;
    virtual int GetPitch() const = 0;
    virtual bool IsAllocated() const = 0;

    virtual void AddAttachedSurface(VideoSurface* surface) = 0;
    virtual bool IsReadyToBlit() = 0;
    virtual bool LockWait() = 0;
    virtual bool Unlock() = 0;
    virtual void Blt(const Rect& destRect, VideoSurface* src, const Rect& srcRect, bool mask) = 0;
    virtual void FillRect(const Rect& rect, unsigned char color) = 0;
};

class SurfaceMonitorClass
{
public:
    SurfaceMonitorClass();
    virtual ~SurfaceMonitorClass()
    {
    }

    virtual void Restore_Surfaces() = 0;
    virtual void Set_Surface_Focus(bool in_focus) = 0;
    virtual void Release() = 0;

    bool SurfacesRestored;
};

extern SurfaceMonitorClass& AllSurfaces; // List of all surfaces

bool Set_Video_Mode(int w, int h, int bits_per_pixel);
void Get_Video_Scale(float& x, float& y);
void Set_Video_Cursor_Clip(bool clipped);
void Move_Video_Mouse(float xrel, float yrel);
void Get_Video_Mouse(int& x, int& y);
void Toggle_Video_Fullscreen();
void Reset_Video_Mode();
unsigned Get_Free_Video_Memory();

/*
** A picture in the colors of the game that the graphics card scales to a part of the frame. Only for SDL3.
**
** The frame must hold a copy of the picture in that part. The scaled picture replaces the copy, and everything that
** was drawn over it stays visible.
*/
struct VideoLayerType
{
    const unsigned char* Picture;
    int PictureWidth;
    int PictureHeight;
    int PicturePitch;

    Rect Area;                 // The part of the frame, in pixels of the frame.
    const unsigned char* Copy; // What was drawn there. The rows are as long as the area is wide.

    /*
    ** Optional GPU source for the SDL3 GPU renderer; ignored by the CPU renderers.
    */
    GraphicBufferClass* Page = nullptr;
    int PageX = 0;
    int PageY = 0;
};

bool Is_Video_Layer_Supported();
bool Show_Video_Layer(const VideoLayerType& layer);
void Hide_Video_Layer();
void Shift_Video_Layer(int y); // Moves it with the frame when the screen shakes.
void Wait_Blit();

/*
** Saves the picture of the last frame to a PNG file. Only for SDL3.
*/
bool Save_Video_Screenshot(const char* file_name);

/*
** Set desired cursor image in game palette.
*/
void Set_Video_Cursor(void* cursor, int w, int h, int hotx, int hoty);

/*
 *  Flags returned by Get_Video_Hardware_Capabilities
 */
/* Hardware blits supported? */
#define VIDEO_BLITTER 1

/* Hardware blits asyncronous? */
#define VIDEO_BLITTER_ASYNC 2

/* Can palette changes be synced to vertical refresh? */
#define VIDEO_SYNC_PALETTE 4

/* Is the video cards memory bank switched? */
#define VIDEO_BANK_SWITCHED 8

/* Can the blitter do filled rectangles? */
#define VIDEO_COLOR_FILL 16

/* Is there no hardware assistance avaailable at all? */
#define VIDEO_NO_HARDWARE_ASSIST 32

unsigned Get_Video_Hardware_Capabilities();

void Wait_Vert_Blank();
void Set_DD_Palette(void* palette);

#endif // VIDEO_H