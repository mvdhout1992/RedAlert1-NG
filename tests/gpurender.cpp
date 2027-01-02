#include "common/drawbuff.h"
#include "common/font.h"
#include "common/gbuffer.h"
#include "common/gpurender.h"
#include "common/gpurender_sdl3.h"
#include "common/interpal.h"
#include "common/linear.h"
#include "common/mixfile.h"
#include "common/rawfile.h"
#include "common/shape.h"
#include "common/wwkeyboard.h"
#include "common/winasm.h"

#include <SDL3/SDL.h>

#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <algorithm>
#include <string>
#include <vector>

// Globals needed to compile GraphicBufferClass.
bool GameInFocus = true;
int ScreenWidth;
int WindowList[9][9];
char* _ShapeBuffer = 0;
WWKeyboardClass* Keyboard;

void Process_Network()
{
}

void Focus_Restore()
{
}

void Focus_Loss()
{
}

void Buffer_Frame_To_Page(int x, int y, int w, int h, void* Buffer, GraphicViewPortClass& view, int flags, ...);
void Buffer_Frame_Rotate_To_Page(int x,
                                 int y,
                                 int w,
                                 int h,
                                 void* Buffer,
                                 GraphicViewPortClass& view,
                                 int flags,
                                 int rotation,
                                 ...);
void Fat_Put_Pixel(int x, int y, int value, int size, GraphicViewPortClass& gvp);

void Mem_Copy(void const* source, void* dest, unsigned int size)
{
    memcpy(dest, source, size);
}

void Memory_Error_Handler(void)
{
}

GraphicViewPortClass SeenBuff;

int Get_Resolution_Factor(void)
{
    return 1;
}

void Prog_End(char const*, bool)
{
}

bool Force_CD_Available(int)
{
    return true;
}

int RequiredCD = 0;
bool RunningAsDLL = false;
template <> VanillaList<MixFileClass<RawFileClass>> MixFileClass<RawFileClass>::MixList{};

#ifndef SHAPE_TRANS
#define SHAPE_TRANS 0x40
#endif

static const int SKIP_EXIT_CODE = 77;
static const GpuRenderBackend* gpuBackend = nullptr;
static SDL_Renderer* testRenderer = nullptr;

static void Fill_Pattern(GraphicBufferClass& gb, unsigned seed)
{
    int width = gb.Get_Width();
    int height = gb.Get_Height();
    unsigned char* buffer = static_cast<unsigned char*>(gb.Get_Buffer());
    for (int y = 0; y < height; ++y) {
        unsigned char* row = buffer + (size_t)y * width;
        for (int x = 0; x < width; ++x) {
            unsigned value = (unsigned)(x * 13 + y * 7 + (int)seed * 29);
            if (((x ^ y) & 7) == 0) {
                row[x] = 0;
            } else {
                row[x] = (unsigned char)(1 + (value % 255));
            }
        }
    }
}

static void Fill_Pattern(std::vector<unsigned char>& buffer, int width, int height, unsigned seed)
{
    buffer.resize((size_t)width * height);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            unsigned value = (unsigned)(x * 17 + y * 11 + (int)seed * 31);
            if (((x * 3 + y) % 7) == 0) {
                buffer[(size_t)y * width + x] = 0;
            } else {
                buffer[(size_t)y * width + x] = (unsigned char)(1 + (value % 255));
            }
        }
    }
}

static void Read_Buffer(GraphicBufferClass& gb, std::vector<unsigned char>& out)
{
    int width = gb.Get_Width();
    int height = gb.Get_Height();
    const unsigned char* source = static_cast<const unsigned char*>(gb.Get_Shadow_Data());
    int pitch = gb.Get_Shadow_Pitch();
    out.resize((size_t)width * height);
    for (int y = 0; y < height; ++y) {
        memcpy(&out[(size_t)y * width], source + (size_t)y * pitch, width);
    }
}

static bool Compare_Bytes(const char* name,
                          std::vector<unsigned char> const& gpu,
                          std::vector<unsigned char> const& ref,
                          int width,
                          int height)
{
    size_t different = 0;
    int firstX = -1;
    int firstY = -1;
    unsigned char firstGpu = 0;
    unsigned char firstRef = 0;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            size_t index = (size_t)y * width + x;
            if (gpu[index] != ref[index]) {
                if (different == 0) {
                    firstX = x;
                    firstY = y;
                    firstGpu = gpu[index];
                    firstRef = ref[index];
                }
                ++different;
            }
        }
    }
    if (different != 0) {
        printf("FAIL %-34s %zu of %d pixels differ (first at %d,%d: gpu %u, cpu %u)\n",
               name,
               different,
               width * height,
               firstX,
               firstY,
               (unsigned)firstGpu,
               (unsigned)firstRef);
        return false;
    }
    printf("ok   %s\n", name);
    return true;
}

template <typename Draw> static bool Check(const char* name, int width, int height, Draw draw, unsigned seed = 1)
{
    std::vector<unsigned char> gpuResult;
    std::vector<unsigned char> cpuResult;
    {
        GraphicBufferClass gpu(width, height);
        Fill_Pattern(gpu, seed);
        GpuRender_SetBackend(gpuBackend);
        draw(gpu);
        GpuRender_SyncToCPU(&gpu);
        Read_Buffer(gpu, gpuResult);
    }
    {
        GraphicBufferClass cpu(width, height);
        Fill_Pattern(cpu, seed);
        GpuRender_SetBackend(nullptr);
        draw(cpu);
        Read_Buffer(cpu, cpuResult);
    }
    GpuRender_SetBackend(gpuBackend);
    return Compare_Bytes(name, gpuResult, cpuResult, width, height);
}

struct ShapeData
{
    int width;
    int height;
    std::vector<unsigned char> pixels;
    std::vector<unsigned char> ghost;
    std::vector<unsigned char> fade;
    std::vector<unsigned char> remap;
};

static ShapeData Make_Shape_Data(int width, int height, unsigned seed)
{
    ShapeData data;
    data.width = width;
    data.height = height;
    data.pixels.resize((size_t)width * height);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            unsigned value = (unsigned)(x * 19 + y * 23 + (int)seed * 37);
            if (((x + y * 3) % 6) == 0 || ((x ^ y) & 31) == 0) {
                data.pixels[(size_t)y * width + x] = 0;
            } else {
                data.pixels[(size_t)y * width + x] = (unsigned char)(1 + (value % 255));
            }
        }
    }
    data.ghost.resize(256 + 1024);
    for (int i = 0; i < 256; ++i) {
        data.ghost[i] = (i % 5 == 0) ? 0xFF : (unsigned char)(i % 4);
    }
    for (int i = 256; i < 256 + 1024; ++i) {
        data.ghost[i] = (unsigned char)((i * 37 + 11) & 0xFF);
    }
    data.fade.resize(256);
    for (int i = 0; i < 256; ++i) {
        data.fade[i] = (unsigned char)((i * 89 + 17) & 0xFF);
    }
    data.remap.resize(256);
    for (int i = 0; i < 256; ++i) {
        data.remap[i] = (unsigned char)((i * 53 + 7) & 0xFF);
    }
    return data;
}

static void Draw_Shape_At_Gpu(GraphicViewPortClass& vp,
                              ShapeData const& data,
                              int flags,
                              int x,
                              int y,
                              bool ghost,
                              bool fading,
                              bool predator,
                              int predator_frame)
{
    if (flags & SHAPE_GHOST) {
        if (flags & SHAPE_FADING) {
            Buffer_Frame_To_Page(x,
                                 y,
                                 data.width,
                                 data.height,
                                 const_cast<unsigned char*>(&data.pixels[0]),
                                 vp,
                                 flags,
                                 const_cast<unsigned char*>(&data.ghost[0]),
                                 const_cast<unsigned char*>(&data.fade[0]),
                                 2,
                                 predator_frame);
        } else if (flags & SHAPE_PREDATOR) {
            Buffer_Frame_To_Page(x,
                                 y,
                                 data.width,
                                 data.height,
                                 const_cast<unsigned char*>(&data.pixels[0]),
                                 vp,
                                 flags,
                                 const_cast<unsigned char*>(&data.ghost[0]),
                                 predator_frame);
        } else {
            Buffer_Frame_To_Page(x,
                                 y,
                                 data.width,
                                 data.height,
                                 const_cast<unsigned char*>(&data.pixels[0]),
                                 vp,
                                 flags,
                                 const_cast<unsigned char*>(&data.ghost[0]));
        }
    } else if (flags & SHAPE_FADING) {
        Buffer_Frame_To_Page(x,
                             y,
                             data.width,
                             data.height,
                             const_cast<unsigned char*>(&data.pixels[0]),
                             vp,
                             flags,
                             const_cast<unsigned char*>(&data.fade[0]),
                             2,
                             predator_frame);
    } else if (flags & SHAPE_PREDATOR) {
        Buffer_Frame_To_Page(
            x, y, data.width, data.height, const_cast<unsigned char*>(&data.pixels[0]), vp, flags, predator_frame);
    } else {
        Buffer_Frame_To_Page(x, y, data.width, data.height, const_cast<unsigned char*>(&data.pixels[0]), vp, flags);
    }
    (void)ghost;
    (void)fading;
    (void)predator;
}

static bool Test_Shapes()
{
    bool ok = true;
    ShapeData const data = Make_Shape_Data(24, 18, 3);
    const int width = 160;
    const int height = 100;
    const int positions[4][2] = {
        {-data.width / 2, (height - data.height) / 2},
        {(width - data.width) / 2, -data.height / 2},
        {width - data.width / 2, (height - data.height) / 2},
        {(width - data.width) / 2, height - data.height / 2},
    };
    struct Case
    {
        const char* name;
        int flags;
        int predFrame;
    };
    Case cases[] = {
        {"shape plain", SHAPE_NORMAL, 0},
        {"shape transparent", SHAPE_TRANS, 0},
        {"shape ghost", SHAPE_GHOST | SHAPE_TRANS, 0},
        {"shape fading", SHAPE_FADING | SHAPE_TRANS, 0},
        {"shape ghost+fading", SHAPE_GHOST | SHAPE_FADING | SHAPE_TRANS, 0},
        {"shape predator +3", SHAPE_PREDATOR | SHAPE_TRANS, 3},
        {"shape predator -3", SHAPE_PREDATOR | SHAPE_TRANS, -3},
        {"shape predator+ghost fallback", SHAPE_PREDATOR | SHAPE_GHOST | SHAPE_TRANS, 2},
    };
    for (size_t c = 0; c < sizeof(cases) / sizeof(cases[0]); ++c) {
        Case item = cases[c];
        ok &= Check(
            item.name,
            width,
            height,
            [&data, &positions, item](GraphicBufferClass& gb) {
                for (int i = 0; i < 4; ++i) {
                    Draw_Shape_At_Gpu(gb,
                                      data,
                                      item.flags,
                                      positions[i][0],
                                      positions[i][1],
                                      (item.flags & SHAPE_GHOST) != 0,
                                      (item.flags & SHAPE_FADING) != 0,
                                      (item.flags & SHAPE_PREDATOR) != 0,
                                      item.predFrame);
                }
            },
            (unsigned)(10 + c));
    }

    // A whole shape that is wider than the shape texture forces the software fallback.
    {
        GraphicBufferClass gpu(1100, 24);
        GraphicBufferClass cpu(1100, 24);
        Fill_Pattern(gpu, 55);
        Fill_Pattern(cpu, 55);
        ShapeData big = Make_Shape_Data(1040, 8, 7);
        GpuRender_SetBackend(gpuBackend);
        Buffer_Frame_To_Page(10, 4, big.width, big.height, &big.pixels[0], gpu, SHAPE_TRANS);
        GpuRender_SyncToCPU(&gpu);
        GpuRender_SetBackend(nullptr);
        Buffer_Frame_To_Page(10, 4, big.width, big.height, &big.pixels[0], cpu, SHAPE_TRANS);
        std::vector<unsigned char> gpuResult;
        std::vector<unsigned char> cpuResult;
        Read_Buffer(gpu, gpuResult);
        Read_Buffer(cpu, cpuResult);
        GpuRender_SetBackend(gpuBackend);
        ok &= Compare_Bytes("shape fallback >1024", gpuResult, cpuResult, 1100, 24);
    }
    return ok;
}

static bool Test_To_Buffer()
{
    const int width = 160;
    const int height = 100;
    const int rx = 10;
    const int ry = 12;
    const int rw = 120;
    const int rh = 70;
    std::vector<unsigned char> gpuOut((size_t)rw * rh);
    std::vector<unsigned char> cpuOut((size_t)rw * rh);
    {
        GraphicBufferClass gb(width, height);
        Fill_Pattern(gb, 21);
        GpuRender_SetBackend(gpuBackend);
        Buffer_Fill_Rect(&gb, 20, 20, 130, 90, 77);
        Buffer_Put_Pixel(&gb, 60, 50, 88);
        Buffer_Draw_Line(&gb, 15, 15, 150, 95, 99);
        Buffer_To_Buffer(&gb, rx, ry, rw, rh, &gpuOut[0], (int)gpuOut.size());
        GpuRender_SyncToCPU(&gb);
    }
    {
        GraphicBufferClass gb(width, height);
        Fill_Pattern(gb, 21);
        GpuRender_SetBackend(nullptr);
        Buffer_Fill_Rect(&gb, 20, 20, 130, 90, 77);
        Buffer_Put_Pixel(&gb, 60, 50, 88);
        Buffer_Draw_Line(&gb, 15, 15, 150, 95, 99);
        Buffer_To_Buffer(&gb, rx, ry, rw, rh, &cpuOut[0], (int)cpuOut.size());
    }
    GpuRender_SetBackend(gpuBackend);
    bool ok = Compare_Bytes("To_Buffer", gpuOut, cpuOut, rw, rh);

    const int bigW = 2600;
    const int bigH = 2200;
    const int bigX = 100;
    const int bigY = 100;
    const int bigRW = 2100;
    const int bigRH = 200;
    std::vector<unsigned char> bigGpu((size_t)bigRW * bigRH);
    std::vector<unsigned char> bigCpu((size_t)bigRW * bigRH);
    {
        GraphicBufferClass gb(bigW, bigH);
        Fill_Pattern(gb, 23);
        GpuRender_SetBackend(gpuBackend);
        Buffer_Fill_Rect(&gb, 200, 150, 2500, 900, 61);
        Buffer_Draw_Line(&gb, 10, 10, 2580, 2100, 72);
        Linear_Blit_To_Linear(&gb, &gb, 0, 0, 200, 100, 2300, 1800, 0);
        Buffer_To_Buffer(&gb, bigX, bigY, bigRW, bigRH, &bigGpu[0], (int)bigGpu.size());
        GpuRender_SyncToCPU(&gb);
    }
    {
        GraphicBufferClass gb(bigW, bigH);
        Fill_Pattern(gb, 23);
        GpuRender_SetBackend(nullptr);
        Buffer_Fill_Rect(&gb, 200, 150, 2500, 900, 61);
        Buffer_Draw_Line(&gb, 10, 10, 2580, 2100, 72);
        Linear_Blit_To_Linear(&gb, &gb, 0, 0, 200, 100, 2300, 1800, 0);
        Buffer_To_Buffer(&gb, bigX, bigY, bigRW, bigRH, &bigCpu[0], (int)bigCpu.size());
    }
    GpuRender_SetBackend(gpuBackend);
    ok &= Compare_Bytes("To_Buffer large", bigGpu, bigCpu, bigRW, bigRH);
    return ok;
}

