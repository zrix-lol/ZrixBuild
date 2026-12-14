// "REZ - EXPLOIT" menu: custom-drawn ImGui UI (no iOS types, so it also runs in a host-side software preview).
// Layout units are points; fonts are rasterised at point size * dpiScale and io.FontGlobalScale = 1 / dpiScale.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "imgui.h"
#include "game.h"
#include "hud.h"
#include "settings.h"
#include "ult_alert.h"

namespace ui {

enum class Page : int { Visuals = 0, Colors = 1, Scout = 2, Interface = 3, Hud = 4, Auto = 5 };

struct Rect { float x = 0, y = 0, w = 0, h = 0; };

// Runtime-only state of the menu (not saved).
struct State {
    bool open = false;
    float openT = 0.0f;           // 0 = closed, 1 = fully open (animated)
    Page page = Page::Visuals;
    float pageT = 1.0f;           // page switch animation 0..1
    float launcherX = -1, launcherY = -1;  // < 0 = default position
    bool launcherDragging = false;
    float menuX = -1, menuY = -1;          // menu window position (virtual view units); < 0 = centred. Dragged by the header.
    float scrollVel = 0;          // kinetic scrolling of the settings pane
    bool scrollDrag = false;
    bool scrollReset = false;     // set when the page changes: the next frame starts at the top
    int expandedColor = -1;       // which colour control is expanded (0 box, 1 line, 2 gui), -1 none
    std::map<int32_t, std::string> creepNames;  // monster id -> game name of every camp seen since launch (not saved)
    int pendingSize = 0;          // menu size chosen on the slider, applied on release (0 = none)
    // License (filled every frame by the platform layer; the menu only shows it and raises requests)
    bool licensed = false, licenseBusy = false;
    std::string licenseStatus, licenseTimeLeft, deviceId;
    bool wasLicensed = false;
    bool askLicenseKey = false, openTelegram = false, logout = false;
    bool askFakeName = false;     // set by the menu; the platform layer opens the system text prompt and clears it
    bool showDiag = false;        // Interface page: diagnostics block open (not saved)
    float savedFlash = 0;         // seconds left of the "Saved" confirmation
    std::string presetPath;       // where Save/Load go; empty = disabled
    std::string profilePaths[3];  // 3 named profile slots (filled by the platform layer); empty = disabled
    float profileFlash[3] = {};   // seconds left of each slot's "Saved" confirmation
    int profileExists = 0;        // bit i set = slot i has a file on disk (refreshed by the platform layer)
    int scoutEnemyCamp = 2;        // Scout page: which camp (1 or 2) the Camp 1/Camp 2 button has picked as the enemy
    static constexpr int kScoutMaxRows = 10;
    int scoutRoleFilter[kScoutMaxRows] = {};  // per enemy-row hero_roles filter index (0 = ALL), runtime only
};

// Extra numbers the menu shows that are not part of game::Frame.
struct Diag {
    float cameraFov = 0;          // 0 = unknown
    bool droneActive = false;
    const char* radarState = "";   // diagnostics: what the radar is using
    std::string perfLine;         // overlay cost, measured while the menu is closed
    std::string retriState;       // what Auto-Retribution is doing
    std::string streamStatus;     // "on", "off" or why Streamproof could not be applied
    std::string hideStatus;       // stealth layer state (dyld name, hooks), one line
};

// Loads fonts into the current ImGui context and sets the style. Call once after ImGui::CreateContext(), before the backend init.
void Init(float dpiScale);

// Draws the launcher button and (when open) the whole menu. Appends the screen rectangles that must receive touches to `hit`.
void Draw(Settings& s, State& st, const game::Frame& f, const Diag& d, float viewW, float viewH, std::vector<Rect>& hit);

// Menu size: Draw() lays the menu out in a virtual view of (view / scale); ScaleMenu() then multiplies every menu draw list (vertices and clip
// rectangles) by `scale` so the menu covers the real screen. Call it after Draw() and before ImGui::Render(); the ESP (background draw list)
// is not touched. Touches must be divided by the same scale and `hit` rectangles multiplied by it (done by the caller).
float MenuScale(const Settings& s);
void ScaleMenu(float scale);

// The draft table is only read from memory while the Scout page is on screen.
inline bool WantsDraft(const State& st) { return st.licensed && st.open && st.openT > 0.5f && st.page == Page::Scout; }

// ---- ESP text helpers: compact font, dark pill behind the text so it stays readable over the scene ----
// Name pill centred horizontally on topCenter.x, sitting just above topCenter.y. `sub` (e.g. distance) is drawn dimmer after the name.
void DrawEspName(ImDrawList* dl, ImVec2 topCenter, const char* name, const char* sub, ImU32 accent,
                 ImU32 textCol = IM_COL32(240, 240, 248, 255), ImU32 subCol = IM_COL32(160, 160, 176, 255));
// Row of skill tokens ("S1 Ready", "S2-4.2s", ...) centred on topCenter.x, just below topCenter.y. Ready = green, cooling down = amber.
// Column beside a hero: S1, S2, S3 (S4), then the battle spell. edgeTop = the column's edge next to the hero and its top; leftSide = the column
// grows to the left of that edge, otherwise to the right. spell may be empty.
void DrawEspSkills(ImDrawList* dl, ImVec2 edgeTop, bool leftSide, const std::vector<esp::SkillToken>& tokens, const std::string& spell, bool spellReady,
                   ImU32 readyCol, ImU32 cooldownCol);
// Black box with the custom name; center = middle of the box.
void DrawFakeName(ImDrawList* dl, ImVec2 center, const Settings& s);
// Marker for an off-screen objective: arrow on the view edge (at/dir from esp::EdgeMarker) with a small label pill just inside it.
void DrawEdgeMarker(ImDrawList* dl, const esp::Vec2& at, const esp::Vec2& dir, const char* label, const char* sub, ImU32 col);
// Enemy dots over the game's minimap. Screen coordinates (not scaled by the menu size), draws only: it never takes touches.
void DrawRadar(ImDrawList* dl, const Settings& s, const game::Frame& f, const hud::Basis& basis, float viewW, float viewH);
// Stacked toasts, top-centre, for recent ultalert::Entry alerts (fades out over their own TTL window, oldest first). Draws only.
void DrawUltAlerts(ImDrawList* dl, const Settings& s, const std::vector<ultalert::Entry>& alerts, float viewW, float ttlMs);
// Single compact line (fallback when no skill slots are known), left aligned at pos.
void DrawEspLine(ImDrawList* dl, ImVec2 pos, ImU32 col, const char* text);
// Below an enemy's box: a row of icons for either the real heroes that counter them (heroes.h) or the
// real items that counter them (item_counters.h), picked by showItems. topCenter is the box's bottom
// centre; draws nothing if heroName has no scraped data in the selected mode. Icon-only (no text) to
// stay cheap on a per-frame, per-enemy live overlay. A slug with no embedded icon draws a small dot
// instead of guessing one.
void DrawCounterRow(ImDrawList* dl, ImVec2 topCenter, bool showItems, const std::string& heroName);

// ---- ESP drawing helpers (colours honour the rainbow switches) ----
ImU32 BoxColor(const Settings& s, bool enemy, float alpha = 1.0f);
ImU32 LineColor(const Settings& s, float alpha = 1.0f);
ImU32 EspColor(const Settings& s, ColorId id, float alpha = 1.0f);
// Corner brackets or a full rectangle depending on s.boxStyle, with a dark outline for contrast.
void DrawEspBox(ImDrawList* dl, const esp::Box& b, ImU32 col, BoxStyle style, float thickness);

} // namespace ui
