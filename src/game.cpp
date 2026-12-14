#include "retri.h"
#include "game.h"

#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <mach/mach.h>
#include <mach/vm_map.h>

#include <algorithm>
#include <cstdio>
#include <cmath>
#include <cstring>

using esp::Vec3;

namespace {

struct ProcMem {
    bool Read(uint64_t addr, void* dst, size_t n) {
        if (n == 0) return true;
        vm_size_t got = 0;
        const kern_return_t kr = vm_read_overwrite(mach_task_self(), static_cast<vm_address_t>(addr), n,
                                                   reinterpret_cast<vm_address_t>(dst), &got);
        return kr == KERN_SUCCESS && got == n;  // partial reads are failures
    }
};
ProcMem g_mem;

struct RawVec3 { float x, y, z; };  // 3 floats -> HFA in s0-s2 under AAPCS64, matches the dumped wrapper
using GetMainFn = void* (*)(const void* method);
using W2SFn     = RawVec3 (*)(void* camera, RawVec3 position, const void* method);
using IntGetFn  = int32_t (*)(void* camera, const void* method);
using GetInstanceFn = void* (*)(const void* method);
using HeroByIdFn    = void* (*)(void* self, int32_t id, const void* method);
using SkillByIdFn   = void* (*)(void* self, int32_t id, int32_t level, const void* method);
using DescByIdFn    = void* (*)(void* key, const void* method);
using FloatGetFn = float (*)(void* camera, const void* method);
using FloatSetFn = void (*)(void* camera, float value, const void* method);  // value in s0 under AAPCS64

bool EndsWith(const char* s, const char* suffix) {
    const size_t a = std::strlen(s), b = std::strlen(suffix);
    return a >= b && std::strcmp(s + a - b, suffix) == 0;
}

std::string UuidToString(const uint8_t u[16]) {
    char buf[40];
    std::snprintf(buf, sizeof buf, "%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X",
                  u[0], u[1], u[2], u[3], u[4], u[5], u[6], u[7], u[8], u[9], u[10], u[11], u[12], u[13], u[14], u[15]);
    return buf;
}

uint64_t FindModuleBase() {
    const uint32_t n = _dyld_image_count();
    for (uint32_t i = 0; i < n; ++i) {
        const char* name = _dyld_get_image_name(i);
        if (name && EndsWith(name, cfg::kModuleSuffix)) return reinterpret_cast<uint64_t>(_dyld_get_image_header(i));
    }
    return 0;
}

// Il2CppClass* slot -> verified class (by name) -> static_fields. Messages carry the values read, for the debug panel.
bool ResolveClassStatics(uint64_t base, const cfg::Rva& slot, const char* expectName, uint64_t& klass, uint64_t& statics, std::string& why) {
    char buf[200];
    if (!slot.set) { why = std::string(expectName) + " class slot RVA unset"; return false; }
    uint64_t k = 0;
    const bool slotRead = g_mem.Read(base + slot.value, &k, sizeof k);
    if (!slotRead || !esp::IsPlausiblePtr(k)) {
        std::snprintf(buf, sizeof buf, "%s: class slot (base+0x%llx) read=%d value=0x%llx empty/implausible", expectName,
                      static_cast<unsigned long long>(slot.value), slotRead ? 1 : 0, static_cast<unsigned long long>(k));
        why = buf;
        return false;
    }
    char name[48] = {};
    const size_t n = std::strlen(expectName) + 1;
    uint64_t namePtr = 0;
    const bool nameOk = n < sizeof name && esp::ReadValue(g_mem, k + cfg::kIl2CppClassName, namePtr) && esp::IsPlausibleAddr(namePtr) && g_mem.Read(namePtr, name, n);
    if (!nameOk || std::memcmp(name, expectName, n) != 0) {
        name[sizeof name - 1] = 0;
        std::snprintf(buf, sizeof buf, "%s: klass=0x%llx name='%.20s' does not match", expectName, static_cast<unsigned long long>(k), nameOk ? name : "?");
        why = buf;
        return false;
    }
    uint64_t st = 0;
    if (!esp::ReadPtr(g_mem, k + cfg::kIl2CppClassStaticFields, st)) {
        std::snprintf(buf, sizeof buf, "%s: static_fields (klass+0x%x) not allocated", expectName, cfg::kIl2CppClassStaticFields);
        why = buf;
        return false;
    }
    klass = k;
    statics = st;
    return true;
}

} // namespace