static bool Test_Blit_Source_Edges()
{
    bool ok = true;
    const int SW = 80;
    const int SH = 60;
    const int DW = 160;
    const int DH = 100;

    // Two buffers, source rectangle past the right and bottom edges.
    for (int pass = 0; pass < 2; ++pass) {
        int trans = pass;
        int sx = 50;
        int sy = 40;
        int dx = 10;
        int dy = 12;
        int w = 120;
        int h = 70;
        int validW = std::min(w, SW - sx);
        int validH = std::min(h, SH - sy);
        std::vector<unsigned char> srcInitial;
        std::vector<unsigned char> dstInitial;
        {
            GraphicBufferClass src(SW, SH);
            GraphicBufferClass dst(DW, DH);
            Fill_Pattern(src, (unsigned)(11 + pass));
            Fill_Pattern(dst, (unsigned)(21 + pass));
            Read_Buffer(src, srcInitial);
            Read_Buffer(dst, dstInitial);
        }
        std::vector<unsigned char> expected = dstInitial;
        for (int yy = 0; yy < validH; ++yy) {
            for (int xx = 0; xx < validW; ++xx) {
                unsigned char v = srcInitial[(sx + xx) + (sy + yy) * SW];
                if (!trans || v != 0) {
                    expected[(dx + xx) + (dy + yy) * DW] = v;
                }
            }
        }

        std::vector<unsigned char> gpuFinal;
        {
            GraphicBufferClass src(SW, SH);
            GraphicBufferClass dst(DW, DH);
            Fill_Pattern(src, (unsigned)(11 + pass));
            Fill_Pattern(dst, (unsigned)(21 + pass));
            GpuRender_SetBackend(gpuBackend);
            Linear_Blit_To_Linear(&src, &dst, sx, sy, dx, dy, w, h, trans);
            GpuRender_SyncToCPU(&dst);
            Read_Buffer(dst, gpuFinal);
        }

        std::vector<unsigned char> cpuFinal;
        {
            GraphicBufferClass src(SW, SH);
            GraphicBufferClass dst(DW, DH);
            Fill_Pattern(src, (unsigned)(11 + pass));
            Fill_Pattern(dst, (unsigned)(21 + pass));
            GpuRender_SetBackend(nullptr);
            Linear_Blit_To_Linear(&src, &dst, sx, sy, dx, dy, validW, validH, trans);
            Read_Buffer(dst, cpuFinal);
        }
        GpuRender_SetBackend(gpuBackend);

        char name[64];
        snprintf(name, sizeof(name), "blit past edges two buffers %s", trans ? "trans" : "opaque");
        ok &= Compare_Bytes(name, gpuFinal, expected, DW, DH);
        snprintf(name, sizeof(name), "software valid part two buffers %s", trans ? "trans" : "opaque");
        ok &= Compare_Bytes(name, cpuFinal, expected, DW, DH);
    }

    // One buffer, source rectangle past the right and bottom edges.
    for (int pass = 0; pass < 2; ++pass) {
        int trans = pass;
        int sx = 140;
        int sy = 80;
        int dx = 10;
        int dy = 12;
        int w = 60;
        int h = 50;
        int validW = std::min(w, DW - sx);
        int validH = std::min(h, DH - sy);
        std::vector<unsigned char> initial;
        {
            GraphicBufferClass gb(DW, DH);
            Fill_Pattern(gb, (unsigned)(31 + pass));
            Read_Buffer(gb, initial);
        }
        std::vector<unsigned char> expected = initial;
        for (int yy = 0; yy < validH; ++yy) {
            for (int xx = 0; xx < validW; ++xx) {
                unsigned char v = initial[(sx + xx) + (sy + yy) * DW];
                if (!trans || v != 0) {
                    expected[(dx + xx) + (dy + yy) * DW] = v;
                }
            }
        }
        std::vector<unsigned char> gpuFinal;
        {
            GraphicBufferClass gb(DW, DH);
            Fill_Pattern(gb, (unsigned)(31 + pass));
            GpuRender_SetBackend(gpuBackend);
            Linear_Blit_To_Linear(&gb, &gb, sx, sy, dx, dy, w, h, trans);
            GpuRender_SyncToCPU(&gb);
            Read_Buffer(gb, gpuFinal);
        }
        std::vector<unsigned char> cpuFinal;
        {
            GraphicBufferClass gb(DW, DH);
            Fill_Pattern(gb, (unsigned)(31 + pass));
            GpuRender_SetBackend(nullptr);
            Linear_Blit_To_Linear(&gb, &gb, sx, sy, dx, dy, validW, validH, trans);
            Read_Buffer(gb, cpuFinal);
        }
        GpuRender_SetBackend(gpuBackend);

        char name[64];
        snprintf(name, sizeof(name), "blit past edges one buffer %s", trans ? "trans" : "opaque");
        ok &= Compare_Bytes(name, gpuFinal, expected, DW, DH);
        snprintf(name, sizeof(name), "software valid part one buffer %s", trans ? "trans" : "opaque");
        ok &= Compare_Bytes(name, cpuFinal, expected, DW, DH);
    }

    // Source viewport smaller than its buffer: the source can read past the viewport.
    {
        int sx = 20;
        int sy = 10;
        int dx = 10;
        int dy = 12;
        int w = 50;
        int h = 40;
        std::vector<unsigned char> srcInitial;
        std::vector<unsigned char> dstInitial;
        {
            GraphicBufferClass src(SW, SH);
            GraphicBufferClass dst(DW, DH);
            Fill_Pattern(src, 41);
            Fill_Pattern(dst, 42);
            Read_Buffer(src, srcInitial);
            Read_Buffer(dst, dstInitial);
        }
        std::vector<unsigned char> expected = dstInitial;
        for (int yy = 0; yy < h; ++yy) {
            for (int xx = 0; xx < w; ++xx) {
                expected[(dx + xx) + (dy + yy) * DW] = srcInitial[(sx + xx) + (sy + yy) * SW];
            }
        }
        std::vector<unsigned char> gpuFinal;
        {
            GraphicBufferClass src(SW, SH);
            GraphicBufferClass dst(DW, DH);
            Fill_Pattern(src, 41);
            Fill_Pattern(dst, 42);
            GraphicViewPortClass view(&src, 0, 0, 40, 30);
            GpuRender_SetBackend(gpuBackend);
            Linear_Blit_To_Linear(&view, &dst, sx, sy, dx, dy, w, h, 0);
            GpuRender_SyncToCPU(&dst);
            Read_Buffer(dst, gpuFinal);
        }
        GpuRender_SetBackend(gpuBackend);
        ok &= Compare_Bytes("blit past viewport within source buffer", gpuFinal, expected, DW, DH);
    }
    return ok;
}

static bool Test_Interpolate_Shadow()
{
    static struct InterpolationTable table;
    for (int i = 0; i < 256; ++i) {
        for (int j = 0; j < 256; ++j) {
            table.PaletteInterpolationTable[i][j] = (unsigned char)((i * 3 + j * 5) & 0xFF);
        }
    }
    InterpolationTable = &table;

    const int SW = 320;
    const int SH = 200;
    const int DW = 640;
    const int DH = 400;
    std::vector<unsigned char> raw((size_t)SW * SH);
    for (int y = 0; y < SH; ++y) {
        for (int x = 0; x < SW; ++x) {
            raw[(size_t)y * SW + x] = (unsigned char)((x * 29 + y * 17 + 3) & 0xFF);
        }
    }

    std::vector<unsigned char> gpuSourceBlit;
    std::vector<unsigned char> gpuScaledBlit;
    {
        GraphicBufferClass source(SW, SH);
        GraphicBufferClass scaled(DW, DH);
        GraphicBufferClass copySource(SW, SH);
        GraphicBufferClass copyScaled(DW, DH);
        GpuRender_SetBackend(gpuBackend);
        Buffer_Clear(&source, 17);
        memcpy(source.Get_Buffer(), &raw[0], raw.size());
        GpuRender_SyncFromCPU(&source);
        Buffer_Clear(&scaled, 3);
        Interpolate_2X_Scale(&source, &scaled, nullptr, 1);
        Buffer_Clear(&copySource, 9);
        Buffer_Clear(&copyScaled, 9);
        Linear_Blit_To_Linear(&source, &copySource, 0, 0, 0, 0, SW, SH, 0);
        Linear_Blit_To_Linear(&scaled, &copyScaled, 0, 0, 0, 0, DW, DH, 0);
        GpuRender_SyncToCPU(&copySource);
        GpuRender_SyncToCPU(&copyScaled);
        Read_Buffer(copySource, gpuSourceBlit);
        Read_Buffer(copyScaled, gpuScaledBlit);
    }

    std::vector<unsigned char> cpuScaled;
    {
        GraphicBufferClass source(SW, SH);
        GraphicBufferClass scaled(DW, DH);
        GpuRender_SetBackend(nullptr);
        memcpy(source.Get_Buffer(), &raw[0], raw.size());
        Interpolate_2X_Scale(&source, &scaled, nullptr, 1);
        Read_Buffer(scaled, cpuScaled);
    }
    GpuRender_SetBackend(gpuBackend);

    bool ok = Compare_Bytes("raw shadow upload then source blit", gpuSourceBlit, raw, SW, SH);
    ok &= Compare_Bytes("Interpolate_2X_Scale then GPU blit", gpuScaledBlit, cpuScaled, DW, DH);
    return ok;
}

template <typename GpuDraw, typename CpuDraw>
static bool Check_Stable_Draw(const char* name, int width, int height, unsigned seed, GpuDraw gpuDraw, CpuDraw cpuDraw)
{
    std::vector<unsigned char> gpuResult;
    std::vector<unsigned char> cpuResult;
    {
        GraphicBufferClass gb(width, height);
        Fill_Pattern(gb, seed);
        GpuRender_SetBackend(gpuBackend);
        gpuDraw(gb);
        GpuRender_SyncToCPU(&gb);
        Read_Buffer(gb, gpuResult);
    }
    {
        GraphicBufferClass gb(width, height);
        Fill_Pattern(gb, seed);
        GpuRender_SetBackend(nullptr);
        cpuDraw(gb);
        Read_Buffer(gb, cpuResult);
    }
    GpuRender_SetBackend(gpuBackend);
    return Compare_Bytes(name, gpuResult, cpuResult, width, height);
}

static void Draw_Frame_GPU(GraphicViewPortClass& vp,
                           ShapeData const& data,
                           int x,
                           int y,
                           int flags,
                           const void* stable_frame,
                           int shape_buffer = 0,
                           int rotation = 0)
{
    const unsigned char* ghost_lookup = (flags & SHAPE_GHOST) ? &data.ghost[0] : nullptr;
    const unsigned char* ghost_table = ghost_lookup != nullptr ? ghost_lookup + 256 : nullptr;
    const unsigned char* fade_table = (flags & SHAPE_FADING) ? &data.fade[0] : nullptr;
    int fade_count = (flags & SHAPE_FADING) ? 2 : 0;
    GpuRender_DrawFrame(vp,
                        &data.pixels[0],
                        data.width,
                        data.height,
                        x,
                        y,
                        (unsigned int)flags,
                        fade_table,
                        fade_count,
                        ghost_lookup,
                        ghost_table,
                        0,
                        stable_frame,
                        shape_buffer,
                        rotation);
}

static bool Test_Cached_Shapes()
{
    bool ok = true;
    ShapeData data = Make_Shape_Data(24, 18, 5);
    ShapeData data2 = Make_Shape_Data(20, 16, 6);

    ok &= Check_Stable_Draw(
        "cached shape clipped twice",
        160,
        100,
        71,
        [&data](GraphicBufferClass& gb) {
            Draw_Frame_GPU(gb, data, -6, 5, SHAPE_TRANS, &data.pixels[0]);
            Draw_Frame_GPU(gb, data, 150, 95, SHAPE_TRANS, &data.pixels[0]);
        },
        [&data](GraphicBufferClass& gb) {
            Draw_Shape_At_Gpu(gb, data, SHAPE_TRANS, -6, 5, false, false, false, 0);
            Draw_Shape_At_Gpu(gb, data, SHAPE_TRANS, 150, 95, false, false, false, 0);
        });

    ok &= Check_Stable_Draw(
        "cached ghost clipped twice",
        160,
        100,
        72,
        [&data2](GraphicBufferClass& gb) {
            Draw_Frame_GPU(gb, data2, -5, 7, SHAPE_GHOST | SHAPE_TRANS, &data2.pixels[0]);
            Draw_Frame_GPU(gb, data2, 145, 88, SHAPE_GHOST | SHAPE_TRANS, &data2.pixels[0]);
        },
        [&data2](GraphicBufferClass& gb) {
            Draw_Shape_At_Gpu(gb, data2, SHAPE_GHOST | SHAPE_TRANS, -5, 7, true, false, false, 0);
            Draw_Shape_At_Gpu(gb, data2, SHAPE_GHOST | SHAPE_TRANS, 145, 88, true, false, false, 0);
        });

    ok &= Check_Stable_Draw(
        "cached ghost+fading clipped twice",
        160,
        100,
        73,
        [&data2](GraphicBufferClass& gb) {
            Draw_Frame_GPU(gb, data2, -4, 6, SHAPE_GHOST | SHAPE_FADING | SHAPE_TRANS, &data2.pixels[0]);
            Draw_Frame_GPU(gb, data2, 142, 86, SHAPE_GHOST | SHAPE_FADING | SHAPE_TRANS, &data2.pixels[0]);
        },
        [&data2](GraphicBufferClass& gb) {
            Draw_Shape_At_Gpu(gb, data2, SHAPE_GHOST | SHAPE_FADING | SHAPE_TRANS, -4, 6, true, true, false, 0);
            Draw_Shape_At_Gpu(gb, data2, SHAPE_GHOST | SHAPE_FADING | SHAPE_TRANS, 142, 86, true, true, false, 0);
        });

    GpuRender_ResetShapes(0);
    return ok;
}

