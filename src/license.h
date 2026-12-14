// Pure license rules: reply parsing, checks and the unlock timer. No network, crypto, iOS or ImGui calls.
#pragma once
#include <cstdint>
#include <string>

namespace lic {

inline constexpr int64_t kRecheckSec = 1800;      // ask the server again this often while unlocked
inline constexpr int64_t kGraceSec = 6 * 3600 - kRecheckSec;  // server unreachable: lock 6 h after the last good check (never past expiry)
inline constexpr int64_t kRetrySec = 120;         // pause between retries after a network failure
inline constexpr size_t  kMaxKeyChars = 64;

// Same normalisation as the server: no spaces, upper case. Anything but letters, digits and '-' makes the key empty.
inline std::string NormalizeKey(const std::string& in) {
    std::string out;
    for (char c : in) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-') || out.size() >= kMaxKeyChars) return {};
        out.push_back(c);
    }
    return out.size() >= 8 ? out : std::string();
}

struct Reply {
    std::string status, keyHash, device, nonce;
    int64_t expires = 0, time = 0;
};

// Strict: the magic line, then exactly these six fields in this order, each ended by '\n'.
inline bool ParsePayload(const std::string& text, Reply& r) {
    size_t pos = 0;
    auto line = [&](std::string& out) {
        const size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) return false;
        out = text.substr(pos, nl - pos);
        pos = nl + 1;
        return true;
    };
    auto field = [&](const char* name, std::string& out) {
        std::string l;
        const std::string prefix = std::string(name) + "=";
        if (!line(l) || l.compare(0, prefix.size(), prefix) != 0) return false;
        out = l.substr(prefix.size());
        return true;
    };
    auto number = [](const std::string& s, int64_t& v) {
        if (s.empty() || s.size() > 12) return false;
        v = 0;
        for (char c : s) { if (c < '0' || c > '9') return false; v = v * 10 + (c - '0'); }
        return true;
    };
    std::string magic, e, t;
    r = Reply{};
    return line(magic) && magic == "REZLIC1" && field("status", r.status) && field("key", r.keyHash) && field("device", r.device) &&
           field("nonce", r.nonce) && field("expires", e) && field("time", t) && pos == text.size() && number(e, r.expires) && number(t, r.time);
}

// The text signed for the build data that follows a granted login: tied to this request, so data cannot be swapped or replayed.
inline std::string OffsetsSignedText(const std::string& nonce, const std::string& device, const std::string& data) {
    return "REZOFF1\n" + nonce + "\n" + device + "\n" + data;
}

// For a reply whose SIGNATURE IS ALREADY VERIFIED. Mismatch = not an answer to this request: ignore it.
// Busy = "too many attempts from your address": says nothing about this key, so it must not revoke a working license.
enum class Verdict { Granted, Denied, Mismatch, Busy };

inline Verdict Judge(const Reply& r, const std::string& keyHash, const std::string& device, const std::string& nonce) {
    if (nonce.empty() || r.nonce != nonce || r.keyHash != keyHash || r.device != device) return Verdict::Mismatch;
    if (r.status == "ok" && r.expires > r.time) return Verdict::Granted;
    if (r.status == "rate") return Verdict::Busy;
    return Verdict::Denied;
}

inline const char* DenyText(const std::string& status) {
    if (status == "invalid") return "Key not found";
    if (status == "disabled") return "Key is disabled";
    if (status == "device") return "Key is used on another device";
    if (status == "expired" || status == "ok") return "Key has expired";
    if (status == "rate") return "Too many attempts. Wait 10 minutes";
    return "Server refused the key";
}

// `now` is seconds from a monotonic clock that keeps running during sleep, so changing the phone's date does nothing.
class Session {
public:
    void Grant(int64_t secondsLeft, int64_t now) {
        active_ = secondsLeft > 0;
        endsAt_ = now + secondsLeft;
        lastOk_ = now;
        nextCheck_ = now + kRecheckSec;
    }
    void NetworkFailed(int64_t now) { nextCheck_ = now + kRetrySec; }
    void Revoke() { active_ = false; }
    bool Unlocked(int64_t now) const { return active_ && now < endsAt_ && now < lastOk_ + kRecheckSec + kGraceSec; }
    bool CheckDue(int64_t now) const { return active_ && now >= nextCheck_; }
    int64_t SecondsLeft(int64_t now) const { return active_ && endsAt_ > now ? endsAt_ - now : 0; }

private:
    bool active_ = false;
    int64_t endsAt_ = 0, lastOk_ = 0, nextCheck_ = 0;
};

inline std::string FormatTimeLeft(int64_t s) {
    if (s > 3650LL * 86400) return "Lifetime";
    if (s >= 86400) return std::to_string(s / 86400) + " d " + std::to_string(s % 86400 / 3600) + " h left";
    return std::to_string(s / 3600) + " h " + std::to_string(s % 3600 / 60) + " min left";
}

} // namespace lic
