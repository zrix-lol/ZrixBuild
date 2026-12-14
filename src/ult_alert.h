// Ultimate-ready alert. Pure: no game, iOS or ImGui calls. Fed per-frame from the already-read cooldown/skill
// data (esp::SkillToken.ultimate, see esp_logic.h), so it needs no new offset: it only watches an edge in data
// the project already reads for the cooldown ESP.
#pragma once
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace ultalert {

inline constexpr uint32_t kDefaultTtlMs = 4000;   // how long a toast stays on screen once it fires

struct Entry {
    uint64_t addr = 0;
    std::string name;     // empty = unresolved (no hero/spell name table hit yet)
    bool enemy = true;
    uint32_t ageMs = 0;   // time since the alert triggered; the caller drops/fades it past its own TTL
};

// One entity, tracked by its ShowEntity address across frames. Call Observe() once per frame for every
// currently visible entity that has a resolved ultimate slot, then Tick() once per frame with the same clock.
class Tracker {
public:
    // Call once per frame, before any Observe() for that frame: flushes the PREVIOUS frame's JustTriggered()
    // (the caller already had its one chance to read it) and starts a fresh "seen" set for Tick() to prune by.
    void BeginFrame() {
        seen_.clear();
        justTriggered_.clear();
    }

    // ready = the entity's ultimate SkillToken.ready this frame. Fires only on a false -> true edge seen while
    // the entity was already known (so the very first sighting of an entity, or one whose ultimate becomes
    // readable only later, never fires a false alert from "no data yet" -> "ready").
    void Observe(uint64_t addr, bool ready, const std::string& name, bool enemy, uint32_t nowMs) {
        seen_.insert(addr);
        auto it = last_.find(addr);
        if (it == last_.end()) { last_[addr] = ready; return; }
        if (!it->second && ready) {
            triggered_.push_back({addr, name, enemy, 0});
            justTriggered_.push_back({addr, name, enemy, 0});
            triggeredAt_[addr] = nowMs;
        }
        it->second = ready;
    }

    // Call once per frame, after every Observe() for that frame: drops per-entity state for addresses not
    // Observe()'d this frame (dead/out of range/gone: a later re-sighting is then a fresh first sighting, never
    // a stale edge), and ages/expires active toasts. Leaves JustTriggered() untouched for the caller to read.
    void Tick(uint32_t nowMs, uint32_t ttlMs) {
        for (auto it = last_.begin(); it != last_.end();) {
            if (!seen_.count(it->first)) { triggeredAt_.erase(it->first); it = last_.erase(it); }
            else ++it;
        }
        for (size_t i = 0; i < triggered_.size();) {
            Entry& e = triggered_[i];
            const auto at = triggeredAt_.find(e.addr);
            const uint32_t since = at == triggeredAt_.end() ? ttlMs : (nowMs >= at->second ? nowMs - at->second : 0);
            if (since >= ttlMs) { triggered_.erase(triggered_.begin() + static_cast<long>(i)); continue; }
            e.ageMs = since;
            ++i;
        }
    }

    // A new match: every address is from the old BattleManager instance and may be reused for a different hero.
    void ResetMatch() {
        last_.clear();
        triggeredAt_.clear();
        triggered_.clear();
        justTriggered_.clear();
        seen_.clear();
    }

    const std::vector<Entry>& Active() const { return triggered_; }
    // Entries that first fired on the most recent Observe() batch (cleared by the next Tick()); for a one-shot
    // cue (sound/haptic) the caller should not repeat every frame the entry stays in Active().
    const std::vector<Entry>& JustTriggered() const { return justTriggered_; }

private:
    std::map<uint64_t, bool> last_;
    std::map<uint64_t, uint32_t> triggeredAt_;
    std::vector<Entry> triggered_, justTriggered_;
    std::set<uint64_t> seen_;
};

} // namespace ultalert
