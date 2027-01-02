#ifndef MAPRESIZE_SAVE_H
#define MAPRESIZE_SAVE_H

#include <stdint.h>

/*
** Optional save-game extension block written after the beacon and waypoint
** route blocks. It is only written when MapResize_Active is set, so default
** and classic saves are byte-for-byte unchanged. Loading is best effort: a
** missing or malformed block leaves the caller's default (inactive) state.
*/
static uint32_t const MAPRESIZE_SAVE_MAGIC = 0x5A53524Du; /* "MRSZ" */
static uint32_t const MAPRESIZE_SAVE_VERSION = 1u;
static uint32_t const MAPRESIZE_SAVE_SIZE = 8u; /* version + active flag */

template <typename PipeT>
inline bool MapResize_SaveExtension(PipeT& pipe, bool active)
{
    if (!active) {
        return false;
    }
    uint32_t magic = MAPRESIZE_SAVE_MAGIC;
    uint32_t size = MAPRESIZE_SAVE_SIZE;
    uint32_t version = MAPRESIZE_SAVE_VERSION;
    uint32_t flag = 1u;
    pipe.Put(magic);
    pipe.Put(size);
    pipe.Put(version);
    pipe.Put(flag);
    return true;
}

template <typename StrawT>
inline bool MapResize_LoadExtension(StrawT& straw, bool& active)
{
    uint32_t magic = 0;
    if (!straw.Get(magic) || magic != MAPRESIZE_SAVE_MAGIC) {
        return false;
    }
    uint32_t size = 0;
    if (!straw.Get(size) || size != MAPRESIZE_SAVE_SIZE) {
        return false;
    }
    uint32_t version = 0;
    if (!straw.Get(version) || version != MAPRESIZE_SAVE_VERSION) {
        return false;
    }
    uint32_t flag = 0;
    if (!straw.Get(flag) || flag > 1u) {
        return false;
    }
    active = (flag != 0u);
    return true;
}

#endif
