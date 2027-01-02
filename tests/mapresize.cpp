#include "../redalert/mapresize.h"
#include "../redalert/mapresize-save.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <vector>

struct MapResizeFakePipe
{
    std::vector<unsigned char> Bytes;
    template <typename T> void Put(T const& value)
    {
        unsigned char const* p = (unsigned char const*)&value;
        Bytes.insert(Bytes.end(), p, p + sizeof(value));
    }
};

struct MapResizeFakeStraw
{
    std::vector<unsigned char> Bytes;
    size_t Pos;
    explicit MapResizeFakeStraw(std::vector<unsigned char> const& bytes) : Bytes(bytes), Pos(0) {}
    template <typename T> bool Get(T& value)
    {
        if (Pos + sizeof(value) > Bytes.size()) return false;
        std::memcpy(&value, &Bytes[Pos], sizeof(value));
        Pos += sizeof(value);
        return true;
    }
};

static int failures = 0;

static void check(bool ok, const char* name)
{
    if (!ok) {
        std::printf("FAIL %s\n", name);
        failures++;
    }
}

int main(void)
{
    MapResizeRect r;
    unsigned packed = MapResize_Pack(10, 8, 40, 30);
    check(packed == 505939978u, "pack 10,8,40,30");
    check(!MapResize_Decode((int)packed, false, 128, 128, r), "disabled rejects valid");
    check(MapResize_Decode((int)packed, true, 128, 128, r) && r.X == 10 && r.Y == 8 && r.Width == 40 && r.Height == 30, "shrink/valid decode");
    check(MapResize_Decode((int)MapResize_Pack(2, 3, 100, 90), true, 128, 128, r) && r.Width == 100 && r.Height == 90, "expansion within physical interior");
    check(MapResize_Decode((int)MapResize_Pack(1, 1, 126, 126), true, 128, 128, r) && r.Width == 126 && r.Height == 126, "max physical interior");
    check(!MapResize_Decode(-1, true, 128, 128, r), "negative value");
    check(!MapResize_Decode(0, true, 128, 128, r), "zero value");
    check(!MapResize_Decode((int)MapResize_Pack(0, 1, 20, 20), true, 128, 128, r), "left border cell");
    check(!MapResize_Decode((int)MapResize_Pack(1, 0, 20, 20), true, 128, 128, r), "top border cell");
    check(!MapResize_Decode((int)MapResize_Pack(1, 1, 0, 20), true, 128, 128, r), "zero width");
    check(!MapResize_Decode((int)MapResize_Pack(1, 1, 20, 0), true, 128, 128, r), "zero height");
    check(!MapResize_Decode((int)MapResize_Pack(1, 1, 7, 20), true, 128, 128, r), "too small width");
    check(!MapResize_Decode((int)MapResize_Pack(1, 1, 20, 7), true, 128, 128, r), "too small height");
    check(!MapResize_Decode((int)MapResize_Pack(1, 1, 127, 20), true, 128, 128, r), "right physical edge");
    check(!MapResize_Decode((int)MapResize_Pack(1, 1, 20, 127), true, 128, 128, r), "bottom physical edge");
    check(MapResize_Decode((int)MapResize_Pack(107, 107, 20, 20), true, 128, 128, r), "right/bottom physical interior inclusive");
    check(!MapResize_Decode((int)MapResize_Pack(108, 107, 20, 20), true, 128, 128, r), "outside physical interior right");
    check(!MapResize_Decode((int)MapResize_Pack(107, 108, 20, 20), true, 128, 128, r), "outside physical interior bottom");
    check(!MapResize_Decode((int)MapResize_Pack(200, 200, 20, 20), true, 128, 128, r), "overflow bytes");
    char line[96];
    std::snprintf(line, sizeof(line), "%d,%d,%d,%d", 46, 0, 0, (int)packed);
    check(std::strcmp(line, "46,0,0,505939978") == 0, "INI decimal write");
    char* tok = std::strtok(line, ",");
    int action = std::atoi(tok);
    tok = std::strtok(NULL, ","); (void)tok;
    tok = std::strtok(NULL, ","); (void)tok;
    int value = std::atoi(std::strtok(NULL, ","));
    check(action == 46 && std::strtok(NULL, ",") == NULL, "INI four fields only");
    check(MapResize_Decode(value, true, 128, 128, r) && r.X == 10 && r.Y == 8 && r.Width == 40 && r.Height == 30, "INI decimal roundtrip");
    check(MapResize_InRect(10, 5, 10, 5, 4, 3) && !MapResize_InRect(14, 5, 10, 5, 4, 3), "membership bounds");
    check(MapResize_AcquireAllowed(false, 0, 0, 10, 5, 4, 3) && !MapResize_AcquireAllowed(true, 0, 0, 10, 5, 4, 3), "acquire outside rejected");
    check(MapResize_AcquireAllowed(true, 11, 6, 10, 5, 4, 3), "off-map guard acquires inside");
    check(!MapResize_AttackShouldDrop(true, true, false), "inside attacker keeps outside target");
    check(!MapResize_AttackShouldDrop(true, false, true), "outside attacker re-engages inside target");
    check(MapResize_AttackShouldDrop(true, false, false), "both outside drops to guard");
    check(!MapResize_AttackShouldDrop(false, false, false), "inactive never drops");
    check(MapResize_AcquireAllowed(true, 11, 6, 10, 5, 4, 3), "inside target allowed");
    check(MapResize_CanLook(false, false) && MapResize_CanLook(true, true) && !MapResize_CanLook(true, false), "outside look blocked");
    MapResizeFakePipe emptyPipe;
    check(!MapResize_SaveExtension(emptyPipe, false), "inactive save writes nothing");
    check(emptyPipe.Bytes.empty(), "inactive byte stream empty");

    MapResizeFakePipe activePipe;
    check(MapResize_SaveExtension(activePipe, true), "active save writes block");
    check(activePipe.Bytes.size() == 16, "active block size");
    bool loadedActive = false;
    MapResizeFakeStraw activeStraw(activePipe.Bytes);
    check(MapResize_LoadExtension(activeStraw, loadedActive) && loadedActive, "active roundtrip");
    check(activeStraw.Pos == activePipe.Bytes.size(), "active block fully consumed");

    bool oldActive = false;
    std::vector<unsigned char> emptyBytes;
    MapResizeFakeStraw emptyStraw(emptyBytes);
    check(!MapResize_LoadExtension(emptyStraw, oldActive) && !oldActive, "old save stays inactive");

    std::vector<unsigned char> truncated(activePipe.Bytes.begin(), activePipe.Bytes.begin() + 8);
    bool truncActive = false;
    MapResizeFakeStraw truncStraw(truncated);
    check(!MapResize_LoadExtension(truncStraw, truncActive) && !truncActive, "truncated rejected");

    std::vector<unsigned char> badMagic = activePipe.Bytes;
    badMagic[0] ^= 0xFF;
    bool magicActive = false;
    MapResizeFakeStraw magicStraw(badMagic);
    check(!MapResize_LoadExtension(magicStraw, magicActive) && !magicActive, "bad magic rejected");

    std::vector<unsigned char> badFlag = activePipe.Bytes;
    badFlag[12] = 2;
    bool flagActive = true;
    MapResizeFakeStraw flagStraw(badFlag);
    check(!MapResize_LoadExtension(flagStraw, flagActive) && flagActive, "invalid flag rejected without change");

    if (failures != 0) {
        std::printf("test_mapresize: %d failures\n", failures);
        return 1;
    }
    std::printf("test_mapresize: all checks passed\n");
    return 0;
}
