// Read-only look at the game's resource files for the Skins page. Pure C++ (no iOS, no ImGui). Nothing here ever writes to a game file.
// UnityFS container: public Unity format; checked on PC against UnityPy with Unity 2019.4.33f1 Android bundles. iOS bundles are UNVERIFIED.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <system_error>
#include <vector>
#include "lzma1.h"

namespace skins {

namespace fs = std::filesystem;

inline constexpr size_t kMaxBundleFile = 48u << 20, kMaxUnpacked = 96u << 20, kMaxEntries = 300000;
inline constexpr int kMaxInspect = 80;

// LZ4 block format. True only when exactly dstLen bytes come out of exactly srcLen bytes.
inline bool Lz4Decode(const uint8_t* src, size_t srcLen, uint8_t* dst, size_t dstLen) {
    size_t i = 0, o = 0;
    auto extend = [&](size_t& n) {
        if (n != 15) return true;
        uint8_t b;
        do { if (i >= srcLen) return false; b = src[i++]; n += b; } while (b == 255);
        return true;
    };
    while (i < srcLen) {
        const uint8_t token = src[i++];
        size_t lit = token >> 4;
        if (!extend(lit) || lit > srcLen - i || lit > dstLen - o) return false;
        std::memcpy(dst + o, src + i, lit);
        i += lit; o += lit;
        if (i == srcLen) break;                       // the last sequence has literals only
        if (srcLen - i < 2) return false;
        const size_t offset = src[i] | (static_cast<size_t>(src[i + 1]) << 8);
        i += 2;
        size_t len = token & 15;
        if (!extend(len)) return false;
        len += 4;
        if (offset == 0 || offset > o || len > dstLen - o) return false;
        for (size_t k = 0; k < len; ++k, ++o) dst[o] = dst[o - offset];
    }
    return o == dstLen;
}

struct BundleInfo {
    std::string error;                 // empty = read
    std::string unity;                 // e.g. 2019.4.33f1
    int platform = -1;                 // Unity BuildTarget: 9 iOS, 13 Android
    std::vector<std::string> names;    // distinct "assets/....prefab|.unity3d" strings stored inside
};
inline const char* PlatformName(int p) { return p == 9 ? "iOS" : (p == 13 ? "Android" : "other"); }

namespace detail {
struct Reader {
    const uint8_t* p; size_t n, at = 0; bool ok = true;
    uint64_t Be(int bytes) {
        if (!ok || static_cast<size_t>(bytes) > n - at) { ok = false; return 0; }
        uint64_t v = 0;
        for (int k = 0; k < bytes; ++k) v = (v << 8) | p[at++];
        return v;
    }
    std::string CStr() {
        std::string s;
        while (ok) { if (at >= n || s.size() > 256) { ok = false; break; } const char c = static_cast<char>(p[at++]); if (!c) break; s.push_back(c); }
        return s;
    }
    void Align16() { const size_t a = (at + 15) & ~static_cast<size_t>(15); if (a > n) ok = false; else at = a; }
};
inline bool Unpack(int method, const uint8_t* src, size_t srcLen, uint8_t* dst, size_t dstLen) {
    if (method == 0) { if (srcLen != dstLen) return false; std::memcpy(dst, src, dstLen); return true; }
    if (method == 2 || method == 3) return Lz4Decode(src, srcLen, dst, dstLen);
    if (method == 1) return lzma::Decode(src, srcLen, dst, dstLen);
    return false;
}
// length-prefixed (uint32 little endian) asset paths
inline void CollectNames(const std::vector<uint8_t>& d, std::vector<std::string>& out) {
    for (size_t i = 4; i + 7 <= d.size() && out.size() < 24; ++i) {
        if (std::memcmp(d.data() + i, "assets/", 7) != 0) continue;
        uint32_t len = 0;
        for (int k = 0; k < 4; ++k) len |= static_cast<uint32_t>(d[i - 4 + k]) << (8 * k);
        if (len < 8 || len > 256 || len > d.size() - i) continue;
        const std::string s(reinterpret_cast<const char*>(d.data() + i), len);
        if (!std::all_of(s.begin(), s.end(), [](char c) { return c >= 32 && c < 127; })) continue;
        auto ends = [&](const char* e) { const size_t m = std::strlen(e); return s.size() >= m && s.compare(s.size() - m, m, e) == 0; };
        if ((ends(".prefab") || ends(".unity3d")) && std::find(out.begin(), out.end(), s) == out.end()) out.push_back(s);
    }
}
} // namespace detail

inline BundleInfo ReadBundle(const std::vector<uint8_t>& file) {
    BundleInfo info;
    auto fail = [&](const std::string& why) { info.error = why; return info; };
    detail::Reader r{file.data(), file.size()};
    if (file.size() < 8 || std::memcmp(file.data(), "UnityFS", 8) != 0) {
        char b[64] = "not UnityFS, first bytes:";
        std::string s = b;
        for (size_t k = 0; k < std::min<size_t>(file.size(), 12); ++k) { std::snprintf(b, sizeof b, " %02x", file[k]); s += b; }
        return fail(s);
    }
    r.at = 8;
    const uint32_t format = static_cast<uint32_t>(r.Be(4));
    r.CStr(); info.unity = r.CStr();
    r.Be(8);
    const size_t packedInfo = r.Be(4), plainInfo = r.Be(4);
    const uint32_t flags = static_cast<uint32_t>(r.Be(4));
    if (!r.ok || format < 6 || format > 8) return fail("unsupported UnityFS header");
    if (format >= 7) r.Align16();
    if (!r.ok || packedInfo > file.size() - r.at || plainInfo > (4u << 20) || packedInfo > file.size()) return fail("block table out of range");
    const size_t infoAt = (flags & 0x80) ? file.size() - packedInfo : r.at;
    std::vector<uint8_t> table(plainInfo);
    if (!detail::Unpack(flags & 0x3F, file.data() + infoAt, packedInfo, table.data(), plainInfo))
        return fail("cannot unpack the block table (flags " + std::to_string(flags) + ")");
    if (!(flags & 0x80)) r.at += packedInfo;
    if (flags & 0x200) r.Align16();
    detail::Reader t{table.data(), table.size()};
    t.at = 16;
    if (table.size() < 20) return fail("block table too short");
    const uint32_t blocks = static_cast<uint32_t>(t.Be(4));
    if (!t.ok || blocks == 0 || blocks > 65536) return fail("bad block count");
    std::vector<uint8_t> data;
    for (uint32_t b = 0; b < blocks; ++b) {
        const size_t plain = t.Be(4), packed = t.Be(4);
        const int method = static_cast<int>(t.Be(2)) & 0x3F;
        if (!t.ok || !r.ok || packed > file.size() - r.at || plain > kMaxUnpacked - data.size()) return fail("data block out of range");
        const size_t old = data.size();
        data.resize(old + plain);
        if (!detail::Unpack(method, file.data() + r.at, packed, data.data() + old, plain))
            return fail("cannot unpack a data block (compression " + std::to_string(method) + ")");
        r.at += packed;
    }
    const uint32_t nodes = static_cast<uint32_t>(t.Be(4));
    if (!t.ok || nodes == 0 || nodes > 64) return fail("bad node count");
    const uint64_t off = t.Be(8), size = t.Be(8);
    if (!t.ok || off > data.size() || size > data.size() - off || size < 64) return fail("first node out of range");
    // SerializedFile header: 4 big-endian words, endian byte + 3 reserved; version >= 22 adds 28 bytes
    detail::Reader s{data.data() + off, static_cast<size_t>(size)};
    s.Be(4); s.Be(4);
    const uint32_t version = static_cast<uint32_t>(s.Be(4));
    s.Be(4);
    const bool big = s.Be(1) != 0;
    s.Be(3);
    if (version >= 22) { s.Be(4); s.Be(8); s.Be(8); s.Be(8); }
    s.CStr();
    const uint32_t raw = static_cast<uint32_t>(s.Be(4));
    if (s.ok) info.platform = static_cast<int>(big ? raw : ((raw >> 24) | ((raw >> 8) & 0xFF00) | ((raw << 8) & 0xFF0000) | (raw << 24)));
    detail::CollectNames(data, info.names);
    return info;
}

inline bool ReadWholeFile(const fs::path& p, std::vector<uint8_t>& out, size_t limit) {
    std::error_code ec;
    const auto n = fs::file_size(p, ec);
    if (ec || n > limit) return false;
    FILE* f = std::fopen(p.c_str(), "rb");
    if (!f) return false;
    out.resize(static_cast<size_t>(n));
    const bool ok = n == 0 || std::fread(out.data(), 1, out.size(), f) == out.size();
    std::fclose(f);
    return ok;
}

// "hero_fanny_skin08_high_add.unity3d" -> "fanny"; "" when the name is not of that shape.
inline std::string HeroCode(const std::string& name) {
    std::string n = name;
    std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (n.rfind("hero_", 0) != 0 || n.size() < 14 || n.compare(n.size() - 8, 8, ".unity3d") != 0) return "";
    const size_t end = n.find_first_of("_.", 5);
    const std::string code = n.substr(5, end - 5);
    return std::all_of(code.begin(), code.end(), [](unsigned char c) { return std::isalnum(c); }) ? code : "";
}

struct FileEntry { std::string path; uint64_t size = 0; };   // path relative to the assets folder
// [USER] the folders on the user's iPhone, relative to Documents/dragon2017/assets
inline constexpr const char* kSkinFolders[] = {"Art/ios", "Audio/ios", "UI/ios"};
inline constexpr int kFolderCount = 3;

// Group of one hero_<code>*.unity3d: "skin08" for hero_x_skin08[_high][_add]..., "default" for hero_x / hero_x_high,
// otherwise the rest of the name. Which skin a number is (e.g. Lightborn) is NOT known from the name.
inline std::string SkinKey(const std::string& name) {
    std::string n = name;
    std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const std::string code = HeroCode(n);
    if (code.empty()) return "";
    std::string rest = n.substr(5 + code.size(), n.size() - 5 - code.size() - 8);
    if (rest.rfind("_skin", 0) == 0) {
        size_t e = 5;
        while (e < rest.size() && std::isdigit(static_cast<unsigned char>(rest[e]))) ++e;
        if (e > 5) return rest.substr(1, e - 1);
    }
    for (bool cut = true; cut;) {
        cut = false;
        for (const char* tail : {"_add", "_high", "_shadow"}) {
            const size_t m = std::strlen(tail);
            if (rest.size() >= m && rest.compare(rest.size() - m, m, tail) == 0) { rest.resize(rest.size() - m); cut = true; }
        }
    }
    return rest.empty() ? "default" : rest.substr(1);
}

using SkinMap = std::map<std::string, std::vector<FileEntry>>;   // skin key -> files

struct Index {
    bool done = false;
    std::string root, problem;
    size_t files = 0, folderFiles[kFolderCount] = {};
    bool truncated = false;
    std::vector<std::string> documents;                       // top level of Documents
    std::map<std::string, SkinMap> heroes;                    // hero code -> its skins (from Art/ios)
    std::vector<FileEntry> all;                               // every file of the three folders
};

inline Index Scan(const std::string& documentsDir) {
    Index x;
    x.done = true;
    std::error_code ec;
    for (fs::directory_iterator it(documentsDir, ec), end; !ec && it != end && x.documents.size() < 80; it.increment(ec))
        x.documents.push_back(it->path().filename().string() + (it->is_directory(ec) ? "/" : ""));
    const fs::path root = fs::path(documentsDir) / "dragon2017" / "assets";
    x.root = root.string();
    const std::string prefix = root.string() + "/";
    for (int f = 0; f < kFolderCount; ++f) {
        const fs::path dir = root / kSkinFolders[f];
        std::error_code de;
        if (!fs::is_directory(dir, de)) { x.problem += std::string(x.problem.empty() ? "" : "; ") + "missing folder " + kSkinFolders[f]; continue; }
        fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, de), end;
        for (; !de && it != end; it.increment(de)) {
            std::error_code fe;
            if (!it->is_regular_file(fe)) continue;
            if (x.files >= kMaxEntries) { x.truncated = true; break; }
            ++x.files; ++x.folderFiles[f];
            const std::string full = it->path().string();
            FileEntry e;
            e.path = full.compare(0, prefix.size(), prefix) == 0 ? full.substr(prefix.size()) : full;
            const auto sz = it->file_size(fe);
            e.size = fe ? 0 : static_cast<uint64_t>(sz);
            const std::string name = it->path().filename().string();
            const std::string code = f == 0 ? HeroCode(name) : std::string();
            if (!code.empty()) x.heroes[code][SkinKey(name)].push_back(e);
            x.all.push_back(std::move(e));
        }
        if (de) x.problem += std::string(x.problem.empty() ? "" : "; ") + kSkinFolders[f] + " scan stopped: " + de.message();
    }
    auto byPath = [](const FileEntry& a, const FileEntry& b) { return a.path < b.path; };
    std::sort(x.all.begin(), x.all.end(), byPath);
    for (auto& h : x.heroes) for (auto& k : h.second) std::sort(k.second.begin(), k.second.end(), byPath);
    return x;
}

