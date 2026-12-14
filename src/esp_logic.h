// Pure logic: no iOS, no ImGui. Everything here can be checked on a host machine with a fake memory.
// Coordinate conventions: Unity world, left-handed, +Y up (ASSUMED for this game, see offsets.h).
// Screen: Camera.WorldToScreenPoint returns pixels with origin at the BOTTOM-left; the overlay uses TOP-left points.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
#include "offsets.h"

namespace esp {

struct Vec3 { float x = 0, y = 0, z = 0; };
struct Vec2 { float x = 0, y = 0; };

inline bool IsFinite(float v) { return std::isfinite(v); }
inline bool IsFinite(const Vec3& v) { return IsFinite(v.x) && IsFinite(v.y) && IsFinite(v.z); }
// Reject absurd coordinates (uninitialised/stale entities).
inline bool IsPlausibleWorld(const Vec3& v) {
    constexpr float kLimit = 1.0e6f;
    return IsFinite(v) && std::fabs(v.x) < kLimit && std::fabs(v.y) < kLimit && std::fabs(v.z) < kLimit;
}

// Userland heap pointer plausibility on arm64 iOS (16 KiB pages, 47-bit VA, 8-byte aligned objects).
inline bool IsPlausiblePtr(uint64_t p) {
    return p >= 0x100000000ull && p < 0x0000800000000000ull && (p & 7u) == 0;
}

// Same range as IsPlausiblePtr but without the alignment rule: for pointers to byte data such as const char*.
inline bool IsPlausibleAddr(uint64_t p) {
    return p >= 0x100000000ull && p < 0x0000800000000000ull;
}

// ---- Memory abstraction: R must provide bool Read(uint64_t addr, void* dst, size_t n) -------
template <class R, class T>
bool ReadValue(R& mem, uint64_t addr, T& out) { return mem.Read(addr, &out, sizeof(T)); }

template <class R>
bool ReadPtr(R& mem, uint64_t addr, uint64_t& out) {
    return ReadValue(mem, addr, out) && IsPlausiblePtr(out);
}

// Il2CppString -> UTF-8 (BMP only, surrogates replaced with '?'), bounded.
template <class R>
std::string ReadIl2CppString(R& mem, uint64_t strObj, uint32_t maxChars = 32) {
    std::string out;
    if (!IsPlausiblePtr(strObj)) return out;
    int32_t len = 0;
    if (!ReadValue(mem, strObj + cfg::kStringLength, len) || len <= 0 || len > 4096) return out;
    if (static_cast<uint32_t>(len) > maxChars) len = static_cast<int32_t>(maxChars);
    std::vector<uint16_t> w(static_cast<size_t>(len));
    if (!mem.Read(strObj + cfg::kStringChars, w.data(), w.size() * 2)) return {};
    for (uint16_t c : w) {
        if (c == 0) break;
        if (c < 0x80) out.push_back(static_cast<char>(c));
        else if (c < 0x800) { out.push_back(static_cast<char>(0xC0 | (c >> 6))); out.push_back(static_cast<char>(0x80 | (c & 0x3F))); }
        else if (c >= 0xD800 && c <= 0xDFFF) out.push_back('?');
        else { out.push_back(static_cast<char>(0xE0 | (c >> 12))); out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F))); out.push_back(static_cast<char>(0x80 | (c & 0x3F))); }
    }
    return out;
}

// Read the element pointers of a List<T> of reference types, bounds-checked.
template <class R>
bool ReadListPtrs(R& mem, uint64_t listObj, uint32_t maxCount, std::vector<uint64_t>& out) {
    out.clear();
    if (!IsPlausiblePtr(listObj)) return false;
    uint64_t items = 0; int32_t size = 0;
    if (!ReadPtr(mem, listObj + cfg::kListItems, items)) return false;
    if (!ReadValue(mem, listObj + cfg::kListSize, size) || size < 0 || static_cast<uint32_t>(size) > maxCount) return false;
    uint64_t cap = 0;
    if (!ReadValue(mem, items + cfg::kArrayMaxLen, cap) || cap < static_cast<uint64_t>(size) || cap > 0x10000) return false;
    out.resize(static_cast<size_t>(size));
    if (size == 0) return true;
    if (!mem.Read(items + cfg::kArrayData, out.data(), out.size() * sizeof(uint64_t))) { out.clear(); return false; }
    return true;
}

// ---- Dictionary<K,V> with 8-byte key and reference-type value (layout ASSUMED, see offsets.h) ----
struct DictEntry { uint64_t key = 0; uint64_t value = 0; };

// Returns the live entries (plausible value pointer). Bounded by count <= maxCount and count <= array capacity.
template <class R>
bool ReadDictEntries(R& mem, uint64_t dict, uint32_t maxCount, std::vector<DictEntry>& out) {
    out.clear();
    if (!IsPlausiblePtr(dict)) return false;
    uint64_t entries = 0; int32_t count = 0;
    if (!ReadPtr(mem, dict + cfg::kDictEntries, entries)) return false;
    if (!ReadValue(mem, dict + cfg::kDictCount, count) || count < 0 || static_cast<uint32_t>(count) > maxCount) return false;
    uint64_t cap = 0;
    if (!ReadValue(mem, entries + cfg::kArrayMaxLen, cap) || cap < static_cast<uint64_t>(count) || cap > 0x10000) return false;
    if (count == 0) return true;
    std::vector<uint8_t> raw(static_cast<size_t>(count) * cfg::kDictEntryStride);
    if (!mem.Read(entries + cfg::kArrayData, raw.data(), raw.size())) return false;
    for (int32_t i = 0; i < count; ++i) {
        const uint8_t* p = raw.data() + static_cast<size_t>(i) * cfg::kDictEntryStride;
        DictEntry e;
        std::memcpy(&e.key, p + cfg::kDictEntryKey, sizeof e.key);
        std::memcpy(&e.value, p + cfg::kDictEntryValue, sizeof e.value);
        if (IsPlausiblePtr(e.value)) out.push_back(e);
    }
    return true;
}

