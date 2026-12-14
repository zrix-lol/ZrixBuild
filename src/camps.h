// Jungle camps, built ONLY from game data, so the same code works on every map. Pure logic: no game, no iOS, no ImGui.
//
// Until 0.7.4 a camp was a list of "creepid" numbers (the order in which the overlay first saw the entities). That order is not a property of the
// game: it differs per map and can differ per match, so names landed on the wrong creeps. Now:
//   WHERE  = the creep's own spawn spot (ShowBornData.m_vBornPos), or its position when there is no spawn data;
//   WHAT   = the monster template (ShowMonster.m_Config: m_ID, m_MonsterName, m_Base_HP);
//   CAMP   = creeps whose spawn spots are within `radius` of each other (single link). The radius is UNCALIBRATED (menu slider).
// A camp is cleared when ALL its members are dead (or gone from the list after being seen alive); its timer starts then.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
#include "esp_logic.h"

namespace esp {

// The camp names the user asked for. A camp only gets one of these when the user tags its monster id (CreepBook).
enum class CampType : uint8_t { PurpleBuff = 0, NearPurple = 1, OrangeBuff = 2, NearOrange = 3, GoldExp = 4, GrassCreep = 5 };
inline constexpr int kCampTypeCount = 6;

inline const char* CampName(CampType t) {
    switch (t) {
        case CampType::PurpleBuff: return "Purple Buff";
        case CampType::NearPurple: return "Near Purple";
        case CampType::OrangeBuff: return "Orange Buff";
        case CampType::NearOrange: return "Near Orange";
        case CampType::GoldExp:    return "GOLD-EXP";
        default:                   return "Grass Creep";
    }
}
inline int CampTypeFromLabel(const std::string& label) {
    for (int i = 0; i < kCampTypeCount; ++i) if (label == CampName(static_cast<CampType>(i))) return i;
    return -1;
}

// Built-in respawn per camp type in ms; 0 = none, it is then measured on the first full cycle. USER-REPORTED: Purple Buff and Near Orange = 90 s.
inline constexpr uint32_t kCampRespawnDefaultMs[kCampTypeCount] = {90000, 0, 0, 90000, 0, 0};

// The camp names the user confirmed (monster id -> name; ids come from the game, so they hold on both jungles), plus the respawn periods measured
// during this session. The periods are only used for the "~" estimate when the game's own spawn timers cannot be read.
struct CreepBook {
    static constexpr size_t kMaxPeriods = 256;
    std::map<int32_t, std::string> labels;
    std::map<int32_t, uint32_t> periods;

    const std::string* Label(int32_t id) const { const auto it = labels.find(id); return it == labels.end() ? nullptr : &it->second; }
    uint32_t Period(int32_t id) const { const auto it = periods.find(id); return it == periods.end() ? 0 : it->second; }
    void SetPeriod(int32_t id, uint32_t ms) {
        if (id <= 0 || ms < cfg::kRespawnMinMs || ms > cfg::kRespawnMaxMs || (periods.size() >= kMaxPeriods && !periods.count(id))) return;
        periods[id] = ms;
    }
};

struct CampMember {
    int32_t id = -1;          // monster template id (m_Config.m_ID), -1 = unreadable
    int32_t baseHp = 0;       // m_Config.m_Base_HP: known even for a creep nobody has seen
    bool dead = false, hpKnown = false, posOk = false;
    int32_t hp = 0, hpMax = 0;
    Vec3 pos;                 // where to draw it (SnapDrawPos)
    Vec3 anchor;              // spawn spot used for grouping
    int32_t basicId = -1;     // ShowBornData.m_iBasicId (diagnostics)
    char code[64] = {};
    bool waiting = false;     // the game has a pending spawn for this creep's spawn point: it is not on the map
    uint32_t respawnMs = 0;
};

enum class CampState : uint8_t { Alive = 0, Partial = 1, Dead = 2 };

struct CampView {
    CampState state = CampState::Alive;
    int alive = 0;
    std::vector<CampMember> m;          // empty when the camp's entities left the list
    Vec3 spot;                          // centroid of the spawn spots
    int32_t primaryId = -1;             // monster id that names the camp: the member with the largest base HP ever seen at this spot
    int type = -1;                      // 0..5 when the camp has one of the confirmed camp names, else -1
    std::string label;
    bool ally = false, middle = false, sideKnown = false;
    bool clearSeen = false;
    uint32_t deadForMs = 0, periodMs = 0, respawnInMs = 0;
    bool timerKnown = false;
    bool fromGame = false;    // the countdown is the game's own timer (false = estimate, shown with "~")
};

// A monster takes part in the camps when it is an ordinary wild creep with a usable spot and not the hidden helper.
inline bool CampAnchor(const MonsterSnapshot& m, Vec3& out) {
    auto zero = [](const Vec3& v) { return v.x == 0.0f && v.y == 0.0f && v.z == 0.0f; };
    if (m.x.haveBorn && !zero(m.x.bornPos)) { out = m.x.bornPos; return true; }
    if (!zero(m.pos)) { out = m.pos; return true; }
    return false;
}
inline float GroundDistance(const Vec3& a, const Vec3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z)); }

