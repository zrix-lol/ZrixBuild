#import <UIKit/UIKit.h>
#import <Metal/Metal.h>
#import <MetalKit/MetalKit.h>
#import <QuartzCore/QuartzCore.h>
#import <AudioToolbox/AudioToolbox.h>

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <cstring>
#include <vector>

#include "imgui.h"
#include "imgui_impl_metal.h"

#include "anticheat.h"
#include "breadcrumb.h"
#include "game.h"
#include "hero_icons.h"
#include "license_client.h"
#include "offsets_load.h"
#include "overlay.h"
#include "ui.h"

namespace {

ui::Settings          g_set;
ui::State             g_ui;
ui::Diag              g_diag;
game::Game            g_game;
esp::DroneView        g_drone;
static std::string DocumentsFile(const char* name) {
    NSArray<NSString*>* dirs = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES);
    if (dirs.count == 0) return std::string();
    return std::string([[dirs.firstObject stringByAppendingPathComponent:[NSString stringWithUTF8String:name]] UTF8String]);
}
static void WriteText(const std::string& path, const std::string& text) {
    if (path.empty()) return;
    const std::string tmp = path + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) return;
    const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    if (std::fclose(f) == 0 && ok) std::rename(tmp.c_str(), path.c_str());
    else std::remove(tmp.c_str());
}
float                 g_uiScale = 1.0f;   // menu size factor of the last frame (ui::MenuScale)
std::vector<CGRect>   g_hitRects;   // menu rects from the last frame; touches elsewhere pass through to the game
CFTimeInterval        g_lastTime = 0;
// [USER] wants the snapline to always show, locked on the local hero, even while the camera is pointed away
// from them: the last point where the hero's own foot really did project, kept until it projects again. Reset
// whenever the match/battle session changes so a stale point from an earlier match is never shown.
esp::Vec2             g_lastMeFoot{};
bool                  g_haveLastMeFoot = false;
uint64_t              g_lastMeFootBm = 0;

std::string PresetPath() {
    NSArray<NSString*>* dirs = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES);
    if (dirs.count == 0) return std::string();
    return std::string([[dirs.firstObject stringByAppendingPathComponent:@"rez_exploit.cfg"] UTF8String]);
}

// [USER] settings profiles: 3 named slots besides the one auto-loaded/auto-saved rez_exploit.cfg file.
std::string ProfilePath(int slot) {
    NSArray<NSString*>* dirs = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES);
    if (dirs.count == 0) return std::string();
    NSString* name = [NSString stringWithFormat:@"rez_profile_%d.cfg", slot + 1];
    return std::string([[dirs.firstObject stringByAppendingPathComponent:name] UTF8String]);
}

int ProfileExistsMask() {
    int mask = 0;
    for (int i = 0; i < 3; ++i) {
        const std::string path = ProfilePath(i);
        if (!path.empty()) { FILE* f = std::fopen(path.c_str(), "rb"); if (f) { std::fclose(f); mask |= 1 << i; } }
    }
    return mask;
}

// World position -> overlay points: the foot point, and (when the head projects too) a box of the given world height / aspect.
struct Projected { esp::Vec2 foot; esp::Box box{0, 0, 0, 0}; bool haveFoot = false, haveBox = false; };

Projected Project(const game::Frame& f, const esp::Vec3& pos, float heightUnits, float aspect, float viewW, float viewH, bool wantBox = true) {
    Projected r;
    esp::Vec3 footPx, headPx;
    if (!g_game.WorldToScreen(pos, footPx) || !esp::ScreenPixelsToOverlay(footPx, f.pixelW, f.pixelH, viewW, viewH, r.foot)) return r;
    r.haveFoot = true;
    if (!wantBox) return r;
    const esp::Vec3 headWorld{pos.x, pos.y + heightUnits, pos.z};
    esp::Vec2 head;
    if (!g_game.WorldToScreen(headWorld, headPx) || !esp::ScreenPixelsToOverlay(headPx, f.pixelW, f.pixelH, viewW, viewH, head)) return r;
    r.haveBox = esp::BoxFromFootHead(r.foot, head, aspect, r.box);
    return r;
}

// Hero box (screen box of a player-sized body). False when either point is behind the camera or the box is degenerate.
bool ProjectBox(const game::Frame& f, const esp::Vec3& pos, float viewW, float viewH, esp::Box& box) {
    const Projected p = Project(f, pos, cfg::kBoxHeightWorldUnits, cfg::kBoxAspect, viewW, viewH);
    box = p.box;
    return p.haveBox;
}

// Single ground point only (no head point, so no box height/aspect check): succeeds whenever the box itself
// would fail only because the head point did not project (common near screen edges / steep camera angles).
// Used for snaplines, which need just a point to aim at, not a full body-sized box.
bool ProjectFoot(const game::Frame& f, const esp::Vec3& pos, float viewW, float viewH, esp::Vec2& foot) {
    const Projected p = Project(f, pos, cfg::kBoxHeightWorldUnits, cfg::kBoxAspect, viewW, viewH, /*wantBox=*/false);
    foot = p.foot;
    return p.haveFoot;
}

void DrawHealthBar(ImDrawList* dl, const esp::Box& b, int32_t hp, int32_t hpMax) {
    const ImU32 custom = ui::EspColor(g_set, ui::C_Health);
    const float frac = esp::HealthFraction(hp, hpMax);
    const float bx = b.x0 - 6.0f;
    dl->AddRectFilled(ImVec2(bx - 1, b.y0 - 1), ImVec2(bx + 3, b.y1 + 1), IM_COL32(0, 0, 0, 200));
    dl->AddRectFilled(ImVec2(bx, b.y1 - (b.y1 - b.y0) * frac), ImVec2(bx + 2, b.y1), g_set.healthByHp ? ImGui::GetColorU32(ImVec4(1.0f - frac, frac, 0.1f, 1.0f)) : custom);
}

// Jungle creeps and objectives have their own colours, so a Lord/Turtle never blends in with a hero box.
ImU32 MonsterColor(esp::MonsterKind k) {
    switch (k) {
        case esp::MonsterKind::Turtle: return ui::EspColor(g_set, ui::C_Turtle);
        case esp::MonsterKind::Lord:   return ui::EspColor(g_set, ui::C_Lord);
        case esp::MonsterKind::Boss:   return ui::EspColor(g_set, ui::C_Boss);
        default:                       return ui::EspColor(g_set, ui::C_CampNeutral);
    }
}