// ---- Cooldowns (ShowEntity -> ShowCoolDownComp -> _dicCD) ---------------------------------------
struct Cooldown {
    int32_t  spellId = 0;
    uint32_t startTime = 0, coolTime = 0, originalMax = 0;  // game frame-clock units (milliseconds INFERRED)
    uint32_t remaining = 0;                                  // max(0, start + coolTime - now), same units
};

struct CooldownStats { uint32_t layoutRejected = 0, clockRejected = 0; bool compMissing = false; };

// Keeps only entries whose dictionary key equals the value's own iSpellID (proves the assumed Dictionary layout) and whose
// remaining time is plausible against the frame clock.
template <class R>
bool ReadCooldowns(R& mem, uint64_t entity, uint32_t nowTime, std::vector<Cooldown>& out, CooldownStats& st) {
    out.clear();
    uint64_t comp = 0, dict = 0;
    if (!IsPlausiblePtr(entity) || !ReadPtr(mem, entity + cfg::kSE_ShowCoolDownComp, comp)) { st.compMissing = true; return false; }
    if (!ReadPtr(mem, comp + cfg::kSCD_DicCD, dict)) return false;
    std::vector<DictEntry> es;
    if (!ReadDictEntries(mem, dict, cfg::kDictMaxEntries, es)) return false;
    for (const DictEntry& e : es) {
        Cooldown c;
        if (!ReadValue(mem, e.value + cfg::kCD_SpellId, c.spellId) || !ReadValue(mem, e.value + cfg::kCD_CoolTime, c.coolTime) ||
            !ReadValue(mem, e.value + cfg::kCD_OriginalMax, c.originalMax) || !ReadValue(mem, e.value + cfg::kCD_StartTime, c.startTime)) {
            ++st.layoutRejected;
            continue;
        }
        if (static_cast<int32_t>(static_cast<uint32_t>(e.key)) != c.spellId) { ++st.layoutRejected; continue; }
        const uint64_t end = static_cast<uint64_t>(c.startTime) + c.coolTime;
        c.remaining = end > nowTime ? static_cast<uint32_t>(end - nowTime) : 0;
        if (static_cast<uint64_t>(c.remaining) > static_cast<uint64_t>(c.coolTime) + cfg::kCooldownSlackMs) { ++st.clockRejected; continue; }
        out.push_back(c);
    }
    std::sort(out.begin(), out.end(), [](const Cooldown& a, const Cooldown& b) { return a.spellId < b.spellId; });
    return true;
}

// ---- Skill slots S1..S4 ------------------------------------------------------------------------------------------
struct SkillRow { int32_t id = 0, level = 0, useType = -1; bool big = false; };

// Reads the hero's configured skill rows (int[][]): ShowPlayer.m_Config->m_SkillList, falling back to the entity's cached copy.
template <class R>
bool ReadSkillRows(R& mem, uint64_t entity, std::vector<SkillRow>& rows) {
    rows.clear();
    if (!IsPlausiblePtr(entity)) return false;
    uint64_t outer = 0, heroConfig = 0;
    if (ReadPtr(mem, entity + cfg::kSP_Config, heroConfig)) ReadPtr(mem, heroConfig + cfg::kHeroElem_SkillList, outer);
    if (!outer && !ReadPtr(mem, entity + cfg::kSE_CfgSkillListCache, outer)) return false;
    uint64_t n = 0;
    if (!ReadValue(mem, outer + cfg::kArrayMaxLen, n) || n == 0 || n > cfg::kSkillRowsMax) return false;
    uint64_t ptrs[cfg::kSkillRowsMax] = {};
    if (!mem.Read(outer + cfg::kArrayData, ptrs, static_cast<size_t>(n) * sizeof(uint64_t))) return false;
    for (uint64_t i = 0; i < n; ++i) {
        if (!IsPlausiblePtr(ptrs[i])) continue;
        uint64_t len = 0;
        if (!ReadValue(mem, ptrs[i] + cfg::kArrayMaxLen, len) || len == 0 || len > cfg::kSkillRowLenMax) continue;
        int32_t v[cfg::kSkillRowLenMax] = {};
        if (!mem.Read(ptrs[i] + cfg::kArrayData, v, static_cast<size_t>(len) * sizeof(int32_t))) continue;
        SkillRow r;
        r.id = v[0];
        r.level = len > 1 ? v[1] : 0;
        r.useType = len >= 3 ? v[2] : -1;
        if (r.useType == -1) r.useType = 4;  // as InitPlayerSkill does: missing/-1 -> SC_JustLearn
        r.big = len >= 6 && v[5] == 1;
        if (r.id > 0) rows.push_back(r);
    }
    return !rows.empty();
}

// Skill ids of the active skill buttons in order: S1, S2, S3 (and S4 when the hero has one). At most kMaxActiveSlots, no duplicates.
// `bigOut` is parallel to `out`: true where the picked row's own bigFlag (UIKeySkill.InitSkill column 6, [DUMP]) marks the
// ultimate. Slot position alone is not a reliable "is this the ultimate" test for every hero.
inline void ActiveSkillSlots(const std::vector<SkillRow>& rows, std::vector<int32_t>& out, std::vector<bool>& bigOut) {
    out.clear();
    bigOut.clear();
    for (const SkillRow& r : rows) {
        if (r.useType != cfg::kUseTypeNormal || r.id <= 0) continue;
        if (std::find(out.begin(), out.end(), r.id) != out.end()) continue;
        out.push_back(r.id);
        bigOut.push_back(r.big);
        if (out.size() >= cfg::kMaxActiveSlots) break;
    }
}

struct SkillToken { int slot = 0; int32_t spellId = 0; uint32_t remaining = 0; bool ready = true; bool ultimate = false; };