// The pending spawn of one spawn point: same spawn id and the same spot.
inline const SpawnTimer* FindSpawnTimer(const std::vector<SpawnTimer>& timers, int32_t basicId, const Vec3& spot) {
    if (basicId <= 0) return nullptr;
    for (const SpawnTimer& t : timers)
        if (t.basicId == basicId && GroundDistance(t.pos, spot) <= cfg::kSpawnMatchDistance) return &t;
    return nullptr;
}

// Bosses (Turtle / Lord) seen in this match: spawn id -> what and where, so the countdown marker survives the entity leaving the list.
struct BossRef { MonsterKind kind = MonsterKind::Boss; int32_t wildType = -1; Vec3 spot; };

// Puts the game's countdown on boss snapshots (replacing any estimate) and adds a marker for a boss that left the list while its spawn is pending.
inline void ApplyBossTimers(std::vector<MonsterSnapshot>& mons, const std::vector<SpawnTimer>& timers, std::map<int32_t, BossRef>& refs) {
    std::vector<int32_t> listed;
    for (MonsterSnapshot& m : mons) {
        if (m.kind == MonsterKind::Creep || m.x.bornBasicId <= 0 || !m.x.haveBorn) continue;
        listed.push_back(m.x.bornBasicId);
        if (refs.size() < 16 || refs.count(m.x.bornBasicId)) refs[m.x.bornBasicId] = BossRef{m.kind, m.wildType, m.x.bornPos};
        m.haveRespawn = false;
        if (const SpawnTimer* t = FindSpawnTimer(timers, m.x.bornBasicId, m.x.bornPos)) { m.isDead = true; m.deathSeen = true; m.haveRespawn = true; m.respawnInMs = t->remainMs; }
    }
    for (const auto& r : refs) {
        bool present = false;
        for (int32_t id : listed) if (id == r.first) present = true;
        const SpawnTimer* t = present ? nullptr : FindSpawnTimer(timers, r.first, r.second.spot);
        if (!t) continue;
        MonsterSnapshot m;
        m.kind = r.second.kind; m.wildType = r.second.wildType;
        m.x.haveBorn = true; m.x.bornPos = r.second.spot; m.x.bornBasicId = r.first; m.pos = r.second.spot;
        m.isDead = true; m.deathSeen = true; m.haveRespawn = true; m.respawnInMs = t->remainMs;
        mons.push_back(m);
    }
}