// Lord / Turtle / other ShowBoss types. Creeps are drawn from the camp list (DrawCamps), never from here.
void DrawMonsters(const game::Frame& f, float viewW, float viewH) {
    const ui::Settings& s = g_set;
    if (!s.bosses) return;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    for (const auto& m : f.monsters) {
        if (m.kind == esp::MonsterKind::Creep) continue;
        const esp::Vec3 at3 = esp::SnapDrawPos(m);   // a boss the client has no numbers for stands at its camp spot
        if (!m.hpKnown && at3.x == 0.0f && at3.y == 0.0f && at3.z == 0.0f) continue;
        Projected p = Project(f, at3, cfg::kBossBoxHeightWorldUnits, cfg::kBossBoxAspect, viewW, viewH, /*wantBox=*/false);
        if (!p.haveFoot) continue;

        char label[24], sub[48], dist[16];
        if (m.kind == esp::MonsterKind::Turtle) std::snprintf(label, sizeof label, "TURTLE");
        else if (m.kind == esp::MonsterKind::Lord) std::snprintf(label, sizeof label, "LORD");
        else std::snprintf(label, sizeof label, "BOSS %d", m.wildType);
        dist[0] = 0;
        if (s.distance) std::snprintf(dist, sizeof dist, "  %.0f", esp::Distance(f.local.pos, at3));
        if (m.isDead) {
            if (m.deathSeen && m.haveRespawn) std::snprintf(sub, sizeof sub, "respawn %s%s", esp::FormatCountdown(m.respawnInMs).c_str(), dist);
            else if (m.deathSeen) std::snprintf(sub, sizeof sub, "dead %s%s", esp::FormatCountdown(m.deadForMs).c_str(), dist);
            else std::snprintf(sub, sizeof sub, "dead%s", dist);
        } else if (m.hpKnown) {
            const int pct = static_cast<int>(esp::HealthFraction(m.hp, m.hpMax) * 100.0f + 0.5f);
            std::snprintf(sub, sizeof sub, "%d%%%s", pct, dist);
        } else {
            std::snprintf(sub, sizeof sub, "hp?%s", dist);
        }
        const ImU32 col = m.isDead ? ui::EspColor(s, ui::C_Dead) : MonsterColor(m.kind);

        esp::Vec2 at, dir;
        if (s.bossEdge && esp::EdgeMarker(p.foot, viewW, viewH, 26.0f, at, dir)) {  // off screen: arrow on the edge
            ui::DrawEdgeMarker(dl, at, dir, label, sub, col);
            continue;
        }
        if (m.isDead) {
            dl->AddCircle(ImVec2(p.foot.x, p.foot.y), 6.0f, IM_COL32(0, 0, 0, 160), 0, 3.0f);
            dl->AddCircle(ImVec2(p.foot.x, p.foot.y), 6.0f, col, 0, 1.6f);
            ui::DrawEspName(dl, ImVec2(p.foot.x, p.foot.y - 9.0f), label, sub, col);
            continue;
        }
        p = Project(f, at3, cfg::kBossBoxHeightWorldUnits, cfg::kBossBoxAspect, viewW, viewH);
        if (!p.haveBox) continue;
        const float cx = (p.box.x0 + p.box.x1) * 0.5f;
        ui::DrawEspBox(dl, p.box, col, s.boxStyle, s.lineThickness);
        if (s.health && m.hpKnown) DrawHealthBar(dl, p.box, m.hp, m.hpMax);
        ui::DrawEspName(dl, ImVec2(cx, p.box.y0), label, sub, col);
    }
}

// Jungle camps grouped from the game's spawn spots. Alive members get a box; a fully cleared camp gets one marker with its respawn countdown.
// All camps use the one creep box colour.
void DrawCamps(const game::Frame& f, float viewW, float viewH) {
    const ui::Settings& s = g_set;
    if (!s.creeps) return;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    for (const auto& v : f.camps) {
        if (std::find(s.hiddenCreeps.begin(), s.hiddenCreeps.end(), v.primaryId) != s.hiddenCreeps.end()) continue;
        const ImU32 col = ui::EspColor(s, ui::C_CampNeutral);   // one creep box colour for every camp
        const char* name = v.label.c_str();
        char dist[16];
        if (v.state == esp::CampState::Dead) {
            Projected p = Project(f, v.spot, cfg::kCreepBoxHeightWorldUnits, cfg::kCreepBoxAspect, viewW, viewH, /*wantBox=*/false);
            if (!p.haveFoot || p.foot.x < -60.0f || p.foot.x > viewW + 60.0f || p.foot.y < -60.0f || p.foot.y > viewH + 60.0f) continue;
            char sub[48];
            dist[0] = 0;
            if (s.distance) std::snprintf(dist, sizeof dist, "  %.0f", esp::Distance(f.local.pos, v.spot));
            if (v.timerKnown) std::snprintf(sub, sizeof sub, "respawn %s%s%s", v.fromGame ? "" : "~", esp::FormatCountdown(v.respawnInMs).c_str(), dist);
            else if (v.clearSeen) std::snprintf(sub, sizeof sub, "dead %s%s", esp::FormatCountdown(v.deadForMs).c_str(), dist);
            else std::snprintf(sub, sizeof sub, "dead%s", dist);
            const ImU32 dim = ui::EspColor(s, ui::C_Dead);
            dl->AddCircle(ImVec2(p.foot.x, p.foot.y), 6.0f, IM_COL32(0, 0, 0, 160), 0, 3.0f);
            dl->AddCircle(ImVec2(p.foot.x, p.foot.y), 6.0f, col, 0, 1.6f);
            ui::DrawEspName(dl, ImVec2(p.foot.x, p.foot.y - 9.0f), name, sub, dim);
            continue;
        }
        // Alive or partial: the living members only. A dead member of a partial camp draws nothing (the camp is waiting for the others).
        for (const auto& m : v.m) {
            if (m.dead || !m.posOk) continue;
            Projected p = Project(f, m.pos, cfg::kCreepBoxHeightWorldUnits, cfg::kCreepBoxAspect, viewW, viewH, /*wantBox=*/false);
            if (!p.haveFoot || p.foot.x < -60.0f || p.foot.x > viewW + 60.0f || p.foot.y < -60.0f || p.foot.y > viewH + 60.0f) continue;
            p = Project(f, m.pos, cfg::kCreepBoxHeightWorldUnits, cfg::kCreepBoxAspect, viewW, viewH);
            if (!p.haveBox) continue;
            const float cx = (p.box.x0 + p.box.x1) * 0.5f;
            ui::DrawEspBox(dl, p.box, col, s.boxStyle, std::max(1.0f, s.lineThickness * 0.7f));
            if (s.health && m.hpKnown) DrawHealthBar(dl, p.box, m.hp, m.hpMax);
            dist[0] = 0;
            if (s.distance) std::snprintf(dist, sizeof dist, "%.0f", esp::Distance(f.local.pos, m.pos));
            if (m.hpKnown) {
                char sub[40];
                std::snprintf(sub, sizeof sub, "%d%%%s%s", static_cast<int>(esp::HealthFraction(m.hp, m.hpMax) * 100.0f + 0.5f), s.distance ? "  " : "", dist);
                ui::DrawEspName(dl, ImVec2(cx, p.box.y0), name, sub, col);
            } else {
                ui::DrawEspName(dl, ImVec2(cx, p.box.y0), name, dist, col);   // numbers not received yet: name (+ distance) only
            }
        }
    }
}

