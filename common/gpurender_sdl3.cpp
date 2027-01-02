//
// SDL3 GPU renderer backend.
//
// The game buffers are exposed to the GPU as 32-bit RGBA render target
// textures. The palette index is stored in the RGB channels and the alpha
// channel is used as an opacity mask (index 0 is transparent). All blitters
// execute as GPU draw calls and the final frame is converted to real 32-bit
// colour by a fragment shader before it is scaled to the window.
//

#include "gpurender_sdl3.h"
#include "gpurender.h"
#include "gpurender_shaders.h"
#include "graphicsviewport.h"
#include "gbuffer.h"
#include "shape.h"
#include "debugstring.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>
#include <cstring>

#ifndef SHAPE_TRANS
#define SHAPE_TRANS 0x40
#endif

namespace
{

    struct GpuBuffer
    {
        SDL_Texture* texture;
        int width;
        int height;
        bool shadowSynced;
        GraphicBufferClass* owner;
    };

    struct CopyUniform
    {
        Uint32 flags;
        Uint32 pad[3];
        Uint32 remapBits[64];
    };

    struct ShapeUniform
    {
        Uint32 flags;
        Uint32 fadeCount;
        Uint32 pad[2];
        Uint32 fadeBits[64];
        Uint32 ghostLookupBits[64];
        Uint32 ghostTableBits[256];
    };

    enum
    {
        COPY_MASK_SRC_ZERO = 1,
        COPY_USE_REMAP = 2,
        COPY_SKIP_RESULT_ZERO = 4,
    };

    enum
    {
        GPU_SHAPE_MASK_ZERO = 1,
        GPU_SHAPE_GHOST = 2,
        GPU_SHAPE_FADE = 4,
    };

    constexpr int POOL_SIZE = 64;
    constexpr int SHAPE_POOL_SIZE = 32;
    constexpr int SAVED_AREA_POOL_SIZE = 8;
    constexpr int SHAPE_TEXTURE_SIZE = 1024;
    constexpr int SCRATCH_SIZE = 2048;
    constexpr int ATLAS_PAGE_LIMIT = 16;
    constexpr int ATLAS_PADDING = 2;
    constexpr size_t ICON_CACHE_LIMIT = 2048;
    constexpr size_t COPY_STATE_LIMIT = 512;
    constexpr size_t SHAPE_STATE_LIMIT = 256;

    SDL_Renderer* renderer = nullptr;
    SDL_GPUDevice* device = nullptr;
    SDL_GPUShader* paletteShader = nullptr;
    SDL_GPUShader* copyShader = nullptr;
    SDL_GPUShader* shapeShader = nullptr;
    SDL_GPURenderState* paletteState = nullptr;
    SDL_GPUSampler* nearestSampler = nullptr;
    SDL_GPUTexture* scratchRawTexture = nullptr;
    SDL_Texture* scratchTexture = nullptr;
    SDL_Texture* blitScratchTexture = nullptr;
    int blitScratchWidth = 0;
    int blitScratchHeight = 0;
    int maxTextureSize = 16384;
    SDL_Texture* uploadStagingTexture = nullptr;
    int uploadStagingWidth = 0;
    int uploadStagingHeight = 0;
    SDL_Texture* finalColorTexture = nullptr;
    int finalColorWidth = 0;
    int finalColorHeight = 0;
    SDL_Texture* rotateTexture = nullptr;
    SDL_Texture* boundTarget = nullptr;
    SDL_Palette* identityPalette = nullptr;

    float paletteUniform[256 * 4];
    CopyUniform copyUniformScratch;
    ShapeUniform shapeUniformScratch;

    struct PoolEntry
    {
        SDL_Texture* texture;
        int width;
        int height;
    };
    PoolEntry pool[POOL_SIZE];
    int poolNext = 0;
    PoolEntry shapePool[SHAPE_POOL_SIZE];
    int shapePoolNext = 0;

    struct SavedAreaEntry
    {
        SDL_Texture* texture;
        int width;
        int height;
    };
    SavedAreaEntry savedAreaPool[SAVED_AREA_POOL_SIZE];
    int savedAreaPoolUsed = 0;
    std::unordered_map<unsigned long long, SavedAreaEntry> savedAreas;
    // Never reset, so a handle from before a shutdown cannot name a new saved area.
    unsigned long long savedAreaHandleCounter = 0;
    unsigned long long savedAreaTextureCount = 0;
    std::vector<unsigned char> shapeUpload;

    struct CachedState
    {
        SDL_GPURenderState* state;
        Uint64 lastUse;
    };

    struct IconCacheEntry
    {
        SDL_Texture* texture;
        Uint64 lastUse;
    };

    struct IconCacheKey
    {
        const unsigned char* pixels;
        int width;
        int height;

        bool operator==(IconCacheKey const& other) const
        {
            return pixels == other.pixels && width == other.width && height == other.height;
        }
    };

    struct IconCacheKeyHash
    {
        size_t operator()(IconCacheKey const& key) const
        {
            size_t hash = std::hash<const void*>()(key.pixels);
            hash ^= std::hash<int>()(key.width) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
            hash ^= std::hash<int>()(key.height) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
            return hash;
        }
    };

    struct AtlasPage
    {
        SDL_Texture* texture;
        int nextX;
        int shelfY;
        int shelfHeight;
        Uint64 lastUse;
    };

    struct AtlasEntry
    {
        int page;
        int x;
        int y;
        int width;
        int height;
        Uint64 lastUse;
    };

    AtlasPage atlasPages[ATLAS_PAGE_LIMIT];
    int atlasPagesUsed = 0;
    std::unordered_map<const void*, AtlasEntry> shapeAtlas[2];
    Uint64 atlasUseCounter = 0;
    unsigned long long shapeUploadCount = 0;
    unsigned long long tileUploadCount = 0;
    unsigned long long readbackCount = 0;
    unsigned long long pageUploadCount = 0;

    constexpr int ZOOM_PAD = 4;
    SDL_BlendMode zoomBlendSubtract = SDL_BLENDMODE_INVALID;
    SDL_BlendMode zoomBlendAdd = SDL_BLENDMODE_INVALID;
    SDL_BlendMode zoomBlendKeepDestAlpha = SDL_BLENDMODE_INVALID;
    bool zoomSupported = false;
    unsigned char zoomMaskRemap[256];

    struct ZoomState
    {
        bool shown;
        GraphicBufferClass* page;
        int pictureX;
        int pictureY;
        int pictureWidth;
        int pictureHeight;
        int areaX;
        int areaY;
        int areaWidth;
        int areaHeight;
        int shift;

        SDL_Texture* copyTexture;
        int copyWidth;
        int copyHeight;

        SDL_Texture* pictureTexture;
        int pictureTextureWidth;
        int pictureTextureHeight;

        SDL_Texture* halfTexture;
        int halfTextureWidth;
        int halfTextureHeight;

        SDL_Texture* diffATexture;
        SDL_Texture* diffBTexture;
        int diffTextureWidth;
        int diffTextureHeight;

        SDL_Texture* runMaskTexture;
        SDL_Texture* runBinaryTexture;
        int runTextureWidth;
        int runTextureHeight;

        SDL_Texture* maskTexture;
        int maskTextureWidth;
        int maskTextureHeight;
    };

    ZoomState zoomLayer = {};

    std::unordered_map<GraphicBufferClass*, GpuBuffer*> buffers;
    std::unordered_map<const void*, GpuBuffer*> shadowBuffers;
    std::unordered_map<std::string, CachedState> copyStates;
    std::unordered_map<std::string, CachedState> shapeStates;
    std::unordered_map<IconCacheKey, IconCacheEntry, IconCacheKeyHash> iconCache;
    Uint64 cacheUseCounter = 0;
    std::vector<unsigned char> uploadBuffer;
    std::vector<SDL_Vertex> vortexVertices;
    std::vector<int> vortexIndices;

    GpuRenderBackend backend;

    /*
** Graphic buffers with static storage can be destroyed after the maps above when the game exits without shutting
** down the video. This is destroyed before the maps, so those buffers no longer reach them.
*/
    struct BackendExitGuard
    {
        ~BackendExitGuard()
        {
            GpuRender_SetBackend(nullptr);
        }
    };
    BackendExitGuard backendExitGuard;

    static bool InitShaders();
    static void ReleaseStates();

    static void FlushRenderer()
    {
        if (renderer != nullptr) {
            SDL_FlushRenderer(renderer);
        }
    }

    static void DestroyTexture(SDL_Texture*& texture)
    {
        if (texture != nullptr) {
            FlushRenderer();
            SDL_DestroyTexture(texture);
            texture = nullptr;
        }
    }

    static void SetTarget(SDL_Texture* texture)
    {
        if (boundTarget != texture) {
            boundTarget = texture;
        }
        if (!SDL_SetRenderTarget(renderer, texture)) {
            DBG_WARN("SDL_SetRenderTarget failed: %s", SDL_GetError());
        }
    }

    static void MarkDirty(GpuBuffer* buffer)
    {
        if (buffer != nullptr) {
            buffer->shadowSynced = false;
        }
    }

    static void
    ExpandIndexRows(const unsigned char* source, int sourcePitch, int width, int height, unsigned char* dest)
    {
        for (int y = 0; y < height; ++y) {
            const unsigned char* srcRow = source + (size_t)y * sourcePitch;
            unsigned char* dstRow = dest + (size_t)y * width * 4;
            for (int x = 0; x < width; ++x) {
                unsigned char index = srcRow[x];
                dstRow[x * 4 + 0] = index;
                dstRow[x * 4 + 1] = index;
                dstRow[x * 4 + 2] = index;
                dstRow[x * 4 + 3] = index != 0 ? 255 : 0;
            }
        }
    }

    static bool EnsureUploadStaging(int width, int height)
    {
        if (width <= 0 || height <= 0) {
            return true;
        }
        if (width > maxTextureSize || height > maxTextureSize) {
            DBG_WARN("Upload rectangle %dx%d exceeds the maximum texture size %d", width, height, maxTextureSize);
            return false;
        }
        if (uploadStagingTexture != nullptr && uploadStagingWidth >= width && uploadStagingHeight >= height) {
            return true;
        }
        if (uploadStagingTexture != nullptr) {
            DestroyTexture(uploadStagingTexture);
            uploadStagingWidth = 0;
            uploadStagingHeight = 0;
        }
        uploadStagingWidth = std::max(width, uploadStagingWidth);
        uploadStagingHeight = std::max(height, uploadStagingHeight);
        uploadStagingTexture = SDL_CreateTexture(
            renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, uploadStagingWidth, uploadStagingHeight);
        if (uploadStagingTexture == nullptr) {
            DBG_WARN("Can't create the upload staging texture: %s", SDL_GetError());
            uploadStagingWidth = 0;
            uploadStagingHeight = 0;
            return false;
        }
        SDL_SetTextureBlendMode(uploadStagingTexture, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(uploadStagingTexture, SDL_SCALEMODE_NEAREST);
        return true;
    }

    static bool
    UploadShadowRect(GpuBuffer* buffer, GraphicBufferClass* bufferClass, int x, int y, int width, int height)
    {
        if (buffer == nullptr || bufferClass == nullptr || buffer->texture == nullptr) {
            DBG_WARN("Can't upload to a GPU buffer that has no texture");
            return false;
        }

        int x0 = std::max(x, 0);
        int y0 = std::max(y, 0);
        int x1 = std::min(x + width, buffer->width);
        int y1 = std::min(y + height, buffer->height);
        width = x1 - x0;
        height = y1 - y0;
        if (width <= 0 || height <= 0) {
            return true;
        }

        const unsigned char* shadow = static_cast<const unsigned char*>(bufferClass->Get_Shadow_Data());
        int shadowPitch = bufferClass->Get_Shadow_Pitch();
        if (shadow == nullptr || shadowPitch <= 0) {
            DBG_WARN("Can't upload a GPU buffer that has no CPU shadow");
            return false;
        }

        size_t rowBytes = (size_t)width * 4;
        uploadBuffer.resize(rowBytes * height);
        ExpandIndexRows(shadow + (size_t)y0 * shadowPitch + x0, shadowPitch, width, height, &uploadBuffer[0]);

        if (!EnsureUploadStaging(width, height)) {
            return false;
        }

        SDL_Rect uploadRect = {0, 0, width, height};
        if (!SDL_UpdateTexture(uploadStagingTexture, &uploadRect, &uploadBuffer[0], (int)rowBytes)) {
            DBG_WARN("SDL_UpdateTexture failed: %s", SDL_GetError());
            return false;
        }
        ++pageUploadCount;

        SetTarget(buffer->texture);
        SDL_SetTextureBlendMode(uploadStagingTexture, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(uploadStagingTexture, SDL_SCALEMODE_NEAREST);
        SDL_SetGPURenderState(renderer, nullptr);
        SDL_FRect srcRect = {0.0f, 0.0f, (float)width, (float)height};
        SDL_FRect dstRect = {(float)x0, (float)y0, (float)width, (float)height};
        if (!SDL_RenderTexture(renderer, uploadStagingTexture, &srcRect, &dstRect)) {
            DBG_WARN("SDL_RenderTexture failed while uploading the shadow: %s", SDL_GetError());
            return false;
        }
        return true;
    }

    static bool UploadShadow(GpuBuffer* buffer, GraphicBufferClass* bufferClass)
    {
        if (buffer == nullptr || bufferClass == nullptr || buffer->texture == nullptr) {
            DBG_WARN("Can't upload the shadow of a GPU buffer that has no texture");
            return false;
        }
        if (!UploadShadowRect(buffer, bufferClass, 0, 0, buffer->width, buffer->height)) {
            return false;
        }
        buffer->shadowSynced = true;
        return true;
    }

    static GpuBuffer* EnsureBuffer(GraphicBufferClass* bufferClass)
    {
        if (renderer == nullptr || bufferClass == nullptr) {
            return nullptr;
        }

        GpuBuffer* buffer = static_cast<GpuBuffer*>(bufferClass->Get_Gpu_State());
        int width = bufferClass->Get_Width();
        int height = bufferClass->Get_Height();

        if (buffer != nullptr && (buffer->width != width || buffer->height != height || buffer->texture == nullptr)) {
            if (boundTarget == buffer->texture) {
                SetTarget(nullptr);
            }
            DestroyTexture(buffer->texture);
            shadowBuffers.erase(bufferClass->Get_Shadow_Data());
            buffers.erase(bufferClass);
            bufferClass->Set_Gpu_State(nullptr);
            delete buffer;
            buffer = nullptr;
        }

        if (buffer != nullptr) {
            return buffer;
        }

        if (width <= 0 || height <= 0) {
            return nullptr;
        }

        SDL_Texture* texture =
            SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, width, height);
        if (texture == nullptr) {
            DBG_ERROR("Can't create GPU buffer texture: %s", SDL_GetError());
            return nullptr;
        }

        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);

        buffer = new GpuBuffer;
        buffer->texture = texture;
        buffer->width = width;
        buffer->height = height;
        buffer->shadowSynced = false;
        buffer->owner = bufferClass;

        bufferClass->Set_Gpu_State(buffer);
        buffers[bufferClass] = buffer;
        if (bufferClass->Get_Shadow_Data() != nullptr) {
            shadowBuffers[bufferClass->Get_Shadow_Data()] = buffer;
        }

        UploadShadow(buffer, bufferClass);
        return buffer;
    }

    static GpuBuffer* EnsureViewport(GraphicViewPortClass& vp)
    {
        return EnsureBuffer(vp.Get_Graphic_Buffer());
    }

    static void ReleaseBuffer(GraphicBufferClass* bufferClass)
    {
        if (bufferClass == nullptr) {
            return;
        }

        GpuBuffer* buffer = static_cast<GpuBuffer*>(bufferClass->Get_Gpu_State());
        if (buffer == nullptr) {
            return;
        }

        if (renderer != nullptr && buffer->texture != nullptr) {
            if (boundTarget == buffer->texture) {
                SetTarget(nullptr);
            }
            DestroyTexture(buffer->texture);
        }
        shadowBuffers.erase(bufferClass->Get_Shadow_Data());
        buffers.erase(bufferClass);
        bufferClass->Set_Gpu_State(nullptr);
        delete buffer;
    }