namespace game {

bool Game::ResolveRawName(esp::NameKind kind, int32_t id, std::string& raw, std::string& why) {
    if (!base_) { why = "module not mapped"; return false; }
    try {
        if (kind == esp::NameKind::Hero) {
            const auto getInst = reinterpret_cast<GetInstanceFn>(base_ + cfg::kCDataHeroGetInstance.value);
            const auto byId = reinterpret_cast<HeroByIdFn>(base_ + cfg::kCDataHeroGetValueById.value);
            void* inst = getInst(nullptr);
            if (!esp::IsPlausiblePtr(reinterpret_cast<uint64_t>(inst))) { why = "CData_Hero instance is null (tables not loaded yet)"; return false; }
            const uint64_t el = reinterpret_cast<uint64_t>(byId(inst, id, nullptr));
            if (!esp::IsPlausiblePtr(el)) { why = "no hero element for the id"; return false; }
            int32_t elId = 0;
            if (!esp::ReadValue(g_mem, el + cfg::kHeroElem_Id, elId) || elId != id) { why = "hero element m_ID != requested id (placeholder element)"; return false; }
            uint64_t s = 0;
            if (!esp::ReadValue(g_mem, el + cfg::kHeroElem_Name, s)) { why = "hero m_mName unreadable"; return false; }
            raw = esp::ReadIl2CppString(g_mem, s, cfg::kNameMaxChars);
            if (raw.empty()) { why = "hero m_mName empty"; return false; }
            return true;
        }
        if (kind == esp::NameKind::Monster) {
            const auto it = monsterCfg_.find(id);
            if (it == monsterCfg_.end()) { why = "monster config not in this frame"; return false; }
            const uint64_t el = it->second;
            int32_t elId = 0;
            if (!esp::ReadValue(g_mem, el + cfg::kCME_Id, elId) || elId != id) { why = "monster config m_ID changed"; return false; }
            uint64_t key = 0;
            if (!esp::ReadValue(g_mem, el + cfg::kCME_MonsterName, key) || !esp::IsPlausiblePtr(key)) { why = "monster m_MonsterName null"; return false; }
            // it may be a message key (like skill names) or plain text: try the game's translation first, then the string itself
            const auto desc = reinterpret_cast<DescByIdFn>(base_ + cfg::kShowMsgGetDescById.value);
            const uint64_t text = reinterpret_cast<uint64_t>(desc(reinterpret_cast<void*>(key), nullptr));
            if (esp::IsPlausiblePtr(text)) raw = esp::ReadIl2CppString(g_mem, text, cfg::kNameMaxChars);
            if (raw.empty()) raw = esp::ReadIl2CppString(g_mem, key, cfg::kNameMaxChars);
            if (raw.empty()) { why = "monster name text empty"; return false; }
            return true;
        }
        const auto getInst = reinterpret_cast<GetInstanceFn>(base_ + cfg::kCDataSkillGetInstance.value);
        const auto byId = reinterpret_cast<SkillByIdFn>(base_ + cfg::kCDataSkillGetByIdAndLevel.value);
        void* inst = getInst(nullptr);
        if (!esp::IsPlausiblePtr(reinterpret_cast<uint64_t>(inst))) { why = "CData_Skill instance is null (tables not loaded yet)"; return false; }
        const uint64_t el = reinterpret_cast<uint64_t>(byId(inst, id, cfg::kSpellNameLevel, nullptr));
        if (!esp::IsPlausiblePtr(el)) { why = "no skill element for id (level 1)"; return false; }
        int32_t elId = 0;
        if (!esp::ReadValue(g_mem, el + cfg::kSkillElem_Id, elId) || elId != id) { why = "skill element m_SkillID != requested id (placeholder element)"; return false; }
        uint64_t key = 0;
        if (!esp::ReadValue(g_mem, el + cfg::kSkillElem_Name, key) || !esp::IsPlausiblePtr(key)) { why = "skill m_SkillName null"; return false; }
        // m_SkillName is a message key; the game's own UI runs it through ShowMsgTool.GetDescByID before showing it.
        const auto desc = reinterpret_cast<DescByIdFn>(base_ + cfg::kShowMsgGetDescById.value);
        const uint64_t text = reinterpret_cast<uint64_t>(desc(reinterpret_cast<void*>(key), nullptr));
        if (esp::IsPlausiblePtr(text)) raw = esp::ReadIl2CppString(g_mem, text, cfg::kNameMaxChars);
        if (raw.empty()) raw = esp::ReadIl2CppString(g_mem, key, cfg::kNameMaxChars);  // key was already plain text
        if (raw.empty()) { why = "skill name text empty"; return false; }
        return true;
    } catch (...) {
        why = "managed exception while reading the table";
        return false;
    }
}

const std::string& Game::NameOf(esp::NameKind kind, int32_t id) {
    return names_.Get(kind, id, [this](esp::NameKind k, int32_t i, std::string& raw, std::string& why) { return ResolveRawName(k, i, raw, why); });
}

bool Game::ReadFrameClock(uint32_t& now, std::string& why) {
    if (!lbmClass_ && !ResolveClassStatics(base_, cfg::kLogicBattleManagerClassSlot, "LogicBattleManager", lbmClass_, lbmStatics_, why)) return false;
    uint64_t inst = 0, k = 0;
    if (!esp::ReadPtr(g_mem, lbmStatics_ + cfg::kLBM_StaticInstance, inst)) { why = "LogicBattleManager.Instance is null"; return false; }
    if (!esp::ReadValue(g_mem, inst + cfg::kObjKlass, k) || k != lbmClass_) { why = "LogicBattleManager.Instance klass mismatch"; return false; }
    if (!esp::ReadValue(g_mem, inst + cfg::kLBM_FrameTime, now)) { why = "m_uiFrameTime unreadable"; return false; }
    return true;
}

void Game::ReadDraft(Frame& out) {
    out.draft.clear();
    std::string why;
    if (!sdStatics_) {
        uint64_t klass = 0;
        if (!ResolveClassStatics(base_, cfg::kSystemDataClassSlot, "SystemData", klass, sdStatics_, why)) { out.draftMessage = why; sdStatics_ = 0; return; }
    }
    char buf[200];
    uint64_t battleId = 0, dict = 0;
    if (!esp::ReadValue(g_mem, sdStatics_ + cfg::kSD_BattleId, battleId) || !esp::ReadPtr(g_mem, sdStatics_ + cfg::kSD_RoomPlayerInfo, dict)) {
        out.draftMessage = "SystemData.m_RoomPlayerInfo not allocated yet";
        sdStatics_ = 0;  // statics may be re-created; resolve again next frame
        return;
    }
    uint64_t listPtr = 0;
    uint32_t dictCount = 0;
    if (!esp::FindRoomList(g_mem, dict, battleId, listPtr, dictCount)) {
        std::snprintf(buf, sizeof buf, "no room list for battleId=%llu (live dictionary entries: %u)", static_cast<unsigned long long>(battleId), dictCount);
        out.draftMessage = buf;
        return;
    }
    std::vector<uint64_t> ptrs;
    if (!esp::ReadListPtrs(g_mem, listPtr, cfg::kMaxRoomPlayers, ptrs)) { out.draftMessage = "room list not readable (size/capacity out of bounds)"; return; }
    uint32_t rejected = 0;
    for (uint64_t p : ptrs) {
        esp::RoomPlayer rp;
        if (esp::ReadRoomPlayer(g_mem, p, rp)) out.draft.push_back(std::move(rp));
        else ++rejected;
    }
    std::snprintf(buf, sizeof buf, "battleId=%llu players=%zu rejected=%u", static_cast<unsigned long long>(battleId), out.draft.size(), rejected);
    out.draftMessage = buf;
}

bool Game::ValidateBuild(const std::string& bundleVersion, std::string& why) {
    if (bundleVersion != cfg::gExpectedBundleVer) {
        why = "game version '" + bundleVersion + "' is not supported";
        return false;
    }
    mach_header_64 hdr{};
    if (!g_mem.Read(base_, &hdr, sizeof hdr) || hdr.magic != MH_MAGIC_64 || hdr.cputype != CPU_TYPE_ARM64 || hdr.sizeofcmds > 0x10000) {
        why = "module header unreadable or not arm64 Mach-O";
        return false;
    }
    std::vector<uint8_t> cmds(hdr.sizeofcmds);
    if (!g_mem.Read(base_ + sizeof hdr, cmds.data(), cmds.size())) { why = "load commands unreadable"; return false; }
    bool haveUuid = false, haveText = false;
    std::string uuid;
    uint64_t textSize = 0;
    size_t off = 0;
    for (uint32_t i = 0; i < hdr.ncmds; ++i) {
        if (off + sizeof(load_command) > cmds.size()) break;
        load_command lc{};
        std::memcpy(&lc, cmds.data() + off, sizeof lc);
        if (lc.cmdsize < sizeof lc || off + lc.cmdsize > cmds.size()) break;
        if (lc.cmd == LC_UUID && lc.cmdsize >= sizeof(uuid_command)) {
            uuid_command u{};
            std::memcpy(&u, cmds.data() + off, sizeof u);
            uuid = UuidToString(u.uuid);
            haveUuid = true;
        } else if (lc.cmd == LC_SEGMENT_64 && lc.cmdsize >= sizeof(segment_command_64)) {
            segment_command_64 sc{};
            std::memcpy(&sc, cmds.data() + off, sizeof sc);
            if (std::strncmp(sc.segname, "__TEXT", 16) == 0) { textSize = sc.vmsize; haveText = true; }
        }
        off += lc.cmdsize;
    }
    if (!haveUuid || uuid != cfg::gExpectedUuid) { why = "LC_UUID is " + (haveUuid ? uuid : std::string("missing")) + ", expected " + cfg::gExpectedUuid; return false; }
    if (!haveText || textSize != cfg::gExpectedTextVmSize) { why = "__TEXT vmsize differs from the measured build"; return false; }

    for (const auto& fp : cfg::gFingerprints) {
        uint8_t got[16] = {};
        if (!g_mem.Read(base_ + fp.rva, got, fp.len) || std::memcmp(got, fp.bytes, fp.len) != 0) {
            why = std::string("code fingerprint mismatch at ") + fp.what;
            return false;
        }
    }
    return true;
}

void Game::Init(const std::string& bundleVersion) {
    base_ = FindModuleBase();
    if (!base_) { status_ = Status::ModuleMissing; initMessage_ = "UnityFramework not loaded in this process"; return; }
    std::string why;
    if (!ValidateBuild(bundleVersion, why)) { status_ = Status::BuildMismatch; initMessage_ = why; return; }
    status_ = Status::WaitingForBattle;
    initMessage_ = "build validated, waiting for BattleManager";
}

bool Game::ResolveBattleManagerClass(std::string& why) {
    if (!cfg::kBattleManagerClassSlot.set) { why = "BattleManager class slot RVA unset"; return false; }
    char buf[160];
    uint64_t klass = 0;
    const bool slotRead = g_mem.Read(base_ + cfg::kBattleManagerClassSlot.value, &klass, sizeof klass);
    if (!slotRead || !esp::IsPlausiblePtr(klass)) {
        std::snprintf(buf, sizeof buf, "[1/4] class slot (base+0x%llx) read=%d value=0x%llx: empty/implausible (metadata not initialised?)",
                      static_cast<unsigned long long>(cfg::kBattleManagerClassSlot.value), slotRead ? 1 : 0, static_cast<unsigned long long>(klass));
        why = buf;
        return false;
    }
    uint64_t namePtr = 0;
    char name[24] = {};
    // const char* is not 8-byte aligned, so ReadPtr (which enforces alignment) must not be used here.
    const bool nameOk = esp::ReadValue(g_mem, klass + cfg::kIl2CppClassName, namePtr) && esp::IsPlausibleAddr(namePtr) && g_mem.Read(namePtr, name, 14);
    if (!nameOk || std::strncmp(name, "BattleManager", 14) != 0) {
        name[sizeof name - 1] = 0;
        std::snprintf(buf, sizeof buf, "[2/4] klass=0x%llx name ptr=0x%llx name='%.14s': not BattleManager (wrong Il2CppClass::name offset or wrong slot?)",
                      static_cast<unsigned long long>(klass), static_cast<unsigned long long>(namePtr), nameOk ? name : "?");
        why = buf;
        return false;
    }
    uint64_t statics = 0;
    if (!esp::ReadPtr(g_mem, klass + cfg::kIl2CppClassStaticFields, statics)) {
        std::snprintf(buf, sizeof buf, "[3/4] klass=0x%llx static_fields (klass+0x%x) not a valid pointer", static_cast<unsigned long long>(klass), cfg::kIl2CppClassStaticFields);
        why = buf;
        return false;
    }
    bmClass_ = klass;
    bmStatics_ = statics;
    return true;
}

uint64_t Game::FindBattleManagerInstance() {
    // Preferred: the dumped offset. Fallback: any of the first N static qwords that is an object whose klass == BattleManager.
    auto isInstance = [&](uint64_t obj) {
        uint64_t k = 0;
        return esp::IsPlausiblePtr(obj) && esp::ReadValue(g_mem, obj + cfg::kObjKlass, k) && k == bmClass_;
    };
    uint64_t obj = 0;
    if (esp::ReadValue(g_mem, bmStatics_ + cfg::kBattleManagerStaticInstance, obj) && isInstance(obj)) return obj;
    for (uint32_t i = 0; i < cfg::kStaticScanQwords; ++i) {
        if (esp::ReadValue(g_mem, bmStatics_ + i * 8, obj) && isInstance(obj)) return obj;
    }
    return 0;
}

bool Game::ReadGameSpawnTimers(std::vector<esp::SpawnTimer>& out, std::string& why) {
    out.clear();
    if (!lbsClass_ && !ResolveClassStatics(base_, cfg::kLogicBattleSceneClassSlot, "LogicBattleScene", lbsClass_, lbsStatics_, why)) return false;
    uint64_t scene = 0, mgr = 0, klass = 0, namePtr = 0;
    if (!esp::ReadPtr(g_mem, lbsStatics_ + cfg::kLBS_StaticInstance, scene)) { why = "LogicBattleScene.Instance is null"; return false; }
    if (!esp::ReadPtr(g_mem, scene + cfg::kLBS_WildBornMgr, mgr)) { why = "LogicBattleScene.m_WildBornMgr is null"; return false; }
    char name[24] = {};
    if (!esp::ReadValue(g_mem, mgr + cfg::kObjKlass, klass) || !esp::IsPlausiblePtr(klass) || !esp::ReadValue(g_mem, klass + cfg::kIl2CppClassName, namePtr) ||
        !esp::IsPlausibleAddr(namePtr) || !esp::ReadCString(g_mem, namePtr, name, sizeof name) || !std::strstr(name, "WildBornMgr")) {
        why = std::string("m_WildBornMgr has an unexpected class '") + name + "'";
        return false;
    }
    if (!esp::ReadSpawnTimers(g_mem, mgr, out)) { why = "m_lFactoryList is unreadable or its entries are implausible"; return false; }
    return true;
}

bool Game::ReadFountains(uint64_t bm, esp::PosSource src, esp::Vec3& a, esp::Vec3& b) {
    const uint32_t posOff = src == esp::PosSource::Unity ? cfg::kSE_UnityCachePosition : cfg::kSE_CachePosition;
    uint64_t pa = 0, pb = 0;
    if (!esp::ReadPtr(g_mem, bm + cfg::kBM_CampAFountain, pa) || !esp::ReadPtr(g_mem, bm + cfg::kBM_CampBFountain, pb)) return false;
    if (!esp::ReadValue(g_mem, pa + posOff, a) || !esp::ReadValue(g_mem, pb + posOff, b)) return false;
    // two real, distinct fountains: finite, plausible and not on top of each other
    return esp::IsPlausibleWorld(a) && esp::IsPlausibleWorld(b) && esp::Distance(a, b) > 1.0f;
}

void Game::Poll(esp::PosSource src, const PollOptions& opt, Frame& out) {
    out.status = status_;
    out.message = initMessage_;
    out.moduleBase = base_;
    out.battleManager = 0;
    out.haveLocal = false;
    out.players.clear();
    out.rejectedEntities = 0;
    out.haveCamera = false;
    if (status_ == Status::NotInitialised || status_ == Status::ModuleMissing || status_ == Status::BuildMismatch) return;

    struct StatsOnExit { Frame& o; const esp::NameCache& n; ~StatsOnExit() { o.nameStats = n.Stats(); } } statsOnExit{out, names_};
    out.heroNames.clear();
    out.spellNames.clear();
    if (opt.names) names_.BeginFrame(cfg::kNameBudgetPerFrame);

    out.draft.clear();
    if (opt.draft) ReadDraft(out);  // draft happens before a match exists, so this is independent of BattleManager
    if (opt.names) {
        for (const auto& p : out.draft) {
            if (p.heroId) { const std::string& n = NameOf(esp::NameKind::Hero, static_cast<int32_t>(p.heroId)); if (!n.empty()) out.heroNames[static_cast<int32_t>(p.heroId)] = n; }
            if (p.summonSkillId > 0) { const std::string& n = NameOf(esp::NameKind::Spell, p.summonSkillId); if (!n.empty()) out.spellNames[p.summonSkillId] = n; }
        }
    }

    std::string why;
    if (!bmClass_ && !ResolveBattleManagerClass(why)) { out.status = Status::WaitingForBattle; out.message = why; return; }
    const uint64_t bm = FindBattleManagerInstance();
    if (!bm) lastBm_ = 0;
    if (!bm) {
        // [4/4] Dump the first static qwords so the real Instance slot can be identified from the panel.
        char buf[320];
        int n = std::snprintf(buf, sizeof buf, "[4/4] no BattleManager instance; klass=0x%llx statics=0x%llx first qwords:",
                              static_cast<unsigned long long>(bmClass_), static_cast<unsigned long long>(bmStatics_));
        for (uint32_t i = 0; i < cfg::kStaticScanQwords && n > 0 && static_cast<size_t>(n) < sizeof buf; ++i) {
            uint64_t q = 0;
            const bool ok = g_mem.Read(bmStatics_ + i * 8, &q, sizeof q);
            n += std::snprintf(buf + n, sizeof buf - n, " +%x=%s%llx", i * 8, ok ? "" : "ERR:", static_cast<unsigned long long>(q));
        }
        uint64_t inst = 0;
        const bool instRead = esp::ReadValue(g_mem, bmStatics_ + cfg::kBattleManagerStaticInstance, inst);
        out.status = Status::WaitingForBattle;
        out.message = std::string(buf) + (instRead ? "\nInstance: " + esp::DescribeInstance(g_mem, inst, bmClass_) : std::string("\nInstance: static slot unreadable"));
        camera_ = nullptr;
        return;
    }
    out.battleManager = bm;

    uint64_t localPtr = 0;
    if (esp::ReadPtr(g_mem, bm + cfg::kBM_LocalPlayerShow, localPtr) && esp::ReadEntity(g_mem, localPtr, src, out.local)) out.haveLocal = true;

    std::vector<uint64_t> ptrs;
    uint64_t listPtr = 0;
    if (!esp::ReadPtr(g_mem, bm + cfg::kBM_ShowPlayers, listPtr) || !esp::ReadListPtrs(g_mem, listPtr, cfg::kMaxPlayers, ptrs)) {
        out.status = Status::WaitingForBattle;
        char buf[160];
        std::snprintf(buf, sizeof buf, "[list] bm=0x%llx m_ShowPlayers(+0x%x) ptr=0x%llx: not a readable List (size>%u or bad items array)",
                      static_cast<unsigned long long>(bm), cfg::kBM_ShowPlayers, static_cast<unsigned long long>(listPtr), cfg::kMaxPlayers);
        out.message = buf;
        return;
    }
    out.players.reserve(ptrs.size());
    for (uint64_t p : ptrs) {
        esp::EntitySnapshot e;
        if (esp::ReadEntity(g_mem, p, src, e)) out.players.push_back(std::move(e));
        else ++out.rejectedEntities;
    }

    // Frame clock (needed by cooldowns and by creep respawn timers).
    if (opt.cooldowns || opt.monsters) {
        std::string why;
        out.haveNow = ReadFrameClock(out.nowTime, why);
        if (!out.haveNow) out.cdMessage = why;
    }

    out.monsters.clear();
    out.monsterMessage.clear();
    out.monsterStats = esp::MonsterStats{};
    out.camps.clear();
    out.campLines.clear();
    out.creepReport.clear();
    out.haveFountains = false;
    out.haveMapCenter = false;
    out.mySummonSkillId = 0;
    out.myLevel = 0;
    out.mySummonName.clear();
    out.retriDamage = 0;
    out.retriWhy.clear();
    if (opt.retribution) {
        uint64_t self = 0;
        int32_t id = 0, level = 0;
        if (esp::ReadPtr(g_mem, bm + cfg::kBM_LocalPlayerShow, self) && esp::ReadValue(g_mem, self + cfg::kSP_SummonSkillId, id) &&
            esp::ReadValue(g_mem, self + cfg::kSE_Level, level) && id > 0 && level >= 1 && level <= retri::kMaxHeroLevel) {
            out.mySummonSkillId = id;
            out.myLevel = level;
            if (opt.names) out.mySummonName = NameOf(esp::NameKind::Spell, id);

            // the damage number the game itself writes on the button; only trusted while the setting that refreshes it is on
            std::string why;
            uint64_t bridge = 0, setting = 0, klass = 0;
            uint8_t shown = 0;
            if (!opt.retriButton) {
                // not needed: skip the whole button search
            } else if (!bdClass_ && !ResolveClassStatics(base_, cfg::kBattleDataClassSlot, "BattleData", bdClass_, bdStatics_, why)) {
                out.retriWhy = why;
            } else if (!sdStatics_ && !ResolveClassStatics(base_, cfg::kSystemDataClassSlot, "SystemData", klass, sdStatics_, why)) {
                out.retriWhy = why;
                sdStatics_ = 0;
            } else if (!esp::ReadPtr(g_mem, sdStatics_ + cfg::kSystemData_Setting, setting) || !esp::ReadValue(g_mem, setting + cfg::kSetting_MonsterLife, shown)) {
                out.retriWhy = "game settings not readable";
            } else if (shown != 1) {
                out.retriWhy = "the game setting that shows the number on the button is OFF (m_bMonsterLife)";
            } else if (!esp::ReadPtr(g_mem, bdStatics_ + cfg::kBattleData_Bridge, bridge)) {
                out.retriWhy = "battle UI not ready";
            } else {
                out.retriDamage = retri::ReadButtonDamage(g_mem, bridge, self, out.retriWhy);
            }
        }
    }
    if (opt.mapCenter) {
        esp::Vec3 a, b;
        if (ReadFountains(bm, src, a, b)) {
            out.mapCenter = esp::Vec3{(a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, (a.z + b.z) * 0.5f};
            out.haveMapCenter = true;
        }
    }
    out.haveSpawnTimers = false;
    out.spawnTimers.clear();
    out.spawnTimerMessage.clear();
    if (opt.monsters) {
        if (bm != lastBm_) {            // a new match: forget per-match state
            lastBm_ = bm;
            tracker_.ResetMatch();
            camps_.ResetMatch();
            monsterCfg_.clear();
            reported_.clear();
            bossRefs_.clear();
            reportedTimers_.clear();
        }
        out.haveSpawnTimers = ReadGameSpawnTimers(out.spawnTimers, out.spawnTimerMessage);
        if (!esp::ReadMonsters(g_mem, bm, src, klasses_, out.monsters, out.monsterStats)) {
            char mb[160];
            std::snprintf(mb, sizeof mb, "m_ShowMonsters (BattleManager+0x%x) not readable: list size %u, limit %u", cfg::kBM_ShowMonsters, out.monsterStats.listSize, cfg::kMaxMonsters);
            out.monsterMessage = mb;
        } else {
            tracker_.Update(out.monsters, out.nowTime, out.haveNow);
            for (const auto& m : out.monsters) if (m.isDead) ++out.monsterStats.dead; else ++out.monsterStats.alive;
            esp::SideInfo si;
            const int myCamp = out.haveLocal ? out.local.camp : 0;
            esp::Vec3 fa, fb;
            if ((myCamp == 1 || myCamp == 2) && ReadFountains(bm, src, fa, fb)) {
                si.haveFountains = true;
                si.mine = myCamp == 1 ? fa : fb;
                si.theirs = myCamp == 1 ? fb : fa;
            }
            out.haveFountains = si.haveFountains;

            // monster ids present in this match, and the game's own name for each
            monsterCfg_.clear();
            for (const auto& m : out.monsters)
                if (m.kind == esp::MonsterKind::Creep && !esp::IsPhantom(m) && m.x.cfgId > 0) monsterCfg_[m.x.cfgId] = m.x.cfgPtr;
            std::unordered_map<int32_t, std::string> gameNames;
            if (opt.names)
                for (const auto& kv : monsterCfg_) {
                    const std::string& n = NameOf(esp::NameKind::Monster, kv.first);
                    if (!n.empty()) gameNames[kv.first] = n;
                }

            camps_.Update(out.monsters, out.nowTime, out.haveNow, opt.campRadius, si, book_, gameNames, out.camps, out.haveSpawnTimers ? &out.spawnTimers : nullptr);
            if (opt.diagnostics)
                for (const auto& v : out.camps) out.campLines.push_back(esp::CampLine(v));

            if (out.haveSpawnTimers) esp::ApplyBossTimers(out.monsters, out.spawnTimers, bossRefs_);

            // report file: rewritten when a new monster id shows up or a name gets resolved
            bool changed = false;
            if (opt.diagnostics) for (const auto& kv : monsterCfg_) {
                const auto nm = gameNames.find(kv.first);
                const std::string name = nm != gameNames.end() ? nm->second : std::string();
                const auto it = reported_.find(kv.first);
                if (it == reported_.end() || it->second != name) { reported_[kv.first] = name; changed = true; }
            }
            if (opt.diagnostics) for (const auto& t : out.spawnTimers)
                if (std::find(reportedTimers_.begin(), reportedTimers_.end(), t.basicId) == reportedTimers_.end()) { reportedTimers_.push_back(t.basicId); changed = true; }
            if (changed) {
                std::string& r = out.creepReport;
                r = "REZ - EXPLOIT creep report (current match). id / base HP / config type / game name / born basic id / spawn spot x,z / raw code\n";
                for (const auto& m : out.monsters) {
                    char line[320];
                    std::snprintf(line, sizeof line, "id=%d baseHp=%d type=%d name='%s' basic=%d born=%s%.2f,%.2f pos=%.2f,%.2f [%s]%s\n", m.x.cfgId, m.x.cfgBaseHp, m.x.cfgType,
                                  gameNames.count(m.x.cfgId) ? gameNames[m.x.cfgId].c_str() : "", m.x.bornBasicId, m.x.haveBorn ? "" : "none ", m.x.bornPos.x, m.x.bornPos.z,
                                  m.pos.x, m.pos.z, m.code, esp::IsPhantom(m) ? " helper" : "");
                    r += line;
                }
                for (const std::string& l : out.campLines) r += "camp " + l + "\n";
                r += out.haveSpawnTimers ? "game spawn timers: read\n" : "game spawn timers: NOT read: " + out.spawnTimerMessage + "\n";
                for (const auto& t : out.spawnTimers) {
                    char line[160];
                    std::snprintf(line, sizeof line, "timer basic=%d wait=%dms elapsed=%dms remain=%ums death=%d spot=%.2f,%.2f\n", t.basicId, t.waitMs, t.durMs, t.remainMs, t.death ? 1 : 0, t.pos.x, t.pos.z);
                    r += line;
                }
            }
        }
    }
    out.respawnPeriods = tracker_.KnownPeriods();

    if (opt.cooldowns && out.haveNow) {
        esp::CooldownStats st;
        std::vector<esp::SkillRow> rows;
        std::vector<bool> big;
        for (auto& e : out.players) {
            esp::ReadCooldowns(g_mem, e.addr, out.nowTime, e.cds, st);
            if (esp::ReadSkillRows(g_mem, e.addr, rows)) esp::ActiveSkillSlots(rows, e.skillSlots, big);
            esp::BuildSkillTokens(e.skillSlots, e.cds, big, e.skills);
            int32_t spell = 0;
            e.spellId = 0;
            e.spellRemaining = 0;
            if (esp::ReadValue(g_mem, e.addr + cfg::kSP_SummonSkillId, spell) && spell > 0 && spell < 10000000) {
                e.spellId = spell;
                for (const auto& c : e.cds) if (c.spellId == spell) { e.spellRemaining = c.remaining; break; }
                if (opt.names) { const std::string& n = NameOf(esp::NameKind::Spell, spell); if (!n.empty()) out.spellNames[spell] = n; }
            }
            if (opt.diagnostics && (e.addr == out.local.addr || e.self)) {
                // Calibration line for the Interface page: the local hero's rows (id/useType, * = big) and the resulting slots.
                std::string d = "rows:";
                for (const auto& r : rows) { char b[32]; std::snprintf(b, sizeof b, " %d/u%d%s", r.id, r.useType, r.big ? "*" : ""); d += b; }
                d += rows.empty() ? " unreadable" : "  slots:";
                for (size_t i = 0; i < e.skillSlots.size(); ++i) { char b[24]; std::snprintf(b, sizeof b, " S%zu=%d", i + 1, e.skillSlots[i]); d += b; }
                // cooldown entries the game holds right now (id=seconds left): shows which ids really belong to the buttons
                d += "\ncd ids:";
                for (const auto& c : e.cds) { char b[32]; std::snprintf(b, sizeof b, " %d=%.1f", c.spellId, c.remaining / 1000.0f); d += b; }
                if (e.cds.empty()) d += " none";
                char sp[48];
                std::snprintf(sp, sizeof sp, "\nbattle spell id: %d", e.spellId);
                d += sp;
                out.skillDebug = d;
            }
        }
        out.cdLayoutRejected = st.layoutRejected;
        out.cdClockRejected = st.clockRejected;
        out.cdNoComp = st.compMissing ? 1u : 0u;
        if (opt.names) {
            for (const auto& e : out.players)
                for (const auto& c : e.cds) {
                    if (c.remaining == 0 || c.spellId <= 0 || out.spellNames.count(c.spellId)) continue;
                    const std::string& n = NameOf(esp::NameKind::Spell, c.spellId);
                    if (!n.empty()) out.spellNames[c.spellId] = n;
                }
        }
        if (opt.ultAlert) {
            if (bm != ultLastBm_) { ultLastBm_ = bm; ultTracker_.ResetMatch(); }   // new match: old addresses may now be a different hero
            ultTracker_.BeginFrame();
            for (const auto& e : out.players) {
                if (e.self) continue;   // the alert is about other heroes' ultimates, not mine
                const esp::SkillToken* ult = nullptr;
                for (const auto& t : e.skills) if (t.ultimate) { ult = &t; break; }
                if (ult) ultTracker_.Observe(e.addr, ult->ready, e.name, out.haveLocal && esp::IsEnemy(e, out.local), out.nowTime);
            }
            ultTracker_.Tick(out.nowTime, ultalert::kDefaultTtlMs);
            out.ultAlerts = ultTracker_.Active();
            out.ultAlertsNew = ultTracker_.JustTriggered();
        }
    }

    // Camera.main is an icall wrapper; safe to call on the main thread once Unity is running a match.
    const auto getMain = reinterpret_cast<GetMainFn>(base_ + cfg::kCameraGetMain.value);
    void* cam = getMain(nullptr);
    camera_ = esp::IsPlausiblePtr(reinterpret_cast<uint64_t>(cam)) ? cam : nullptr;
    if (camera_) {
        const auto pw = reinterpret_cast<IntGetFn>(base_ + cfg::kCameraPixelWidth.value);
        const auto ph = reinterpret_cast<IntGetFn>(base_ + cfg::kCameraPixelHeight.value);
        const int32_t w = pw(camera_, nullptr), h = ph(camera_, nullptr);
        if (w > 0 && h > 0 && w < 16384 && h < 16384) {
            out.pixelW = static_cast<float>(w);
            out.pixelH = static_cast<float>(h);
            out.haveCamera = true;
        }
    }
    out.status = Status::Ready;
    out.message = out.haveCamera ? "ok" : "Camera.main unavailable";
}

bool Game::CastSpell(int32_t spellId, const esp::Vec3& me, const esp::Vec3& target, int& result, std::string& why) {
    if (!base_ || !bmClass_) { why = "game not ready"; return false; }
    uint8_t code[16] = {};
    if (!g_mem.Read(base_ + cfg::kShowSelfTryUseSkill, code, sizeof code) || std::memcmp(code, cfg::kShowSelfTryUseSkillBytes, sizeof code) != 0) {
        why = "TryUseSkill bytes differ from the analysed build"; return false;
    }
    const uint64_t bm = FindBattleManagerInstance();
    uint64_t self = 0, klass = 0, namePtr = 0, ai = 0;
    int32_t current = 0;
    char name[24] = {};
    if (!bm || !esp::ReadPtr(g_mem, bm + cfg::kBM_LocalPlayerShow, self)) { why = "no local player"; return false; }
    if (!esp::ReadValue(g_mem, self + cfg::kObjKlass, klass) || !esp::IsPlausiblePtr(klass) || !esp::ReadValue(g_mem, klass + cfg::kIl2CppClassName, namePtr) ||
        !esp::IsPlausibleAddr(namePtr) || !esp::ReadCString(g_mem, namePtr, name, sizeof name) || std::strcmp(name, "ShowSelfPlayer") != 0) {
        why = std::string("local player class is '") + name + "', not ShowSelfPlayer"; return false;
    }
    if (!esp::ReadPtr(g_mem, self + cfg::kShowSelf_AIComp, ai)) { why = "local player has no AI component"; return false; }
    if (!esp::ReadValue(g_mem, self + cfg::kSP_SummonSkillId, current) || current != spellId) { why = "my battle spell changed"; return false; }
    const float dx = target.x - me.x, dz = target.z - me.z, len = std::sqrt(dx * dx + dz * dz);
    if (!(len > 0.01f) || len > 30.0f) { why = "target distance is implausible"; return false; }
    using Fn = int32_t (*)(void* self, int32_t skillId, RawVec3 dir, bool dirDefault, RawVec3 pos, bool commonAttack, bool along,
                           bool firstDragRange, bool ignoreQueue, uint32_t dragTime, const void* method);
    try {
        result = reinterpret_cast<Fn>(base_ + cfg::kShowSelfTryUseSkill)(reinterpret_cast<void*>(self), spellId, RawVec3{dx / len, 0.0f, dz / len}, true,
                                                                      RawVec3{target.x, target.y, target.z}, false, false, false, false, 0u, nullptr);
    } catch (...) { why = "managed exception in TryUseSkill"; return false; }
    return true;
}

bool Game::WorldToScreen(const Vec3& world, Vec3& screenPx) const {
    if (!camera_ || !base_) return false;
    const auto fn = reinterpret_cast<W2SFn>(base_ + cfg::kCameraWorldToScreen.value);
    const RawVec3 r = fn(camera_, RawVec3{world.x, world.y, world.z}, nullptr);
    screenPx = Vec3{r.x, r.y, r.z};
    return esp::IsFinite(screenPx);
}

bool Game::GetCameraFov(float& deg) const {
    if (!camera_ || !base_) return false;
    const auto fn = reinterpret_cast<FloatGetFn>(base_ + cfg::kCameraGetFov.value);
    deg = fn(camera_, nullptr);
    return esp::IsFinite(deg);
}

bool Game::SetCameraFov(float deg) const {
    if (!camera_ || !base_ || !esp::IsFinite(deg)) return false;
    const auto fn = reinterpret_cast<FloatSetFn>(base_ + cfg::kCameraSetFov.value);
    fn(camera_, deg, nullptr);
    return true;
}

} // namespace game