// A selected skin is stored as "hero/key".
inline std::string SkinId(const std::string& hero, const std::string& key) { return hero + "/" + key; }

inline std::string DescribeFile(const std::string& root, const FileEntry& e) {
    char b[64];
    std::snprintf(b, sizeof b, "  (%llu bytes)\n", static_cast<unsigned long long>(e.size));
    std::string out = e.path + b;
    std::vector<uint8_t> bytes;
    if (!ReadWholeFile(fs::path(root) / e.path, bytes, kMaxBundleFile)) return out + "    cannot read (or larger than the limit)\n";
    const BundleInfo i = ReadBundle(bytes);
    if (!i.error.empty()) return out + "    " + i.error + "\n";
    out += "    platform " + std::string(PlatformName(i.platform)) + " (" + std::to_string(i.platform) + "), unity " + i.unity + "\n";
    for (const std::string& n : i.names) out += "    " + n + "\n";
    return out;
}

inline std::string Header(const Index& x) {
    std::string r = "REZ - EXPLOIT skin log (read only)\nassets: " + x.root + "\n";
    if (!x.problem.empty()) r += "problem: " + x.problem + "\n";
    for (int f = 0; f < kFolderCount; ++f) r += std::string(kSkinFolders[f]) + ": " + std::to_string(x.folderFiles[f]) + " files\n";
    r += "hero codes: " + std::to_string(x.heroes.size()) + (x.truncated ? " (file list truncated)" : "") + "\n";
    return r;
}