// One token per skill slot: Ready when no cooldown entry exists or it has reached 0. `big` is ActiveSkillSlots's
// bigOut (same size as `slots`, or empty if that overload was not used -- ultimate then stays false on every token).
inline void BuildSkillTokens(const std::vector<int32_t>& slots, const std::vector<Cooldown>& cds, const std::vector<bool>& big, std::vector<SkillToken>& out) {
    out.clear();
    for (size_t i = 0; i < slots.size(); ++i) {
        SkillToken t;
        t.slot = static_cast<int>(i) + 1;
        t.spellId = slots[i];
        for (const Cooldown& c : cds) if (c.spellId == slots[i]) { t.remaining = c.remaining; break; }
        t.ready = t.remaining == 0;
        t.ultimate = i < big.size() && big[i];
        out.push_back(t);
    }
}

// "S1 Ready" or "S1-4.2s" (one decimal under 10 s, whole seconds above).
inline std::string FormatSkillToken(const SkillToken& t) {
    char b[40];
    if (t.ready) std::snprintf(b, sizeof b, "S%d Ready", t.slot);
    else if (t.remaining < 10000) std::snprintf(b, sizeof b, "S%d-%.1fs", t.slot, t.remaining / 1000.0f);
    else std::snprintf(b, sizeof b, "S%d-%us", t.slot, (t.remaining + 500) / 1000);
    return b;
}

// Battle spell line under the skill tokens, e.g. "Flicker Ready" / "Flicker-45s". An unknown name reads "Spell".
inline std::string FormatSpellToken(const std::string& name, uint32_t remaining) {
    const std::string n = name.empty() ? std::string("Spell") : name.substr(0, 14);
    char b[48];
    if (remaining == 0) std::snprintf(b, sizeof b, "%s Ready", n.c_str());
    else if (remaining < 10000) std::snprintf(b, sizeof b, "%s-%.1fs", n.c_str(), remaining / 1000.0f);
    else std::snprintf(b, sizeof b, "%s-%us", n.c_str(), (remaining + 500) / 1000);
    return b;
}

// ---- Draft Scout (SystemData.m_RoomPlayerInfo[_battleId] -> List<RoomData>) ---------------------------------
struct RoomPlayer {
    uint64_t addr = 0, uid = 0;
    uint32_t camp = 0, pos = 0, heroId = 0, rankLevel = 0, pvpRank = 0, elo = 0, roleLevel = 0;
    int32_t  summonSkillId = 0;
    bool     robot = false;
    std::string name;
};

template <class R>
bool ReadRoomPlayer(R& mem, uint64_t addr, RoomPlayer& p) {
    if (!IsPlausiblePtr(addr)) return false;
    p = RoomPlayer{};
    p.addr = addr;
    uint8_t b = 0;
    if (!ReadValue(mem, addr + cfg::kRD_Uid, p.uid) || !ReadValue(mem, addr + cfg::kRD_Camp, p.camp) || !ReadValue(mem, addr + cfg::kRD_Pos, p.pos)) return false;
    if (!ReadValue(mem, addr + cfg::kRD_Robot, b)) return false;  p.robot = b != 0;
    if (!ReadValue(mem, addr + cfg::kRD_HeroId, p.heroId) || !ReadValue(mem, addr + cfg::kRD_SummonSkill, p.summonSkillId)) return false;
    if (!ReadValue(mem, addr + cfg::kRD_RankLevel, p.rankLevel) || !ReadValue(mem, addr + cfg::kRD_PvpRank, p.pvpRank)) return false;
    if (!ReadValue(mem, addr + cfg::kRD_Elo, p.elo) || !ReadValue(mem, addr + cfg::kRD_RoleLevel, p.roleLevel)) return false;
    if (p.camp > 16 || p.pos > 64) return false;  // plausibility bounds, not game data
    uint64_t nameObj = 0;
    if (ReadValue(mem, addr + cfg::kRD_Name, nameObj)) p.name = ReadIl2CppString(mem, nameObj);
    return true;
}

// Finds the List<RoomData> for battleId. False when the dictionary is unreadable or has no entry with that key
// (dictCount then still reports how many live entries exist).
template <class R>
bool FindRoomList(R& mem, uint64_t dict, uint64_t battleId, uint64_t& listPtr, uint32_t& dictCount) {
    std::vector<DictEntry> es;
    dictCount = 0;
    if (!ReadDictEntries(mem, dict, cfg::kDictMaxEntries, es)) return false;
    dictCount = static_cast<uint32_t>(es.size());
    for (const DictEntry& e : es) if (e.key == battleId) { listPtr = e.value; return true; }
    return false;
}

// ---- Entity snapshot ------------------------------------------------------------------------
struct EntitySnapshot {
    std::vector<Cooldown> cds;        // filled on request by ReadCooldowns, empty otherwise
    std::vector<int32_t> skillSlots;  // skill ids of S1..S4 (empty when the hero config could not be read)
    std::vector<SkillToken> skills;   // S1..S4 with cooldown state (built together with cds)
    int32_t  spellId = 0;             // battle spell (ShowPlayer.m_iSummonSkillId), 0 = not read; filled together with cds
    uint32_t spellRemaining = 0;      // 0 = ready (or no cooldown entry under that id)
    uint64_t addr = 0;
    int32_t  hp = 0, hpMax = 0;
    int32_t  camp = 0;
    bool     dead = false, self = false, render = false, canSight = false;
    Vec3     pos;
    std::string name;
};

enum class PosSource { Unity = 0, Logic = 1 };