static bool Test_Reset_Same_Address()
{
    ShapeData shape = Make_Shape_Data(24, 18, 5);
    const void* identity = &shape.pixels[0];
    ShapeData replacement = Make_Shape_Data(24, 18, 9);

    // Put the old sprite in the atlas first, so that a stale entry would show.
    GpuRender_ResetShapes(0);
    {
        GraphicBufferClass gb(160, 100);
        Fill_Pattern(gb, 74);
        GpuRender_SetBackend(gpuBackend);
        unsigned long long before = GpuRender_GetShapeUploads();
        Draw_Frame_GPU(gb, shape, 20, 22, SHAPE_TRANS, identity);
        Draw_Frame_GPU(gb, shape, 80, 40, SHAPE_TRANS, identity);
        if (GpuRender_GetShapeUploads() != before + 1) {
            printf("FAIL reset same address: the old sprite was not cached\n");
            return false;
        }
    }
    memcpy(&shape.pixels[0], &replacement.pixels[0], shape.pixels.size());

    GpuRender_ResetShapes(0);
    bool ok = Check_Stable_Draw(
        "reset same address shows new sprite",
        160,
        100,
        74,
        [&shape, identity](GraphicBufferClass& gb) {
            Draw_Frame_GPU(gb, shape, 20, 22, SHAPE_TRANS, identity);
            Draw_Frame_GPU(gb, shape, 80, 40, SHAPE_GHOST | SHAPE_TRANS, identity);
        },
        [&shape](GraphicBufferClass& gb) {
            Draw_Shape_At_Gpu(gb, shape, SHAPE_TRANS, 20, 22, false, false, false, 0);
            Draw_Shape_At_Gpu(gb, shape, SHAPE_GHOST | SHAPE_TRANS, 80, 40, true, false, false, 0);
        });
    GpuRender_ResetShapes(0);
    return ok;
}

static bool Test_Atlas_Overflow()
{
    const int frameWidth = 400;
    const int frameHeight = 400;
    const int frameCount = 70; // Four fit on a page, and the atlas has 16 pages.
    std::vector<std::vector<unsigned char>> frames(frameCount);
    for (int i = 0; i < frameCount; ++i) {
        Fill_Pattern(frames[i], frameWidth, frameHeight, (unsigned)(100 + i));
    }

    int failures = 0;
    size_t differing = 0;
    for (int pass = 0; pass < frameCount + 2; ++pass) {
        int index = pass < frameCount ? pass : (pass == frameCount ? 0 : 5);
        std::vector<unsigned char> gpuResult;
        std::vector<unsigned char> cpuResult;
        {
            GraphicBufferClass gb(512, 512);
            Fill_Pattern(gb, 75);
            GpuRender_SetBackend(gpuBackend);
            GpuRender_DrawFrame(gb,
                                &frames[index][0],
                                frameWidth,
                                frameHeight,
                                10,
                                10,
                                SHAPE_TRANS,
                                nullptr,
                                0,
                                nullptr,
                                nullptr,
                                0,
                                &frames[index][0],
                                0,
                                0);
            GpuRender_SyncToCPU(&gb);
            Read_Buffer(gb, gpuResult);
        }
        {
            GraphicBufferClass gb(512, 512);
            Fill_Pattern(gb, 75);
            GpuRender_SetBackend(nullptr);
            Buffer_Frame_To_Page(10, 10, frameWidth, frameHeight, &frames[index][0], gb, SHAPE_TRANS);
            Read_Buffer(gb, cpuResult);
        }
        GpuRender_SetBackend(gpuBackend);
        size_t diff = 0;
        for (size_t i = 0; i < gpuResult.size(); ++i) {
            if (gpuResult[i] != cpuResult[i]) {
                ++diff;
            }
        }
        if (diff != 0) {
            if (failures == 0) {
                printf("FAIL atlas overflow frame %d: %zu pixels differ\n", index, diff);
            }
            ++failures;
            differing += diff;
        }
    }
    GpuRender_ResetShapes(0);
    if (failures != 0) {
        return false;
    }
    printf("ok   atlas overflow (%d frames, %zu differing)\n", frameCount + 2, differing);
    return true;
}

struct Centroid
{
    double x;
    double y;
    int count;
};

static Centroid Get_Centroid(std::vector<unsigned char> const& data, int width, int height, int color)
{
    Centroid result = {0.0, 0.0, 0};
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            unsigned char value = data[(size_t)y * width + x];
            if ((color == 0 && value != 0) || (color != 0 && value == color)) {
                result.x += x;
                result.y += y;
                result.count++;
            }
        }
    }
    if (result.count > 0) {
        result.x /= result.count;
        result.y /= result.count;
    }
    return result;
}

static bool Test_Rotation()
{
    const int RW = 32;
    const int RH = 24;
    ShapeData shape = Make_Shape_Data(RW, RH, 3);
    for (int y = 0; y < RH; ++y) {
        for (int x = 0; x < RW; ++x) {
            if (x < 5 && y < 5) {
                shape.pixels[(size_t)y * RW + x] = 0;
            } else if (x < RW / 2) {
                shape.pixels[(size_t)y * RW + x] = y < RH / 2 ? 1 : 2;
            } else {
                shape.pixels[(size_t)y * RW + x] = y < RH / 2 ? 3 : 4;
            }
        }
    }

    int const rotations[] = {0, 16, 32, 48, 64, 80, 96, 112, 128, 144, 160, 176, 192, 208, 224, 240};
    const int pageWidth = 160;
    const int pageHeight = 160;
    const int centerX = 80;
    const int centerY = 80;
    bool ok = true;

    GpuRender_ResetShapes(0);
    for (size_t r = 0; r < sizeof(rotations) / sizeof(rotations[0]); ++r) {
        int rotation = rotations[r];
        std::vector<unsigned char> gpuResult;
        std::vector<unsigned char> cpuResult;
        {
            GraphicBufferClass gb(pageWidth, pageHeight);
            Fill_Pattern(gb, 81);
            GpuRender_SetBackend(gpuBackend);
            if (rotation == 0) {
                Buffer_Frame_Rotate_To_Page(
                    centerX, centerY, RW, RH, &shape.pixels[0], gb, SHAPE_CENTER | SHAPE_TRANS, 0);
            } else {
                GpuRender_DrawFrame(gb,
                                    &shape.pixels[0],
                                    RW,
                                    RH,
                                    centerX,
                                    centerY,
                                    SHAPE_CENTER | SHAPE_TRANS,
                                    nullptr,
                                    0,
                                    nullptr,
                                    nullptr,
                                    0,
                                    &shape.pixels[0],
                                    0,
                                    rotation);
            }
            GpuRender_SyncToCPU(&gb);
            Read_Buffer(gb, gpuResult);
        }
        {
            GraphicBufferClass gb(pageWidth, pageHeight);
            Fill_Pattern(gb, 81);
            GpuRender_SetBackend(nullptr);
            Buffer_Frame_Rotate_To_Page(
                centerX, centerY, RW, RH, &shape.pixels[0], gb, SHAPE_CENTER | SHAPE_TRANS, rotation);
            Read_Buffer(gb, cpuResult);
        }
        GpuRender_SetBackend(gpuBackend);

        int differing = 0;
        for (size_t i = 0; i < gpuResult.size(); ++i) {
            if (gpuResult[i] != cpuResult[i]) {
                ++differing;
            }
        }

        Centroid gpuCenter = Get_Centroid(gpuResult, pageWidth, pageHeight, 0);
        Centroid cpuCenter = Get_Centroid(cpuResult, pageWidth, pageHeight, 0);
        double centerDx = gpuCenter.x - cpuCenter.x;
        double centerDy = gpuCenter.y - cpuCenter.y;
        double centerDistance = sqrt(centerDx * centerDx + centerDy * centerDy);

        double maxColorDistance = 0.0;
        for (int color = 1; color <= 4; ++color) {
            Centroid gpuColor = Get_Centroid(gpuResult, pageWidth, pageHeight, color);
            Centroid cpuColor = Get_Centroid(cpuResult, pageWidth, pageHeight, color);
            if (gpuColor.count > 0 && cpuColor.count > 0) {
                double dx = gpuColor.x - cpuColor.x;
                double dy = gpuColor.y - cpuColor.y;
                maxColorDistance = std::max(maxColorDistance, sqrt(dx * dx + dy * dy));
            } else {
                maxColorDistance = 100.0;
            }
        }

        printf("rotation %3d: %d differing pixels, center delta %.2f, color centroid max delta %.2f\n",
               rotation,
               differing,
               centerDistance,
               maxColorDistance);
        // The perimeter and colour boundaries are edge pixels that may differ by
        // the software stepping. A mirror or wrong turn moves the colour
        // centroids far more than this; a whole-image move of more than one
        // pixel is caught by the centre delta.
        if (centerDistance > 1.0 || maxColorDistance > 2.5) {
            printf("FAIL rotation %d moved, mirrored or turned wrong\n", rotation);
            ok = false;
        }
    }
    GpuRender_ResetShapes(0);
    return ok;
}

static bool Test_Shape_Upload_Count()
{
    const int frameCount = 10;
    const int width = 32;
    const int height = 32;
    std::vector<std::vector<unsigned char>> frames(frameCount);
    for (int i = 0; i < frameCount; ++i) {
        Fill_Pattern(frames[i], width, height, (unsigned)(120 + i));
    }

    GpuRender_ResetShapes(0);
    bool ok = true;
    GraphicBufferClass page(160, 100);
    Fill_Pattern(page, 82);
    GpuRender_SetBackend(gpuBackend);

    unsigned long long before = GpuRender_GetShapeUploads();
    for (int i = 0; i < 200; ++i) {
        int frame = i % frameCount;
        GpuRender_DrawFrame(page,
                            &frames[frame][0],
                            width,
                            height,
                            10 + (i % 5) * 8,
                            10 + (i % 4) * 6,
                            SHAPE_TRANS,
                            nullptr,
                            0,
                            nullptr,
                            nullptr,
                            0,
                            &frames[frame][0],
                            0,
                            0);
    }
    GpuRender_SyncToCPU(&page);
    unsigned long long uploads = GpuRender_GetShapeUploads() - before;
    printf("shape uploads for 200 draws of 10 cached frames: %llu\n", uploads);
    if (uploads > 10) {
        printf("FAIL cache did not keep the 10 frames\n");
        ok = false;
    } else {
        printf("ok   cached draw uploads at most 10\n");
    }

    GpuRender_ResetShapes(1);
    unsigned long long invariantBefore = GpuRender_GetShapeUploads();
    GpuRender_DrawFrame(
        page, &frames[0][0], width, height, 20, 20, SHAPE_TRANS, nullptr, 0, nullptr, nullptr, 0, &frames[0][0], 0, 0);
    unsigned long long afterOtherReset = GpuRender_GetShapeUploads();
    if (afterOtherReset != invariantBefore) {
        printf("FAIL theater reset dropped big shape buffer entries\n");
        ok = false;
    }
    GpuRender_ResetShapes(0);
    GpuRender_DrawFrame(
        page, &frames[0][0], width, height, 20, 20, SHAPE_TRANS, nullptr, 0, nullptr, nullptr, 0, &frames[0][0], 0, 0);
    if (GpuRender_GetShapeUploads() == afterOtherReset) {
        printf("FAIL big shape buffer reset did not drop its entries\n");
        ok = false;
    }
    GpuRender_ResetShapes(0);
    return ok;
}

static void Write_LE16(std::vector<unsigned char>& data, size_t offset, unsigned value)
{
    data[offset] = (unsigned char)(value & 0xFF);
    data[offset + 1] = (unsigned char)((value >> 8) & 0xFF);
}

static void Write_LE32(std::vector<unsigned char>& data, size_t offset, unsigned value)
{
    data[offset] = (unsigned char)(value & 0xFF);
    data[offset + 1] = (unsigned char)((value >> 8) & 0xFF);
    data[offset + 2] = (unsigned char)((value >> 16) & 0xFF);
    data[offset + 3] = (unsigned char)((value >> 24) & 0xFF);
}

static void Fill_Tile_Data(std::vector<unsigned char>& data, size_t offset, int width, int height, unsigned seed)
{
    std::vector<unsigned char> tile;
    Fill_Pattern(tile, width, height, seed);
    memcpy(&data[offset], &tile[0], tile.size());
}

// Writes an icon set header and its flags, map and pixels into the given storage.
static void Write_Tileset_At(std::vector<unsigned char>& data,
                             int width,
                             int height,
                             int count,
                             int iconsOffset,
                             int transOffset,
                             int mapOffset,
                             unsigned char const* flags,
                             unsigned char const* map,
                             unsigned seed)
{
    Write_LE16(data, 0, (unsigned)width);
    Write_LE16(data, 2, (unsigned)height);
    Write_LE16(data, 4, (unsigned)count);
    Write_LE16(data, 6, 0);
    Write_LE16(data, 8, 1);
    Write_LE16(data, 10, 1);
    Write_LE32(data, 12, 0x1000);
    Write_LE32(data, 16, (unsigned)iconsOffset);
    Write_LE32(data, 20, 0);
    Write_LE32(data, 24, 0);
    Write_LE32(data, 28, (unsigned)transOffset);
    Write_LE32(data, 32, 0);
    Write_LE32(data, 36, (unsigned)mapOffset);
    for (int i = 0; i < count; ++i) {
        data[(size_t)transOffset + i] = flags[i];
        data[(size_t)mapOffset + i] = map[i];
        Fill_Tile_Data(data, (size_t)iconsOffset + (size_t)i * width * height, width, height, seed + (unsigned)i);
    }
}