// Members of this frame, with twins removed: two entities of one monster id on one spot are one creep (BetterEntity picks the truthful one).
inline std::vector<CampMember> CollectCreeps(const std::vector<MonsterSnapshot>& mons) {
    std::vector<const MonsterSnapshot*> pick;
    std::vector<Vec3> at;
    for (const MonsterSnapshot& m : mons) {
        Vec3 a;
        if (m.kind != MonsterKind::Creep || IsPhantom(m) || m.wildType == cfg::kWildTypeMapItem || m.wildType == cfg::kWildTypeMoneyBox || !CampAnchor(m, a)) continue;
        bool twin = false;
        for (size_t i = 0; i < pick.size(); ++i) {
            if (pick[i]->x.cfgId != m.x.cfgId || GroundDistance(at[i], a) > cfg::kSameSpotDistance) continue;
            if (BetterEntity(m, *pick[i])) { pick[i] = &m; at[i] = a; }
            twin = true;
            break;
        }
        if (!twin) { pick.push_back(&m); at.push_back(a); }
    }
    std::vector<CampMember> out;
    out.reserve(pick.size());
    for (size_t i = 0; i < pick.size(); ++i) {
        const MonsterSnapshot& s = *pick[i];
        CampMember c;
        c.id = s.x.cfgId; c.baseHp = s.x.cfgBaseHp;
        // the spawn point's own death flag is only consulted for a creep without HP numbers: there is nothing else to judge it by
        c.dead = SnapDead(s) || (!s.hpKnown && s.x.haveBorn && s.x.bornDead);
        c.hpKnown = s.hpKnown; c.hp = s.hp; c.hpMax = s.hpMax;
        c.pos = SnapDrawPos(s); c.anchor = at[i];
        c.posOk = !(c.pos.x == 0.0f && c.pos.y == 0.0f && c.pos.z == 0.0f);
        c.basicId = s.x.bornBasicId;
        std::memcpy(c.code, s.code, sizeof c.code);
        out.push_back(c);
    }
    return out;
}

// Single-link grouping by ground distance. Returns for every member the index of its group (0..groups-1).
inline std::vector<int> GroupCreeps(const std::vector<CampMember>& c, float radius, int& groups) {
    std::vector<int> g(c.size(), -1);
    groups = 0;
    std::vector<size_t> todo;
    for (size_t i = 0; i < c.size(); ++i) {
        if (g[i] >= 0) continue;
        g[i] = groups;
        todo.assign(1, i);
        while (!todo.empty()) {
            const size_t a = todo.back(); todo.pop_back();
            for (size_t b = 0; b < c.size(); ++b)
                if (g[b] < 0 && GroundDistance(c[a].anchor, c[b].anchor) <= radius) { g[b] = groups; todo.push_back(b); }
        }
        ++groups;
    }
    return g;
}

struct SideInfo {
    bool haveFountains = false;
    Vec3 mine, theirs;        // my fountain / the enemy fountain
};

class CampTracker {
public:
    void ResetMatch() { st_.clear(); }

