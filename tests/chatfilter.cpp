#include "../redalert/chatfilter.h"
#include <cstdio>

static int failures = 0;

static void Check(bool actual, bool expected, const char* name)
{
    if (actual != expected) {
        std::printf("FAIL %s: got %d expected %d\n", name, actual ? 1 : 0, expected ? 1 : 0);
        failures++;
    }
}

int main()
{
    // Disabled: ignored peers are fully muted, even for whitelisted phrases.
    Check(Chat_Ignored_Message_Allowed(true, false, false, "f "), false, "disabled f");
    Check(Chat_Ignored_Message_Allowed(true, false, false, "gg "), false, "disabled gg");
    Check(Chat_Ignored_Message_Allowed(true, false, false, "(Allies): f "), false, "disabled allies f");

    // Enabled: original allowlist and matching semantics.
    Check(Chat_Ignored_Message_Allowed(true, true, false, "f "), true, "enabled f");
    Check(Chat_Ignored_Message_Allowed(true, true, false, "F "), true, "enabled case");
    Check(Chat_Ignored_Message_Allowed(true, true, false, "fb? "), true, "enabled fb?");
    Check(Chat_Ignored_Message_Allowed(true, true, false, "front "), true, "enabled front");
    Check(Chat_Ignored_Message_Allowed(true, true, false, "make tanks "), true, "enabled make tanks");
    Check(Chat_Ignored_Message_Allowed(true, true, false, "gg "), true, "enabled gg");
    // Original code skips exactly 9 chars, leaving the space after "(Allies):".
    Check(Chat_Ignored_Message_Allowed(true, true, false, "(Allies): f "), false, "allies prefix leaves space");
    Check(Chat_Ignored_Message_Allowed(true, true, false, "(Allies):make helis "), true, "allies prefix no space");

    // Nonlisted and near matches must not pass.
    Check(Chat_Ignored_Message_Allowed(true, true, false, "hello "), false, "nonlisted hello");
    Check(Chat_Ignored_Message_Allowed(true, true, false, "f"), false, "near f no space");
    Check(Chat_Ignored_Message_Allowed(true, true, false, "f  "), false, "near f two spaces");
    Check(Chat_Ignored_Message_Allowed(true, true, false, "f x "), false, "near f extra");
    Check(Chat_Ignored_Message_Allowed(true, true, false, "fb"), false, "near fb no space");
    Check(Chat_Ignored_Message_Allowed(true, true, false, "fbx "), false, "near fbx");
    Check(Chat_Ignored_Message_Allowed(true, true, false, "fronts "), false, "near fronts");
    Check(Chat_Ignored_Message_Allowed(true, true, false, "make tank "), false, "near make tank");
    Check(Chat_Ignored_Message_Allowed(true, true, false, "specx "), false, "near specx");
    Check(Chat_Ignored_Message_Allowed(true, true, false, "gg"), false, "near gg no space");
    Check(Chat_Ignored_Message_Allowed(true, true, false, "x(Allies): f "), false, "near prefix not leading");
    Check(Chat_Ignored_Message_Allowed(true, true, false, "(allies): f "), false, "near lowercase prefix");

    // Unmuted peers always pass, regardless of the opt-in.
    Check(Chat_Ignored_Message_Allowed(false, false, false, "hello "), true, "unmuted hello");
    Check(Chat_Ignored_Message_Allowed(false, false, true, "f "), true, "unmuted blocked flag ignored");

    // Defeated or spectating ignored senders stay muted even for short phrases.
    Check(Chat_Ignored_Message_Allowed(true, true, true, "f "), false, "blocked sender f");
    Check(Chat_Ignored_Message_Allowed(true, true, true, "gg "), false, "blocked sender gg");

    if (failures == 0) {
        std::printf("chatfilter: all tests passed\n");
        return 0;
    }
    std::printf("chatfilter: %d failures\n", failures);
    return 1;
}
