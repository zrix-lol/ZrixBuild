#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
#include "camps.h"
#include "esp_logic.h"
#include "names.h"
#include "ult_alert.h"

namespace game {

enum class Status {
    NotInitialised,
    ModuleMissing,      // UnityFramework image not found in this process
    BuildMismatch,      // bundle version / UUID / __TEXT size / code fingerprint differs from offsets.h
    WaitingForBattle,   // build OK, but BattleManager class/instance not available yet (lobby, loading)
    Ready,
};

struct Frame {
    Status status = Status::NotInitialised;
    std::string message;                     // human-readable reason, shown in the overlay
    uint64_t moduleBase = 0;
    uint64_t battleManager = 0;
    bool haveLocal = false;
    esp::EntitySnapshot local;
    std::vector<esp::EntitySnapshot> players;  // excludes entities that failed validation
    uint32_t rejectedEntities = 0;
    bool haveCamera = false;
    float pixelW = 0, pixelH = 0;
    // Cooldown ESP (only filled when PollOptions::cooldowns)
    bool haveNow = false;
    uint32_t nowTime = 0;                      // LogicBattleManager.Instance.m_uiFrameTime
    uint32_t cdLayoutRejected = 0, cdClockRejected = 0, cdNoComp = 0;
    std::string cdMessage;
    std::string skillDebug;                    // local hero's skill rows / S-slots, for the Interface page
    // Draft Scout (only filled when PollOptions::draft)
    std::vector<esp::RoomPlayer> draft;
    std::string draftMessage;
    // Jungle creeps / Lord / Turtle (only filled when PollOptions::monsters)
    std::vector<esp::MonsterSnapshot> monsters;
    esp::MonsterStats monsterStats;
    std::string monsterMessage;                // why the list could not be read (empty when it was)
    uint32_t respawnPeriods = 0;               // how many respawn periods have been measured so far (bosses)
    // Jungle camps (only filled when PollOptions::monsters), grouped from the game's own spawn spots and monster ids
    std::vector<esp::CampView> camps;
    bool haveFountains = false;
    // Radar (only filled when PollOptions::mapCenter): midpoint of the two fountains
    // Auto-Retribution (only filled when PollOptions::retribution); 0 / empty = not read
    int32_t mySummonSkillId = 0, myLevel = 0;
    std::string mySummonName;
    int32_t retriDamage = 0;                   // the number on the Retribution button; 0 = not read (see retriWhy)
    std::string retriWhy;
    bool haveMapCenter = false;
    esp::Vec3 mapCenter;
    bool haveSpawnTimers = false;              // the game's pending spawns were read this frame
    std::vector<esp::SpawnTimer> spawnTimers;
    std::string spawnTimerMessage;             // why they could not be read
    std::vector<std::string> campLines;        // one diagnostics line per camp
    std::string creepReport;                   // non-empty only in the frame where a new monster id appeared (written to a file by the caller)
    // Display names for ids that appear in `players[].cds` and `draft` (only filled when PollOptions::names); missing id = not resolved
    std::unordered_map<int32_t, std::string> heroNames, spellNames;
    esp::NameStats nameStats;
    // Ultimate-ready alert (only filled when PollOptions::ultAlert); both allies and enemies, filter by .enemy at render/sound time
    std::vector<ultalert::Entry> ultAlerts;      // currently active toasts (within their TTL)
    std::vector<ultalert::Entry> ultAlertsNew;   // the subset that first fired this exact frame (one-shot cue, not repeated while they stay in ultAlerts)
};

struct PollOptions {
    bool cooldowns = false;
    bool draft = false;
    bool names = false;
    bool monsters = false;
    bool mapCenter = false;
    bool retribution = false;   // read my battle spell, its name and my level
    bool retriButton = false;   // also search the Retribution button for its number (only for the Button source / the Auto page)
    bool diagnostics = false;   // build the diagnostics texts and the creep report file content (only while they are on screen)
    bool ultAlert = false;      // track the false->true edge of every player's ultimate SkillToken (needs cooldowns too)
    float campRadius = cfg::kCampRadiusDefault;
};

// Owns no OS resources. All reads go through vm_read_overwrite, never raw dereference.
class Game {
public:
    // bundleVersion = CFBundleVersion of the running app. Does validation only; patches nothing.
    void Init(const std::string& bundleVersion);
    // Call on the main thread once per frame.
    void Poll(esp::PosSource src, const PollOptions& opt, Frame& out);
    // Camera.WorldToScreenPoint on the cached camera. Output: pixels, origin bottom-left, z = depth.
    bool WorldToScreen(const esp::Vec3& world, esp::Vec3& screenPx) const;
    // Camera.get/set_fieldOfView on the cached Camera.main (degrees). False when there is no camera or the value is not finite.
    bool GetCameraFov(float& deg) const;
    bool SetCameraFov(float deg) const;
    // Casts my battle spell toward `target` through the game's own ShowSelfPlayer.TryUseSkill. Main thread only.
    // False (with `why`) when a check fails; otherwise `result` is the game's SPELL_CAST_RESULT (0 = success).
    bool CastSpell(int32_t spellId, const esp::Vec3& me, const esp::Vec3& target, int& result, std::string& why);

private:
    bool ValidateBuild(const std::string& bundleVersion, std::string& why);
    bool ResolveBattleManagerClass(std::string& why);
    uint64_t FindBattleManagerInstance();
    bool ReadFrameClock(uint32_t& now, std::string& why);
    void ReadDraft(Frame& out);
    // Calls the game's own table accessors (main thread only). Returns false with a reason; never throws.
    bool ResolveRawName(esp::NameKind kind, int32_t id, std::string& raw, std::string& why);
    const std::string& NameOf(esp::NameKind kind, int32_t id);

