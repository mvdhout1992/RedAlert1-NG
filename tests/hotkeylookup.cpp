#include "../redalert/hotkeylookup.h"
#include <stdio.h>
#include <string.h>

static int Errors = 0;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "Line %d: %s is false\n", __LINE__, #condition);                                           \
            Errors++;                                                                                                  \
        }                                                                                                              \
    } while (0)

enum
{
    TEST_A,
    TEST_SHIFT_A,
    TEST_B,
    TEST_C,
    TEST_NONE,
    TEST_COUNT
};

static HotkeyInfo const TestInfo[TEST_COUNT] = {
    {"TestA", KN_A, true, true},
    {"TestShiftA", (KeyNumType)(KN_A | KN_SHIFT_BIT), false, true},
    {"TestB", KN_B, false, true},
    {"TestC", KN_C, true, false},
    {"TestNone", KN_NONE, true, true},
};

static KeyNumType const TestKeys[TEST_COUNT] = {
    KN_A,
    (KeyNumType)(KN_A | KN_SHIFT_BIT),
    KN_B,
    KN_C,
    KN_NONE,
};

static void Test_Table()
{
    CHECK(HotkeyTable[HOTKEY_SELECT_TYPE].IniName != NULL);
    CHECK(strcmp(HotkeyTable[HOTKEY_SELECT_TYPE].IniName, "KeySelectType") == 0);
    CHECK(HotkeyTable[HOTKEY_SELECT_TYPE].Default == KN_W);
    CHECK(HotkeyTable[HOTKEY_SELECT_TYPE].IsShiftAllowed);
    CHECK(!HotkeyTable[HOTKEY_SELECT_TYPE].IsViewerAllowed);

    CHECK(strcmp(HotkeyTable[HOTKEY_SELECT_COMBATANTS].IniName, "KeySelectCombatants") == 0);
    CHECK(HotkeyTable[HOTKEY_SELECT_COMBATANTS].Default == KN_V);
    CHECK(HotkeyTable[HOTKEY_SELECT_COMBATANTS].IsShiftAllowed);
    CHECK(!HotkeyTable[HOTKEY_SELECT_COMBATANTS].IsViewerAllowed);

    CHECK(strcmp(HotkeyTable[HOTKEY_HEALTH_NAV].IniName, "KeyHealthNav") == 0);
    CHECK(HotkeyTable[HOTKEY_HEALTH_NAV].Default == KN_J);
    CHECK(HotkeyTable[HOTKEY_HEALTH_NAV].IsShiftAllowed);
    CHECK(!HotkeyTable[HOTKEY_HEALTH_NAV].IsViewerAllowed);

    CHECK(strcmp(HotkeyTable[HOTKEY_DEPLOY].IniName, "KeyDeploy") == 0);
    CHECK(HotkeyTable[HOTKEY_DEPLOY].Default == KN_D);
    CHECK(!HotkeyTable[HOTKEY_DEPLOY].IsShiftAllowed);
    CHECK(!HotkeyTable[HOTKEY_DEPLOY].IsViewerAllowed);

    CHECK(strcmp(HotkeyTable[HOTKEY_FOLLOW].IniName, "KeyFollow") == 0);
    CHECK(HotkeyTable[HOTKEY_FOLLOW].Default == (KeyNumType)(KN_F | KN_CTRL_BIT));
    CHECK(!HotkeyTable[HOTKEY_FOLLOW].IsShiftAllowed);
    CHECK(HotkeyTable[HOTKEY_FOLLOW].IsViewerAllowed);

    CHECK(strcmp(HotkeyTable[HOTKEY_RADAR_EVENT].IniName, "KeyRadarEvent") == 0);
    CHECK(HotkeyTable[HOTKEY_RADAR_EVENT].Default == KN_M);
    CHECK(!HotkeyTable[HOTKEY_RADAR_EVENT].IsShiftAllowed);
    CHECK(HotkeyTable[HOTKEY_RADAR_EVENT].IsViewerAllowed);

    CHECK(strcmp(HotkeyTable[HOTKEY_TAB_STRUCTURES].IniName, "KeyTabStructures") == 0);
    CHECK(HotkeyTable[HOTKEY_TAB_STRUCTURES].Default == (KeyNumType)(KN_Q | KN_CTRL_BIT));
    CHECK(!HotkeyTable[HOTKEY_TAB_STRUCTURES].IsShiftAllowed);
    CHECK(!HotkeyTable[HOTKEY_TAB_STRUCTURES].IsViewerAllowed);

    CHECK(strcmp(HotkeyTable[HOTKEY_TAB_DEFENSES].IniName, "KeyTabDefenses") == 0);
    CHECK(HotkeyTable[HOTKEY_TAB_DEFENSES].Default == (KeyNumType)(KN_W | KN_CTRL_BIT));
    CHECK(!HotkeyTable[HOTKEY_TAB_DEFENSES].IsShiftAllowed);
    CHECK(!HotkeyTable[HOTKEY_TAB_DEFENSES].IsViewerAllowed);

    CHECK(strcmp(HotkeyTable[HOTKEY_TAB_INFANTRY].IniName, "KeyTabInfantry") == 0);
    CHECK(HotkeyTable[HOTKEY_TAB_INFANTRY].Default == (KeyNumType)(KN_E | KN_CTRL_BIT));
    CHECK(!HotkeyTable[HOTKEY_TAB_INFANTRY].IsShiftAllowed);
    CHECK(!HotkeyTable[HOTKEY_TAB_INFANTRY].IsViewerAllowed);

    CHECK(strcmp(HotkeyTable[HOTKEY_TAB_UNITS].IniName, "KeyTabUnits") == 0);
    CHECK(HotkeyTable[HOTKEY_TAB_UNITS].Default == (KeyNumType)(KN_R | KN_CTRL_BIT));
    CHECK(!HotkeyTable[HOTKEY_TAB_UNITS].IsShiftAllowed);
    CHECK(!HotkeyTable[HOTKEY_TAB_UNITS].IsViewerAllowed);

    CHECK(strcmp(HotkeyTable[HOTKEY_SCREENSHOT].IniName, "KeyScreenshot") == 0);
    CHECK(HotkeyTable[HOTKEY_SCREENSHOT].Default == (KeyNumType)(KN_S | KN_CTRL_BIT));
    CHECK(!HotkeyTable[HOTKEY_SCREENSHOT].IsShiftAllowed);
    CHECK(HotkeyTable[HOTKEY_SCREENSHOT].IsViewerAllowed);

    CHECK(strcmp(HotkeyTable[HOTKEY_CHEER].IniName, "KeyCheer") == 0);
    CHECK(HotkeyTable[HOTKEY_CHEER].Default == KN_C);
    CHECK(!HotkeyTable[HOTKEY_CHEER].IsShiftAllowed);
    CHECK(!HotkeyTable[HOTKEY_CHEER].IsViewerAllowed);

    CHECK(strcmp(HotkeyTable[HOTKEY_BEACON].IniName, "KeyBeacon") == 0);
    CHECK(HotkeyTable[HOTKEY_BEACON].Default == (KeyNumType)(KN_B | KN_CTRL_BIT));
    CHECK(!HotkeyTable[HOTKEY_BEACON].IsShiftAllowed);
    CHECK(!HotkeyTable[HOTKEY_BEACON].IsViewerAllowed);

    CHECK(strcmp(HotkeyTable[HOTKEY_DELETE].IniName, "KeyDeleteBeacon") == 0);
    CHECK(HotkeyTable[HOTKEY_DELETE].Default == KN_DELETE);
    CHECK(!HotkeyTable[HOTKEY_DELETE].IsShiftAllowed);
    CHECK(!HotkeyTable[HOTKEY_DELETE].IsViewerAllowed);

    CHECK(strcmp(HotkeyTable[HOTKEY_PLAN].IniName, "KeyPlanningMode") == 0);
    CHECK(HotkeyTable[HOTKEY_PLAN].Default == KN_Z);
    CHECK(!HotkeyTable[HOTKEY_PLAN].IsShiftAllowed);
    CHECK(!HotkeyTable[HOTKEY_PLAN].IsViewerAllowed);

    CHECK(HotkeyTable[HOTKEY_CURSOR_POSITION].IniName != NULL);
    CHECK(strcmp(HotkeyTable[HOTKEY_CURSOR_POSITION].IniName, "KeyCursorPosition") == 0);
    CHECK(HotkeyTable[HOTKEY_CURSOR_POSITION].Default == KN_NONE);
    CHECK(!HotkeyTable[HOTKEY_CURSOR_POSITION].IsShiftAllowed);
    CHECK(HotkeyTable[HOTKEY_CURSOR_POSITION].IsViewerAllowed);

    /*
    ** Every default key is its own key.
    */
    for (int i = 0; i < HOTKEY_COUNT; i++) {
        if (HotkeyTable[i].Default == KN_NONE) {
            continue;
        }
        for (int j = i + 1; j < HOTKEY_COUNT; j++) {
            CHECK(HotkeyTable[i].Default != HotkeyTable[j].Default);
        }
    }

    KeyNumType keys[HOTKEY_COUNT] = {};
    for (int i = 0; i < HOTKEY_COUNT; i++) {
        keys[i] = HotkeyTable[i].Default;
    }

    bool is_shift = true;
    CHECK(Find_Hotkey((KeyNumType)(KN_V | KN_SHIFT_BIT), keys, is_shift) == HOTKEY_SELECT_COMBATANTS);
    CHECK(is_shift);
    CHECK(Find_Hotkey((KeyNumType)(KN_V | KN_CTRL_BIT), keys, is_shift) == HOTKEY_NONE);
    CHECK(!is_shift);
    CHECK(Find_Hotkey((KeyNumType)(KN_W | KN_CTRL_BIT), keys, is_shift) == HOTKEY_TAB_DEFENSES);
    CHECK(!is_shift);
    CHECK(Find_Hotkey(KN_W, keys, is_shift) == HOTKEY_SELECT_TYPE);
    CHECK(!is_shift);
    CHECK(Find_Hotkey((KeyNumType)(KN_W | KN_CTRL_BIT | KN_SHIFT_BIT), keys, is_shift) == HOTKEY_NONE);
    CHECK(!is_shift);

    /*
    ** One row bound to a key, and the Shift variant of another row never matches it.
    */
    KeyNumType other_keys[HOTKEY_COUNT] = {};
    other_keys[HOTKEY_CURSOR_POSITION] = KN_A;
    CHECK(Find_Hotkey(KN_A, other_keys, is_shift) == HOTKEY_CURSOR_POSITION);
    CHECK(!is_shift);
    CHECK(Find_Hotkey((KeyNumType)(KN_A | KN_SHIFT_BIT), other_keys, is_shift) == HOTKEY_NONE);
}

