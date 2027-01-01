#ifndef CLASSIC_AUTOSAVE_H
#define CLASSIC_AUTOSAVE_H

#include <stddef.h>

/*
** P027 pure autosave helpers shared by the game and focused tests.
** Saving still uses the normal save path; no format or timing change.
*/
inline int Classic_Autosave_Interval_Frames(int seconds)
{
    if (seconds < 1) {
        seconds = 1;
    }
    if (seconds > 3600) {
        seconds = 3600;
    }
    return seconds * 15;
}

inline bool Classic_Autosave_Content_Matches(const char* buf, size_t len)
{
    static char const tag[] = "Autosave (auto)\r\n";
    size_t const tag_len = sizeof(tag) - 1;
    if (buf == 0 || len < tag_len) {
        return false;
    }
    for (size_t i = 0; i < tag_len; i++) {
        if (buf[i] != tag[i]) {
            return false;
        }
    }
    return true;
}

inline int Classic_Autosave_Choose_Slot(int owned, int first, int last, bool (*allowed)(int))
{
    if (owned >= last && owned <= first && allowed(owned)) {
        return owned;
    }
    for (int id = first; id >= last; id--) {
        if (allowed(id)) {
            return id;
        }
    }
    return -1;
}

#endif