template <class R>
bool ReadEntity(R& mem, uint64_t addr, PosSource src, EntitySnapshot& e) {
    if (!IsPlausiblePtr(addr)) return false;
    e = EntitySnapshot{};
    e.addr = addr;
    uint8_t b = 0;
    if (!ReadValue(mem, addr + cfg::kSE_Hp, e.hp) || !ReadValue(mem, addr + cfg::kSE_HpMax, e.hpMax)) return false;
    if (!ReadValue(mem, addr + cfg::kSE_CampType, e.camp)) return false;
    if (!ReadValue(mem, addr + cfg::kSE_bDeath, b)) return false;  e.dead = b != 0;
    if (!ReadValue(mem, addr + cfg::kSE_bSelf, b)) return false;   e.self = b != 0;
    if (!ReadValue(mem, addr + cfg::kSE_bRender, b)) return false; e.render = b != 0;
    if (!ReadValue(mem, addr + cfg::kSE_bLastCanSight, b)) return false; e.canSight = b != 0;
    const uint32_t posOff = src == PosSource::Unity ? cfg::kSE_UnityCachePosition : cfg::kSE_CachePosition;
    if (!ReadValue(mem, addr + posOff, e.pos)) return false;
    if (!IsPlausibleWorld(e.pos)) return false;
    if (e.hpMax <= 0 || e.hpMax > 100000000 || e.hp < 0 || e.hp > e.hpMax * 4) return false;  // plausibility, not game data
    uint64_t nameObj = 0;
    if (ReadValue(mem, addr + cfg::kSP_HeroName, nameObj)) e.name = ReadIl2CppString(mem, nameObj);
    return true;
}

// ---- Jungle creeps, Lord, Turtle -------------------------------------------------------------------------------
enum class MonsterKind : uint8_t { Creep = 0, Turtle = 1, Lord = 2, Boss = 3 };  // Boss = another ShowBoss type (label shows its WildType number)

// The camp spot data of a wild monster (ShowBornData). A monster the client has no numbers for still has a valid spot.
struct MonsterExtra {
    bool haveBorn = false, bornDead = false;
    int32_t bornBasicId = -1, bornFactory = -1;
    uint32_t bornTime = 0;              // ShowWildMonster.m_uBornTime: meaning/units UNKNOWN, only printed in the diagnostics
    Vec3 bornPos;
    bool canSight = false, showBlood = false, showMap = false;   // raw flags, diagnostics only
    int32_t uiShow = 0, cfgPerf = -1;                           // cfgPerf -1 = config not readable
    int32_t cfgId = -1, cfgType = -1, cfgBaseHp = 0;            // monster template (m_Config); -1 / 0 = unreadable
    uint64_t cfgPtr = 0;
};

struct MonsterSnapshot {
    uint64_t addr = 0;
    MonsterKind kind = MonsterKind::Creep;
    char cls[20] = {};                  // leaf class name (ShowWildMonster / ShowWildPartner / ShowBoss ...)
    int32_t wildType = -1, hp = 0, hpMax = 0, camp = 0;
    bool hpKnown = false;               // hpMax > 0: the HP numbers are meaningful (a creep that was never seen may carry zeros)
    bool dead = false, render = false;
    Vec3 pos;
    MonsterExtra x;
    char code[64] = {};                 // raw code, e.g. "WM t0 c-3 R1 S0 B1 M1 u0 P0" (diagnostics only)
    // filled by MonsterTracker
    uint32_t id = 0;                    // stable "creepid" number
    bool isDead = false;                // dead flag or hp 0 (with known hp)
    bool deathSeen = false;             // we saw it die (so the numbers below are meaningful)
    uint32_t deadForMs = 0;
    bool haveRespawn = false;           // a respawn period was measured for this kind of monster
    uint32_t respawnInMs = 0;
};

struct KlassInfo { bool wild = false, boss = false; char leaf[20] = {}; };

// Reads a NUL-terminated string of at most cap-1 characters one byte at a time, so it can never touch memory past the terminator
// (a class name may sit at the very end of a mapped page). Fails on an unreadable byte or a string longer than cap-1.
// Only used on a cache miss (once per distinct class), so the per-byte reads cost nothing in practice.
template <class R>
bool ReadCString(R& mem, uint64_t addr, char* buf, size_t cap) {
    if (cap < 2) return false;
    for (size_t i = 0; i + 1 < cap; ++i) {
        uint8_t c = 0;
        if (!mem.Read(addr + i, &c, 1)) return false;
        buf[i] = static_cast<char>(c);
        if (c == 0) return true;
    }
    buf[cap - 1] = 0;
    return false;  // too long to be one of the names we look for
}

// Decides "is this object a ShowWildMonster / ShowBoss" from its Il2CppClass by walking the parent chain and comparing class NAMES
// (so no class-slot RVA is needed). Results are cached per class pointer; unreadable classes are not cached.
class KlassCache {
public:
    template <class R>
    bool Lookup(R& mem, uint64_t klass, KlassInfo& out) {
        if (!IsPlausiblePtr(klass)) return false;  // never cache a garbage pointer as "not wild"
        auto it = map_.find(klass);
        if (it != map_.end()) { out = it->second; return true; }
        KlassInfo ki;
        uint64_t cur = klass;
        for (int depth = 0; depth < 10 && IsPlausiblePtr(cur); ++depth) {
            uint64_t namePtr = 0;
            char name[24];
            if (!ReadValue(mem, cur + cfg::kIl2CppClassName, namePtr) || !IsPlausibleAddr(namePtr) || !ReadCString(mem, namePtr, name, sizeof name)) {
                if (depth == 0) return false;
                break;
            }
            if (depth == 0) { std::strncpy(ki.leaf, name, sizeof ki.leaf - 1); ki.leaf[sizeof ki.leaf - 1] = 0; }
            if (std::strcmp(name, "ShowBoss") == 0) { ki.wild = true; ki.boss = true; }
            else if (std::strcmp(name, "ShowWildMonster") == 0 || std::strcmp(name, "ShowWildPartner") == 0) ki.wild = true;
            else if (std::strcmp(name, "ShowEntity") == 0) break;  // reached the common base: nothing wild above it
            uint64_t parent = 0;
            if (!ReadValue(mem, cur + cfg::kIl2CppClassParent, parent)) break;
            cur = parent;
        }
        if (map_.size() >= 64) map_.clear();
        map_[klass] = ki;
        out = ki;
        return true;
    }
    void Clear() { map_.clear(); }
private:
    std::unordered_map<uint64_t, KlassInfo> map_;
};