static void Test_Find_Hotkey()
{
    bool is_shift = true;

    /*
    ** An exact match, also with the VK bit.
    */
    CHECK(Find_Hotkey(KN_A, TestKeys, is_shift, TestInfo, TEST_COUNT) == TEST_A);
    CHECK(!is_shift);
    CHECK(Find_Hotkey((KeyNumType)(KN_A | WWKEY_VK_BIT), TestKeys, is_shift, TestInfo, TEST_COUNT) == TEST_A);
    CHECK(!is_shift);
    CHECK(Find_Hotkey((KeyNumType)(KN_A | KN_SHIFT_BIT | WWKEY_VK_BIT), TestKeys, is_shift, TestInfo, TEST_COUNT)
          == TEST_SHIFT_A);
    CHECK(!is_shift);

    /*
    ** Other modifiers, releases and mouse buttons do not match.
    */
    CHECK(Find_Hotkey((KeyNumType)(KN_A | KN_CTRL_BIT), TestKeys, is_shift, TestInfo, TEST_COUNT) == HOTKEY_NONE);
    CHECK(Find_Hotkey((KeyNumType)(KN_A | KN_ALT_BIT), TestKeys, is_shift, TestInfo, TEST_COUNT) == HOTKEY_NONE);
    CHECK(Find_Hotkey((KeyNumType)(KN_A | KN_RLSE_BIT), TestKeys, is_shift, TestInfo, TEST_COUNT) == HOTKEY_NONE);
    CHECK(Find_Hotkey((KeyNumType)(KN_A | KN_SHIFT_BIT | KN_RLSE_BIT), TestKeys, is_shift, TestInfo, TEST_COUNT)
          == HOTKEY_NONE);
    CHECK(Find_Hotkey((KeyNumType)(KN_A | WWKEY_BTN_BIT), TestKeys, is_shift, TestInfo, TEST_COUNT) == HOTKEY_NONE);
    CHECK(Find_Hotkey((KeyNumType)(KN_LMOUSE | WWKEY_BTN_BIT), TestKeys, is_shift, TestInfo, TEST_COUNT)
          == HOTKEY_NONE);
    CHECK(Find_Hotkey((KeyNumType)(KN_A | KN_CTRL_BIT | KN_SHIFT_BIT), TestKeys, is_shift, TestInfo, TEST_COUNT)
          == HOTKEY_NONE);
    CHECK(!is_shift);

    /*
    ** KN_NONE bindings never match.
    */
    CHECK(Find_Hotkey(KN_NONE, TestKeys, is_shift, TestInfo, TEST_COUNT) == HOTKEY_NONE);
    CHECK(Find_Hotkey((KeyNumType)WWKEY_VK_BIT, TestKeys, is_shift, TestInfo, TEST_COUNT) == HOTKEY_NONE);
    CHECK(Find_Hotkey((KeyNumType)KN_SHIFT_BIT, TestKeys, is_shift, TestInfo, TEST_COUNT) == HOTKEY_NONE);
    CHECK(Find_Hotkey((KeyNumType)(KN_NONE | KN_SHIFT_BIT), TestKeys, is_shift, TestInfo, TEST_COUNT) == HOTKEY_NONE);
    CHECK(!is_shift);

    /*
    ** The Shift variant is only for rows that allow it, and only without an exact match.
    */
    CHECK(Find_Hotkey((KeyNumType)(KN_B | KN_SHIFT_BIT), TestKeys, is_shift, TestInfo, TEST_COUNT) == HOTKEY_NONE);
    CHECK(!is_shift);
    CHECK(Find_Hotkey(KN_C, TestKeys, is_shift, TestInfo, TEST_COUNT) == TEST_C);
    CHECK(!is_shift);
    CHECK(Find_Hotkey((KeyNumType)(KN_C | KN_SHIFT_BIT), TestKeys, is_shift, TestInfo, TEST_COUNT) == TEST_C);
    CHECK(is_shift);
    CHECK(Find_Hotkey((KeyNumType)(KN_C | KN_SHIFT_BIT | WWKEY_VK_BIT), TestKeys, is_shift, TestInfo, TEST_COUNT)
          == TEST_C);
    CHECK(is_shift);
    CHECK(Find_Hotkey((KeyNumType)(KN_A | KN_SHIFT_BIT), TestKeys, is_shift, TestInfo, TEST_COUNT) == TEST_SHIFT_A);
    CHECK(!is_shift);
}

