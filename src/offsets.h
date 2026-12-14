// Names of every build-dependent value. THE VALUES ARE NOT IN THIS APP: the license server sends them after a successful login and
// offsets_load.h fills these in memory. kUnset marks "not received" (0 is a real offset). Constants below that are still `constexpr`
// are sanity limits, game enum values and our own tunables.
// Private source of the values and their provenance: server/cloudflare/secrets/offsets.txt and offsets_provenance.h (not part of the app).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace cfg {

struct Rva {
    bool     set = false;
    uint64_t value = 0;
};
constexpr Rva Known(uint64_t v) { return Rva{true, v}; }
inline constexpr uint32_t kUnset = 0xFFFFFFFFu;
inline constexpr uint64_t kUnset64 = ~0ull;

// ---- Module identity -------------------------------------------------------------------
inline constexpr const char* kModuleSuffix = "UnityFramework.framework/UnityFramework";
inline std::string gExpectedBundleVer;
inline std::string gExpectedUuid;
inline uint64_t    gExpectedTextVmSize = kUnset64;

struct Fingerprint { uint64_t rva = 0; uint8_t bytes[16] = {}; uint32_t len = 0; std::string what; };
inline std::vector<Fingerprint> gFingerprints;

inline Rva kCameraGetMain;
inline Rva kCameraWorldToScreen;
inline Rva kCameraPixelWidth;
inline Rva kCameraPixelHeight;
inline Rva kCameraGetFov;
inline Rva kCameraSetFov;

inline Rva kBattleManagerClassSlot;
inline uint32_t kIl2CppClassName = kUnset;
inline uint32_t kIl2CppClassStaticFields = kUnset;
inline uint32_t kBattleManagerStaticInstance = kUnset;
inline constexpr uint32_t kStaticScanQwords         = 8;

inline uint32_t kBM_LocalPlayerShow = kUnset;
inline uint32_t kBM_ShowPlayers = kUnset;

inline uint32_t kObjKlass = kUnset;
inline uint32_t kListItems = kUnset;
inline uint32_t kListSize = kUnset;
inline uint32_t kArrayMaxLen = kUnset;
inline uint32_t kArrayData = kUnset;
inline uint32_t kStringLength = kUnset;
inline uint32_t kStringChars = kUnset;
inline constexpr uint32_t kMaxPlayers     = 32;

inline uint32_t kSE_bRender = kUnset;
inline uint32_t kSE_bLastCanSight = kUnset;
inline uint32_t kSE_bDeath = kUnset;
inline uint32_t kSE_CampType = kUnset;
inline uint32_t kSE_Hp = kUnset;
inline uint32_t kSE_HpMax = kUnset;
inline uint32_t kSE_bSelf = kUnset;
inline uint32_t kSE_CachePosition = kUnset;
inline uint32_t kSE_UnityCachePosition = kUnset;
inline uint32_t kSP_HeroName = kUnset;

inline uint32_t kDictEntries = kUnset;
inline uint32_t kDictCount = kUnset;
inline uint32_t kDictEntryStride = kUnset;
inline uint32_t kDictEntryKey = kUnset;
inline uint32_t kDictEntryValue = kUnset;
inline constexpr uint32_t kDictMaxEntries  = 64;

inline Rva kLogicBattleManagerClassSlot;
inline uint32_t kLBM_StaticInstance = kUnset;
inline uint32_t kLBM_FrameTime = kUnset;

inline uint32_t kSE_ShowCoolDownComp = kUnset;
inline uint32_t kSCD_DicCD = kUnset;
inline uint32_t kCD_SpellId = kUnset;
inline uint32_t kCD_CoolTime = kUnset;
inline uint32_t kCD_OriginalMax = kUnset;
inline uint32_t kCD_StartTime = kUnset;
inline constexpr uint32_t kCooldownSlackMs     = 1000;

inline Rva kSystemDataClassSlot;
inline uint32_t kSD_BattleId = kUnset;
inline uint32_t kSD_RoomPlayerInfo = kUnset;
inline uint32_t kRD_Uid = kUnset;
inline uint32_t kRD_Camp = kUnset;
inline uint32_t kRD_Pos = kUnset;
inline uint32_t kRD_Name = kUnset;
inline uint32_t kRD_Robot = kUnset;
inline uint32_t kRD_HeroId = kUnset;
inline uint32_t kRD_SummonSkill = kUnset;
inline uint32_t kRD_RankLevel = kUnset;
inline uint32_t kRD_PvpRank = kUnset;
inline uint32_t kRD_Elo = kUnset;
inline uint32_t kRD_RoleLevel = kUnset;
inline constexpr uint32_t kMaxRoomPlayers = 16;

inline uint32_t kIl2CppClassParent = kUnset;
inline uint32_t kBM_ShowMonsters = kUnset;
inline constexpr uint32_t kMaxMonsters       = 384;
inline uint32_t kSWM_WildType = kUnset;
inline constexpr int32_t  kWildTypeTurtle    = 3;
inline constexpr int32_t  kWildTypeLord      = 4;
inline uint32_t kSWM_BornData = kUnset;
inline uint32_t kSWM_BornTime = kUnset;
inline uint32_t kSBD_FactoryType = kUnset;
inline uint32_t kSBD_BasicId = kUnset;
inline uint32_t kSBD_Death = kUnset;
inline uint32_t kSBD_BornPos = kUnset;
inline constexpr int32_t kPhantomWildType = 6;
inline constexpr int32_t kPhantomUiShow = 100;

