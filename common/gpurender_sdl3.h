#ifndef GPURENDER_SDL3_H
#define GPURENDER_SDL3_H

#include <SDL3/SDL.h>

struct GpuRenderBackend;
class GraphicBufferClass;
class GraphicViewPortClass;

bool GpuSDL3_Init(SDL_Renderer* renderer, int screenWidth, int screenHeight);
const GpuRenderBackend* GpuSDL3_Backend();
void GpuSDL3_Shutdown();
void GpuSDL3_SyncSurfaceToCPU(const void* shadowData);
bool GpuSDL3_RenderFrame(const void* shadowData,
                         int width,
                         int height,
                         const SDL_FRect& destRect,
                         SDL_ScaleMode scaleMode);
void GpuSDL3_UpdatePalette(const unsigned char* palette);

bool GpuSDL3_ZoomSupported();
bool GpuSDL3_ZoomCopyMap(GraphicBufferClass* sourcePage,
                         GraphicViewPortClass& destPage,
                         int sourceX,
                         int sourceY,
                         int sourceWidth,
                         int sourceHeight,
                         int destX,
                         int destY,
                         int destWidth,
                         int destHeight);
bool GpuSDL3_ZoomShowLayer(GraphicBufferClass* page,
                           int pictureX,
                           int pictureY,
                           int pictureWidth,
                           int pictureHeight,
                           int areaX,
                           int areaY,
                           int areaWidth,
                           int areaHeight);
void GpuSDL3_ZoomHideLayer();
void GpuSDL3_ZoomShiftLayer(int y);
bool GpuSDL3_ZoomIsShown();
bool GpuSDL3_RenderZoomLayer(const void* shadowData,
                             const SDL_FRect& destRect,
                             int frameWidth,
                             int frameHeight,
                             SDL_ScaleMode overlayScaleMode);
SDL_Texture* GpuSDL3_ZoomCopyTexture(int* width, int* height);
SDL_Texture* GpuSDL3_ZoomMaskTexture(int* width, int* height);

#endif