static std::vector<unsigned char> Make_Tileset(int width, int height, int count, unsigned seed)
{
    int transOffset = 40;
    int mapOffset = transOffset + count;
    int iconsOffset = mapOffset + count;
    std::vector<unsigned char> data((size_t)iconsOffset + (size_t)count * width * height, 0);
    std::vector<unsigned char> flags(count);
    std::vector<unsigned char> map(count);
    for (int i = 0; i < count; ++i) {
        flags[i] = (unsigned char)(i % 2);
        map[i] = (unsigned char)i;
    }
    Write_Tileset_At(data, width, height, count, iconsOffset, transOffset, mapOffset, &flags[0], &map[0], seed);
    return data;
}

static void Reset_Tile_Test_Range(std::vector<unsigned char> const& data)
{
    GpuRender_ResetTileMemory(&data[0], data.size());
    Reset_Stamp_Tileset(&data[0], data.size());
}

static bool Test_Tile_Upload_Count()
{
    const int tileCount = 10;
    const int tileWidth = 24;
    const int tileHeight = 24;
    std::vector<unsigned char> tileset = Make_Tileset(tileWidth, tileHeight, tileCount, 130);
    bool ok = true;

    Reset_Tile_Test_Range(tileset);
    std::vector<unsigned char> gpuResult;
    {
        GraphicBufferClass page(160, 100);
        Fill_Pattern(page, 83);
        GpuRender_SetBackend(gpuBackend);
        unsigned long long before = GpuRender_GetTileUploads();
        for (int pass = 0; pass < 100; ++pass) {
            for (int icon = 0; icon < tileCount; ++icon) {
                int x = 5 + (icon % 5) * 30;
                int y = 6 + (icon / 5) * 40;
                Buffer_Draw_Stamp_Clip(&page, &tileset[0], icon, x, y, nullptr, 0, 0, 160, 100);
            }
        }
        unsigned long long uploads = GpuRender_GetTileUploads() - before;
        printf("tile uploads for 100 draws of 10 tiles: %llu\n", uploads);
        if (uploads != (unsigned long long)tileCount) {
            printf("FAIL tile uploads: expected %d, got %llu\n", tileCount, uploads);
            ok = false;
        } else {
            printf("ok   cached tiles upload once\n");
        }
        GpuRender_SyncToCPU(&page);
        Read_Buffer(page, gpuResult);
    }
    std::vector<unsigned char> cpuResult;
    {
        GraphicBufferClass page(160, 100);
        Fill_Pattern(page, 83);
        GpuRender_SetBackend(nullptr);
        for (int pass = 0; pass < 100; ++pass) {
            for (int icon = 0; icon < tileCount; ++icon) {
                int x = 5 + (icon % 5) * 30;
                int y = 6 + (icon / 5) * 40;
                Buffer_Draw_Stamp_Clip(&page, &tileset[0], icon, x, y, nullptr, 0, 0, 160, 100);
            }
        }
        Read_Buffer(page, cpuResult);
    }
    GpuRender_SetBackend(gpuBackend);
    ok &= Compare_Bytes("tile cache pixels", gpuResult, cpuResult, 160, 100);
    Reset_Tile_Test_Range(tileset);
    return ok;
}

static bool Test_Tile_Reload_Same_Address()
{
    const int tileWidth = 24;
    const int tileHeight = 24;
    std::vector<unsigned char> setA = Make_Tileset(tileWidth, tileHeight, 2, 201);
    std::vector<unsigned char> setB = Make_Tileset(tileWidth, tileHeight, 2, 211);
    bool ok = true;

    Reset_Tile_Test_Range(setA);
    Reset_Tile_Test_Range(setB);
    {
        GraphicBufferClass page(160, 100);
        Fill_Pattern(page, 84);
        GpuRender_SetBackend(gpuBackend);
        unsigned long long before = GpuRender_GetTileUploads();
        Buffer_Draw_Stamp_Clip(&page, &setA[0], 0, 10, 10, nullptr, 0, 0, 160, 100);
        Buffer_Draw_Stamp_Clip(&page, &setA[0], 1, 40, 10, nullptr, 0, 0, 160, 100);
        Buffer_Draw_Stamp_Clip(&page, &setB[0], 0, 80, 10, nullptr, 0, 0, 160, 100);
        Buffer_Draw_Stamp_Clip(&page, &setB[0], 1, 110, 10, nullptr, 0, 0, 160, 100);
        unsigned long long uploads = GpuRender_GetTileUploads() - before;
        if (uploads != 4) {
            printf("FAIL tile reload setup: expected 4 uploads, got %llu\n", uploads);
            ok = false;
        }
        GpuRender_SyncToCPU(&page);
    }

    // Replace the pixels at setA's address in place.
    unsigned char setAFlags[2] = {0, 1};
    unsigned char setAMap[2] = {0, 1};
    Write_Tileset_At(setA, tileWidth, tileHeight, 2, 44, 40, 42, setAFlags, setAMap, 241);
    Reset_Tile_Test_Range(setA);

    std::vector<unsigned char> gpuResult;
    unsigned long long uploadsOther = 0;
    unsigned long long uploadsReloaded = 0;
    {
        GraphicBufferClass page(160, 100);
        Fill_Pattern(page, 85);
        GpuRender_SetBackend(gpuBackend);
        unsigned long long beforeOther = GpuRender_GetTileUploads();
        Buffer_Draw_Stamp_Clip(&page, &setB[0], 0, 80, 10, nullptr, 0, 0, 160, 100);
        Buffer_Draw_Stamp_Clip(&page, &setB[0], 1, 110, 10, nullptr, 0, 0, 160, 100);
        uploadsOther = GpuRender_GetTileUploads() - beforeOther;
        unsigned long long beforeReloaded = GpuRender_GetTileUploads();
        Buffer_Draw_Stamp_Clip(&page, &setA[0], 0, 10, 10, nullptr, 0, 0, 160, 100);
        Buffer_Draw_Stamp_Clip(&page, &setA[0], 1, 40, 10, nullptr, 0, 0, 160, 100);
        uploadsReloaded = GpuRender_GetTileUploads() - beforeReloaded;
        GpuRender_SyncToCPU(&page);
        Read_Buffer(page, gpuResult);
    }
    if (uploadsOther != 0) {
        printf("FAIL tile reload: tiles outside the range were uploaded again (%llu)\n", uploadsOther);
        ok = false;
    } else {
        printf("ok   tiles outside the reset range stay cached\n");
    }
    if (uploadsReloaded != 2) {
        printf("FAIL tile reload: reloaded tiles uploaded %llu times, expected 2\n", uploadsReloaded);
        ok = false;
    } else {
        printf("ok   tiles in the reset range are uploaded again\n");
    }

    std::vector<unsigned char> cpuResult;
    {
        GraphicBufferClass page(160, 100);
        Fill_Pattern(page, 85);
        GpuRender_SetBackend(nullptr);
        Buffer_Draw_Stamp_Clip(&page, &setB[0], 0, 80, 10, nullptr, 0, 0, 160, 100);
        Buffer_Draw_Stamp_Clip(&page, &setB[0], 1, 110, 10, nullptr, 0, 0, 160, 100);
        Buffer_Draw_Stamp_Clip(&page, &setA[0], 0, 10, 10, nullptr, 0, 0, 160, 100);
        Buffer_Draw_Stamp_Clip(&page, &setA[0], 1, 40, 10, nullptr, 0, 0, 160, 100);
        Read_Buffer(page, cpuResult);
    }
    GpuRender_SetBackend(gpuBackend);
    ok &= Compare_Bytes("tile reload same address pixels", gpuResult, cpuResult, 160, 100);
    Reset_Tile_Test_Range(setA);
    Reset_Tile_Test_Range(setB);
    return ok;
}

static bool Write_Test_Mix(char const* name, std::vector<unsigned char> const& data)
{
    std::vector<unsigned char> header(18);
    Write_LE16(header, 0, 1);
    Write_LE32(header, 2, (unsigned)data.size());
    Write_LE32(header, 6, 1);
    Write_LE32(header, 10, 0);
    Write_LE32(header, 14, (unsigned)data.size());
    FILE* file = fopen(name, "wb");
    if (file == nullptr) {
        return false;
    }
    bool ok = fwrite(&header[0], 1, header.size(), file) == header.size()
              && fwrite(&data[0], 1, data.size(), file) == data.size();
    return fclose(file) == 0 && ok;
}

// Loads two mixfiles into the same buffer, as a change of theater does.
static bool Test_Tile_Reload_Mixfile()
{
    char const* name = "gputest.mix";
    std::vector<unsigned char> sets[2] = {Make_Tileset(24, 24, 2, 301), Make_Tileset(24, 24, 2, 331)};
    std::vector<unsigned char> memory(sets[0].size());
    Buffer buffer(&memory[0], (int)memory.size());
    bool ok = true;

    for (int i = 0; i < 2; ++i) {
        std::vector<unsigned char> result[2];
        for (int pass = 0; pass < 2; ++pass) {
            GpuRender_SetBackend(gpuBackend);
            GraphicBufferClass page(160, 100);
            Fill_Pattern(page, 90);
            unsigned char const* tiles = &sets[i][0];
            if (pass == 0) {
                if (!Write_Test_Mix(name, sets[i])) {
                    printf("FAIL mixfile reload: can't write the test file\n");
                    return false;
                }
                MixFileClass<RawFileClass> mix(name);
                if (!mix.Cache(&buffer)) {
                    printf("FAIL mixfile reload: can't cache the test file\n");
                    remove(name);
                    return false;
                }
                tiles = &memory[0];
                Buffer_Draw_Stamp_Clip(&page, tiles, 0, 10, 10, nullptr, 0, 0, 160, 100);
                Buffer_Draw_Stamp_Clip(&page, tiles, 1, 40, 10, nullptr, 0, 0, 160, 100);
                GpuRender_SyncToCPU(&page);
            } else {
                GpuRender_SetBackend(nullptr);
                Buffer_Draw_Stamp_Clip(&page, tiles, 0, 10, 10, nullptr, 0, 0, 160, 100);
                Buffer_Draw_Stamp_Clip(&page, tiles, 1, 40, 10, nullptr, 0, 0, 160, 100);
            }
            Read_Buffer(page, result[pass]);
        }
        GpuRender_SetBackend(gpuBackend);
        ok &= Compare_Bytes(i == 0 ? "first mixfile tiles" : "second mixfile tiles at the same address",
                            result[0],
                            result[1],
                            160,
                            100);
    }
    remove(name);
    Reset_Tile_Test_Range(sets[0]);
    Reset_Tile_Test_Range(sets[1]);
    return ok;
}

static bool Test_Tile_Reload_Header()
{
    std::vector<unsigned char> storage(4096, 0);
    bool ok = true;

    Reset_Tile_Test_Range(storage);
    {
        // First tile set: 16x16 tiles, flags at 40, map at 48, pixels at 64.
        unsigned char flags[4] = {0, 1, 0, 1};
        unsigned char map[4] = {0, 1, 2, 3};
        Write_Tileset_At(storage, 16, 16, 4, 64, 40, 48, flags, map, 151);
        GraphicBufferClass page(160, 100);
        Fill_Pattern(page, 86);
        GpuRender_SetBackend(gpuBackend);
        Buffer_Draw_Stamp_Clip(&page, &storage[0], 0, 12, 12, nullptr, 0, 0, 160, 100);
        Buffer_Draw_Stamp_Clip(&page, &storage[0], 1, 40, 12, nullptr, 0, 0, 160, 100);
        GpuRender_SyncToCPU(&page);
    }

    // Replace the whole tile set at the same address: 24x24 tiles, flags at 80,
    // map at 100, pixels at 200, with different transparency flags and a permuted map.
    memset(&storage[0], 0, storage.size());
    unsigned char flags[4] = {1, 0, 1, 0};
    unsigned char map[4] = {2, 3, 0, 1};
    Write_Tileset_At(storage, 24, 24, 4, 200, 80, 100, flags, map, 181);
    Reset_Tile_Test_Range(storage);

    std::vector<unsigned char> gpuResult;
    {
        GraphicBufferClass page(160, 100);
        Fill_Pattern(page, 87);
        GpuRender_SetBackend(gpuBackend);
        Buffer_Draw_Stamp_Clip(&page, &storage[0], 0, 12, 12, nullptr, 0, 0, 160, 100);
        Buffer_Draw_Stamp_Clip(&page, &storage[0], 1, 40, 12, nullptr, 0, 0, 160, 100);
        Buffer_Draw_Stamp_Clip(&page, &storage[0], 2, 70, 12, nullptr, 0, 0, 160, 100);
        GpuRender_SyncToCPU(&page);
        Read_Buffer(page, gpuResult);
    }
    std::vector<unsigned char> cpuResult;
    {
        GraphicBufferClass page(160, 100);
        Fill_Pattern(page, 87);
        GpuRender_SetBackend(nullptr);
        Reset_Stamp_Tileset(&storage[0], storage.size());
        Buffer_Draw_Stamp_Clip(&page, &storage[0], 0, 12, 12, nullptr, 0, 0, 160, 100);
        Buffer_Draw_Stamp_Clip(&page, &storage[0], 1, 40, 12, nullptr, 0, 0, 160, 100);
        Buffer_Draw_Stamp_Clip(&page, &storage[0], 2, 70, 12, nullptr, 0, 0, 160, 100);
        Read_Buffer(page, cpuResult);
    }
    GpuRender_SetBackend(gpuBackend);
    ok &= Compare_Bytes("tile set header reload at same address", gpuResult, cpuResult, 160, 100);
    Reset_Tile_Test_Range(storage);
    return ok;
}