    static void SyncToCPURect(GraphicBufferClass* bufferClass, int x, int y, int width, int height)
    {
        if (bufferClass == nullptr || renderer == nullptr) {
            return;
        }

        GpuBuffer* buffer = static_cast<GpuBuffer*>(bufferClass->Get_Gpu_State());
        if (buffer == nullptr || buffer->texture == nullptr || buffer->shadowSynced) {
            return;
        }

        int x0 = std::max(x, 0);
        int y0 = std::max(y, 0);
        int x1 = std::min(x + width, buffer->width);
        int y1 = std::min(y + height, buffer->height);
        width = x1 - x0;
        height = y1 - y0;
        if (width <= 0 || height <= 0) {
            return;
        }

        SDL_SetRenderTarget(renderer, buffer->texture);
        boundTarget = buffer->texture;
        SDL_Rect rect = {x0, y0, width, height};
        ++readbackCount;
        SDL_Surface* surface = SDL_RenderReadPixels(renderer, &rect);
        bool copied = false;
        if (surface != nullptr) {
            unsigned char* dest = static_cast<unsigned char*>(bufferClass->Get_Shadow_Data());
            int destPitch = bufferClass->Get_Shadow_Pitch();
            if (dest != nullptr && destPitch > 0 && surface->pixels != nullptr && surface->w == width
                && surface->h == height) {
                const unsigned char* src = static_cast<const unsigned char*>(surface->pixels);
                for (int yy = 0; yy < height; ++yy) {
                    const unsigned char* srcRow = src + (size_t)yy * surface->pitch;
                    unsigned char* dstRow = dest + (size_t)(y0 + yy) * destPitch + x0;
                    for (int xx = 0; xx < width; ++xx) {
                        dstRow[xx] = srcRow[xx * 4];
                    }
                }
                copied = true;
            } else {
                DBG_WARN("Can't copy the read pixels into the CPU shadow");
            }
            SDL_DestroySurface(surface);
        } else {
            DBG_WARN("SDL_RenderReadPixels failed: %s", SDL_GetError());
        }

        SetTarget(nullptr);
        if (copied && x0 == 0 && y0 == 0 && width == buffer->width && height == buffer->height) {
            buffer->shadowSynced = true;
        }
    }

    static void SyncToCPU(GraphicBufferClass* bufferClass)
    {
        if (bufferClass == nullptr || renderer == nullptr) {
            return;
        }

        GpuBuffer* buffer = static_cast<GpuBuffer*>(bufferClass->Get_Gpu_State());
        if (buffer == nullptr || buffer->shadowSynced) {
            return;
        }

        SyncToCPURect(bufferClass, 0, 0, buffer->width, buffer->height);
    }

    static void SyncFromCPURect(GraphicBufferClass* bufferClass, int x, int y, int width, int height)
    {
        if (bufferClass == nullptr || renderer == nullptr) {
            return;
        }

        GpuBuffer* buffer = static_cast<GpuBuffer*>(bufferClass->Get_Gpu_State());
        if (buffer == nullptr || buffer->texture == nullptr) {
            return;
        }

        int x0 = std::max(x, 0);
        int y0 = std::max(y, 0);
        int x1 = std::min(x + width, buffer->width);
        int y1 = std::min(y + height, buffer->height);
        width = x1 - x0;
        height = y1 - y0;
        if (width <= 0 || height <= 0) {
            return;
        }

        if (UploadShadowRect(buffer, bufferClass, x0, y0, width, height)) {
            if (x0 == 0 && y0 == 0 && width == buffer->width && height == buffer->height) {
                buffer->shadowSynced = true;
            }
        }
    }

    static void SyncFromCPU(GraphicBufferClass* bufferClass)
    {
        if (bufferClass == nullptr || renderer == nullptr) {
            return;
        }

        GpuBuffer* buffer = static_cast<GpuBuffer*>(bufferClass->Get_Gpu_State());
        if (buffer == nullptr) {
            return;
        }

        UploadShadow(buffer, bufferClass);
    }