inline uint32_t kSE_bLastCanSightRaw = kUnset;
inline uint32_t kSWM_ShowBlood = kUnset;
inline uint32_t kSWM_ShowMap = kUnset;
inline uint32_t kSWM_UiShow = kUnset;
inline uint32_t kSM_Config = kUnset;
inline uint32_t kCME_IsPerformance = kUnset;
inline uint32_t kBM_CampAFountain = kUnset;
inline uint32_t kBM_CampBFountain = kUnset;
inline constexpr uint32_t kRespawnMinMs = 3000;
inline constexpr uint32_t kRespawnMaxMs = 600000;
inline constexpr uint32_t kMaxTracked   = 512;

inline constexpr float kSnapRangeMax = 1000.0f;
inline constexpr float kUiScaleLevels[5] = {0.60f, 0.75f, 0.90f, 1.00f, 1.20f};

inline uint32_t kCME_Id = kUnset;
inline uint32_t kCME_MonsterName = kUnset;
inline uint32_t kCME_Type = kUnset;
inline uint32_t kCME_BaseHp = kUnset;
inline Rva kLogicBattleSceneClassSlot;
inline uint32_t kLBS_StaticInstance = kUnset;
inline uint32_t kLBS_WildBornMgr = kUnset;
inline uint32_t kWBM_FactoryList = kUnset;
inline uint32_t kWF_WaitTime = kUnset;
inline uint32_t kWF_Valid = kUnset;
inline uint32_t kWF_BornPos = kUnset;
inline uint32_t kWF_DurTime = kUnset;
inline uint32_t kWF_BasicId = kUnset;
inline uint32_t kWF_Death = kUnset;
inline constexpr uint32_t kMaxFactories       = 160;
inline constexpr int32_t  kMaxSpawnWaitMs     = 3600000;
inline constexpr float    kSpawnMatchDistance = 3.0f;

inline constexpr int32_t  kWildTypeMoneyBox = 5;
inline constexpr int32_t  kWildTypeMapItem  = 6;

inline constexpr int32_t  kUserPurpleBuffId = 2005;
inline constexpr int32_t  kUserNearOrangeId = 2008;

inline constexpr float  kCampRadiusDefault = 4.0f, kCampRadiusMin = 1.0f, kCampRadiusMax = 15.0f;
inline constexpr float  kSameSpotDistance  = 0.25f;
inline constexpr float  kMiddleBand        = 0.08f;
inline constexpr size_t kMaxCamps          = 64;

inline constexpr float kCreepBoxHeightWorldUnits = 1.6f;
inline constexpr float kCreepBoxAspect           = 0.9f;
inline constexpr float kBossBoxHeightWorldUnits  = 4.5f;
inline constexpr float kBossBoxAspect            = 1.0f;

inline uint32_t kSP_Config = kUnset;
inline uint32_t kSE_CfgSkillListCache = kUnset;
inline uint32_t kHeroElem_SkillList = kUnset;
inline constexpr uint32_t kSkillRowsMax         = 16;
inline constexpr uint32_t kSkillRowLenMax       = 16;
inline constexpr int32_t  kUseTypeNormal        = 1;
inline constexpr uint32_t kMaxActiveSlots       = 4;

inline Rva kCDataHeroGetInstance;
inline Rva kCDataHeroGetValueById;
inline Rva kCDataSkillGetInstance;
inline Rva kCDataSkillGetByIdAndLevel;
inline Rva kShowMsgGetDescById;
inline uint32_t kHeroElem_Id = kUnset;
inline uint32_t kHeroElem_Name = kUnset;
inline uint32_t kSkillElem_Id = kUnset;
inline uint32_t kSkillElem_Name = kUnset;
inline constexpr int32_t  kSpellNameLevel = 1;
inline constexpr uint32_t kNameMaxChars   = 48;
inline constexpr int      kNameBudgetPerFrame = 2;

inline constexpr float kBoxHeightWorldUnits = 2.0f;
inline constexpr float kBoxAspect           = 0.5f;
inline constexpr float kFovMin = 20.0f;
inline constexpr float kFovMax = 120.0f;
inline constexpr float kFovDefaultUi = 60.0f;
inline uint64_t kShowSelfTryUseSkill = kUnset64;
inline uint8_t  kShowSelfTryUseSkillBytes[16] = {};
inline uint32_t kShowSelf_AIComp = kUnset;
inline uint32_t kSE_Level = kUnset;
inline uint32_t kSP_SummonSkillId = kUnset;

inline Rva kBattleDataClassSlot;
inline uint32_t kBattleData_Bridge = kUnset;
inline uint32_t kBridge_UIKeySkill = kUnset;
inline uint32_t kUIKeySkill_Lists[3] = {kUnset, kUnset, kUnset};
inline uint32_t kUIKeySkill_InitSkill = kUnset;
inline uint32_t kButton_Owner = kUnset;
inline uint32_t kRetriButton_Label = kUnset;
inline uint32_t kUILabel_Text = kUnset;
inline uint32_t kSystemData_Setting = kUnset;
inline uint32_t kSetting_MonsterLife = kUnset;
inline constexpr uint32_t kMaxButtonList              = 64;


inline constexpr uint32_t kCampTypeA = 1;
inline constexpr uint32_t kCampTypeB = 2;

} // namespace cfg
