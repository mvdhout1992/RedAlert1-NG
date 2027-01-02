#include "gpurender.h"
#include "graphicsviewport.h"
#include <algorithm>
#include <cstring>
#include <utility>

static const GpuRenderBackend* backend = nullptr;

void GpuRender_SetBackend(const GpuRenderBackend* value)
{
    backend = value;
}

bool GpuRender_Active()
{
    return backend != nullptr;
}

void GpuRender_ReleaseBuffer(GraphicBufferClass* buffer)
{
    if (backend && backend->ReleaseBuffer) {
        backend->ReleaseBuffer(buffer);
    }
}

void GpuRender_SyncToCPU(GraphicBufferClass* buffer)
{
    if (backend && backend->SyncToCPU) {
        backend->SyncToCPU(buffer);
    }
}

void GpuRender_SyncFromCPU(GraphicBufferClass* buffer)
{
    if (backend && backend->SyncFromCPU) {
        backend->SyncFromCPU(buffer);
    }
}

void GpuRender_SyncToCPU(GraphicBufferClass* buffer, int x, int y, int width, int height)
{
    if (backend && buffer != nullptr) {
        if (backend->SyncToCPURect) {
            backend->SyncToCPURect(buffer, x, y, width, height);
        } else if (backend->SyncToCPU) {
            backend->SyncToCPU(buffer);
        }
    }
}

void GpuRender_SyncFromCPU(GraphicBufferClass* buffer, int x, int y, int width, int height)
{
    if (backend && buffer != nullptr) {
        if (backend->SyncFromCPURect) {
            backend->SyncFromCPURect(buffer, x, y, width, height);
        } else if (backend->SyncFromCPU) {
            backend->SyncFromCPU(buffer);
        }
    }
}

static bool Clip_Viewport_Rect(GraphicViewPortClass& vp, int& x, int& y, int& width, int& height, int& bufX, int& bufY)
{
    int x0 = std::max(x, 0);
    int y0 = std::max(y, 0);
    int x1 = std::min(x + width, vp.Get_Width());
    int y1 = std::min(y + height, vp.Get_Height());
    if (x1 <= x0 || y1 <= y0) {
        return false;
    }
    width = x1 - x0;
    height = y1 - y0;
    x = x0;
    y = y0;
    bufX = vp.Get_XPos() + x;
    bufY = vp.Get_YPos() + y;
    return true;
}

void GpuRender_SyncToCPU(GraphicViewPortClass& vp, int x, int y, int width, int height)
{
    GraphicBufferClass* buffer = vp.Get_Graphic_Buffer();
    int bufX = 0;
    int bufY = 0;
    if (buffer != nullptr && Clip_Viewport_Rect(vp, x, y, width, height, bufX, bufY)) {
        GpuRender_SyncToCPU(buffer, bufX, bufY, width, height);
    }
}

void GpuRender_SyncFromCPU(GraphicViewPortClass& vp, int x, int y, int width, int height)
{
    GraphicBufferClass* buffer = vp.Get_Graphic_Buffer();
    int bufX = 0;
    int bufY = 0;
    if (buffer != nullptr && Clip_Viewport_Rect(vp, x, y, width, height, bufX, bufY)) {
        GpuRender_SyncFromCPU(buffer, bufX, bufY, width, height);
    }
}

unsigned long long GpuRender_SaveArea(GraphicViewPortClass& vp, int x, int y, int width, int height)
{
    if (backend && backend->SaveArea) {
        return backend->SaveArea(vp, x, y, width, height);
    }
    return 0;
}

bool GpuRender_RestoreArea(GraphicViewPortClass& vp, unsigned long long handle, int x, int y, int width, int height)
{
    if (backend && backend->RestoreArea && handle != 0) {
        return backend->RestoreArea(vp, handle, x, y, width, height);
    }
    return false;
}

void GpuRender_FreeArea(unsigned long long handle)
{
    if (backend && backend->FreeArea && handle != 0) {
        backend->FreeArea(handle);
    }
}