    static SDL_Texture* AcquireSavedAreaTexture(int width, int height)
    {
        int best = -1;
        long long bestArea = 0;
        for (int i = 0; i < savedAreaPoolUsed; ++i) {
            if (savedAreaPool[i].texture != nullptr && savedAreaPool[i].width >= width
                && savedAreaPool[i].height >= height) {
                long long area = (long long)savedAreaPool[i].width * savedAreaPool[i].height;
                if (best < 0 || area < bestArea) {
                    best = i;
                    bestArea = area;
                }
            }
        }
        if (best >= 0) {
            SDL_Texture* texture = savedAreaPool[best].texture;
            savedAreaPool[best] = savedAreaPool[savedAreaPoolUsed - 1];
            --savedAreaPoolUsed;
            savedAreaPool[savedAreaPoolUsed].texture = nullptr;
            savedAreaPool[savedAreaPoolUsed].width = 0;
            savedAreaPool[savedAreaPoolUsed].height = 0;
            return texture;
        }

        if (width > maxTextureSize || height > maxTextureSize) {
            DBG_WARN("Saved area %dx%d exceeds the maximum texture size %d", width, height, maxTextureSize);
            return nullptr;
        }
        SDL_Texture* texture =
            SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, width, height);
        if (texture == nullptr) {
            DBG_WARN("Can't create a saved area texture: %s", SDL_GetError());
            return nullptr;
        }
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
        ++savedAreaTextureCount;
        return texture;
    }

    static void ReleaseSavedAreaTexture(SDL_Texture* texture, int width, int height)
    {
        if (texture == nullptr) {
            return;
        }
        if (savedAreaPoolUsed < SAVED_AREA_POOL_SIZE) {
            savedAreaPool[savedAreaPoolUsed].texture = texture;
            savedAreaPool[savedAreaPoolUsed].width = width;
            savedAreaPool[savedAreaPoolUsed].height = height;
            ++savedAreaPoolUsed;
            return;
        }
        FlushRenderer();
        SDL_DestroyTexture(texture);
        --savedAreaTextureCount;
    }

    static bool
    CopyTextureRect(SDL_Texture* src, int srcX, int srcY, int width, int height, SDL_Texture* dst, int dstX, int dstY)
    {
        if (src == nullptr || dst == nullptr || width <= 0 || height <= 0) {
            return false;
        }
        SetTarget(dst);
        SDL_SetTextureBlendMode(src, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(src, SDL_SCALEMODE_NEAREST);
        SDL_SetGPURenderState(renderer, nullptr);
        SDL_FRect srcRect = {(float)srcX, (float)srcY, (float)width, (float)height};
        SDL_FRect dstRect = {(float)dstX, (float)dstY, (float)width, (float)height};
        if (!SDL_RenderTexture(renderer, src, &srcRect, &dstRect)) {
            DBG_WARN("SDL_RenderTexture failed while copying a saved area: %s", SDL_GetError());
            return false;
        }
        return true;
    }

    static unsigned long long SaveArea(GraphicViewPortClass& vp, int x, int y, int width, int height)
    {
        if (renderer == nullptr || width <= 0 || height <= 0) {
            return 0;
        }

        int x0 = std::max(x, 0);
        int y0 = std::max(y, 0);
        int x1 = std::min(x + width, vp.Get_Width());
        int y1 = std::min(y + height, vp.Get_Height());
        if (x1 <= x0 || y1 <= y0) {
            return 0;
        }
        width = x1 - x0;
        height = y1 - y0;

        GpuBuffer* src = EnsureViewport(vp);
        if (src == nullptr || src->texture == nullptr) {
            return 0;
        }
        int bufX = vp.Get_XPos() + x0;
        int bufY = vp.Get_YPos() + y0;
        if (bufX < 0 || bufY < 0) {
            return 0;
        }
        width = std::min(width, src->width - bufX);
        height = std::min(height, src->height - bufY);
        if (width <= 0 || height <= 0) {
            return 0;
        }

        SDL_Texture* texture = AcquireSavedAreaTexture(width, height);
        if (texture == nullptr) {
            return 0;
        }
        if (!CopyTextureRect(src->texture, bufX, bufY, width, height, texture, 0, 0)) {
            ReleaseSavedAreaTexture(texture, texture->w, texture->h);
            return 0;
        }

        unsigned long long handle = ++savedAreaHandleCounter;
        SavedAreaEntry entry;
        entry.texture = texture;
        entry.width = texture->w;
        entry.height = texture->h;
        savedAreas[handle] = entry;
        return handle;
    }

    static bool RestoreArea(GraphicViewPortClass& vp, unsigned long long handle, int x, int y, int width, int height)
    {
        if (renderer == nullptr || handle == 0 || width <= 0 || height <= 0) {
            return false;
        }
        auto it = savedAreas.find(handle);
        if (it == savedAreas.end() || it->second.texture == nullptr) {
            return false;
        }
        SDL_Texture* savedTexture = it->second.texture;

        int x0 = std::max(x, 0);
        int y0 = std::max(y, 0);
        int x1 = std::min(x + width, vp.Get_Width());
        int y1 = std::min(y + height, vp.Get_Height());
        if (x1 <= x0 || y1 <= y0) {
            return true;
        }
        int srcX = x0 - x;
        int srcY = y0 - y;
        width = x1 - x0;
        height = y1 - y0;
        if (srcX < 0 || srcY < 0 || srcX + width > savedTexture->w || srcY + height > savedTexture->h) {
            DBG_WARN("Restoring a saved area outside its texture");
            return false;
        }

        GpuBuffer* dst = EnsureViewport(vp);
        if (dst == nullptr || dst->texture == nullptr) {
            return false;
        }
        int bufX = vp.Get_XPos() + x0;
        int bufY = vp.Get_YPos() + y0;
        if (bufX < 0 || bufY < 0) {
            return false;
        }
        width = std::min(width, dst->width - bufX);
        height = std::min(height, dst->height - bufY);
        if (width <= 0 || height <= 0) {
            return true;
        }

        if (!CopyTextureRect(savedTexture, srcX, srcY, width, height, dst->texture, bufX, bufY)) {
            return false;
        }
        MarkDirty(dst);
        return true;
    }

    static void FreeArea(unsigned long long handle)
    {
        if (handle == 0) {
            return;
        }
        auto it = savedAreas.find(handle);
        if (it == savedAreas.end()) {
            return;
        }
        ReleaseSavedAreaTexture(it->second.texture, it->second.width, it->second.height);
        savedAreas.erase(it);
    }

    static void SetPalette(const unsigned char* palette)
    {
        if (palette == nullptr) {
            return;
        }

        for (int i = 0; i < 256; ++i) {
            paletteUniform[i * 4 + 0] = (float)(palette[i * 3 + 0] << 2) / 255.0f;
            paletteUniform[i * 4 + 1] = (float)(palette[i * 3 + 1] << 2) / 255.0f;
            paletteUniform[i * 4 + 2] = (float)(palette[i * 3 + 2] << 2) / 255.0f;
            paletteUniform[i * 4 + 3] = i == 0 ? 0.0f : 1.0f;
        }

        if (paletteState != nullptr) {
            SDL_SetGPURenderStateFragmentUniforms(paletteState, 0, paletteUniform, sizeof(paletteUniform));
        }
    }

    static SDL_GPUShader* CreateShader(const unsigned char* spirv,
                                       unsigned int spirvSize,
                                       const unsigned char* dxil,
                                       unsigned int dxilSize,
                                       char const* msl,
                                       unsigned int mslSize,
                                       int numSamplers)
    {
        if (device == nullptr) {
            return nullptr;
        }

        SDL_GPUShaderFormat formats = SDL_GetGPUShaderFormats(device);
        const unsigned char* code = nullptr;
        size_t size = 0;
        SDL_GPUShaderFormat format = SDL_GPU_SHADERFORMAT_INVALID;

        if ((formats & SDL_GPU_SHADERFORMAT_DXIL) && dxil != nullptr) {
            format = SDL_GPU_SHADERFORMAT_DXIL;
            code = dxil;
            size = dxilSize;
        } else if ((formats & SDL_GPU_SHADERFORMAT_SPIRV) && spirv != nullptr) {
            format = SDL_GPU_SHADERFORMAT_SPIRV;
            code = spirv;
            size = spirvSize;
        } else if ((formats & SDL_GPU_SHADERFORMAT_MSL) && msl != nullptr) {
            format = SDL_GPU_SHADERFORMAT_MSL;
            code = (const unsigned char*)msl;
            size = mslSize;
        } else {
            return nullptr;
        }

        SDL_GPUShaderCreateInfo info;
        SDL_zero(info);
        info.code_size = size;
        info.code = code;
        info.entrypoint = format == SDL_GPU_SHADERFORMAT_MSL ? "main0" : "main";
        info.format = format;
        info.stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
        info.num_samplers = numSamplers;
        info.num_uniform_buffers = 1;
        info.num_storage_textures = 0;
        info.num_storage_buffers = 0;
        return SDL_CreateGPUShader(device, &info);
    }

    static bool InitShaders()
    {
        device = SDL_GetGPURendererDevice(renderer);
        if (device == nullptr) {
            DBG_WARN("SDL3 GPU renderer has no GPU device");
            return false;
        }

        paletteShader = CreateShader(palette_frag_spirv,
                                     palette_frag_spirv_size,
                                     palette_frag_dxil,
                                     palette_frag_dxil_size,
                                     palette_frag_msl,
                                     palette_frag_msl_size,
                                     1);
        copyShader = CreateShader(copy_frag_spirv,
                                  copy_frag_spirv_size,
                                  copy_frag_dxil,
                                  copy_frag_dxil_size,
                                  copy_frag_msl,
                                  copy_frag_msl_size,
                                  1);
        shapeShader = CreateShader(shape_frag_spirv,
                                   shape_frag_spirv_size,
                                   shape_frag_dxil,
                                   shape_frag_dxil_size,
                                   shape_frag_msl,
                                   shape_frag_msl_size,
                                   2);
        if (paletteShader == nullptr || copyShader == nullptr || shapeShader == nullptr) {
            DBG_WARN("Can't create GPU shaders: %s", SDL_GetError());
            return false;
        }

        SDL_GPUSamplerCreateInfo samplerInfo;
        SDL_zero(samplerInfo);
        samplerInfo.min_filter = SDL_GPU_FILTER_NEAREST;
        samplerInfo.mag_filter = SDL_GPU_FILTER_NEAREST;
        samplerInfo.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
        samplerInfo.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        samplerInfo.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        samplerInfo.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        samplerInfo.max_lod = 0.0f;
        nearestSampler = SDL_CreateGPUSampler(device, &samplerInfo);
        if (nearestSampler == nullptr) {
            DBG_WARN("Can't create GPU sampler: %s", SDL_GetError());
            return false;
        }

        maxTextureSize = (int)SDL_GetNumberProperty(
            SDL_GetRendererProperties(renderer), SDL_PROP_RENDERER_MAX_TEXTURE_SIZE_NUMBER, 16384);
        if (maxTextureSize <= 0) {
            maxTextureSize = 16384;
        }

        identityPalette = SDL_CreatePalette(256);
        if (identityPalette == nullptr) {
            return false;
        }
        for (int i = 0; i < 256; ++i) {
            SDL_Color color;
            color.r = (Uint8)i;
            color.g = (Uint8)i;
            color.b = (Uint8)i;
            color.a = i != 0 ? 255 : 0;
            SDL_SetPaletteColors(identityPalette, &color, i, 1);
        }

        scratchTexture =
            SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, SCRATCH_SIZE, SCRATCH_SIZE);
        if (scratchTexture == nullptr) {
            DBG_WARN("Can't create GPU scratch texture: %s", SDL_GetError());
            return false;
        }
        SDL_SetTextureBlendMode(scratchTexture, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(scratchTexture, SDL_SCALEMODE_NEAREST);
        scratchRawTexture = static_cast<SDL_GPUTexture*>(SDL_GetPointerProperty(
            SDL_GetTextureProperties(scratchTexture), SDL_PROP_TEXTURE_GPU_TEXTURE_POINTER, nullptr));
        if (scratchRawTexture == nullptr) {
            DBG_WARN("Can't get the scratch GPU texture");
            return false;
        }

        SDL_GPURenderStateCreateInfo stateInfo;
        SDL_zero(stateInfo);
        stateInfo.fragment_shader = paletteShader;
        stateInfo.num_sampler_bindings = 0;
        stateInfo.num_storage_textures = 0;
        stateInfo.num_storage_buffers = 0;
        paletteState = SDL_CreateGPURenderState(renderer, &stateInfo);
        if (paletteState == nullptr) {
            DBG_WARN("Can't create paletted GPU render state: %s", SDL_GetError());
            return false;
        }
        memset(paletteUniform, 0, sizeof(paletteUniform));
        SDL_SetGPURenderStateFragmentUniforms(paletteState, 0, paletteUniform, sizeof(paletteUniform));

        zoomMaskRemap[0] = 0;
        for (int i = 1; i < 256; ++i) {
            zoomMaskRemap[i] = 255;
        }
        zoomBlendSubtract = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE,
                                                       SDL_BLENDFACTOR_ONE,
                                                       SDL_BLENDOPERATION_SUBTRACT,
                                                       SDL_BLENDFACTOR_ONE,
                                                       SDL_BLENDFACTOR_ONE,
                                                       SDL_BLENDOPERATION_SUBTRACT);
        zoomBlendAdd = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE,
                                                  SDL_BLENDFACTOR_ONE,
                                                  SDL_BLENDOPERATION_ADD,
                                                  SDL_BLENDFACTOR_ONE,
                                                  SDL_BLENDFACTOR_ONE,
                                                  SDL_BLENDOPERATION_ADD);
        zoomBlendKeepDestAlpha = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE,
                                                            SDL_BLENDFACTOR_ZERO,
                                                            SDL_BLENDOPERATION_ADD,
                                                            SDL_BLENDFACTOR_ZERO,
                                                            SDL_BLENDFACTOR_ONE,
                                                            SDL_BLENDOPERATION_ADD);
        zoomSupported = zoomBlendSubtract != SDL_BLENDMODE_INVALID && zoomBlendAdd != SDL_BLENDMODE_INVALID
                        && zoomBlendKeepDestAlpha != SDL_BLENDMODE_INVALID;
        if (zoomSupported) {
            bool modes_ok = SDL_SetTextureBlendMode(scratchTexture, zoomBlendSubtract)
                            && SDL_SetTextureBlendMode(scratchTexture, zoomBlendAdd)
                            && SDL_SetTextureBlendMode(scratchTexture, zoomBlendKeepDestAlpha);
            SDL_SetTextureBlendMode(scratchTexture, SDL_BLENDMODE_NONE);
            if (!modes_ok) {
                zoomSupported = false;
            }
        }
        if (!zoomSupported) {
            DBG_WARN("Custom GPU blend modes are not supported; the zoom layer will use the CPU path: %s",
                     SDL_GetError());
        }

        return true;
    }

    static void PackBytes(Uint32* dest, const unsigned char* source, int count)
    {
        memset(dest, 0, sizeof(Uint32) * ((count + 3) / 4));
        if (source == nullptr) {
            return;
        }
        for (int i = 0; i < count; ++i) {
            dest[i >> 2] |= (Uint32)source[i] << ((i & 3) * 8);
        }
    }

    static void EvictState(std::unordered_map<std::string, CachedState>& states)
    {
        if (states.empty()) {
            return;
        }
        auto oldest = states.begin();
        for (auto it = states.begin(); it != states.end(); ++it) {
            if (it->second.lastUse < oldest->second.lastUse) {
                oldest = it;
            }
        }
        FlushRenderer();
        SDL_SetGPURenderState(renderer, nullptr);
        if (oldest->second.state != nullptr) {
            SDL_DestroyGPURenderState(oldest->second.state);
        }
        states.erase(oldest);
    }

    static SDL_GPURenderState* GetCopyState(Uint32 flags, const unsigned char* remap)
    {
        memset(&copyUniformScratch, 0, sizeof(copyUniformScratch));
        copyUniformScratch.flags = flags;
        if ((flags & COPY_USE_REMAP) && remap != nullptr) {
            PackBytes(copyUniformScratch.remapBits, remap, 256);
        }

        std::string key;
        key.resize(sizeof(CopyUniform));
        memcpy(&key[0], &copyUniformScratch, sizeof(CopyUniform));

        auto it = copyStates.find(key);
        if (it != copyStates.end()) {
            it->second.lastUse = ++cacheUseCounter;
            return it->second.state;
        }

        while (copyStates.size() >= COPY_STATE_LIMIT) {
            EvictState(copyStates);
        }

        SDL_GPURenderStateCreateInfo stateInfo;
        SDL_zero(stateInfo);
        stateInfo.fragment_shader = copyShader;
        stateInfo.num_sampler_bindings = 0;
        stateInfo.num_storage_textures = 0;
        stateInfo.num_storage_buffers = 0;
        SDL_GPURenderState* state = SDL_CreateGPURenderState(renderer, &stateInfo);
        if (state == nullptr) {
            DBG_WARN("Can't create copy render state: %s", SDL_GetError());
            return nullptr;
        }
        SDL_SetGPURenderStateFragmentUniforms(state, 0, &copyUniformScratch, sizeof(copyUniformScratch));
        CachedState entry;
        entry.state = state;
        entry.lastUse = ++cacheUseCounter;
        copyStates[key] = entry;
        return state;
    }

    static SDL_GPURenderState* GetShapeState(Uint32 flags,
                                             int fadeCount,
                                             const unsigned char* fadeTable,
                                             const unsigned char* ghostLookup,
                                             const unsigned char* ghostTable)
    {
        memset(&shapeUniformScratch, 0, sizeof(shapeUniformScratch));
        shapeUniformScratch.flags = flags;
        shapeUniformScratch.fadeCount = (Uint32)std::max(0, std::min(fadeCount, 63));
        if ((flags & GPU_SHAPE_FADE) && fadeTable != nullptr) {
            PackBytes(shapeUniformScratch.fadeBits, fadeTable, 256);
        }
        if ((flags & GPU_SHAPE_GHOST) && ghostLookup != nullptr && ghostTable != nullptr) {
            PackBytes(shapeUniformScratch.ghostLookupBits, ghostLookup, 256);
            PackBytes(shapeUniformScratch.ghostTableBits, ghostTable, 1024);
        }

        std::string key;
        key.resize(sizeof(ShapeUniform));
        memcpy(&key[0], &shapeUniformScratch, sizeof(ShapeUniform));

        auto it = shapeStates.find(key);
        if (it != shapeStates.end()) {
            it->second.lastUse = ++cacheUseCounter;
            return it->second.state;
        }

        while (shapeStates.size() >= SHAPE_STATE_LIMIT) {
            EvictState(shapeStates);
        }

        SDL_GPUTextureSamplerBinding binding;
        SDL_zero(binding);
        binding.texture = scratchRawTexture;
        binding.sampler = nearestSampler;

        SDL_GPURenderStateCreateInfo stateInfo;
        SDL_zero(stateInfo);
        stateInfo.fragment_shader = shapeShader;
        stateInfo.num_sampler_bindings = 1;
        stateInfo.sampler_bindings = &binding;
        stateInfo.num_storage_textures = 0;
        stateInfo.num_storage_buffers = 0;
        SDL_GPURenderState* state = SDL_CreateGPURenderState(renderer, &stateInfo);
        if (state == nullptr) {
            DBG_WARN("Can't create shape render state: %s", SDL_GetError());
            return nullptr;
        }
        SDL_SetGPURenderStateFragmentUniforms(state, 0, &shapeUniformScratch, sizeof(shapeUniformScratch));
        CachedState entry;
        entry.state = state;
        entry.lastUse = ++cacheUseCounter;
        shapeStates[key] = entry;
        return state;
    }

    static void ReleaseStates()
    {
        FlushRenderer();
        for (auto& item : copyStates) {
            SDL_DestroyGPURenderState(item.second.state);
        }
        copyStates.clear();
        for (auto& item : shapeStates) {
            SDL_DestroyGPURenderState(item.second.state);
        }
        shapeStates.clear();
        if (paletteState != nullptr) {
            SDL_DestroyGPURenderState(paletteState);
            paletteState = nullptr;
        }
        if (nearestSampler != nullptr) {
            SDL_ReleaseGPUSampler(device, nearestSampler);
            nearestSampler = nullptr;
        }
        if (paletteShader != nullptr) {
            SDL_ReleaseGPUShader(device, paletteShader);
            paletteShader = nullptr;
        }
        if (copyShader != nullptr) {
            SDL_ReleaseGPUShader(device, copyShader);
            copyShader = nullptr;
        }
        if (shapeShader != nullptr) {
            SDL_ReleaseGPUShader(device, shapeShader);
            shapeShader = nullptr;
        }
    }

    static SDL_Texture* PoolUpload(const unsigned char* pixels, int pitch, int width, int height)
    {
        if (pixels == nullptr || width <= 0 || height <= 0) {
            return nullptr;
        }

        PoolEntry& entry = pool[poolNext];
        poolNext = (poolNext + 1) % POOL_SIZE;

        if (entry.texture == nullptr || entry.width < width || entry.height < height) {
            if (entry.texture != nullptr) {
                FlushRenderer();
                SDL_DestroyTexture(entry.texture);
                entry.texture = nullptr;
            }
            int newWidth = std::max(width, entry.width);
            int newHeight = std::max(height, entry.height);
            entry.texture =
                SDL_CreateTexture(renderer, SDL_PIXELFORMAT_INDEX8, SDL_TEXTUREACCESS_STREAMING, newWidth, newHeight);
            if (entry.texture == nullptr) {
                entry.width = 0;
                entry.height = 0;
                return nullptr;
            }
            entry.width = newWidth;
            entry.height = newHeight;
            SDL_SetTexturePalette(entry.texture, identityPalette);
            SDL_SetTextureScaleMode(entry.texture, SDL_SCALEMODE_NEAREST);
            SDL_SetTextureBlendMode(entry.texture, SDL_BLENDMODE_NONE);
        }

        SDL_Rect rect = {0, 0, width, height};
        if (!SDL_UpdateTexture(entry.texture, &rect, pixels, pitch)) {
            DBG_WARN("Can't upload an index texture: %s", SDL_GetError());
            return nullptr;
        }
        return entry.texture;
    }

    static SDL_Texture*
    ShapePoolUpload(const unsigned char* pixels, int sourcePitch, int sourceX, int sourceY, int width, int height)
    {
        if (pixels == nullptr || width <= 0 || height <= 0 || width > SHAPE_TEXTURE_SIZE || height > SHAPE_TEXTURE_SIZE
            || sourceX < 0 || sourceY < 0) {
            return nullptr;
        }

        PoolEntry& entry = shapePool[shapePoolNext];
        shapePoolNext = (shapePoolNext + 1) % SHAPE_POOL_SIZE;

        if (entry.texture == nullptr) {
            entry.texture = SDL_CreateTexture(
                renderer, SDL_PIXELFORMAT_INDEX8, SDL_TEXTUREACCESS_STREAMING, SHAPE_TEXTURE_SIZE, SHAPE_TEXTURE_SIZE);
            if (entry.texture == nullptr) {
                return nullptr;
            }
            entry.width = SHAPE_TEXTURE_SIZE;
            entry.height = SHAPE_TEXTURE_SIZE;
            SDL_SetTexturePalette(entry.texture, identityPalette);
            SDL_SetTextureScaleMode(entry.texture, SDL_SCALEMODE_NEAREST);
            SDL_SetTextureBlendMode(entry.texture, SDL_BLENDMODE_NONE);
        }

        shapeUpload.resize((size_t)width * height);
        for (int y = 0; y < height; ++y) {
            const unsigned char* srcRow = pixels + (size_t)(sourceY + y) * sourcePitch + sourceX;
            memcpy(&shapeUpload[(size_t)y * width], srcRow, width);
        }

        SDL_Rect rect = {0, 0, width, height};
        if (!SDL_UpdateTexture(entry.texture, &rect, &shapeUpload[0], width)) {
            DBG_WARN("Can't upload a shape texture: %s", SDL_GetError());
            return nullptr;
        }
        ++shapeUploadCount;
        return entry.texture;
    }

    static bool AllocateInAtlasPage(AtlasPage& page, int width, int height, int& outX, int& outY, bool commit)
    {
        int slotWidth = width + 2 * ATLAS_PADDING;
        int slotHeight = height + 2 * ATLAS_PADDING;
        if (slotWidth > SHAPE_TEXTURE_SIZE || slotHeight > SHAPE_TEXTURE_SIZE) {
            return false;
        }

        int nextX = page.nextX;
        int shelfY = page.shelfY;
        int shelfHeight = page.shelfHeight;
        if (nextX + slotWidth > SHAPE_TEXTURE_SIZE) {
            shelfY += shelfHeight;
            nextX = 0;
            shelfHeight = 0;
        }
        if (shelfY + slotHeight > SHAPE_TEXTURE_SIZE) {
            return false;
        }

        outX = nextX + ATLAS_PADDING;
        outY = shelfY + ATLAS_PADDING;
        if (commit) {
            page.nextX = nextX + slotWidth;
            page.shelfY = shelfY;
            page.shelfHeight = std::max(shelfHeight, slotHeight);
        }
        return true;
    }

    static bool CreateAtlasPage(int index)
    {
        SDL_Texture* texture = SDL_CreateTexture(
            renderer, SDL_PIXELFORMAT_INDEX8, SDL_TEXTUREACCESS_STREAMING, SHAPE_TEXTURE_SIZE, SHAPE_TEXTURE_SIZE);
        if (texture == nullptr) {
            DBG_WARN("Can't create a shape atlas page: %s", SDL_GetError());
            return false;
        }
        SDL_SetTexturePalette(texture, identityPalette);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
        AtlasPage& page = atlasPages[index];
        page.texture = texture;
        page.nextX = 0;
        page.shelfY = 0;
        page.shelfHeight = 0;
        page.lastUse = ++atlasUseCounter;
        return true;
    }

    static void EraseAtlasPageEntries(int pageIndex)
    {
        for (int buffer = 0; buffer < 2; ++buffer) {
            auto& entries = shapeAtlas[buffer];
            for (auto it = entries.begin(); it != entries.end();) {
                if (it->second.page == pageIndex) {
                    it = entries.erase(it);
                } else {
                    ++it;
                }
            }
        }
    }

    static bool GetStableFrameTexture(const void* identity,
                                      int shape_buffer,
                                      const unsigned char* pixels,
                                      int width,
                                      int height,
                                      SDL_Texture*& texture,
                                      int& outX,
                                      int& outY)
    {
        if (identity == nullptr || renderer == nullptr) {
            return false;
        }
        int buffer = shape_buffer != 0 ? 1 : 0;
        auto& entries = shapeAtlas[buffer];
        auto found = entries.find(identity);
        if (found != entries.end()) {
            if (found->second.width == width && found->second.height == height) {
                found->second.lastUse = ++atlasUseCounter;
                atlasPages[found->second.page].lastUse = atlasUseCounter;
                texture = atlasPages[found->second.page].texture;
                outX = found->second.x;
                outY = found->second.y;
                return true;
            }
            entries.erase(found);
        }

        if (width <= 0 || height <= 0 || width + 2 * ATLAS_PADDING > SHAPE_TEXTURE_SIZE
            || height + 2 * ATLAS_PADDING > SHAPE_TEXTURE_SIZE) {
            return false;
        }

        int pageIndex = -1;
        int entryX = 0;
        int entryY = 0;
        for (int i = 0; i < atlasPagesUsed; ++i) {
            if (AllocateInAtlasPage(atlasPages[i], width, height, entryX, entryY, false)) {
                pageIndex = i;
                AllocateInAtlasPage(atlasPages[i], width, height, entryX, entryY, true);
                break;
            }
        }

        if (pageIndex < 0) {
            if (atlasPagesUsed < ATLAS_PAGE_LIMIT) {
                pageIndex = atlasPagesUsed;
                if (!CreateAtlasPage(pageIndex)) {
                    return false;
                }
                atlasPagesUsed++;
                AllocateInAtlasPage(atlasPages[pageIndex], width, height, entryX, entryY, true);
            } else if (atlasPagesUsed > 0) {
                pageIndex = 0;
                for (int i = 1; i < atlasPagesUsed; ++i) {
                    if (atlasPages[i].lastUse < atlasPages[pageIndex].lastUse) {
                        pageIndex = i;
                    }
                }
                FlushRenderer();
                EraseAtlasPageEntries(pageIndex);
                AtlasPage& page = atlasPages[pageIndex];
                page.nextX = 0;
                page.shelfY = 0;
                page.shelfHeight = 0;
                if (!AllocateInAtlasPage(page, width, height, entryX, entryY, true)) {
                    return false;
                }
            } else {
                return false;
            }
        }

        SDL_Rect rect = {entryX, entryY, width, height};
        if (!SDL_UpdateTexture(atlasPages[pageIndex].texture, &rect, pixels, width)) {
            DBG_WARN("Can't upload a frame to the shape atlas: %s", SDL_GetError());
            return false;
        }
        ++shapeUploadCount;
        atlasPages[pageIndex].lastUse = ++atlasUseCounter;

        AtlasEntry entry;
        entry.page = pageIndex;
        entry.x = entryX;
        entry.y = entryY;
        entry.width = width;
        entry.height = height;
        entry.lastUse = atlasUseCounter;
        entries[identity] = entry;
        texture = atlasPages[pageIndex].texture;
        outX = entryX;
        outY = entryY;
        return true;
    }

    static void ResetShapes(int shape_buffer)
    {
        if (shape_buffer == 0 || shape_buffer == 1) {
            shapeAtlas[shape_buffer].clear();
        } else {
            shapeAtlas[0].clear();
            shapeAtlas[1].clear();
        }
    }

    static void ResetTileMemory(const void* start, size_t size)
    {
        if (start == nullptr || size == 0) {
            return;
        }

        uintptr_t rangeStart = reinterpret_cast<uintptr_t>(start);
        uintptr_t rangeEnd = rangeStart + size;
        bool dropped = false;
        for (auto it = iconCache.begin(); it != iconCache.end(); ++it) {
            uintptr_t tileStart = reinterpret_cast<uintptr_t>(it->first.pixels);
            size_t tileSize = (size_t)it->first.width * (size_t)it->first.height;
            uintptr_t tileEnd = tileStart + tileSize;
            if (tileEnd > rangeStart && tileStart < rangeEnd) {
                dropped = true;
                break;
            }
        }
        if (!dropped) {
            return;
        }

        FlushRenderer();
        for (auto it = iconCache.begin(); it != iconCache.end();) {
            uintptr_t tileStart = reinterpret_cast<uintptr_t>(it->first.pixels);
            size_t tileSize = (size_t)it->first.width * (size_t)it->first.height;
            uintptr_t tileEnd = tileStart + tileSize;
            if (tileEnd > rangeStart && tileStart < rangeEnd) {
                if (it->second.texture != nullptr) {
                    SDL_DestroyTexture(it->second.texture);
                }
                it = iconCache.erase(it);
            } else {
                ++it;
            }
        }
    }

    static unsigned long long GetTileUploads()
    {
        return tileUploadCount;
    }

    static unsigned long long GetShapeUploads()
    {
        return shapeUploadCount;
    }

    static unsigned long long GetReadbacks()
    {
        return readbackCount;
    }

    static unsigned long long GetPageUploads()
    {
        return pageUploadCount;
    }

    static unsigned long long GetSavedAreaTextures()
    {
        return savedAreaTextureCount;
    }

    static bool EnsureRotateTexture()
    {
        if (rotateTexture != nullptr) {
            return true;
        }
        rotateTexture = SDL_CreateTexture(
            renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, SHAPE_TEXTURE_SIZE, SHAPE_TEXTURE_SIZE);
        if (rotateTexture == nullptr) {
            DBG_WARN("Can't create the rotation target texture: %s", SDL_GetError());
            return false;
        }
        SDL_SetTextureBlendMode(rotateTexture, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(rotateTexture, SDL_SCALEMODE_NEAREST);
        return true;
    }

    static SDL_Texture* GetIconTexture(const unsigned char* pixels, int width, int height)
    {
        if (pixels == nullptr || width <= 0 || height <= 0) {
            return nullptr;
        }

        IconCacheKey key;
        key.pixels = pixels;
        key.width = width;
        key.height = height;

        auto it = iconCache.find(key);
        if (it != iconCache.end()) {
            it->second.lastUse = ++cacheUseCounter;
            return it->second.texture;
        }

        while (iconCache.size() >= ICON_CACHE_LIMIT) {
            auto oldest = iconCache.begin();
            for (auto entry = iconCache.begin(); entry != iconCache.end(); ++entry) {
                if (entry->second.lastUse < oldest->second.lastUse) {
                    oldest = entry;
                }
            }
            FlushRenderer();
            if (oldest->second.texture != nullptr) {
                SDL_DestroyTexture(oldest->second.texture);
            }
            iconCache.erase(oldest);
        }

        SDL_Texture* texture =
            SDL_CreateTexture(renderer, SDL_PIXELFORMAT_INDEX8, SDL_TEXTUREACCESS_STREAMING, width, height);
        if (texture == nullptr) {
            return nullptr;
        }
        SDL_SetTexturePalette(texture, identityPalette);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
        if (!SDL_UpdateTexture(texture, nullptr, pixels, width)) {
            FlushRenderer();
            SDL_DestroyTexture(texture);
            return nullptr;
        }
        ++tileUploadCount;
        IconCacheEntry entry;
        entry.texture = texture;
        entry.lastUse = ++cacheUseCounter;
        iconCache[key] = entry;
        return texture;
    }

    static void DrawTexture(GpuBuffer* dst,
                            SDL_Texture* src,
                            int srcX,
                            int srcY,
                            int srcW,
                            int srcH,
                            int dstX,
                            int dstY,
                            int dstW,
                            int dstH,
                            bool blend,
                            SDL_GPURenderState* state)
    {
        if (dst == nullptr || src == nullptr || srcW <= 0 || srcH <= 0 || dstW <= 0 || dstH <= 0) {
            return;
        }

        SetTarget(dst->texture);
        SDL_SetTextureBlendMode(src, blend ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(src, SDL_SCALEMODE_NEAREST);
        SDL_SetGPURenderState(renderer, state);
        SDL_FRect srcRect = {(float)srcX, (float)srcY, (float)srcW, (float)srcH};
        SDL_FRect dstRect = {(float)dstX, (float)dstY, (float)dstW, (float)dstH};
        bool ok = SDL_RenderTexture(renderer, src, &srcRect, &dstRect);
        if (!ok) {
            DBG_WARN("SDL_RenderTexture failed: %s", SDL_GetError());
        }
        if (state != nullptr) {
            SDL_SetGPURenderState(renderer, nullptr);
        }
        MarkDirty(dst);
    }

    static bool EnsureBlitScratch(int width, int height)
    {
        if (width <= 0 || height <= 0) {
            return false;
        }
        if (width > maxTextureSize || height > maxTextureSize) {
            DBG_WARN("Copy of %dx%d exceeds the maximum texture size %d", width, height, maxTextureSize);
            return false;
        }
        if (blitScratchTexture != nullptr && blitScratchWidth >= width && blitScratchHeight >= height) {
            return true;
        }
        int newWidth = std::min(std::max(width, blitScratchWidth), maxTextureSize);
        int newHeight = std::min(std::max(height, blitScratchHeight), maxTextureSize);
        if (blitScratchTexture != nullptr) {
            if (boundTarget == blitScratchTexture) {
                SetTarget(nullptr);
            }
            DestroyTexture(blitScratchTexture);
            blitScratchWidth = 0;
            blitScratchHeight = 0;
        }
        blitScratchTexture =
            SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, newWidth, newHeight);
        if (blitScratchTexture == nullptr) {
            DBG_WARN("Can't create the GPU copy scratch texture: %s", SDL_GetError());
            return false;
        }
        SDL_SetTextureBlendMode(blitScratchTexture, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(blitScratchTexture, SDL_SCALEMODE_NEAREST);
        blitScratchWidth = newWidth;
        blitScratchHeight = newHeight;
        return true;
    }

    static bool CopyToScratch(SDL_Texture* src, int sx, int sy, int width, int height)
    {
        if (src == nullptr || width <= 0 || height <= 0 || sx < 0 || sy < 0 || sx + width > src->w
            || sy + height > src->h || !EnsureBlitScratch(width, height)) {
            return false;
        }

        SetTarget(blitScratchTexture);
        SDL_SetTextureBlendMode(src, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(src, SDL_SCALEMODE_NEAREST);
        SDL_SetGPURenderState(renderer, nullptr);
        SDL_FRect srcRect = {(float)sx, (float)sy, (float)width, (float)height};
        SDL_FRect dstRect = {0.0f, 0.0f, (float)width, (float)height};
        if (!SDL_RenderTexture(renderer, src, &srcRect, &dstRect)) {
            DBG_WARN("SDL_RenderTexture failed while copying to scratch: %s", SDL_GetError());
            return false;
        }
        return true;
    }

    static bool CopyToShapeScratch(SDL_Texture* src, int sx, int sy, int width, int height, int destX, int destY)
    {
        if (src == nullptr || width <= 0 || height <= 0 || width > SCRATCH_SIZE || height > SCRATCH_SIZE || sx < 0
            || sy < 0 || sx + width > src->w || sy + height > src->h || destX < 0 || destY < 0
            || destX + width > SCRATCH_SIZE || destY + height > SCRATCH_SIZE) {
            return false;
        }

        SetTarget(scratchTexture);
        SDL_SetTextureBlendMode(src, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(src, SDL_SCALEMODE_NEAREST);
        SDL_SetGPURenderState(renderer, nullptr);
        SDL_FRect srcRect = {(float)sx, (float)sy, (float)width, (float)height};
        SDL_FRect dstRect = {(float)destX, (float)destY, (float)width, (float)height};
        if (!SDL_RenderTexture(renderer, src, &srcRect, &dstRect)) {
            DBG_WARN("SDL_RenderTexture failed while copying to the shape scratch: %s", SDL_GetError());
            return false;
        }
        return true;
    }

    static void DrawSolidRects(GpuBuffer* dst,
                               const GraphicViewPortClass& vp,
                               const GpuColorRect* rects,
                               int count,
                               int clipX,
                               int clipY,
                               int clipW,
                               int clipH)
    {
        if (dst == nullptr || rects == nullptr || count <= 0) {
            return;
        }

        SetTarget(dst->texture);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
        SDL_SetGPURenderState(renderer, nullptr);

        int vpX = vp.Get_XPos();
        int vpY = vp.Get_YPos();

        for (int i = 0; i < count; ++i) {
            int x0 = std::max(rects[i].x, clipX);
            int y0 = std::max(rects[i].y, clipY);
            int x1 = std::min(rects[i].x + rects[i].w, clipX + clipW);
            int y1 = std::min(rects[i].y + rects[i].h, clipY + clipH);
            if (x1 <= x0 || y1 <= y0) {
                continue;
            }
            unsigned char color = rects[i].color;
            SDL_SetRenderDrawColor(renderer, color, color, color, color != 0 ? 255 : 0);
            SDL_FRect rect = {(float)(vpX + x0), (float)(vpY + y0), (float)(x1 - x0), (float)(y1 - y0)};
            SDL_RenderFillRect(renderer, &rect);
        }

        MarkDirty(dst);
    }

    static bool Clear(GraphicViewPortClass& vp, unsigned char color)
    {
        GpuBuffer* dst = EnsureViewport(vp);
        if (dst == nullptr) {
            return false;
        }
        GpuColorRect rect = {0, 0, vp.Get_Width(), vp.Get_Height(), color};
        DrawSolidRects(dst, vp, &rect, 1, 0, 0, vp.Get_Width(), vp.Get_Height());

        /*
    ** Clearing a whole page is also reflected in the CPU shadow buffer. Movies
    ** and a few other paths write raw pixels into the shadow right after a clear.
    */
        GraphicBufferClass* bufferClass = vp.Get_Graphic_Buffer();
        if (bufferClass != nullptr && vp.Get_XPos() == 0 && vp.Get_YPos() == 0 && vp.Get_Width() == dst->width
            && vp.Get_Height() == dst->height) {
            unsigned char* shadow = static_cast<unsigned char*>(bufferClass->Get_Shadow_Data());
            int pitch = bufferClass->Get_Shadow_Pitch();
            if (shadow != nullptr && pitch >= dst->width) {
                for (int y = 0; y < dst->height; ++y) {
                    memset(shadow + (size_t)y * pitch, color, dst->width);
                }
                dst->shadowSynced = true;
            }
        }
        return true;
    }

    static bool FillRect(GraphicViewPortClass& vp, int sx, int sy, int dx, int dy, unsigned char color)
    {
        if (sx >= vp.Get_Width() || sy >= vp.Get_Height() || dx < 0 || dy < 0) {
            return true;
        }
        GpuBuffer* dst = EnsureViewport(vp);
        if (dst == nullptr) {
            return false;
        }
        sx = std::max(sx, 0);
        sy = std::max(sy, 0);
        dx = std::min(dx, vp.Get_Width() - 1);
        dy = std::min(dy, vp.Get_Height() - 1);
        GpuColorRect rect = {sx, sy, dx - sx + 1, dy - sy + 1, color};
        DrawSolidRects(dst, vp, &rect, 1, 0, 0, vp.Get_Width(), vp.Get_Height());

        GraphicBufferClass* bufferClass = vp.Get_Graphic_Buffer();
        if (bufferClass != nullptr && sx == 0 && sy == 0 && dx == vp.Get_Width() - 1 && dy == vp.Get_Height() - 1
            && vp.Get_XPos() == 0 && vp.Get_YPos() == 0 && vp.Get_Width() == dst->width
            && vp.Get_Height() == dst->height) {
            unsigned char* shadow = static_cast<unsigned char*>(bufferClass->Get_Shadow_Data());
            int pitch = bufferClass->Get_Shadow_Pitch();
            if (shadow != nullptr && pitch >= dst->width) {
                for (int y = 0; y < dst->height; ++y) {
                    memset(shadow + (size_t)y * pitch, color, dst->width);
                }
                dst->shadowSynced = true;
            }
        }
        return true;
    }

    static bool PutPixel(GraphicViewPortClass& vp, int x, int y, unsigned char color)
    {
        if ((unsigned)x >= (unsigned)vp.Get_Width() || (unsigned)y >= (unsigned)vp.Get_Height()) {
            return true;
        }
        GpuBuffer* dst = EnsureViewport(vp);
        if (dst == nullptr) {
            return false;
        }
        GpuColorRect rect = {x, y, 1, 1, color};
        DrawSolidRects(dst, vp, &rect, 1, 0, 0, vp.Get_Width(), vp.Get_Height());
        return true;
    }

    static int GetPixel(GraphicViewPortClass& vp, int x, int y)
    {
        if ((unsigned)x >= (unsigned)vp.Get_Width() || (unsigned)y >= (unsigned)vp.Get_Height()) {
            return 0;
        }
        GpuBuffer* gb = EnsureViewport(vp);
        if (gb == nullptr) {
            return 0;
        }
        GraphicBufferClass* bufferClass = vp.Get_Graphic_Buffer();
        SyncToCPU(bufferClass);
        const unsigned char* shadow = static_cast<const unsigned char*>(bufferClass->Get_Shadow_Data());
        int pitch = bufferClass->Get_Shadow_Pitch();
        if (shadow == nullptr) {
            return 0;
        }
        return shadow[(vp.Get_YPos() + y) * pitch + vp.Get_XPos() + x];
    }

    static unsigned Line_Get_Clipping(const GraphicViewPortClass& view, int x, int y)
    {
        unsigned flags = 0;
        if (y < 0) {
            flags |= 0x1;
        }
        if (y > view.Get_Height() - 1) {
            flags |= 0x2;
        }
        if (x < 0) {
            flags |= 0x4;
        }
        if (x > view.Get_Width() - 1) {
            flags |= 0x8;
        }
        return flags;
    }

    static void Line_Clip_Top(const GraphicViewPortClass& view, int& x1, int& y1, int x2, int y2)
    {
        x1 += (x2 - x1) * (0 - y1) / (y2 - y1);
        y1 = 0;
    }

    static void Line_Clip_Bottom(const GraphicViewPortClass& view, int& x1, int& y1, int x2, int y2)
    {
        x1 += (x2 - x1) * (y1 - view.Get_Height() - 1) / (y1 - y2);
        y1 = view.Get_Height() - 1;
    }

    static void Line_Clip_Left(const GraphicViewPortClass& view, int& x1, int& y1, int x2, int y2)
    {
        y1 += (y2 - y1) * (0 - x1) / (x2 - x1);
        x1 = 0;
    }

    static void Line_Clip_Right(const GraphicViewPortClass& view, int& x1, int& y1, int x2, int y2)
    {
        y1 += (y2 - y1) * (x1 - view.Get_Width() - 1) / (x1 - x2);
        x1 = view.Get_Width() - 1;
    }

    static bool DrawLine(GraphicViewPortClass& vp, int sx, int sy, int dx, int dy, unsigned char color)
    {
        GpuBuffer* dst = EnsureViewport(vp);
        if (dst == nullptr) {
            return false;
        }

        int increment = 1;

        if (unsigned(sx) >= unsigned(vp.Get_Width()) || unsigned(sy) >= unsigned(vp.Get_Height())
            || unsigned(dx) >= unsigned(vp.Get_Width()) || unsigned(dy) >= unsigned(vp.Get_Height())) {
            while (true) {
                unsigned clip1 = Line_Get_Clipping(vp, sx, sy);
                unsigned clip2 = Line_Get_Clipping(vp, dx, dy);
                if (clip1 == 0 && clip2 == 0) {
                    break;
                }
                if ((clip1 & clip2) != 0) {
                    return true;
                }
                switch (clip1) {
                case 1:
                case 9:
                    Line_Clip_Top(vp, sx, sy, dx, dy);
                    break;
                case 2:
                case 6:
                    Line_Clip_Bottom(vp, sx, sy, dx, dy);
                    break;
                case 4:
                case 5:
                    Line_Clip_Left(vp, sx, sy, dx, dy);
                    break;
                case 8:
                case 10:
                    Line_Clip_Right(vp, sx, sy, dx, dy);
                    break;
                default:
                    switch (clip2) {
                    case 1:
                    case 9:
                        Line_Clip_Top(vp, dx, dy, sx, sy);
                        break;
                    case 2:
                    case 6:
                        Line_Clip_Bottom(vp, dx, dy, sx, sy);
                        break;
                    case 4:
                    case 5:
                        Line_Clip_Left(vp, dx, dy, sx, sy);
                        break;
                    case 8:
                    case 10:
                        Line_Clip_Right(vp, dx, dy, sx, sy);
                        break;
                    default:
                        break;
                    }
                    break;
                }
            }
        }

        std::vector<GpuColorRect> rects;
        auto add = [&rects, color](int x, int y) {
            GpuColorRect rect = {x, y, 1, 1, color};
            rects.push_back(rect);
        };

        dy -= sy;

        if (dy == 0) {
            if (sx >= dx) {
                std::swap(sx, dx);
            }
            rects.push_back({sx, sy, dx - sx + 1, 1, color});
            DrawSolidRects(dst, vp, &rects[0], (int)rects.size(), 0, 0, vp.Get_Width(), vp.Get_Height());
            return true;
        }

        if (dy < 0) {
            std::swap(sx, dx);
            dy = -dy;
            sy -= dy;
        }

        dx -= sx;

        if (dx == 0) {
            int y = sy;
            for (int i = 0; i <= dy; ++i) {
                add(sx, y);
                y++;
            }
            DrawSolidRects(dst, vp, &rects[0], (int)rects.size(), 0, 0, vp.Get_Width(), vp.Get_Height());
            return true;
        }

        if (dx < 0) {
            dx = -dx;
            increment = -1;
        }

        if (dx < dy) {
            int full = dy;
            int half = dy / 2;
            int x = sx;
            int y = sy;
            while (true) {
                add(x, y);
                if (dy-- == 0) {
                    break;
                }
                y++;
                half -= dx;
                if (half < 0) {
                    half += full;
                    x += increment;
                }
            }
        } else {
            int full = dx;
            int half = dx / 2;
            int x = sx;
            int y = sy;
            while (true) {
                add(x, y);
                if (dx-- == 0) {
                    break;
                }
                x += increment;
                half -= dy;
                if (half < 0) {
                    half += full;
                    y++;
                }
            }
        }

        DrawSolidRects(dst, vp, &rects[0], (int)rects.size(), 0, 0, vp.Get_Width(), vp.Get_Height());
        return true;
    }

    static bool DrawColorRects(GraphicViewPortClass& vp, const GpuColorRect* rects, int count)
    {
        GpuBuffer* dst = EnsureViewport(vp);
        if (dst == nullptr) {
            return false;
        }
        DrawSolidRects(dst, vp, rects, count, 0, 0, vp.Get_Width(), vp.Get_Height());
        return true;
    }

    static bool Blit(GraphicViewPortClass& srcVp,
                     GraphicViewPortClass& dstVp,
                     int src_x,
                     int src_y,
                     int dst_x,
                     int dst_y,
                     int w,
                     int h,
                     bool trans)
    {
        if (src_x >= srcVp.Get_Width() || src_y >= srcVp.Get_Height() || dst_x >= dstVp.Get_Width()
            || dst_y >= dstVp.Get_Height() || h < 0 || w < 1) {
            return true;
        }

        src_x = std::max(0, src_x);
        src_y = std::max(0, src_y);
        dst_x = std::max(0, dst_x);
        dst_y = std::max(0, dst_y);
        h = (dst_y + h) > dstVp.Get_Height() ? dstVp.Get_Height() - 1 - dst_y : h;
        w = (dst_x + w) > dstVp.Get_Width() ? dstVp.Get_Width() - 1 - dst_x : w;

        if (w <= 0 || h <= 0) {
            return true;
        }

        GpuBuffer* srcBuf = EnsureViewport(srcVp);
        GpuBuffer* dstBuf = EnsureViewport(dstVp);
        if (srcBuf == nullptr || dstBuf == nullptr) {
            return false;
        }
        int srcBufX = srcVp.Get_XPos() + src_x;
        int srcBufY = srcVp.Get_YPos() + src_y;
        int dstBufX = dstVp.Get_XPos() + dst_x;
        int dstBufY = dstVp.Get_YPos() + dst_y;

        // SDL_RenderTexture clips a source rectangle to the texture without
        // changing the destination rectangle, which would stretch the picture.
        // Keep the source rectangle inside the source buffer instead.
        w = std::min(w, srcBuf->width - srcBufX);
        h = std::min(h, srcBuf->height - srcBufY);
        if (w <= 0 || h <= 0) {
            return true;
        }

        if (srcBuf == dstBuf) {
            if (!CopyToScratch(srcBuf->texture, srcBufX, srcBufY, w, h)) {
                return false;
            }
            DrawTexture(dstBuf, blitScratchTexture, 0, 0, w, h, dstBufX, dstBufY, w, h, trans, nullptr);
        } else {
            DrawTexture(dstBuf, srcBuf->texture, srcBufX, srcBufY, w, h, dstBufX, dstBufY, w, h, trans, nullptr);
        }
        return true;
    }

    static bool Scale(GraphicViewPortClass& srcVp,
                      GraphicViewPortClass& dstVp,
                      int src_x,
                      int src_y,
                      int dst_x,
                      int dst_y,
                      int src_width,
                      int src_height,
                      int dst_width,
                      int dst_height,
                      bool trans,
                      const unsigned char* remap)
    {
        if (src_width <= 0 || src_height <= 0 || dst_width <= 0 || dst_height <= 0) {
            return true;
        }

        int src_x0 = src_x;
        int src_y0 = src_y;
        int dst_x0 = dst_x;
        int dst_y0 = dst_y;
        int dst_x1 = dst_width + dst_x;
        int dst_y1 = dst_height + dst_y;

        if (src_x < 0) {
            src_x0 = 0;
            dst_x0 = dst_x + ((dst_width * -src_x) / src_width);
        }
        if (src_y < 0) {
            src_y0 = 0;
            dst_y0 = dst_y + ((dst_height * -src_y) / src_height);
        }
        if (src_x + src_width > srcVp.Get_Width() + 1) {
            dst_x1 = dst_x + (dst_width * (srcVp.Get_Width() - src_x) / src_width);
        }
        if (src_y + src_height > srcVp.Get_Height() + 1) {
            dst_y1 = dst_y + (dst_height * (srcVp.Get_Height() - src_y) / src_height);
        }
        if (dst_x0 < 0) {
            dst_x0 = 0;
            src_x0 = src_x + ((src_width * -dst_x) / dst_width);
        }
        if (dst_y0 < 0) {
            dst_y0 = 0;
            src_y0 = src_y + ((src_height * -dst_y) / dst_height);
        }
        if (dst_x1 > dstVp.Get_Width() + 1) {
            dst_x1 = dstVp.Get_Width();
        }
        if (dst_y1 > dstVp.Get_Height() + 1) {
            dst_y1 = dstVp.Get_Height();
        }
        if (dst_y0 > dst_y1 || dst_x0 > dst_x1) {
            return true;
        }

        int outW = dst_x1 - dst_x0;
        int outH = dst_y1 - dst_y0;
        if (outW <= 0 || outH <= 0) {
            return true;
        }

        GpuBuffer* srcBuf = EnsureViewport(srcVp);
        GpuBuffer* dstBuf = EnsureViewport(dstVp);
        if (srcBuf == nullptr || dstBuf == nullptr) {
            return false;
        }

        int srcBufX = srcVp.Get_XPos() + src_x0;
        int srcBufY = srcVp.Get_YPos() + src_y0;
        int srcW = std::min(src_width, srcBuf->width - srcBufX);
        int srcH = std::min(src_height, srcBuf->height - srcBufY);
        if (srcW <= 0 || srcH <= 0) {
            return true;
        }

        // Keep the scale factor when the source buffer ends before the requested
        // source rectangle does, so the valid part is not stretched.
        if (srcW < src_width) {
            outW = (int)((long long)outW * srcW / src_width);
            if (outW <= 0) {
                return true;
            }
        }
        if (srcH < src_height) {
            outH = (int)((long long)outH * srcH / src_height);
            if (outH <= 0) {
                return true;
            }
        }

        int dstBufX = dstVp.Get_XPos() + dst_x0;
        int dstBufY = dstVp.Get_YPos() + dst_y0;

        SDL_GPURenderState* state = nullptr;
        if (remap != nullptr) {
            Uint32 flags = COPY_USE_REMAP | (trans ? COPY_MASK_SRC_ZERO : 0);
            state = GetCopyState(flags, remap);
            if (state == nullptr) {
                return false;
            }
        }

        SDL_Texture* sourceTexture = srcBuf->texture;
        int sourceX = srcBufX;
        int sourceY = srcBufY;

        if (srcBuf == dstBuf) {
            if (!CopyToScratch(srcBuf->texture, srcBufX, srcBufY, srcW, srcH)) {
                return false;
            }
            sourceTexture = blitScratchTexture;
            sourceX = 0;
            sourceY = 0;
        }

        DrawTexture(dstBuf,
                    sourceTexture,
                    sourceX,
                    sourceY,
                    srcW,
                    srcH,
                    dstBufX,
                    dstBufY,
                    outW,
                    outH,
                    remap == nullptr && trans,
                    state);
        return true;
    }

    static bool Remap(GraphicViewPortClass& vp, int x, int y, int width, int height, const unsigned char* remap)
    {
        if (remap == nullptr) {
            return true;
        }

        int xstart = x;
        int ystart = y;
        int xend = x + width - 1;
        int yend = y + height - 1;
        if (xstart >= vp.Get_Width() || ystart >= vp.Get_Height() || xend < 0 || yend < 0) {
            return true;
        }
        xstart = std::max(xstart, 0);
        ystart = std::max(ystart, 0);
        xend = std::min(xend, vp.Get_Width() - 1);
        yend = std::min(yend, vp.Get_Height() - 1);
        int w = xend - xstart + 1;
        int h = yend - ystart + 1;
        if (w <= 0 || h <= 0) {
            return true;
        }

        GpuBuffer* dst = EnsureViewport(vp);
        if (dst == nullptr) {
            return false;
        }

        int bufX = vp.Get_XPos() + xstart;
        int bufY = vp.Get_YPos() + ystart;

        if (!CopyToScratch(dst->texture, bufX, bufY, w, h)) {
            return false;
        }

        SDL_GPURenderState* state = GetCopyState(COPY_USE_REMAP, remap);
        if (state == nullptr) {
            return false;
        }
        DrawTexture(dst, blitScratchTexture, 0, 0, w, h, bufX, bufY, w, h, false, state);
        return true;
    }

    static bool CoordinateRemap(GraphicViewPortClass& vp,
                                int x,
                                int y,
                                int width,
                                int height,
                                const unsigned char* lut,
                                const unsigned char* tables,
                                int shades)
    {
        if (lut == nullptr || tables == nullptr || shades <= 0) {
            return false;
        }
        if (width <= 0 || height <= 0) {
            return true;
        }
        shades = std::min(shades, 256);

        GpuBuffer* dst = EnsureViewport(vp);
        if (dst == nullptr) {
            return false;
        }

        int vpX = vp.Get_XPos();
        int vpY = vp.Get_YPos();
        int vpWidth = vp.Get_Width();
        int vpHeight = vp.Get_Height();

        int counts[256];
        memset(counts, 0, sizeof(counts));
        int total = 0;
        for (int yi = 0; yi < height; ++yi) {
            int dstBufY = vpY + y + yi;
            if (y + yi < 0 || y + yi >= vpHeight || dstBufY < 0 || dstBufY >= dst->height) {
                continue;
            }
            for (int xi = 0; xi < width; ++xi) {
                int dstBufX = vpX + x + xi;
                if (x + xi < 0 || x + xi >= vpWidth || dstBufX < 0 || dstBufX >= dst->width) {
                    continue;
                }
                const unsigned char* entry = lut + ((size_t)yi * width + xi) * 3;
                int shade = entry[2];
                if (shade >= shades) {
                    continue;
                }
                int srcX = vpX + x + entry[0];
                int srcY = vpY + y + entry[1];
                if (srcX < 0 || srcX >= dst->width || srcY < 0 || srcY >= dst->height) {
                    continue;
                }
                counts[shade]++;
                ++total;
            }
        }
        if (total == 0) {
            return true;
        }

        if ((size_t)total > (size_t)std::numeric_limits<int>::max() / 6) {
            return false;
        }

        SDL_GPURenderState* states[256];
        memset(states, 0, sizeof(states));
        for (int s = 0; s < shades; ++s) {
            if (counts[s] == 0) {
                continue;
            }
            states[s] = GetCopyState(COPY_USE_REMAP, tables + (size_t)s * 256);
            if (states[s] == nullptr) {
                return false;
            }
        }

        vortexVertices.resize((size_t)total * 4);
        vortexIndices.resize((size_t)total * 6);

        int vertexCursor[256];
        int indexCursor[256];
        int vertexOffset[256];
        int indexOffset[256];
        int vertexTotal = 0;
        int indexTotal = 0;
        for (int s = 0; s < 256; ++s) {
            vertexOffset[s] = vertexTotal;
            indexOffset[s] = indexTotal;
            vertexCursor[s] = vertexTotal;
            indexCursor[s] = indexTotal;
            vertexTotal += counts[s] * 4;
            indexTotal += counts[s] * 6;
        }

        if (!CopyToScratch(dst->texture, 0, 0, dst->width, dst->height)) {
            return false;
        }
        float texWidth = (float)blitScratchWidth;
        float texHeight = (float)blitScratchHeight;
        SDL_FColor white = {1.0f, 1.0f, 1.0f, 1.0f};

        for (int yi = 0; yi < height; ++yi) {
            int dstBufY = vpY + y + yi;
            if (y + yi < 0 || y + yi >= vpHeight || dstBufY < 0 || dstBufY >= dst->height) {
                continue;
            }
            for (int xi = 0; xi < width; ++xi) {
                int dstBufX = vpX + x + xi;
                if (x + xi < 0 || x + xi >= vpWidth || dstBufX < 0 || dstBufX >= dst->width) {
                    continue;
                }
                const unsigned char* entry = lut + ((size_t)yi * width + xi) * 3;
                int shade = entry[2];
                if (shade >= shades) {
                    continue;
                }
                int srcX = vpX + x + entry[0];
                int srcY = vpY + y + entry[1];
                if (srcX < 0 || srcX >= dst->width || srcY < 0 || srcY >= dst->height) {
                    continue;
                }

                float u = ((float)srcX + 0.5f) / texWidth;
                float v = ((float)srcY + 0.5f) / texHeight;
                float px = (float)dstBufX;
                float py = (float)dstBufY;
                int vertexBase = vertexCursor[shade];
                int indexBase = indexCursor[shade];
                int localVertex = vertexBase - vertexOffset[shade];

                SDL_Vertex corner;
                corner.color = white;
                corner.tex_coord.x = u;
                corner.tex_coord.y = v;
                corner.position.x = px;
                corner.position.y = py;
                vortexVertices[vertexBase + 0] = corner;
                corner.position.x = px + 1.0f;
                vortexVertices[vertexBase + 1] = corner;
                corner.position.y = py + 1.0f;
                vortexVertices[vertexBase + 2] = corner;
                corner.position.x = px;
                vortexVertices[vertexBase + 3] = corner;

                vortexIndices[indexBase + 0] = localVertex + 0;
                vortexIndices[indexBase + 1] = localVertex + 1;
                vortexIndices[indexBase + 2] = localVertex + 2;
                vortexIndices[indexBase + 3] = localVertex + 0;
                vortexIndices[indexBase + 4] = localVertex + 2;
                vortexIndices[indexBase + 5] = localVertex + 3;

                vertexCursor[shade] += 4;
                indexCursor[shade] += 6;
            }
        }

        SetTarget(dst->texture);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
        SDL_SetTextureBlendMode(blitScratchTexture, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(blitScratchTexture, SDL_SCALEMODE_NEAREST);

        bool ok = true;
        for (int s = 0; s < shades; ++s) {
            if (counts[s] == 0) {
                continue;
            }
            SDL_SetGPURenderState(renderer, states[s]);
            if (!SDL_RenderGeometry(renderer,
                                    blitScratchTexture,
                                    &vortexVertices[(size_t)vertexOffset[s]],
                                    counts[s] * 4,
                                    &vortexIndices[(size_t)indexOffset[s]],
                                    counts[s] * 6)) {
                DBG_WARN("SDL_RenderGeometry failed for the chronal vortex: %s", SDL_GetError());
                ok = false;
                break;
            }
        }
        SDL_SetGPURenderState(renderer, nullptr);
        MarkDirty(dst);
        return ok;
    }

    static bool DrawIndexed(GraphicViewPortClass& dstVp,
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
        if (pixels == nullptr || w <= 0 || h <= 0) {
            return true;
        }

        if (dst_x < 0) {
            int cut = -dst_x;
            src_x += cut;
            w -= cut;
            dst_x = 0;
        }
        if (dst_y < 0) {
            int cut = -dst_y;
            src_y += cut;
            h -= cut;
            dst_y = 0;
        }
        if (dst_x + w > dstVp.Get_Width()) {
            w = dstVp.Get_Width() - dst_x;
        }
        if (dst_y + h > dstVp.Get_Height()) {
            h = dstVp.Get_Height() - dst_y;
        }
        if (w <= 0 || h <= 0) {
            return true;
        }
        if (src_x < 0 || src_y < 0) {
            return true;
        }
        if (src_x + w > src_w || src_y + h > src_h) {
            w = std::min(w, src_w - src_x);
            h = std::min(h, src_h - src_y);
            if (w <= 0 || h <= 0) {
                return true;
            }
        }

        GpuBuffer* dst = EnsureViewport(dstVp);
        if (dst == nullptr) {
            return false;
        }

        SDL_Texture* source = GetIconTexture(pixels, src_w, src_h);
        if (source == nullptr) {
            return false;
        }

        int bufX = dstVp.Get_XPos() + dst_x;
        int bufY = dstVp.Get_YPos() + dst_y;

        if (remap != nullptr) {
            SDL_GPURenderState* state = GetCopyState(COPY_USE_REMAP | COPY_SKIP_RESULT_ZERO, remap);
            if (state == nullptr) {
                return false;
            }
            DrawTexture(dst, source, src_x, src_y, w, h, bufX, bufY, w, h, false, state);
        } else {
            DrawTexture(dst, source, src_x, src_y, w, h, bufX, bufY, w, h, trans, nullptr);
        }
        return true;
    }

    static bool DrawPredator(GraphicViewPortClass& dstVp,
                             const unsigned char* pixels,
                             int width,
                             int height,
                             int x,
                             int y,
                             unsigned int flags,
                             int pred_frame)
    {
        if (pixels == nullptr || width <= 0 || height <= 0) {
            return true;
        }

        // Buffer_Frame_To_Page has already applied SHAPE_CENTER to x and y.
        int xstart = x;
        int ystart = y;
        int xend = x + width - 1;
        int yend = y + height - 1;

        if (xstart >= dstVp.Get_Width() || ystart >= dstVp.Get_Height() || xend <= 0 || yend <= 0) {
            return true;
        }

        int src_offset_x = 0;
        int src_offset_y = 0;
        if (xstart < 0) {
            src_offset_x = -xstart;
            xstart = 0;
        }
        if (ystart < 0) {
            src_offset_y = -ystart;
            ystart = 0;
        }
        if (xend >= dstVp.Get_Width() - 1) {
            xend = dstVp.Get_Width() - 1;
        }
        if (yend >= dstVp.Get_Height() - 1) {
            yend = dstVp.Get_Height() - 1;
        }

        int blit_width = xend - xstart + 1;
        int blit_height = yend - ystart + 1;
        if (blit_width <= 0 || blit_height <= 0 || src_offset_x >= width || src_offset_y >= height) {
            return true;
        }

        GpuBuffer* dst = EnsureViewport(dstVp);
        if (dst == nullptr) {
            return false;
        }

        int stride = dstVp.Get_XAdd() + dstVp.Get_Width() + dstVp.Get_Pitch();
        if (stride <= 0) {
            return false;
        }

        int shapeX0 = dstVp.Get_XPos() + xstart;
        int shapeY0 = dstVp.Get_YPos() + ystart;
        int shapeX1 = shapeX0 + blit_width - 1;
        int shapeY1 = shapeY0 + blit_height - 1;

        // The offsets can wrap around at the end of a buffer row, so copy whole
        // buffer rows when the shape comes close to a row boundary.
        bool wraps = shapeX0 < 5 || shapeX1 + 5 >= stride;
        int copyX = wraps ? 0 : std::max(0, shapeX0 - 5);
        int copyXEnd = wraps ? dst->width - 1 : std::min(dst->width - 1, shapeX1 + 5);
        int copyY = std::max(0, shapeY0);
        int copyYEnd = std::min(dst->height - 1, shapeY1 + 1);
        if (copyXEnd < copyX || copyYEnd < copyY) {
            return false;
        }
        int copyWidth = copyXEnd - copyX + 1;
        int copyHeight = copyYEnd - copyY + 1;
        if (!EnsureBlitScratch(copyWidth, copyHeight)) {
            return false;
        }

        static const int PredNegTable[8] = {-1, -3, -2, -5, -2, -3, -4, -1};
        static const int PredPosTable[8] = {1, 3, 2, 5, 2, 3, 4, 1};
        bool negative = pred_frame < 0;
        unsigned frame = ((unsigned)pred_frame) % 8;
        bool maskZero = (flags & SHAPE_TRANS) != 0;
        long long limit = (long long)dstVp.Get_Height() * stride;

        std::vector<SDL_Vertex> vertices;
        std::vector<int> indices;
        SDL_FColor white = {1.0f, 1.0f, 1.0f, 1.0f};
        float texWidth = (float)blitScratchWidth;
        float texHeight = (float)blitScratchHeight;

        for (int i = 0; i < blit_height; ++i) {
            for (int j = 0; j < blit_width; ++j) {
                unsigned char srcByte = pixels[(size_t)(src_offset_y + i) * width + src_offset_x + j];
                if (maskZero && srcByte == 0) {
                    continue;
                }

                int offset = negative ? (PredNegTable[frame] + stride) : PredPosTable[frame];
                frame = (frame + 1) % 8;

                long long relative = (long long)ystart * stride + xstart + (long long)i * stride + j + offset;
                if (relative >= limit) {
                    continue;
                }

                int bx = shapeX0 + j;
                int by = shapeY0 + i;
                long long target = (long long)by * stride + bx + offset;
                if (target < 0) {
                    return false;
                }
                int targetRow = (int)(target / stride);
                int targetCol = (int)(target % stride);
                if (targetRow < copyY || targetRow > copyYEnd || targetCol < copyX || targetCol > copyXEnd
                    || targetRow >= dst->height || targetCol >= dst->width) {
                    return false;
                }

                if (vertices.size() + 4 > (size_t)std::numeric_limits<int>::max()
                    || indices.size() + 6 > (size_t)std::numeric_limits<int>::max()) {
                    return false;
                }

                float u = ((float)(targetCol - copyX) + 0.5f) / texWidth;
                float v = ((float)(targetRow - copyY) + 0.5f) / texHeight;
                int base = (int)vertices.size();

                SDL_Vertex corner;
                corner.position.x = (float)bx;
                corner.position.y = (float)by;
                corner.color = white;
                corner.tex_coord.x = u;
                corner.tex_coord.y = v;
                vertices.push_back(corner);

                corner.position.x = (float)(bx + 1);
                vertices.push_back(corner);

                corner.position.x = (float)(bx + 1);
                corner.position.y = (float)(by + 1);
                vertices.push_back(corner);

                corner.position.x = (float)bx;
                corner.position.y = (float)(by + 1);
                vertices.push_back(corner);

                indices.push_back(base + 0);
                indices.push_back(base + 1);
                indices.push_back(base + 2);
                indices.push_back(base + 0);
                indices.push_back(base + 2);
                indices.push_back(base + 3);
            }
        }

        if (vertices.empty()) {
            return true;
        }

        if (!CopyToScratch(dst->texture, copyX, copyY, copyWidth, copyHeight)) {
            return false;
        }

        SetTarget(dst->texture);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
        SDL_SetTextureBlendMode(blitScratchTexture, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(blitScratchTexture, SDL_SCALEMODE_NEAREST);
        SDL_SetGPURenderState(renderer, nullptr);
        bool ok = SDL_RenderGeometry(
            renderer, blitScratchTexture, &vertices[0], (int)vertices.size(), &indices[0], (int)indices.size());
        if (!ok) {
            DBG_WARN("SDL_RenderGeometry failed for the predator shape: %s", SDL_GetError());
        }
        MarkDirty(dst);
        return ok;
    }

    static bool DrawFrameTexture(GraphicViewPortClass& dstVp,
                                 SDL_Texture* source,
                                 int sourceX,
                                 int sourceY,
                                 int blitWidth,
                                 int blitHeight,
                                 int dstBufX,
                                 int dstBufY,
                                 unsigned int flags,
                                 const unsigned char* fading_table,
                                 int fade_count,
                                 const unsigned char* ghost_lookup,
                                 const unsigned char* ghost_table);

    static bool DrawRotatedFrame(GraphicViewPortClass& dstVp,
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
                                 const void* stable_frame,
                                 int shape_buffer,
                                 int rotation);

    static bool DrawFrameTexture(GraphicViewPortClass& dstVp,
                                 SDL_Texture* source,
                                 int sourceX,
                                 int sourceY,
                                 int blitWidth,
                                 int blitHeight,
                                 int dstBufX,
                                 int dstBufY,
                                 unsigned int flags,
                                 const unsigned char* fading_table,
                                 int fade_count,
                                 const unsigned char* ghost_lookup,
                                 const unsigned char* ghost_table)
    {
        if (source == nullptr || blitWidth <= 0 || blitHeight <= 0) {
            return true;
        }
        GpuBuffer* dst = EnsureViewport(dstVp);
        if (dst == nullptr) {
            return false;
        }

        bool maskZero = (flags & SHAPE_TRANS) != 0;
        bool ghost = (flags & SHAPE_GHOST) != 0 && ghost_lookup != nullptr && ghost_table != nullptr;
        bool fade = (flags & SHAPE_FADING) != 0 && fade_count > 0 && fading_table != nullptr;

        if (!ghost && !fade) {
            DrawTexture(dst,
                        source,
                        sourceX,
                        sourceY,
                        blitWidth,
                        blitHeight,
                        dstBufX,
                        dstBufY,
                        blitWidth,
                        blitHeight,
                        maskZero,
                        nullptr);
            return true;
        }

        if (ghost) {
            if (!CopyToShapeScratch(dst->texture, dstBufX, dstBufY, blitWidth, blitHeight, sourceX, sourceY)) {
                return false;
            }
        }

        Uint32 gpuFlags = 0;
        if (maskZero) {
            gpuFlags |= GPU_SHAPE_MASK_ZERO;
        }
        if (ghost) {
            gpuFlags |= GPU_SHAPE_GHOST;
        }
        if (fade) {
            gpuFlags |= GPU_SHAPE_FADE;
        }

        SDL_GPURenderState* state =
            GetShapeState(gpuFlags, fade ? fade_count : 0, fading_table, ghost_lookup, ghost_table);
        if (state == nullptr) {
            return false;
        }

        DrawTexture(dst,
                    source,
                    sourceX,
                    sourceY,
                    blitWidth,
                    blitHeight,
                    dstBufX,
                    dstBufY,
                    blitWidth,
                    blitHeight,
                    false,
                    state);
        return true;
    }

    static bool DrawFrame(GraphicViewPortClass& dstVp,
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
        if (pixels == nullptr || width <= 0 || height <= 0) {
            return true;
        }

        if (rotation != 0) {
            if (flags & SHAPE_PREDATOR) {
                return false;
            }
            return DrawRotatedFrame(dstVp,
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
                                    stable_frame,
                                    shape_buffer,
                                    rotation);
        }

        if (flags & SHAPE_PREDATOR) {
            if (flags & (SHAPE_GHOST | SHAPE_FADING | SHAPE_PARTIAL)) {
                return false;
            }
            return DrawPredator(dstVp, pixels, width, height, x, y, flags, pred_frame);
        }

        // Buffer_Frame_To_Page has already applied SHAPE_CENTER to x and y.
        int xstart = x;
        int ystart = y;
        int xend = x + width - 1;
        int yend = y + height - 1;

        if (xstart >= dstVp.Get_Width() || ystart >= dstVp.Get_Height() || xend <= 0 || yend <= 0) {
            return true;
        }

        int src_offset_x = 0;
        int src_offset_y = 0;

        if (xstart < 0) {
            src_offset_x = -xstart;
            xstart = 0;
        }
        if (ystart < 0) {
            src_offset_y = -ystart;
            ystart = 0;
        }
        if (xend >= dstVp.Get_Width() - 1) {
            xend = dstVp.Get_Width() - 1;
        }
        if (yend >= dstVp.Get_Height() - 1) {
            yend = dstVp.Get_Height() - 1;
        }

        int blit_width = xend - xstart + 1;
        int blit_height = yend - ystart + 1;
        if (blit_width <= 0 || blit_height <= 0 || src_offset_x >= width || src_offset_y >= height) {
            return true;
        }

        int dstBufX = dstVp.Get_XPos() + xstart;
        int dstBufY = dstVp.Get_YPos() + ystart;

        SDL_Texture* source = nullptr;
        int sourceX = 0;
        int sourceY = 0;
        if (stable_frame == nullptr
            || !GetStableFrameTexture(stable_frame, shape_buffer, pixels, width, height, source, sourceX, sourceY)) {
            source = ShapePoolUpload(pixels, width, src_offset_x, src_offset_y, blit_width, blit_height);
            if (source == nullptr) {
                return false;
            }
            sourceX = 0;
            sourceY = 0;
        } else {
            sourceX += src_offset_x;
            sourceY += src_offset_y;
        }

        return DrawFrameTexture(dstVp,
                                source,
                                sourceX,
                                sourceY,
                                blit_width,
                                blit_height,
                                dstBufX,
                                dstBufY,
                                flags,
                                fading_table,
                                fade_count,
                                ghost_lookup,
                                ghost_table);
    }

    static bool DrawRotatedFrame(GraphicViewPortClass& dstVp,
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
                                 const void* stable_frame,
                                 int shape_buffer,
                                 int rotation)
    {
        if (pixels == nullptr || width <= 0 || height <= 0) {
            return true;
        }

        int rotated_width = width * 2;
        int rotated_height = height * 2;
        if (rotated_width > SHAPE_TEXTURE_SIZE || rotated_height > SHAPE_TEXTURE_SIZE) {
            return false;
        }
        if (!EnsureRotateTexture()) {
            return false;
        }

        SDL_Texture* sourceTexture = nullptr;
        int frameX = 0;
        int frameY = 0;
        if (stable_frame == nullptr
            || !GetStableFrameTexture(
                stable_frame, shape_buffer, pixels, width, height, sourceTexture, frameX, frameY)) {
            if (width > SHAPE_TEXTURE_SIZE || height > SHAPE_TEXTURE_SIZE) {
                return false;
            }
            sourceTexture = ShapePoolUpload(pixels, width, 0, 0, width, height);
            if (sourceTexture == nullptr) {
                return false;
            }
            frameX = 0;
            frameY = 0;
        }

        TPoint2D p0;
        TPoint2D p1;
        TPoint2D p2;
        TPoint2D center(width, height);
        GraphicBufferClass::Rotation_Corners(
            width, height, 0x0100, (unsigned char)(256 - (rotation - 64)), center, p0, p1, p2);

        SetTarget(rotateTexture);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
        SDL_SetGPURenderState(renderer, nullptr);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
        SDL_FRect clearRect = {0.0f, 0.0f, (float)rotated_width, (float)rotated_height};
        SDL_RenderFillRect(renderer, &clearRect);

        float stepUx = (float)(p1.x - p0.x) / (float)width;
        float stepUy = (float)(p1.y - p0.y) / (float)width;
        float stepVx = (float)(p2.x - p0.x) / (float)height;
        float stepVy = (float)(p2.y - p0.y) / (float)height;
        float baseX = (float)p0.x + 0.5f;
        float baseY = (float)p0.y + 0.5f;
        auto positionX = [&](float u, float v) { return baseX + (u - 0.5f) * stepUx + (v - 0.5f) * stepVx; };
        auto positionY = [&](float u, float v) { return baseY + (u - 0.5f) * stepUy + (v - 0.5f) * stepVy; };

        SDL_Vertex vertices[4];
        SDL_FColor white = {1.0f, 1.0f, 1.0f, 1.0f};
        for (int i = 0; i < 4; ++i) {
            vertices[i].color = white;
        }
        int const indices[6] = {0, 1, 2, 0, 2, 3};

        vertices[0].position.x = positionX(0.0f, 0.0f);
        vertices[0].position.y = positionY(0.0f, 0.0f);
        vertices[0].tex_coord.x = (float)frameX / (float)SHAPE_TEXTURE_SIZE;
        vertices[0].tex_coord.y = (float)frameY / (float)SHAPE_TEXTURE_SIZE;

        vertices[1].position.x = positionX((float)width, 0.0f);
        vertices[1].position.y = positionY((float)width, 0.0f);
        vertices[1].tex_coord.x = (float)(frameX + width) / (float)SHAPE_TEXTURE_SIZE;
        vertices[1].tex_coord.y = (float)frameY / (float)SHAPE_TEXTURE_SIZE;

        vertices[2].position.x = positionX((float)width, (float)height);
        vertices[2].position.y = positionY((float)width, (float)height);
        vertices[2].tex_coord.x = (float)(frameX + width) / (float)SHAPE_TEXTURE_SIZE;
        vertices[2].tex_coord.y = (float)(frameY + height) / (float)SHAPE_TEXTURE_SIZE;

        vertices[3].position.x = positionX(0.0f, (float)height);
        vertices[3].position.y = positionY(0.0f, (float)height);
        vertices[3].tex_coord.x = (float)frameX / (float)SHAPE_TEXTURE_SIZE;
        vertices[3].tex_coord.y = (float)(frameY + height) / (float)SHAPE_TEXTURE_SIZE;

        SDL_SetTextureBlendMode(sourceTexture, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(sourceTexture, SDL_SCALEMODE_NEAREST);
        SDL_SetGPURenderState(renderer, nullptr);
        if (!SDL_RenderGeometry(renderer, sourceTexture, vertices, 4, indices, 6)) {
            DBG_WARN("SDL_RenderGeometry failed for a rotated shape: %s", SDL_GetError());
            return false;
        }

        if (flags & SHAPE_CENTER) {
            x -= width;
            y -= height;
        }

        int xstart = x;
        int ystart = y;
        int xend = x + rotated_width - 1;
        int yend = y + rotated_height - 1;
        if (xstart >= dstVp.Get_Width() || ystart >= dstVp.Get_Height() || xend <= 0 || yend <= 0) {
            return true;
        }

        int src_offset_x = 0;
        int src_offset_y = 0;
        if (xstart < 0) {
            src_offset_x = -xstart;
            xstart = 0;
        }
        if (ystart < 0) {
            src_offset_y = -ystart;
            ystart = 0;
        }
        if (xend >= dstVp.Get_Width() - 1) {
            xend = dstVp.Get_Width() - 1;
        }
        if (yend >= dstVp.Get_Height() - 1) {
            yend = dstVp.Get_Height() - 1;
        }

        int blit_width = xend - xstart + 1;
        int blit_height = yend - ystart + 1;
        if (blit_width <= 0 || blit_height <= 0) {
            return true;
        }

        int dstBufX = dstVp.Get_XPos() + xstart;
        int dstBufY = dstVp.Get_YPos() + ystart;
        return DrawFrameTexture(dstVp,
                                rotateTexture,
                                src_offset_x,
                                src_offset_y,
                                blit_width,
                                blit_height,
                                dstBufX,
                                dstBufY,
                                flags,
                                fading_table,
                                fade_count,
                                ghost_lookup,
                                ghost_table);
    }

    static bool TextureFillRect(GraphicViewPortClass& vp,
                                int xpos,
                                int ypos,
                                int width,
                                int height,
                                const unsigned char* shape,
                                int source_width,
                                int source_height)
    {
        if (shape == nullptr || source_width <= 0 || source_height <= 0 || width <= 0 || height <= 0) {
            return true;
        }

        int x0 = std::max(xpos, 0);
        int y0 = std::max(ypos, 0);
        int x1 = std::min(xpos + width, vp.Get_Width());
        int y1 = std::min(ypos + height, vp.Get_Height());
        if (x1 <= x0 || y1 <= y0) {
            return true;
        }

        int outW = x1 - x0;
        int outH = y1 - y0;
        std::vector<unsigned char> pattern((size_t)outW * outH);
        for (int yy = 0; yy < outH; ++yy) {
            int y = y0 + yy;
            for (int xx = 0; xx < outW; ++xx) {
                int x = x0 + xx;
                pattern[(size_t)yy * outW + xx] = shape[((y % source_height) * source_width) + (x % source_width)];
            }
        }

        GpuBuffer* dst = EnsureViewport(vp);
        if (dst == nullptr) {
            return false;
        }

        SDL_Texture* source = PoolUpload(&pattern[0], outW, outW, outH);
        if (source == nullptr) {
            return false;
        }

        DrawTexture(dst, source, 0, 0, outW, outH, vp.Get_XPos() + x0, vp.Get_YPos() + y0, outW, outH, false, nullptr);
        return true;
    }

    static bool FromPage(GraphicViewPortClass& vp, int x, int y, int w, int h, const unsigned char* buffer)
    {
        if (buffer == nullptr || w <= 0 || h <= 0) {
            return true;
        }

        int xstart = x;
        int ystart = y;
        int xend = x + w - 1;
        int yend = y + h - 1;
        if (xstart >= vp.Get_Width() || ystart >= vp.Get_Height() || xend < 0 || yend < 0) {
            return true;
        }

        int src_x = 0;
        int src_y = 0;
        if (xstart < 0) {
            src_x = -xstart;
            xstart = 0;
        }
        if (ystart < 0) {
            src_y = -ystart;
            ystart = 0;
        }
        xend = std::min(xend, vp.Get_Width() - 1);
        yend = std::min(yend, vp.Get_Height() - 1);
        int copy_w = xend - xstart + 1;
        int copy_h = yend - ystart + 1;
        if (copy_w <= 0 || copy_h <= 0) {
            return true;
        }

        GpuBuffer* dst = EnsureViewport(vp);
        if (dst == nullptr) {
            return false;
        }

        SDL_Texture* source = PoolUpload(buffer, w, w, h);
        if (source == nullptr) {
            return false;
        }

        DrawTexture(dst,
                    source,
                    src_x,
                    src_y,
                    copy_w,
                    copy_h,
                    vp.Get_XPos() + xstart,
                    vp.Get_YPos() + ystart,
                    copy_w,
                    copy_h,
                    false,
                    nullptr);
        return true;
    }

    static bool FitZoomTexture(SDL_Texture*& texture,
                               int& textureWidth,
                               int& textureHeight,
                               int width,
                               int height,
                               bool exact,
                               bool& created)
    {
        created = false;
        if (width <= 0 || height <= 0 || renderer == nullptr) {
            return false;
        }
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
        if (width > maxTextureSize || height > maxTextureSize || width <= 0 || height <= 0) {
            return false;
        }
        if (texture != nullptr) {
            DestroyTexture(texture);
        }
        texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, width, height);
        if (texture == nullptr) {
            textureWidth = 0;
            textureHeight = 0;
            DBG_WARN("Can't create a zoom layer texture: %s", SDL_GetError());
            return false;
        }
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
        textureWidth = width;
        textureHeight = height;
        created = true;
        return true;
    }

    static void ClearZoomTexture(SDL_Texture* texture)
    {
        SetTarget(texture);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
        SDL_SetGPURenderState(renderer, nullptr);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
        SDL_RenderClear(renderer);
    }

    static bool DrawZoomTexture(SDL_Texture* src,
                                SDL_Texture* target,
                                SDL_FRect const& srcRect,
                                SDL_FRect const& dstRect,
                                SDL_ScaleMode scaleMode,
                                SDL_BlendMode blendMode,
                                SDL_GPURenderState* state)
    {
        if (renderer == nullptr || src == nullptr || target == nullptr || srcRect.w <= 0.0f || srcRect.h <= 0.0f
            || dstRect.w <= 0.0f || dstRect.h <= 0.0f) {
            return false;
        }
        if (srcRect.x < 0.0f || srcRect.y < 0.0f || srcRect.x + srcRect.w > (float)src->w + 0.001f
            || srcRect.y + srcRect.h > (float)src->h + 0.001f) {
            DBG_WARN("Zoom layer source rectangle is outside its texture");
            return false;
        }
        SetTarget(target);
        SDL_SetTextureScaleMode(src, scaleMode);
        SDL_SetTextureBlendMode(src, blendMode);
        if (state != nullptr) {
            SDL_SetGPURenderState(renderer, state);
        } else {
            SDL_SetGPURenderState(renderer, nullptr);
        }
        bool ok = SDL_RenderTexture(renderer, src, &srcRect, &dstRect);
        if (!ok) {
            DBG_WARN("SDL_RenderTexture failed in the zoom layer: %s", SDL_GetError());
        }
        if (state != nullptr) {
            SDL_SetGPURenderState(renderer, nullptr);
        }
        return ok;
    }

    static void ReleaseZoomLayer()
    {
        DestroyTexture(zoomLayer.copyTexture);
        DestroyTexture(zoomLayer.pictureTexture);
        DestroyTexture(zoomLayer.halfTexture);
        DestroyTexture(zoomLayer.diffATexture);
        DestroyTexture(zoomLayer.diffBTexture);
        DestroyTexture(zoomLayer.runMaskTexture);
        DestroyTexture(zoomLayer.runBinaryTexture);
        DestroyTexture(zoomLayer.maskTexture);
        zoomLayer = ZoomState();
    }

    static bool RenderZoomPicture()
    {
        if (zoomLayer.page == nullptr || renderer == nullptr) {
            return false;
        }
        GpuBuffer* page = static_cast<GpuBuffer*>(zoomLayer.page->Get_Gpu_State());
        if (page == nullptr || page->texture == nullptr) {
            return false;
        }
        if (zoomLayer.pictureX < 0 || zoomLayer.pictureY < 0 || zoomLayer.pictureWidth <= 0
            || zoomLayer.pictureHeight <= 0 || zoomLayer.pictureX + zoomLayer.pictureWidth > page->width
            || zoomLayer.pictureY + zoomLayer.pictureHeight > page->height) {
            return false;
        }

        bool created = false;
        if (!FitZoomTexture(zoomLayer.pictureTexture,
                            zoomLayer.pictureTextureWidth,
                            zoomLayer.pictureTextureHeight,
                            zoomLayer.pictureWidth + 2,
                            zoomLayer.pictureHeight + 2,
                            false,
                            created)) {
            return false;
        }
        if (created) {
            ClearZoomTexture(zoomLayer.pictureTexture);
        }

        SDL_Texture* source = page->texture;
        float width = (float)zoomLayer.pictureWidth;
        float height = (float)zoomLayer.pictureHeight;
        float x = (float)zoomLayer.pictureX;
        float y = (float)zoomLayer.pictureY;

        if (!DrawZoomTexture(source,
                             zoomLayer.pictureTexture,
                             {x, y, width, height},
                             {0.0f, 0.0f, width, height},
                             SDL_SCALEMODE_NEAREST,
                             SDL_BLENDMODE_NONE,
                             paletteState)) {
            return false;
        }
        if (!DrawZoomTexture(source,
                             zoomLayer.pictureTexture,
                             {x + width - 1.0f, y, 1.0f, height},
                             {width, 0.0f, 2.0f, height},
                             SDL_SCALEMODE_NEAREST,
                             SDL_BLENDMODE_NONE,
                             paletteState)) {
            return false;
        }
        if (!DrawZoomTexture(source,
                             zoomLayer.pictureTexture,
                             {x, y + height - 1.0f, width, 1.0f},
                             {0.0f, height, width, 2.0f},
                             SDL_SCALEMODE_NEAREST,
                             SDL_BLENDMODE_NONE,
                             paletteState)) {
            return false;
        }
        if (!DrawZoomTexture(source,
                             zoomLayer.pictureTexture,
                             {x + width - 1.0f, y + height - 1.0f, 1.0f, 1.0f},
                             {width, height, 2.0f, 2.0f},
                             SDL_SCALEMODE_NEAREST,
                             SDL_BLENDMODE_NONE,
                             paletteState)) {
            return false;
        }
        return true;
    }

    static bool ReduceZoomPicture(float pictureHeight)
    {
        int width = ((int)zoomLayer.pictureWidth + 1) / 2 + 1;
        int height = ((int)ceilf(pictureHeight) + 1) / 2 + 1;
        width = std::min(width, zoomLayer.pictureTextureWidth / 2);
        height = std::min(height, zoomLayer.pictureTextureHeight / 2);
        if (width <= 0 || height <= 0) {
            return false;
        }
        bool created = false;
        if (!FitZoomTexture(zoomLayer.halfTexture,
                            zoomLayer.halfTextureWidth,
                            zoomLayer.halfTextureHeight,
                            width,
                            height,
                            false,
                            created)) {
            return false;
        }
        if (created) {
            ClearZoomTexture(zoomLayer.halfTexture);
        }
        return DrawZoomTexture(zoomLayer.pictureTexture,
                               zoomLayer.halfTexture,
                               {0.0f, 0.0f, (float)width * 2.0f, (float)height * 2.0f},
                               {0.0f, 0.0f, (float)width, (float)height},
                               SDL_SCALEMODE_LINEAR,
                               SDL_BLENDMODE_NONE,
                               nullptr);
    }

    /*
** Makes a mask of what was drawn over the copy of the map on the visible page, in the colors of that page.
*/
    static bool BuildZoomOverlay(GpuBuffer* page, int compareHeight)
    {
        if (page == nullptr || page->texture == nullptr || zoomLayer.copyTexture == nullptr || renderer == nullptr) {
            return false;
        }

        int width = zoomLayer.areaWidth;
        int height = zoomLayer.areaHeight;
        int runs = width / 4;
        int rem = width - runs * 4;
        int paddedWidth = width + 2 * ZOOM_PAD;
        int paddedHeight = height + 2 * ZOOM_PAD;

        bool created = false;
        if (!FitZoomTexture(zoomLayer.diffATexture,
                            zoomLayer.diffTextureWidth,
                            zoomLayer.diffTextureHeight,
                            paddedWidth,
                            paddedHeight,
                            true,
                            created)
            || !FitZoomTexture(zoomLayer.diffBTexture,
                               zoomLayer.diffTextureWidth,
                               zoomLayer.diffTextureHeight,
                               paddedWidth,
                               paddedHeight,
                               true,
                               created)
            || !FitZoomTexture(zoomLayer.runMaskTexture,
                               zoomLayer.runTextureWidth,
                               zoomLayer.runTextureHeight,
                               runs,
                               height,
                               true,
                               created)
            || !FitZoomTexture(zoomLayer.runBinaryTexture,
                               zoomLayer.runTextureWidth,
                               zoomLayer.runTextureHeight,
                               runs,
                               height,
                               true,
                               created)
            || !FitZoomTexture(zoomLayer.maskTexture,
                               zoomLayer.maskTextureWidth,
                               zoomLayer.maskTextureHeight,
                               width,
                               height,
                               true,
                               created)) {
            return false;
        }

        SDL_FRect pageRect = {
            (float)zoomLayer.areaX, (float)(zoomLayer.areaY + zoomLayer.shift), (float)width, (float)compareHeight};
        SDL_FRect paddedRect = {(float)ZOOM_PAD, (float)ZOOM_PAD, (float)width, (float)compareHeight};
        SDL_FRect copyRect = {0.0f, 0.0f, (float)width, (float)compareHeight};

        // |page - copy| in two clamped subtractions, combined additively.
        if (!DrawZoomTexture(page->texture,
                             zoomLayer.diffATexture,
                             pageRect,
                             paddedRect,
                             SDL_SCALEMODE_NEAREST,
                             SDL_BLENDMODE_NONE,
                             nullptr)
            || !DrawZoomTexture(zoomLayer.copyTexture,
                                zoomLayer.diffATexture,
                                copyRect,
                                paddedRect,
                                SDL_SCALEMODE_NEAREST,
                                zoomBlendSubtract,
                                nullptr)
            || !DrawZoomTexture(zoomLayer.copyTexture,
                                zoomLayer.diffBTexture,
                                copyRect,
                                paddedRect,
                                SDL_SCALEMODE_NEAREST,
                                SDL_BLENDMODE_NONE,
                                nullptr)
            || !DrawZoomTexture(page->texture,
                                zoomLayer.diffBTexture,
                                pageRect,
                                paddedRect,
                                SDL_SCALEMODE_NEAREST,
                                zoomBlendSubtract,
                                nullptr)
            || !DrawZoomTexture(zoomLayer.diffBTexture,
                                zoomLayer.diffATexture,
                                paddedRect,
                                paddedRect,
                                SDL_SCALEMODE_NEAREST,
                                zoomBlendAdd,
                                nullptr)) {
            return false;
        }

        ClearZoomTexture(zoomLayer.runMaskTexture);
        for (int k = 0; k < 4; ++k) {
            SDL_FRect src = {
                (float)ZOOM_PAD + (float)k - 1.5f, (float)ZOOM_PAD, (float)(4 * runs), (float)compareHeight};
            SDL_FRect dst = {0.0f, 0.0f, (float)runs, (float)compareHeight};
            if (!DrawZoomTexture(zoomLayer.diffATexture,
                                 zoomLayer.runMaskTexture,
                                 src,
                                 dst,
                                 SDL_SCALEMODE_NEAREST,
                                 zoomBlendAdd,
                                 nullptr)) {
                return false;
            }
        }
        for (int k = 0; k < rem; ++k) {
            SDL_FRect src = {(float)(ZOOM_PAD + 4 * runs + k), (float)ZOOM_PAD, 1.0f, (float)compareHeight};
            SDL_FRect dst = {(float)(runs - 1), 0.0f, 1.0f, (float)compareHeight};
            if (!DrawZoomTexture(zoomLayer.diffATexture,
                                 zoomLayer.runMaskTexture,
                                 src,
                                 dst,
                                 SDL_SCALEMODE_NEAREST,
                                 zoomBlendAdd,
                                 nullptr)) {
                return false;
            }
        }

        SDL_GPURenderState* remapState = GetCopyState(COPY_USE_REMAP, zoomMaskRemap);
        if (remapState == nullptr) {
            return false;
        }
        SDL_FRect runRect = {0.0f, 0.0f, (float)runs, (float)compareHeight};
        if (!DrawZoomTexture(zoomLayer.runMaskTexture,
                             zoomLayer.runBinaryTexture,
                             runRect,
                             runRect,
                             SDL_SCALEMODE_NEAREST,
                             SDL_BLENDMODE_NONE,
                             remapState)) {
            return false;
        }

        ClearZoomTexture(zoomLayer.maskTexture);
        SDL_FRect expandedRect = {0.0f, 0.0f, (float)(4 * runs), (float)compareHeight};
        if (!DrawZoomTexture(zoomLayer.runBinaryTexture,
                             zoomLayer.maskTexture,
                             runRect,
                             expandedRect,
                             SDL_SCALEMODE_NEAREST,
                             SDL_BLENDMODE_NONE,
                             nullptr)) {
            return false;
        }
        if (rem > 0) {
            SDL_FRect lastRun = {(float)(runs - 1), 0.0f, 1.0f, (float)compareHeight};
            SDL_FRect rest = {(float)(4 * runs), 0.0f, (float)rem, (float)compareHeight};
            if (!DrawZoomTexture(zoomLayer.runBinaryTexture,
                                 zoomLayer.maskTexture,
                                 lastRun,
                                 rest,
                                 SDL_SCALEMODE_NEAREST,
                                 SDL_BLENDMODE_NONE,
                                 nullptr)) {
                return false;
            }
        }

        // Replace the mask's RGB with the palette colours of the frame while keeping
        // its alpha channel as the overlay mask.
        SDL_FRect overlayRect = {0.0f, 0.0f, (float)width, (float)compareHeight};
        return DrawZoomTexture(page->texture,
                               zoomLayer.maskTexture,
                               pageRect,
                               overlayRect,
                               SDL_SCALEMODE_NEAREST,
                               zoomBlendKeepDestAlpha,
                               paletteState);
    }

} // namespace

bool GpuSDL3_ZoomSupported()
{
    return renderer != nullptr && zoomSupported;
}

bool GpuSDL3_ZoomCopyMap(GraphicBufferClass* sourcePage,
                         GraphicViewPortClass& destPage,
                         int sourceX,
                         int sourceY,
                         int sourceWidth,
                         int sourceHeight,
                         int destX,
                         int destY,
                         int destWidth,
                         int destHeight)
{
    if (!GpuSDL3_ZoomSupported() || sourcePage == nullptr || sourceWidth <= 0 || sourceHeight <= 0 || destWidth <= 0
        || destHeight <= 0) {
        return false;
    }
    GpuBuffer* src = static_cast<GpuBuffer*>(sourcePage->Get_Gpu_State());
    GraphicBufferClass* destClass = destPage.Get_Graphic_Buffer();
    GpuBuffer* dst = destClass != nullptr ? static_cast<GpuBuffer*>(destClass->Get_Gpu_State()) : nullptr;
    if (src == nullptr || src->texture == nullptr || dst == nullptr || dst->texture == nullptr) {
        return false;
    }
    int destBufX = destPage.Get_XPos() + destX;
    int destBufY = destPage.Get_YPos() + destY;
    if (sourceX < 0 || sourceY < 0 || sourceX + sourceWidth > src->width || sourceY + sourceHeight > src->height
        || destBufX < 0 || destBufY < 0 || destBufX + destWidth > dst->width || destBufY + destHeight > dst->height) {
        return false;
    }

    float sourceRectHeight = (float)destHeight * (float)sourceWidth / (float)destWidth;
    if (sourceRectHeight > (float)sourceHeight) {
        sourceRectHeight = (float)sourceHeight;
    }
    if (sourceRectHeight <= 0.0f) {
        return false;
    }
    SDL_FRect sourceRect = {(float)sourceX, (float)sourceY, (float)sourceWidth, sourceRectHeight};

    bool created = false;
    if (!FitZoomTexture(
            zoomLayer.copyTexture, zoomLayer.copyWidth, zoomLayer.copyHeight, destWidth, destHeight, true, created)) {
        return false;
    }

    if (!DrawZoomTexture(src->texture,
                         zoomLayer.copyTexture,
                         sourceRect,
                         {0.0f, 0.0f, (float)destWidth, (float)destHeight},
                         SDL_SCALEMODE_NEAREST,
                         SDL_BLENDMODE_NONE,
                         nullptr)) {
        return false;
    }
    if (!DrawZoomTexture(zoomLayer.copyTexture,
                         dst->texture,
                         {0.0f, 0.0f, (float)destWidth, (float)destHeight},
                         {(float)destBufX, (float)destBufY, (float)destWidth, (float)destHeight},
                         SDL_SCALEMODE_NEAREST,
                         SDL_BLENDMODE_NONE,
                         nullptr)) {
        return false;
    }
    MarkDirty(dst);
    return true;
}

bool GpuSDL3_ZoomShowLayer(GraphicBufferClass* page,
                           int pictureX,
                           int pictureY,
                           int pictureWidth,
                           int pictureHeight,
                           int areaX,
                           int areaY,
                           int areaWidth,
                           int areaHeight)
{
    if (!GpuSDL3_ZoomSupported() || page == nullptr || pictureX < 0 || pictureY < 0 || pictureWidth <= 0
        || pictureHeight <= 0 || areaWidth <= 0 || areaHeight <= 0) {
        return false;
    }
    if (zoomLayer.copyTexture == nullptr || zoomLayer.copyWidth != areaWidth || zoomLayer.copyHeight != areaHeight) {
        return false;
    }
    zoomLayer.shown = true;
    zoomLayer.page = page;
    zoomLayer.pictureX = pictureX;
    zoomLayer.pictureY = pictureY;
    zoomLayer.pictureWidth = pictureWidth;
    zoomLayer.pictureHeight = pictureHeight;
    zoomLayer.areaX = areaX;
    zoomLayer.areaY = areaY;
    zoomLayer.areaWidth = areaWidth;
    zoomLayer.areaHeight = areaHeight;
    zoomLayer.shift = 0;
    return true;
}

void GpuSDL3_ZoomHideLayer()
{
    zoomLayer.shown = false;
}

void GpuSDL3_ZoomShiftLayer(int y)
{
    zoomLayer.shift = y;
}

bool GpuSDL3_ZoomIsShown()
{
    return zoomLayer.shown && zoomSupported && renderer != nullptr;
}

bool GpuSDL3_RenderZoomLayer(const void* shadowData,
                             const SDL_FRect& destRect,
                             int frameWidth,
                             int frameHeight,
                             SDL_ScaleMode overlayScaleMode)
{
    if (!GpuSDL3_ZoomIsShown() || frameWidth <= 0 || frameHeight <= 0 || destRect.w <= 0.0f || destRect.h <= 0.0f) {
        return true;
    }
    if (zoomLayer.areaX < 0 || zoomLayer.areaY + zoomLayer.shift < 0
        || zoomLayer.areaX + zoomLayer.areaWidth > frameWidth) {
        return true;
    }
    int compareHeight = std::min(zoomLayer.areaHeight, frameHeight - zoomLayer.areaY - zoomLayer.shift);
    int runs = zoomLayer.areaWidth / 4;
    if (compareHeight <= 0 || runs == 0) {
        return true;
    }
    if (zoomLayer.page == nullptr || zoomLayer.copyTexture == nullptr) {
        return false;
    }
    GpuBuffer* page = static_cast<GpuBuffer*>(zoomLayer.page->Get_Gpu_State());
    if (page == nullptr || page->texture == nullptr || zoomLayer.pictureX < 0 || zoomLayer.pictureY < 0
        || zoomLayer.pictureX + zoomLayer.pictureWidth > page->width
        || zoomLayer.pictureY + zoomLayer.pictureHeight > page->height) {
        return false;
    }

    auto visible = shadowBuffers.find(shadowData);
    if (visible == shadowBuffers.end()) {
        return false;
    }

    SDL_Texture* previousTarget = SDL_GetRenderTarget(renderer);
    if (!RenderZoomPicture()) {
        SetTarget(previousTarget);
        return false;
    }

    float frameScaleX = destRect.w / (float)frameWidth;
    float frameScaleY = destRect.h / (float)frameHeight;
    SDL_FRect dest = {destRect.x + zoomLayer.areaX * frameScaleX,
                      destRect.y + (zoomLayer.areaY + zoomLayer.shift) * frameScaleY,
                      zoomLayer.areaWidth * frameScaleX,
                      zoomLayer.areaHeight * frameScaleY};
    float sourceWidth = (float)zoomLayer.pictureWidth;
    float sourceHeight = (float)zoomLayer.pictureWidth * (float)zoomLayer.areaHeight / (float)zoomLayer.areaWidth;
    float scale = dest.w / sourceWidth;
    SDL_Texture* pictureTexture = zoomLayer.pictureTexture;
    if (scale < 0.5f && ReduceZoomPicture(sourceHeight)) {
        pictureTexture = zoomLayer.halfTexture;
        sourceWidth /= 2.0f;
        sourceHeight /= 2.0f;
    }

    if (!BuildZoomOverlay(visible->second, compareHeight)) {
        SetTarget(previousTarget);
        return false;
    }

    SetTarget(previousTarget);
    SDL_Rect clip = {(int)destRect.x, (int)destRect.y, (int)ceilf(destRect.w), (int)ceilf(destRect.h)};
    SDL_SetRenderClipRect(renderer, &clip);

    SDL_SetGPURenderState(renderer, nullptr);
    SDL_SetTextureScaleMode(pictureTexture, scale > 1.0f ? SDL_SCALEMODE_PIXELART : SDL_SCALEMODE_LINEAR);
    SDL_SetTextureBlendMode(pictureTexture, SDL_BLENDMODE_NONE);
    SDL_FRect pictureSource = {0.0f, 0.0f, sourceWidth, sourceHeight};
    bool ok = SDL_RenderTexture(renderer, pictureTexture, &pictureSource, &dest);
    if (!ok) {
        DBG_WARN("SDL_RenderTexture failed for the zoom picture: %s", SDL_GetError());
    }

    SDL_SetTextureScaleMode(zoomLayer.maskTexture, overlayScaleMode);
    SDL_SetTextureBlendMode(zoomLayer.maskTexture, SDL_BLENDMODE_BLEND);
    SDL_FRect overlaySource = {0.0f, 0.0f, (float)zoomLayer.areaWidth, (float)zoomLayer.areaHeight};
    if (ok) {
        ok = SDL_RenderTexture(renderer, zoomLayer.maskTexture, &overlaySource, &dest);
        if (!ok) {
            DBG_WARN("SDL_RenderTexture failed for the zoom overlay: %s", SDL_GetError());
        }
    }
    SDL_SetRenderClipRect(renderer, nullptr);
    return ok;
}

SDL_Texture* GpuSDL3_ZoomCopyTexture(int* width, int* height)
{
    if (zoomLayer.copyTexture == nullptr) {
        return nullptr;
    }
    if (width != nullptr) {
        *width = zoomLayer.copyWidth;
    }
    if (height != nullptr) {
        *height = zoomLayer.copyHeight;
    }
    return zoomLayer.copyTexture;
}

SDL_Texture* GpuSDL3_ZoomMaskTexture(int* width, int* height)
{
    if (zoomLayer.maskTexture == nullptr) {
        return nullptr;
    }
    if (width != nullptr) {
        *width = zoomLayer.maskTextureWidth;
    }
    if (height != nullptr) {
        *height = zoomLayer.maskTextureHeight;
    }
    return zoomLayer.maskTexture;
}

bool GpuSDL3_Init(SDL_Renderer* sdlRenderer, int screenWidth, int screenHeight)
{
    screenWidth;
    screenHeight;

    if (sdlRenderer == nullptr || SDL_GetGPURendererDevice(sdlRenderer) == nullptr) {
        return false;
    }

    renderer = sdlRenderer;
    if (!InitShaders()) {
        renderer = nullptr;
        return false;
    }

    memset(&backend, 0, sizeof(backend));
    backend.ReleaseBuffer = ReleaseBuffer;
    backend.SyncToCPU = SyncToCPU;
    backend.SyncFromCPU = SyncFromCPU;
    backend.SyncToCPURect = SyncToCPURect;
    backend.SyncFromCPURect = SyncFromCPURect;
    backend.SaveArea = SaveArea;
    backend.RestoreArea = RestoreArea;
    backend.FreeArea = FreeArea;
    backend.ResetShapes = ResetShapes;
    backend.ResetTileMemory = ResetTileMemory;
    backend.GetShapeUploads = GetShapeUploads;
    backend.GetTileUploads = GetTileUploads;
    backend.GetReadbacks = GetReadbacks;
    backend.GetPageUploads = GetPageUploads;
    backend.GetSavedAreaTextures = GetSavedAreaTextures;
    backend.SetPalette = SetPalette;
    backend.Clear = Clear;
    backend.FillRect = FillRect;
    backend.PutPixel = PutPixel;
    backend.GetPixel = GetPixel;
    backend.DrawLine = DrawLine;
    backend.DrawColorRects = DrawColorRects;
    backend.Blit = Blit;
    backend.Scale = Scale;
    backend.Remap = Remap;
    backend.CoordinateRemap = CoordinateRemap;
    backend.DrawIndexed = DrawIndexed;
    backend.DrawFrame = DrawFrame;
    backend.TextureFillRect = TextureFillRect;
    backend.FromPage = FromPage;

    boundTarget = nullptr;
    GpuRender_SetBackend(&backend);
    return true;
}

const GpuRenderBackend* GpuSDL3_Backend()
{
    return renderer != nullptr ? &backend : nullptr;
}

void GpuSDL3_Shutdown()
{
    if (renderer == nullptr) {
        return;
    }

    if (GpuRender_Active()) {
        GpuRender_SetBackend(nullptr);
    }

    if (renderer != nullptr) {
        SDL_SetRenderTarget(renderer, nullptr);
        SDL_FlushRenderer(renderer);
    }
    ReleaseZoomLayer();
    boundTarget = nullptr;

    for (auto& item : buffers) {
        GpuBuffer* buffer = item.second;
        item.first->Set_Gpu_State(nullptr);
        if (buffer->texture != nullptr) {
            SDL_DestroyTexture(buffer->texture);
        }
        delete buffer;
    }
    buffers.clear();
    shadowBuffers.clear();

    for (auto& item : iconCache) {
        if (item.second.texture != nullptr) {
            SDL_DestroyTexture(item.second.texture);
        }
    }
    iconCache.clear();

    for (auto& item : savedAreas) {
        if (item.second.texture != nullptr) {
            SDL_DestroyTexture(item.second.texture);
        }
    }
    savedAreas.clear();
    for (int i = 0; i < savedAreaPoolUsed; ++i) {
        if (savedAreaPool[i].texture != nullptr) {
            SDL_DestroyTexture(savedAreaPool[i].texture);
            savedAreaPool[i].texture = nullptr;
        }
        savedAreaPool[i].width = 0;
        savedAreaPool[i].height = 0;
    }
    savedAreaPoolUsed = 0;
    savedAreaTextureCount = 0;

    for (int i = 0; i < POOL_SIZE; ++i) {
        if (pool[i].texture != nullptr) {
            SDL_DestroyTexture(pool[i].texture);
            pool[i].texture = nullptr;
        }
        pool[i].width = 0;
        pool[i].height = 0;
    }
    for (int i = 0; i < SHAPE_POOL_SIZE; ++i) {
        if (shapePool[i].texture != nullptr) {
            SDL_DestroyTexture(shapePool[i].texture);
            shapePool[i].texture = nullptr;
        }
        shapePool[i].width = 0;
        shapePool[i].height = 0;
    }
    for (int i = 0; i < ATLAS_PAGE_LIMIT; ++i) {
        if (atlasPages[i].texture != nullptr) {
            SDL_DestroyTexture(atlasPages[i].texture);
        }
        atlasPages[i].texture = nullptr;
        atlasPages[i].nextX = 0;
        atlasPages[i].shelfY = 0;
        atlasPages[i].shelfHeight = 0;
        atlasPages[i].lastUse = 0;
    }
    atlasPagesUsed = 0;
    shapeAtlas[0].clear();
    shapeAtlas[1].clear();
    if (rotateTexture != nullptr) {
        SDL_DestroyTexture(rotateTexture);
        rotateTexture = nullptr;
    }

    if (uploadStagingTexture != nullptr) {
        SDL_DestroyTexture(uploadStagingTexture);
        uploadStagingTexture = nullptr;
        uploadStagingWidth = 0;
        uploadStagingHeight = 0;
    }
    if (scratchTexture != nullptr) {
        SDL_DestroyTexture(scratchTexture);
        scratchTexture = nullptr;
    }
    if (blitScratchTexture != nullptr) {
        SDL_DestroyTexture(blitScratchTexture);
        blitScratchTexture = nullptr;
        blitScratchWidth = 0;
        blitScratchHeight = 0;
    }
    if (finalColorTexture != nullptr) {
        SDL_DestroyTexture(finalColorTexture);
        finalColorTexture = nullptr;
    }
    if (identityPalette != nullptr) {
        SDL_DestroyPalette(identityPalette);
        identityPalette = nullptr;
    }

    ReleaseStates();

    scratchRawTexture = nullptr;
    device = nullptr;
    renderer = nullptr;
    boundTarget = nullptr;
    finalColorWidth = 0;
    finalColorHeight = 0;
}

void GpuSDL3_UpdatePalette(const unsigned char* palette)
{
    if (renderer != nullptr) {
        SetPalette(palette);
    }
}

void GpuSDL3_SyncSurfaceToCPU(const void* shadowData)
{
    if (renderer == nullptr || shadowData == nullptr) {
        return;
    }
    auto it = shadowBuffers.find(shadowData);
    if (it != shadowBuffers.end() && it->second != nullptr && it->second->owner != nullptr) {
        SyncToCPU(it->second->owner);
    }
}

bool GpuSDL3_RenderFrame(const void* shadowData,
                         int width,
                         int height,
                         const SDL_FRect& destRect,
                         SDL_ScaleMode scaleMode)
{
    if (renderer == nullptr || width <= 0 || height <= 0) {
        return false;
    }

    auto it = shadowBuffers.find(shadowData);
    if (it == shadowBuffers.end() || it->second == nullptr || it->second->texture == nullptr) {
        return false;
    }
    GpuBuffer* visible = it->second;

    if (finalColorTexture == nullptr || finalColorWidth != width || finalColorHeight != height) {
        if (finalColorTexture != nullptr) {
            SDL_DestroyTexture(finalColorTexture);
        }
        finalColorTexture =
            SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, width, height);
        if (finalColorTexture == nullptr) {
            return false;
        }
        SDL_SetTextureBlendMode(finalColorTexture, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(finalColorTexture, SDL_SCALEMODE_NEAREST);
        finalColorWidth = width;
        finalColorHeight = height;
    }

    // Resolve the paletted 32-bit index frame to real 32-bit colour.
    SetTarget(finalColorTexture);
    SDL_SetGPURenderState(renderer, nullptr);
    SDL_SetTextureBlendMode(visible->texture, SDL_BLENDMODE_NONE);
    SDL_SetTextureScaleMode(visible->texture, SDL_SCALEMODE_NEAREST);
    SDL_SetGPURenderState(renderer, paletteState);
    SDL_FRect srcRect = {0.0f, 0.0f, (float)width, (float)height};
    SDL_FRect frameRect = {0.0f, 0.0f, (float)width, (float)height};
    SDL_RenderTexture(renderer, visible->texture, &srcRect, &frameRect);
    SDL_SetGPURenderState(renderer, nullptr);

    // Present the 32-bit colour frame scaled to the window. The software cursor
    // and the zoom layer are drawn on top by the video backend before presenting.
    SetTarget(nullptr);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    SDL_SetTextureBlendMode(finalColorTexture, SDL_BLENDMODE_NONE);
    SDL_SetTextureScaleMode(finalColorTexture, scaleMode);
    SDL_RenderTexture(renderer, finalColorTexture, &srcRect, &destRect);
    return true;
}