// Reads the camp spot data. Never fails as a whole: whatever cannot be read stays at its default.
template <class R>
void ReadMonsterExtra(R& mem, uint64_t addr, MonsterExtra& x) {
    x = MonsterExtra{};
    ReadValue(mem, addr + cfg::kSWM_BornTime, x.bornTime);
    uint8_t fb = 0;
    if (ReadValue(mem, addr + cfg::kSE_bLastCanSightRaw, fb)) x.canSight = fb != 0;
    if (ReadValue(mem, addr + cfg::kSWM_ShowBlood, fb)) x.showBlood = fb != 0;
    if (ReadValue(mem, addr + cfg::kSWM_ShowMap, fb)) x.showMap = fb != 0;
    ReadValue(mem, addr + cfg::kSWM_UiShow, x.uiShow);
    uint64_t p = 0;
    if (ReadPtr(mem, addr + cfg::kSM_Config, p)) {
        int32_t v = 0;
        if (ReadValue(mem, p + cfg::kCME_IsPerformance, v)) x.cfgPerf = v;
        if (ReadValue(mem, p + cfg::kCME_Id, v) && v > 0) {
            x.cfgId = v;
            x.cfgPtr = p;
            if (ReadValue(mem, p + cfg::kCME_Type, v)) x.cfgType = v;
            if (ReadValue(mem, p + cfg::kCME_BaseHp, v) && v >= 0 && v <= 100000000) x.cfgBaseHp = v;
        }
    }
    if (ReadPtr(mem, addr + cfg::kSWM_BornData, p)) {
        uint8_t d = 0;
        Vec3 bp;
        if (ReadValue(mem, p + cfg::kSBD_BornPos, bp) && IsPlausibleWorld(bp) &&
            ReadValue(mem, p + cfg::kSBD_Death, d) && ReadValue(mem, p + cfg::kSBD_BasicId, x.bornBasicId) && ReadValue(mem, p + cfg::kSBD_FactoryType, x.bornFactory)) {
            x.haveBorn = true;
            x.bornDead = d != 0;
            x.bornPos = bp;
        }
    }
}

// Dead = the dead flag, or hp 0 with known hp numbers (a monster without numbers is never "dead by hp").
inline bool SnapDead(const MonsterSnapshot& m) { return m.dead || (m.hpKnown && m.hp <= 0); }
inline bool SnapPosZero(const MonsterSnapshot& m) { return m.pos.x == 0.0f && m.pos.y == 0.0f && m.pos.z == 0.0f; }
// The hidden helper entity of the Purple Buff (see cfg::kPhantomWildType). It is still numbered (so the creepid order of the tables stays what the
// user reported) but never takes part in a camp: not as a member, not as a second entity of an id.
inline bool IsPhantom(const MonsterSnapshot& m) {
    return std::strcmp(m.cls, "ShowWildMonster") == 0 && m.wildType == cfg::kPhantomWildType && !m.x.showMap && m.x.uiShow == cfg::kPhantomUiShow;
}
// Of two entities carrying the same creep id, which one tells the truth? One with real HP numbers beats one the client never received numbers for
// (that one only looks "alive" because hp = 0 is not read as dead without hpMax); among equals an alive one beats a dead one.
inline bool BetterEntity(const MonsterSnapshot& a, const MonsterSnapshot& b) {
    if (a.hpKnown != b.hpKnown) return a.hpKnown;
    if (SnapDead(a) != SnapDead(b)) return !SnapDead(a);
    return false;
}
// Where to draw a wild monster: its own position when the client has real numbers for it, otherwise its camp spot.
// (A creep nobody has seen carries hp = pos = 0; a dead one stands wherever it died, the camp spot is where it will return.)
inline Vec3 SnapDrawPos(const MonsterSnapshot& m) {
    if (m.x.haveBorn && (!m.hpKnown || SnapPosZero(m) || SnapDead(m))) return m.x.bornPos;
    return m.pos;
}

// "WM t0 c-3 R1 S0 B1 M1 u0 P0": class (WM = ShowWildMonster, WP = ShowWildPartner, BS = ShowBoss, otherwise the class name), wildType, camp,
// render, canSight, showBlood, showMap, uiShow, IsPreformance (P-1 = unreadable). The same format the 0.5.1 test build printed.
inline void BuildRawCode(MonsterSnapshot& m) {
    const char* c = !std::strcmp(m.cls, "ShowWildMonster") ? "WM" : (!std::strcmp(m.cls, "ShowWildPartner") ? "WP" : (!std::strcmp(m.cls, "ShowBoss") ? "BS" : (m.cls[0] ? m.cls : "??")));
    std::snprintf(m.code, sizeof m.code, "%s t%d c%d R%d S%d B%d M%d u%d P%d", c, m.wildType, m.camp, m.render ? 1 : 0, m.x.canSight ? 1 : 0, m.x.showBlood ? 1 : 0,
                  m.x.showMap ? 1 : 0, m.x.uiShow, m.x.cfgPerf);
}

template <class R>
bool ReadMonster(R& mem, uint64_t addr, PosSource src, const KlassInfo& ki, MonsterSnapshot& m) {
    if (!IsPlausiblePtr(addr)) return false;
    m = MonsterSnapshot{};
    m.addr = addr;
    std::memcpy(m.cls, ki.leaf, sizeof m.cls);
    uint8_t b = 0;
    if (!ReadValue(mem, addr + cfg::kSE_Hp, m.hp) || !ReadValue(mem, addr + cfg::kSE_HpMax, m.hpMax)) return false;
    if (!ReadValue(mem, addr + cfg::kSE_CampType, m.camp)) return false;
    if (!ReadValue(mem, addr + cfg::kSE_bDeath, b)) return false;  m.dead = b != 0;
    if (!ReadValue(mem, addr + cfg::kSE_bRender, b)) return false; m.render = b != 0;
    if (!ReadValue(mem, addr + cfg::kSWM_WildType, m.wildType)) return false;
    const uint32_t posOff = src == PosSource::Unity ? cfg::kSE_UnityCachePosition : cfg::kSE_CachePosition;
    if (!ReadValue(mem, addr + posOff, m.pos) || !IsPlausibleWorld(m.pos)) return false;
    // HP plausibility. hpMax == 0 is ACCEPTED (a monster the client has not received numbers for), it is just marked hpKnown = false.
    if (m.hpMax < 0 || m.hpMax > 100000000 || m.hp < 0 || (m.hpMax > 0 && m.hp > m.hpMax * 4)) return false;
    m.hpKnown = m.hpMax > 0;
    if (m.wildType == cfg::kWildTypeTurtle) m.kind = MonsterKind::Turtle;
    else if (m.wildType == cfg::kWildTypeLord) m.kind = MonsterKind::Lord;
    else m.kind = ki.boss ? MonsterKind::Boss : MonsterKind::Creep;
    ReadMonsterExtra(mem, addr, m.x);
    BuildRawCode(m);
    return true;
}

