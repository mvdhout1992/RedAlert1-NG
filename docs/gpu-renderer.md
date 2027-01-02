# SDL3 GPU renderer

The `gpu-renderer` branch renders the game on the graphics card through the SDL3
`gpu` renderer. When SDL3 can create that renderer, the CPU blitters are replaced
by GPU draw calls and the game surfaces become 32-bit RGBA render targets.

## Pipeline

- Every `GraphicBufferClass` game page is backed by an `SDL_Texture` with
  `SDL_TEXTUREACCESS_TARGET` and the `RGBA32` pixel format. The palette index is
  stored in the RGB channels and the alpha channel is the opacity marker used for
  colour-key transparency (index 0 has alpha 0).
- `common/gpurender.h` is the small interface between the game/common code and a
  rendering backend. `common/gpurender.cpp` forwards calls to the registered
  backend, so builds and configurations without the backend keep using the
  original software blitters.
- `common/gpurender_sdl3.cpp` implements the backend:
  - `Blit`, `Scale`, `FillRect`, `Clear`, `Draw_Line`, `Draw_Stamp`, `Remap`,
    texture fills, shape frames and font printing issue SDL3 GPU draw calls.
  - The GPU shaders in `common/shaders/` handle palette presentation, remapping
    and the ghost/fading effects of shape drawing. `common/gpurender_shaders.h`
    contains the compiled SPIR-V and DXIL bytecode used by `SDL_CreateGPUShader`.
  - The final visible page is resolved from palette indices to real 32-bit RGBA
    colour by the palette shader and then scaled to the window.
  - Operations that read and write the same page (`Blit` and `Scale` with a
    source and destination in one buffer, and `Remap`) copy the source to a
    growable scratch texture first, up to the renderer's maximum texture size.
    The ghost shape shader still reads the fixed 2048x2048 scratch texture it
    was built for; shape textures are copied to that one.
  - Source rectangles are limited to the source buffer before drawing;
    `SDL_RenderTexture` would otherwise clip the source to its texture while
    keeping the destination rectangle and stretch the picture. `Blit` shortens
    its copy to the valid source rectangle and leaves the rest of the
    destination unchanged; `Scale` keeps its scale factor when the source
    buffer ends before the requested source rectangle; the scratch copies and
    `DrawIndexed`/`FromPage` only pass valid source rectangles.
  - Decoded frames from `BigShapeBufferStart` and `TheaterShapeBufferStart` are
    cached in 1024x1024 `INDEX8` atlas pages with 2 pixels of padding. The
    shape buffer passes an explicit stable identity for such frames; frames
    from any other source keep using the 32-entry upload pool. A cached frame
    is uploaded once and clipped by its source rectangle on every draw. The
    atlas holds at most 16 pages and evicts the least recently used page; the
    renderer is flushed before a page is reused or destroyed. The
    `Reset_BigShapeBuffer` and `Reset_Theater_Shapes` hooks drop the entries of
    that buffer (`GpuRender_ResetShapes`), and renderer shutdown drops all of
    them. For ghost shapes the destination copy is placed in the scratch
    texture at the same coordinates as the frame's source rectangle in the
    atlas page, so the shape shader's `v_uv * 0.5` rule keeps working.
  - Rotated shapes are rotated on the GPU into a reusable 1024x1024 target
    texture using a textured quad with nearest sampling. The quad direction
    and centre come from the same corners that `Scale_Rotate` computes
    (`GraphicBufferClass::Rotation_Corners`). The used area is cleared first,
    and the intermediate result is then drawn through the normal shape path so
    transparency, ghost and fading keep working. Rotated, unscaled sprites keep
    using the decoded shape cache while the GPU backend is active; the software
    path and renderer-less builds still use `Scale_Rotate`. Rotated shapes with
    a predator effect, or larger than the 1024 target, fall back to the software
    rotation path.
- Game code that still reads or writes raw pixels uses `Lock_CPU()`/`Unlock_CPU()`
  or `GpuRender_SyncToCPU`/`GpuRender_SyncFromCPU` to keep the CPU shadow copy and
  the GPU target in sync. The rectangle versions (`GpuRender_SyncToCPU` and
  `GpuRender_SyncFromCPU` with a rectangle) copy only that part of a page.
  - A partial readback leaves `shadowSynced` false because the rest of the shadow
    may still be stale; only a successful full readback marks the page synced.
  - A partial upload writes only the rectangle into the GPU texture and does not
    mark a stale shadow as synced. A failed readback or upload leaves the state
    unchanged and logs a warning.