unsigned long long GpuRender_GetSavedAreaTextures()
{
    if (backend && backend->GetSavedAreaTextures) {
        return backend->GetSavedAreaTextures();
    }
    return 0;
}

SavedArea::SavedArea()
    : handle(0)
    , x(0)
    , y(0)
    , width(0)
    , height(0)
    , saved(false)
{
}

SavedArea::~SavedArea()
{
    Forget();
}

SavedArea::SavedArea(SavedArea&& other) noexcept
    : handle(other.handle)
    , pixels(std::move(other.pixels))
    , x(other.x)
    , y(other.y)
    , width(other.width)
    , height(other.height)
    , saved(other.saved)
{
    other.handle = 0;
    other.x = 0;
    other.y = 0;
    other.width = 0;
    other.height = 0;
    other.saved = false;
}

SavedArea& SavedArea::operator=(SavedArea&& other) noexcept
{
    if (this != &other) {
        Forget();
        handle = other.handle;
        pixels = std::move(other.pixels);
        x = other.x;
        y = other.y;
        width = other.width;
        height = other.height;
        saved = other.saved;
        other.handle = 0;
        other.x = 0;
        other.y = 0;
        other.width = 0;
        other.height = 0;
        other.saved = false;
    }
    return *this;
}

void SavedArea::Save(GraphicViewPortClass& vp, int saveX, int saveY, int saveWidth, int saveHeight)
{
    Forget();

    int x0 = std::max(saveX, 0);
    int y0 = std::max(saveY, 0);
    int x1 = std::min(saveX + saveWidth, vp.Get_Width());
    int y1 = std::min(saveY + saveHeight, vp.Get_Height());
    saved = true;
    if (x1 <= x0 || y1 <= y0) {
        return;
    }

    x = x0;
    y = y0;
    width = x1 - x0;
    height = y1 - y0;

    if (GpuRender_Active()) {
        handle = GpuRender_SaveArea(vp, x, y, width, height);
        if (handle != 0) {
            return;
        }
    }

    pixels.resize((size_t)width * height);
    vp.To_Buffer(x, y, width, height, &pixels[0], (int)pixels.size());
}

void SavedArea::Restore(GraphicViewPortClass& vp)
{
    if (!saved || width <= 0 || height <= 0) {
        return;
    }
    if (handle != 0) {
        GpuRender_RestoreArea(vp, handle, x, y, width, height);
        return;
    }
    if (pixels.empty()) {
        return;
    }

    int x0 = std::max(x, 0);
    int y0 = std::max(y, 0);
    int x1 = std::min(x + width, vp.Get_Width());
    int y1 = std::min(y + height, vp.Get_Height());
    if (x1 <= x0 || y1 <= y0) {
        return;
    }
    int restoreWidth = x1 - x0;
    int restoreHeight = y1 - y0;
    if (x0 == x && y0 == y && restoreWidth == width && restoreHeight == height) {
        if (vp.Lock()) {
            Buffer_To_Page(x, y, width, height, &pixels[0], vp);
            vp.Unlock();
        }
        return;
    }

    std::vector<unsigned char> clipped((size_t)restoreWidth * restoreHeight);
    for (int row = 0; row < restoreHeight; ++row) {
        memcpy(&clipped[(size_t)row * restoreWidth], &pixels[(size_t)(y0 - y + row) * width + (x0 - x)], restoreWidth);
    }
    if (vp.Lock()) {
        Buffer_To_Page(x0, y0, restoreWidth, restoreHeight, &clipped[0], vp);
        vp.Unlock();
    }
}

void SavedArea::Forget()
{
    if (handle != 0) {
        GpuRender_FreeArea(handle);
    }
    handle = 0;
    pixels.clear();
    x = 0;
    y = 0;
    width = 0;
    height = 0;
    saved = false;
}

bool SavedArea::Is_Saved() const
{
    return saved;
}