struct MonsterStats {
    uint32_t listSize = 0, entries = 0, wild = 0, rejected = 0, unclassified = 0;
    uint32_t creeps = 0, turtles = 0, lords = 0, bosses = 0, alive = 0, dead = 0, hpUnknown = 0, rendered = 0;
    std::vector<std::pair<int32_t, uint32_t>> wildTypes, camps;  // histograms over the wild monsters read (at most 12 distinct keys each)
};

inline void BumpHist(std::vector<std::pair<int32_t, uint32_t>>& h, int32_t key) {
    for (auto& p : h) if (p.first == key) { ++p.second; return; }
    if (h.size() < 12) h.emplace_back(key, 1u);
}

// Reads every wild monster (creep / Turtle / Lord / other boss) of BattleManager.m_ShowMonsters. False when the list itself is unreadable.
template <class R>
bool ReadMonsters(R& mem, uint64_t battleManager, PosSource src, KlassCache& klasses, std::vector<MonsterSnapshot>& out, MonsterStats& st) {
    out.clear();
    st = MonsterStats{};
    uint64_t listPtr = 0;
    if (!ReadPtr(mem, battleManager + cfg::kBM_ShowMonsters, listPtr)) return false;
    int32_t sz = 0;
    if (ReadValue(mem, listPtr + cfg::kListSize, sz) && sz >= 0) st.listSize = static_cast<uint32_t>(sz);
    std::vector<uint64_t> ptrs;
    if (!ReadListPtrs(mem, listPtr, cfg::kMaxMonsters, ptrs)) return false;
    st.entries = static_cast<uint32_t>(ptrs.size());
    for (uint64_t p : ptrs) {
        uint64_t klass = 0;
        KlassInfo ki;
        if (!IsPlausiblePtr(p) || !ReadValue(mem, p + cfg::kObjKlass, klass) || !klasses.Lookup(mem, klass, ki)) { ++st.unclassified; continue; }
        if (!ki.wild) continue;
        ++st.wild;
        MonsterSnapshot m;
        if (!ReadMonster(mem, p, src, ki, m)) { ++st.rejected; continue; }
        BumpHist(st.wildTypes, m.wildType);
        BumpHist(st.camps, m.camp);
        if (m.render) ++st.rendered;
        if (!m.hpKnown) ++st.hpUnknown;
        switch (m.kind) {
            case MonsterKind::Creep: ++st.creeps; break;
            case MonsterKind::Turtle: ++st.turtles; break;
            case MonsterKind::Lord: ++st.lords; break;
            case MonsterKind::Boss: ++st.bosses; break;
        }
        out.push_back(m);
    }
    return true;
}

// "37s" under a minute, "1:23" above (nothing for a zero/absurd value).
inline std::string FormatCountdown(uint32_t ms) {
    char b[24];
    const uint32_t s = (ms + 999) / 1000;  // round up: 0.2 s left still shows 1s
    if (s < 60) std::snprintf(b, sizeof b, "%us", s);
    else std::snprintf(b, sizeof b, "%u:%02u", s / 60, s % 60);
    return b;
}

// Gives every monster a stable number ("creepid") and tracks deaths/respawns.
//  - identity: the camp spot (ShowBornData.m_vBornPos) when readable, else the object address, so a creep that is re-created
//    at the same camp keeps its number;
//  - a death is "seen" when an entity flips alive -> dead while we watch (never guessed for something first seen dead);
//  - the respawn period is MEASURED (dead -> alive after a seen death) per monster template (or per WildType when the template is
//    unknown) and then used to count down the next respawns of that kind. Until a period is measured only "dead for N s" is shown.
class MonsterTracker {
public:
    void Update(std::vector<MonsterSnapshot>& mons, uint32_t now, bool haveNow) {
        if (map_.size() > cfg::kMaxTracked) { map_.clear(); }
        for (MonsterSnapshot& m : mons) {
            const uint64_t key = KeyOf(m);
            auto it = map_.find(key);
            const bool isNew = it == map_.end();
            Entry& e = isNew ? map_[key] : it->second;
            if (isNew) e.id = nextId_++;
            const bool dead = m.dead || (m.hpKnown && m.hp <= 0);
            if (!isNew) {
                if (!e.wasDead && dead && haveNow) { e.deathSeen = true; e.deathAt = now; }
                else if (e.wasDead && !dead) {
                    if (e.deathSeen && haveNow && now >= e.deathAt) {
                        const uint32_t period = now - e.deathAt;
                        if (period >= cfg::kRespawnMinMs && period <= cfg::kRespawnMaxMs) period_[GroupOf(m)] = period;
                    }
                    e.deathSeen = false;
                }
            }
            e.wasDead = dead;
            m.id = e.id;
            m.isDead = dead;
            m.deathSeen = dead && e.deathSeen;
            if (m.deathSeen && haveNow && now >= e.deathAt) {
                m.deadForMs = now - e.deathAt;
                auto pt = period_.find(GroupOf(m));
                if (pt != period_.end()) { m.haveRespawn = true; m.respawnInMs = pt->second > m.deadForMs ? pt->second - m.deadForMs : 0; }
            }
        }
    }
    uint32_t KnownPeriods() const { return static_cast<uint32_t>(period_.size()); }
    void Clear() { map_.clear(); period_.clear(); nextId_ = 1; }
    // New match: the numbering restarts (the same map gives the same numbering again) and per-entity state goes, measured periods stay.
    void ResetMatch() { map_.clear(); nextId_ = 1; }
private:
    struct Entry { uint32_t id = 0, deathAt = 0; bool wasDead = false, deathSeen = false; };
    static int64_t Q(float v) { return static_cast<int64_t>(std::llround(v * 2.0f)); }  // 0.5-unit grid
    static uint64_t KeyOf(const MonsterSnapshot& m) {
        if (m.x.haveBorn) return (static_cast<uint64_t>(Q(m.x.bornPos.x) & 0xFFFFF) << 24) ^ (static_cast<uint64_t>(Q(m.x.bornPos.z) & 0xFFFFF) << 4) ^ 1u;
        return m.addr << 1;
    }
    static int32_t GroupOf(const MonsterSnapshot& m) { return 1000000 + m.wildType; }
    std::unordered_map<uint64_t, Entry> map_;
    std::unordered_map<int32_t, uint32_t> period_;
    uint32_t nextId_ = 1;
};