- A saved area keeps a rectangle of a viewport in a GPU target texture of its
  own; `GpuRender_SaveArea` draws the page rectangle into it,
  `GpuRender_RestoreArea` draws it back and marks the page dirty, and
  `GpuRender_FreeArea` returns it to a pool. Copies use blend mode NONE, nearest
  sampling and no render state, so palette indices are copied in RGB and index 0
  keeps alpha 0 exactly. The pool holds up to eight textures, reused for any
  saved area that fits, and the renderer is flushed before an evicted texture is
  destroyed. Renderer shutdown destroys every saved texture. Area handles are
  numbered without reuse, so a handle that outlives a shutdown or a new init
  fails to restore cleanly and can be freed harmlessly.
- `SavedArea` in `common/gpurender.h` owns one saved rectangle for game code: it
  saves from a viewport and rectangle, restores to a viewport, forgets the area
  and reports whether something is saved. It clips at the viewport edges on both
  save and restore, is movable but not copyable, and falls back to `To_Buffer`
  and `Buffer_To_Page` when the GPU save is unavailable. `replaybar.cpp` saves
  each covered panel once and restores it to both `HidPage` and `SeenBuff` in
  reverse order, `msgbox.cpp` saves the background behind a preserved message
  box, and `statbtn.cpp` saves a `StaticButtonClass` background. Copies of a
  `StaticButtonClass` share the saved background through a `std::shared_ptr`, as
  the old `Buffer` copy shared its pointer, and `Set_Text` with resize drops it
  so the next draw saves a new background.
- When a `GpuRender_*` draw returns false, the caller runs the original software
  blitter as a fallback. `GpuFallback` brings the source and destination
  rectangles to the CPU before the software code runs and uploads the
  destination rectangle afterwards, on every return path.

## Predator shapes

`SHAPE_PREDATOR` without ghost, fading or partial effects is drawn on the GPU
without a new shader. The backend snapshots the destination area around the
shape (whole buffer rows when linear offsets wrap at a row end) into the
growable scratch texture, then emits one 1x1 textured quad per source pixel in a
single batched `SDL_RenderGeometry` call. The quad samples the destination pixel
at the linear `PredTable` offset, and the `PredatorLimit` rule is checked in
buffer coordinates. The scratch texture is sampled with the ordinary RGBA
texture pipeline, so the palette-index encoding is preserved.

Predator combined with ghost, fading or partial (`SHAPE_PARTIAL`), shapes wider
or taller than the 1024 shape texture, and any failed GPU draw stay on the CPU
path, bracketed by `GpuFallback`.

## Caches

- The icon texture cache, copy render states and shape render states are bounded
  with least-recently-used eviction. The renderer is flushed before an evicted
  texture or render state is destroyed, because SDL may still have queued draws
  that reference it.
- Tile textures are looked up by their pixel address, width and height only, so
  no tile pixels are read on a cache hit. Whoever reloads or frees the memory
  that holds tile pixels or a tile set header must report the memory range to
  `GpuRender_ResetTileMemory`. The backend drops every cached tile that overlaps
  the range, flushing the renderer first when it drops any, and `stamp.cpp`
  forgets `LastIconset` when its header lies in the range so the next draw reads
  the header again. `MixFileClass` reports its data range whenever `Cache` fills
  it, including into a caller's buffer such as the theater buffer, and when the
  destructor or `Free` releases it. It does so through `Mix_Data_Callback`, which
  `stamp.cpp` sets, so that tools can use mixfiles without the drawing code. The
  theater reload in
  `DisplayClass::Init_Theater` is covered by that reload of the shared theater
  buffer.

## Chronal vortex

`GpuRender_CoordinateRemap` draws the chronal vortex without reading back its
render buffer or uploading page pixels:

1. The input page is copied to the copy scratch texture first, because the page
   texture is also the destination.
2. The LUT entries are grouped by shade (`remap_color`). For each shade, one
   `SDL_RenderGeometry` call emits a 1x1 pixel quad per output pixel, with all
   four texture coordinates at the centre of its source texel, through the copy
   shader with `COPY_USE_REMAP` and that shade's remap table, nearest sampling
   and blend mode NONE. The vertex colour is 1,1,1,1, and index 0 is written
   like any other result.
3. The vertex and index buffers are kept between calls so frames do not allocate.
   Entries whose source or destination falls outside the buffer are skipped
   instead of reading out of bounds. The page is marked dirty so the CPU shadow
   only claims to match when a full readback has refreshed it, and the render
   state is cleared afterwards.