// Edge arrows for living enemy heroes that are outside the screen. Independent of the box ESP.
void DrawEnemyArrows(const game::Frame& f, float viewW, float viewH) {
    if (!g_set.enemyArrows || f.status != game::Status::Ready || !f.haveCamera || !f.haveLocal) return;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    for (const auto& e : f.players) {
        if (e.addr == f.local.addr || !esp::IsEnemy(e, f.local) || e.dead || e.hp <= 0) continue;
        const Projected p = Project(f, e.pos, 1.0f, 1.0f, viewW, viewH, /*wantBox=*/false);
        esp::Vec2 at, dir;
        if (!p.haveFoot || !esp::EdgeMarker(p.foot, viewW, viewH, 26.0f, at, dir)) continue;
        char dist[16];
        std::snprintf(dist, sizeof dist, "%.0f", esp::Distance(f.local.pos, e.pos));
        ui::DrawEdgeMarker(dl, at, dir, e.name.empty() ? "ENEMY" : e.name.c_str(), dist,
                           ui::EspColor(g_set, ui::C_Arrow, e.canSight ? 1.0f : 0.67f));
    }
}

hud::Basis RadarBasis(const game::Frame& f, float viewW, float viewH) {
    if (!g_set.radar || f.status != game::Status::Ready || !f.haveCamera || !f.haveLocal) return hud::Basis{};
    const esp::Vec3 m = f.local.pos;
    const Projected a = Project(f, m, 1.0f, 1.0f, viewW, viewH, false), x = Project(f, esp::Vec3{m.x + 4.0f, m.y, m.z}, 1.0f, 1.0f, viewW, viewH, false),
                    z = Project(f, esp::Vec3{m.x, m.y, m.z + 4.0f}, 1.0f, 1.0f, viewW, viewH, false);
    return a.haveFoot && x.haveFoot && z.haveFoot ? hud::MakeBasis(a.foot, x.foot, z.foot) : hud::Basis{};
}

// Runs right after Poll, on the same frame's data. All checks are made here, immediately before the cast.
void StepRetribution(game::Frame& f, bool menuOpen) {
    static CFTimeInterval lastTry = 0;
    static std::string lastCast;
    std::string& state = g_diag.retriState;
    auto say = [&](const char* text) { state = lastCast.empty() ? std::string(text) : std::string(text) + "; last: " + lastCast; };
    if (!g_set.autoRetri) { lastCast.clear(); state = "off"; return; }
    if (f.status != game::Status::Ready || !f.haveLocal) return say("not in a match");
    if (f.mySummonSkillId <= 0) return say("battle spell / level not read");
    char buf[200];
    if (!retri::IsRetributionName(f.mySummonName)) {
        std::snprintf(buf, sizeof buf, "spell %d '%s' is not recognised as Retribution", f.mySummonSkillId, f.mySummonName.c_str());
        return say(buf);
    }
    const float dmg = retri::EffectiveDamage(g_set.retri, f.retriDamage, f.myLevel);
    if (dmg <= 0) {
        std::snprintf(buf, sizeof buf, "damage not read: %s", g_set.retri.source == retri::kSourceButton ? f.retriWhy.c_str() : (g_set.retri.source == retri::kSourceCustom ? "custom damage is 0" : "hero level not read"));
        return say(buf);
    }
    if (menuOpen) return say("paused while the menu is open");
    if (UIApplication.sharedApplication.applicationState != UIApplicationStateActive) return say("app not active");
    const esp::EntitySnapshot* me = nullptr;
    for (const auto& p : f.players) if (p.addr == f.local.addr) { me = &p; break; }
    if (!me || me->dead || me->hp <= 0) return say("hero dead or not listed");
    if (!f.haveNow) return say("cooldowns not readable");
    if (!retri::SpellReady(f.mySummonSkillId, me->cds)) return say("cooling down");
    retri::Target t;
    if (!retri::Pick(g_set.retri, dmg, me->pos, retri::Collect(g_set.retri, f.monsters, f.camps), t)) {
        std::snprintf(buf, sizeof buf, "armed: level %d, damage %.0f, no lethal target in range", f.myLevel, dmg);
        return say(buf);
    }
    const CFTimeInterval now = CACurrentMediaTime();
    if (now - lastTry < retri::kRetryMs / 1000.0) return say("waiting before retry");
    lastTry = now;
    int result = -1;
    std::string why;
    const bool called = g_game.CastSpell(f.mySummonSkillId, me->pos, t.pos, result, why);
    static const char* const kinds[] = {"Lord", "Turtle", "Creep"};
    if (called) std::snprintf(buf, sizeof buf, "%s hp %d, damage %.0f, distance %.1f -> result %d", kinds[static_cast<int>(t.kind)], t.hp, dmg, t.dist, result);
    else std::snprintf(buf, sizeof buf, "cast refused: %s", why.c_str());
    lastCast = buf;
    say("cast attempted");
}

// Works without the box ESP.
void DrawMyFakeName(const game::Frame& f, float viewW, float viewH) {
    if (!g_set.fakeName || f.status != game::Status::Ready || !f.haveCamera || !f.haveLocal) return;
    const esp::EntitySnapshot* me = &f.local;
    for (const auto& p : f.players) if (p.addr == f.local.addr) { me = &p; break; }
    if (me->dead || me->hp <= 0) return;
    esp::Box b;
    if (!ProjectBox(f, me->pos, viewW, viewH, b)) return;
    ui::DrawFakeName(ImGui::GetBackgroundDrawList(), ImVec2((b.x0 + b.x1) * 0.5f + g_set.fakeNameX, b.y0 + g_set.fakeNameY), g_set);
}