static bool Test_Coordinate_Remap()
{
    const int pageWidth = 128;
    const int pageHeight = 100;
    const int destX = 20;
    const int destY = 10;
    const int destWidth = 64;
    const int destHeight = 64;
    const int shadeCount = 16;
    bool ok = true;

    GraphicBufferClass page(pageWidth, pageHeight);
    Fill_Pattern(page, 88);
    unsigned char* pagePixels = static_cast<unsigned char*>(page.Get_Shadow_Data());
    pagePixels[destY * pageWidth + destX] = 0;
    pagePixels[(destY + 30) * pageWidth + (destX + 40)] = 200;
    std::vector<unsigned char> inputData;
    Read_Buffer(page, inputData);

    std::vector<unsigned char> lut((size_t)destWidth * destHeight * 3);
    std::vector<unsigned char> tables((size_t)shadeCount * 256);
    for (int s = 0; s < shadeCount; ++s) {
        for (int i = 0; i < 256; ++i) {
            tables[(size_t)s * 256 + i] = (unsigned char)(((i * 37) + (s * 53) + 11) & 0xFF);
        }
    }
    tables[5 * 256 + 0] = 77;
    tables[9 * 256 + 200] = 0;
    tables[3 * 256 + 0] = 0;

    for (int yi = 0; yi < destHeight; ++yi) {
        for (int xi = 0; xi < destWidth; ++xi) {
            size_t index = ((size_t)yi * destWidth + xi) * 3;
            lut[index + 0] = (unsigned char)((xi * 13 + yi * 5 + 3) % 100);
            lut[index + 1] = (unsigned char)((xi * 7 + yi * 11 + 2) % 85);
            lut[index + 2] = (unsigned char)((xi + yi * 3) % shadeCount);
        }
    }
    // Index 0 as input, mapped to a nonzero result.
    lut[0 * 3 + 0] = 0;
    lut[0 * 3 + 1] = 0;
    lut[0 * 3 + 2] = 5;
    // A nonzero input mapped to result index 0.
    lut[1 * 3 + 0] = 40;
    lut[1 * 3 + 1] = 30;
    lut[1 * 3 + 2] = 9;
    // Index 0 as input and as result.
    lut[2 * 3 + 0] = 0;
    lut[2 * 3 + 1] = 0;
    lut[2 * 3 + 2] = 3;

    std::vector<unsigned char> expected = inputData;
    for (int yi = 0; yi < destHeight; ++yi) {
        for (int xi = 0; xi < destWidth; ++xi) {
            const unsigned char* entry = &lut[((size_t)yi * destWidth + xi) * 3];
            int srcX = destX + entry[0];
            int srcY = destY + entry[1];
            unsigned char pixel = inputData[(size_t)srcY * pageWidth + srcX];
            expected[(size_t)(destY + yi) * pageWidth + (destX + xi)] = tables[(size_t)entry[2] * 256 + pixel];
        }
    }

    GpuRender_SetBackend(gpuBackend);
    Buffer_Put_Pixel(&page, 0, 0, inputData[0]);
    unsigned long long readbacksBefore = GpuRender_GetReadbacks();
    unsigned long long uploadsBefore = GpuRender_GetPageUploads();
    bool drawn = GpuRender_CoordinateRemap(page, destX, destY, destWidth, destHeight, &lut[0], &tables[0], shadeCount);
    unsigned long long readbacks = GpuRender_GetReadbacks() - readbacksBefore;
    unsigned long long uploads = GpuRender_GetPageUploads() - uploadsBefore;
    if (!drawn) {
        printf("FAIL vortex remap: GPU path returned false\n");
        ok = false;
    }
    if (readbacks != 0 || uploads != 0) {
        printf("FAIL vortex remap: readbacks=%llu page uploads=%llu\n", readbacks, uploads);
        ok = false;
    } else if (drawn) {
        printf("ok   vortex remap uses no readbacks or page uploads\n");
    }
    GpuRender_SyncToCPU(&page);
    std::vector<unsigned char> gpuResult;
    Read_Buffer(page, gpuResult);
    ok &= Compare_Bytes("vortex remap pixels", gpuResult, expected, pageWidth, pageHeight);
    return ok;
}

static bool Test_Coordinate_Remap_Out_Of_Bounds()
{
    const int width = 64;
    const int height = 64;
    const int shades = 16;
    bool ok = true;

    GpuRender_SetBackend(gpuBackend);
    GraphicBufferClass page(80, 80);
    Fill_Pattern(page, 89);
    Buffer_Put_Pixel(&page, 0, 0, 9);

    std::vector<unsigned char> lut((size_t)width * height * 3);
    std::vector<unsigned char> tables((size_t)shades * 256);
    memset(&tables[0], 0x5A, tables.size());

    // Every source lies outside the buffer, and the destination hangs over its edge.
    for (size_t i = 0; i < (size_t)width * height; ++i) {
        lut[i * 3 + 0] = 255;
        lut[i * 3 + 1] = 255;
        lut[i * 3 + 2] = (unsigned char)(i % shades);
    }
    if (!GpuRender_CoordinateRemap(page, 60, 60, width, height, &lut[0], &tables[0], shades)) {
        printf("FAIL vortex remap out of bounds: outside sources were not handled\n");
        ok = false;
    }

    // Valid sources, with the destination still extending past the buffer.
    for (size_t i = 0; i < (size_t)width * height; ++i) {
        lut[i * 3 + 0] = (unsigned char)(i % 16);
        lut[i * 3 + 1] = (unsigned char)((i / 16) % 16);
        lut[i * 3 + 2] = (unsigned char)(i % shades);
    }
    if (!GpuRender_CoordinateRemap(page, 60, 60, width, height, &lut[0], &tables[0], shades)) {
        printf("FAIL vortex remap out of bounds: clipped destination was not handled\n");
        ok = false;
    }
    GpuRender_SyncToCPU(&page);
    if (ok) {
        printf("ok   vortex remap handles entries outside the buffer\n");
    }
    return ok;
}

static std::vector<unsigned char> Make_Test_Font()
{
    const int charCount = 128;
    const int headerSize = 20;
    const int datalistOffset = headerSize;
    const int widthOffset = datalistOffset + charCount * 2;
    const int lineOffset = widthOffset + charCount;
    const int glyphOffset = lineOffset + charCount * 2;
    const int glyphHeight = 4;
    const int glyphWidth = 4;
    const int glyphBytes = glyphHeight * 2;
    const int totalSize = glyphOffset + charCount * glyphBytes;
    std::vector<unsigned char> font(totalSize, 0);
    auto put16 = [&font](int offset, unsigned value) {
        font[offset] = (unsigned char)(value & 0xFF);
        font[offset + 1] = (unsigned char)((value >> 8) & 0xFF);
    };
    put16(0, (unsigned)totalSize);
    font[2] = 0;
    font[3] = 5;
    put16(4, 16);
    put16(6, (unsigned)datalistOffset);
    put16(8, (unsigned)widthOffset);
    put16(10, 0);
    put16(12, (unsigned)lineOffset);
    put16(14, 0x1012);
    font[16] = 0;
    font[17] = (unsigned char)(charCount - 1);
    font[18] = 6;
    font[19] = (unsigned char)glyphWidth;
    for (int c = 0; c < charCount; ++c) {
        int glyph = glyphOffset + c * glyphBytes;
        put16(datalistOffset + c * 2, (unsigned)glyph);
        font[widthOffset + c] = (unsigned char)glyphWidth;
        put16(lineOffset + c * 2, (unsigned)((glyphHeight << 8) | 1));
        for (int row = 0; row < glyphHeight; ++row) {
            for (int half = 0; half < 2; ++half) {
                unsigned char packed = 0;
                for (int p = 0; p < 2; ++p) {
                    int pixel = half * 2 + p;
                    int t = c * 7 + row * 11 + pixel * 3;
                    unsigned nibble = (t % 4 == 0) ? 0 : ((t % 5 == 0) ? 2 : 1);
                    packed |= (unsigned char)(nibble << (p * 4));
                }
                font[glyph + row * 2 + half] = packed;
            }
        }
    }
    return font;
}

static bool Test_Text()
{
    std::vector<unsigned char> font = Make_Test_Font();
    FontPtr = &font[0];
    FontXSpacing = 1;
    FontYSpacing = 1;
    bool ok = true;

    ok &= Check(
        "text foreground only", 160, 100, [](GraphicBufferClass& gb) { Buffer_Print(&gb, "ABC", 5, 5, 12, 0); }, 51);

    ok &= Check(
        "text with background", 160, 100, [](GraphicBufferClass& gb) { Buffer_Print(&gb, "AB", 5, 5, 12, 7); }, 52);

    ok &= Check(
        "text line breaks",
        160,
        100,
        [](GraphicBufferClass& gb) {
            Buffer_Print(&gb, "A\nBC", 10, 5, 12, 7);
            Buffer_Print(&gb, "D\rEF", 10, 40, 9, 0);
        },
        53);

    ok &= Check(
        "text wrapping",
        160,
        100,
        [](GraphicBufferClass& gb) { Buffer_Print(&gb, "ABCDEFGHIJKLMNOPQRSTUVWXYZ", 100, 4, 12, 5); },
        54);

    ok &= Check(
        "text bottom overflow",
        160,
        100,
        [](GraphicBufferClass& gb) {
            Buffer_Put_Pixel(&gb, 2, 2, 200);
            Buffer_Print(&gb, "AB\nCD", 5, 94, 12, 5);
            Buffer_Print(&gb, "EFGHIJKLMNOPQRSTUVWXYZ", 100, 94, 9, 4);
            Buffer_Print(&gb, "XY", 5, 95, 12, 5);
        },
        55);

    ok &= Check(
        "text wrapping bottom edge",
        160,
        100,
        [](GraphicBufferClass& gb) { Buffer_Print(&gb, "ABCDEFGHIJKLMNOPQRSTUVWXYZ", 20, 91, 9, 0); },
        56);

    FontPtr = nullptr;
    return ok;
}

static unsigned char Zoom_Map_Value(int x, int y)
{
    return (unsigned char)(40 + (x * 7 + y * 11) % 160);
}

static void Make_Zoom_Palette(unsigned char* palette, unsigned seed)
{
    for (int i = 0; i < 256; ++i) {
        palette[i * 3 + 0] = (unsigned char)((i * 7 + seed * 11) & 0x3F);
        palette[i * 3 + 1] = (unsigned char)((i * 13 + seed * 5) & 0x3F);
        palette[i * 3 + 2] = (unsigned char)((i * 29 + seed * 3) & 0x3F);
    }
}

static void Clear_TestTarget(SDL_Texture* target, int width, int height)
{
    SDL_SetRenderTarget(testRenderer, target);
    SDL_SetRenderDrawBlendMode(testRenderer, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(testRenderer, 0, 0, 0, 255);
    SDL_RenderClear(testRenderer);
    (void)width;
    (void)height;
}

static bool Read_TestTexture(SDL_Texture* texture, int width, int height, std::vector<unsigned char>& out)
{
    out.resize((size_t)width * height * 4);
    SDL_Texture* previous = SDL_GetRenderTarget(testRenderer);
    if (!SDL_SetRenderTarget(testRenderer, texture)) {
        return false;
    }
    SDL_Rect rect = {0, 0, width, height};
    SDL_Surface* surface = SDL_RenderReadPixels(testRenderer, &rect);
    bool ok = false;
    if (surface != nullptr && surface->pixels != nullptr && surface->w == width && surface->h == height) {
        const unsigned char* src = (const unsigned char*)surface->pixels;
        for (int y = 0; y < height; ++y) {
            memcpy(&out[(size_t)y * width * 4], src + (size_t)y * surface->pitch, (size_t)width * 4);
        }
        ok = true;
    }
    if (surface != nullptr) {
        SDL_DestroySurface(surface);
    }
    SDL_SetRenderTarget(testRenderer, previous);
    return ok;
}

static void Build_Zoom_Expected(std::vector<unsigned char> const& mapData,
                                std::vector<unsigned char> const& pageData,
                                int width,
                                int height,
                                unsigned char const* palette,
                                int areaX,
                                int areaY,
                                int frameWidth,
                                int frameHeight,
                                std::vector<unsigned char>& expectedRGB,
                                std::vector<unsigned char>& expectedMask)
{
    expectedRGB.assign((size_t)frameWidth * frameHeight * 3, 0);
    expectedMask.assign((size_t)width * height, 0);
    int runs = width / 4;
    for (int y = 0; y < height; ++y) {
        for (int run = 0; run < runs; ++run) {
            int start = run * 4;
            int end = run == runs - 1 ? width : (run + 1) * 4;
            bool same = true;
            for (int x = start; x < end; ++x) {
                if (pageData[(size_t)y * width + x] != mapData[(size_t)y * width + x]) {
                    same = false;
                }
            }
            for (int x = start; x < end; ++x) {
                unsigned char interfacePixel = same ? 0 : 255;
                expectedMask[(size_t)y * width + x] = interfacePixel;
                unsigned char index = interfacePixel ? pageData[(size_t)y * width + x] : mapData[(size_t)y * width + x];
                int tx = areaX + x;
                int ty = areaY + y;
                if (tx >= 0 && ty >= 0 && tx < frameWidth && ty < frameHeight) {
                    size_t out = ((size_t)ty * frameWidth + tx) * 3;
                    expectedRGB[out + 0] = (unsigned char)(palette[index * 3 + 0] << 2);
                    expectedRGB[out + 1] = (unsigned char)(palette[index * 3 + 1] << 2);
                    expectedRGB[out + 2] = (unsigned char)(palette[index * 3 + 2] << 2);
                }
            }
        }
    }
}

static bool Compare_Zoom_RGB(const char* name,
                             std::vector<unsigned char> const& rgba,
                             std::vector<unsigned char> const& expectedRGB,
                             int width,
                             int height)
{
    size_t different = 0;
    int firstX = -1;
    int firstY = -1;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            size_t src = ((size_t)y * width + x) * 4;
            size_t dst = ((size_t)y * width + x) * 3;
            bool same = rgba[src + 0] == expectedRGB[dst + 0] && rgba[src + 1] == expectedRGB[dst + 1]
                        && rgba[src + 2] == expectedRGB[dst + 2];
            if (!same) {
                if (different == 0) {
                    firstX = x;
                    firstY = y;
                }
                ++different;
            }
        }
    }
    if (different != 0) {
        printf("FAIL %s: %zu of %d pixels differ (first at %d,%d)\n", name, different, width * height, firstX, firstY);
        return false;
    }
    printf("ok   %s\n", name);
    return true;
}