    // mons: this frame's wild monsters. gameNames: monster id -> the game's own display name (may be empty).
    // Does nothing but clear `out` when the frame has no creep at all (loading, match end), so camps are not "cleared" by an empty list.
    void Update(const std::vector<MonsterSnapshot>& mons, uint32_t now, bool haveNow, float radius, const SideInfo& si, CreepBook& book,
                const std::unordered_map<int32_t, std::string>& gameNames, std::vector<CampView>& out, const std::vector<SpawnTimer>* timers = nullptr) {
        out.clear();
        std::vector<CampMember> creeps = CollectCreeps(mons);
        if (timers)   // the game's logic knows every spawn, also in fog: a pending spawn means the creep is not there
            for (CampMember& c : creeps)
                if (const SpawnTimer* t = FindSpawnTimer(*timers, c.basicId, c.anchor)) { c.dead = true; c.waiting = true; c.respawnMs = t->remainMs; }
        if (creeps.empty()) return;
        int groups = 0;
        const std::vector<int> gid = GroupCreeps(creeps, radius, groups);
        std::vector<bool> used(st_.size(), false);
        for (int g = 0; g < groups; ++g) {
            CampView v;
            Vec3 sum{};
            for (size_t i = 0; i < creeps.size(); ++i) {
                if (gid[i] != g) continue;
                v.m.push_back(creeps[i]);
                sum.x += creeps[i].anchor.x; sum.y += creeps[i].anchor.y; sum.z += creeps[i].anchor.z;
                if (!creeps[i].dead) ++v.alive;
            }
            const float n = static_cast<float>(v.m.size());
            v.spot = Vec3{sum.x / n, sum.y / n, sum.z / n};
            v.state = v.alive == 0 ? CampState::Dead : (v.alive == static_cast<int>(v.m.size()) ? CampState::Alive : CampState::Partial);
            // which remembered camp is this? the nearest one not yet claimed, within the grouping radius
            int best = -1;
            float bd = radius;
            for (size_t k = 0; k < st_.size(); ++k) {
                if (used[k]) continue;
                const float d = GroundDistance(st_[k].spot, v.spot);
                if (d <= bd) { bd = d; best = static_cast<int>(k); }
            }
            if (best < 0) {
                if (st_.size() >= cfg::kMaxCamps) continue;
                st_.push_back(St{}); used.push_back(false);
                best = static_cast<int>(st_.size()) - 1;
            }
            used[best] = true;
            St& st = st_[best];
            for (const CampMember& m : v.m)
                if (st.primaryId < 0 || m.baseHp > st.primaryHp || (m.baseHp == st.primaryHp && m.id < st.primaryId)) { st.primaryId = m.id; st.primaryHp = m.baseHp; }
            st.spot = v.spot;
            st.ids.clear();
            for (const CampMember& m : v.m) st.ids.push_back(m.id);
            for (const CampMember& m : v.m) {   // every spawn point ever seen at this camp (kept when entities leave the list)
                if (m.basicId <= 0) continue;
                bool known = false;
                for (const Ref& r : st.refs) if (r.basicId == m.basicId) known = true;
                if (!known && st.refs.size() < 8) st.refs.push_back(Ref{m.basicId, m.id, m.anchor});
            }
            Finish(v, st, now, haveNow, si, book, gameNames, timers);
            out.push_back(std::move(v));
        }
        // camps whose entities are gone from the list: seen alive before -> they count as cleared and keep their marker and timer
        for (size_t k = 0; k < used.size(); ++k) {
            if (used[k] || !st_[k].everAlive) continue;
            CampView v;
            v.state = CampState::Dead;
            v.spot = st_[k].spot;
            Finish(v, st_[k], now, haveNow, si, book, gameNames, timers);
            out.push_back(std::move(v));
        }
    }

private:
    struct Ref { int32_t basicId, monsterId; Vec3 spot; };
    struct St {
        std::vector<Ref> refs;
        Vec3 spot;
        int32_t primaryId = -1, primaryHp = -1;
        std::vector<int32_t> ids;
        bool had = false, wasAllDead = false, everAlive = false, clearSeen = false;
        uint32_t clearedAt = 0;
    };