void DrawEsp(const game::Frame& f, float viewW, float viewH) {
    const ui::Settings& s = g_set;
    if (!s.enabled || f.status != game::Status::Ready || !f.haveCamera || !f.haveLocal) return;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const esp::Vec3 localPos = f.local.pos;

    // My own hero: the snapshot from the player list (it carries cooldown data), or the standalone local snapshot.
    const esp::EntitySnapshot* me = &f.local;
    for (const auto& p : f.players) if (p.addr == f.local.addr) { me = &p; break; }
    esp::Box myBox;
    const bool haveMeBox = ProjectBox(f, me->pos, viewW, viewH, myBox);
    if (s.boxes && s.selfBox && haveMeBox && !me->dead && me->hp > 0) {
        ui::DrawEspBox(dl, myBox, ui::BoxColor(s, false), s.boxStyle, s.lineThickness);
        if (s.health) DrawHealthBar(dl, myBox, me->hp, me->hpMax);
    }
    // Snapline origin: just the foot point, not the full box -- an extreme camera angle can fail to project the
    // head point (box height) while the ground point under the hero still projects fine, and the origin should
    // not lose its anchor just because the box itself could not be drawn this frame.
    if (f.battleManager != g_lastMeFootBm) { g_lastMeFootBm = f.battleManager; g_haveLastMeFoot = false; }   // new match: forget the old point
    esp::Vec2 meFoot;
    const bool haveMeFoot = ProjectFoot(f, me->pos, viewW, viewH, meFoot);
    esp::Vec2 lineFrom{};
    bool haveLineFrom = esp::SnaplineOrigin(haveMeFoot, meFoot, viewW, viewH, lineFrom);
    if (haveLineFrom) { g_lastMeFoot = lineFrom; g_haveLastMeFoot = true; }
    else if (g_haveLastMeFoot) { lineFrom = g_lastMeFoot; haveLineFrom = true; }   // [USER] always show, locked on my hero: last real point instead of none

    for (const auto& e : f.players) {
        if (e.addr == f.local.addr || e.self) continue;
        if (s.enemiesOnly && !esp::IsEnemy(e, f.local)) continue;
        if (!s.includeDead && (e.dead || e.hp <= 0)) continue;

        esp::Box b;
        const bool haveBox = ProjectBox(f, e.pos, viewW, viewH, b);
        esp::Vec2 foot;
        const bool haveFoot = haveBox ? (foot = esp::Vec2{(b.x0 + b.x1) * 0.5f, b.y1}, true) : ProjectFoot(f, e.pos, viewW, viewH, foot);
        if (!haveBox && !haveFoot) continue;   // nothing projects for this entity at all: skip it entirely

        const bool enemy = esp::IsEnemy(e, f.local);
        const ImU32 col = ui::BoxColor(s, enemy);
        if (haveBox) {
            if (s.boxes) ui::DrawEspBox(dl, b, col, s.boxStyle, s.lineThickness);
            if (s.health) DrawHealthBar(dl, b, e.hp, e.hpMax);

            // Compact name pill above the box: "Name  42" (distance dimmer); only the distance when names are off.
            char dist[16];
            std::snprintf(dist, sizeof dist, "%.0f", esp::Distance(localPos, e.pos));
            if (s.names && !e.name.empty())
                ui::DrawEspName(dl, ImVec2(foot.x, b.y0), e.name.c_str(), s.distance ? dist : "", col, ui::EspColor(s, ui::C_Name), ui::EspColor(s, ui::C_Distance));
            else if (s.distance) ui::DrawEspName(dl, ImVec2(foot.x, b.y0), dist, "", col, ui::EspColor(s, ui::C_Distance));

            if (s.counterBelowBox && enemy && !e.name.empty())
                ui::DrawCounterRow(dl, ImVec2(foot.x, b.y1), s.counterShowItems, e.name);
        }

        // Snapline target: the box's foot point when the box drew, otherwise the bare ground projection -- so
        // the line still reaches a hero whose box could not be built this frame (near the screen edge / a steep
        // camera angle), instead of disappearing until the whole box becomes projectable again.
        if (s.snaplines && haveLineFrom && haveFoot && esp::Distance(localPos, e.pos) <= s.snapRange) {
            const float op = s.snaplineOpacity / 100.0f;
            const ImU32 lc = ui::LineColor(s, op);
            dl->AddLine(ImVec2(lineFrom.x, lineFrom.y), ImVec2(foot.x, foot.y), IM_COL32(0, 0, 0, static_cast<int>(120 * op)), s.snaplineThickness + 2.0f);
            dl->AddLine(ImVec2(lineFrom.x, lineFrom.y), ImVec2(foot.x, foot.y), lc, s.snaplineThickness);
        }

        if (!haveBox) continue;   // cooldowns below are anchored on the box edge; nothing more to draw without it

        if (s.cooldowns && f.haveNow) {
            std::string spell;
            if (e.spellId > 0) {
                const auto nm = f.spellNames.find(e.spellId);
                spell = esp::FormatSpellToken(nm != f.spellNames.end() ? nm->second : std::string(), e.spellRemaining);
            }
            // chosen side (on the left it clears the health bar): S1, S2, S3 (S4), battle spell. The spell shows even when no S slot could be built.
            ui::DrawEspSkills(dl, ImVec2(s.cooldownsLeft ? b.x0 - 10.0f : b.x1 + 6.0f, b.y0), s.cooldownsLeft, e.skills, spell, e.spellRemaining == 0, ui::EspColor(s, ui::C_SkillReady), ui::EspColor(s, ui::C_SkillCooldown));
            if (e.skills.empty()) {
                // hero skill config unreadable: fall back to the raw cooldown entries (spell name or #id)
                float y = b.y1 + 2.0f;
                int shown = 0;
                for (const auto& c : e.cds) {
                    if (c.remaining == 0) continue;
                    if (shown++ >= 4) break;
                    char t[64];
                    const auto nm = f.spellNames.find(c.spellId);
                    if (nm != f.spellNames.end()) std::snprintf(t, sizeof t, "%s %.1fs", nm->second.c_str(), c.remaining / 1000.0f);
                    else std::snprintf(t, sizeof t, "#%d %.1fs", c.spellId, c.remaining / 1000.0f);
                    ui::DrawEspLine(dl, ImVec2(b.x0, y), col, t);
                    y += 12.0f;
                }
            }
        }
    }

    DrawCamps(f, viewW, viewH);
    DrawMonsters(f, viewW, viewH);
}

} // namespace