struct ZoomMod
{
    int x;
    int y;
    unsigned char value;
};

static bool Run_Zoom_Mask_Case(const char* name,
                               int width,
                               int height,
                               std::vector<ZoomMod> const& mods,
                               unsigned char const* palette)
{
    const int frameWidth = 40;
    const int frameHeight = 16;
    const int areaX = 2;
    const int areaY = 1;
    bool ok = true;

    GpuRender_SetBackend(gpuBackend);
    GraphicBufferClass zoomPage(frameWidth, frameHeight);
    GraphicBufferClass page(frameWidth, frameHeight);
    Buffer_Clear(&zoomPage, 0);
    Buffer_Clear(&page, 0);

    std::vector<unsigned char> mapData((size_t)width * height);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            mapData[(size_t)y * width + x] = Zoom_Map_Value(x, y);
        }
    }
    Buffer_To_Page(areaX, areaY, width, height, &mapData[0], &zoomPage);
    if (!GpuSDL3_ZoomCopyMap(&zoomPage, page, areaX, areaY, width, height, areaX, areaY, width, height)) {
        printf("FAIL %s: GPU zoom copy failed\n", name);
        return false;
    }

    std::vector<unsigned char> pageData = mapData;
    for (size_t i = 0; i < mods.size(); ++i) {
        Buffer_Put_Pixel(&page, areaX + mods[i].x, areaY + mods[i].y, mods[i].value);
        pageData[(size_t)mods[i].y * width + mods[i].x] = mods[i].value;
    }

    if (!GpuSDL3_ZoomShowLayer(&zoomPage, areaX, areaY, width, height, areaX, areaY, width, height)) {
        printf("FAIL %s: GPU zoom show failed\n", name);
        return false;
    }
    GpuSDL3_ZoomShiftLayer(0);

    SDL_Texture* target =
        SDL_CreateTexture(testRenderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, frameWidth, frameHeight);
    if (target == nullptr) {
        printf("FAIL %s: can't create test target\n", name);
        GpuSDL3_ZoomHideLayer();
        return false;
    }
    Clear_TestTarget(target, frameWidth, frameHeight);
    if (!GpuSDL3_RenderZoomLayer(page.Get_Shadow_Data(),
                                 {0.0f, 0.0f, (float)frameWidth, (float)frameHeight},
                                 frameWidth,
                                 frameHeight,
                                 SDL_SCALEMODE_NEAREST)) {
        printf("FAIL %s: GPU zoom render failed\n", name);
        SDL_SetRenderTarget(testRenderer, nullptr);
        SDL_DestroyTexture(target);
        GpuSDL3_ZoomHideLayer();
        return false;
    }

    std::vector<unsigned char> targetPixels;
    bool read_ok = Read_TestTexture(target, frameWidth, frameHeight, targetPixels);

    int maskWidth = 0;
    int maskHeight = 0;
    SDL_Texture* maskTexture = GpuSDL3_ZoomMaskTexture(&maskWidth, &maskHeight);
    std::vector<unsigned char> maskPixels;
    if (maskTexture == nullptr || maskWidth != width || maskHeight != height) {
        printf("FAIL %s: mask texture size mismatch (%dx%d)\n", name, maskWidth, maskHeight);
        ok = false;
    } else if (!Read_TestTexture(maskTexture, maskWidth, maskHeight, maskPixels)) {
        printf("FAIL %s: can't read the mask texture\n", name);
        ok = false;
    }

    SDL_SetRenderTarget(testRenderer, nullptr);
    SDL_DestroyTexture(target);
    GpuSDL3_ZoomHideLayer();
    GpuRender_SetBackend(gpuBackend);

    if (!read_ok) {
        printf("FAIL %s: can't read the rendered target\n", name);
        return false;
    }

    std::vector<unsigned char> expectedRGB;
    std::vector<unsigned char> expectedMask;
    Build_Zoom_Expected(
        mapData, pageData, width, height, palette, areaX, areaY, frameWidth, frameHeight, expectedRGB, expectedMask);

    if (maskTexture != nullptr && !maskPixels.empty()) {
        size_t maskDiff = 0;
        for (size_t i = 0; i < expectedMask.size(); ++i) {
            if (maskPixels[i * 4 + 3] != expectedMask[i]) {
                ++maskDiff;
            }
        }
        if (maskDiff != 0) {
            printf("FAIL %s: %zu mask pixels differ\n", name, maskDiff);
            int printed = 0;
            for (int y = 0; y < height && printed < 8; ++y) {
                for (int x = 0; x < width && printed < 8; ++x) {
                    unsigned char gpuAlpha = maskPixels[((size_t)y * width + x) * 4 + 3];
                    unsigned char expectedAlpha = expectedMask[(size_t)y * width + x];
                    if (gpuAlpha != expectedAlpha) {
                        printf("  mask %d,%d gpu=%u expected=%u\n", x, y, (unsigned)gpuAlpha, (unsigned)expectedAlpha);
                        ++printed;
                    }
                }
            }
            ok = false;
        }
    }
    ok &= Compare_Zoom_RGB(name, targetPixels, expectedRGB, frameWidth, frameHeight);
    return ok;
}

static bool Test_Zoom_Masks(unsigned char const* palette)
{
    bool ok = true;
    {
        std::vector<ZoomMod> mods;
        ZoomMod m = {5, 1, 200};
        mods.push_back(m);
        m = {6, 1, 201};
        mods.push_back(m);
        m = {17, 3, 77};
        mods.push_back(m);
        ok &= Run_Zoom_Mask_Case("zoom mask interface over map", 20, 6, mods, palette);
    }
    {
        std::vector<ZoomMod> mods;
        ZoomMod m = {6, 2, 0};
        mods.push_back(m);
        ok &= Run_Zoom_Mask_Case("zoom mask index 0 over map", 20, 4, mods, palette);
    }
    {
        std::vector<ZoomMod> mods;
        ZoomMod m = {4, 1, (unsigned char)(Zoom_Map_Value(4, 1) + 5)};
        mods.push_back(m);
        m = {5, 1, (unsigned char)(Zoom_Map_Value(5, 1) + 6)};
        mods.push_back(m);
        m = {6, 1, (unsigned char)(Zoom_Map_Value(6, 1) + 7)};
        mods.push_back(m);
        // Pixel 7 stays equal to the copy by accident; the run still counts as interface.
        ok &= Run_Zoom_Mask_Case("zoom mask single equal pixel", 20, 4, mods, palette);
    }
    {
        std::vector<ZoomMod> mods;
        ZoomMod m = {8, 2, 211};
        mods.push_back(m);
        m = {1, 3, 99};
        mods.push_back(m);
        ok &= Run_Zoom_Mask_Case("zoom mask width not multiple of 4", 10, 5, mods, palette);
    }
    {
        std::vector<ZoomMod> mods;
        ZoomMod m = {0, 0, (unsigned char)(Zoom_Map_Value(0, 0) + 1)};
        mods.push_back(m);
        m = {4, 1, (unsigned char)(Zoom_Map_Value(4, 1) - 1)};
        mods.push_back(m);
        ok &= Run_Zoom_Mask_Case("zoom mask difference one both directions", 16, 4, mods, palette);
    }
    {
        ok &= Run_Zoom_Mask_Case("zoom mask no interface", 12, 3, std::vector<ZoomMod>(), palette);
    }
    return ok;
}

static bool Check_Zoom_Copy_Identity(const char* name,
                                     int sourceX,
                                     int sourceY,
                                     int viewWidth,
                                     int viewHeight,
                                     int destX,
                                     int destY,
                                     int destWidth,
                                     int destHeight)
{
    const int pageWidth = 80;
    const int pageHeight = 60;
    bool ok = true;

    GpuRender_SetBackend(gpuBackend);
    GraphicBufferClass zoomPage(pageWidth, pageHeight);
    GraphicBufferClass page(pageWidth, pageHeight);
    Buffer_Clear(&zoomPage, 0);
    Buffer_Clear(&page, 0);

    std::vector<unsigned char> sourceData((size_t)viewWidth * viewHeight);
    for (int y = 0; y < viewHeight; ++y) {
        for (int x = 0; x < viewWidth; ++x) {
            sourceData[(size_t)y * viewWidth + x] = (unsigned char)(1 + (x * 13 + y * 7 + 3) % 255);
        }
    }
    Buffer_To_Page(sourceX, sourceY, viewWidth, viewHeight, &sourceData[0], &zoomPage);
    if (!GpuSDL3_ZoomCopyMap(
            &zoomPage, page, sourceX, sourceY, viewWidth, viewHeight, destX, destY, destWidth, destHeight)) {
        printf("FAIL %s: GPU zoom copy failed\n", name);
        return false;
    }

    GpuRender_SyncToCPU(&page);
    const unsigned char* shadow = (const unsigned char*)page.Get_Shadow_Data();
    int pitch = page.Get_Shadow_Pitch();
    int copyWidth = 0;
    int copyHeight = 0;
    SDL_Texture* copyTexture = GpuSDL3_ZoomCopyTexture(&copyWidth, &copyHeight);
    std::vector<unsigned char> copyPixels;
    bool read_ok = copyTexture != nullptr && copyWidth == destWidth && copyHeight == destHeight
                   && Read_TestTexture(copyTexture, copyWidth, copyHeight, copyPixels);
    if (!read_ok) {
        printf("FAIL %s: can't read the copy texture (%dx%d)\n", name, copyWidth, copyHeight);
        return false;
    }

    size_t different = 0;
    int firstX = -1;
    int firstY = -1;
    for (int y = 0; y < destHeight; ++y) {
        for (int x = 0; x < destWidth; ++x) {
            unsigned char pageIndex = shadow[(size_t)(destY + y) * pitch + destX + x];
            unsigned char copyIndex = copyPixels[((size_t)y * destWidth + x) * 4];
            if (pageIndex != copyIndex) {
                if (different == 0) {
                    firstX = x;
                    firstY = y;
                }
                ++different;
            }
        }
    }
    SDL_SetRenderTarget(testRenderer, nullptr);
    GpuSDL3_ZoomHideLayer();
    if (different != 0) {
        printf("FAIL %s: %zu of %d page/copy pixels differ (first at %d,%d)\n",
               name,
               different,
               destWidth * destHeight,
               firstX,
               firstY);
        return false;
    }
    printf("ok   %s\n", name);
    return ok;
}

static bool Test_Zoom_Copy(unsigned char const* palette)
{
    GpuSDL3_UpdatePalette(palette);
    bool ok = true;
    ok &= Check_Zoom_Copy_Identity("zoom copy identity zoom in", 2, 1, 12, 8, 4, 3, 24, 16);
    ok &= Check_Zoom_Copy_Identity("zoom copy identity zoom out", 2, 1, 24, 16, 4, 3, 12, 8);
    return ok;
}

static bool Test_Zoom_Palette_Change(unsigned char const* paletteA, unsigned char const* paletteB)
{
    const int frameWidth = 40;
    const int frameHeight = 16;
    const int areaX = 2;
    const int areaY = 1;
    const int width = 16;
    const int height = 4;
    bool ok = true;

    GpuRender_SetBackend(gpuBackend);
    GraphicBufferClass zoomPage(frameWidth, frameHeight);
    GraphicBufferClass page(frameWidth, frameHeight);
    Buffer_Clear(&zoomPage, 0);
    Buffer_Clear(&page, 0);

    std::vector<unsigned char> mapData((size_t)width * height);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            mapData[(size_t)y * width + x] = Zoom_Map_Value(x, y);
        }
    }
    Buffer_To_Page(areaX, areaY, width, height, &mapData[0], &zoomPage);
    if (!GpuSDL3_ZoomCopyMap(&zoomPage, page, areaX, areaY, width, height, areaX, areaY, width, height)) {
        printf("FAIL zoom palette change: GPU zoom copy failed\n");
        return false;
    }
    std::vector<unsigned char> pageData = mapData;
    Buffer_Put_Pixel(&page, areaX + 5, areaY + 2, 211);
    pageData[(size_t)2 * width + 5] = 211;

    SDL_Texture* target =
        SDL_CreateTexture(testRenderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, frameWidth, frameHeight);
    if (target == nullptr) {
        GpuSDL3_ZoomHideLayer();
        printf("FAIL zoom palette change: can't create test target\n");
        return false;
    }
    SDL_FRect output = {0.0f, 0.0f, (float)frameWidth, (float)frameHeight};

    GpuSDL3_UpdatePalette(paletteA);
    if (!GpuSDL3_ZoomShowLayer(&zoomPage, areaX, areaY, width, height, areaX, areaY, width, height)) {
        printf("FAIL zoom palette change: GPU zoom show failed\n");
        SDL_DestroyTexture(target);
        GpuSDL3_ZoomHideLayer();
        return false;
    }
    Clear_TestTarget(target, frameWidth, frameHeight);
    bool render_ok =
        GpuSDL3_RenderZoomLayer(page.Get_Shadow_Data(), output, frameWidth, frameHeight, SDL_SCALEMODE_NEAREST);
    std::vector<unsigned char> pixelsA;
    render_ok = render_ok && Read_TestTexture(target, frameWidth, frameHeight, pixelsA);
    std::vector<unsigned char> expectedA;
    std::vector<unsigned char> expectedMask;
    Build_Zoom_Expected(
        mapData, pageData, width, height, paletteA, areaX, areaY, frameWidth, frameHeight, expectedA, expectedMask);
    if (!render_ok) {
        printf("FAIL zoom palette change: first render failed\n");
        ok = false;
    } else {
        ok &= Compare_Zoom_RGB("zoom palette A", pixelsA, expectedA, frameWidth, frameHeight);
    }

    // Change the palette without drawing the map or the copy again.
    GpuSDL3_UpdatePalette(paletteB);
    Clear_TestTarget(target, frameWidth, frameHeight);
    render_ok = GpuSDL3_RenderZoomLayer(page.Get_Shadow_Data(), output, frameWidth, frameHeight, SDL_SCALEMODE_NEAREST);
    std::vector<unsigned char> pixelsB;
    render_ok = render_ok && Read_TestTexture(target, frameWidth, frameHeight, pixelsB);
    std::vector<unsigned char> expectedB;
    Build_Zoom_Expected(
        mapData, pageData, width, height, paletteB, areaX, areaY, frameWidth, frameHeight, expectedB, expectedMask);
    if (!render_ok) {
        printf("FAIL zoom palette change: second render failed\n");
        ok = false;
    } else {
        ok &= Compare_Zoom_RGB("zoom palette B", pixelsB, expectedB, frameWidth, frameHeight);
        bool changed = pixelsA != pixelsB;
        if (!changed) {
            printf("FAIL zoom palette change: palette change had no effect\n");
            ok = false;
        } else {
            printf("ok   zoom palette change applied without redrawing the map\n");
        }
    }

    SDL_SetRenderTarget(testRenderer, nullptr);
    SDL_DestroyTexture(target);
    GpuSDL3_ZoomHideLayer();
    return ok;
}