// ---- The game's pending wild spawns (LogicWildBornMgr.m_lFactoryList) -----------------------------------------
struct SpawnTimer {
    int32_t basicId = -1;        // spawn point id, same numbering as ShowBornData.m_iBasicId
    int32_t waitMs = 0, durMs = 0;
    uint32_t remainMs = 0;
    Vec3 pos;                    // spawn spot (x, 0, z)
    bool death = false;          // m_bDeath
};

// False when the list cannot be trusted (unreadable, or it has entries and none of them looks like a pending spawn).
template <class R>
bool ReadSpawnTimers(R& mem, uint64_t wildBornMgr, std::vector<SpawnTimer>& out) {
    out.clear();
    uint64_t list = 0;
    std::vector<uint64_t> ptrs;
    if (!ReadPtr(mem, wildBornMgr + cfg::kWBM_FactoryList, list) || !ReadListPtrs(mem, list, cfg::kMaxFactories, ptrs)) return false;
    size_t bad = 0;
    for (uint64_t p : ptrs) {
        SpawnTimer t;
        uint8_t valid = 0, death = 0;
        double x = 0, z = 0;
        if (!IsPlausiblePtr(p) || !ReadValue(mem, p + cfg::kWF_Valid, valid) || !ReadValue(mem, p + cfg::kWF_WaitTime, t.waitMs) ||
            !ReadValue(mem, p + cfg::kWF_DurTime, t.durMs) || !ReadValue(mem, p + cfg::kWF_BasicId, t.basicId) || !ReadValue(mem, p + cfg::kWF_Death, death) ||
            !ReadValue(mem, p + cfg::kWF_BornPos, x) || !ReadValue(mem, p + cfg::kWF_BornPos + 8, z)) { ++bad; continue; }
        if (valid > 1 || death > 1 || t.waitMs < 0 || t.waitMs > cfg::kMaxSpawnWaitMs || t.durMs < 0 || t.durMs > cfg::kMaxSpawnWaitMs || t.basicId < 0 || t.basicId > 1000000 ||
            !std::isfinite(x) || !std::isfinite(z) || std::fabs(x) > 1000.0 || std::fabs(z) > 1000.0) { ++bad; continue; }
        if (!valid) continue;   // already spawned, about to be removed
        t.death = death != 0;
        t.pos = Vec3{static_cast<float>(x), 0.0f, static_cast<float>(z)};
        t.remainMs = t.waitMs > t.durMs ? static_cast<uint32_t>(t.waitMs - t.durMs) : 0u;
        out.push_back(t);
    }
    return ptrs.empty() || bad < ptrs.size();
}

// ---- Diagnostics: what is the object sitting in BattleManager.Instance? ------------------------------------
// "obj=0x.. klass=0x.. chain=A<B<C local=.. players=.." . Only used in the "no BattleManager instance" message.
template <class R>
std::string DescribeInstance(R& mem, uint64_t obj, uint64_t expectedKlass) {
    char b[96];
    std::snprintf(b, sizeof b, "obj=0x%llx", static_cast<unsigned long long>(obj));
    std::string out = b;
    uint64_t klass = 0;
    if (!IsPlausiblePtr(obj)) return out + " (not a pointer)";
    if (!ReadValue(mem, obj + cfg::kObjKlass, klass)) return out + " (unreadable)";
    std::snprintf(b, sizeof b, " klass=0x%llx expected=0x%llx chain=", static_cast<unsigned long long>(klass), static_cast<unsigned long long>(expectedKlass));
    out += b;
    uint64_t cur = klass;
    for (int depth = 0; depth < 6 && IsPlausiblePtr(cur); ++depth) {
        uint64_t namePtr = 0;
        char name[48] = {};
        if (!ReadValue(mem, cur + cfg::kIl2CppClassName, namePtr) || !IsPlausibleAddr(namePtr) || !ReadCString(mem, namePtr, name, sizeof name)) { out += "?"; break; }
        if (depth) out += "<";
        out += name;
        if (cur == expectedKlass) out += "*";
        uint64_t parent = 0;
        if (!ReadValue(mem, cur + cfg::kIl2CppClassParent, parent)) break;
        cur = parent;
    }
    uint64_t local = 0, list = 0;
    int32_t size = -1;
    const bool haveLocal = ReadPtr(mem, obj + cfg::kBM_LocalPlayerShow, local);
    if (!ReadPtr(mem, obj + cfg::kBM_ShowPlayers, list) || !ReadValue(mem, list + cfg::kListSize, size)) size = -1;
    std::snprintf(b, sizeof b, " local=%s players=%d", haveLocal ? "yes" : "no", size);
    return out + b;
}