// ---- Streamproof ----------------------------------------------------------------------------------------------
// The overlay's layer is re-parented into the hidden "canvas" layer of a secure UITextField. iOS leaves that layer out of screen
// recording, AirPlay/QuickTime mirroring and screenshots, while on the phone's own screen it looks the same.
// UNVERIFIED on a device: it depends on UIKit's private view structure (the canvas layer is found by its delegate's class name,
// with the last sublayer as fallback) and on a CAMetalLayer surviving the move.
//
// Version 1 lost the whole overlay (menu, R button, ESP) on the first touch. The suspected cause is UIKit re-laying out or rebuilding
// the secure field on touch, which detaches or clips the moved layer. So the layer tree is now checked EVERY FRAME while streamproof is on
// and repaired immediately (re-attach, re-create the field, un-clip the canvas). If repairs keep happening (more than kMaxRepairs within
// kRepairWindow seconds) the feature switches itself off so the menu can never stay invisible; the reason is shown on the Interface page.
static UITextField* g_secureField = nil;
static bool g_streamOn = false;       // overlay layer is supposed to live in the secure canvas
static bool g_streamPending = false;  // an apply/remove is queued on the main queue
static std::string g_streamStatus = "off";
static int g_streamRepairs = 0;       // total repairs this session (shown in the status)
static std::string g_streamLastRepair;
static CFTimeInterval g_repairWindowStart = 0;
static int g_repairsInWindow = 0;
static constexpr int kMaxRepairs = 12;
static constexpr CFTimeInterval kRepairWindow = 3.0;

static CALayer* FindCanvasLayer(UITextField* f) {
    CALayer* last = nil;
    for (CALayer* l in f.layer.sublayers) {
        last = l;
        if ([NSStringFromClass([l.delegate class]) containsString:@"Canvas"]) return l;
    }
    return last;
}

static void SetStreamStatus() {
    char b[160];
    if (g_streamOn) std::snprintf(b, sizeof b, "on (repairs %d%s%s)", g_streamRepairs, g_streamLastRepair.empty() ? "" : ", last: ", g_streamLastRepair.c_str());
    else if (g_streamLastRepair.empty()) std::snprintf(b, sizeof b, "off");
    else std::snprintf(b, sizeof b, "off (%s)", g_streamLastRepair.c_str());
    g_streamStatus = b;
}

// Moves the host layer back under the window layer and drops the secure field.
static void RemoveStreamproof(UIView* host) {
    CALayer* back = host.window ? host.window.layer : g_secureField.layer.superlayer;
    if (back && host.layer.superlayer != back) [back addSublayer:host.layer];
    [g_secureField.layer removeFromSuperlayer];
    [g_secureField removeFromSuperview];
    g_secureField = nil;
    g_streamOn = false;
}

static bool BuildStreamproof(UIView* host) {
    CALayer* parent = host.window ? host.window.layer : host.layer.superlayer;
    if (!parent) { g_streamLastRepair = "waiting for the window"; return false; }
    if (g_secureField) { [g_secureField.layer removeFromSuperlayer]; [g_secureField removeFromSuperview]; g_secureField = nil; }
    UITextField* f = [[UITextField alloc] initWithFrame:host.bounds];
    f.secureTextEntry = YES;
    f.userInteractionEnabled = NO;
    f.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    [host addSubview:f];  // UIKit builds the secure canvas layer for a field that is in a view hierarchy
    CALayer* canvas = FindCanvasLayer(f);
    if (!canvas) {
        [f removeFromSuperview];
        g_streamLastRepair = "no secure canvas layer on this iOS";
        return false;
    }
    f.layer.frame = host.bounds;
    f.layer.masksToBounds = NO;
    [parent addSublayer:f.layer];
    canvas.masksToBounds = NO;
    canvas.frame = host.bounds;
    [canvas addSublayer:host.layer];
    host.layer.frame = host.bounds;
    g_secureField = f;
    g_streamOn = true;
    return true;
}

// Every frame while on: verify the layer tree and repair it. Returns false when it gave up and switched the feature off.
static bool MaintainStreamproof(UIView* host) {
    const char* problem = nullptr;
    CALayer* canvas = g_secureField ? FindCanvasLayer(g_secureField) : nil;
    CALayer* top = host.window.layer;
    if (!g_secureField || !canvas) problem = "secure canvas lost";
    else if (top && g_secureField.layer.superlayer != top) problem = "secure field detached";
    else if (host.layer.superlayer != canvas) problem = "overlay layer detached";
    else if (canvas.masksToBounds || !CGRectEqualToRect(canvas.bounds, host.bounds) || g_secureField.layer.hidden || canvas.hidden) problem = "canvas clipped or hidden";
    if (!problem) return true;

    const CFTimeInterval now = CACurrentMediaTime();
    if (now - g_repairWindowStart > kRepairWindow) { g_repairWindowStart = now; g_repairsInWindow = 0; }
    ++g_repairsInWindow;
    ++g_streamRepairs;
    g_streamLastRepair = problem;
    if (g_repairsInWindow > kMaxRepairs) {
        RemoveStreamproof(host);
        g_set.streamproof = false;  // the menu switch follows, so it is visible that it was turned off
        g_streamLastRepair = std::string("auto-off: UIKit kept dropping the layer (") + problem + ")";
        return false;
    }
    if (strcmp(problem, "canvas clipped or hidden") == 0 && canvas) {
        // cheap repair: keep the field and just un-clip it
        canvas.masksToBounds = NO;
        canvas.hidden = NO;
        canvas.frame = host.bounds;
        g_secureField.layer.hidden = NO;
        g_secureField.layer.frame = host.bounds;
        return true;
    }
    if (g_secureField && canvas && top && strcmp(problem, "overlay layer detached") == 0) { [canvas addSublayer:host.layer]; return true; }
    if (g_secureField && canvas && top && strcmp(problem, "secure field detached") == 0) { [top addSublayer:g_secureField.layer]; return true; }
    // field/canvas lost: rebuild from scratch (puts the host layer back first so it is never left orphaned)
    CALayer* back = host.window.layer;
    if (back && host.layer.superlayer != back) [back addSublayer:host.layer];
    if (!BuildStreamproof(host)) { g_streamOn = false; return false; }
    return true;
}