static bool Test_Zoom_No_Copyback(unsigned char const* palette)
{
    const int frameWidth = 40;
    const int frameHeight = 16;
    const int areaX = 2;
    const int areaY = 1;
    const int width = 20;
    const int height = 6;
    bool ok = true;

    GpuRender_SetBackend(gpuBackend);
    GpuSDL3_UpdatePalette(palette);

    GraphicBufferClass zoomPage(frameWidth, frameHeight);
    GraphicBufferClass page(frameWidth, frameHeight);
    Buffer_Clear(&zoomPage, 0);
    Buffer_Clear(&page, 0);
    std::vector<unsigned char> mapData((size_t)width * height);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            mapData[(size_t)y * width + x] = Zoom_Map_Value(x, y);
        }
    }
    Buffer_To_Page(areaX, areaY, width, height, &mapData[0], &zoomPage);

    SDL_Texture* target =
        SDL_CreateTexture(testRenderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, frameWidth, frameHeight);
    if (target == nullptr) {
        printf("FAIL zoom no copyback: can't create test target\n");
        return false;
    }
    Clear_TestTarget(target, frameWidth, frameHeight);
    SDL_FRect output = {0.0f, 0.0f, (float)frameWidth, (float)frameHeight};

    unsigned long long readbacksBefore = GpuRender_GetReadbacks();
    unsigned long long uploadsBefore = GpuRender_GetPageUploads();
    unsigned long long firstReadbacks = 0;
    unsigned long long firstUploads = 0;
    for (int frame = 0; frame < 10; ++frame) {
        Buffer_Put_Pixel(&zoomPage, areaX + (frame % width), areaY + (frame % height), (unsigned char)(50 + frame));
        if (!GpuSDL3_ZoomCopyMap(&zoomPage, page, areaX, areaY, width, height, areaX, areaY, width, height)
            || !GpuSDL3_ZoomShowLayer(&zoomPage, areaX, areaY, width, height, areaX, areaY, width, height)
            || !GpuSDL3_RenderZoomLayer(
                page.Get_Shadow_Data(), output, frameWidth, frameHeight, SDL_SCALEMODE_NEAREST)) {
            printf("FAIL zoom no copyback: frame %d failed\n", frame);
            ok = false;
            break;
        }
        if (frame == 0) {
            firstReadbacks = GpuRender_GetReadbacks() - readbacksBefore;
            firstUploads = GpuRender_GetPageUploads() - uploadsBefore;
        }
    }
    unsigned long long readbacks = GpuRender_GetReadbacks() - readbacksBefore;
    unsigned long long uploads = GpuRender_GetPageUploads() - uploadsBefore;
    printf("zoomed frames: first frame readbacks=%llu page uploads=%llu; 10 frames readbacks=%llu page uploads=%llu\n",
           firstReadbacks,
           firstUploads,
           readbacks,
           uploads);
    if (readbacks != 0 || uploads != 0 || firstReadbacks != 0 || firstUploads != 0) {
        printf("FAIL zoom frames did readbacks or page uploads\n");
        ok = false;
    } else {
        printf("ok   zoomed frames use no readbacks or page uploads\n");
    }

    SDL_SetRenderTarget(testRenderer, nullptr);
    SDL_DestroyTexture(target);
    GpuSDL3_ZoomHideLayer();
    GpuRender_SetBackend(gpuBackend);
    return ok;
}

static bool Test_Saved_Area()
{
    const int width = 160;
    const int height = 100;
    bool ok = true;

    // Save, overdraw and restore: the whole page equals the original, including
    // index 0 pixels.
    {
        GraphicBufferClass page(width, height);
        Fill_Pattern(page, 41);
        GpuRender_SetBackend(gpuBackend);
        Buffer_Fill_Rect(&page, 30, 20, 120, 80, 55);
        Buffer_Draw_Line(&page, 5, 5, 155, 95, 88);
        GpuRender_SyncToCPU(&page);
        std::vector<unsigned char> original;
        Read_Buffer(page, original);

        // A GPU draw that leaves the pixels unchanged but makes the shadow stale,
        // so a readback on save would show in the counter.
        Buffer_Put_Pixel(&page, 0, 0, original[0]);
        unsigned long long readbacksBefore = GpuRender_GetReadbacks();
        unsigned long long uploadsBefore = GpuRender_GetPageUploads();

        SavedArea area;
        area.Save(page, 20, 15, 60, 40);
        if (!area.Is_Saved()) {
            printf("FAIL saved area: save reported nothing saved\n");
            ok = false;
        }
        Buffer_Fill_Rect(&page, 20, 15, 79, 54, 77);
        Buffer_Draw_Line(&page, 20, 15, 79, 54, 99);
        area.Restore(page);

        unsigned long long readbacks = GpuRender_GetReadbacks() - readbacksBefore;
        unsigned long long uploads = GpuRender_GetPageUploads() - uploadsBefore;
        if (readbacks != 0 || uploads != 0) {
            printf("FAIL saved area: save/restore readbacks=%llu page uploads=%llu\n", readbacks, uploads);
            ok = false;
        } else {
            printf("ok   saved area save and restore use no readbacks or page uploads\n");
        }

        GpuRender_SyncToCPU(&page);
        std::vector<unsigned char> result;
        Read_Buffer(page, result);
        ok &= Compare_Bytes("saved area exact", result, original, width, height);
    }

    // Two overlapping areas restored in reverse order.
    {
        GraphicBufferClass page(width, height);
        Fill_Pattern(page, 43);
        GpuRender_SetBackend(gpuBackend);
        Buffer_Fill_Rect(&page, 10, 10, 140, 80, 33);
        GpuRender_SyncToCPU(&page);
        std::vector<unsigned char> original;
        Read_Buffer(page, original);

        SavedArea outer;
        outer.Save(page, 10, 10, 100, 70);
        Buffer_Fill_Rect(&page, 10, 10, 109, 79, 44);
        GpuRender_SyncToCPU(&page);
        std::vector<unsigned char> middle;
        Read_Buffer(page, middle);

        SavedArea inner;
        inner.Save(page, 40, 30, 60, 40);
        Buffer_Fill_Rect(&page, 40, 30, 99, 69, 55);
        Buffer_Draw_Line(&page, 40, 30, 99, 69, 21);

        inner.Restore(page);
        GpuRender_SyncToCPU(&page);
        std::vector<unsigned char> afterInner;
        Read_Buffer(page, afterInner);
        ok &= Compare_Bytes("saved area nested inner", afterInner, middle, width, height);

        outer.Restore(page);
        GpuRender_SyncToCPU(&page);
        std::vector<unsigned char> afterOuter;
        Read_Buffer(page, afterOuter);
        ok &= Compare_Bytes("saved area nested outer", afterOuter, original, width, height);
    }

    // Restore to a second page.
    {
        GraphicBufferClass source(width, height);
        GraphicBufferClass target(width, height);
        Fill_Pattern(source, 47);
        Fill_Pattern(target, 53);
        GpuRender_SetBackend(gpuBackend);
        Buffer_Fill_Rect(&source, 25, 15, 105, 75, 66);
        GpuRender_SyncToCPU(&source);
        std::vector<unsigned char> sourcePixels;
        Read_Buffer(source, sourcePixels);

        SavedArea area;
        area.Save(source, 30, 20, 70, 45);
        area.Restore(target);
        GpuRender_SyncToCPU(&target);
        std::vector<unsigned char> result;
        Read_Buffer(target, result);

        std::vector<unsigned char> expected;
        {
            GraphicBufferClass expectedPage(width, height);
            Fill_Pattern(expectedPage, 53);
            Read_Buffer(expectedPage, expected);
        }
        for (int y = 20; y < 65; ++y) {
            for (int x = 30; x < 100; ++x) {
                expected[(size_t)y * width + x] = sourcePixels[(size_t)y * width + x];
            }
        }
        ok &= Compare_Bytes("saved area second page", result, expected, width, height);
    }

    return ok;
}

static bool Test_Saved_Area_Outside()
{
    const int width = 160;
    const int height = 100;
    bool ok = true;
    struct OutsideCase
    {
        int x;
        int y;
        int w;
        int h;
        char const* name;
    };
    OutsideCase const cases[] = {
        {150, 90, 30, 30, "saved area partly outside"},
        {170, 20, 20, 20, "saved area right of page"},
        {20, 110, 20, 20, "saved area below page"},
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        OutsideCase const& c = cases[i];
        std::vector<unsigned char> gpuResult;
        std::vector<unsigned char> refResult;
        {
            GraphicBufferClass page(width, height);
            Fill_Pattern(page, 63);
            GpuRender_SetBackend(gpuBackend);
            Buffer_Put_Pixel(&page, 0, 0, 7);
            SavedArea area;
            area.Save(page, c.x, c.y, c.w, c.h);
            Buffer_Fill_Rect(&page, 0, 0, width - 1, height - 1, 77);
            area.Restore(page);
            GpuRender_SyncToCPU(&page);
            Read_Buffer(page, gpuResult);
        }
        {
            GraphicBufferClass page(width, height);
            Fill_Pattern(page, 63);
            GpuRender_SetBackend(nullptr);
            Buffer_Put_Pixel(&page, 0, 0, 7);
            std::vector<unsigned char> buffer((size_t)c.w * c.h, 0);
            page.To_Buffer(c.x, c.y, c.w, c.h, &buffer[0], (int)buffer.size());
            Buffer_Fill_Rect(&page, 0, 0, width - 1, height - 1, 77);
            if (page.Lock()) {
                Buffer_To_Page(c.x, c.y, c.w, c.h, &buffer[0], &page);
                page.Unlock();
            }
            Read_Buffer(page, refResult);
        }
        GpuRender_SetBackend(gpuBackend);
        ok &= Compare_Bytes(c.name, gpuResult, refResult, width, height);
    }
    return ok;
}

static bool Test_Saved_Area_CPU_Parity()
{
    const int width = 160;
    const int height = 100;
    std::vector<unsigned char> gpuResult;
    std::vector<unsigned char> cpuResult;

    for (int mode = 0; mode < 2; ++mode) {
        GpuRender_SetBackend(mode == 0 ? gpuBackend : nullptr);
        GraphicBufferClass page(width, height);
        Fill_Pattern(page, 57);

        SavedArea first;
        first.Save(page, 20, 20, 50, 40);
        Buffer_Fill_Rect(&page, 25, 25, 120, 90, 66);

        SavedArea left;
        left.Save(page, -5, 10, 25, 25);
        Buffer_Fill_Rect(&page, 0, 0, width - 1, height - 1, 88);
        left.Restore(page);
        first.Restore(page);

        SavedArea bottomRight;
        bottomRight.Save(page, 150, 90, 30, 30);
        Buffer_Fill_Rect(&page, 100, 50, 159, 99, 44);
        bottomRight.Restore(page);

        SavedArea empty;
        empty.Save(page, 200, 110, 20, 20);
        Buffer_Fill_Rect(&page, 0, 0, 10, 10, 33);
        empty.Restore(page);

        if (mode == 0) {
            GpuRender_SyncToCPU(&page);
            Read_Buffer(page, gpuResult);
        } else {
            Read_Buffer(page, cpuResult);
        }
    }
    GpuRender_SetBackend(gpuBackend);
    return Compare_Bytes("saved area gpu vs cpu", gpuResult, cpuResult, width, height);
}