    Status   status_ = Status::NotInitialised;
    std::string initMessage_;
    uint64_t base_ = 0;
    uint64_t bmClass_ = 0;
    uint64_t bmStatics_ = 0;
    uint64_t lbmClass_ = 0, lbmStatics_ = 0;  // LogicBattleManager (frame clock)
    uint64_t lbsClass_ = 0, lbsStatics_ = 0;  // LogicBattleScene (pending wild spawns)
    bool ReadGameSpawnTimers(std::vector<esp::SpawnTimer>& out, std::string& why);
    std::map<int32_t, esp::BossRef> bossRefs_;
    std::vector<int32_t> reportedTimers_;     // spawn ids already written to the creep report
    uint64_t bdClass_ = 0, bdStatics_ = 0;    // BattleData (UI bridge, for the Retribution button)
    uint64_t sdStatics_ = 0;                  // SystemData static fields (Draft Scout)
    esp::NameCache names_;
    esp::MonsterTracker tracker_;             // per-entity boss timers
    esp::CampTracker camps_;                  // camp-level state and respawn timers
    std::unordered_map<int32_t, uint64_t> monsterCfg_;  // monster id -> its config object, refreshed every frame (used by the name lookup)
    std::unordered_map<int32_t, std::string> reported_;  // monster id -> game name already written to the creep report
    esp::CreepBook book_;                     // no built-in names: camps show the game's own monster name; periods measured this session
    uint64_t lastBm_ = 0;                     // BattleManager instance of the match being tracked
    uint64_t ultLastBm_ = 0;                  // separate from lastBm_: resets ultTracker_ even when PollOptions::monsters is off
    ultalert::Tracker ultTracker_;
    bool ReadFountains(uint64_t bm, esp::PosSource src, esp::Vec3& a, esp::Vec3& b);
    esp::KlassCache klasses_;                 // class pointer -> "is a ShowWildMonster / ShowBoss"
    void*    camera_ = nullptr;
};

} // namespace game
