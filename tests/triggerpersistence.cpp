#include "../redalert/trigger-persistence.h"
#include <cstdio>
#include <cstring>
#include <string>

using namespace TriggerPersistence;

static int failures = 0;

static void Check(bool actual, bool expected, const char* name)
{
    if (actual != expected) {
        std::printf("FAIL %s: got %d expected %d\n", name, actual ? 1 : 0, expected ? 1 : 0);
        failures++;
    }
}

static void CheckStatus(Status actual, Status expected, const char* name)
{
    if (actual != expected) {
        std::printf("FAIL %s: got %d expected %d\n", name, (int)actual, (int)expected);
        failures++;
    }
}

static void CheckHash(char const* text, char const* hex, const char* name)
{
    static const char digits[] = "0123456789abcdef";
    Hash h = Compute_Hash((const uint8_t*)text, std::strlen(text));
    std::string got;
    for (size_t i = 0; i < h.size(); i++) {
        got += digits[h[i] >> 4];
        got += digits[h[i] & 15];
    }
    Check(got == hex, true, name);
}

int main()
{
    CheckHash("", "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "sha256 empty");
    CheckHash("abc", "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "sha256 abc");

    const char save1[] = "SAVE-DATA-ONE";
    const char save2[] = "SAVE-DATA-TWO";
    Binding b1 = Make_Binding((const uint8_t*)save1, std::strlen(save1));
    Binding b2 = Make_Binding((const uint8_t*)save2, std::strlen(save2));
    Check(Binding_Matches(b1, b1), true, "binding same");
    Check(Binding_Matches(b1, b2), false, "binding different content");
    Binding b1_short = Make_Binding((const uint8_t*)save1, std::strlen(save1) - 1);
    Check(Binding_Matches(b1, b1_short), false, "binding different length");

    State s;
    s.binding = b1;
    s.trigger_count = 5;
    s.disabled.push_back(4);
    s.disabled.push_back(1);
    std::vector<uint8_t> tgd;
    Check(Encode(s, tgd), true, "encode");
    State decoded;
    CheckStatus(Decode_Bound(tgd.data(), tgd.size(), b1, decoded), Status_Ok, "roundtrip status");
    Check(decoded.trigger_count == 5 && decoded.disabled.size() == 2 && decoded.disabled[0] == 1 && decoded.disabled[1] == 4,
        true, "canonical roundtrip");

    // Stale sidecar: wrong save content or length must be rejected and clear state.
    State stale;
    CheckStatus(Decode_Bound(tgd.data(), tgd.size(), b2, stale), Status_StaleBinding, "stale content");
    Check(stale.disabled.empty() && stale.trigger_count == 0, true, "stale cleared content");
    CheckStatus(Decode_Bound(tgd.data(), tgd.size(), b1_short, stale), Status_StaleBinding, "stale length");
    Check(stale.disabled.empty(), true, "stale cleared length");

    // Bounds and validation.
    std::vector<uint8_t> out;
    State bad = s;
    bad.disabled.push_back(1);
    out.push_back(0xAA);
    Check(Encode(bad, out), false, "duplicate index");
    Check(out.size() == 1 && out[0] == 0xAA, true, "failed encode leaves output");
    bad = s;
    bad.disabled.push_back(5);
    Check(Encode(bad, out), false, "index equal count");
    bad = s;
    bad.trigger_count = kMaxTriggers + 1;
    Check(Encode(bad, out), false, "trigger count bound");
    bad = s;
    bad.disabled.assign(kMaxDisabled + 1, 0);
    Check(Encode(bad, out), false, "disabled bound");
    bad = s;
    bad.binding.save_length = 0x1122334455667788ull;
    Check(Encode(bad, tgd), true, "encode wide length");

    State parsed;
    CheckStatus(Decode(NULL, 0, parsed), Status_Truncated, "null truncated");
    std::vector<uint8_t> copy = tgd;
    copy[0] = 'X';
    CheckStatus(Decode(copy.data(), copy.size(), parsed), Status_BadMagic, "bad magic");
    copy = tgd;
    copy[8] = 2;
    CheckStatus(Decode(copy.data(), copy.size(), parsed), Status_UnsupportedVersion, "bad version");
    copy = tgd;
    copy.push_back(0);
    CheckStatus(Decode(copy.data(), copy.size(), parsed), Status_TrailingData, "trailing byte");
    copy = tgd;
    copy.pop_back();
    CheckStatus(Decode(copy.data(), copy.size(), parsed), Status_Truncated, "truncated payload");
    std::vector<uint8_t> huge(kMaxTgdBytes + 1, 0);
    CheckStatus(Decode(huge.data(), huge.size(), parsed), Status_TooLarge, "too large");
    // Corrupt a stored disabled index beyond trigger_count.
    copy = tgd;
    copy[copy.size() - 2] = 9;
    CheckStatus(Decode(copy.data(), copy.size(), parsed), Status_BadIndex, "index out of range");

    // P058: persistence is gated to the local option and normal single-player.
    Check(Persistence_Allowed(false, true), false, "persist option off");
    Check(Persistence_Allowed(true, false), false, "persist not single player");
    Check(Persistence_Allowed(true, true), true, "persist allowed");
    // Path helper.
    Check(Tgd_Path_For_Save("SAVEGAMES/NO_BATTLE.SAV") == "SAVEGAMES/NO_BATTLE.SAV.TGD", true, "keep extension");
    Check(Tgd_Path_For_Save("dir.v1/save") == "dir.v1/save.TGD", true, "dot in dir");
    Check(Tgd_Path_For_Save("save") == "save.TGD", true, "no extension");
    // Numbered save slots must not share a sidecar.
    Check(Tgd_Path_For_Save("SAVEGAME.001") == "SAVEGAME.001.TGD", true, "slot 1");
    Check(Tgd_Path_For_Save("SAVEGAME.002") == "SAVEGAME.002.TGD", true, "slot 2");
    Check(Tgd_Path_For_Save("SAVEGAME.001") != Tgd_Path_For_Save("SAVEGAME.002"), true, "slots distinct");
    // A .TGD path must never resolve back onto itself.
    Check(Tgd_Path_For_Save("SAVEGAME.001.TGD") == "SAVEGAME.001.TGD.TGD", true, "no self delete");
    Check(Tgd_Path_For_Save("SAVEGAME.001.TGD") != "SAVEGAME.001.TGD", true, "tgd not itself");

    if (failures == 0)
        std::printf("PASS triggerpersistence\n");
    return failures == 0 ? 0 : 1;
}
