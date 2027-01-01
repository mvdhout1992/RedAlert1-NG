#include "../redalert/classic-autosave.h"

static int Errors = 0;
#define CHECK(c) do { if (!(c)) { Errors++; } } while (0)

static bool Occupied[1000];
static bool Allowed_Fn(int id) { return id >= 900 && id <= 998 && !Occupied[id]; }

int main(void)
{
    // Interval clamp 1..3600 seconds at 15 frames per second.
    CHECK(Classic_Autosave_Interval_Frames(0) == 15);
    CHECK(Classic_Autosave_Interval_Frames(-7) == 15);
    CHECK(Classic_Autosave_Interval_Frames(1) == 15);
    CHECK(Classic_Autosave_Interval_Frames(30) == 450);
    CHECK(Classic_Autosave_Interval_Frames(3600) == 54000);
    CHECK(Classic_Autosave_Interval_Frames(9999) == 54000);

    // Saved file marker: exact prefix and length check, not a classic user save.
    char const tag[] = "Autosave (auto)\r\n";
    CHECK(Classic_Autosave_Content_Matches(tag, sizeof(tag) - 1));
    CHECK(Classic_Autosave_Content_Matches("Autosave (auto)\r\nMore", 22));
    CHECK(!Classic_Autosave_Content_Matches(tag, sizeof(tag) - 2));
    CHECK(!Classic_Autosave_Content_Matches("Autosave (auto)", 15));
    CHECK(!Classic_Autosave_Content_Matches("User Save\r\n", 11));
    CHECK(!Classic_Autosave_Content_Matches((const char*)0, 40));

    // Slot rotation: 998 down to 900, reusing owned slot when still ours.
    for (int i = 0; i < 1000; i++) Occupied[i] = false;
    CHECK(Classic_Autosave_Choose_Slot(-1, 998, 900, &Allowed_Fn) == 998);
    CHECK(Classic_Autosave_Choose_Slot(998, 998, 900, &Allowed_Fn) == 998);
    Occupied[998] = true; // user save appeared: do not reuse
    CHECK(Classic_Autosave_Choose_Slot(998, 998, 900, &Allowed_Fn) == 997);
    Occupied[997] = true;
    CHECK(Classic_Autosave_Choose_Slot(-1, 998, 900, &Allowed_Fn) == 996);
    for (int i = 900; i <= 998; i++) Occupied[i] = true;
    CHECK(Classic_Autosave_Choose_Slot(-1, 998, 900, &Allowed_Fn) == -1);
    CHECK(Classic_Autosave_Choose_Slot(998, 998, 900, &Allowed_Fn) == -1);
    Occupied[900] = false;
    CHECK(Classic_Autosave_Choose_Slot(998, 998, 900, &Allowed_Fn) == 900);

    return Errors ? 1 : 0;
}