// Called every frame from the draw callback. Adding/removing happens on the main queue after the current draw; the per-frame check is immediate.
static void UpdateStreamproof(UIView* host, bool want) {
    if (want && g_streamOn) {
        if (!MaintainStreamproof(host)) { SetStreamStatus(); return; }
    } else if (want == g_streamOn) {
        // both off: nothing to do
    } else if (!g_streamPending) {
        g_streamPending = true;
        __weak UIView* weakHost = host;
        dispatch_async(dispatch_get_main_queue(), ^{
            g_streamPending = false;
            UIView* h = weakHost;
            if (!h) return;
            if (want && !g_streamOn) {
                if (!BuildStreamproof(h)) { g_set.streamproof = false; g_streamLastRepair = g_streamLastRepair.empty() ? "could not enable" : g_streamLastRepair; }
                else g_streamLastRepair.clear();
            } else if (!want && g_streamOn) {
                RemoveStreamproof(h);
            }
        });
    }
    SetStreamStatus();
}

// The overlay never leaves landscape: the controller only allows the two landscape orientations, and a frame is skipped (cleared) if the view is
// ever taller than wide, so nothing is drawn or hit-tested in portrait.
static void AskFakeName();
static void AskLicenseKey();
static std::string g_bundleVersion;

// System blur of whatever is behind the overlay (the game), shown only with the key screen. It sits under the Metal view and takes no touches.
static UIVisualEffectView* g_blur = nil;
static void UpdateBlur(UIWindow* host, bool want) {
    static bool shown = false;
    if (!host || want == shown) return;
    shown = want;
    if (want && !g_blur) {
        g_blur = [[UIVisualEffectView alloc] initWithEffect:nil];
        g_blur.userInteractionEnabled = NO;
        g_blur.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    }
    if (want) {
        g_blur.frame = host.bounds;
        if (g_blur.superview != host) [host insertSubview:g_blur atIndex:0];
    }
    UIVisualEffectView* blur = g_blur;
    [UIView animateWithDuration:0.28 animations:^{ blur.effect = want ? [UIBlurEffect effectWithStyle:UIBlurEffectStyleDark] : nil; }
                     completion:^(BOOL) { if (!shown) [blur removeFromSuperview]; }];
}

@interface SceneController : UIViewController
@end
@implementation SceneController
- (UIInterfaceOrientationMask)supportedInterfaceOrientations { return UIInterfaceOrientationMaskLandscape; }
- (BOOL)shouldAutorotate { return YES; }
- (UIInterfaceOrientation)preferredInterfaceOrientationForPresentation { return UIInterfaceOrientationLandscapeRight; }
- (BOOL)prefersStatusBarHidden { return YES; }
@end

@interface SceneView : MTKView <MTKViewDelegate>
@property(nonatomic, strong) id<MTLCommandQueue> queue;
@end

@implementation SceneView

- (instancetype)initWithFrame:(CGRect)frame device:(id<MTLDevice>)device {
    self = [super initWithFrame:frame device:device];
    if (!self) return nil;
    self.delegate = self;
    self.queue = [device newCommandQueue];
    self.clearColor = MTLClearColorMake(0, 0, 0, 0);
    self.opaque = NO;
    self.layer.opaque = NO;
    self.backgroundColor = UIColor.clearColor;
    self.preferredFramesPerSecond = 60;
    self.multipleTouchEnabled = NO;
    return self;
}

- (void)mtkView:(MTKView*)view drawableSizeWillChange:(CGSize)size {}

