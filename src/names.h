// Pure logic for hero / spell display names: text sanitising and a bounded, rate-limited cache. No game or iOS types.
#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include "offsets.h"

namespace esp {

enum class NameKind : uint8_t { Hero = 0, Spell = 1, Monster = 2 };

enum class NameCheck { Ok, Empty, Unrenderable };

// Turns raw game text into something the overlay can draw:
//  - UTF-8 is validated; control characters are dropped; surrounding spaces are trimmed;
//  - only code points <= U+00FF are accepted, because the embedded fonts only carry Basic Latin + Latin-1
//    (a Khmer/Thai/Chinese name would draw as '?', so it is reported as Unrenderable and the caller keeps the numeric id);
//  - at most `maxChars` characters are kept.
inline NameCheck SanitizeName(const std::string& raw, std::string& out, size_t maxChars = 24) {
    out.clear();
    std::string tmp;
    size_t chars = 0;
    for (size_t i = 0; i < raw.size();) {
        const uint8_t c = static_cast<uint8_t>(raw[i]);
        uint32_t cp = 0;
        size_t len = 1;
        if (c < 0x80) cp = c;
        else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; len = 2; }
        else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; len = 3; }
        else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; len = 4; }
        else return NameCheck::Unrenderable;  // stray continuation byte
        if (i + len > raw.size()) return NameCheck::Unrenderable;
        for (size_t k = 1; k < len; ++k) {
            const uint8_t cc = static_cast<uint8_t>(raw[i + k]);
            if ((cc & 0xC0) != 0x80) return NameCheck::Unrenderable;
            cp = (cp << 6) | (cc & 0x3F);
        }
        i += len;
        if (cp == 0) break;                                   // embedded terminator
        if (cp < 0x20 || (cp >= 0x7F && cp <= 0x9F)) continue;  // control characters
        if (cp > 0xFF) return NameCheck::Unrenderable;
        if (chars >= maxChars) break;
        if (cp < 0x80) tmp.push_back(static_cast<char>(cp));
        else { tmp.push_back(static_cast<char>(0xC0 | (cp >> 6))); tmp.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
        ++chars;
    }
    const size_t a = tmp.find_first_not_of(' ');
    if (a == std::string::npos) return NameCheck::Empty;
    const size_t b = tmp.find_last_not_of(' ');
    out = tmp.substr(a, b - a + 1);
    return NameCheck::Ok;
}

struct NameStats {
    uint32_t resolved = 0;      // names currently cached as usable
    uint32_t failed = 0;        // ids given up on (retries exhausted or unrenderable)
    uint32_t unrenderable = 0;  // subset of failed: text exists but the fonts cannot draw it
    uint32_t calls = 0;         // resolver invocations so far
    std::string lastFailure;    // reason of the most recent failed attempt
};

// resolver: bool(NameKind kind, int32_t id, std::string& rawText, std::string& whyNot)
class NameCache {
public:
    static constexpr int      kMaxAttempts = 4;
    static constexpr uint32_t kRetryFrames = 180;   // wait between attempts for the same id (tables may still be loading)
    static constexpr size_t   kMaxEntries = 2048;

    // Call once per frame before any Get(): resets the per-frame lookup budget.
    void BeginFrame(int budget) { ++frame_; budget_ = budget; }

    // Cached usable name, or "" when unknown. Calls `resolve` at most once per call, never more than the frame budget allows.
    template <class Fn>
    const std::string& Get(NameKind kind, int32_t id, Fn&& resolve) {
        const uint64_t key = (static_cast<uint64_t>(kind) << 32) | static_cast<uint32_t>(id);
        auto it = map_.find(key);
        if (it != map_.end()) {
            Entry& e = it->second;
            if (e.state == State::Ok) return e.text;
            if (e.state == State::Failed) return Empty();
            if (frame_ - e.lastFrame < kRetryFrames) return Empty();
        }
        if (budget_ <= 0) return Empty();
        if (map_.size() >= kMaxEntries) { map_.clear(); stats_.resolved = stats_.failed = stats_.unrenderable = 0; }
        --budget_;
        Entry& e = map_[key];
        ++e.attempts;
        e.lastFrame = frame_;
        ++stats_.calls;
        std::string raw, why, clean;
        const bool got = resolve(kind, id, raw, why);
        if (got) {
            const NameCheck c = SanitizeName(raw, clean);
            if (c == NameCheck::Ok) { e.text = clean; e.state = State::Ok; ++stats_.resolved; return e.text; }
            if (c == NameCheck::Unrenderable) { e.state = State::Failed; ++stats_.failed; ++stats_.unrenderable; stats_.lastFailure = "name text is not Latin (font cannot draw it)"; return Empty(); }
            why = "empty name";
        }
        stats_.lastFailure = why;
        if (e.attempts >= kMaxAttempts) { e.state = State::Failed; ++stats_.failed; }
        return Empty();
    }

    const NameStats& Stats() const { return stats_; }
    void Clear() { map_.clear(); stats_ = NameStats{}; }

private:
    enum class State : uint8_t { Pending, Ok, Failed };
    struct Entry { std::string text; uint8_t attempts = 0; uint32_t lastFrame = 0; State state = State::Pending; };
    static const std::string& Empty() { static const std::string s; return s; }
    std::unordered_map<uint64_t, Entry> map_;
    NameStats stats_;
    uint32_t frame_ = 0;
    int budget_ = 0;
};

} // namespace esp
