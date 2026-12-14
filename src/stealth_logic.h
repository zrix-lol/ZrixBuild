// Host-checked logic for the stealth layer: the path list that the game's file checks must not see.
// No iOS, no ObjC: this header is included by anticheat.mm and by tests/stealth_test.cpp.
#pragma once
#include <cstddef>
#include <string>
#include <vector>
#include "obfus.h"

namespace ac {

inline char LowerAscii(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

// Case-insensitive substring search over bytes. No allocation: this runs inside access/stat/fopen hooks.
inline bool ContainsNoCase(const char* hay, const char* needle) {
    if (!hay || !needle || !*needle) return false;
    for (; *hay; ++hay) {
        const char* a = hay;
        const char* b = needle;
        while (*a && *b && LowerAscii(*a) == LowerAscii(*b)) { ++a; ++b; }
        if (!*b) return true;
    }
    return false;
}

// Paths a jailbreak-aware check looks for. Lowercase. The app's own files (Documents/...) are not here,
// because the same hooks also carry our own file I/O. OBF()-encoded (src/obfus.h) and decoded once on first
// use, so this exact evasion list does not sit in the shipped dylib's rodata as plain `strings` output.
inline const std::vector<std::string>& BlacklistPatterns() {
    static const std::vector<std::string> kPatterns = {
        OBF("cydia"), OBF("sileo"), OBF("zbra"), OBF("gameguardian"), OBF("igamegod"), OBF("flex3"), OBF("filza"), OBF("trollstore"),
        OBF("dopamine"), OBF("ellekit"), OBF("substitute"), OBF("libhooker"), OBF("var/jb"), OBF("frida"), OBF("objection"),
        OBF("substrate"), OBF("cycript"), OBF("reveal"), OBF("appsync"),
    };
    return kPatterns;
}

inline bool PathBlacklisted(const char* path) {
    if (!path || !*path) return false;
    for (const std::string& pat : BlacklistPatterns())
        if (ContainsNoCase(path, pat.c_str())) return true;
    return false;
}

} // namespace ac
