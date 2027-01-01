#ifndef CHATFILTER_H
#define CHATFILTER_H

#include <cstddef>
#include <cstring>

/*
** Short chat phrases from CnCNet ra-patches chat-func.c. Every entry includes the
** trailing space that the game appends to a chat message when it is sent.
*/
static const char* const CHAT_SHORT_PHRASES[] = {
    "f ", "b ", "fb ", "fb? ", "front ", "back ", "base ", "home ", "help ", "chinook ", "cy ",
    "nook ", "heli ", "south ", "north ", "east ", "west ", "bottom ", "top ", "left ", "right ",
    "ally ", "a ", "yellow ", "blue ", "red ", "green ", "orange ", "grey ", "gray ", "teal ", "brown ",
    "go ", "gogo ", "attack ", "ally me ", "go south ", "go north ", "i tank ", "i build ", "you tank ",
    "you build ", "make tanks ", "make helis ", "tank ", "build ", "ref ", "refinery ", "ore ", "ore space ",
    "ref space ", "space ", "make depot ", "depot ", "v2 ", "make v2 ", "make cy ", "take cy ", "take depot ",
    "repair ", "engi ", "use engi ", "send cy ", "need cy ", "wait ", "spec ", "specs ", "n ", "s ", "apc ",
    "transport ", "make boats ", "boats ", "cruisers ", "gg ",
};

inline bool Chat_Equal_No_Case(const char* a, const char* b)
{
    while (*a != '\0' && *b != '\0') {
        char ca = *a;
        char cb = *b;
        if (ca >= 'A' && ca <= 'Z') {
            ca = (char)(ca + ('a' - 'A'));
        }
        if (cb >= 'A' && cb <= 'Z') {
            cb = (char)(cb + ('a' - 'A'));
        }
        if (ca != cb) {
            return false;
        }
        a++;
        b++;
    }
    return *a == *b;
}

/*
** Original IncomingMessageAllowed() matching: if the text starts with
** "(Allies):", skip exactly those 9 characters, then compare the rest
** case-insensitively with the whole entry, including its trailing space. The
** original leaves the space after the colon in place, so ally-prefixed messages
** do not match the list. A message without the trailing space does not match.
*/
inline bool Chat_Is_Original_Short_Phrase(const char* text)
{
    if (text == NULL) {
        return false;
    }
    if (std::strncmp(text, "(Allies):", 9) == 0) {
        text += 9;
    }
    for (std::size_t i = 0; i < sizeof(CHAT_SHORT_PHRASES) / sizeof(CHAT_SHORT_PHRASES[0]); i++) {
        if (Chat_Equal_No_Case(text, CHAT_SHORT_PHRASES[i])) {
            return true;
        }
    }
    return false;
}

/*
** Whether a message from a peer is allowed through. Full mute is kept unless the
** explicit opt-in is on, the sender is not defeated/spectating, and the text is
** an original short phrase.
*/
inline bool Chat_Ignored_Message_Allowed(bool isIgnored, bool allowShortPhrases, bool senderBlocked, const char* text)
{
    if (!isIgnored) {
        return true;
    }
    if (!allowShortPhrases || senderBlocked) {
        return false;
    }
    return Chat_Is_Original_Short_Phrase(text);
}

#endif
