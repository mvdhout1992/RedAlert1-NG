#include "../redalert/classic-replay-departures.h"

static int Errors = 0;
#define CHECK(c) do { if (!(c)) { __LINE__; Errors++; } } while (0)

int main(void)
{
    int frames[6];
    Classic_Departure_Fill(frames, 6);
    for (int i = 0; i < 6; i++) CHECK(frames[i] == -1);

    Classic_Departure_Record(frames, 6, 2, 120);
    Classic_Departure_Record(frames, 6, 2, 999); // first event wins
    CHECK(Classic_Departure_Frame(frames, 6, 2) == 120);
    CHECK(Classic_Departure_Frame(frames, 6, 3) == -1);

    Classic_Departure_Record(frames, 6, 5, 0); // frame 0 is a valid departure
    CHECK(Classic_Departure_Frame(frames, 6, 5) == 0);

    Classic_Departure_Record(frames, 6, -1, 50); // invalid houses ignored
    Classic_Departure_Record(frames, 6, 6, 50);
    CHECK(Classic_Departure_Frame(frames, 6, -1) == -1);
    CHECK(Classic_Departure_Frame(frames, 6, 6) == -1);
    Classic_Departure_Record((int*)0, 6, 1, 50);
    CHECK(Classic_Departure_Frame((const int*)0, 6, 1) == -1);

    int small[1];
    Classic_Departure_Fill(small, 1);
    Classic_Departure_Record(small, 1, 0, 77);
    Classic_Departure_Record(small, 1, 1, 88);
    CHECK(Classic_Departure_Frame(small, 1, 0) == 77);
    CHECK(Classic_Departure_Frame(small, 1, 1) == -1);

    return Errors ? 1 : 0;
}