static bool Test_Saved_Area_Loop()
{
    const int width = 160;
    const int height = 100;
    GraphicBufferClass page(width, height);
    Fill_Pattern(page, 71);
    GpuRender_SetBackend(gpuBackend);
    Buffer_Put_Pixel(&page, 0, 0, 5);

    struct AreaRect
    {
        int x;
        int y;
        int w;
        int h;
    };
    AreaRect const rects[3] = {
        {10, 10, 40, 30},
        {35, 25, 40, 30},
        {55, 15, 30, 40},
    };

    unsigned long long readbacksBefore = GpuRender_GetReadbacks();
    unsigned long long uploadsBefore = GpuRender_GetPageUploads();
    unsigned long long texturesAfterWarmup = 0;
    bool ok = true;
    for (int round = 0; round < 100; ++round) {
        bool roundOk = true;
        {
            SavedArea areas[3];
            for (int i = 0; i < 3; ++i) {
                areas[i].Save(page, rects[i].x, rects[i].y, rects[i].w, rects[i].h);
                if (!areas[i].Is_Saved()) {
                    roundOk = false;
                }
            }
            Buffer_Fill_Rect(&page, 0, 0, width - 1, height - 1, (unsigned char)(20 + round));
            Buffer_Draw_Line(&page, 0, 0, width - 1, height - 1, (unsigned char)(80 + round));
            for (int i = 2; i >= 0; --i) {
                areas[i].Restore(page);
            }
        }
        if (!roundOk) {
            printf("FAIL saved area loop: round %d did not save\n", round);
            ok = false;
        }
        if (round == 0) {
            texturesAfterWarmup = GpuRender_GetSavedAreaTextures();
        }
    }

    unsigned long long readbacks = GpuRender_GetReadbacks() - readbacksBefore;
    unsigned long long uploads = GpuRender_GetPageUploads() - uploadsBefore;
    unsigned long long textures = GpuRender_GetSavedAreaTextures();
    printf("saved area rounds: readbacks=%llu page uploads=%llu textures=%llu (after first round %llu)\n",
           readbacks,
           uploads,
           textures,
           texturesAfterWarmup);
    if (readbacks != 0 || uploads != 0) {
        printf("FAIL saved area loop did readbacks or page uploads\n");
        ok = false;
    }
    if (textures > texturesAfterWarmup) {
        printf("FAIL saved area loop created more textures every round\n");
        ok = false;
    }
    if (ok) {
        printf("ok   saved area loop reuses textures without readbacks or page uploads\n");
    }
    return ok;
}

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        printf("test_gpurender: skipped: SDL_Init failed: %s\n", SDL_GetError());
        return SKIP_EXIT_CODE;
    }

    SDL_Window* window = SDL_CreateWindow("gpurender test", 160, 100, SDL_WINDOW_HIDDEN);
    if (window == nullptr) {
        printf("test_gpurender: skipped: SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return SKIP_EXIT_CODE;
    }

    SDL_Renderer* renderer = SDL_CreateRenderer(window, "gpu");
    if (renderer == nullptr) {
        printf("test_gpurender: skipped: no SDL3 GPU renderer: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return SKIP_EXIT_CODE;
    }

    const char* driver = SDL_GetRendererName(renderer);
    if (driver == nullptr || strcmp(driver, "gpu") != 0 || SDL_GetGPURendererDevice(renderer) == nullptr) {
        printf("test_gpurender: skipped: no SDL3 GPU device (renderer '%s')\n", driver != nullptr ? driver : "none");
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return SKIP_EXIT_CODE;
    }

    if (!GpuSDL3_Init(renderer, 160, 100)) {
        printf("FAIL test_gpurender: GpuSDL3_Init failed: %s\n", SDL_GetError());
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    gpuBackend = GpuSDL3_Backend();
    testRenderer = renderer;
    if (gpuBackend == nullptr) {
        printf("FAIL test_gpurender: GpuSDL3_Init did not register a backend\n");
        GpuSDL3_Shutdown();
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    printf("test_gpurender: SDL3 renderer '%s', device '%s'\n",
           driver,
           SDL_GetGPUDeviceDriver(SDL_GetGPURendererDevice(renderer)));

    bool ok = true;

    ok &= Check("clear", 160, 100, [](GraphicBufferClass& gb) { Buffer_Clear(&gb, 37); });

    ok &= Check("fill", 160, 100, [](GraphicBufferClass& gb) {
        Buffer_Fill_Rect(&gb, 10, 12, 80, 70, 99);
        Buffer_Fill_Rect(&gb, -5, -3, 20, 15, 44);
        Buffer_Fill_Rect(&gb, 140, 85, 200, 130, 55);
    });

    ok &= Check("pixel", 160, 100, [](GraphicBufferClass& gb) {
        Buffer_Put_Pixel(&gb, 5, 6, 77);
        Buffer_Put_Pixel(&gb, 0, 0, 1);
        Buffer_Put_Pixel(&gb, 159, 99, 2);
        Buffer_Put_Pixel(&gb, -1, 0, 3);
        Buffer_Put_Pixel(&gb, 160, 0, 4);
    });

    ok &= Check("fat pixel", 160, 100, [](GraphicBufferClass& gb) {
        Fat_Put_Pixel(10, 10, 55, 7, gb);
        Fat_Put_Pixel(-3, 5, 66, 7, gb);
        Fat_Put_Pixel(20, -4, 77, 7, gb);
    });

    ok &= Check("lines", 160, 100, [](GraphicBufferClass& gb) {
        Buffer_Draw_Line(&gb, 10, 10, 150, 90, 21);
        Buffer_Draw_Line(&gb, -20, 50, 60, 50, 22);
        Buffer_Draw_Line(&gb, 80, -10, 80, 150, 23);
        Buffer_Draw_Line(&gb, -30, -20, 200, 150, 24);
        Buffer_Draw_Line(&gb, 150, 10, 20, 95, 25);
        Buffer_Draw_Line(&gb, -10, 99, -5, 100, 26);
        Buffer_Draw_Line(&gb, 170, 10, 190, 90, 27);
    });

    ok &= Check("blit opaque", 160, 100, [](GraphicBufferClass& gb) {
        GraphicBufferClass src(80, 60);
        Fill_Pattern(src, 9);
        Linear_Blit_To_Linear(&src, &gb, 3, 4, 10, 12, 50, 40, 0);
    });

    ok &= Check("blit transparent", 160, 100, [](GraphicBufferClass& gb) {
        GraphicBufferClass src(80, 60);
        Fill_Pattern(src, 9);
        Linear_Blit_To_Linear(&src, &gb, 3, 4, 10, 12, 50, 40, 1);
    });

    ok &= Check("blit overlapping opaque", 160, 100, [](GraphicBufferClass& gb) {
        Linear_Blit_To_Linear(&gb, &gb, 0, 0, 10, 12, 140, 80, 0);
        Linear_Blit_To_Linear(&gb, &gb, 50, 40, 5, 5, 100, 50, 0);
    });

    ok &= Check("blit overlapping transparent", 160, 100, [](GraphicBufferClass& gb) {
        Linear_Blit_To_Linear(&gb, &gb, 10, 12, 0, 0, 140, 80, 1);
        Linear_Blit_To_Linear(&gb, &gb, 40, 30, 15, 10, 100, 60, 1);
    });

    ok &= Check("remap", 160, 100, [](GraphicBufferClass& gb) {
        static unsigned char remap[256];
        for (int i = 0; i < 256; ++i) {
            remap[i] = (unsigned char)((i * 73 + 19) & 0xFF);
        }
        Buffer_Remap(&gb, 10, 12, 120, 70, remap);
        Buffer_Remap(&gb, -5, -5, 30, 30, remap);
    });

    ok &= Check("scale 1:1", 160, 100, [](GraphicBufferClass& gb) {
        GraphicBufferClass src(40, 30);
        Fill_Pattern(src, 13);
        Linear_Scale_To_Linear(&src, &gb, 0, 0, 12, 10, 40, 30, 40, 30, false, nullptr);
    });

    ok &= Check("scale 2:1", 160, 100, [](GraphicBufferClass& gb) {
        GraphicBufferClass src(40, 30);
        Fill_Pattern(src, 13);
        Linear_Scale_To_Linear(&src, &gb, 0, 0, 5, 4, 40, 30, 80, 60, false, nullptr);
    });

    ok &= Check("scale 2:1 transparent remap", 160, 100, [](GraphicBufferClass& gb) {
        static char remap[256];
        for (int i = 0; i < 256; ++i) {
            remap[i] = (char)((i * 41 + 3) & 0xFF);
        }
        GraphicBufferClass src(40, 30);
        Fill_Pattern(src, 13);
        Linear_Scale_To_Linear(&src, &gb, 0, 0, 5, 4, 40, 30, 80, 60, true, remap);
    });

    ok &= Check("to_page", 160, 100, [](GraphicBufferClass& gb) {
        std::vector<unsigned char> pixels;
        Fill_Pattern(pixels, 50, 40, 17);
        Buffer_To_Page(10, 12, 50, 40, &pixels[0], &gb);
        Buffer_To_Page(130, 80, 50, 40, &pixels[0], &gb);
    });

    ok &= Test_To_Buffer();

    ok &= Test_Shapes();

    // A page larger than the fixed scratch texture must copy through the growable scratch.
    ok &= Check(
        "large page operations",
        2600,
        2200,
        [](GraphicBufferClass& gb) {
            static unsigned char remap[256];
            for (int i = 0; i < 256; ++i) {
                remap[i] = (unsigned char)((i * 29 + 5) & 0xFF);
            }
            Buffer_Fill_Rect(&gb, 100, 100, 2599, 2199, 88);
            Buffer_Put_Pixel(&gb, 12, 14, 77);
            Fat_Put_Pixel(200, 300, 44, 9, gb);
            Buffer_Draw_Line(&gb, -100, 50, 2700, 2100, 33);
            Buffer_Remap(&gb, 500, 500, 2100, 200, remap);
            Linear_Blit_To_Linear(&gb, &gb, 0, 0, 50, 60, 2500, 2100, 0);
            Linear_Blit_To_Linear(&gb, &gb, 100, 100, 0, 0, 2400, 2000, 1);
            Linear_Scale_To_Linear(&gb, &gb, 50, 50, 100, 350, 2100, 200, 2100, 200, false, nullptr);
            std::vector<unsigned char> pixels;
            Fill_Pattern(pixels, 2100, 200, 19);
            Buffer_To_Page(100, 1900, 2100, 200, &pixels[0], &gb);
        },
        7);

    ok &= Check(
        "large clear", 2600, 2200, [](GraphicBufferClass& gb) { Buffer_Clear(&gb, 21); }, 8);

    // Scaling by a non-integer factor may pick different source pixels; report it.
    {
        const int width = 160;
        const int height = 100;
        std::vector<unsigned char> gpuResult;
        std::vector<unsigned char> cpuResult;
        {
            GraphicBufferClass gpu(width, height);
            Fill_Pattern(gpu, 31);
            GraphicBufferClass src(37, 29);
            Fill_Pattern(src, 33);
            GpuRender_SetBackend(gpuBackend);
            Linear_Scale_To_Linear(&src, &gpu, 0, 0, 7, 9, 37, 29, 60, 50, false, nullptr);
            GpuRender_SyncToCPU(&gpu);
            Read_Buffer(gpu, gpuResult);
        }
        {
            GraphicBufferClass cpu(width, height);
            Fill_Pattern(cpu, 31);
            GraphicBufferClass src(37, 29);
            Fill_Pattern(src, 33);
            GpuRender_SetBackend(nullptr);
            Linear_Scale_To_Linear(&src, &cpu, 0, 0, 7, 9, 37, 29, 60, 50, false, nullptr);
            Read_Buffer(cpu, cpuResult);
        }
        GpuRender_SetBackend(gpuBackend);
        size_t different = 0;
        for (size_t i = 0; i < gpuResult.size(); ++i) {
            if (gpuResult[i] != cpuResult[i]) {
                ++different;
            }
        }
        printf("note scale 37x29 to 60x50: %zu of %d pixels differ by sampling position\n", different, width * height);
    }

    ok &= Test_Blit_Source_Edges();
    ok &= Test_Interpolate_Shadow();
    ok &= Test_Text();
    ok &= Test_Cached_Shapes();
    ok &= Test_Reset_Same_Address();
    ok &= Test_Atlas_Overflow();
    ok &= Test_Rotation();
    ok &= Test_Shape_Upload_Count();
    ok &= Test_Tile_Upload_Count();
    ok &= Test_Tile_Reload_Same_Address();
    ok &= Test_Tile_Reload_Mixfile();
    ok &= Test_Tile_Reload_Header();
    ok &= Test_Coordinate_Remap();
    ok &= Test_Coordinate_Remap_Out_Of_Bounds();

    unsigned char zoomPaletteA[768];
    unsigned char zoomPaletteB[768];
    Make_Zoom_Palette(zoomPaletteA, 3);
    Make_Zoom_Palette(zoomPaletteB, 11);
    GpuSDL3_UpdatePalette(zoomPaletteA);
    ok &= Test_Zoom_Masks(zoomPaletteA);
    GpuSDL3_UpdatePalette(zoomPaletteA);
    ok &= Test_Zoom_Copy(zoomPaletteA);
    GpuSDL3_UpdatePalette(zoomPaletteA);
    ok &= Test_Zoom_Palette_Change(zoomPaletteA, zoomPaletteB);
    GpuSDL3_UpdatePalette(zoomPaletteA);
    ok &= Test_Zoom_No_Copyback(zoomPaletteA);

    ok &= Test_Saved_Area();
    ok &= Test_Saved_Area_Outside();
    ok &= Test_Saved_Area_CPU_Parity();
    ok &= Test_Saved_Area_Loop();

    // Destroying a buffer after the backend shut down must be safe.
    {
        GraphicBufferClass* leftover = new GraphicBufferClass(32, 32);
        Fill_Pattern(*leftover, 77);
        GpuRender_SetBackend(gpuBackend);
        Buffer_Fill_Rect(leftover, 2, 3, 20, 18, 55);
        GpuRender_SetBackend(nullptr);
        GpuSDL3_Shutdown();
        delete leftover;
    }

    // Saved areas that outlive a shutdown or a new init must be harmless.
    {
        if (!GpuSDL3_Init(renderer, 160, 100)) {
            printf("FAIL test_gpurender: GpuSDL3_Init failed after shutdown: %s\n", SDL_GetError());
            ok = false;
        } else {
            gpuBackend = GpuSDL3_Backend();
            GpuRender_SetBackend(gpuBackend);
            GraphicBufferClass page(32, 32);
            Fill_Pattern(page, 91);
            Buffer_Fill_Rect(&page, 1, 1, 30, 30, 44);
            SavedArea saved;
            saved.Save(page, 4, 4, 12, 12);
            unsigned long long oldHandle = GpuRender_SaveArea(page, 4, 4, 12, 12);

            GpuSDL3_Shutdown();
            GraphicBufferClass other(32, 32);
            Fill_Pattern(other, 93);
            std::vector<unsigned char> before;
            Read_Buffer(other, before);
            saved.Restore(other);
            saved.Forget();
            bool restoredAfterShutdown = GpuRender_RestoreArea(other, oldHandle, 4, 4, 12, 12);
            GpuRender_FreeArea(oldHandle);
            if (restoredAfterShutdown) {
                printf("FAIL saved area restore succeeded after shutdown\n");
                ok = false;
            }

            if (!GpuSDL3_Init(renderer, 160, 100)) {
                printf("FAIL test_gpurender: GpuSDL3_Init failed after shutdown: %s\n", SDL_GetError());
                ok = false;
            } else {
                gpuBackend = GpuSDL3_Backend();
                GpuRender_SetBackend(gpuBackend);
                saved.Restore(other);
                bool restoredAfterInit = GpuRender_RestoreArea(other, oldHandle, 4, 4, 12, 12);
                GpuRender_FreeArea(oldHandle);
                std::vector<unsigned char> after;
                Read_Buffer(other, after);
                if (restoredAfterInit) {
                    printf("FAIL saved area restore succeeded after a new init\n");
                    ok = false;
                }
                ok &= Compare_Bytes("saved area handle after new init", after, before, 32, 32);
                GpuSDL3_Shutdown();
            }
        }
    }

    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();

    if (!ok) {
        printf("FAIL test_gpurender\n");
        return 1;
    }
    printf("PASS test_gpurender\n");
    return 0;
}