void GpuFallback::Sync(GraphicViewPortClass& vp, int x, int y, int width, int height)
{
    GpuRender_SyncToCPU(vp, x, y, width, height);
}

void GpuFallback::SetDestination(GraphicViewPortClass& dst, int x, int y, int width, int height)
{
    dstBuffer = dst.Get_Graphic_Buffer();
    dstX = 0;
    dstY = 0;
    dstWidth = 0;
    dstHeight = 0;
    if (dstBuffer != nullptr && Clip_Viewport_Rect(dst, x, y, width, height, dstX, dstY)) {
        dstWidth = width;
        dstHeight = height;
    }
}

GpuFallback::GpuFallback(GraphicViewPortClass& dst, int x, int y, int width, int height)
    : dstBuffer(nullptr)
    , dstX(0)
    , dstY(0)
    , dstWidth(0)
    , dstHeight(0)
{
    SetDestination(dst, x, y, width, height);
    if (dstWidth > 0 && dstHeight > 0) {
        GpuRender_SyncToCPU(dstBuffer, dstX, dstY, dstWidth, dstHeight);
    }
}

GpuFallback::GpuFallback(GraphicViewPortClass& src,
                         int sx,
                         int sy,
                         int sw,
                         int sh,
                         GraphicViewPortClass& dst,
                         int x,
                         int y,
                         int width,
                         int height)
    : dstBuffer(nullptr)
    , dstX(0)
    , dstY(0)
    , dstWidth(0)
    , dstHeight(0)
{
    Sync(src, sx, sy, sw, sh);
    SetDestination(dst, x, y, width, height);
    if (dstWidth > 0 && dstHeight > 0) {
        GpuRender_SyncToCPU(dstBuffer, dstX, dstY, dstWidth, dstHeight);
    }
}

GpuFallback::~GpuFallback()
{
    if (dstBuffer != nullptr && dstWidth > 0 && dstHeight > 0) {
        GpuRender_SyncFromCPU(dstBuffer, dstX, dstY, dstWidth, dstHeight);
    }
}

void GpuRender_ResetShapes(int shape_buffer)
{
    if (backend && backend->ResetShapes) {
        backend->ResetShapes(shape_buffer);
    }
}

void GpuRender_ResetTileMemory(const void* start, size_t size)
{
    if (backend && backend->ResetTileMemory) {
        backend->ResetTileMemory(start, size);
    }
}

unsigned long long GpuRender_GetShapeUploads()
{
    if (backend && backend->GetShapeUploads) {
        return backend->GetShapeUploads();
    }
    return 0;
}

unsigned long long GpuRender_GetTileUploads()
{
    if (backend && backend->GetTileUploads) {
        return backend->GetTileUploads();
    }
    return 0;
}

unsigned long long GpuRender_GetReadbacks()
{
    if (backend && backend->GetReadbacks) {
        return backend->GetReadbacks();
    }
    return 0;
}

unsigned long long GpuRender_GetPageUploads()
{
    if (backend && backend->GetPageUploads) {
        return backend->GetPageUploads();
    }
    return 0;
}

void GpuRender_SetPalette(const unsigned char* palette)
{
    if (backend && backend->SetPalette) {
        backend->SetPalette(palette);
    }
}

bool GpuRender_Clear(GraphicViewPortClass& vp, unsigned char color)
{
    return backend && backend->Clear && backend->Clear(vp, color);
}

bool GpuRender_FillRect(GraphicViewPortClass& vp, int sx, int sy, int dx, int dy, unsigned char color)
{
    return backend && backend->FillRect && backend->FillRect(vp, sx, sy, dx, dy, color);
}

bool GpuRender_PutPixel(GraphicViewPortClass& vp, int x, int y, unsigned char color)
{
    return backend && backend->PutPixel && backend->PutPixel(vp, x, y, color);
}

int GpuRender_GetPixel(GraphicViewPortClass& vp, int x, int y)
{
    if (backend && backend->GetPixel) {
        return backend->GetPixel(vp, x, y);
    }
    return -1;
}