// ---- Screen math ----------------------------------------------------------------------------
// Camera.WorldToScreenPoint output (pixels, origin bottom-left, z = distance in front of camera) -> overlay points.
inline bool ScreenPixelsToOverlay(const Vec3& sp, float pixelW, float pixelH, float viewW, float viewH, Vec2& out) {
    if (!IsFinite(sp) || pixelW <= 0 || pixelH <= 0 || viewW <= 0 || viewH <= 0) return false;
    if (sp.z <= 0.0f) return false;  // behind the camera
    out.x = sp.x / pixelW * viewW;
    out.y = (1.0f - sp.y / pixelH) * viewH;
    return true;
}

struct Box { float x0, y0, x1, y1; };

// Build an upright box from foot and head screen points.
inline bool BoxFromFootHead(const Vec2& foot, const Vec2& head, float aspect, Box& b) {
    const float h = std::fabs(foot.y - head.y);
    if (!(h > 1.0f) || h > 4000.0f) return false;
    const float w = h * aspect;
    b = Box{foot.x - w * 0.5f, std::fmin(foot.y, head.y), foot.x + w * 0.5f, std::fmax(foot.y, head.y)};
    return true;
}

// Where snaplines start: directly under the local hero's foot projection. There is deliberately no fallback
// point (no "bottom centre of the screen" default): a hero that cannot be projected at all (behind the
// camera), gives unusable numbers (non-finite, absurdly large), or has scrolled well outside the visible
// view (the camera panned far away from it) means there is no real point "under my hero" to show right now.
// Anchoring the line at a made-up point instead reads as the line having come loose / jumped somewhere
// wrong; not drawing it this frame is the honest option. The margin (half the view's larger dimension)
// still lets the line point a little past the edge for a hero that is only just outside the frame.
// Returns false (out is left unset) when the line should not be drawn this frame at all.
inline bool SnaplineOrigin(bool haveFoot, const Vec2& foot, float viewW, float viewH, Vec2& out) {
    constexpr float kLimit = 1.0e5f;
    const float margin = std::max(viewW, viewH) * 0.5f;
    const bool sane = haveFoot && std::isfinite(foot.x) && std::isfinite(foot.y) && std::fabs(foot.x) < kLimit && std::fabs(foot.y) < kLimit &&
        foot.x > -margin && foot.x < viewW + margin && foot.y > -margin && foot.y < viewH + margin;
    if (sane) out = foot;
    return sane;
}

// Off-screen objective marker. Returns false when `target` is inside the view (nothing to mark) or the numbers are unusable.
// Otherwise `at` is where the marker sits (on the view rectangle inset by `margin`) and `dir` the unit vector from the view centre to the target.
inline bool EdgeMarker(const Vec2& target, float viewW, float viewH, float margin, Vec2& at, Vec2& dir) {
    if (!(viewW > 2 * margin) || !(viewH > 2 * margin) || !std::isfinite(target.x) || !std::isfinite(target.y)) return false;
    if (target.x >= 0.0f && target.x <= viewW && target.y >= 0.0f && target.y <= viewH) return false;
    const float cx = viewW * 0.5f, cy = viewH * 0.5f;
    const float dx = target.x - cx, dy = target.y - cy;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (!(len > 1e-3f)) return false;
    const float hx = cx - margin, hy = cy - margin;
    float t = 1e30f;
    if (std::fabs(dx) > 1e-6f) t = std::fmin(t, hx / std::fabs(dx));
    if (std::fabs(dy) > 1e-6f) t = std::fmin(t, hy / std::fabs(dy));
    at = Vec2{cx + dx * t, cy + dy * t};
    dir = Vec2{dx / len, dy / len};
    return true;
}

inline float HealthFraction(int32_t hp, int32_t hpMax) {
    if (hpMax <= 0) return 0.0f;
    const float f = static_cast<float>(hp) / static_cast<float>(hpMax);
    return f < 0.0f ? 0.0f : (f > 1.0f ? 1.0f : f);
}

inline bool IsEnemy(const EntitySnapshot& e, const EntitySnapshot& local) {
    if (e.self || e.addr == local.addr) return false;
    const bool eIsTeam = e.camp == static_cast<int32_t>(cfg::kCampTypeA) || e.camp == static_cast<int32_t>(cfg::kCampTypeB);
    const bool lIsTeam = local.camp == static_cast<int32_t>(cfg::kCampTypeA) || local.camp == static_cast<int32_t>(cfg::kCampTypeB);
    return eIsTeam && lIsTeam && e.camp != local.camp;
}

inline float Distance(const Vec3& a, const Vec3& b) {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

// ---- Drone View (camera FOV override) ----------------------------------------------------------
inline float ClampFov(float v) {
    if (!std::isfinite(v)) return cfg::kFovDefaultUi;
    return v < cfg::kFovMin ? cfg::kFovMin : (v > cfg::kFovMax ? cfg::kFovMax : v);
}

struct FovAction { bool set = false; float fov = 0; };

// Decides, once per frame, whether the camera FOV must be written.
//  - captures the game's own FOV when the override starts, restores it when the override stops;
//  - when the camera is gone (not ready) the captured value is dropped: a new match has a new camera.
class DroneView {
public:
    FovAction Step(bool enabled, bool ready, float currentFov, float wantedFov) {
        if (!ready) { active_ = false; return {}; }
        if (enabled) {
            if (!active_) {
                if (!std::isfinite(currentFov) || currentFov < 1.0f || currentFov > 179.0f) return {};  // unreadable: don't start
                original_ = currentFov;
                active_ = true;
            }
            const float target = ClampFov(wantedFov);
            if (std::fabs(currentFov - target) < 0.01f) return {};  // already applied
            return {true, target};
        }
        if (active_) { active_ = false; return {true, original_}; }
        return {};
    }
    bool Active() const { return active_; }
private:
    bool  active_ = false;
    float original_ = 0;
};

} // namespace esp