inline std::string Overview(const Index& x) {
    std::string r = Header(x) + "\n== Documents ==\n";
    for (const std::string& d : x.documents) r += d + "\n";
    r += "\n== heroes: skins ==\n";
    for (const auto& h : x.heroes) {
        r += h.first + ":";
        for (const auto& k : h.second) r += " " + k.first + "(" + std::to_string(k.second.size()) + ")";
        r += "\n";
    }
    return r;
}

// Every file of the three folders with its size.
inline std::string FileList(const Index& x) {
    std::string r = Header(x) + "\n";
    for (const FileEntry& e : x.all) r += e.path + "  " + std::to_string(e.size) + "\n";
    return r;
}

// Log of the selected skins. Every selected file is listed; the inner names are read for the first kMaxInspect files only.
inline std::string Report(const Index& x, const std::set<std::string>& selected) {
    if (selected.empty()) return Overview(x);
    std::string r = Header(x) + "selected skins: " + std::to_string(selected.size()) + "\n";
    int read = 0;
    size_t notRead = 0;
    std::set<std::string> codes;
    for (const auto& h : x.heroes)
        for (const auto& k : h.second) {
            if (!selected.count(SkinId(h.first, k.first))) continue;
            codes.insert(h.first);
            r += "\n== " + SkinId(h.first, k.first) + " ==\n";
            for (const FileEntry& e : k.second) {
                if (read < kMaxInspect) { r += DescribeFile(x.root, e); ++read; }
                else { r += e.path + "  (" + std::to_string(e.size) + " bytes)\n"; ++notRead; }
            }
        }
    if (notRead) r += "\ninner names not read for " + std::to_string(notRead) + " files (limit " + std::to_string(kMaxInspect) + "): select fewer skins to read them\n";
    r += "\n== other files named like the selected heroes ==\n";
    size_t other = 0;
    for (const FileEntry& e : x.all) {
        const std::string name = e.path.substr(e.path.rfind('/') + 1);
        if (e.path.rfind("Art/", 0) == 0 && !HeroCode(name).empty()) continue;
        std::string low = name;
        std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        // whole name tokens only: "_", "." and digits separate ("sun" must not match "sunset")
        bool hit = false;
        std::string token;
        for (size_t i = 0; i <= low.size() && !hit; ++i) {
            if (i < low.size() && std::isalpha(static_cast<unsigned char>(low[i]))) { token.push_back(low[i]); continue; }
            hit = !token.empty() && codes.count(token) != 0;
            token.clear();
        }
        if (!hit) continue;
        r += e.path + "  " + std::to_string(e.size) + "\n";
        ++other;
    }
    if (!other) r += "none (audio and UI files may use numbers: see Documents/rez_skin_files.txt)\n";
    return r;
}

