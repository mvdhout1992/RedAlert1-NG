#ifndef MAPRESIZE_H
#define MAPRESIZE_H

struct MapResizeRect
{
    int X;
    int Y;
    int Width;
    int Height;
};

enum
{
    MAPRESIZE_MIN_SIZE = 8,
    MAPRESIZE_PHYSICAL_EDGE = 1
};

inline unsigned MapResize_Pack(int x, int y, int width, int height)
{
    return ((unsigned)x & 0xFFu) | (((unsigned)y & 0xFFu) << 8) | (((unsigned)width & 0xFFu) << 16)
        | (((unsigned)height & 0xFFu) << 24);
}

inline bool MapResize_Decode(int value, bool enabled, int physicalWidth, int physicalHeight, MapResizeRect& out)
{
    if (!enabled || value < 0) {
        return false;
    }
    unsigned packed = (unsigned)value;
    int x = packed & 0xFF;
    int y = (packed >> 8) & 0xFF;
    int width = (packed >> 16) & 0xFF;
    int height = (packed >> 24) & 0xFF;
    if (width < MAPRESIZE_MIN_SIZE || height < MAPRESIZE_MIN_SIZE) {
        return false;
    }
    if (physicalWidth <= MAPRESIZE_PHYSICAL_EDGE * 2 || physicalHeight <= MAPRESIZE_PHYSICAL_EDGE * 2) {
        return false;
    }
    if (x < MAPRESIZE_PHYSICAL_EDGE || y < MAPRESIZE_PHYSICAL_EDGE) {
        return false;
    }
    if (x + width > physicalWidth - MAPRESIZE_PHYSICAL_EDGE || y + height > physicalHeight - MAPRESIZE_PHYSICAL_EDGE) {
        return false;
    }
    out.X = x;
    out.Y = y;
    out.Width = width;
    out.Height = height;
    return true;
}

#endif
