// Menu/ESP settings: pure data + (de)serialisation. No ImGui, no iOS, so it can be checked on a host machine.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "offsets.h"
#include "retri.h"

namespace ui {

enum class BoxStyle : int { Corners = 0, Full = 1 };

struct Rgb { float r = 0, g = 0, b = 0; };

inline float Clamp(float v, float lo, float hi) { return !(v >= lo) ? lo : (v > hi ? hi : v); }

// h in [0,1) (wraps), s,v in [0,1].
inline Rgb HsvToRgb(float h, float s, float v) {
    h -= std::floor(h);
    const float h6 = h * 6.0f;
    const int i = static_cast<int>(h6) % 6;
    const float f = h6 - std::floor(h6);
    const float p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
    switch (i) {
        case 0: return {v, t, p};
        case 1: return {q, v, p};
        case 2: return {p, v, t};
        case 3: return {p, q, v};
        case 4: return {t, p, v};
        default: return {v, p, q};
    }
}

// Radar size and dot spread are fixed (chosen by the user after fitting the box to the minimap).
inline constexpr float kRadarSize = 116.0f;     // points
inline constexpr float kRadarMapHalf = 35.0f;   // world distance from the map centre to the minimap edge

// Every ESP / HUD colour besides box, line and menu colour. Order must match kPalette.
enum ColorId : int {
    C_Ally = 0, C_Name, C_Distance, C_Health, C_SkillReady, C_SkillCooldown, C_Arrow, C_Panel,
    C_RadarEnemy, C_RadarSelf, C_RadarFrame, C_Lord, C_Turtle, C_Boss, C_CampAlly, C_CampEnemy, C_CampNeutral, C_Dead, C_Count
};
struct ColorDef { const char* key; const char* title; const char* desc; unsigned rgb; };
inline constexpr ColorDef kPalette[C_Count] = {
    {"ally", "My hero", "My box, and allies when shown", 0x4DE666},
    {"name", "Name text", "Hero names and the enemy panel", 0xF0F0F8},
    {"dist", "Distance text", "Distance next to hero names", 0xA0A0B0},
    {"health", "Health bar", "Used when \"HP colour by health\" is off", 0x4FD58E},
    {"skillReady", "Skill ready", "Cooldown tags that are ready", 0x78F0B4},
    {"skillCd", "Skill cooling down", "Cooldown tags still counting", 0xFFC878},
    {"arrow", "Off-screen arrows", "Enemy arrows at the screen edge", 0xFF5A64},
    {"panel", "Enemy panel", "Panel title and outline", 0x9B8CFF},
    {"radarEnemy", "Radar enemy dot", "Enemies on the minimap", 0xFF4655},
    {"radarSelf", "Radar own ring", "Your ring on the minimap", 0x6EFF96},
    {"radarFrame", "Radar outline", "The fitting outline", 0xFFDC5A},
    {"lord", "Lord", "Lord box and arrow", 0xC882FF},
    {"turtle", "Turtle", "Turtle box and arrow", 0x50E1CD},
    {"boss", "Other bosses", "Other boss box and arrow", 0xFF788C},
    {"campAlly", "Ally jungle", "Camps on your side", 0x5AE182},
    {"campEnemy", "Enemy jungle", "Camps on their side", 0xFF7D5A},
    {"campNeutral", "Creep Box Color", "Camps with no side", 0xFFC864},
    {"dead", "Dead objective", "Dead boss and respawn text", 0xAFAFBE},
};
struct Palette {
    float rgb[C_Count][3];
    bool rainbow[C_Count] = {};
    Palette() {
        for (int i = 0; i < C_Count; ++i)
            for (int k = 0; k < 3; ++k) rgb[i][k] = static_cast<float>((kPalette[i].rgb >> (16 - 8 * k)) & 0xFF) / 255.0f;
    }
};

inline constexpr size_t kMaxHiddenCreeps = 64;
inline constexpr size_t kMaxFakeNameChars = 20;

// Printable ASCII only (the overlay font has no other glyphs; also keeps the settings file one line per key).
inline std::string CleanName(const std::string& in) {
    std::string out;
    for (char c : in)
        if (c >= 0x20 && c <= 0x7E && out.size() < kMaxFakeNameChars) out.push_back(c);
    return out;
}

struct Settings {
    Palette pal;
    bool autoRetri = false;                     // never saved: always off at launch
    retri::Config retri;
    bool healthByHp = true;                     // HP bars fade red -> green with health instead of using the custom colour
    // ESP elements
    bool enabled = true;
    bool boxes = true, snaplines = false, names = true, health = true, distance = true, cooldowns = true;
    float snaplineOpacity = 65.0f;              // percent, 20..100
    bool enemiesOnly = true, includeDead = false;
    bool creeps = true;                         // jungle creeps (box, HP bar, small label)
    bool bosses = true;                         // Lord and Turtle (and other ShowBoss types)
    // Fake name: a black box with custom text drawn over my own name plate. Screen cover only; the game's name is unchanged.
    bool fakeName = false;
    bool lowOverlayFps = false;                 // performance mode: overlay at 30 FPS instead of 60
    std::string fakeNameText = "Player";
    float fakeNameX = 0.0f, fakeNameY = -26.0f; // points from the projected head of my hero (UNCALIBRATED)
    float fakeNameW = 90.0f, fakeNameH = 16.0f; // points
    std::vector<int32_t> hiddenCreeps;          // monster ids switched off in the Jungle creeps card
    bool bossEdge = true;                       // arrow + label at the screen edge for Lord/Turtle that are off screen
    bool cooldownsLeft = false;                 // cooldown column on the left of heroes instead of the right
    bool selfBox = true;                        // box + health bar on my own hero; snaplines start under it
    bool showNames = true;                      // hero / spell names from the game's own tables (calls into game code: switch off if it misbehaves)
    // Counter info below each enemy's box: real scraped data (heroes.h / item_counters.h), not read from the game.
    // No in-game signal distinguishes "still in lane-pick phase" from "match underway", so the HERO/ITEM choice
    // is a manual switch rather than something this code tries to auto-detect.
    bool counterBelowBox = false;               // off by default
    bool counterShowItems = false;              // false = which heroes counter them, true = which items counter them
    // HUD (all off by default; positions are fractions of the menu view)
    bool radar = false, enemyPanel = false, enemyArrows = false;
    bool radarFrame = true;                     // outline of the box, for aligning it with the game minimap
    float radarX = 0.0f, radarY = 0.0f, panelX = 0.70f, panelY = 0.14f;
    bool streamproof = false;                   // keep the overlay out of screen recordings / screenshots (UNVERIFIED on device)
    // Ultimate-ready alert: a toast + optional vibration when a hero's ultimate comes off cooldown (needs Cooldowns data)
    bool ultAlert = false, ultAlertEnemiesOnly = true, ultAlertSound = true;
    float ultAlertScale = 0.78f;                 // 0.6..1.2: the toast was reported as too big at the old fixed size
    // Drone View
    bool  droneView = false;
    float droneFov = cfg::kFovDefaultUi;
    // Look
    float snapRange = cfg::kSnapRangeMax;       // snaplines are drawn to targets up to this distance (ESP distance units), 0..1000
    int   uiSize = 4;                           // menu size 1 (small) .. 5 (big)
    float lineThickness = 2.0f;                 // box outline thickness, px, 1..5
    float snaplineThickness = 2.0f;             // snapline thickness, px, 1..5 (separate: it used to share lineThickness)
    BoxStyle boxStyle = BoxStyle::Corners;
    float boxColor[3]  = {0x9b / 255.0f, 0x8c / 255.0f, 0xff / 255.0f};
    float lineColor[3] = {0x65 / 255.0f, 0xe5 / 255.0f, 0xff / 255.0f};
    float guiColor[3]  = {0x38 / 255.0f, 0xe8 / 255.0f, 0xff / 255.0f};
    bool rainbowBox = false, rainbowLine = false, rainbowGui = false;
    float guiOpacity = 92.0f;                   // percent of the panel background, 40..100
    // Interface
    int posSource = 0;                          // 0 = m_vUnityCachePosition, 1 = m_vCachePosition (UNVERIFIED-GAME)
};

inline void Sanitize(Settings& s) {
    s.retri.margin = Clamp(s.retri.margin, 0.0f, 500.0f);
    s.retri.range = Clamp(s.retri.range, 1.0f, 15.0f);
    s.retri.bossRange = Clamp(s.retri.bossRange, 1.0f, 15.0f);
    if (s.retri.source < retri::kSourceTable || s.retri.source > retri::kSourceCustom) s.retri.source = retri::kSourceTable;
    s.retri.customBase = Clamp(s.retri.customBase, 0.0f, 5000.0f);
    s.retri.customPerLevel = Clamp(s.retri.customPerLevel, 0.0f, 500.0f);
    s.fakeNameText = CleanName(s.fakeNameText);
    s.fakeNameX = Clamp(s.fakeNameX, -150.0f, 150.0f);
    s.fakeNameY = Clamp(s.fakeNameY, -150.0f, 100.0f);
    s.fakeNameW = Clamp(s.fakeNameW, 30.0f, 250.0f);
    s.fakeNameH = Clamp(s.fakeNameH, 8.0f, 50.0f);
    for (auto& c : s.pal.rgb)
        for (float& v : c) v = Clamp(v, 0.0f, 1.0f);
    for (float* v : {&s.radarX, &s.radarY, &s.panelX, &s.panelY}) *v = Clamp(*v, 0.0f, 1.0f);
    s.droneFov = Clamp(s.droneFov, cfg::kFovMin, cfg::kFovMax);
    s.lineThickness = Clamp(s.lineThickness, 1.0f, 5.0f);
    s.snaplineThickness = Clamp(s.snaplineThickness, 1.0f, 5.0f);
    s.guiOpacity = Clamp(s.guiOpacity, 40.0f, 100.0f);
    for (float* c : {s.boxColor, s.lineColor, s.guiColor})
        for (int i = 0; i < 3; ++i) c[i] = Clamp(c[i], 0.0f, 1.0f);
    if (s.boxStyle != BoxStyle::Corners && s.boxStyle != BoxStyle::Full) s.boxStyle = BoxStyle::Corners;
    s.posSource = s.posSource == 1 ? 1 : 0;
    s.snapRange = Clamp(s.snapRange, 0.0f, cfg::kSnapRangeMax);
    s.snaplineOpacity = Clamp(s.snaplineOpacity, 20.0f, 100.0f);
    s.ultAlertScale = Clamp(s.ultAlertScale, 0.6f, 1.2f);
    s.uiSize = s.uiSize < 1 ? 1 : (s.uiSize > 5 ? 5 : s.uiSize);
}

inline std::string Serialize(const Settings& s) {
    char b[1500];
    std::snprintf(b, sizeof b,
        "snapRange=%.1f\nuiSize=%d\ncreeps=%d\nbosses=%d\nbossEdge=%d\nselfBox=%d\nshowNames=%d\nstreamproof=%d\n"
        "enabled=%d\nboxes=%d\nsnaplines=%d\nnames=%d\nhealth=%d\ndistance=%d\ncooldowns=%d\nenemiesOnly=%d\nincludeDead=%d\n"
        "droneView=%d\ndroneFov=%.3f\nlineThickness=%.3f\nboxStyle=%d\nboxColor=%.4f,%.4f,%.4f\nlineColor=%.4f,%.4f,%.4f\nguiColor=%.4f,%.4f,%.4f\n"
        "rainbowBox=%d\nrainbowLine=%d\nrainbowGui=%d\nguiOpacity=%.3f\nposSource=%d\n",
        s.snapRange, s.uiSize, s.creeps, s.bosses, s.bossEdge, s.selfBox, s.showNames, s.streamproof,
        s.enabled, s.boxes, s.snaplines, s.names, s.health, s.distance, s.cooldowns, s.enemiesOnly, s.includeDead,
        s.droneView, s.droneFov, s.lineThickness, static_cast<int>(s.boxStyle),
        s.boxColor[0], s.boxColor[1], s.boxColor[2], s.lineColor[0], s.lineColor[1], s.lineColor[2], s.guiColor[0], s.guiColor[1], s.guiColor[2],
        s.rainbowBox, s.rainbowLine, s.rainbowGui, s.guiOpacity, s.posSource);
    std::string out = b;
    {
        char h[320];
        std::snprintf(h, sizeof h, "radar=%d\nenemyPanel=%d\nenemyArrows=%d\nradarFrame=%d\nhealthByHp=%d\nradarX=%.4f\nradarY=%.4f\npanelX=%.4f\npanelY=%.4f\n",
                      s.radar, s.enemyPanel, s.enemyArrows, s.radarFrame, s.healthByHp, s.radarX, s.radarY, s.panelX, s.panelY);
        out += h;
    }
    {
        char r[240];
        std::snprintf(r, sizeof r, "retriMargin=%.0f\nretriRange=%.1f\nretriLord=%d\nretriTurtle=%d\n",
                      s.retri.margin, s.retri.range, s.retri.lord, s.retri.turtle);
        out += r;
        std::snprintf(r, sizeof r, "retriBossRange=%.1f\n", s.retri.bossRange);
        out += r;
        std::snprintf(r, sizeof r, "retriSource=%d\nretriCustomBase=%.0f\nretriCustomPerLevel=%.0f\n", s.retri.source, s.retri.customBase, s.retri.customPerLevel);
        out += r;
        std::snprintf(r, sizeof r, "fakeName=%d\nfakeNameX=%.1f\nfakeNameY=%.1f\nfakeNameW=%.1f\nfakeNameH=%.1f\n", s.fakeName, s.fakeNameX, s.fakeNameY, s.fakeNameW, s.fakeNameH);
        out += r;
        out += "fakeNameText=" + CleanName(s.fakeNameText) + "\n";
        out += s.lowOverlayFps ? "lowOverlayFps=1\n" : "lowOverlayFps=0\n";
        out += s.cooldownsLeft ? "cooldownsLeft=1\n" : "cooldownsLeft=0\n";
        out += s.ultAlert ? "ultAlert=1\n" : "ultAlert=0\n";
        out += s.ultAlertEnemiesOnly ? "ultAlertEnemiesOnly=1\n" : "ultAlertEnemiesOnly=0\n";
        out += s.ultAlertSound ? "ultAlertSound=1\n" : "ultAlertSound=0\n";
        out += s.counterBelowBox ? "counterBelowBox=1\n" : "counterBelowBox=0\n";
        out += s.counterShowItems ? "counterShowItems=1\n" : "counterShowItems=0\n";
        char o[96];
        std::snprintf(o, sizeof o, "snaplineOpacity=%.1f\nultAlertScale=%.3f\nsnaplineThickness=%.3f\n", s.snaplineOpacity, s.ultAlertScale, s.snaplineThickness);
        out += o;
        out += "hiddenCreeps=";
        for (size_t i = 0; i < s.hiddenCreeps.size(); ++i) out += (i ? "," : "") + std::to_string(s.hiddenCreeps[i]);
        out += "\n";
        out += "retriCreeps=";
        for (size_t i = 0; i < s.retri.creeps.size(); ++i) out += (i ? "," : "") + std::to_string(s.retri.creeps[i]);
        out += "\n";
    }
    for (int i = 0; i < C_Count; ++i) {
        char l[96];
        std::snprintf(l, sizeof l, "c_%s=%.4f,%.4f,%.4f\ncr_%s=%d\n", kPalette[i].key, s.pal.rgb[i][0], s.pal.rgb[i][1], s.pal.rgb[i][2], kPalette[i].key, s.pal.rainbow[i] ? 1 : 0);
        out += l;
    }
    return out;
}

namespace detail {
inline bool ParseFloat(const char* v, float& out) {
    char* end = nullptr;
    const float f = std::strtof(v, &end);
    if (end == v || !std::isfinite(f)) return false;
    out = f;
    return true;
}
inline bool ParseBool(const char* v, bool& out) {
    if (v[0] == '0' && v[1] == 0) { out = false; return true; }
    if (v[0] == '1' && v[1] == 0) { out = true; return true; }
    return false;
}
inline bool ParseRgb(const char* v, float out[3]) {
    float t[3];
    const char* p = v;
    for (int i = 0; i < 3; ++i) {
        char* end = nullptr;
        t[i] = std::strtof(p, &end);
        if (end == p || !std::isfinite(t[i])) return false;
        p = end;
        if (i < 2) { if (*p != ',') return false; ++p; }
    }
    if (*p != 0) return false;
    for (int i = 0; i < 3; ++i) out[i] = t[i];
    return true;
}
} // namespace detail

// Applies "key=value" lines on top of s. Unknown keys and malformed values are skipped (the old value stays). Returns applied count.
inline int Parse(const std::string& text, Settings& s) {
    int applied = 0;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        const std::string line = text.substr(pos, nl - pos);
        pos = nl + 1;
        const size_t eq = line.find('=');
        if (eq == std::string::npos || eq == 0) continue;
        const std::string k = line.substr(0, eq);
        const char* v = line.c_str() + eq + 1;
        bool ok = false;
        float f = 0;
        auto B = [&](bool& dst) { ok = detail::ParseBool(v, dst); };
        auto F = [&](float& dst) { ok = detail::ParseFloat(v, f); if (ok) dst = f; };
        if (k == "enabled") B(s.enabled);
        else if (k == "boxes") B(s.boxes);
        else if (k == "snaplines") B(s.snaplines);
        else if (k == "names") B(s.names);
        else if (k == "health") B(s.health);
        else if (k == "distance") B(s.distance);
        else if (k == "cooldowns") B(s.cooldowns);
        else if (k == "enemiesOnly") B(s.enemiesOnly);
        else if (k == "includeDead") B(s.includeDead);
        else if (k == "creeps") B(s.creeps);
        else if (k == "bosses") B(s.bosses);
        else if (k == "bossEdge") B(s.bossEdge);
        else if (k == "selfBox") B(s.selfBox);
        else if (k == "cooldownsLeft") B(s.cooldownsLeft);
        else if (k == "radar") B(s.radar);
        else if (k == "enemyPanel") B(s.enemyPanel);
        else if (k == "enemyArrows") B(s.enemyArrows);
        else if (k == "healthByHp") B(s.healthByHp);
        else if (k == "retriMargin") F(s.retri.margin);
        else if (k == "retriRange") F(s.retri.range);
        else if (k == "retriLord") B(s.retri.lord);
        else if (k == "retriTurtle") B(s.retri.turtle);
        else if (k == "retriBossRange") F(s.retri.bossRange);
        else if (k == "retriSource") { ok = detail::ParseFloat(v, f) && (f == 0.0f || f == 1.0f || f == 2.0f); if (ok) s.retri.source = static_cast<int>(f); }
        else if (k == "retriCustomBase") F(s.retri.customBase);
        else if (k == "retriCustomPerLevel") F(s.retri.customPerLevel);
        else if (k == "fakeName") B(s.fakeName);
        else if (k == "lowOverlayFps") B(s.lowOverlayFps);
        else if (k == "fakeNameX") F(s.fakeNameX);
        else if (k == "fakeNameY") F(s.fakeNameY);
        else if (k == "fakeNameW") F(s.fakeNameW);
        else if (k == "fakeNameH") F(s.fakeNameH);
        else if (k == "fakeNameText") { s.fakeNameText = CleanName(v); ok = true; }
        else if (k == "hiddenCreeps") {
            s.hiddenCreeps.clear();
            for (const char* q = v; *q && s.hiddenCreeps.size() < kMaxHiddenCreeps;) {
                char* end = nullptr;
                const long id = std::strtol(q, &end, 10);
                if (end == q) break;
                if (id > 0 && id < 10000000) s.hiddenCreeps.push_back(static_cast<int32_t>(id));
                q = *end == ',' ? end + 1 : end;
            }
            ok = true;
        }
        else if (k == "retriCreeps") {
            s.retri.creeps.clear();
            for (const char* q = v; *q;) {
                char* end = nullptr;
                const long id = std::strtol(q, &end, 10);
                if (end == q) break;
                if (id > 0 && id < 10000000 && !retri::HasCreep(s.retri, static_cast<int32_t>(id))) retri::ToggleCreep(s.retri, static_cast<int32_t>(id));
                q = *end == ',' ? end + 1 : end;
            }
            ok = true;
        }
        else if (k == "radarFrame") B(s.radarFrame);
        else if (k == "ultAlert") B(s.ultAlert);
        else if (k == "ultAlertEnemiesOnly") B(s.ultAlertEnemiesOnly);
        else if (k == "ultAlertSound") B(s.ultAlertSound);
        else if (k == "counterBelowBox") B(s.counterBelowBox);
        else if (k == "counterShowItems") B(s.counterShowItems);
        else if (k == "snaplineOpacity") F(s.snaplineOpacity);
        else if (k == "ultAlertScale") F(s.ultAlertScale);
        else if (k == "snaplineThickness") F(s.snaplineThickness);
        else if (k.rfind("c_", 0) == 0) {
            for (int i = 0; i < C_Count; ++i)
                if (k.compare(2, std::string::npos, kPalette[i].key) == 0) ok = detail::ParseRgb(v, s.pal.rgb[i]);
        }
        else if (k.rfind("cr_", 0) == 0) {
            for (int i = 0; i < C_Count; ++i)
                if (k.compare(3, std::string::npos, kPalette[i].key) == 0) B(s.pal.rainbow[i]);
        }
        else if (k == "radarX") F(s.radarX);
        else if (k == "radarY") F(s.radarY);
        else if (k == "panelX") F(s.panelX);
        else if (k == "panelY") F(s.panelY);
        else if (k == "showNames") B(s.showNames);
        else if (k == "streamproof") B(s.streamproof);
        else if (k == "droneView") B(s.droneView);
        else if (k == "droneFov") F(s.droneFov);
        else if (k == "lineThickness") F(s.lineThickness);
        else if (k == "guiOpacity") F(s.guiOpacity);
        else if (k == "boxStyle") { ok = detail::ParseFloat(v, f) && (f == 0.0f || f == 1.0f); if (ok) s.boxStyle = f == 1.0f ? BoxStyle::Full : BoxStyle::Corners; }
        else if (k == "snapRange") F(s.snapRange);
        else if (k == "uiSize") { ok = detail::ParseFloat(v, f) && f >= 1.0f && f <= 5.0f && f == std::floor(f); if (ok) s.uiSize = static_cast<int>(f); }
        else if (k == "posSource") { ok = detail::ParseFloat(v, f) && (f == 0.0f || f == 1.0f); if (ok) s.posSource = static_cast<int>(f); }
        else if (k == "boxColor") ok = detail::ParseRgb(v, s.boxColor);
        else if (k == "lineColor") ok = detail::ParseRgb(v, s.lineColor);
        else if (k == "guiColor") ok = detail::ParseRgb(v, s.guiColor);
        else if (k == "rainbowBox") B(s.rainbowBox);
        else if (k == "rainbowLine") B(s.rainbowLine);
        else if (k == "rainbowGui") B(s.rainbowGui);
        if (ok) ++applied;
    }
    Sanitize(s);
    return applied;
}

inline bool SaveFile(const Settings& s, const std::string& path) {
    if (path.empty()) return false;
    const std::string tmp = path + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) return false;
    const std::string data = Serialize(s);
    const bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
    const bool closed = std::fclose(f) == 0;
    if (!ok || !closed) { std::remove(tmp.c_str()); return false; }
    return std::rename(tmp.c_str(), path.c_str()) == 0;
}

// Missing/unreadable file leaves s untouched and returns false. Files over 8 KiB are rejected.
inline bool LoadFile(Settings& s, const std::string& path) {
    if (path.empty()) return false;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    char buf[8192];
    const size_t n = std::fread(buf, 1, sizeof buf, f);
    const bool tooBig = n == sizeof buf;
    std::fclose(f);
    if (tooBig || n == 0) return false;
    Parse(std::string(buf, n), s);
    return true;
}

} // namespace ui