// The key of the basic skin, the replacement target: hero_<code>_skin[_high|_shadow_high][_add].unity3d
inline constexpr const char* kBasicKey = "skin";
inline bool IsNumberedKey(const std::string& k) {
    return k.size() > 4 && k.compare(0, 4, "skin") == 0 && std::all_of(k.begin() + 4, k.end(), [](unsigned char c) { return std::isdigit(c); });
}

struct MenuHero {
    std::string code;
    std::vector<std::pair<std::string, int>> skins;   // numbered skins only: key, file count
    std::vector<std::string> basic;                   // file names that a skin would replace
};

// What the menu lists: codes that have a basic skin AND at least one numbered skin. Structural rule from the user's file list; it is not
// the game's hero table, so the count can differ from the number of heroes.
inline std::vector<MenuHero> MenuHeroes(const Index& x) {
    std::vector<MenuHero> out;
    for (const auto& h : x.heroes) {
        const auto base = h.second.find(kBasicKey);
        if (base == h.second.end()) continue;
        MenuHero m;
        m.code = h.first;
        for (const auto& k : h.second) if (IsNumberedKey(k.first)) m.skins.emplace_back(k.first, static_cast<int>(k.second.size()));
        if (m.skins.empty()) continue;
        // numeric order: skin9 < skin10 < skin100
        std::sort(m.skins.begin(), m.skins.end(), [](const auto& a, const auto& b) { return a.first.size() != b.first.size() ? a.first.size() < b.first.size() : a.first < b.first; });
        for (const FileEntry& e : base->second) m.basic.push_back(e.path.substr(e.path.rfind('/') + 1));
        out.push_back(std::move(m));
    }
    return out;
}

// What the Skins page shows. Owned and updated on the main thread; the work runs elsewhere.
struct View {
    bool busy = false, scanned = false;
    std::string status = "Not scanned yet";
    std::vector<MenuHero> heroes;
    std::string report;
};

} // namespace skins