- (void)drawInMTKView:(MTKView*)view {
    MTLRenderPassDescriptor* rpd = view.currentRenderPassDescriptor;
    id<CAMetalDrawable> drawable = view.currentDrawable;
    if (!rpd || !drawable) return;

    const CGSize bounds = view.bounds.size;
    if (bounds.width < bounds.height) {   // portrait: draw nothing and let every touch through
        g_hitRects.clear();
        id<MTLCommandBuffer> cbp = [self.queue commandBuffer];
        id<MTLRenderCommandEncoder> ep = [cbp renderCommandEncoderWithDescriptor:rpd];
        [ep endEncoding];
        [cbp presentDrawable:drawable];
        [cbp commit];
        return;
    }
    ImGuiIO& io = ImGui::GetIO();
    const float realW = static_cast<float>(bounds.width), realH = static_cast<float>(bounds.height);
    const float us = licclient::Unlocked() ? ui::MenuScale(g_set) : 1.0f;   // menu size 1..5; the key screen is always 1.0 (layout in a virtual view of screen / us, then scaled)
    g_uiScale = us;
    // ImGui clips every window to its display rectangle. For a menu smaller than 1.0 the virtual view is LARGER than the screen, so the display
    // rectangle must cover it (otherwise the right/bottom part of the menu, including the close button, is cut away). It is set back to the real
    // size on the draw data after Render(), which is what the Metal backend projects with.
    io.DisplaySize = ImVec2(std::max(realW, realW / us), std::max(realH, realH / us));
    const CGFloat scale = view.window.screen.scale > 0 ? view.window.screen.scale : UIScreen.mainScreen.scale;
    io.DisplayFramebufferScale = ImVec2(static_cast<float>(scale), static_cast<float>(scale));
    const CFTimeInterval now = CACurrentMediaTime();
    io.DeltaTime = g_lastTime > 0 ? static_cast<float>(now - g_lastTime) : 1.0f / 60.0f;
    if (io.DeltaTime <= 0) io.DeltaTime = 1.0f / 60.0f;
    g_lastTime = now;

    game::Frame frame;
    game::PollOptions opt;
    opt.cooldowns = (g_set.enabled && g_set.cooldowns) || g_set.enemyPanel || g_set.autoRetri || g_set.ultAlert;
    opt.draft = ui::WantsDraft(g_ui);
    opt.names = g_set.showNames || g_set.autoRetri;
    opt.retribution = g_set.autoRetri;
    opt.retriButton = g_set.autoRetri && (g_set.retri.source == retri::kSourceButton || (g_ui.open && g_ui.page == ui::Page::Auto));
    opt.diagnostics = g_ui.open && g_ui.showDiag;
    opt.monsters = g_set.creeps || g_set.bosses || g_set.autoRetri;
    opt.mapCenter = g_set.radar;
    opt.ultAlert = g_set.ultAlert;
    const NSInteger wantFps = g_set.lowOverlayFps ? 30 : 60;
    if (self.preferredFramesPerSecond != wantFps) self.preferredFramesPerSecond = wantFps;
    const CFTimeInterval pollStart = CACurrentMediaTime();
    licclient::Tick();
    // Instrumentation suspicion silently withholds the unlock instead of crashing: a crash is a clean
    // breakpoint/exception signature to pattern-match and patch around, a locked key screen is not.
    // The TEST build is exempt: it is your own local debug tool, where attaching Frida/lldb is a normal thing to do.
#ifdef REZ_TEST_NO_LICENSE
    const bool licensed = licclient::Unlocked();
#else
    const bool licensed = licclient::Unlocked() && !AcInstrumentationSuspected();
#endif
    static bool gameStarted = false;
    if (!gameStarted && licensed && cfg::Loaded()) {
        gameStarted = true;
        g_game.Init(g_bundleVersion);
        Breadcrumb("5 game data received, game init done (bundle '%s')", g_bundleVersion.c_str());
    }
    g_ui.licensed = licensed;
    g_ui.licenseBusy = licclient::Busy();
    g_ui.licenseStatus = licclient::StatusText();
    g_ui.licenseTimeLeft = licclient::TimeLeftText();
    g_ui.deviceId = licclient::DeviceId();
    if (!licensed) opt = game::PollOptions{};
    if (licensed || g_drone.Active())
        g_game.Poll(g_set.posSource == 0 ? esp::PosSource::Unity : esp::PosSource::Logic, opt, frame);
    const CFTimeInterval pollEnd = CACurrentMediaTime();
    if (licensed) StepRetribution(frame, g_ui.open);
    if (!frame.creepReport.empty()) WriteText(DocumentsFile("rez_creep_report.txt"), frame.creepReport);
    if (licensed && g_set.ultAlert && g_set.ultAlertSound) {
        bool buzz = false;
        for (const auto& a : frame.ultAlertsNew) if (!g_set.ultAlertEnemiesOnly || a.enemy) { buzz = true; break; }
        if (buzz) AudioServicesPlaySystemSound(kSystemSoundID_Vibrate);
    }

    {
        const bool ready = frame.status == game::Status::Ready && frame.haveCamera;
        float cur = 0;
        const bool haveFov = ready && g_game.GetCameraFov(cur);
        g_diag.cameraFov = haveFov ? cur : 0.0f;
        const esp::FovAction act = g_drone.Step(licensed && g_set.droneView, haveFov, cur, g_set.droneFov);
        if (act.set) g_game.SetCameraFov(act.fov);
        g_diag.droneActive = g_drone.Active();
    }
    UpdateStreamproof(self, g_set.streamproof);
    g_diag.streamStatus = g_streamStatus;
    {
        static CFTimeInterval lastStealth = 0;   // rebuilding the line allocates: once per second is enough
        if (now - lastStealth >= 1.0) { lastStealth = now; g_diag.hideStatus = AcStatus(); }
    }

    UpdateBlur(self.window, !licensed && g_ui.open);
    ImGui_ImplMetal_NewFrame(rpd);
    ImGui::NewFrame();
    if (licensed) {
        DrawEsp(frame, realW, realH);
        DrawEnemyArrows(frame, realW, realH);
        DrawMyFakeName(frame, realW, realH);
        const hud::Basis radarBasis = RadarBasis(frame, realW, realH);
        ui::DrawRadar(ImGui::GetBackgroundDrawList(), g_set, frame, radarBasis, realW, realH);
        g_diag.radarState = !frame.haveMapCenter ? "no map centre (fountains not read)" : !radarBasis.fromCamera ? "no camera angle" : "ok";
        if (g_set.ultAlert) ui::DrawUltAlerts(ImGui::GetBackgroundDrawList(), g_set, frame.ultAlerts, realW, static_cast<float>(ultalert::kDefaultTtlMs));
    }
    std::vector<ui::Rect> rects;
    ui::Draw(g_set, g_ui, frame, g_diag, realW / us, realH / us, rects);
    ui::ScaleMenu(us);
    if (g_ui.askLicenseKey) {
        g_ui.askLicenseKey = false;
        dispatch_async(dispatch_get_main_queue(), ^{ AskLicenseKey(); });
    }
    if (g_ui.openTelegram) {
        g_ui.openTelegram = false;
        NSURL* tg = [NSURL URLWithString:@"https://t.me/rez_exploit"];   // opens the Telegram app when installed, otherwise the web page
        if (tg) [UIApplication.sharedApplication openURL:tg options:@{} completionHandler:nil];
    }
    if (g_ui.logout) {
        g_ui.logout = false;
        licclient::Logout();
    }
    if (g_ui.askFakeName) {
        g_ui.askFakeName = false;
        dispatch_async(dispatch_get_main_queue(), ^{ AskFakeName(); });
    }
    g_hitRects.clear();
    for (const ui::Rect& r : rects) g_hitRects.push_back(CGRectMake(r.x * us, r.y * us, r.w * us, r.h * us));
    ImGui::Render();
    if (ImDrawData* dd = ImGui::GetDrawData()) { dd->DisplayPos = ImVec2(0, 0); dd->DisplaySize = ImVec2(realW, realH); }

    id<MTLCommandBuffer> cb = [self.queue commandBuffer];
    id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rpd];
    ImGui_ImplMetal_RenderDrawData(ImGui::GetDrawData(), cb, enc);
    [enc endEncoding];
    [cb presentDrawable:drawable];
    [cb commit];

    // Main-thread cost of this frame, only while the menu is closed (the menu itself would distort it). GPU time is not included.
    static hud::TimeMeter readMs, restMs;
    static bool wasOpen = false;
    if (!g_ui.open) {
        if (wasOpen) { readMs = hud::TimeMeter{}; restMs = hud::TimeMeter{}; }
        readMs.Add(static_cast<float>((pollEnd - pollStart) * 1000.0));
        restMs.Add(static_cast<float>((CACurrentMediaTime() - pollEnd) * 1000.0));
    } else if (!wasOpen && readMs.count) {
        char line[200];
        std::snprintf(line, sizeof line, "cost ms (menu closed, last %d frames): read avg %.2f worst %.2f | logic+draw avg %.2f worst %.2f", readMs.count,
                      readMs.Average(), readMs.Worst(), restMs.Average(), restMs.Worst());
        g_diag.perfLine = line;
    }
    wasOpen = g_ui.open;
}