    static void Finish(CampView& v, St& st, uint32_t now, bool haveNow, const SideInfo& si, CreepBook& book, const std::unordered_map<int32_t, std::string>& gameNames,
                       const std::vector<SpawnTimer>* timers) {
        v.primaryId = st.primaryId;
        // label: the confirmed camp name of the naming monster, else of any member, else the game's name, else the id
        const std::string* tag = book.Label(st.primaryId);
        for (size_t i = 0; !tag && i < st.ids.size(); ++i) tag = book.Label(st.ids[i]);
        if (tag) { v.label = *tag; v.type = CampTypeFromLabel(*tag); }
        else {
            const auto nm = gameNames.find(st.primaryId);
            if (nm != gameNames.end() && !nm->second.empty()) v.label = nm->second;
            else { char b[32]; std::snprintf(b, sizeof b, "Creep %d", st.primaryId); v.label = b; }
        }
        if (si.haveFountains) {
            const float a = GroundDistance(v.spot, si.mine), b = GroundDistance(v.spot, si.theirs);
            v.sideKnown = true;
            v.middle = std::fabs(a - b) <= cfg::kMiddleBand * (a + b);
            v.ally = !v.middle && a < b;
        }
        const uint32_t builtIn = v.type >= 0 ? kCampRespawnDefaultMs[v.type] : 0;
        if (v.state != CampState::Dead) {
            if (!timers && st.had && st.wasAllDead && st.clearSeen && haveNow && now >= st.clearedAt && !builtIn) book.SetPeriod(st.primaryId, now - st.clearedAt);
            st.everAlive = true;
            st.clearSeen = false;
        } else {
            if (st.had && !st.wasAllDead && st.everAlive && haveNow) { st.clearSeen = true; st.clearedAt = now; }
            v.clearSeen = st.clearSeen;
            if (st.clearSeen && haveNow && now >= st.clearedAt) {
                v.deadForMs = now - st.clearedAt;
                v.periodMs = timers ? 0 : (builtIn ? builtIn : book.Period(st.primaryId));
                if (v.periodMs) { v.timerKnown = true; v.respawnInMs = v.periodMs > v.deadForMs ? v.periodMs - v.deadForMs : 0; }
            }
        }
        if (v.state == CampState::Dead && timers) {
            // the camp's countdown is that of its naming creep; when that spawn point has none pending, the earliest of the camp's others
            const SpawnTimer* pick = nullptr;
            bool pickPrimary = false;
            for (const Ref& r : st.refs) {
                const SpawnTimer* t = FindSpawnTimer(*timers, r.basicId, r.spot);
                if (!t) continue;
                const bool prim = r.monsterId == st.primaryId;
                if (!pick || (prim && !pickPrimary) || (prim == pickPrimary && t->remainMs < pick->remainMs)) { pick = t; pickPrimary = prim; }
            }
            if (pick) { v.timerKnown = true; v.fromGame = true; v.respawnInMs = pick->remainMs; v.periodMs = static_cast<uint32_t>(pick->waitMs); }
        }
        st.wasAllDead = v.state == CampState::Dead;
        st.had = true;
    }

    std::vector<St> st_;
};

// One diagnostics line per camp: "Purple Buff ally @31,40: 2002/5400 A | 2003/1200 D  partial"
inline std::string CampLine(const CampView& v) {
    char b[640];
    int n = std::snprintf(b, sizeof b, "%s %s @%.0f,%.0f:", v.label.c_str(), !v.sideKnown ? "?" : (v.middle ? "mid" : (v.ally ? "ally" : "foe")), v.spot.x, v.spot.z);
    for (size_t i = 0; i < v.m.size() && n > 0 && n < 500; ++i) {
        const CampMember& m = v.m[i];
        n += std::snprintf(b + n, sizeof b - n, "%s %d/%d %s", i ? " |" : "", m.id, m.baseHp, m.dead ? "D" : "A");
    }
    if (v.m.empty() && n > 0 && n < 500) n += std::snprintf(b + n, sizeof b - n, " gone from the list");
    if (n > 0 && n < 560) {
        if (v.state != CampState::Dead) std::snprintf(b + n, sizeof b - n, "  %s", v.state == CampState::Alive ? "alive" : "partial");
        else if (v.timerKnown) std::snprintf(b + n, sizeof b - n, "  respawn %s%us", v.fromGame ? "" : "~", (v.respawnInMs + 999) / 1000);
        else if (v.clearSeen) std::snprintf(b + n, sizeof b - n, "  dead %us (period unknown)", v.deadForMs / 1000);
        else std::snprintf(b + n, sizeof b - n, "  dead (death not seen)");
    }
    return b;
}

} // namespace esp
