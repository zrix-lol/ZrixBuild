// Fills the values of offsets.h from the text the license server sends. All or nothing: every value exactly once, each one range
// checked, or nothing changes. Field names are matched by hash, so the app does not carry a table of readable names for them.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "offsets.h"

namespace cfg {
namespace detail {

consteval uint64_t Hash(const char* s) {
    uint64_t h = 1469598103934665603ull;
    while (*s) { h ^= static_cast<uint8_t>(*s++); h *= 1099511628211ull; }
    return h;
}
inline uint64_t HashRun(const std::string& s) {
    uint64_t h = 1469598103934665603ull;
    for (char c : s) { h ^= static_cast<uint8_t>(c); h *= 1099511628211ull; }
    return h;
}
inline bool Number(const std::string& s, uint64_t& v) {
    if (s.size() < 3 || s.size() > 12 || s[0] != '0' || s[1] != 'x') return false;
    v = 0;
    for (size_t i = 2; i < s.size(); ++i) {
        const char c = s[i];
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0) return false;
        v = v * 16 + static_cast<uint64_t>(d);
    }
    return true;
}
inline bool Bytes(const std::string& s, uint8_t (&out)[16], uint32_t& len) {
    if (s.empty() || s.size() > 32 || s.size() % 2) return false;
    len = static_cast<uint32_t>(s.size() / 2);
    for (uint32_t i = 0; i < len; ++i) {
        uint64_t v = 0;
        if (!Number("0x" + s.substr(i * 2, 2), v)) return false;
        out[i] = static_cast<uint8_t>(v);
    }
    return true;
}
inline constexpr uint64_t kMaxFieldOffset = 0xFFFF;
inline constexpr uint64_t kMinRva = 0x1000, kMaxRva = 0x20000000;
inline bool gLoaded = false;

} // namespace detail

inline bool Loaded() { return detail::gLoaded; }