bool GpuRender_DrawLine(GraphicViewPortClass& vp, int sx, int sy, int dx, int dy, unsigned char color)
{
    return backend && backend->DrawLine && backend->DrawLine(vp, sx, sy, dx, dy, color);
}

bool GpuRender_DrawColorRects(GraphicViewPortClass& vp, const GpuColorRect* rects, int count)
{
    return backend && backend->DrawColorRects && backend->DrawColorRects(vp, rects, count);
}

bool GpuRender_Blit(GraphicViewPortClass& src,
                    GraphicViewPortClass& dst,
                    int src_x,
                    int src_y,
                    int dst_x,
                    int dst_y,
                    int w,
                    int h,
                    bool trans)
{
    return backend && backend->Blit && backend->Blit(src, dst, src_x, src_y, dst_x, dst_y, w, h, trans);
}

bool GpuRender_Scale(GraphicViewPortClass& src,
                     GraphicViewPortClass& dst,
                     int src_x,
                     int src_y,
                     int dst_x,
                     int dst_y,
                     int src_w,
                     int src_h,
                     int dst_w,
                     int dst_h,
                     bool trans,
                     const unsigned char* remap)
{
    return backend && backend->Scale
           && backend->Scale(src, dst, src_x, src_y, dst_x, dst_y, src_w, src_h, dst_w, dst_h, trans, remap);
}

bool GpuRender_Remap(GraphicViewPortClass& vp, int x, int y, int w, int h, const unsigned char* remap)
{
    return backend && backend->Remap && backend->Remap(vp, x, y, w, h, remap);
}

bool GpuRender_CoordinateRemap(GraphicViewPortClass& vp,
                               int x,
                               int y,
                               int width,
                               int height,
                               const unsigned char* lut,
                               const unsigned char* tables,
                               int shades)
{
    return backend && backend->CoordinateRemap
           && backend->CoordinateRemap(vp, x, y, width, height, lut, tables, shades);
}

bool GpuRender_DrawIndexed(GraphicViewPortClass& dst,
                           const unsigned char* pixels,
                           int src_w,
                           int src_h,
                           int src_x,
                           int src_y,
                           int dst_x,
                           int dst_y,
                           int w,
                           int h,
                           const unsigned char* remap,
                           bool trans)
{
    return backend && backend->DrawIndexed
           && backend->DrawIndexed(dst, pixels, src_w, src_h, src_x, src_y, dst_x, dst_y, w, h, remap, trans);
}

bool GpuRender_DrawFrame(GraphicViewPortClass& dst,
                         const unsigned char* pixels,
                         int width,
                         int height,
                         int x,
                         int y,
                         unsigned int flags,
                         const unsigned char* fading_table,
                         int fade_count,
                         const unsigned char* ghost_lookup,
                         const unsigned char* ghost_table,
                         int pred_frame,
                         const void* stable_frame,
                         int shape_buffer,
                         int rotation)
{
    return backend && backend->DrawFrame
           && backend->DrawFrame(dst,
                                 pixels,
                                 width,
                                 height,
                                 x,
                                 y,
                                 flags,
                                 fading_table,
                                 fade_count,
                                 ghost_lookup,
                                 ghost_table,
                                 pred_frame,
                                 stable_frame,
                                 shape_buffer,
                                 rotation);
}

bool GpuRender_TextureFillRect(GraphicViewPortClass& vp,
                               int xpos,
                               int ypos,
                               int width,
                               int height,
                               const unsigned char* shape,
                               int source_width,
                               int source_height)
{
    return backend && backend->TextureFillRect
           && backend->TextureFillRect(vp, xpos, ypos, width, height, shape, source_width, source_height);
}

bool GpuRender_FromPage(GraphicViewPortClass& vp, int x, int y, int w, int h, const unsigned char* buffer)
{
    return backend && backend->FromPage && backend->FromPage(vp, x, y, w, h, buffer);
}