The software `Coordinate_Remap` remains as the fallback when the GPU call returns
false because of a real failure such as a missing texture or render state.

## Zoomed map

`Copy_Zoomed_Map` draws a nearest-neighbor copy of the map to the page and to a
copy texture. `GpuSDL3_RenderZoomLayer` then builds each frame without a
readback or page upload:

1. The map goes through the palette shader at its own size and is scaled after
   that, so palette indices are never filtered.
2. The visible page is compared with the copy texture. Two subtractive blends
   give the absolute difference, and a remap turns every nonzero result into 255.
   Pixels are compared in runs of four, as in `VideoLayerSDL3`.
3. The page is drawn over the scaled map with that mask as alpha.

A pixel run of the interface that equals the map copy shows the scaled map.
`VideoLayerSDL3` hides the layer when hardly anything of the copy is left, but
the GPU path can't count pixels without a readback. Code that fills the screen
with another picture must therefore call `Map.Hide_Zoom_Layer` first.

## What still runs on the CPU

- The palette interpolation scaler in `Interpolate_2X_Scale` (`common/interpal.cpp`)
  scales pixel indices on the CPU. It no longer uploads its unmodified source.
  It reads back only the destination rectangle when the chosen mode leaves some
  destination pixels untouched, skips that readback when it can verify that the
  mode writes every pixel of the rectangle, and uploads only the destination
  rectangle. `VQ_Call_Back` uploads `SysMemPage` before scaling as before,
  because the movie decoder writes into the CPU shadow. Direct-to-page WSA
  animations in `Animate_Frame` (`common/wsa.cpp`) keep the shadow and texture
  equal themselves: they read back the animation rectangle before applying
  deltas and upload it afterwards. Red Alert's score and campaign map animations
  cover their whole page, so the page stays synced after the first frame and
  later frames need no readback. Indirect animations go through
  `Buffer_To_Page` and need no extra synchronization.
- The zoomed map is scaled by `ZoomScalerClass` or `VideoLayerSDL3` only when
  another renderer is in use or the `gpu` renderer lacks the custom blend modes.
- `Buffer_Get_Pixel` and `Lock_CPU`/`Unlock_CPU` still synchronize whole pages.
  `Buffer_To_Buffer` and `CC_Draw_DIB` use rectangle synchronization.
  `redalert/tooltip.cpp` is inside `#if (0)` and is not compiled.
  `Write_PCX_File` synchronizes its page before reading the buffer,
  and `video_sdl3.cpp` clears the window to black if the frame could not be
  drawn because the visible page has no GPU buffer yet.
- The CPU scaler, sprite pattern assembly for `TextureFillRect`, shape decoding
  (`Build_Frame`), pixel uploads for new tiles, stamps and fonts, texture fills
  and frames that are not in the shape buffers, software fallbacks, software
  rotation fallbacks and the software blitters in builds without the GPU
  renderer remain CPU work.

## Shaders

The HLSL sources are compiled to SPIR-V and DXIL with SDL_shadercross and embedded
as C arrays:

```sh
shadercross shape.frag.hlsl -s hlsl -d spirv -t fragment -e main -o shape.frag.spv
shadercross shape.frag.hlsl -s hlsl -d dxil -t fragment -e main -o shape.frag.dxil
```

The palette, copy/remap and shape shader blobs are stored in
`common/gpurender_shaders.h`.

## Tests

`tests/gpurender.cpp` creates a hidden SDL window and the SDL3 `gpu` renderer,
initializes the backend and compares the 8-bit results of the same operations
with the backend active and with `GpuRender_SetBackend(nullptr)`. The cases
cover the page operations, shapes, blits whose source rectangles extend past a
buffer or viewport edge, raw shadow writes followed by `Interpolate_2X_Scale`
and GPU blits, `Buffer_Print` with a built-in test font, cached shapes with
clipping and ghosting, cache invalidation at the same address, atlas page
eviction, shape rotation against `Scale_Rotate`, the texture upload count for
repeated cached draws, and saved areas (exact restore, nesting, clipping, the
texture pool and handles across a restart). It is only built
when the SDL3 video backend is enabled. If no GPU device is available it prints
a `skipped` message and exits with the CTest skip code instead of reporting a
pass. Scaling by non-integer factors may sample source pixels differently; the
test reports the difference count without treating it as an error.