inline bool LoadRuntime(const std::string& text, std::string& why) {
    using detail::Hash;
    struct Field { uint64_t id; uint32_t* to; };
    struct Slot { uint64_t id; Rva* to; };
    const Field fields[] = {
        {Hash("kIl2CppClassName"), &kIl2CppClassName},
        {Hash("kIl2CppClassStaticFields"), &kIl2CppClassStaticFields},
        {Hash("kBattleManagerStaticInstance"), &kBattleManagerStaticInstance},
        {Hash("kBM_LocalPlayerShow"), &kBM_LocalPlayerShow},
        {Hash("kBM_ShowPlayers"), &kBM_ShowPlayers},
        {Hash("kObjKlass"), &kObjKlass},
        {Hash("kListItems"), &kListItems},
        {Hash("kListSize"), &kListSize},
        {Hash("kArrayMaxLen"), &kArrayMaxLen},
        {Hash("kArrayData"), &kArrayData},
        {Hash("kStringLength"), &kStringLength},
        {Hash("kStringChars"), &kStringChars},
        {Hash("kSE_bRender"), &kSE_bRender},
        {Hash("kSE_bLastCanSight"), &kSE_bLastCanSight},
        {Hash("kSE_bDeath"), &kSE_bDeath},
        {Hash("kSE_CampType"), &kSE_CampType},
        {Hash("kSE_Hp"), &kSE_Hp},
        {Hash("kSE_HpMax"), &kSE_HpMax},
        {Hash("kSE_bSelf"), &kSE_bSelf},
        {Hash("kSE_CachePosition"), &kSE_CachePosition},
        {Hash("kSE_UnityCachePosition"), &kSE_UnityCachePosition},
        {Hash("kSP_HeroName"), &kSP_HeroName},
        {Hash("kDictEntries"), &kDictEntries},
        {Hash("kDictCount"), &kDictCount},
        {Hash("kDictEntryStride"), &kDictEntryStride},
        {Hash("kDictEntryKey"), &kDictEntryKey},
        {Hash("kDictEntryValue"), &kDictEntryValue},
        {Hash("kLBM_StaticInstance"), &kLBM_StaticInstance},
        {Hash("kLBM_FrameTime"), &kLBM_FrameTime},
        {Hash("kSE_ShowCoolDownComp"), &kSE_ShowCoolDownComp},
        {Hash("kSCD_DicCD"), &kSCD_DicCD},
        {Hash("kCD_SpellId"), &kCD_SpellId},
        {Hash("kCD_CoolTime"), &kCD_CoolTime},
        {Hash("kCD_OriginalMax"), &kCD_OriginalMax},
        {Hash("kCD_StartTime"), &kCD_StartTime},
        {Hash("kSD_BattleId"), &kSD_BattleId},
        {Hash("kSD_RoomPlayerInfo"), &kSD_RoomPlayerInfo},
        {Hash("kRD_Uid"), &kRD_Uid},
        {Hash("kRD_Camp"), &kRD_Camp},
        {Hash("kRD_Pos"), &kRD_Pos},
        {Hash("kRD_Name"), &kRD_Name},
        {Hash("kRD_Robot"), &kRD_Robot},
        {Hash("kRD_HeroId"), &kRD_HeroId},
        {Hash("kRD_SummonSkill"), &kRD_SummonSkill},
        {Hash("kRD_RankLevel"), &kRD_RankLevel},
        {Hash("kRD_PvpRank"), &kRD_PvpRank},
        {Hash("kRD_Elo"), &kRD_Elo},
        {Hash("kRD_RoleLevel"), &kRD_RoleLevel},
        {Hash("kIl2CppClassParent"), &kIl2CppClassParent},
        {Hash("kBM_ShowMonsters"), &kBM_ShowMonsters},
        {Hash("kSWM_WildType"), &kSWM_WildType},
        {Hash("kSWM_BornData"), &kSWM_BornData},
        {Hash("kSWM_BornTime"), &kSWM_BornTime},
        {Hash("kSBD_FactoryType"), &kSBD_FactoryType},
        {Hash("kSBD_BasicId"), &kSBD_BasicId},
        {Hash("kSBD_Death"), &kSBD_Death},
        {Hash("kSBD_BornPos"), &kSBD_BornPos},
        {Hash("kSE_bLastCanSightRaw"), &kSE_bLastCanSightRaw},
        {Hash("kSWM_ShowBlood"), &kSWM_ShowBlood},
        {Hash("kSWM_ShowMap"), &kSWM_ShowMap},
        {Hash("kSWM_UiShow"), &kSWM_UiShow},
        {Hash("kSM_Config"), &kSM_Config},
        {Hash("kCME_IsPerformance"), &kCME_IsPerformance},
        {Hash("kBM_CampAFountain"), &kBM_CampAFountain},
        {Hash("kBM_CampBFountain"), &kBM_CampBFountain},
        {Hash("kCME_Id"), &kCME_Id},
        {Hash("kCME_MonsterName"), &kCME_MonsterName},
        {Hash("kCME_Type"), &kCME_Type},
        {Hash("kCME_BaseHp"), &kCME_BaseHp},
        {Hash("kLBS_StaticInstance"), &kLBS_StaticInstance},
        {Hash("kLBS_WildBornMgr"), &kLBS_WildBornMgr},
        {Hash("kWBM_FactoryList"), &kWBM_FactoryList},
        {Hash("kWF_WaitTime"), &kWF_WaitTime},
        {Hash("kWF_Valid"), &kWF_Valid},
        {Hash("kWF_BornPos"), &kWF_BornPos},
        {Hash("kWF_DurTime"), &kWF_DurTime},
        {Hash("kWF_BasicId"), &kWF_BasicId},
        {Hash("kWF_Death"), &kWF_Death},
        {Hash("kSP_Config"), &kSP_Config},
        {Hash("kSE_CfgSkillListCache"), &kSE_CfgSkillListCache},
        {Hash("kHeroElem_SkillList"), &kHeroElem_SkillList},
        {Hash("kHeroElem_Id"), &kHeroElem_Id},
        {Hash("kHeroElem_Name"), &kHeroElem_Name},
        {Hash("kSkillElem_Id"), &kSkillElem_Id},
        {Hash("kSkillElem_Name"), &kSkillElem_Name},
        {Hash("kShowSelf_AIComp"), &kShowSelf_AIComp},
        {Hash("kSE_Level"), &kSE_Level},
        {Hash("kSP_SummonSkillId"), &kSP_SummonSkillId},
        {Hash("kBattleData_Bridge"), &kBattleData_Bridge},
        {Hash("kBridge_UIKeySkill"), &kBridge_UIKeySkill},
        {Hash("kUIKeySkill_InitSkill"), &kUIKeySkill_InitSkill},
        {Hash("kButton_Owner"), &kButton_Owner},
        {Hash("kRetriButton_Label"), &kRetriButton_Label},
        {Hash("kUILabel_Text"), &kUILabel_Text},
        {Hash("kSystemData_Setting"), &kSystemData_Setting},
        {Hash("kSetting_MonsterLife"), &kSetting_MonsterLife},
    };
    const Slot slots[] = {
        {Hash("kCameraGetMain"), &kCameraGetMain},
        {Hash("kCameraWorldToScreen"), &kCameraWorldToScreen},
        {Hash("kCameraPixelWidth"), &kCameraPixelWidth},
        {Hash("kCameraPixelHeight"), &kCameraPixelHeight},
        {Hash("kCameraGetFov"), &kCameraGetFov},
        {Hash("kCameraSetFov"), &kCameraSetFov},
        {Hash("kBattleManagerClassSlot"), &kBattleManagerClassSlot},
        {Hash("kLogicBattleManagerClassSlot"), &kLogicBattleManagerClassSlot},
        {Hash("kSystemDataClassSlot"), &kSystemDataClassSlot},
        {Hash("kLogicBattleSceneClassSlot"), &kLogicBattleSceneClassSlot},
        {Hash("kCDataHeroGetInstance"), &kCDataHeroGetInstance},
        {Hash("kCDataHeroGetValueById"), &kCDataHeroGetValueById},
        {Hash("kCDataSkillGetInstance"), &kCDataSkillGetInstance},
        {Hash("kCDataSkillGetByIdAndLevel"), &kCDataSkillGetByIdAndLevel},
        {Hash("kShowMsgGetDescById"), &kShowMsgGetDescById},
        {Hash("kBattleDataClassSlot"), &kBattleDataClassSlot},
    };
    constexpr size_t kFields = sizeof fields / sizeof fields[0], kSlots = sizeof slots / sizeof slots[0];
    uint32_t fv[kFields]; uint64_t sv[kSlots];
    bool fs[kFields] = {}, ss[kSlots] = {};
    std::string build, uuid;
    uint64_t textSize = kUnset64, useSkill = kUnset64;
    uint8_t useBytes[16] = {};
    bool haveUseBytes = false, haveLists = false;
    uint32_t lists[3] = {};
    std::vector<Fingerprint> fps;

    if (text.size() > 8192) { why = "data too large"; return false; }
    size_t pos = 0;
    bool first = true;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        std::string line = text.substr(pos, nl - pos);
        pos = nl + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.erase(hash);
        while (!line.empty() && (line.back() == ' ' || line.back() == '\r' || line.back() == '\t')) line.pop_back();
        if (line.empty()) continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos || eq == 0) { why = "malformed line"; return false; }
        const std::string key = line.substr(0, eq), val = line.substr(eq + 1);
        const uint64_t id = detail::HashRun(key);
        uint64_t v = 0;
        if (first && key != "build") { why = "data does not start with the build"; return false; }
        first = false;
        if (id == Hash("build")) { if (!build.empty() || val.empty() || val.size() > 32) { why = "bad build"; return false; } build = val; continue; }
        if (id == Hash("uuid")) { if (!uuid.empty() || val.size() != 36) { why = "bad uuid"; return false; } uuid = val; continue; }
        if (id == Hash("textVmSize")) { if (textSize != kUnset64 || !detail::Number(val, v) || v < detail::kMinRva || v > detail::kMaxRva) { why = "bad text size"; return false; } textSize = v; continue; }
        if (id == Hash("fp")) {
            const size_t a = val.find(':'), b = a == std::string::npos ? a : val.find(':', a + 1);
            Fingerprint f;
            if (b == std::string::npos || fps.size() >= 32 || !detail::Number(val.substr(0, a), f.rva) || f.rva < detail::kMinRva || f.rva > detail::kMaxRva ||
                !detail::Bytes(val.substr(a + 1, b - a - 1), f.bytes, f.len) || f.len < 4) { why = "bad fingerprint"; return false; }
            f.what = val.substr(b + 1, 64);
            fps.push_back(f);
            continue;
        }
        if (id == Hash("kShowSelfTryUseSkill")) { if (useSkill != kUnset64 || !detail::Number(val, v) || v < detail::kMinRva || v > detail::kMaxRva || (v & 3)) { why = "bad code address"; return false; } useSkill = v; continue; }
        if (id == Hash("kShowSelfTryUseSkillBytes")) { uint32_t len = 0; if (haveUseBytes || !detail::Bytes(val, useBytes, len) || len != 16) { why = "bad code bytes"; return false; } haveUseBytes = true; continue; }
        if (id == Hash("kUIKeySkill_Lists")) {
            const size_t a = val.find(','), b = a == std::string::npos ? a : val.find(',', a + 1);
            uint64_t x = 0, y = 0, z = 0;
            if (haveLists || b == std::string::npos || !detail::Number(val.substr(0, a), x) || !detail::Number(val.substr(a + 1, b - a - 1), y) || !detail::Number(val.substr(b + 1), z) ||
                x > detail::kMaxFieldOffset || y > detail::kMaxFieldOffset || z > detail::kMaxFieldOffset) { why = "bad list offsets"; return false; }
            lists[0] = static_cast<uint32_t>(x); lists[1] = static_cast<uint32_t>(y); lists[2] = static_cast<uint32_t>(z);
            haveLists = true;
            continue;
        }
        bool matched = false;
        for (size_t i = 0; i < kFields && !matched; ++i)
            if (fields[i].id == id) {
                if (fs[i] || !detail::Number(val, v) || v > detail::kMaxFieldOffset) { why = "bad or repeated offset"; return false; }
                fv[i] = static_cast<uint32_t>(v); fs[i] = matched = true;
            }
        for (size_t i = 0; i < kSlots && !matched; ++i)
            if (slots[i].id == id) {
                if (ss[i] || !detail::Number(val, v) || v < detail::kMinRva || v > detail::kMaxRva || (v & 3)) { why = "bad or repeated address"; return false; }
                sv[i] = v; ss[i] = matched = true;
            }
        if (!matched) { why = "unknown name"; return false; }
    }
    for (bool b : fs) if (!b) { why = "an offset is missing"; return false; }
    for (bool b : ss) if (!b) { why = "an address is missing"; return false; }
    if (build.empty() || uuid.empty() || textSize == kUnset64 || useSkill == kUnset64 || !haveUseBytes || !haveLists || fps.empty()) { why = "build data is incomplete"; return false; }
    // a dictionary entry is copied into a buffer of `stride` bytes: key and value (8 bytes each) must lie inside it
    auto field = [&](uint64_t id) -> uint32_t { for (size_t i = 0; i < kFields; ++i) if (fields[i].id == id) return fv[i]; return kUnset; };
    const uint32_t stride = field(Hash("kDictEntryStride"));
    if (stride < 16 || stride > 64 || field(Hash("kDictEntryKey")) + 8 > stride || field(Hash("kDictEntryValue")) + 8 > stride) { why = "bad dictionary layout"; return false; }

    for (size_t i = 0; i < kFields; ++i) *fields[i].to = fv[i];
    for (size_t i = 0; i < kSlots; ++i) *slots[i].to = Known(sv[i]);
    gExpectedBundleVer = build;
    gExpectedUuid = uuid;
    gExpectedTextVmSize = textSize;
    gFingerprints = fps;
    kShowSelfTryUseSkill = useSkill;
    for (int i = 0; i < 16; ++i) kShowSelfTryUseSkillBytes[i] = useBytes[i];
    for (int i = 0; i < 3; ++i) kUIKeySkill_Lists[i] = lists[i];
    detail::gLoaded = true;
    return true;
}

} // namespace cfg
