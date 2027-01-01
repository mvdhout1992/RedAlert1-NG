#ifndef CLASSIC_REPLAY_DEPARTURES_H
#define CLASSIC_REPLAY_DEPARTURES_H

/*
** P022 pure departure-frame helpers shared by replay scanning and focused tests.
** Labels are display-only; replay format and simulation timing are unchanged.
*/
inline void Classic_Departure_Fill(int* frames, int count)
{
    for (int i = 0; i < count; i++) {
        frames[i] = -1;
    }
}

inline void Classic_Departure_Record(int* frames, int count, int house, int frame)
{
    if (frames != 0 && house >= 0 && house < count && frames[house] == -1) {
        frames[house] = frame;
    }
}

inline int Classic_Departure_Frame(const int* frames, int count, int house)
{
    if (frames == 0 || house < 0 || house >= count) {
        return -1;
    }
    return frames[house];
}

#endif