- (void)relayTouch:(NSSet<UITouch*>*)touches down:(BOOL)down up:(BOOL)up {
    UITouch* t = touches.anyObject;
    if (!t) return;
    const CGPoint p = [t locationInView:self];
    ImGuiIO& io = ImGui::GetIO();
    // the menu is laid out in a virtual view (screen / g_uiScale), so touches are converted into it
    io.AddMousePosEvent(static_cast<float>(p.x) / g_uiScale, static_cast<float>(p.y) / g_uiScale);
    if (down) io.AddMouseButtonEvent(0, true);
    if (up) { io.AddMouseButtonEvent(0, false); io.AddMousePosEvent(-FLT_MAX, -FLT_MAX); }
}
- (void)touchesBegan:(NSSet<UITouch*>*)t withEvent:(UIEvent*)e { [self relayTouch:t down:YES up:NO]; }
- (void)touchesMoved:(NSSet<UITouch*>*)t withEvent:(UIEvent*)e { [self relayTouch:t down:NO up:NO]; }
- (void)touchesEnded:(NSSet<UITouch*>*)t withEvent:(UIEvent*)e { [self relayTouch:t down:NO up:YES]; }
- (void)touchesCancelled:(NSSet<UITouch*>*)t withEvent:(UIEvent*)e { [self relayTouch:t down:NO up:YES]; }

@end

@interface SceneWindow : UIWindow
@end

@implementation SceneWindow
// Only claim touches that land on an ImGui window; everything else goes to the game underneath.
- (UIView*)hitTest:(CGPoint)point withEvent:(UIEvent*)event {
    if (self.rootViewController.presentedViewController) return [super hitTest:point withEvent:event];   // our text prompt is up
    for (const CGRect& r : g_hitRects) {
        if (CGRectContainsPoint(r, point)) return self.rootViewController.view;
    }
    return nil;
}
@end

static SceneWindow* g_window = nil;

// System alert with a text field. The overlay window becomes key only while it is up (for the keyboard); the previous key window gets it back.
static void AskText(NSString* title, NSString* message, NSString* initial, void (^accept)(NSString*)) {
    UIViewController* vc = g_window.rootViewController;
    if (!vc || vc.presentedViewController) return;
    UIWindow* previous = nil;
    for (UIWindow* w in g_window.windowScene.windows) if (w.isKeyWindow && w != g_window) previous = w;
    UIAlertController* a = [UIAlertController alertControllerWithTitle:title message:message preferredStyle:UIAlertControllerStyleAlert];
    [a addTextFieldWithConfigurationHandler:^(UITextField* t) {
        t.text = initial;
        t.autocorrectionType = UITextAutocorrectionTypeNo;
        t.autocapitalizationType = UITextAutocapitalizationTypeNone;
        t.keyboardType = UIKeyboardTypeASCIICapable;
    }];
    __weak UIAlertController* weak = a;
    void (^done)(void) = ^{ [previous makeKeyWindow]; };
    [a addAction:[UIAlertAction actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:^(UIAlertAction*) { done(); }]];
    [a addAction:[UIAlertAction actionWithTitle:@"OK" style:UIAlertActionStyleDefault handler:^(UIAlertAction*) {
        accept(weak.textFields.firstObject.text ?: @"");
        done();
    }]];
    [g_window makeKeyWindow];
    [vc presentViewController:a animated:YES completion:nil];
}

static void AskFakeName() {
    AskText(@"Fake name", @"Letters, numbers and symbols (20 max)", [NSString stringWithUTF8String:g_set.fakeNameText.c_str()] ?: @"",
            ^(NSString* text) { g_set.fakeNameText = ui::CleanName(std::string(text.UTF8String ?: "")); });
}

static void AskLicenseKey() {
    AskText(@"License key", @"Type or paste your key", @"", ^(NSString* text) { licclient::Activate(std::string(text.UTF8String ?: "")); });
}

// The game's window scene: an active one first, otherwise one that already has a window (it is becoming active).
static UIWindowScene* FindWindowScene() {
    UIWindowScene* fallback = nil;
    for (UIScene* sc in UIApplication.sharedApplication.connectedScenes) {
        if (![sc isKindOfClass:UIWindowScene.class]) continue;
        UIWindowScene* ws = (UIWindowScene*)sc;
        if (ws.activationState == UISceneActivationStateForegroundActive) return ws;
        if (ws.activationState == UISceneActivationStateForegroundInactive && ws.windows.count > 0) fallback = ws;
    }
    return fallback;
}

void OverlayStart(const std::string& bundleVersion) {
    if (g_window) return;
    // iOS 13+ apps (and every app on iOS 16-18) show a window only inside a window scene. If the game's scene is not up yet, wait for it instead of
    // creating a scene-less window that would never become visible. After kSceneTries the old frame-based window is the last resort.
    constexpr int kSceneTries = 60;
    static int sceneTries = 0;
    UIWindowScene* scene = FindWindowScene();
    if (!scene && sceneTries < kSceneTries) {
        if (sceneTries++ == 0) Breadcrumb("3a no active window scene yet, retrying every second");
        const std::string ver = bundleVersion;
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(1 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{ OverlayStart(ver); });
        return;
    }
    Breadcrumb("3 OverlayStart entered, iOS %s, scene %s", UIDevice.currentDevice.systemVersion.UTF8String, scene ? "yes" : "NO");
    id<MTLDevice> device = MTLCreateSystemDefaultDevice();
    if (!device) return;
    hero_icons::LoadAll((__bridge void*)device);

    SceneWindow* w = scene ? [[SceneWindow alloc] initWithWindowScene:scene] : [[SceneWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
    w.windowLevel = UIWindowLevelAlert + 100;
    w.backgroundColor = UIColor.clearColor;
    w.opaque = NO;

    UIViewController* vc = [SceneController new];
    SceneView* view = [[SceneView alloc] initWithFrame:w.bounds device:device];
    vc.view = view;
    w.rootViewController = vc;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    ui::Init(static_cast<float>(UIScreen.mainScreen.scale));  // fonts + style
    ImGui_ImplMetal_Init(device);
    g_ui.presetPath = PresetPath();
    for (int i = 0; i < 3; ++i) g_ui.profilePaths[i] = ProfilePath(i);
    g_ui.profileExists = ProfileExistsMask();
    if (!ui::LoadFile(g_set, g_ui.presetPath)) {
        // settings saved by the previous name of the menu
        NSArray<NSString*>* dirs = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES);
        if (dirs.count > 0) ui::LoadFile(g_set, std::string([[dirs.firstObject stringByAppendingPathComponent:@"vanta_esp.cfg"] UTF8String]));
    }

    g_bundleVersion = bundleVersion;           // the game is only inspected after the server has sent the offsets
    licclient::Start();
    Breadcrumb("4 license started");
    w.hidden = NO;
    g_window = w;
}
