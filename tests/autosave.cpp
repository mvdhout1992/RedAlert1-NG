#include "../redalert/classic-autosave.h"
#include "../redalert/classic-autosave-memory.h"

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


    // P027 memory-first helpers: bounded append, patch, temp path, atomic replace.
    {
        unsigned char buf[8];
        memset(buf, 0, sizeof(buf));
        size_t len = 0;
        unsigned char a[4] = {1, 2, 3, 4};
        unsigned char b[4] = {5, 6, 7, 8};
        CHECK(Classic_SaveMemory_Append(buf, sizeof(buf), &len, a, 4));
        CHECK(len == 4);
        CHECK(Classic_SaveMemory_Append(buf, sizeof(buf), &len, b, 4));
        CHECK(len == 8);
        CHECK(!Classic_SaveMemory_Append(buf, sizeof(buf), &len, a, 1));
        CHECK(len == 8);
        CHECK(!Classic_SaveMemory_Append(buf, sizeof(buf), NULL, a, 0));
        unsigned char patch[2] = {9, 10};
        CHECK(Classic_SaveMemory_Patch(buf, sizeof(buf), len, 2, patch, 2));
        CHECK(buf[1] == 2 && buf[2] == 9 && buf[3] == 10 && buf[4] == 5);
        CHECK(!Classic_SaveMemory_Patch(buf, sizeof(buf), len, 7, patch, 2));
        CHECK(!Classic_SaveMemory_Patch(buf, 4, len, 0, patch, 2));
        CHECK(!Classic_SaveMemory_Patch(buf, sizeof(buf), len, 2, ((void const*)0), 1));
        char temp[64];
        CHECK(Classic_SaveMemory_TempPath("SAVEGAME.998", temp, sizeof(temp)));
        CHECK(strcmp(temp, "SAVEGAME.998.autosave.tmp") == 0);
        CHECK(!Classic_SaveMemory_TempPath("SAVEGAME.998", temp, 10));
        CHECK(!Classic_SaveMemory_TempPath("", temp, sizeof(temp)));
        char const* path = "test_autosave_memory.bin";
        char const* tpath = "test_autosave_memory.bin.autosave.tmp";
        remove(path); remove(tpath);
        unsigned char original[3] = {11, 22, 33};
        CHECK(Classic_SaveMemory_WriteAtomic(path, original, sizeof(original), 16));
        unsigned char readback[3] = {0, 0, 0};
        FILE* f = fopen(path, "rb");
        CHECK(f != NULL);
        if (f) { CHECK(fread(readback, 1, 3, f) == 3); fclose(f); }
        CHECK(readback[0] == 11 && readback[1] == 22 && readback[2] == 33);
        CHECK(!Classic_SaveMemory_WriteAtomic(path, original, sizeof(original), 2));
        memset(readback, 0, sizeof(readback));
        f = fopen(path, "rb");
        CHECK(f != NULL);
        if (f) { CHECK(fread(readback, 1, 3, f) == 3); fclose(f); }
        CHECK(readback[0] == 11 && readback[1] == 22 && readback[2] == 33);
        unsigned char replacement[5] = {44, 55, 66, 77, 88};
        CHECK(Classic_SaveMemory_WriteAtomic(path, replacement, sizeof(replacement), 16));
        unsigned char r5[5] = {0};
        f = fopen(path, "rb");
        CHECK(f != NULL);
        if (f) { CHECK(fread(r5, 1, 5, f) == 5); fclose(f); }
        CHECK(r5[0] == 44 && r5[4] == 88);
        remove(path); remove(tpath);
    }
    return Errors ? 1 : 0;
}
