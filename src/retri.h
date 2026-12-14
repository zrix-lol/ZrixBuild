// Auto-Retribution decision. Pure: no game, iOS or ImGui calls.
#pragma once
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include "camps.h"
#include "esp_logic.h"

namespace retri {

inline constexpr int32_t  kMaxHeroLevel = 30;      // sanity bound only
inline constexpr int32_t  kMaxDamage = 99999;      // sanity bound for the number on the button
inline constexpr size_t   kMaxCreepIds = 16;
inline constexpr uint32_t kRetryMs = 600;          // pause between two cast attempts; UNCALIBRATED

// Table = 750 + 150 * hero level, as published by mlbbguild (text supplied by the user, says "since patch 2.1.88"); NOT recovered from this
// build. It has no extra multiplier, while the game's own button number can be higher. Button = that number. Custom = typed by the user.
enum Source : int { kSourceTable = 0, kSourceButton = 1, kSourceCustom = 2 };
inline constexpr int32_t kTableBase = 750, kTablePerLevel = 150, kTableMaxLevel = 15;

inline int32_t TableDamage(int32_t level) {
    if (level < 1 || level > kMaxHeroLevel) return 0;
    return kTableBase + kTablePerLevel * (level < kTableMaxLevel ? level : kTableMaxLevel);   // the table ends at 15: never extrapolate upwards
}

struct Config {
    float margin = 0;            // fire only when HP <= damage - margin
    float range = 5.0f;          // world distance (centre to centre) to a creep; UNCALIBRATED
    float bossRange = 5.0f;      // same for Lord / Turtle, whose bodies are bigger; UNCALIBRATED
    bool lord = true, turtle = true;
    int source = kSourceTable;    // where the damage comes from: see Source
    float customBase = 0;         // custom damage at hero level 1; 0 = unset, never fires
    float customPerLevel = 0;     // added per level above 1 (0 = the same at every level)
    std::vector<int32_t> creeps;  // monster ids the user ticked
};

inline bool HasCreep(const Config& c, int32_t id) {
    for (int32_t v : c.creeps) if (v == id) return true;
    return false;
}
inline void ToggleCreep(Config& c, int32_t id) {
    for (size_t i = 0; i < c.creeps.size(); ++i) if (c.creeps[i] == id) { c.creeps.erase(c.creeps.begin() + static_cast<std::ptrdiff_t>(i)); return; }
    if (id > 0 && c.creeps.size() < kMaxCreepIds) c.creeps.push_back(id);
}
// The button's text is a plain integer. Anything else (empty, markup, 0, absurd) is rejected: 0 means "no damage known".
inline int32_t ParseDamage(const std::string& text) {
    if (text.empty() || text.size() > 5) return 0;
    int32_t v = 0;
    for (char c : text) {
        if (c < '0' || c > '9') return 0;
        v = v * 10 + (c - '0');
    }
    return v <= kMaxDamage ? v : 0;
}

// The damage the cast decision uses; 0 = unknown (never fires). No mode silently falls back to another.
inline float EffectiveDamage(const Config& c, int32_t buttonDamage, int32_t level) {
    if (c.source == kSourceTable) return static_cast<float>(TableDamage(level));
    if (c.source == kSourceButton) return buttonDamage > 0 ? static_cast<float>(buttonDamage) : 0.0f;
    if (c.source != kSourceCustom) return 0.0f;
    if (!(c.customBase > 0.0f) || !(c.customPerLevel >= 0.0f) || level < 1 || level > kMaxHeroLevel) return 0.0f;
    return c.customBase + c.customPerLevel * static_cast<float>(level - 1);
}

enum class Kind : int { Lord, Turtle, Creep };
struct Target { Kind kind = Kind::Creep; esp::Vec3 pos; int32_t hp = 0; float dist = 0; };

// True for "Retribution" and its prefixed forms; needs the game's English spell name.
inline bool IsRetributionName(const std::string& name) {
    std::string l;
    for (char c : name) l += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return l.find("retribution") != std::string::npos;
}

inline bool SpellReady(int32_t spellId, const std::vector<esp::Cooldown>& cds) {
    for (const auto& c : cds) if (c.spellId == spellId && c.remaining != 0) return false;
    return spellId > 0;
}

// Living objectives whose HP numbers are real. Creeps are only those whose monster id the user ticked.
inline std::vector<Target> Collect(const Config& c, const std::vector<esp::MonsterSnapshot>& monsters, const std::vector<esp::CampView>& camps) {
    std::vector<Target> out;
    for (const auto& m : monsters) {
        const bool lord = m.kind == esp::MonsterKind::Lord, turtle = m.kind == esp::MonsterKind::Turtle;
        if (!((lord && c.lord) || (turtle && c.turtle)) || m.isDead || m.dead || !m.hpKnown) continue;
        out.push_back(Target{lord ? Kind::Lord : Kind::Turtle, m.pos, m.hp, 0});
    }
    for (const auto& v : camps)
        for (const auto& m : v.m)
            if (HasCreep(c, m.id) && !m.dead && !m.waiting && m.hpKnown && m.posOk) out.push_back(Target{Kind::Creep, m.pos, m.hp, 0});
    return out;
}

inline float RangeFor(const Config& c, Kind k) { return k == Kind::Creep ? c.range : c.bossRange; }

// One line per Lord / Turtle for the Auto page: what is read and why it is (not) a cast target right now.
inline std::string ExplainBoss(const Config& c, float damage, const esp::Vec3& me, const esp::MonsterSnapshot& m) {
    const bool lord = m.kind == esp::MonsterKind::Lord;
    const float dist = esp::Distance(me, m.pos), range = c.bossRange, limit = damage - c.margin;
    char b[200];
    const char* verdict = "ready to cast";
    if (!(lord ? c.lord : c.turtle)) verdict = "switched off";
    else if (m.isDead || m.dead) verdict = "dead / not spawned";
    else if (!m.hpKnown || m.hp <= 0) verdict = "HP not received";
    else if (!(dist <= range)) verdict = "out of range";
    else if (!(damage > 0.0f)) verdict = "no damage number";
    else if (!(static_cast<float>(m.hp) <= limit)) verdict = "HP still too high";
    std::snprintf(b, sizeof b, "%s hp %d/%d, need <= %.0f, distance %.1f of %.1f: %s", lord ? "Lord" : "Turtle", m.hp, m.hpMax, limit > 0 ? limit : 0.0f, dist, range, verdict);
    return b;
}

// The lethal target in range with the highest priority (Lord, Turtle, creep), nearest first within a kind.
inline bool Pick(const Config& c, float damage, const esp::Vec3& me, std::vector<Target> targets, Target& out) {
    const float limit = damage - c.margin;
    if (!(damage > 0.0f) || !(limit > 0.0f)) return false;
    bool found = false;
    for (Target t : targets) {
        t.dist = esp::Distance(me, t.pos);
        if (t.hp <= 0 || !(static_cast<float>(t.hp) <= limit) || !(t.dist <= RangeFor(c, t.kind))) continue;
        if (!found || t.kind < out.kind || (t.kind == out.kind && t.dist < out.dist)) { out = t; found = true; }
    }
    return found;
}

// Finds my KeySkillExtraShowValue button and returns the number written on it; 0 with `why` otherwise. Read only.
template <class R>
int32_t ReadButtonDamage(R& mem, uint64_t bridge, uint64_t self, std::string& why) {
    uint64_t ui = 0;
    if (!esp::IsPlausiblePtr(bridge) || !esp::ReadPtr(mem, bridge + cfg::kBridge_UIKeySkill, ui)) { why = "skill buttons UI not found"; return 0; }
    std::vector<uint64_t> lists;
    for (uint32_t off : cfg::kUIKeySkill_Lists) { uint64_t l = 0; if (esp::ReadPtr(mem, ui + off, l)) lists.push_back(l); }
    uint64_t dict = 0;
    std::vector<esp::DictEntry> es;
    if (esp::ReadPtr(mem, ui + cfg::kUIKeySkill_InitSkill, dict) && esp::ReadDictEntries(mem, dict, cfg::kDictMaxEntries, es))
        for (const auto& e : es) lists.push_back(e.value);
    uint32_t seen = 0;
    for (uint64_t list : lists) {
        uint64_t items = 0;
        int32_t n = 0;
        if (!esp::ReadValue(mem, list + cfg::kListSize, n) || n <= 0 || n > static_cast<int32_t>(cfg::kMaxButtonList) || !esp::ReadPtr(mem, list + cfg::kListItems, items)) continue;
        for (int32_t i = 0; i < n; ++i) {
            uint64_t btn = 0, klass = 0, namePtr = 0, owner = 0, label = 0, text = 0;
            if (!esp::ReadPtr(mem, items + cfg::kArrayData + static_cast<uint64_t>(i) * 8, btn)) continue;
            ++seen;
            char name[40] = {};
            if (!esp::ReadPtr(mem, btn + cfg::kObjKlass, klass) || !esp::ReadValue(mem, klass + cfg::kIl2CppClassName, namePtr) || !esp::IsPlausibleAddr(namePtr) ||
                !esp::ReadCString(mem, namePtr, name, sizeof name) || std::string(name) != "KeySkillExtraShowValue") continue;
            if (!esp::ReadPtr(mem, btn + cfg::kButton_Owner, owner) || owner != self) continue;
            if (!esp::ReadPtr(mem, btn + cfg::kRetriButton_Label, label) || !esp::ReadPtr(mem, label + cfg::kUILabel_Text, text)) { why = "button has no damage label"; return 0; }
            const int32_t v = ParseDamage(esp::ReadIl2CppString(mem, text, 8));
            if (v <= 0) why = "button label is not a number yet";
            return v;
        }
    }
    why = "no damage button among " + std::to_string(seen) + " skill buttons";
    return 0;
}

} // namespace retri
