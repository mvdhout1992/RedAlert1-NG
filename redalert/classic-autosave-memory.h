#ifndef CLASSIC_AUTOSAVE_MEMORY_H
#define CLASSIC_AUTOSAVE_MEMORY_H

#include <stddef.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

/*
** P027 opt-in memory-first autosave helpers. Bounded capture buffer plus an atomic
** replace so a failed autosave never truncates an existing save file. Pure code shared
** by the game and focused tests; default/manual saves do not use this path.
*/
static size_t const CLASSIC_AUTOSAVE_MEMORY_LIMIT = 16u * 1024u * 1024u;

inline bool Classic_SaveMemory_Append(unsigned char* buf, size_t limit, size_t* len, void const* src, size_t n)
{
    if (buf == 0 || len == 0 || (src == 0 && n > 0)) {
        return false;
    }
    if (*len > limit || n > limit - *len) {
        return false;
    }
    if (n > 0) {
        memcpy(buf + *len, src, n);
    }
    *len += n;
    return true;
}

inline bool Classic_SaveMemory_Patch(unsigned char* buf, size_t limit, size_t len, size_t offset, void const* src, size_t n)
{
    if (buf == 0 || (src == 0 && n > 0) || len > limit || offset > len || n > len - offset) {
        return false;
    }
    if (n > 0) {
        memcpy(buf + offset, src, n);
    }
    return true;
}

inline bool Classic_SaveMemory_TempPath(char const* path, char* out, size_t out_size)
{
    static char const suffix[] = ".autosave.tmp";
    if (path == 0 || out == 0 || path[0] == '\0') {
        return false;
    }
    size_t const plen = strlen(path);
    size_t const slen = sizeof(suffix) - 1;
    if (plen > out_size - 1 || slen > out_size - 1 - plen) {
        return false;
    }
    memcpy(out, path, plen);
    memcpy(out + plen, suffix, slen + 1);
    return true;
}

inline bool Classic_SaveMemory_WriteAtomic(char const* path, void const* data, size_t len, size_t limit)
{
    if (path == 0 || path[0] == '\0' || (data == 0 && len > 0) || len > limit) {
        return false;
    }
    char temp[4096];
    if (!Classic_SaveMemory_TempPath(path, temp, sizeof(temp))) {
        return false;
    }
    FILE* fp = fopen(temp, "wb");
    if (fp == NULL) {
        return false;
    }
    unsigned char const* p = (unsigned char const*)data;
    size_t left = len;
    bool ok = true;
    while (left > 0) {
        size_t const chunk = left > 65536 ? 65536 : left;
        if (fwrite(p, 1, chunk, fp) != chunk) {
            ok = false;
            break;
        }
        p += chunk;
        left -= chunk;
    }
    if (ok && fflush(fp) != 0) {
        ok = false;
    }
    if (fclose(fp) != 0) {
        ok = false;
    }
    if (!ok) {
        remove(temp);
        return false;
    }
#ifdef _WIN32
    if (!MoveFileExA(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        remove(temp);
        return false;
    }
#else
    if (rename(temp, path) != 0) {
        remove(temp);
        return false;
    }
#endif
    return true;
}

#endif