static void Test_Release()
{
    CHECK(Is_Hotkey_Release((KeyNumType)(KN_A | KN_RLSE_BIT), KN_A));
    CHECK(Is_Hotkey_Release((KeyNumType)(KN_A | KN_RLSE_BIT | KN_SHIFT_BIT | KN_CTRL_BIT | KN_ALT_BIT | WWKEY_VK_BIT),
                            KN_A));
    CHECK(Is_Hotkey_Release((KeyNumType)(KN_A | KN_RLSE_BIT), (KeyNumType)(KN_A | KN_SHIFT_BIT)));
    CHECK(!Is_Hotkey_Release(KN_A, KN_A));
    CHECK(!Is_Hotkey_Release((KeyNumType)(KN_B | KN_RLSE_BIT), KN_A));
    CHECK(!Is_Hotkey_Release((KeyNumType)(KN_A | KN_RLSE_BIT), KN_NONE));
    CHECK(!Is_Hotkey_Release((KeyNumType)KN_RLSE_BIT, KN_NONE));
}

static void Test_Repeat()
{
    HotkeyRepeatClass repeat;
    CHECK(!repeat.Is_Repeat(KN_A, 0));
    CHECK(repeat.Is_Repeat(KN_A, 1));
    CHECK(repeat.Is_Repeat((KeyNumType)(KN_A | WWKEY_VK_BIT), 20));
    CHECK(repeat.Is_Repeat((KeyNumType)(KN_A | KN_CTRL_BIT | KN_SHIFT_BIT), 40));

    /*
    ** A release ends a hold, also when it has modifiers. A release of another key and a mouse
    ** button leave the state alone.
    */
    CHECK(!repeat.Is_Repeat((KeyNumType)(KN_A | KN_RLSE_BIT | WWKEY_VK_BIT), 50));
    CHECK(!repeat.Is_Repeat(KN_A, 60));
    CHECK(repeat.Is_Repeat(KN_A, 61));

    HotkeyRepeatClass other;
    CHECK(!other.Is_Repeat(KN_A, 0));
    CHECK(!other.Is_Repeat((KeyNumType)(KN_B | KN_RLSE_BIT), 1));
    CHECK(other.Is_Repeat(KN_A, 2));
    CHECK(!other.Is_Repeat((KeyNumType)(KN_LMOUSE | WWKEY_BTN_BIT), 3));
    CHECK(other.Is_Repeat(KN_A, 4));
    CHECK(!other.Is_Repeat((KeyNumType)(KN_LMOUSE | KN_RLSE_BIT | WWKEY_BTN_BIT), 5));
    CHECK(other.Is_Repeat(KN_A, 6));
    CHECK(!other.Is_Repeat(KN_NONE, 7));
    CHECK(other.Is_Repeat(KN_A, 8));

    /*
    ** A press of another key becomes the previous press.
    */
    HotkeyRepeatClass changed;
    CHECK(!changed.Is_Repeat(KN_A, 0));
    CHECK(!changed.Is_Repeat(KN_B, 1));
    CHECK(!changed.Is_Repeat(KN_A, 2));
    CHECK(changed.Is_Repeat(KN_A, 3));

    /*
    ** The time limit, and a repeat refreshes it.
    */
    HotkeyRepeatClass limit;
    CHECK(!limit.Is_Repeat(KN_A, 0));
    CHECK(limit.Is_Repeat(KN_A, 1100));
    CHECK(limit.Is_Repeat(KN_A, 2200));
    CHECK(!limit.Is_Repeat(KN_A, 3301));

    HotkeyRepeatClass late;
    CHECK(!late.Is_Repeat(KN_A, 0));
    CHECK(!late.Is_Repeat(KN_A, 1101));
    CHECK(late.Is_Repeat(KN_A, 1102));

    /*
    ** Unsigned subtraction works when the clock wraps around.
    */
    HotkeyRepeatClass wrap;
    unsigned const start = 0xFFFFFF00u;
    CHECK(!wrap.Is_Repeat(KN_A, start));
    CHECK(wrap.Is_Repeat(KN_A, start + 1000));
    CHECK(wrap.Is_Repeat(KN_A, start + 2000));
    CHECK(!wrap.Is_Repeat(KN_A, start + 3101));
}

int main()
{
    Test_Table();
    Test_Find_Hotkey();
    Test_Release();
    Test_Repeat();
    if (Errors == 0) {
        printf("All hotkey lookup tests passed\n");
    }
    return Errors != 0;
}