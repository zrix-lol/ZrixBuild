#include "ui.h"
#include "imgui_internal.h"
#include "heroes.h"
#include "hero_roles.h"
#include "hero_icons.h"
#include "items.h"
#include "item_counters.h"
#include "spells.h"

#include <utility>
#include <memory>
#include <functional>
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>

extern const unsigned int font_roboto_compressed_size;
extern const unsigned char font_roboto_compressed_data[];
extern const unsigned int font_mono_compressed_size;
extern const unsigned char font_mono_compressed_data[];

namespace ui {
namespace {

// ------------------------------------------------------------------------------------------------
// Globals of the current frame (the menu is drawn from one thread, one context)
// ------------------------------------------------------------------------------------------------
struct Fonts { ImFont *body = nullptr, *small = nullptr, *title = nullptr, *logo = nullptr, *mono = nullptr, *esp = nullptr, *hero = nullptr; } g_f;
float  g_alpha = 1.0f;     // fade of everything the menu draws (open/close and page transitions)
float  g_bg = 1.0f;        // panel background opacity setting
ImVec4 g_accent(0.607f, 0.549f, 1.0f, 1.0f);
double g_now = 0;
float  g_dt = 1.0f / 60.0f;

constexpr float kPi = 3.14159265358979f;

// ------------------------------------------------------------------------------------------------
// Colour / math helpers
// ------------------------------------------------------------------------------------------------
ImVec4 H(uint32_t rgb, float a = 1.0f) { return ImVec4(((rgb >> 16) & 255) / 255.0f, ((rgb >> 8) & 255) / 255.0f, (rgb & 255) / 255.0f, a); }
ImVec4 Mix(const ImVec4& a, const ImVec4& b, float t) {
    t = Clamp(t, 0.0f, 1.0f);
    return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t);
}
ImVec4 White() { return ImVec4(1, 1, 1, 1); }
// color-mix(in srgb, <accent> p, base)
ImVec4 AMix(float p, const ImVec4& base) { return Mix(base, g_accent, p); }
// Text/foreground colour: follows the GUI fade only.
ImU32 U(ImVec4 c, float a = 1.0f) { c.w *= a * g_alpha; return ImGui::ColorConvertFloat4ToU32(c); }
// Panel fill colour: also follows the "GUI opacity" setting.
ImU32 UB(ImVec4 c, float a = 1.0f) { c.w *= a * g_alpha * g_bg; return ImGui::ColorConvertFloat4ToU32(c); }
ImVec4 Hsv(float h, float s, float v) { const Rgb c = HsvToRgb(h, s, v); return ImVec4(c.r, c.g, c.b, 1.0f); }
ImVec4 FromRgb(const float c[3]) { return ImVec4(c[0], c[1], c[2], 1.0f); }
ImVec2 Add(ImVec2 a, ImVec2 b) { return ImVec2(a.x + b.x, a.y + b.y); }
float EaseOut(float t) { t = Clamp(t, 0.0f, 1.0f); const float u = 1.0f - t; return 1.0f - u * u * u; }

// Layered soft shadow / glow for iOS 27 Liquid Glass surfaces.
void DrawSoftGlow(ImDrawList* dl, ImVec2 minP, ImVec2 maxP, float rounding, const ImVec4& color, float spread, int layers = 4) {
    if (spread <= 0.0f || g_alpha <= 0.005f) return;
    for (int i = layers; i >= 1; --i) {
        const float frac = static_cast<float>(i) / static_cast<float>(layers);
        const float pad = spread * frac;
        const float a = (1.0f - frac * 0.78f) * 0.32f;
        dl->AddRectFilled(ImVec2(minP.x - pad, minP.y - pad), ImVec2(maxP.x + pad, maxP.y + pad),
                          U(color, a), rounding + pad * 0.65f, ImDrawFlags_RoundCornersAll);
    }
}

// Exponential smoothing keyed by id in the current window's storage. First use snaps to the target.
float Smooth(ImGuiID id, float target, float speed = 14.0f) {
    ImGuiStorage* s = ImGui::GetStateStorage();
    float v = s->GetFloat(id, target);
    v += (target - v) * (1.0f - std::exp(-speed * g_dt));
    if (std::fabs(target - v) < 0.0015f) v = target;
    s->SetFloat(id, v);
    return v;
}

// Damped spring (slight overshoot) for switch knobs.
float Spring(ImGuiID id, float target, float k = 520.0f, float c = 30.0f) {
    ImGuiStorage* s = ImGui::GetStateStorage();
    const ImGuiID vid = id ^ 0x9E3779B9u;
    float x = s->GetFloat(id, target), v = s->GetFloat(vid, 0.0f);
    float left = std::min(g_dt, 1.0f / 20.0f);
    while (left > 0) {
        const float h = std::min(left, 1.0f / 240.0f);
        v += (k * (target - x) - c * v) * h;
        x += v * h;
        left -= h;
    }
    if (std::fabs(target - x) < 0.0008f && std::fabs(v) < 0.01f) { x = target; v = 0; }
    s->SetFloat(id, x);
    s->SetFloat(vid, v);
    return x;
}

// A tap, not the end of a drag (so touch-scrolling that starts on a control does not trigger it).
bool Tapped(bool clicked) { return clicked && ImGui::GetIO().MouseDragMaxDistanceSqr[0] < 64.0f; }

// True when one of our own controls is held this frame. ImGui::IsAnyItemActive() is not usable for this: pressing on empty
// window space makes ImGui activate the window's move id, which would always cancel touch scrolling.
bool g_itemActive = false;
bool Btn(const char* id, ImVec2 size) {
    const bool clicked = ImGui::InvisibleButton(id, size);
    if (ImGui::IsItemActive()) g_itemActive = true;
    return clicked;
}

// ------------------------------------------------------------------------------------------------
// Text
// ------------------------------------------------------------------------------------------------
float FS(const ImFont* f) { return f->FontSize * ImGui::GetIO().FontGlobalScale; }
ImVec2 TextSize(ImFont* f, const char* t) { return f->CalcTextSizeA(FS(f), FLT_MAX, 0.0f, t); }
void Text(ImDrawList* dl, ImFont* f, ImVec2 p, ImU32 col, const char* t) { dl->AddText(f, FS(f), p, col, t); }
void TextRight(ImDrawList* dl, ImFont* f, float xRight, float y, ImU32 col, const char* t) { Text(dl, f, ImVec2(xRight - TextSize(f, t).x, y), col, t); }
void TextCenter(ImDrawList* dl, ImFont* f, ImVec2 c, ImU32 col, const char* t) {
    const ImVec2 s = TextSize(f, t);
    Text(dl, f, ImVec2(c.x - s.x * 0.5f, c.y - s.y * 0.5f), col, t);
}
// Truncates t to fit maxW, appending "..." if it had to cut. Scratch buffer owned by the caller (out,
// outCap) since the result is only needed for one immediate AddText call.
void Ellipsize(ImFont* f, const char* t, float maxW, char* out, size_t outCap) {
    if (TextSize(f, t).x <= maxW || outCap < 5) { std::snprintf(out, outCap, "%s", t); return; }
    size_t n = std::strlen(t);
    while (n > 0) {
        std::snprintf(out, outCap, "%.*s...", static_cast<int>(std::min(n, outCap - 4)), t);
        if (TextSize(f, out).x <= maxW) return;
        --n;
    }
    std::snprintf(out, outCap, "...");
}
void TextTracked(ImDrawList* dl, ImFont* f, ImVec2 p, ImU32 col, const char* t, float spacing) {
    char one[2] = {0, 0};
    for (const char* c = t; *c; ++c) {
        one[0] = *c;
        dl->AddText(f, FS(f), p, col, one);
        p.x += f->GetCharAdvance(static_cast<ImWchar>(static_cast<unsigned char>(*c))) * ImGui::GetIO().FontGlobalScale + spacing;
    }
}

// ------------------------------------------------------------------------------------------------
// Icons (drawn with strokes on a 24x24 grid, like the SVGs of the design)
// ------------------------------------------------------------------------------------------------
enum class Icon { Visuals, Colors, Scout, Interface, Eye, Sliders, Shield };

void DrawIcon(ImDrawList* dl, Icon ic, ImVec2 c, float size, ImU32 col) {
    const float k = size / 24.0f, th = std::max(1.3f, 1.7f * k);
    auto P = [&](float x, float y) { return ImVec2(c.x + (x - 12) * k, c.y + (y - 12) * k); };
    auto Line = [&](float x0, float y0, float x1, float y1) { dl->AddLine(P(x0, y0), P(x1, y1), col, th); };
    auto Poly = [&](std::initializer_list<ImVec2> pts, bool closed) {
        ImVec2 v[16];
        int n = 0;
        for (const ImVec2& p : pts) if (n < 16) v[n++] = P(p.x, p.y);
        dl->AddPolyline(v, n, col, closed ? ImDrawFlags_Closed : ImDrawFlags_None, th);
    };
    switch (ic) {
        case Icon::Visuals:
            Poly({{4, 8}, {4, 4}, {8, 4}}, false); Poly({{16, 4}, {20, 4}, {20, 8}}, false);
            Poly({{20, 16}, {20, 20}, {16, 20}}, false); Poly({{8, 20}, {4, 20}, {4, 16}}, false);
            dl->AddCircle(P(12, 12), 3 * k, col, 0, th);
            break;
        case Icon::Colors:
            dl->AddCircle(c, 9 * k, col, 0, th);
            dl->AddCircleFilled(P(7.5f, 11), 1.1f * k, col); dl->AddCircleFilled(P(10, 7), 1.1f * k, col); dl->AddCircleFilled(P(15, 7.5f), 1.1f * k, col);
            break;
        case Icon::Scout:
            dl->AddCircle(P(10.5f, 10.5f), 6 * k, col, 0, th);
            Line(15, 15, 20, 20);
            Line(8, 10.5f, 13, 10.5f); Line(10.5f, 8, 10.5f, 13);
            break;
        case Icon::Interface:
            dl->AddRect(P(4, 5), P(20, 19), col, 2 * k, 0, th);
            Line(4, 9, 20, 9); Line(9, 9, 9, 19);
            break;
        case Icon::Eye:
            dl->AddBezierCubic(P(2.5f, 12), P(6, 5), P(18, 5), P(21.5f, 12), col, th);
            dl->AddBezierCubic(P(2.5f, 12), P(6, 19), P(18, 19), P(21.5f, 12), col, th);
            dl->AddCircle(P(12, 12), 2.6f * k, col, 0, th);
            break;
        case Icon::Sliders:
            Line(4, 7, 14, 7); Line(18, 7, 20, 7); Line(4, 17, 6, 17); Line(10, 17, 20, 17);
            dl->AddCircle(P(16, 7), 2 * k, col, 0, th); dl->AddCircle(P(8, 17), 2 * k, col, 0, th);
            break;
        case Icon::Shield:
            Poly({{12, 3}, {19, 6}, {19, 11}, {17.5f, 15.5f}, {12, 20.5f}, {6.5f, 15.5f}, {5, 11}, {5, 6}}, true);
            break;
    }
}

// Geometric R-shield brand emblem (header, launcher, login screen).
void DrawBrandLogo(ImDrawList* dl, ImVec2 c, float r, ImFont* font, const char* letter = "R") {
    const ImVec2 pts[6] = {
        ImVec2(c.x, c.y - r),
        ImVec2(c.x + r * 0.88f, c.y - r * 0.56f),
        ImVec2(c.x + r * 0.80f, c.y + r * 0.34f),
        ImVec2(c.x, c.y + r * 1.04f),
        ImVec2(c.x - r * 0.80f, c.y + r * 0.34f),
        ImVec2(c.x - r * 0.88f, c.y - r * 0.56f),
    };
    dl->AddConvexPolyFilled(pts, 6, U(AMix(0.16f, H(0x0B101D))));
    // Subtle upper-half obsidian/accent sheen
    const ImVec2 topPts[4] = {pts[0], pts[1], ImVec2(c.x + r * 0.84f, c.y - r * 0.04f), ImVec2(c.x - r * 0.84f, c.y - r * 0.04f)};
    dl->AddConvexPolyFilled(topPts, 4, U(g_accent, 0.13f));
    dl->AddPolyline(pts, 6, U(AMix(0.75f, H(0x38E8FF))), ImDrawFlags_Closed, std::max(1.3f, r * 0.11f));
    TextCenter(dl, font, ImVec2(c.x, c.y - r * 0.03f), U(H(0xF2F8FF)), letter);
}

// ------------------------------------------------------------------------------------------------
// Theme palette (Modern Obsidian + Electric Cyan; accent still obeys s.guiColor / rainbowGui)
// ------------------------------------------------------------------------------------------------
constexpr uint32_t kWinBg     = 0x07090F;
constexpr uint32_t kChromeBg  = 0x0B0E17;
constexpr uint32_t kCardBg    = 0x0F1320;
constexpr uint32_t kSubBg     = 0x090C14;
constexpr uint32_t kInsetBg   = 0x0A0D16;
constexpr uint32_t kBorder    = 0x222B3F;
constexpr uint32_t kDivider   = 0x1A2233;
constexpr uint32_t kTextHi    = 0xEEF4FF;
constexpr uint32_t kTextMid   = 0xA8B7CE;
constexpr uint32_t kTextDim   = 0x677792;

// ------------------------------------------------------------------------------------------------
// Compact widgets. Every widget is custom drawn; invisible buttons handle hit testing.
// ------------------------------------------------------------------------------------------------
constexpr float kRowH    = 42.0f;
constexpr float kSliderH = 50.0f;
constexpr float kSegRowH = 48.0f;
float g_subW = 0.0f;   // width of the open sub-settings block being drawn, 0 = none

bool Switch(const char* id, bool& v, float trackRight, float cy) {
    constexpr float W = 44.0f, Ht = 24.0f;
    ImGui::SetCursorScreenPos(ImVec2(trackRight - 56.0f, cy - 19.0f));
    const bool clicked = Tapped(Btn(id, ImVec2(56.0f, 38.0f)));
    const bool active = ImGui::IsItemActive();
    if (clicked) v = !v;
    const ImGuiID aid = ImGui::GetItemID();
    const float t = Spring(aid, v ? 1.0f : 0.0f);
    const float tc = Clamp(t, 0.0f, 1.0f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 a(trackRight - W, cy - Ht * 0.5f), b(trackRight, cy + Ht * 0.5f);
    const float rad = Ht * 0.5f;
    if (tc > 0.05f) DrawSoftGlow(dl, a, b, rad, g_accent, 5.0f * tc, 3);
    // Recessed dark glass track
    dl->AddRectFilled(a, b, U(H(0x0A0F1C), 0.72f), rad);
    // Flowing liquid accent fill + top specular highlight
    if (tc > 0.01f) {
        dl->PushClipRect(a, b, true);
        const float fillR = a.x + Ht * 0.6f + (W - Ht * 0.6f) * tc;
        dl->AddRectFilled(a, ImVec2(fillR, b.y), U(g_accent, Clamp(tc * 1.2f, 0.0f, 1.0f)), rad);
        dl->AddRectFilled(ImVec2(a.x + 3.0f, a.y + 1.5f), ImVec2(fillR - 3.0f, a.y + Ht * 0.44f), U(White(), 0.28f * tc), rad);
        dl->PopClipRect();
    }
    // iOS 27 status glyphs: "|" on left when ON, "o" on right when OFF
    if (tc > 0.25f) dl->AddLine(ImVec2(a.x + 9.0f, cy - 3.6f), ImVec2(a.x + 9.0f, cy + 3.6f), U(H(0x050A17), 0.65f * tc), 1.6f);
    if (tc < 0.75f) dl->AddCircle(ImVec2(b.x - 9.5f, cy), 3.0f, U(White(), 0.35f * (1.0f - tc)), 12, 1.3f);
    dl->AddRect(a, b, U(White(), 0.18f + 0.24f * tc), rad, ImDrawFlags_RoundCornersAll, 1.0f);
    // Pearl droplet knob with drop shadow + top highlight
    const float stretch = std::fabs(t - tc) * 14.0f + (active ? 2.5f : 0.0f);
    const float kw = (Ht - 5.0f) + stretch;
    const float kh = (Ht - 5.0f) - stretch * 0.18f;
    const float kx = a.x + rad + (W - Ht) * tc;
    const ImVec2 kMin(kx - kw * 0.5f, cy - kh * 0.5f), kMax(kx + kw * 0.5f, cy + kh * 0.5f);
    dl->AddRectFilled(ImVec2(kMin.x, kMin.y + 1.4f), ImVec2(kMax.x, kMax.y + 1.4f), U(H(0x000000), 0.34f), kh * 0.5f);
    dl->AddRectFilled(kMin, kMax, U(H(0xFAFCFF)), kh * 0.5f);
    dl->AddRectFilled(ImVec2(kMin.x + 3.0f, kMin.y + 1.8f), ImVec2(kMax.x - 3.0f, kMin.y + 5.8f), U(White(), 0.80f), 2.5f);
    return clicked;
}

// Title + description + switch. The row is `kRowH` high and as wide as the available region.
void ToggleRow(const char* id, const char* title, const char* desc, bool& v, bool last, const char* badge = nullptr) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = g_subW > 0.0f ? g_subW : ImGui::GetContentRegionAvail().x;
    const float cy = p.y + kRowH * 0.5f;
    const float on = Smooth(ImGui::GetID(id) ^ 0xA5A5A5A5u, v ? 1.0f : 0.0f, 12.0f);
    // left indicator bar
    const ImVec4 barCol = Mix(H(0x232D42), g_accent, on);
    if (on > 0.05f) dl->AddRectFilled(ImVec2(p.x + 6, cy - 10), ImVec2(p.x + 10, cy + 10), U(g_accent, 0.16f * on), 2.5f);
    dl->AddRectFilled(ImVec2(p.x + 7, cy - 8), ImVec2(p.x + 9.5f, cy + 8), U(barCol), 1.5f);
    // texts (bounded to stay clear of the switch track on the right)
    const float tx = p.x + 19.0f;
    const float textRight = p.x + w - 58.0f;
    const float maxTextW = std::max(40.0f, textRight - tx);
    const bool hasBadge = badge && *badge;
    const ImVec2 bs = hasBadge ? TextSize(g_f.mono, badge) : ImVec2(0, 0);
    const float badgeW = hasBadge ? bs.x + 10.0f : 0.0f;
    const float titleMaxW = hasBadge ? std::max(24.0f, maxTextW - badgeW - 6.0f) : maxTextW;
    char titleBuf[96], descBuf[160];
    Ellipsize(g_f.body, title, titleMaxW, titleBuf, sizeof titleBuf);
    Ellipsize(g_f.small, desc, maxTextW, descBuf, sizeof descBuf);
    const bool hasDesc = desc && *desc;
    const float titleY = hasDesc ? (cy - 14.0f) : (cy - TextSize(g_f.body, titleBuf).y * 0.5f);
    Text(dl, g_f.body, ImVec2(tx, titleY), U(Mix(H(kTextMid), H(kTextHi), on)), titleBuf);
    if (hasBadge) {
        const ImVec2 ts = TextSize(g_f.body, titleBuf);
        const float bx = std::min(tx + ts.x + 6.0f, textRight - badgeW);
        const ImVec2 bmin(bx, titleY + 1.0f), bmax(bx + badgeW, titleY + bs.y + 4.0f);
        dl->AddRectFilled(bmin, bmax, U(g_accent, 0.12f), 3.0f);
        dl->AddRect(bmin, bmax, U(g_accent, 0.36f), 3.0f);
        Text(dl, g_f.mono, ImVec2(bmin.x + 5.0f, bmin.y + 1.5f), U(AMix(0.85f, White())), badge);
    }
    if (hasDesc) Text(dl, g_f.small, ImVec2(tx, cy + 2.0f), U(H(kTextDim)), descBuf);
    if (!last) dl->AddLine(ImVec2(p.x + 10, p.y + kRowH - 0.5f), ImVec2(p.x + w - 10, p.y + kRowH - 0.5f), UB(H(kDivider)));
    Switch(id, v, p.x + w - 12.0f, cy);
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, kRowH));
}


// subH / drawSub: optional settings of this feature, opened under its row while the switch is on. drawSub must draw exactly subH points.
struct ToggleDef { const char* id; const char* title; const char* desc; bool* v; const char* badge; float subH = 0.0f; std::function<void()> drawSub = {}; };

// Opens (animated) a block of `h` points below the current cursor. Touches only reach it once it is nearly open.
template <class Fn>
void SubOptions(const char* key, bool open, float h, float x, float w, Fn&& draw) {
    const float ex = Smooth(ImGui::GetID(key) ^ 0x7B1D4A29u, open ? 1.0f : 0.0f, 13.0f);
    if (ex <= 0.02f) return;
    const ImVec2 p(x, ImGui::GetCursorScreenPos().y);
    const float shown = h * ex;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGui::PushClipRect(p, ImVec2(p.x + w, p.y + shown), true);
    const float saveA = g_alpha;
    g_alpha *= ex;
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), UB(H(kSubBg)));
    dl->AddRectFilled(ImVec2(p.x + 8, p.y + 6), ImVec2(p.x + 10, p.y + h - 6), U(g_accent, 0.55f), 1.0f);
    ImGui::BeginDisabled(ex < 0.9f);
    ImGui::SetCursorScreenPos(ImVec2(p.x + 12, p.y));
    ImGui::BeginGroup();
    ImGui::PushItemWidth(w - 12);
    g_subW = w - 12;
    draw(ImVec2(p.x + 12, p.y), w - 12);
    g_subW = 0.0f;
    ImGui::PopItemWidth();
    ImGui::EndGroup();
    ImGui::EndDisabled();
    dl->AddLine(ImVec2(p.x + 10, p.y + h - 0.5f), ImVec2(p.x + w - 10, p.y + h - 0.5f), UB(H(kDivider)));
    g_alpha = saveA;
    ImGui::PopClipRect();
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, shown));
}

void ToggleCard(const ToggleDef* defs, int n) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    ImDrawListSplitter split;
    split.Split(dl, 2);
    split.SetCurrentChannel(dl, 1);
    for (int i = 0; i < n; ++i) {
        const ToggleDef& d = defs[i];
        ToggleRow(d.id, d.title, d.desc, *d.v, i == n - 1 && !(d.drawSub && *d.v), d.badge);
        if (d.drawSub)
            SubOptions(d.id, *d.v, d.subH, p.x, w, [&](ImVec2, float) { d.drawSub(); });
    }
    const float endY = ImGui::GetCursorScreenPos().y;
    split.SetCurrentChannel(dl, 0);
    dl->AddRectFilled(p, ImVec2(p.x + w, endY), UB(White(), 0.065f), 16.0f);
    split.Merge(dl);
    dl->AddRect(p, ImVec2(p.x + w, endY), U(White(), 0.14f), 16.0f, ImDrawFlags_RoundCornersAll, 1.0f);
    ImGui::Dummy(ImVec2(0, 10));
}

void GroupTitle(Icon ic, const char* title, const char* sub, float topGap = 0) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (topGap > 0) ImGui::Dummy(ImVec2(0, topGap));
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const ImVec2 ba(p.x, p.y + 2), bb(p.x + 22, p.y + 24);
    dl->AddRectFilled(ba, bb, UB(AMix(0.14f, H(0x111726))), 5.0f);
    dl->AddRect(ba, bb, U(AMix(0.38f, H(kBorder))), 5.0f);
    DrawIcon(dl, ic, ImVec2((ba.x + bb.x) * 0.5f, (ba.y + bb.y) * 0.5f), 13, U(AMix(0.80f, White())));
    Text(dl, g_f.body, ImVec2(p.x + 28, p.y), U(H(kTextHi)), title);
    Text(dl, g_f.small, ImVec2(p.x + 28, p.y + 14), U(H(kTextDim)), sub);
    ImGui::Dummy(ImVec2(ImGui::GetContentRegionAvail().x, 30));
}

// Label + value pill + track. Returns true while the value changes. `step` rounds the value (0 = continuous).
bool g_sliderHeld = false;   // whether the slider drawn last is being held

bool SliderRow(const char* id, const char* label, float& v, float lo, float hi, float step, const char* fmt, bool bordered) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = g_subW > 0.0f ? g_subW : ImGui::GetContentRegionAvail().x;
    const float x0 = p.x + 14, x1 = p.x + w - 14, ty = p.y + 36;
    ImGui::SetCursorScreenPos(ImVec2(p.x + 4, ty - 14));
    Btn(id, ImVec2(w - 8, 28));
    const bool active = ImGui::IsItemActive();
    g_sliderHeld = active;
    bool changed = false;
    if (active) {
        float nv = lo + Clamp((ImGui::GetIO().MousePos.x - x0) / (x1 - x0), 0.0f, 1.0f) * (hi - lo);
        if (step > 0) nv = std::round(nv / step) * step;
        nv = Clamp(nv, lo, hi);
        if (nv != v) { v = nv; changed = true; }
    }
    const ImGuiID aid = ImGui::GetItemID();
    const float act = Smooth(aid, active ? 1.0f : 0.0f, 18.0f);
    const float frac = Clamp((v - lo) / (hi - lo), 0.0f, 1.0f);
    const float tx = x0 + (x1 - x0) * frac;
    char val[32];
    std::snprintf(val, sizeof val, fmt, v);
    const ImVec2 vs = TextSize(g_f.mono, val);
    const ImVec2 pmin(p.x + w - 14 - vs.x - 12, p.y + 6), pmax(p.x + w - 14, p.y + 6 + vs.y + 6);
    char lblBuf[96];
    Ellipsize(g_f.body, label, std::max(40.0f, pmin.x - (p.x + 14) - 8.0f), lblBuf, sizeof lblBuf);
    Text(dl, g_f.body, ImVec2(p.x + 14, p.y + 7), U(H(kTextMid)), lblBuf);
    const float pillRad = (pmax.y - pmin.y) * 0.5f;
    dl->AddRectFilled(pmin, pmax, U(White(), 0.11f), pillRad);
    dl->AddRect(pmin, pmax, U(Mix(ImVec4(1, 1, 1, 0.18f), g_accent, 0.70f * act)), pillRad);
    Text(dl, g_f.mono, ImVec2(pmin.x + 6, pmin.y + 3), U(White(), 0.95f), val);
    // Recessed glass track + glowing liquid fill
    const ImVec2 trMin(x0, ty - 3.5f), trMax(x1, ty + 3.5f);
    dl->AddRectFilled(trMin, trMax, U(White(), 0.14f), 3.5f);
    dl->AddRect(trMin, trMax, U(White(), 0.12f), 3.5f);
    if (tx > x0 + 2.0f) {
        const ImVec2 fillMax(std::max(x0 + 7.0f, tx), ty + 3.5f);
        DrawSoftGlow(dl, trMin, fillMax, 3.5f, g_accent, 3.5f, 2);
        dl->AddRectFilled(trMin, fillMax, U(g_accent), 3.5f);
        dl->AddRectFilled(ImVec2(x0 + 2.0f, ty - 2.5f), ImVec2(fillMax.x - 2.0f, ty - 0.5f), U(White(), 0.40f), 2.0f);
    }
    const float tr = 7.4f + 1.6f * act;
    if (act > 0.04f) dl->AddCircleFilled(ImVec2(tx, ty), tr + 5.5f, U(g_accent, 0.28f * act), 20);
    dl->AddCircleFilled(ImVec2(tx, ty), tr, U(H(0xFAFCFF)), 20);
    dl->AddCircle(ImVec2(tx, ty), tr, U(g_accent, 0.96f), 20, 1.8f);
    if (bordered) dl->AddLine(ImVec2(p.x + 10, p.y + kSliderH - 0.5f), ImVec2(p.x + w - 10, p.y + kSliderH - 0.5f), UB(H(kDivider)));
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, kSliderH));
    return changed;
}

// Pill-shaped selector with a highlight that glides between options.
bool Segmented(const char* id, int& sel, const char* const* labels, int n, ImVec2 pos, float w) {
    const float h = 28.0f, pad = 2.5f, segW = (w - pad * 2.0f) / n;
    const float rad = h * 0.5f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), U(H(0x000000), 0.38f), rad);
    dl->AddRect(pos, ImVec2(pos.x + w, pos.y + h), U(White(), 0.13f), rad);
    const float gl = Smooth(ImGui::GetID(id), static_cast<float>(sel), 17.0f);
    const ImVec2 hmin(pos.x + pad + gl * segW, pos.y + pad), hmax(pos.x + pad + (gl + 1) * segW, pos.y + h - pad);
    const float pRad = (h - pad * 2.0f) * 0.5f;
    DrawSoftGlow(dl, hmin, hmax, pRad, g_accent, 4.5f, 3);
    dl->AddRectFilled(hmin, hmax, U(g_accent), pRad);
    dl->AddRect(hmin, hmax, U(White(), 0.42f), pRad);
    bool changed = false;
    for (int i = 0; i < n; ++i) {
        ImGui::SetCursorScreenPos(ImVec2(pos.x + pad + i * segW, pos.y));
        char bid[48];
        std::snprintf(bid, sizeof bid, "%s_%d", id, i);
        if (Tapped(Btn(bid, ImVec2(segW, h))) && sel != i) { sel = i; changed = true; }
        const float prox = 1.0f - Clamp(std::fabs(gl - i), 0.0f, 1.0f);
        TextCenter(dl, g_f.small, ImVec2(pos.x + pad + (i + 0.5f) * segW, pos.y + h * 0.5f),
                   U(Mix(ImVec4(1, 1, 1, 0.72f), H(0x030712), prox)), labels[i]);
    }
    return changed;
}

void DrawRainbowChip(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, float alphaMul) {
    // 6 horizontal slices of the hue wheel, shifting over time
    const int N = 6;
    const float wdt = (b.x - a.x) / N;
    for (int i = 0; i < N; ++i) {
        const float h0 = static_cast<float>(g_now / 2.8) + i / static_cast<float>(N), h1 = h0 + 1.0f / N;
        const ImU32 c0 = U(Hsv(h0, 0.62f, 1.0f), alphaMul), c1 = U(Hsv(h1, 0.62f, 1.0f), alphaMul);
        const ImVec2 sa(a.x + i * wdt, a.y), sb(a.x + (i + 1) * wdt, b.y);
        if (i == 0 || i == N - 1) {
            // rounded ends: draw the slice with rounding, then it is covered by the gradient part
            dl->AddRectFilled(sa, sb, c0, rounding, i == 0 ? (ImDrawFlags_RoundCornersLeft) : (ImDrawFlags_RoundCornersRight));
        } else {
            dl->AddRectFilledMultiColor(sa, sb, c0, c1, c1, c0);
        }
    }
}

const uint32_t kPresets[] = {0x38E8FF, 0x9B8CFF, 0xFF5D93, 0xFFD05E, 0x59E7A2, 0xFF8A4C, 0x4C8DFF, 0xB86BFF, 0xFF3B3B, 0xFFFFFF};

// Colour card: swatch (tap to expand a palette + hue bar) and an animated rainbow switch.
void ColorControl(State& st, int idx, const char* title, const char* desc, float col[3], bool& rainbow) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    char id[24];
    std::snprintf(id, sizeof id, "##cc%d", idx);
    const float ex = Smooth(ImGui::GetID(id), st.expandedColor == idx ? 1.0f : 0.0f, 13.0f);
    const float baseH = 82.0f, extraH = 74.0f, h = baseH + extraH * ex;
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), UB(H(kCardBg)), 8.0f);
    dl->AddRect(p, ImVec2(p.x + w, p.y + h), U(Mix(H(kBorder), g_accent, 0.40f * ex)), 8.0f);
    const float textMaxW = std::max(40.0f, w - 12.0f - 54.0f);
    char titleBuf[64], descBuf[128];
    Ellipsize(g_f.body, title, textMaxW, titleBuf, sizeof titleBuf);
    Ellipsize(g_f.small, desc, textMaxW, descBuf, sizeof descBuf);
    Text(dl, g_f.body, ImVec2(p.x + 12, p.y + 8), U(H(kTextHi)), titleBuf);
    Text(dl, g_f.small, ImVec2(p.x + 12, p.y + 23), U(H(kTextDim)), descBuf);
    // swatch
    const ImVec2 sa(p.x + w - 12 - 30, p.y + 9), sb(p.x + w - 12, p.y + 39);
    dl->AddRectFilled(Add(sa, ImVec2(-2.5f, -2.5f)), Add(sb, ImVec2(2.5f, 2.5f)), U(H(0x13192A)), 7.0f);
    dl->AddRect(Add(sa, ImVec2(-2.5f, -2.5f)), Add(sb, ImVec2(2.5f, 2.5f)), U(Mix(H(kBorder), g_accent, 0.60f * ex)), 7.0f);
    if (rainbow) DrawRainbowChip(dl, sa, sb, 5.0f, 1.0f);
    else dl->AddRectFilled(sa, sb, U(FromRgb(col)), 5.0f);
    ImGui::SetCursorScreenPos(Add(sa, ImVec2(-8, -6)));
    char sid[32];
    std::snprintf(sid, sizeof sid, "##sw%d", idx);
    if (Tapped(Btn(sid, ImVec2(46, 44)))) st.expandedColor = st.expandedColor == idx ? -1 : idx;
    // rainbow button
    const ImVec2 ra(p.x + 10, p.y + 46), rb(p.x + w - 10, p.y + 72);
    ImGui::SetCursorScreenPos(ra);
    char rid[32];
    std::snprintf(rid, sizeof rid, "##rb%d", idx);
    if (Tapped(Btn(rid, ImVec2(rb.x - ra.x, rb.y - ra.y)))) rainbow = !rainbow;
    const float rt = Smooth(ImGui::GetID(rid), rainbow ? 1.0f : 0.0f, 13.0f);
    dl->AddRectFilled(ra, rb, UB(H(kSubBg)), 5.0f);
    dl->AddRect(ra, rb, U(Mix(H(kDivider), g_accent, 0.42f * rt)), 5.0f);
    DrawRainbowChip(dl, ImVec2(ra.x + 8, ra.y + 7), ImVec2(ra.x + 22, ra.y + 19), 3.0f, 0.35f + 0.65f * rt);
    Text(dl, g_f.small, ImVec2(ra.x + 30, ra.y + 6.5f), U(Mix(H(kTextDim), H(kTextHi), rt)), "Rainbow cycle");
    TextRight(dl, g_f.mono, rb.x - 10, ra.y + 7.5f, U(Mix(H(kTextDim), AMix(0.80f, White()), rt)), rainbow ? "ON" : "OFF");
    // expanded palette
    if (ex > 0.02f) {
        dl->PushClipRect(ImVec2(p.x, p.y + 76), ImVec2(p.x + w, p.y + h - 1), true);
        const float saveAlpha = g_alpha;
        g_alpha *= (rainbow ? 0.35f : 1.0f) * ex;
        const float cy = p.y + 76 + 18, rad = 9.5f;
        const float gap = (w - 22 - rad * 2) / 9.0f;
        for (int i = 0; i < 10; ++i) {
            const float cx = p.x + 11 + rad + gap * i;
            const ImVec4 pc = H(kPresets[i]);
            const bool cur = !rainbow && std::fabs(pc.x - col[0]) < 0.01f && std::fabs(pc.y - col[1]) < 0.01f && std::fabs(pc.z - col[2]) < 0.01f;
            if (cur) dl->AddCircle(ImVec2(cx, cy), rad + 3.0f, U(White(), 0.85f), 0, 1.5f);
            dl->AddCircleFilled(ImVec2(cx, cy), rad - 1, U(pc));
            if (ex > 0.9f && !rainbow) {
                char pid[40];
                std::snprintf(pid, sizeof pid, "##pre%d_%d", idx, i);
                ImGui::SetCursorScreenPos(ImVec2(cx - 14, cy - 16));
                if (Tapped(Btn(pid, ImVec2(28, 32)))) { col[0] = pc.x; col[1] = pc.y; col[2] = pc.z; }
            }
        }
        // hue bar
        const float hx0 = p.x + 12, hx1 = p.x + w - 12, hy0 = p.y + 76 + 40, hy1 = hy0 + 12;
        const int seg = 6;
        for (int i = 0; i < seg; ++i) {
            const ImU32 c0 = U(Hsv(i / float(seg), 0.8f, 1.0f)), c1 = U(Hsv((i + 1) / float(seg), 0.8f, 1.0f));
            const float sx0 = hx0 + (hx1 - hx0) * i / seg, sx1 = hx0 + (hx1 - hx0) * (i + 1) / seg;
            dl->AddRectFilledMultiColor(ImVec2(sx0, hy0), ImVec2(sx1, hy1), c0, c1, c1, c0);
        }
        float hh, ss, vv;
        ImGui::ColorConvertRGBtoHSV(col[0], col[1], col[2], hh, ss, vv);
        const float mx = hx0 + (hx1 - hx0) * hh;
        dl->AddCircleFilled(ImVec2(mx, (hy0 + hy1) * 0.5f), 8.0f, U(White()));
        dl->AddCircleFilled(ImVec2(mx, (hy0 + hy1) * 0.5f), 5.5f, U(FromRgb(col)));
        if (ex > 0.9f && !rainbow) {
            char hid[40];
            std::snprintf(hid, sizeof hid, "##hue%d", idx);
            ImGui::SetCursorScreenPos(ImVec2(hx0 - 6, hy0 - 10));
            Btn(hid, ImVec2(hx1 - hx0 + 12, 32));
            if (ImGui::IsItemActive()) {
                const float nh = Clamp((ImGui::GetIO().MousePos.x - hx0) / (hx1 - hx0), 0.0f, 0.999f);
                const Rgb c = HsvToRgb(nh, std::max(ss, 0.55f), std::max(vv, 0.85f));
                col[0] = c.r; col[1] = c.g; col[2] = c.b;
            }
        }
        g_alpha = saveAlpha;
        dl->PopClipRect();
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, h + 8));
}

bool PillButton(const char* id, const char* label, ImVec2 pos, ImVec2 size, bool primary) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGui::SetCursorScreenPos(pos);
    const bool clicked = Tapped(Btn(id, size));
    const bool act = ImGui::IsItemActive();
    const float t = Smooth(ImGui::GetItemID(), act ? 1.0f : 0.0f, 22.0f);
    const float in = 1.0f * t;
    const ImVec2 a(pos.x + in, pos.y + in), b(pos.x + size.x - in, pos.y + size.y - in);
    const float rad = std::min(size.y * 0.5f, 13.0f);
    if (primary) {
        DrawSoftGlow(dl, a, b, rad, g_accent, 3.5f, 2);
        dl->AddRectFilled(a, b, U(Mix(g_accent, White(), 0.08f * t), 0.92f), rad);
        dl->AddRect(a, b, U(White(), 0.42f), rad);
        TextCenter(dl, g_f.small, ImVec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f), U(H(0x030712)), label);
    } else {
        dl->AddRectFilled(a, b, U(White(), 0.10f + 0.06f * t), rad);
        dl->AddRect(a, b, U(White(), 0.20f + 0.12f * t), rad);
        TextCenter(dl, g_f.small, ImVec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f), U(White(), 0.92f), label);
    }
    return clicked;
}

// "Jungle creeps" switch whose box opens to show one chip per camp, named by the game. Camps are only known once seen in a match.
void JungleCard(Settings& s, const State& st) {
    constexpr float kChipH = 26.0f, kGap = 5.0f, kPad = 10.0f;
    const int count = static_cast<int>(st.creepNames.size());
    const int cols = 2, rows = count ? (count + cols - 1) / cols : 1;
    const float extraH = kPad + kChipH * rows + kGap * (rows - 1) + kPad;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    const float ex = Smooth(ImGui::GetID("##jungleOpen"), s.creeps ? 1.0f : 0.0f, 13.0f);
    const float h = kRowH + extraH * ex;
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), UB(H(kCardBg)), 8.0f);
    dl->AddRect(p, ImVec2(p.x + w, p.y + h), U(H(kBorder)), 8.0f);
    ToggleRow("##creeps", "Jungle creeps", "Camps by name, with a respawn timer", s.creeps, ex < 0.02f);
    if (ex > 0.02f) {
        dl->PushClipRect(ImVec2(p.x, p.y + kRowH), ImVec2(p.x + w, p.y + h - 1), true);
        const float saveA = g_alpha;
        g_alpha *= ex;
        if (!count) TextCenter(dl, g_f.small, ImVec2(p.x + w * 0.5f, p.y + kRowH + kPad + kChipH * 0.5f), U(H(kTextDim)), "Creep names appear once you are in a match");
        const float cw = (w - kPad * 2 - kGap * (cols - 1)) / cols;
        int i = 0;
        for (const auto& kv : st.creepNames) {
            const ImVec2 a(p.x + kPad + (cw + kGap) * (i % cols), p.y + kRowH + kPad + (kChipH + kGap) * (i / cols)), b(a.x + cw, a.y + kChipH);
            ++i;
            auto it = std::find(s.hiddenCreeps.begin(), s.hiddenCreeps.end(), kv.first);
            const bool shown = it == s.hiddenCreeps.end();
            char id[32];
            std::snprintf(id, sizeof id, "##chip%d", kv.first);
            if (ex > 0.9f) {
                ImGui::SetCursorScreenPos(a);
                if (Tapped(Btn(id, ImVec2(cw, kChipH)))) {
                    if (!shown) s.hiddenCreeps.erase(it);
                    else if (s.hiddenCreeps.size() < kMaxHiddenCreeps) s.hiddenCreeps.push_back(kv.first);
                }
            }
            const float sel = Smooth(ImGui::GetID(id) ^ 0x3C6EF372u, shown ? 1.0f : 0.0f, 14.0f);
            dl->AddRectFilled(a, b, UB(Mix(H(kSubBg), AMix(0.20f, H(0x111A2B)), sel)), 6.0f);
            dl->AddRect(a, b, U(Mix(H(kBorder), g_accent, 0.65f * sel)), 6.0f);
            dl->AddCircleFilled(ImVec2(a.x + 11.0f, (a.y + b.y) * 0.5f), 2.8f, U(Mix(H(0x3B465E), g_accent, sel)));
            dl->PushClipRect(ImVec2(a.x + 18.0f, a.y), ImVec2(b.x - 4.0f, b.y), true);
            TextCenter(dl, g_f.small, ImVec2((a.x + b.x) * 0.5f + 4.0f, (a.y + b.y) * 0.5f), U(Mix(H(kTextDim), H(kTextHi), sel)), kv.second.c_str());
            dl->PopClipRect();
        }
        g_alpha = saveA;
        dl->PopClipRect();
    }
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + kRowH));
    ImGui::Dummy(ImVec2(w, extraH * ex + 10.0f));
}

// ------------------------------------------------------------------------------------------------
// Pages
// ------------------------------------------------------------------------------------------------
struct Ctx {
    Settings& s;
    State& st;
    const game::Frame& f;
    const Diag& d;
};

// Box style picker, shown under Box ESP.
void BoxStyleRow(Settings& s) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = g_subW > 0.0f ? g_subW : ImGui::GetContentRegionAvail().x;
    const float segW = std::min(156.0f, w * 0.48f);
    const float maxW = std::max(40.0f, w - segW - 32.0f);
    char dBuf[64];
    Ellipsize(g_f.small, "Corners or full frame", maxW, dBuf, sizeof dBuf);
    Text(dl, g_f.body, ImVec2(p.x + 14, p.y + 8), U(H(kTextMid)), "Box style");
    Text(dl, g_f.small, ImVec2(p.x + 14, p.y + 24), U(H(kTextDim)), dBuf);
    int bs = static_cast<int>(s.boxStyle);
    static const char* const boxLabels[] = {"Corners", "Full box"};
    if (Segmented("##boxstyle", bs, boxLabels, 2, ImVec2(p.x + w - 12 - segW, p.y + 11), segW)) s.boxStyle = bs == 1 ? BoxStyle::Full : BoxStyle::Corners;
    dl->AddLine(ImVec2(p.x + 10, p.y + kSegRowH - 0.5f), ImVec2(p.x + w - 10, p.y + kSegRowH - 0.5f), UB(H(kDivider)));
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, kSegRowH));
}

// Which side of a hero the cooldown column is drawn on, shown under Skill cooldowns.
void CooldownSideRow(Settings& s) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = g_subW > 0.0f ? g_subW : ImGui::GetContentRegionAvail().x;
    const float segW = std::min(156.0f, w * 0.48f);
    const float maxW = std::max(40.0f, w - segW - 32.0f);
    char dBuf[64];
    Ellipsize(g_f.small, "Next to the hero box", maxW, dBuf, sizeof dBuf);
    Text(dl, g_f.body, ImVec2(p.x + 14, p.y + 8), U(H(kTextMid)), "Side");
    Text(dl, g_f.small, ImVec2(p.x + 14, p.y + 24), U(H(kTextDim)), dBuf);
    int side = s.cooldownsLeft ? 0 : 1;
    static const char* const sides[] = {"Left", "Right"};
    if (Segmented("##cdside", side, sides, 2, ImVec2(p.x + w - 12 - segW, p.y + 11), segW)) s.cooldownsLeft = side == 0;
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, kSegRowH));
}

void CounterModeRow(Settings& s) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = g_subW > 0.0f ? g_subW : ImGui::GetContentRegionAvail().x;
    const float segW = std::min(156.0f, w * 0.48f);
    const float maxW = std::max(40.0f, w - segW - 32.0f);
    char dBuf[64];
    Ellipsize(g_f.small, "Counter heroes or items", maxW, dBuf, sizeof dBuf);
    Text(dl, g_f.body, ImVec2(p.x + 14, p.y + 8), U(H(kTextMid)), "Show below box");
    Text(dl, g_f.small, ImVec2(p.x + 14, p.y + 24), U(H(kTextDim)), dBuf);
    int mode = s.counterShowItems ? 1 : 0;
    static const char* const modes[] = {"Hero", "Item"};
    if (Segmented("##countermode", mode, modes, 2, ImVec2(p.x + w - 12 - segW, p.y + 11), segW)) s.counterShowItems = mode == 1;
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, kSegRowH));
}

void PageVisuals(Ctx& c) {
    Settings& s = c.s;
    GroupTitle(Icon::Eye, "ESP elements", "Choose what appears in the overlay");
    const ToggleDef elements[] = {
        {"##en", "Enable ESP", "Master switch for everything drawn", &s.enabled, nullptr},
        {"##box", "Box ESP", "Frame player silhouettes", &s.boxes, nullptr, kSegRowH + kSliderH + kRowH,
         [&s] {
             BoxStyleRow(s);
             SliderRow("##thickbox", "Line thickness", s.lineThickness, 1.0f, 5.0f, 0.5f, "%.1f px", true);
             ToggleRow("##self", "My hero box", "Box on you; snaplines start under it", s.selfBox, true);
         }},
        {"##line", "Snapline", "Line from your hero to the target", &s.snaplines, nullptr, kSliderH * 3,
         [&s] {
             SliderRow("##snaprange", "Snapline range", s.snapRange, 0.0f, cfg::kSnapRangeMax, 10.0f, "0 - %.0f", true);
             SliderRow("##thickline", "Line thickness", s.snaplineThickness, 1.0f, 5.0f, 0.5f, "%.1f px", false);
             SliderRow("##lineop", "Opacity", s.snaplineOpacity, 20.0f, 100.0f, 5.0f, "%.0f %%", true);
         }},
        {"##name", "Name", "Show hero / player name", &s.names, nullptr},
        {"##hp", "Health bar", "Vertical health visualization", &s.health, nullptr},
        {"##dist", "Distance", "Show target distance in world units", &s.distance, nullptr},
        {"##cd", "Skill cooldowns", "Skills and battle spell beside heroes", &s.cooldowns, nullptr, kSegRowH, [&s] { CooldownSideRow(s); }},
        {"##drone", "Drone view", "Wider camera field of view in a match", &s.droneView, "BETA", kSliderH,
         [&s] { SliderRow("##fov", "Drone FOV", s.droneFov, cfg::kFovMin, cfg::kFovMax, 1.0f, "%.0f deg", false); }},
        {"##counterbox", "Counter info below box", "Who/what counters each enemy, under their box", &s.counterBelowBox, "NEW", kSegRowH,
         [&s] { CounterModeRow(s); }},
    };
    ToggleCard(elements, 9);
    GroupTitle(Icon::Shield, "Targets", "Who the ESP draws");
    const ToggleDef targets[] = {
        {"##foe", "Enemies only", "Hide your own team", &s.enemiesOnly, nullptr},
        {"##dead", "Show dead", "Keep dead heroes on screen", &s.includeDead, nullptr},
        {"##names", "Hero & spell names", "Read from the game tables instead of raw ids", &s.showNames, "NEW"},
    };
    ToggleCard(targets, 3);
    GroupTitle(Icon::Eye, "Jungle & objectives", "Jungle camps, Lord and Turtle");
    JungleCard(s, c.st);
    const ToggleDef objectives[] = {
        {"##bosses", "Lord & Turtle", "Highlighted box with HP% and respawn timer", &s.bosses, nullptr, kRowH,
         [&s] { ToggleRow("##bedge", "Objective arrows", "Edge arrow when off screen", s.bossEdge, true); }},
    };
    ToggleCard(objectives, 1);
    ImGui::Dummy(ImVec2(0, 4));
}

void PageColors(Ctx& c) {
    Settings& s = c.s;
    GroupTitle(Icon::Colors, "Element colors", "Pick solid colors or an animated spectrum");
    ColorControl(c.st, 0, "Box color", "Enemy box and corner color", s.boxColor, s.rainbowBox);
    ColorControl(c.st, 1, "Line color", "Snapline and connector color", s.lineColor, s.rainbowLine);
    ColorControl(c.st, 2, "GUI color", "Accent used throughout the menu", s.guiColor, s.rainbowGui);
    auto group = [&](const char* title, const char* desc, ColorId first, ColorId last) {
        GroupTitle(Icon::Colors, title, desc);
        for (int i = first; i <= last; ++i) ColorControl(c.st, 3 + i, kPalette[i].title, kPalette[i].desc, s.pal.rgb[i], s.pal.rainbow[i]);
    };
    group("Heroes", "Box ESP text, health and skills", C_Ally, C_Health);
    {
        const ToggleDef d[] = {{"##hpauto", "HP colour by health", "Red when low, green when full", &s.healthByHp, nullptr}};
        ToggleCard(d, 1);
    }
    group("Skills", "Cooldown tags", C_SkillReady, C_SkillCooldown);
    group("HUD", "Arrows, panel and radar", C_Arrow, C_RadarFrame);
    GroupTitle(Icon::Colors, "Objectives", "Bosses and jungle camps");
    for (const ColorId i : {C_Lord, C_Turtle, C_CampNeutral, C_Dead}) ColorControl(c.st, 3 + i, kPalette[i].title, kPalette[i].desc, s.pal.rgb[i], s.pal.rainbow[i]);
    {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float w = ImGui::GetContentRegionAvail().x;
        if (PillButton("##resetcolors", "Reset all colors", p, ImVec2(w, 32.0f), false)) {
            const Settings def;
            s.pal = def.pal;
            s.healthByHp = def.healthByHp;
            for (int i = 0; i < 3; ++i) { s.boxColor[i] = def.boxColor[i]; s.lineColor[i] = def.lineColor[i]; s.guiColor[i] = def.guiColor[i]; }
            s.rainbowBox = s.rainbowLine = s.rainbowGui = false;
        }
        ImGui::SetCursorScreenPos(p);
        ImGui::Dummy(ImVec2(w, 40.0f));
    }
}

// Compact item-counter card grid (all scraped counter items for one enemy hero, wrapped to maxW).
// Unresolved catalog names (e.g. retired items not in items.h) render with a dim circle + "no icon"
// tag rather than guessing a replacement. Returns total block height.
float DrawItemCounterGrid(ImDrawList* dl, float x, float y, float maxW, const std::vector<const char*>& itemNames) {
    if (itemNames.empty()) return 0.0f;
    constexpr float cw = 68.0f, ch = 52.0f, gap = 5.0f, icon = 22.0f;
    const int perRow = std::max(1, static_cast<int>((maxW + gap) / (cw + gap)));
    float cx = x, cy = y;
    for (size_t i = 0; i < itemNames.size(); ++i) {
        if (i > 0 && i % static_cast<size_t>(perRow) == 0) { cx = x; cy += ch + gap; }
        const items::Item* it = items::Lookup(itemNames[i]);
        const uintptr_t tex = it ? hero_icons::Get(it->slug) : 0;
        const ImVec2 p0(cx, cy), p1(cx + cw, cy + ch);
        dl->AddRectFilled(p0, p1, UB(H(kSubBg)), 6.0f);
        dl->AddRect(p0, p1, U(it ? g_accent : H(0x46526B), it ? 0.30f : 0.22f), 6.0f);
        const ImVec2 ic(cx + cw * 0.5f, cy + 4.0f + icon * 0.5f);
        if (tex != 0) {
            dl->AddImage(static_cast<ImTextureID>(tex), ImVec2(ic.x - icon * 0.5f, ic.y - icon * 0.5f), ImVec2(ic.x + icon * 0.5f, ic.y + icon * 0.5f));
        } else {
            dl->AddCircleFilled(ic, icon * 0.42f, UB(H(0x13192A)));
            dl->AddCircle(ic, icon * 0.42f, U(H(0x46526B), 0.55f));
        }
        char nameBuf[40];
        Ellipsize(g_f.small, itemNames[i], cw - 5.0f, nameBuf, sizeof nameBuf);
        TextCenter(dl, g_f.small, ImVec2(cx + cw * 0.5f, cy + 32.0f), U(it ? H(kTextHi) : H(kTextDim)), nameBuf);
        const char* tag = it ? "counter" : "no icon";
        const ImVec4 tagCol = it ? H(0x52F2B8) : H(kTextDim);
        const ImVec2 ts = TextSize(g_f.mono, tag);
        const float tw = std::min(cw - 6.0f, ts.x + 8.0f);
        const ImVec2 ba(cx + (cw - tw) * 0.5f, cy + 40.0f), bb(cx + (cw + tw) * 0.5f, cy + 49.0f);
        dl->AddRectFilled(ba, bb, U(tagCol, 0.14f), 3.0f);
        TextCenter(dl, g_f.mono, ImVec2(cx + cw * 0.5f, (ba.y + bb.y) * 0.5f), U(tagCol), tag);
        cx += cw + gap;
    }
    return (cy - y) + ch;
}

// Resolves a battle-spell name or formatted spell tag ("Flicker", "Flicker Ready", "Retribution 12s",
// "Flame Retribution") to its embedded Metal texture id, or 0 if no icon matches.
uintptr_t SpellIconTex(const std::string& text) {
    if (text.empty()) return 0;
    for (const spells::Spell& sp : spells::Table()) {
        const size_t n = std::strlen(sp.name);
        if (text.size() >= n && text.compare(0, n, sp.name) == 0 && (text.size() == n || text[n] == ' '))
            return hero_icons::Get(sp.slug);
    }
    if (text.find("Retribution") != std::string::npos) return hero_icons::Get("retribution");
    return 0;
}

// One enemy player card: compact header (hero icon, player name, hero/spell/pos/rank) + HERO COUNTER
// bar with count & tap-to-cycle role filter pill + full wrapped row(s) of all counter hero icons.
float DrawDraftRow(Ctx& c, ImDrawList* dl, ImVec2 p, float rowW, const esp::RoomPlayer* pl, int rowIdx) {
    constexpr float topH = 38.0f, heroIcon = 24.0f;
    constexpr float cIcon = 22.0f, cGap = 4.0f, pillW = 66.0f, pillH = 20.0f;
    const auto hn = c.f.heroNames.find(static_cast<int32_t>(pl->heroId));
    const heroes::HeroEntry* counters = (hn != c.f.heroNames.end()) ? heroes::LookupCounters(hn->second) : nullptr;
    const size_t nCounters = counters ? counters->counters.size() : 0;

    int fallbackFilter = 0;
    int& filter = (rowIdx >= 0 && rowIdx < State::kScoutMaxRows) ? c.st.scoutRoleFilter[rowIdx] : fallbackFilter;
    if (filter < 0 || filter >= hero_roles::kFilterCount) filter = 0;

    const float padX = 10.0f;
    const float barY = p.y + topH + 6.0f;
    const float iconOriginX = p.x + padX;
    const float iconOriginY = barY + pillH + 6.0f;
    const float availW = std::max(cIcon, rowW - padX * 2.0f);
    const int iconsPerRow = std::max(1, static_cast<int>((availW + cGap) / (cIcon + cGap)));
    const int iconRows = nCounters > 0 ? static_cast<int>((nCounters + static_cast<size_t>(iconsPerRow) - 1) / static_cast<size_t>(iconsPerRow)) : 0;
    const float contentBottom = nCounters > 0
        ? (iconOriginY + iconRows * cIcon + std::max(0, iconRows - 1) * cGap)
        : (barY + pillH);
    const float h = (contentBottom + 8.0f) - p.y;

    const ImVec4 campCol = pl->camp == 1 ? H(0x5DA9FF) : (pl->camp == 2 ? H(0xFF6A8A) : H(kTextMid));
    dl->AddRectFilled(p, ImVec2(p.x + rowW, p.y + h), UB(H(kCardBg)), 8.0f);
    dl->AddRect(p, ImVec2(p.x + rowW, p.y + h), U(H(kBorder)), 8.0f);
    dl->AddRectFilled(ImVec2(p.x + 6, p.y + 8), ImVec2(p.x + 8.5f, p.y + topH - 6), U(campCol), 1.5f);

    char hero[40];
    if (hn != c.f.heroNames.end()) std::snprintf(hero, sizeof hero, "%s", hn->second.c_str()); else std::snprintf(hero, sizeof hero, "HERO %u", pl->heroId);
    const ImVec2 ic(p.x + 24, p.y + topH * 0.5f);
    const uintptr_t texId = hn != c.f.heroNames.end() ? hero_icons::Get(heroes::LookupSlug(hn->second)) : 0;
    if (texId != 0) {
        dl->AddImage(static_cast<ImTextureID>(texId), ImVec2(ic.x - heroIcon * 0.5f, ic.y - heroIcon * 0.5f), ImVec2(ic.x + heroIcon * 0.5f, ic.y + heroIcon * 0.5f));
    } else {
        dl->AddCircleFilled(ic, heroIcon * 0.5f, UB(H(0x13192A)));
    }
    const float textX = p.x + 24 + heroIcon * 0.5f + 8;
    const float textMaxW = std::max(40.0f, rowW - (textX - p.x) - 10.0f);
    char nameBuf[64];
    Ellipsize(g_f.body, pl->name.empty() ? "?" : pl->name.c_str(), textMaxW, nameBuf, sizeof nameBuf);
    Text(dl, g_f.body, ImVec2(textX, p.y + 5), U(H(kTextHi)), nameBuf);
    const auto sn = c.f.spellNames.find(pl->summonSkillId);
    char spell[40];
    if (sn != c.f.spellNames.end()) std::snprintf(spell, sizeof spell, "%s", sn->second.c_str()); else std::snprintf(spell, sizeof spell, "SPELL %d", pl->summonSkillId);
    const float l2Y = p.y + 21.0f, l2Right = textX + textMaxW;
    float curX = textX;
    char heroBuf[40];
    Ellipsize(g_f.mono, hero, std::max(24.0f, l2Right - curX), heroBuf, sizeof heroBuf);
    Text(dl, g_f.mono, ImVec2(curX, l2Y), U(H(kTextDim)), heroBuf);
    curX += TextSize(g_f.mono, heroBuf).x + 7.0f;
    const uintptr_t spTex = (sn != c.f.spellNames.end()) ? SpellIconTex(sn->second) : 0;
    constexpr float spIcon = 13.0f;
    if (spTex != 0 && curX + spIcon + 4.0f < l2Right) {
        const float iy = l2Y + (TextSize(g_f.mono, "A").y - spIcon) * 0.5f;
        dl->AddImage(static_cast<ImTextureID>(spTex), ImVec2(curX, iy), ImVec2(curX + spIcon, iy + spIcon));
        dl->AddRect(ImVec2(curX, iy), ImVec2(curX + spIcon, iy + spIcon), U(g_accent, 0.40f), 3.0f);
        curX += spIcon + 4.0f;
    }
    if (curX + 12.0f < l2Right) {
        char spellBuf[40];
        Ellipsize(g_f.mono, spell, l2Right - curX, spellBuf, sizeof spellBuf);
        Text(dl, g_f.mono, ImVec2(curX, l2Y), U(H(spTex != 0 ? kTextMid : kTextDim)), spellBuf);
        curX += TextSize(g_f.mono, spellBuf).x + 7.0f;
    }
    if (curX + 16.0f < l2Right) {
        char meta[48], metaBuf[48];
        std::snprintf(meta, sizeof meta, "P%u  R%u/%u%s", pl->pos, pl->rankLevel, pl->pvpRank, pl->robot ? "  BOT" : "");
        Ellipsize(g_f.mono, meta, l2Right - curX, metaBuf, sizeof metaBuf);
        Text(dl, g_f.mono, ImVec2(curX, l2Y), U(H(kTextDim)), metaBuf);
    }

    dl->AddLine(ImVec2(p.x + padX, p.y + topH), ImVec2(p.x + rowW - padX, p.y + topH), UB(H(kDivider)));

    size_t matchCount = 0;
    if (counters)
        for (const heroes::CounterEntry& ce : counters->counters)
            if (hero_roles::Matches(hero_roles::Mask(ce.name), filter)) ++matchCount;

    char hdr[48];
    if (nCounters == 0) std::snprintf(hdr, sizeof hdr, "HERO COUNTER");
    else if (filter == 0) std::snprintf(hdr, sizeof hdr, "HERO COUNTER (%zu)", nCounters);
    else std::snprintf(hdr, sizeof hdr, "HERO COUNTER (%zu/%zu)", matchCount, nCounters);
    const ImVec2 hdrSz = TextSize(g_f.mono, hdr);
    Text(dl, g_f.mono, ImVec2(iconOriginX, barY + (pillH - hdrSz.y) * 0.5f), U(AMix(0.80f, White())), hdr);

    if (nCounters == 0) {
        TextRight(dl, g_f.small, p.x + rowW - padX, barY + 3.0f, U(H(kTextDim)), "No counter data");
        return p.y + h;
    }

    char fid[24];
    std::snprintf(fid, sizeof fid, "##srf%d", rowIdx);
    if (PillButton(fid, hero_roles::FilterLabel(filter), ImVec2(p.x + rowW - padX - pillW, barY), ImVec2(pillW, pillH), filter != 0))
        filter = (filter + 1) % hero_roles::kFilterCount;

    for (size_t i = 0; i < nCounters; ++i) {
        const heroes::CounterEntry& ce = counters->counters[i];
        const int col = static_cast<int>(i) % iconsPerRow;
        const int row = static_cast<int>(i) / iconsPerRow;
        const ImVec2 i0(iconOriginX + col * (cIcon + cGap), iconOriginY + row * (cIcon + cGap));
        const ImVec2 i1(i0.x + cIcon, i0.y + cIcon);
        const bool match = hero_roles::Matches(hero_roles::Mask(ce.name), filter);
        const float a = match ? 1.0f : 0.16f;
        const uintptr_t cTex = hero_icons::Get(ce.slug);
        if (cTex != 0) {
            dl->AddImage(static_cast<ImTextureID>(cTex), i0, i1, ImVec2(0, 0), ImVec2(1, 1), U(White(), a));
        } else {
            const ImVec2 mid((i0.x + i1.x) * 0.5f, (i0.y + i1.y) * 0.5f);
            dl->AddCircleFilled(mid, cIcon * 0.45f, U(H(0x13192A), a));
            TextCenter(dl, g_f.small, mid, U(g_accent, a), "?");
        }
        dl->AddRect(i0, i1, U(match ? g_accent : H(0x364159), match ? 0.55f : 0.22f), 4.0f);
    }
    return p.y + h;
}

void PageScout(Ctx& c) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    GroupTitle(Icon::Scout, "Draft scout", "Enemy picks, role-filtered hero counters and counter items");
    const float w = ImGui::GetContentRegionAvail().x;
    if (c.f.draft.empty()) {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float tw = w - 52;
        const char* msg = c.f.draftMessage.empty() ? "Waiting for room data..." : c.f.draftMessage.c_str();
        const float th = g_f.small->CalcTextSizeA(FS(g_f.small), FLT_MAX, tw, msg).y;
        const float h = th + 48;
        dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), UB(H(kCardBg)), 8.0f);
        dl->AddRect(p, ImVec2(p.x + w, p.y + h), U(g_accent, 0.28f), 8.0f);
        DrawIcon(dl, Icon::Shield, ImVec2(p.x + 20, p.y + 20), 16, U(AMix(0.85f, White())));
        Text(dl, g_f.body, ImVec2(p.x + 38, p.y + 10), U(H(kTextHi)), "No players yet");
        dl->AddText(g_f.small, FS(g_f.small), ImVec2(p.x + 38, p.y + 28), U(H(kTextDim)), msg, nullptr, tw);
        ImGui::Dummy(ImVec2(w, h + 8));
        return;
    }
    std::vector<const esp::RoomPlayer*> rows;
    for (const auto& pl : c.f.draft) rows.push_back(&pl);
    std::sort(rows.begin(), rows.end(), [](const esp::RoomPlayer* a, const esp::RoomPlayer* b) { return a->camp != b->camp ? a->camp < b->camp : a->pos < b->pos; });

    {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        constexpr float bw = 88.0f, bh = 24.0f, gap = 6.0f;
        if (PillButton("##scoutcamp1", "CAMP 1", p, ImVec2(bw, bh), c.st.scoutEnemyCamp == 1)) c.st.scoutEnemyCamp = 1;
        if (PillButton("##scoutcamp2", "CAMP 2", ImVec2(p.x + bw + gap, p.y), ImVec2(bw, bh), c.st.scoutEnemyCamp == 2)) c.st.scoutEnemyCamp = 2;
        dl->AddText(g_f.small, FS(g_f.small), ImVec2(p.x + (bw + gap) * 2 + 6, p.y + (bh - FS(g_f.small)) * 0.5f),
                    U(H(0xFF6A8A)), "is the enemy");
        ImGui::SetCursorScreenPos(p);
        ImGui::Dummy(ImVec2(w, bh + 8.0f));
    }
    const int enemyCamp = c.st.scoutEnemyCamp;

    const ImVec2 start = ImGui::GetCursorScreenPos();
    float y = start.y;
    struct EnemyPick { std::string player; std::string hero; };
    std::vector<EnemyPick> enemyPicks;
    int rowIdx = 0;
    for (const esp::RoomPlayer* pl : rows) {
        if (static_cast<int>(pl->camp) != enemyCamp) continue;
        y = DrawDraftRow(c, dl, ImVec2(start.x, y), w, pl, rowIdx++) + 6.0f;
        const auto hn = c.f.heroNames.find(static_cast<int32_t>(pl->heroId));
        if (hn != c.f.heroNames.end()) enemyPicks.push_back({pl->name, hn->second});
    }
    const char* heroCaveat = "Tap the role pill to filter. Hero-counter snapshot (mlbb.io, 2026-12-08): drifts with patches.";
    dl->AddText(g_f.small, FS(g_f.small), ImVec2(start.x + 2, y), U(H(kTextDim)), heroCaveat, nullptr, w - 4);
    y += g_f.small->CalcTextSizeA(FS(g_f.small), FLT_MAX, w - 4, heroCaveat).y + 10.0f;

    // Per-enemy Counter ITEM cards: "[hero icon] HeroName (N)" + "Counter ITEM" badge + compact item grid
    bool drewItems = false;
    for (const EnemyPick& pick : enemyPicks) {
        const item_counters::HeroItemCounters* ic = item_counters::Lookup(pick.hero);
        if (!ic || ic->items.empty()) continue;
        drewItems = true;
        constexpr float hdrH = 32.0f, hIcon = 20.0f, padX = 10.0f;
        const float gridW = std::max(68.0f, w - padX * 2.0f);
        constexpr float cw = 68.0f, ch = 52.0f, gap = 5.0f;
        const int perRow = std::max(1, static_cast<int>((gridW + gap) / (cw + gap)));
        const int gridRows = static_cast<int>((ic->items.size() + static_cast<size_t>(perRow) - 1) / static_cast<size_t>(perRow));
        const float gridH = gridRows * ch + std::max(0, gridRows - 1) * gap;
        const float cardH = hdrH + 6.0f + gridH + 8.0f;

        const ImVec2 cp(start.x, y);
        dl->AddRectFilled(cp, ImVec2(cp.x + w, cp.y + cardH), UB(H(kCardBg)), 8.0f);
        dl->AddRect(cp, ImVec2(cp.x + w, cp.y + cardH), U(H(kBorder)), 8.0f);

        const ImVec2 hic(cp.x + padX + hIcon * 0.5f, cp.y + hdrH * 0.5f);
        const uintptr_t hTex = hero_icons::Get(heroes::LookupSlug(pick.hero));
        if (hTex != 0) {
            dl->AddImage(static_cast<ImTextureID>(hTex), ImVec2(hic.x - hIcon * 0.5f, hic.y - hIcon * 0.5f), ImVec2(hic.x + hIcon * 0.5f, hic.y + hIcon * 0.5f));
        } else {
            dl->AddCircleFilled(hic, hIcon * 0.5f, UB(H(0x13192A)));
        }
        dl->AddRect(ImVec2(hic.x - hIcon * 0.5f, hic.y - hIcon * 0.5f), ImVec2(hic.x + hIcon * 0.5f, hic.y + hIcon * 0.5f), U(H(0xFF6A8A), 0.50f), 4.0f);

        const char* badgeTxt = "Counter ITEM";
        const ImVec2 bSz = TextSize(g_f.mono, badgeTxt);
        const float badgeW = bSz.x + 12.0f, badgeH = bSz.y + 5.0f;
        const ImVec2 ba(cp.x + w - padX - badgeW, cp.y + (hdrH - badgeH) * 0.5f), bb(ba.x + badgeW, ba.y + badgeH);
        dl->AddRectFilled(ba, bb, U(H(0x52F2B8), 0.14f), 4.0f);
        dl->AddRect(ba, bb, U(H(0x52F2B8), 0.40f), 4.0f);
        TextCenter(dl, g_f.mono, ImVec2((ba.x + bb.x) * 0.5f, (ba.y + bb.y) * 0.5f), U(H(0x52F2B8)), badgeTxt);

        const float lblX = cp.x + padX + hIcon + 8.0f;
        const float lblMaxW = std::max(40.0f, ba.x - lblX - 8.0f);
        char heroCnt[96], heroCntBuf[96];
        if (!pick.player.empty())
            std::snprintf(heroCnt, sizeof heroCnt, "%s (%zu)  %s", pick.hero.c_str(), ic->items.size(), pick.player.c_str());
        else
            std::snprintf(heroCnt, sizeof heroCnt, "%s (%zu)", pick.hero.c_str(), ic->items.size());
        Ellipsize(g_f.body, heroCnt, lblMaxW, heroCntBuf, sizeof heroCntBuf);
        const ImVec2 hs = TextSize(g_f.body, heroCntBuf);
        Text(dl, g_f.body, ImVec2(lblX, cp.y + (hdrH - hs.y) * 0.5f), U(H(kTextHi)), heroCntBuf);

        dl->AddLine(ImVec2(cp.x + padX, cp.y + hdrH), ImVec2(cp.x + w - padX, cp.y + hdrH), UB(H(kDivider)));
        DrawItemCounterGrid(dl, cp.x + padX, cp.y + hdrH + 6.0f, gridW, ic->items);
        y += cardH + 6.0f;
    }
    if (drewItems) {
        const char* itemCaveat = "Item-counter snapshot (mlcounter.com, 2026-12-05): drifts with patches.";
        dl->AddText(g_f.small, FS(g_f.small), ImVec2(start.x + 2, y), U(H(kTextDim)), itemCaveat, nullptr, w - 4);
        y += g_f.small->CalcTextSizeA(FS(g_f.small), FLT_MAX, w - 4, itemCaveat).y + 4.0f;
    }
    ImGui::SetCursorScreenPos(ImVec2(start.x, y));
    ImGui::Dummy(ImVec2(w, 10.0f));
}

// Fake name: the name button and the box sliders, shown under its switch.
void FakeNameOptions(Ctx& c) {
    Settings& s = c.s;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = g_subW;
    const std::string label = "Change name: " + (s.fakeNameText.empty() ? std::string("(empty)") : s.fakeNameText);
    char labelBuf[64];
    Ellipsize(g_f.small, label.c_str(), std::max(40.0f, w - 40.0f), labelBuf, sizeof labelBuf);
    if (PillButton("##fakeedit", labelBuf, ImVec2(p.x + 10, p.y + 7), ImVec2(w - 20, 30), true)) c.st.askFakeName = true;
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, 44));
    SliderRow("##fnx", "Box left / right", s.fakeNameX, -150.0f, 150.0f, 1.0f, "%.0f", true);
    SliderRow("##fny", "Box up / down", s.fakeNameY, -150.0f, 100.0f, 1.0f, "%.0f", true);
    SliderRow("##fnw", "Box width", s.fakeNameW, 30.0f, 250.0f, 1.0f, "%.0f", true);
    SliderRow("##fnh", "Box height", s.fakeNameH, 8.0f, 50.0f, 1.0f, "%.0f", false);
}

// Radar fitting, shown under its switch. Size and dot spread are locked.
void RadarOptions(Settings& s) {
    ToggleRow("##rframe", "Show outline", "Turn off once it matches the minimap", s.radarFrame, false);
    float px = s.radarX * 100.0f, py = s.radarY * 100.0f;
    if (SliderRow("##rx", "Left / right", px, 0.0f, 100.0f, 0.2f, "%.1f %%", true)) s.radarX = px / 100.0f;
    if (SliderRow("##ry", "Up / down", py, 0.0f, 100.0f, 0.2f, "%.1f %%", false)) s.radarY = py / 100.0f;
}

void UltAlertOptions(Settings& s) {
    ToggleRow("##ultenemy", "Enemies only", "Off also toasts your own team's ultimates", s.ultAlertEnemiesOnly, false);
    ToggleRow("##ultsound", "Vibrate on alert", "One buzz when a toast first appears", s.ultAlertSound, false);
    SliderRow("##ultscale", "Toast size", s.ultAlertScale, 0.6f, 1.2f, 0.02f, "%.2fx", true);
}

void PageHud(Ctx& c) {
    Settings& s = c.s;
    GroupTitle(Icon::Eye, "On-screen HUD", "Works without the box ESP");
    const ToggleDef d[] = {{"##radar", "Minimap radar", "Enemy dots on top of the game minimap", &s.radar, "BETA", kRowH + kSliderH * 2, [&s] { RadarOptions(s); }},
                           {"##epanel", "Enemy panel", "HP and skills. Drag its title", &s.enemyPanel, nullptr},
                           {"##earrow", "Off-screen arrows", "Arrow, name and distance at the edge", &s.enemyArrows, nullptr},
                           {"##ultalert", "Ultimate ready alert", "Toast when a hero's S4 comes off cooldown", &s.ultAlert, "BETA", kRowH * 2 + kSliderH, [&s] { UltAlertOptions(s); }}};
    ToggleCard(d, 4);
    GroupTitle(Icon::Eye, "Fake name", "Covers your name on this screen only");
    const ToggleDef fn[] = {{"##fakename", "Fake name", "Black box with your own text over your name", &s.fakeName, "BETA", 44.0f + kSliderH * 4, [&c] { FakeNameOptions(c); }}};
    ToggleCard(fn, 1);
}

// A bare window for a HUD widget. Created behind the menu; only the given rectangle takes touches.
void BeginHud(const char* name, const ImVec2& pos, const ImVec2& size) {
    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin(name, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                 ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoFocusOnAppearing);
}
void EndHud() { ImGui::End(); ImGui::PopStyleVar(2); }

// Invisible drag handle: moves the fraction position (fx, fy) of a widget.
void HudDrag(const char* id, const ImVec2& at, const ImVec2& size, float& fx, float& fy, float viewW, float viewH) {
    ImGui::SetCursorScreenPos(at);
    Btn(id, size);
    if (ImGui::IsItemActive()) {
        fx = Clamp(fx + ImGui::GetIO().MouseDelta.x / viewW, 0.0f, 1.0f);
        fy = Clamp(fy + ImGui::GetIO().MouseDelta.y / viewH, 0.0f, 1.0f);
    }
}

void DrawEnemyPanel(Settings& s, const game::Frame& f, float viewW, float viewH, std::vector<Rect>& hit) {
    if (!s.enemyPanel || f.status != game::Status::Ready || !f.haveLocal) return;
    std::vector<const esp::EntitySnapshot*> foes;
    for (const auto& e : f.players) if (e.addr != f.local.addr && esp::IsEnemy(e, f.local) && foes.size() < 5) foes.push_back(&e);
    if (foes.empty()) return;
    constexpr float W = 196.0f, kHead = 24.0f, kRow = 38.0f;
    const float h = kHead + kRow * static_cast<float>(foes.size()) + 4.0f;
    const ImVec2 p(Clamp(s.panelX * viewW, 0.0f, std::max(0.0f, viewW - W)), Clamp(s.panelY * viewH, 0.0f, std::max(0.0f, viewH - h)));
    BeginHud("##rez_panel", p, ImVec2(W, h));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    HudDrag("##paneldrag", p, ImVec2(W, kHead), s.panelX, s.panelY, viewW, viewH);
    dl->AddRectFilled(p, ImVec2(p.x + W, p.y + h), IM_COL32(8, 11, 18, 200), 8.0f);
    dl->AddRectFilled(p, ImVec2(p.x + W, p.y + kHead), IM_COL32(15, 20, 32, 215), 8.0f, ImDrawFlags_RoundCornersTop);
    dl->AddRect(p, ImVec2(p.x + W, p.y + h), EspColor(s, C_Panel, 0.55f), 8.0f);
    TextTracked(dl, g_f.mono, ImVec2(p.x + 10, p.y + 6), EspColor(s, C_Panel), "ENEMIES", 1.0f);
    for (size_t i = 0; i < foes.size(); ++i) {
        const esp::EntitySnapshot& e = *foes[i];
        const float y = p.y + kHead + kRow * static_cast<float>(i);
        const bool dead = e.dead || e.hp <= 0;
        dl->AddLine(ImVec2(p.x + 8, y), ImVec2(p.x + W - 8, y), IM_COL32(255, 255, 255, 22));
        const std::string name = e.name.empty() ? std::string("?") : e.name.substr(0, 14);
        Text(dl, g_f.small, ImVec2(p.x + 10, y + 3), dead ? IM_COL32(140, 138, 152, 255) : EspColor(s, C_Name), name.c_str());
        const float frac = dead ? 0.0f : esp::HealthFraction(e.hp, e.hpMax);
        char hp[16];
        if (dead) std::snprintf(hp, sizeof hp, "DEAD");
        else std::snprintf(hp, sizeof hp, "%d%%", static_cast<int>(frac * 100.0f + 0.5f));
        TextRight(dl, g_f.mono, p.x + W - 10, y + 4, dead ? IM_COL32(140, 138, 152, 255) : IM_COL32(220, 218, 232, 255), hp);
        dl->AddRectFilled(ImVec2(p.x + 10, y + 18), ImVec2(p.x + W - 10, y + 21), IM_COL32(45, 42, 56, 255), 2.0f);
        if (frac > 0.0f) dl->AddRectFilled(ImVec2(p.x + 10, y + 18), ImVec2(p.x + 10 + (W - 20) * frac, y + 21),
                                           s.healthByHp ? ImGui::ColorConvertFloat4ToU32(ImVec4(1.0f - frac, 0.35f + 0.55f * frac, 0.35f, 1.0f)) : EspColor(s, C_Health), 2.0f);
        float x = p.x + 10;
        for (const esp::SkillToken& t : e.skills) {
            const std::string txt = esp::FormatSkillToken(t);
            const float tw = TextSize(g_f.mono, txt.c_str()).x;
            if (x + tw > p.x + W - 8) break;
            Text(dl, g_f.mono, ImVec2(x, y + 24), EspColor(s, t.ready ? C_SkillReady : C_SkillCooldown), txt.c_str());
            x += tw + 6.0f;
        }
        if (e.skills.empty()) Text(dl, g_f.mono, ImVec2(x, y + 24), IM_COL32(122, 117, 138, 255), "skills: no data");
    }
    hit.push_back(Rect{p.x, p.y, W, kHead});      // only the title takes touches
    EndHud();
}

void PageAuto(Ctx& c) {
    Settings& s = c.s;
    GroupTitle(Icon::Shield, "Auto-Retribution", "Off at every launch. Pauses while this menu is open");
    const ToggleDef d[] = {{"##aretri", "Auto-Retribution", "Casts when a target is low enough and in range", &s.autoRetri, "BETA"},
                           {"##rlord", "Lord", "", &s.retri.lord, nullptr},
                           {"##rturtle", "Turtle", "", &s.retri.turtle, nullptr}};
    ToggleCard(d, 3);
    GroupTitle(Icon::Eye, "Creep targets", "Tick the buffs you want. Names come from the game");
    {
        std::vector<std::pair<int32_t, std::string>> seen;
        for (const auto& v : c.f.camps)
            for (const auto& m : v.m) {
                // one row per camp: the monster that names it
                if (m.id != v.primaryId) continue;
                bool dup = false;
                for (const auto& e : seen) dup |= e.first == m.id;
                if (!dup) seen.emplace_back(m.id, v.label);
            }
        std::sort(seen.begin(), seen.end());
        if (seen.empty()) {
            ImDrawList* d2 = ImGui::GetWindowDrawList();
            const ImVec2 q = ImGui::GetCursorScreenPos();
            const float w2 = ImGui::GetContentRegionAvail().x;
            const char* emptyMsg = "Enter a match and turn Auto-Retribution on to list creeps";
            const float th = g_f.small->CalcTextSizeA(FS(g_f.small), FLT_MAX, w2 - 24.0f, emptyMsg).y;
            const float eh = th + 20.0f;
            d2->AddRectFilled(q, ImVec2(q.x + w2, q.y + eh), UB(H(kCardBg)), 8.0f);
            d2->AddRect(q, ImVec2(q.x + w2, q.y + eh), U(H(kBorder)), 8.0f);
            d2->AddText(g_f.small, FS(g_f.small), ImVec2(q.x + 12, q.y + 10), U(H(kTextDim)), emptyMsg, nullptr, w2 - 24.0f);
            ImGui::Dummy(ImVec2(w2, eh + 10.0f));
        } else {
            std::vector<char> on(seen.size());
            std::vector<std::string> ids(seen.size()), rows(seen.size());
            std::unique_ptr<bool[]> v(new bool[seen.size()]);
            std::vector<ToggleDef> defs;
            for (size_t i = 0; i < seen.size(); ++i) {
                v[i] = retri::HasCreep(s.retri, seen[i].first);
                ids[i] = "##rc" + std::to_string(seen[i].first);
                rows[i] = "creep id " + std::to_string(seen[i].first);
                defs.push_back(ToggleDef{ids[i].c_str(), seen[i].second.c_str(), rows[i].c_str(), &v[i], nullptr});
            }
            ToggleCard(defs.data(), static_cast<int>(defs.size()));
            for (size_t i = 0; i < seen.size(); ++i)
                if (v[i] != retri::HasCreep(s.retri, seen[i].first)) retri::ToggleCreep(s.retri, seen[i].first);
        }
    }
    GroupTitle(Icon::Sliders, "Damage", "Follows your hero level automatically");
    {
        ImDrawList* d2 = ImGui::GetWindowDrawList();
        ImVec2 q = ImGui::GetCursorScreenPos();
        const float w2 = ImGui::GetContentRegionAvail().x;
        d2->AddRectFilled(q, ImVec2(q.x + w2, q.y + kSegRowH), UB(H(kCardBg)), 8.0f);
        d2->AddRect(q, ImVec2(q.x + w2, q.y + kSegRowH), U(H(kBorder)), 8.0f);
        static const char* const modes[] = {"Formula", "Button", "Custom"};
        static const char* const hints[] = {"750 + 150 x level", "The number on the skill button", "Your own numbers"};
        const float segW = std::min(198.0f, w2 * 0.54f);
        const float hintMaxW = std::max(40.0f, w2 - segW - 32.0f);
        char hintBuf[64];
        Ellipsize(g_f.small, hints[s.retri.source], hintMaxW, hintBuf, sizeof hintBuf);
        Text(d2, g_f.body, ImVec2(q.x + 12, q.y + 8), U(H(kTextHi)), "Source");
        Text(d2, g_f.small, ImVec2(q.x + 12, q.y + 24), U(H(kTextDim)), hintBuf);
        Segmented("##rsource", s.retri.source, modes, 3, ImVec2(q.x + w2 - 12 - segW, q.y + 11), segW);
        ImGui::SetCursorScreenPos(q);
        ImGui::Dummy(ImVec2(w2, kSegRowH + 10.0f));
        if (s.retri.source == retri::kSourceCustom) {
            q = ImGui::GetCursorScreenPos();
            d2->AddRectFilled(q, ImVec2(q.x + w2, q.y + kSliderH * 2), UB(H(kCardBg)), 8.0f);
            d2->AddRect(q, ImVec2(q.x + w2, q.y + kSliderH * 2), U(H(kBorder)), 8.0f);
            SliderRow("##rcbase", "Damage at hero level 1", s.retri.customBase, 0.0f, 3000.0f, 5.0f, "%.0f", true);
            SliderRow("##rcper", "Added per level (0 = fixed)", s.retri.customPerLevel, 0.0f, 300.0f, 1.0f, "%.0f", false);
            ImGui::Dummy(ImVec2(0, 10));
        }
    }
    GroupTitle(Icon::Sliders, "Cast settings", "Margin and range");
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x, h = kSliderH * 3;
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), UB(H(kCardBg)), 8.0f);
    dl->AddRect(p, ImVec2(p.x + w, p.y + h), U(H(kBorder)), 8.0f);
    SliderRow("##rmargin", "Safety margin (HP)", s.retri.margin, 0.0f, 300.0f, 5.0f, "%.0f", true);
    SliderRow("##rrange", "Creep cast range", s.retri.range, 1.0f, 15.0f, 0.1f, "%.1f", true);
    SliderRow("##rbrange", "Lord / Turtle cast range", s.retri.bossRange, 1.0f, 15.0f, 0.1f, "%.1f", false);
    ImGui::Dummy(ImVec2(0, 10));
    {
        const esp::Vec3 me = c.f.local.pos;
        std::string status = "Safety margin: casts when target HP <= damage - margin.\n";
        bool any = false;
        for (const auto& m : c.f.monsters) {
            if (m.kind != esp::MonsterKind::Lord && m.kind != esp::MonsterKind::Turtle) continue;
            status += retri::ExplainBoss(s.retri, retri::EffectiveDamage(s.retri, c.f.retriDamage, c.f.myLevel), me, m) + "\n";
            any = true;
        }
        if (!any) status += "Lord / Turtle: none read right now (needs a match with this switch on)\n";
        char b[320];
        std::snprintf(b, sizeof b, "%s\nlevel %d, using %.0f (%s), button %d %s\nspell %d %s", c.d.retriState.c_str(), c.f.myLevel, retri::EffectiveDamage(s.retri, c.f.retriDamage, c.f.myLevel),
                      s.retri.source == retri::kSourceTable ? "formula" : (s.retri.source == retri::kSourceButton ? "button" : "custom"), c.f.retriDamage, c.f.retriWhy.c_str(),
                      c.f.mySummonSkillId, c.f.mySummonName.c_str());
        status += b;
        const ImVec2 sp = ImGui::GetCursorScreenPos();
        const float wrapW = std::max(80.0f, w - 24.0f);
        const float th = g_f.mono->CalcTextSizeA(FS(g_f.mono), FLT_MAX, wrapW, status.c_str()).y;
        const float ch = th + 32.0f;
        dl->AddRectFilled(sp, ImVec2(sp.x + w, sp.y + ch), UB(H(kSubBg)), 8.0f);
        dl->AddRect(sp, ImVec2(sp.x + w, sp.y + ch), U(H(kDivider)), 8.0f);
        TextTracked(dl, g_f.mono, ImVec2(sp.x + 12, sp.y + 8), U(AMix(0.75f, White())), "RETRIBUTION STATUS", 1.0f);
        dl->AddText(g_f.mono, FS(g_f.mono), ImVec2(sp.x + 12, sp.y + 24), U(H(kTextDim)), status.c_str(), nullptr, wrapW);
        ImGui::Dummy(ImVec2(w, ch + 10.0f));
    }
}

// A full-width button drawn like the other menu buttons.
bool WideButton(const char* id, const char* label) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    const bool clicked = Tapped(Btn(id, ImVec2(w, 34)));
    const bool held = ImGui::IsItemActive();
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + 34), UB(held ? H(0x182135) : H(0x111726)), 8.0f);
    dl->AddRect(p, ImVec2(p.x + w, p.y + 34), U(g_accent, 0.50f), 8.0f);
    TextCenter(dl, g_f.body, ImVec2(p.x + w * 0.5f, p.y + 17), U(H(kTextHi)), label);
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, 42));
    return clicked;
}

void InfoCard(const std::string& title, const std::string& text) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    const float th = g_f.mono->CalcTextSizeA(FS(g_f.mono), FLT_MAX, w - 24, text.c_str()).y;
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + th + 32), UB(H(kCardBg)), 8.0f);
    dl->AddRect(p, ImVec2(p.x + w, p.y + th + 32), U(H(kBorder)), 8.0f);
    Text(dl, g_f.body, ImVec2(p.x + 12, p.y + 7), U(H(kTextHi)), title.c_str());
    dl->AddText(g_f.mono, FS(g_f.mono), ImVec2(p.x + 12, p.y + 24), U(H(kTextMid)), text.c_str(), nullptr, w - 24);
    ImGui::Dummy(ImVec2(w, th + 40));
}

void LicenseSection(Ctx& c) {
    GroupTitle(Icon::Shield, "License", "Your key on this device");
    InfoCard(c.st.licenseTimeLeft.empty() ? std::string("Active") : c.st.licenseTimeLeft, c.st.licenseStatus + "\nDevice " + c.st.deviceId);
    if (WideButton("##liclogout", "Log out")) c.st.logout = true;
}

void PageInterface(Ctx& c) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    Settings& s = c.s;
    GroupTitle(Icon::Interface, "Interface settings", "Customize the panel and ESP style");
    {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float w = ImGui::GetContentRegionAvail().x, h = kSegRowH + kSliderH + kSliderH + kRowH;
        dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), UB(H(kCardBg)), 8.0f);
        dl->AddRect(p, ImVec2(p.x + w, p.y + h), U(H(kBorder)), 8.0f);
        const float segW = std::min(156.0f, w * 0.46f);
        const float posMaxW = std::max(40.0f, w - segW - 32.0f);
        // position source
        char posDesc[64];
        Ellipsize(g_f.small, "Pick the one that tracks", posMaxW, posDesc, sizeof posDesc);
        Text(dl, g_f.body, ImVec2(p.x + 14, p.y + 8), U(H(kTextHi)), "Position source");
        Text(dl, g_f.small, ImVec2(p.x + 14, p.y + 24), U(H(kTextDim)), posDesc);
        static const char* const posLabels[] = {"A", "B"};
        Segmented("##possrc", s.posSource, posLabels, 2, ImVec2(p.x + w - 12 - segW, p.y + 11), segW);
        dl->AddLine(ImVec2(p.x + 10, p.y + kSegRowH), ImVec2(p.x + w - 10, p.y + kSegRowH), UB(H(kDivider)));
        // opacity
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + kSegRowH));
        SliderRow("##opacity", "GUI opacity", s.guiOpacity, 40.0f, 100.0f, 1.0f, "%.0f %%", true);
        // menu size 1 (small) .. 5 (big)
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + kSegRowH + kSliderH));
        {
            float lvl = static_cast<float>(c.st.pendingSize ? c.st.pendingSize : s.uiSize);
            SliderRow("##uisize", "Menu size", lvl, 1.0f, 5.0f, 1.0f, "%.0f / 5", true);
            if (g_sliderHeld) c.st.pendingSize = static_cast<int>(lvl + 0.5f);
            else if (c.st.pendingSize) { s.uiSize = c.st.pendingSize; c.st.pendingSize = 0; }
        }
        // launcher row
        const float ry = p.y + kSegRowH + kSliderH * 2;
        const ImVec2 ks = TextSize(g_f.mono, "R SHIELD");
        const ImVec2 ka(p.x + w - 12 - ks.x - 14, ry + 10), kb(p.x + w - 12, ry + 10 + ks.y + 8);
        char launchDesc[64];
        Ellipsize(g_f.small, "Tap the R shield, drag it to move", std::max(40.0f, ka.x - (p.x + 14) - 8.0f), launchDesc, sizeof launchDesc);
        Text(dl, g_f.body, ImVec2(p.x + 14, ry + 6), U(H(kTextHi)), "Menu launcher");
        Text(dl, g_f.small, ImVec2(p.x + 14, ry + 22), U(H(kTextDim)), launchDesc);
        dl->AddRectFilled(ka, kb, UB(H(0x13192A)), 4.0f);
        dl->AddRect(ka, kb, U(H(kBorder)), 4.0f);
        Text(dl, g_f.mono, ImVec2(ka.x + 7, ka.y + 4), U(AMix(0.70f, White())), "R SHIELD");
        ImGui::SetCursorScreenPos(p);
        ImGui::Dummy(ImVec2(w, h + 10));
    }
    GroupTitle(Icon::Sliders, "Profiles", "3 saved setups you can switch between");
    {
        State& st = c.st;
        const ImVec2 p0 = ImGui::GetCursorScreenPos();
        constexpr float kRow = 38.0f;
        const float w = ImGui::GetContentRegionAvail().x;
        dl->AddRectFilled(p0, ImVec2(p0.x + w, p0.y + kRow * 3), UB(H(kCardBg)), 8.0f);
        dl->AddRect(p0, ImVec2(p0.x + w, p0.y + kRow * 3), U(H(kBorder)), 8.0f);
        for (int i = 0; i < 3; ++i) {
            const float ry = p0.y + kRow * i;
            const bool exists = (st.profileExists & (1 << i)) != 0;
            char label[24];
            std::snprintf(label, sizeof label, "Profile %d", i + 1);
            Text(dl, g_f.body, ImVec2(p0.x + 14, ry + 11), U(H(kTextHi)), label);
            const char* stTxt = exists ? "saved" : "empty";
            const ImVec2 ls = TextSize(g_f.body, label), ss = TextSize(g_f.mono, stTxt);
            const float px = p0.x + 14 + ls.x + 8.0f;
            const ImVec4 stCol = exists ? H(0x52F2B8) : H(kTextDim);
            const ImVec2 sa(px, ry + 10.5f), sb(px + ss.x + 10.0f, ry + 10.5f + ss.y + 5.0f);
            dl->AddRectFilled(sa, sb, U(stCol, exists ? 0.14f : 0.10f), 4.0f);
            dl->AddRect(sa, sb, U(stCol, exists ? 0.36f : 0.22f), 4.0f);
            TextCenter(dl, g_f.mono, ImVec2((sa.x + sb.x) * 0.5f, (sa.y + sb.y) * 0.5f), U(stCol), stTxt);
            const bool flashed = st.profileFlash[i] > 0;
            const float bw = flashed ? 60.0f : 50.0f;
            float bx = p0.x + w - 12;
            if (PillButton(("##pload" + std::to_string(i)).c_str(), "Load", ImVec2(bx - 48, ry + 7), ImVec2(48, 24), false) && exists)
                ui::LoadFile(s, st.profilePaths[i]);
            bx -= 48 + 6;
            if (PillButton(("##psave" + std::to_string(i)).c_str(), flashed ? "Saved" : "Save", ImVec2(bx - bw, ry + 7), ImVec2(bw, 24), true)) {
                Sanitize(s);
                if (!st.profilePaths[i].empty() && SaveFile(s, st.profilePaths[i])) { st.profileFlash[i] = 1.4f; st.profileExists |= (1 << i); }
            }
            if (i < 2) dl->AddLine(ImVec2(p0.x + 10, ry + kRow), ImVec2(p0.x + w - 10, ry + kRow), UB(H(kDivider)));
        }
        ImGui::SetCursorScreenPos(p0);
        ImGui::Dummy(ImVec2(w, kRow * 3 + 10));
    }
    GroupTitle(Icon::Sliders, "Performance", "For older phones");
    {
        const ToggleDef perf[] = {{"##lowfps", "Performance mode", "Overlay at 30 FPS: less work, ESP moves less smoothly", &s.lowOverlayFps, nullptr}};
        ToggleCard(perf, 1);
    }
    // Streaming
    GroupTitle(Icon::Eye, "Streaming", "Keep this overlay out of captures");
    {
        const ToggleDef stream[] = {
            {"##sproof", "Streamproof", "Hide menu and ESP from screen recording and screenshots", &s.streamproof, "BETA"},
        };
        ToggleCard(stream, 1);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float w = ImGui::GetContentRegionAvail().x;
        const float wrapW = std::max(80.0f, w - 22.0f);
        char sb[160], hb[260];
        std::snprintf(sb, sizeof sb, "streamproof: %s", c.d.streamStatus.empty() ? "off" : c.d.streamStatus.c_str());
        std::snprintf(hb, sizeof hb, "stealth: %s", c.d.hideStatus.empty() ? "not started" : c.d.hideStatus.c_str());
        const float sh = g_f.mono->CalcTextSizeA(FS(g_f.mono), FLT_MAX, wrapW, sb).y;
        const float hh = g_f.mono->CalcTextSizeA(FS(g_f.mono), FLT_MAX, wrapW, hb).y;
        const float boxH = sh + hh + 16.0f;
        const ImVec2 bp(p.x, p.y - 4.0f);
        dl->AddRectFilled(bp, ImVec2(bp.x + w, bp.y + boxH), UB(H(kSubBg)), 7.0f);
        dl->AddRect(bp, ImVec2(bp.x + w, bp.y + boxH), U(H(kDivider)), 7.0f);
        dl->AddText(g_f.mono, FS(g_f.mono), ImVec2(bp.x + 11, bp.y + 6), U(H(kTextDim)), sb, nullptr, wrapW);
        dl->AddText(g_f.mono, FS(g_f.mono), ImVec2(bp.x + 11, bp.y + 10 + sh), U(H(kTextDim)), hb, nullptr, wrapW);
        ImGui::Dummy(ImVec2(w, boxH + 6.0f));
    }
    LicenseSection(c);
    ImGui::Dummy(ImVec2(0, 6));
}

// ------------------------------------------------------------------------------------------------
// Live preview card (simulated scene that reflects the current settings)
// ------------------------------------------------------------------------------------------------
void DrawPreview(ImDrawList* dl, ImVec2 p, float w, float h, const Settings& s) {
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), UB(H(kCardBg)), 8.0f);
    dl->AddRect(p, ImVec2(p.x + w, p.y + h), U(H(kBorder)), 8.0f);
    const float bar = 26.0f;
    TextTracked(dl, g_f.mono, ImVec2(p.x + 9, p.y + 8), U(H(kTextDim)), "PREVIEW", 1.1f);
    {
        const ImVec2 ts = TextSize(g_f.mono, "LIVE");
        const ImVec2 a(p.x + w - 9 - ts.x - 10, p.y + 5), b(p.x + w - 9, p.y + 5 + ts.y + 6);
        dl->AddRectFilled(a, b, U(g_accent, 0.12f), 3.0f);
        dl->AddRect(a, b, U(g_accent, 0.32f), 3.0f);
        Text(dl, g_f.mono, ImVec2(a.x + 5, a.y + 3), U(AMix(0.85f, White())), "LIVE");
    }
    dl->AddLine(ImVec2(p.x + 1, p.y + bar), ImVec2(p.x + w - 1, p.y + bar), UB(H(kDivider)));
    dl->AddLine(ImVec2(p.x + 1, p.y + h - bar), ImVec2(p.x + w - 1, p.y + h - bar), UB(H(kDivider)));
    const ImVec2 sa(p.x + 1, p.y + bar + 1), sb(p.x + w - 1, p.y + h - bar - 1);
    const float sw = sb.x - sa.x, sh = sb.y - sa.y;
    dl->PushClipRect(sa, sb, true);
    dl->AddRectFilled(sa, sb, UB(H(0x090D16)));
    const ImVec2 mid((sa.x + sb.x) * 0.5f, (sa.y + sb.y) * 0.5f);
    for (int i = 0; i < 4; ++i) dl->AddCircleFilled(mid, sw * (0.58f - 0.12f * i), UB(H(0x162238), 0.18f));
    // sliding grid
    const float gs = 20.0f, off = std::fmod(static_cast<float>(g_now) * 5.0f, gs);
    for (float x = sa.x - gs + off; x < sb.x; x += gs) dl->AddLine(ImVec2(x, sa.y), ImVec2(x, sb.y), U(g_accent, 0.07f));
    for (float y = sa.y - gs + off; y < sb.y; y += gs) dl->AddLine(ImVec2(sa.x, y), ImVec2(sb.x, y), U(g_accent, 0.07f));

    const float sc = std::min(1.0f, (sh - 56.0f) / 168.0f);
    const float tw = 92 * sc, th = 168 * sc;
    const ImVec2 tp(mid.x - tw * 0.5f, mid.y - th * 0.5f + 7.0f);
    // target figure
    dl->AddCircleFilled(ImVec2(mid.x, tp.y + 38 * sc), 12.5f * sc, U(H(0x625F75), 0.7f));
    dl->AddRectFilled(ImVec2(mid.x - 19 * sc, tp.y + 50 * sc), ImVec2(mid.x + 19 * sc, tp.y + 116 * sc), U(H(0x4B4959), 0.75f), 14.0f * sc);
    dl->AddRectFilled(ImVec2(mid.x - 19 * sc, tp.y + 112 * sc), ImVec2(mid.x - 4 * sc, tp.y + 158 * sc), U(H(0x3B3949), 0.75f), 3.0f);
    dl->AddRectFilled(ImVec2(mid.x + 4 * sc, tp.y + 112 * sc), ImVec2(mid.x + 19 * sc, tp.y + 158 * sc), U(H(0x3B3949), 0.75f), 3.0f);

    const ImVec4 boxV = s.rainbowBox ? Hsv(static_cast<float>(g_now / 2.6), 0.65f, 1.0f) : FromRgb(s.boxColor);
    const ImVec4 lineV = s.rainbowLine ? Hsv(static_cast<float>(g_now / 2.6), 0.65f, 1.0f) : FromRgb(s.lineColor);
    const esp::Box eb{tp.x + 10 * sc, tp.y + 20 * sc, tp.x + tw - 10 * sc, tp.y + th - 4 * sc};
    // my own hero (left): box + health tick; the snapline starts under that box and ends under the enemy box
    const float myX = sa.x + sw * 0.20f, myTop = mid.y + 4.0f * sc, myH = 44.0f * sc, myBottom = myTop + myH;
    const esp::Box myBox{myX - 12.0f * sc, myTop, myX + 12.0f * sc, myBottom};
    dl->AddRectFilled(ImVec2(myX - 6.0f * sc, myTop + 6.0f * sc), ImVec2(myX + 6.0f * sc, myBottom - 4.0f * sc), U(H(0x4B4959), 0.7f), 4.0f);
    if (s.boxes && s.selfBox) {
        DrawEspBox(dl, myBox, EspColor(s, C_Ally, g_alpha), s.boxStyle, std::max(1.0f, s.lineThickness * 0.8f));
        if (s.health) dl->AddRectFilled(ImVec2(myBox.x0 - 5, myBox.y0 + myH * 0.2f), ImVec2(myBox.x0 - 3, myBox.y1), s.healthByHp ? U(H(0x4FD58E)) : EspColor(s, C_Health, g_alpha));
        if (s.names) DrawEspName(dl, ImVec2(myX, myBox.y0), "YOU", "", EspColor(s, C_Ally), EspColor(s, C_Name), EspColor(s, C_Distance));
    }
    if (s.snaplines) {
        const ImVec2 foot(mid.x, eb.y1), from(myX, myBottom);
        dl->AddLine(from, foot, U(lineV, 0.22f), s.snaplineThickness + 3.0f);
        dl->AddLine(from, foot, U(lineV), s.snaplineThickness);
    }
    if (s.boxes) {
        const float a = g_alpha;
        // DrawEspBox uses raw colours, so apply the fade here
        DrawEspBox(dl, eb, ImGui::ColorConvertFloat4ToU32(ImVec4(boxV.x, boxV.y, boxV.z, a)), s.boxStyle, s.lineThickness);
    }
    if (s.names) DrawEspName(dl, ImVec2(mid.x, eb.y0), "ENEMY_05", s.distance ? "42" : "", ImGui::ColorConvertFloat4ToU32(ImVec4(boxV.x, boxV.y, boxV.z, 1.0f)), EspColor(s, C_Name), EspColor(s, C_Distance));
    if (s.counterBelowBox) {
        constexpr int n = 5;
        const float r = std::max(4.5f, 6.5f * sc), gap = 3.0f * sc;
        const float rowW = n * (r * 2.0f) + (n - 1) * gap;
        float x = mid.x - rowW * 0.5f + r;
        const float cy = eb.y1 + 4.0f + r;
        const ImVec4 ringCol = s.counterShowItems ? H(0x78F0B4) : g_accent;
        for (int i = 0; i < n; ++i) {
            dl->AddCircleFilled(ImVec2(x, cy), r, U(H(0x2A2738), 0.9f));
            dl->AddCircle(ImVec2(x, cy), r, U(ringCol, 0.7f));
            x += r * 2.0f + gap;
        }
    }
    if (s.health) {
        const float bx = eb.x0 - 7, bh = eb.y1 - eb.y0;
        dl->AddRectFilled(ImVec2(bx - 1, eb.y0 - 1), ImVec2(bx + 4, eb.y1 + 1), U(H(0x000000), 0.65f));
        dl->AddRectFilled(ImVec2(bx, eb.y1 - bh * 0.73f), ImVec2(bx + 3, eb.y1), s.healthByHp ? U(H(0x4FD58E)) : EspColor(s, C_Health, g_alpha));
    }
    if (s.cooldowns) {
        const float t = std::fmod(static_cast<float>(g_now), 9.0f);
        std::vector<esp::SkillToken> tok(3);
        for (int i = 0; i < 3; ++i) tok[i].slot = i + 1;
        tok[0].remaining = static_cast<uint32_t>(std::max(0.0f, 9.0f - t) * 1000.0f);
        tok[1].remaining = static_cast<uint32_t>(std::max(0.0f, 5.0f - std::fmod(t, 6.0f)) * 1000.0f);
        for (auto& k : tok) k.ready = k.remaining == 0;
        DrawEspSkills(dl, ImVec2(s.cooldownsLeft ? eb.x0 - 12.0f : eb.x1 + 8.0f, eb.y0), s.cooldownsLeft, tok, "Flicker Ready", true, EspColor(s, C_SkillReady), EspColor(s, C_SkillCooldown));
    }
    if (s.creeps) {
        const float kx = sa.x + sw * 0.17f, ky = sa.y + sh * 0.30f;
        const esp::Box cb{kx - 11.0f, ky - 9.0f, kx + 11.0f, ky + 9.0f};
        DrawEspBox(dl, cb, EspColor(s, C_CampNeutral, g_alpha), s.boxStyle, 1.2f);
        dl->AddRectFilled(ImVec2(cb.x0 - 5, cb.y0 + 5), ImVec2(cb.x0 - 3, cb.y1), U(H(0x4FD58E)));
        DrawEspName(dl, ImVec2(kx, cb.y0), "Creep", "64%", EspColor(s, C_CampNeutral));
    }
    if (s.bosses) {
        const esp::Vec2 at{sb.x - 14.0f, sa.y + sh * 0.09f}, dir{1.0f, 0.0f};
        DrawEdgeMarker(dl, at, dir, "LORD", "82%  95", EspColor(s, C_Lord));
    }
    if (s.droneView) {
        const float rx = std::min(sw * 0.46f, 95.0f), ry = rx * 0.47f;
        ImVec2 pts[48];
        for (int i = 0; i < 48; ++i) { const float a = i / 48.0f * 2 * kPi; pts[i] = ImVec2(mid.x + std::cos(a) * rx, mid.y + std::sin(a) * ry); }
        dl->AddPolyline(pts, 48, U(H(0x65E5FF), 0.33f), ImDrawFlags_Closed, 1.2f);
        for (int i = 0; i < 4; ++i) {
            const float a = static_cast<float>(g_now) * 1.05f + i * 1.7f;
            const ImVec2 q(mid.x + std::cos(a) * rx, mid.y + std::sin(a) * ry);
            dl->AddCircleFilled(q, 6.0f, U(H(0x65E5FF), 0.18f));
            dl->AddCircleFilled(q, 2.4f, U(H(0x65E5FF)));
        }
    }
    dl->AddLine(ImVec2(mid.x - 5, mid.y), ImVec2(mid.x + 5, mid.y), U(White(), 0.22f));
    dl->AddLine(ImVec2(mid.x, mid.y - 5), ImVec2(mid.x, mid.y + 5), U(White(), 0.22f));
    dl->PopClipRect();
    // bottom bar
    const float pulse = 0.65f + 0.35f * std::sin(static_cast<float>(g_now) * 3.4f);
    dl->AddCircleFilled(ImVec2(p.x + 14, p.y + h - bar * 0.5f), 3.0f + pulse, U(H(0x65E5FF), 0.25f));
    dl->AddCircleFilled(ImVec2(p.x + 14, p.y + h - bar * 0.5f), 2.5f, U(H(0x65E5FF), pulse));
    Text(dl, g_f.mono, ImVec2(p.x + 24, p.y + h - bar * 0.5f - 6), U(H(0x777285)), "Rendering");
    char fps[24];
    std::snprintf(fps, sizeof fps, "%.0f FPS", ImGui::GetIO().Framerate);
    TextRight(dl, g_f.mono, p.x + w - 10, p.y + h - bar * 0.5f - 6, U(H(0x8A8498)), fps);
}

// ------------------------------------------------------------------------------------------------
// Launcher button (compact 44x44 geometric R-shield)
// ------------------------------------------------------------------------------------------------
void DrawLauncher(Settings&, State& st, float viewW, float viewH, std::vector<Rect>& hit) {
    const float a = 1.0f - EaseOut(st.openT);
    if (a < 0.01f) { st.launcherDragging = false; return; }
    constexpr float S = 48.0f;
    if (st.launcherX < 0) { st.launcherX = std::min(viewW * 0.30f, viewW - S - 8.0f); st.launcherY = 8.0f; }
    st.launcherX = Clamp(st.launcherX, 4.0f, std::max(4.0f, viewW - S - 4.0f));
    st.launcherY = Clamp(st.launcherY, 4.0f, std::max(4.0f, viewH - S - 4.0f));
    ImGui::SetNextWindowPos(ImVec2(st.launcherX, st.launcherY));
    ImGui::SetNextWindowSize(ImVec2(S + 8.0f, S + 8.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##rez_launcher", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoNav);
    const float saveA = g_alpha;
    g_alpha *= a;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetWindowPos(), c(p.x + S * 0.5f + 4.0f, p.y + S * 0.5f + 4.0f);
    ImGui::SetCursorScreenPos(ImVec2(p.x + 4.0f, p.y + 4.0f));
    Btn("##launch", ImVec2(S, S));
    const bool act = ImGui::IsItemActive();
    if (act && ImGui::IsMouseDragging(0, 8.0f)) {
        st.launcherDragging = true;
        st.launcherX = Clamp(st.launcherX + ImGui::GetIO().MouseDelta.x, 4.0f, std::max(4.0f, viewW - S - 4.0f));
        st.launcherY = Clamp(st.launcherY + ImGui::GetIO().MouseDelta.y, 4.0f, std::max(4.0f, viewH - S - 4.0f));
    }
    if (ImGui::IsItemDeactivated()) {
        if (!st.launcherDragging && ImGui::GetIO().MouseDragMaxDistanceSqr[0] < 64.0f) st.open = true;
        st.launcherDragging = false;
    }
    const float press = Smooth(ImGui::GetItemID(), act ? 1.0f : 0.0f, 22.0f);
    const float r = (S * 0.5f) * (1.0f - 0.07f * press);
    // iOS 27 AssistiveTouch smoked glass orb + accent glow + crosshair glyph
    dl->AddCircleFilled(c, r + 4.0f, U(g_accent, 0.25f), 32);
    dl->AddCircleFilled(c, r, U(H(0x121826), 0.95f), 32);
    dl->AddCircle(c, r, U(White(), 0.30f), 32, 1.5f);
    dl->AddCircleFilled(c, r * 0.64f, U(White(), 0.13f), 28);
    dl->AddCircle(c, r * 0.64f, U(White(), 0.26f), 28, 1.0f);
    dl->AddCircle(c, 6.5f, U(White(), 0.92f), 20, 1.6f);
    dl->AddLine(ImVec2(c.x, c.y - 10.5f), ImVec2(c.x, c.y - 7.0f), U(White(), 0.92f), 1.6f);
    dl->AddLine(ImVec2(c.x, c.y + 7.0f),  ImVec2(c.x, c.y + 10.5f), U(White(), 0.92f), 1.6f);
    dl->AddLine(ImVec2(c.x - 10.5f, c.y), ImVec2(c.x - 7.0f, c.y), U(White(), 0.92f), 1.6f);
    dl->AddLine(ImVec2(c.x + 7.0f, c.y),  ImVec2(c.x + 10.5f, c.y), U(White(), 0.92f), 1.6f);
    dl->AddCircleFilled(c, 1.8f, U(g_accent, 1.0f), 10);
    g_alpha = saveA;
    hit.push_back(Rect{p.x + 4.0f, p.y + 4.0f, S, S});
    ImGui::End();
    ImGui::PopStyleVar(2);
}

// ------------------------------------------------------------------------------------------------
// Touch scrolling of the settings pane (ImGui has none): drag on empty space, with inertia.
// ------------------------------------------------------------------------------------------------
void TouchScrollBegin(State& st) {
    g_itemActive = false;
    if (st.scrollReset) { ImGui::SetScrollY(0.0f); st.scrollReset = false; st.scrollVel = 0; }
    if (ImGui::IsMouseClicked(0) && ImGui::IsWindowHovered()) { st.scrollDrag = true; st.scrollVel = 0; }
}
void TouchScrollEnd(State& st) {
    ImGuiIO& io = ImGui::GetIO();
    if (st.scrollDrag && g_itemActive) st.scrollDrag = false;  // the press started on a control
    if (st.scrollDrag && ImGui::IsMouseDown(0)) {
        if (ImGui::IsMouseDragging(0, 5.0f)) {
            ImGui::SetScrollY(ImGui::GetScrollY() - io.MouseDelta.y);
            st.scrollVel = st.scrollVel * 0.6f + (-io.MouseDelta.y / std::max(g_dt, 1e-3f)) * 0.4f;
        }
        return;
    }
    st.scrollDrag = false;
    if (std::fabs(st.scrollVel) > 12.0f) {
        ImGui::SetScrollY(ImGui::GetScrollY() + st.scrollVel * g_dt);
        st.scrollVel *= std::exp(-5.0f * g_dt);
    } else {
        st.scrollVel = 0;
    }
}

// ------------------------------------------------------------------------------------------------
// Main window (Modern Top-Bar + Obsidian/Cyan + Compact)
// ------------------------------------------------------------------------------------------------
struct StatusStyle { const char* text; uint32_t color; };
StatusStyle StatusLook(game::Status s) {
    switch (s) {
        case game::Status::Ready: return {"READY", 0x38E8FF};
        case game::Status::WaitingForBattle: return {"WAITING", 0xFFD05E};
        case game::Status::BuildMismatch: return {"MISMATCH", 0xFF5D8F};
        case game::Status::ModuleMissing: return {"NO MODULE", 0xFF5D8F};
        default: return {"STARTING", 0x7A8BA6};
    }
}

void DrawWindow(Settings& s, State& st, const game::Frame& f, const Diag& d, float viewW, float viewH, std::vector<Rect>& hit) {
    const float e = EaseOut(st.openT);
    const float W = std::min(viewW - 14.0f, 720.0f), Hh = std::min(viewH - 14.0f, 384.0f);
    const bool narrow = W < 470.0f;
    const float sidebarW = narrow ? 96.0f : 136.0f;
    const bool showPreview = st.licensed && W >= 640.0f && (st.page == Page::Visuals || st.page == Page::Colors);
    const float headerH = 50.0f;
    const float rad = 22.0f;
    if (st.menuX < 0) { st.menuX = std::floor((viewW - W) * 0.5f); st.menuY = std::floor((viewH - Hh) * 0.5f); }
    st.menuX = Clamp(st.menuX, 0.0f, std::max(0.0f, viewW - W));
    st.menuY = Clamp(st.menuY, 0.0f, std::max(0.0f, viewH - Hh));
    const float x = st.menuX, y = st.menuY + (1.0f - e) * 14.0f;

    g_alpha = e;
    ImGui::SetNextWindowPos(ImVec2(x, y));
    ImGui::SetNextWindowSize(ImVec2(W, Hh));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##rez", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNav);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p0 = ImGui::GetWindowPos();
    const ImVec2 wMax(p0.x + W, p0.y + Hh);
    hit.push_back(Rect{p0.x, p0.y, W, Hh});

    // Reserve right header buttons so drag handle never steals taps.
    const bool saved = st.savedFlash > 0;
    const float saveW = 52.0f;
    const float sizeW = 38.0f;
    const float resetW = narrow ? 0.0f : 46.0f;
    const float rightBtnsW = 36.0f + sizeW + saveW + (narrow ? 24.0f : resetW + 30.0f);
    ImGui::SetCursorScreenPos(p0);
    Btn("##drag", ImVec2(std::max(40.0f, W - rightBtnsW), headerH));
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(0, 4.0f)) {
        st.menuX = Clamp(st.menuX + ImGui::GetIO().MouseDelta.x, 0.0f, std::max(0.0f, viewW - W));
        st.menuY = Clamp(st.menuY + ImGui::GetIO().MouseDelta.y, 0.0f, std::max(0.0f, viewH - Hh));
    }

    // ---- 1) iOS 27 Liquid Glass Surface + Soft Accent Glow + Top Specular + Shimmer ----------
    DrawSoftGlow(dl, p0, wMax, rad, g_accent, 11.0f, 4);
    dl->AddRectFilled(p0, wMax, UB(H(0x0E1320), 0.96f), rad);
    dl->PushClipRect(p0, wMax, true);
    dl->AddRectFilledMultiColor(
        p0, ImVec2(wMax.x, p0.y + 110.0f),
        UB(H(0x293552), 0.36f), UB(H(0x1C263D), 0.18f),
        UB(H(0x0D121F), 0.0f),  UB(H(0x0D121F), 0.0f));
    // Diagonal Liquid Glass Shimmer reflection
    {
        const float cycle = std::fmod(static_cast<float>(g_now) * 0.14f, 1.0f);
        if (cycle < 0.45f) {
            const float stT = cycle / 0.45f;
            const float sx = (p0.x - 160.0f) + (W + 320.0f) * stT;
            ImVec2 q[4] = {
                ImVec2(sx, p0.y), ImVec2(sx + 80.0f, p0.y),
                ImVec2(sx + 20.0f, wMax.y), ImVec2(sx - 60.0f, wMax.y)
            };
            dl->AddConvexPolyFilled(q, 4, U(White(), 0.05f * g_bg));
        }
    }
    dl->PopClipRect();
    dl->AddRect(p0, wMax, U(White(), 0.22f), rad, ImDrawFlags_RoundCornersAll, 1.15f);

    // ---- 2) Top Header Bar (Grabber + Animated Logo Pill + Status + S1-S5 + Save + Close) ----
    const float hdrY = p0.y + headerH;
    dl->AddLine(ImVec2(p0.x, hdrY), ImVec2(wMax.x, hdrY), U(White(), 0.10f), 1.0f);
    // Subtle iOS top grabber pill
    dl->AddRectFilled(ImVec2(p0.x + W * 0.5f - 18.0f, p0.y + 5.0f), ImVec2(p0.x + W * 0.5f + 18.0f, p0.y + 8.5f), U(White(), 0.24f), 2.0f);

    {
        const float hcy = p0.y + headerH * 0.5f + 1.0f;
        // Animated Rez Glass Logo Capsule
        const ImVec2 lMin(p0.x + 12.0f, hcy - 15.0f);
        const float lW = narrow ? 102.0f : 148.0f;
        const ImVec2 lMax(lMin.x + lW, hcy + 15.0f);
        dl->AddRectFilled(lMin, lMax, U(White(), 0.07f), 15.0f);
        dl->AddRect(lMin, lMax, U(White(), 0.16f), 15.0f);
        const ImVec2 orbC(lMin.x + 16.0f, hcy);
        dl->AddCircleFilled(orbC, 11.0f, U(g_accent, 0.90f), 24);
        const float orbitA = static_cast<float>(g_now) * 1.4f;
        dl->PathArcTo(orbC, 12.5f, orbitA, orbitA + 1.8f, 16);
        dl->PathStroke(U(White(), 0.85f), 0, 1.4f);
        dl->AddCircle(orbC, 4.2f, U(White(), 0.92f), 16, 1.5f);
        dl->AddCircleFilled(ImVec2(orbC.x + 7.5f, orbC.y + 7.5f), 3.0f, U(H(0x34D399)), 12);
        Text(dl, g_f.body, ImVec2(lMin.x + 33.0f, lMin.y + 3.0f), U(White(), 0.96f), "REZ");
        Text(dl, g_f.mono, ImVec2(lMin.x + 62.0f, lMin.y + 5.0f), U(H(0x34D399)), "VIP");
        if (!narrow) Text(dl, g_f.mono, ImVec2(lMin.x + 33.0f, lMin.y + 16.5f), U(White(), 0.52f), "MLBB iOS 27");

        // Live Game Status Pill
        if (!narrow) {
            const StatusStyle ss = StatusLook(f.status);
            const ImVec2 ts = TextSize(g_f.mono, ss.text);
            const float sx = lMax.x + 8.0f;
            const ImVec2 sa(sx, hcy - 11.0f), sb(sx + ts.x + 22.0f, hcy + 11.0f);
            const ImVec4 sc = H(ss.color);
            dl->AddRectFilled(sa, sb, U(sc, 0.12f), 11.0f);
            dl->AddRect(sa, sb, U(sc, 0.34f), 11.0f);
            const float pu = 0.55f + 0.45f * std::sin(static_cast<float>(g_now) * 3.5f);
            dl->AddCircleFilled(ImVec2(sa.x + 8.5f, hcy), 2.5f, U(sc, 0.55f + 0.45f * pu));
            Text(dl, g_f.mono, ImVec2(sa.x + 15.0f, hcy - ts.y * 0.5f), U(sc), ss.text);
        }

        // Right Controls: Close X, Quick S1..S5 Cycler, Save, Reset
        const ImVec2 cc(wMax.x - 22.0f, hcy);
        ImGui::SetCursorScreenPos(ImVec2(cc.x - 16.0f, cc.y - 16.0f));
        if (Tapped(Btn("##close", ImVec2(32.0f, 32.0f)))) st.open = false;
        const float ht = Smooth(ImGui::GetItemID(), ImGui::IsItemActive() ? 1.0f : 0.0f, 20.0f);
        dl->AddCircleFilled(cc, 13.5f, U(Mix(ImVec4(1, 1, 1, 0.12f), H(0xFF5D8F), 0.35f * ht)));
        dl->AddCircle(cc, 13.5f, U(Mix(ImVec4(1, 1, 1, 0.22f), H(0xFF5D8F), 0.60f * ht)));
        const ImU32 xc = U(Mix(White(), H(0xFF8AB5), ht), 0.92f);
        dl->AddLine(ImVec2(cc.x - 4.0f, cc.y - 4.0f), ImVec2(cc.x + 4.0f, cc.y + 4.0f), xc, 1.6f);
        dl->AddLine(ImVec2(cc.x + 4.0f, cc.y - 4.0f), ImVec2(cc.x - 4.0f, cc.y + 4.0f), xc, 1.6f);

        float bx = cc.x - 19.0f;
        char sizeLbl[8];
        std::snprintf(sizeLbl, sizeof sizeLbl, "S%d", Clamp(static_cast<float>(s.uiSize), 1.0f, 5.0f) < 1.5f ? 1 : (s.uiSize > 5 ? 5 : s.uiSize));
        if (PillButton("##qsize", sizeLbl, ImVec2(bx - sizeW, hcy - 12.0f), ImVec2(sizeW, 24.0f), false)) {
            s.uiSize = (s.uiSize % 5) + 1;
        }
        bx -= sizeW + 6.0f;
        if (PillButton("##save", saved ? "Saved" : "Save", ImVec2(bx - saveW, hcy - 12.0f), ImVec2(saveW, 24.0f), true)) {
            Sanitize(s);
            if (!st.presetPath.empty() && SaveFile(s, st.presetPath)) st.savedFlash = 1.4f;
            else st.savedFlash = 0.0f;
        }
        bx -= saveW + 6.0f;
        if (!narrow && PillButton("##reset", "Reset", ImVec2(bx - resetW, hcy - 12.0f), ImVec2(resetW, 24.0f), false)) {
            s = Settings{};
        }
    }

    // ---- 3) Always-Landscape Left Sidebar Navigation (Gliding Glowing Pill) ------------------
    dl->AddLine(ImVec2(p0.x + sidebarW, hdrY), ImVec2(p0.x + sidebarW, wMax.y), U(White(), 0.10f), 1.0f);
    {
        struct Nav { Page page; Icon icon; const char* name; };
        static const Nav navs[] = {
            {Page::Visuals, Icon::Visuals, "Visuals"},
            {Page::Hud, Icon::Eye, "HUD"},
            {Page::Auto, Icon::Shield, "Auto"},
            {Page::Colors, Icon::Colors, "Colors"},
            {Page::Scout, Icon::Scout, "Scout"},
            {Page::Interface, Icon::Interface, "Settings"},
        };
        constexpr int kNavN = static_cast<int>(sizeof(navs) / sizeof(navs[0]));
        const float tabX = p0.x + 8.0f;
        const float tabW = sidebarW - 16.0f;
        const float tabH = 34.0f;
        const float tabGap = 5.0f;
        const float tabStartY = hdrY + 10.0f;

        int activeIdx = 0;
        for (int i = 0; i < kNavN; ++i) if (navs[i].page == st.page) { activeIdx = i; break; }
        const float targetPillY = tabStartY + activeIdx * (tabH + tabGap);
        const float pillY = Smooth(ImGui::GetID("##sidebar_pill_y"), targetPillY, 17.0f);

        // Gliding Liquid Glass Active Pill
        const ImVec2 pillMin(tabX, pillY), pillMax(tabX + tabW, pillY + tabH);
        DrawSoftGlow(dl, pillMin, pillMax, tabH * 0.5f, g_accent, 6.0f, 3);
        dl->AddRectFilled(pillMin, pillMax, U(g_accent), tabH * 0.5f);
        dl->AddRect(pillMin, pillMax, U(White(), 0.42f), tabH * 0.5f);

        for (int i = 0; i < kNavN; ++i) {
            const Nav& n = navs[i];
            const ImVec2 bPos(tabX, tabStartY + i * (tabH + tabGap));
            const ImVec2 bMax(bPos.x + tabW, bPos.y + tabH);
            ImGui::SetCursorScreenPos(bPos);
            char nid[24];
            std::snprintf(nid, sizeof nid, "##nav%d", static_cast<int>(n.page));
            if (Tapped(Btn(nid, ImVec2(tabW, tabH))) && st.licensed && st.page != n.page) {
                st.page = n.page; st.pageT = 0; st.scrollVel = 0; st.scrollReset = true; st.expandedColor = -1;
            }
            const bool act = st.licensed && st.page == n.page;
            const float pr = Smooth(ImGui::GetItemID() ^ 0x51ED27u, ImGui::IsItemActive() ? 1.0f : 0.0f, 22.0f);
            if (!act && pr > 0.01f) dl->AddRectFilled(bPos, bMax, U(White(), 0.08f * pr), tabH * 0.5f);
            const ImU32 ic = act ? U(H(0x030712)) : U(White(), 0.76f);
            const float cy = bPos.y + tabH * 0.5f;
            DrawIcon(dl, n.icon, ImVec2(bPos.x + 15.0f, cy), 13.5f, ic);
            const ImVec2 ts = TextSize(g_f.small, n.name);
            Text(dl, g_f.small, ImVec2(bPos.x + 28.0f, cy - ts.y * 0.5f), ic, n.name);
        }

        // Sidebar Footer
        dl->AddLine(ImVec2(p0.x + 10.0f, wMax.y - 38.0f), ImVec2(p0.x + sidebarW - 10.0f, wMax.y - 38.0f), U(White(), 0.10f), 1.0f);
#ifdef REZ_TEST_NO_LICENSE
        Text(dl, g_f.mono, ImVec2(p0.x + 12.0f, wMax.y - 30.0f), U(H(0xFF6B6B)), "REZ v0.30 [TEST]");
#else
        Text(dl, g_f.mono, ImVec2(p0.x + 12.0f, wMax.y - 30.0f), U(White(), 0.72f), "REZ v0.30");
#endif
        Text(dl, g_f.mono, ImVec2(p0.x + 12.0f, wMax.y - 17.0f), U(White(), 0.42f), st.presetPath.empty() ? "Session" : "Liquid Glass");
    }

    // ---- 4) Right Scrollable Content Pane + Compact ESP Preview -----------------------------
    const float contentTop = hdrY + 1.0f;
    const float previewW = showPreview ? 186.0f : 0.0f;
    const float padX = 12.0f;
    const ImVec2 paneMin(p0.x + sidebarW + padX, contentTop + 8.0f);
    const ImVec2 paneSize(std::max(140.0f, W - sidebarW - padX * 2.0f - (showPreview ? previewW + 10.0f : 0.0f)),
                          std::max(80.0f, Hh - headerH - 16.0f));
    ImGui::SetCursorScreenPos(paneMin);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::BeginChild("##pane", paneSize, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNav);
    ImGui::PopStyleVar();
    {
        TouchScrollBegin(st);
        const float pe = EaseOut(st.pageT);
        const float saveA = g_alpha;
        g_alpha *= pe;
        ImGui::SetCursorPosY((1.0f - pe) * 12.0f);
        Ctx c{s, st, f, d};
        switch (st.page) {
            case Page::Visuals: PageVisuals(c); break;
            case Page::Colors: PageColors(c); break;
            case Page::Scout: PageScout(c); break;
            case Page::Interface: PageInterface(c); break;
            case Page::Hud: PageHud(c); break;
            case Page::Auto: PageAuto(c); break;
        }
        g_alpha = saveA;
        TouchScrollEnd(st);
        const float maxY = ImGui::GetScrollMaxY();
        if (maxY > 1.0f) {
            const ImVec2 wp = ImGui::GetWindowPos();
            const float trackH = paneSize.y - 6.0f, thumbH = std::max(20.0f, trackH * paneSize.y / (paneSize.y + maxY));
            const float ty = wp.y + 3.0f + (trackH - thumbH) * (ImGui::GetScrollY() / maxY);
            ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(wp.x + paneSize.x - 3.0f, ty), ImVec2(wp.x + paneSize.x - 0.5f, ty + thumbH), U(White(), 0.30f), 1.5f);
        }
    }
    ImGui::EndChild();
    if (st.pageT < 1.0f) st.pageT = std::min(1.0f, st.pageT + g_dt / 0.24f);

    if (showPreview) {
        const float pvH = std::min(Hh - headerH - 20.0f, 240.0f);
        DrawPreview(dl, ImVec2(wMax.x - padX - previewW, contentTop + 8.0f), previewW, pvH, s);
    }

    ImGui::End();
    ImGui::PopStyleVar(2);
    g_alpha = 1.0f;
}

// ------------------------------------------------------------------------------------------------
// Key screen: the only thing the R shield opens without a valid license.
// ------------------------------------------------------------------------------------------------
void DrawLoginGate(State& st, float viewW, float viewH, std::vector<Rect>& hit) {
    g_alpha = EaseOut(st.openT);
    const float t = static_cast<float>(g_now);
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(viewW, viewH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##rez_gate", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNav);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (st.open) hit.push_back(Rect{0, 0, viewW, viewH});
    dl->AddRectFilled(ImVec2(0, 0), ImVec2(viewW, viewH), U(H(kWinBg), 0.64f));

    const float cx = viewW * 0.5f;
    const float top = std::max(6.0f, (viewH - 300.0f) * 0.5f) + (1.0f - g_alpha) * 16.0f;
    for (int i = 4; i >= 1; --i)
        dl->AddCircleFilled(ImVec2(cx + std::sin(t * 0.55f) * 42.0f, top + 78.0f + std::cos(t * 0.8f) * 10.0f), 32.0f * i, U(g_accent, 0.022f), 48);

    const ImVec2 em(cx, top + 38.0f);
    const float breathe = 0.5f + 0.5f * std::sin(t * 2.2f);
    for (int i = 0; i < 2; ++i) {
        const float r = 28.0f + i * 7.0f, a = (i == 0 ? t * 2.1f : -t * 1.35f);
        for (int k = 0; k < 2; ++k) {
            dl->PathArcTo(em, r, a + k * kPi, a + k * kPi + 1.7f - 0.5f * i, 28);
            dl->PathStroke(U(i == 0 ? g_accent : H(0x38E8FF), i == 0 ? 0.95f : 0.55f), 0, i == 0 ? 1.8f : 1.2f);
        }
    }
    dl->AddCircleFilled(em, 21.0f + 2.5f * breathe, U(g_accent, 0.07f), 40);
    DrawBrandLogo(dl, em, 19.0f + 1.0f * breathe, g_f.title, "R");

    const char* title = "REZ EXPLOIT";
    const float track = 2.8f, ty = top + 84.0f;
    float total = -track;
    for (const char* p = title; *p; ++p) { const char one[2] = {*p, 0}; total += TextSize(g_f.hero, one).x + track; }
    float x = cx - total * 0.5f;
    const float sweep = std::fmod(t * 0.45f, 1.0f) * 1.6f - 0.3f;
    int i = 0;
    for (const char* p = title; *p; ++p, ++i) {
        const char one[2] = {*p, 0};
        const float w = TextSize(g_f.hero, one).x;
        const float at = (x + w * 0.5f - (cx - total * 0.5f)) / total;
        const float shine = std::max(0.0f, 1.0f - std::fabs(at - sweep) / 0.18f);
        const float y = ty + std::sin(t * 3.0f - i * 0.45f) * 2.0f;
        Text(dl, g_f.hero, ImVec2(x, y + 2.0f), U(g_accent, 0.28f), one);
        Text(dl, g_f.hero, ImVec2(x, y), U(Mix(Mix(H(kTextHi), g_accent, 0.35f + 0.25f * std::sin(t * 1.4f - i * 0.3f)), H(0xFFFFFF), shine)), one);
        x += w + track;
    }
    TextCenter(dl, g_f.mono, ImVec2(cx, ty + 40.0f), U(H(kTextDim)), "M L B B   ·   M O D D I N G");

    const float bw = std::min(310.0f, viewW - 40.0f), bh = 42.0f;
    const ImVec2 a(cx - bw * 0.5f, ty + 58.0f), b(a.x + bw, a.y + bh);
    ImGui::SetCursorScreenPos(a);
    if (Tapped(Btn("##gatekey", ImVec2(bw, bh))) && !st.licenseBusy && st.open) st.askLicenseKey = true;
    const bool held = ImGui::IsItemActive();
    dl->AddRectFilled(a, b, U(held ? H(0x141C2E) : H(kCardBg), 0.95f), 9.0f);
    dl->AddRect(a, b, U(Mix(H(kBorder), g_accent, 0.45f + 0.35f * breathe)), 9.0f, 0, 1.3f);
    const float run = std::fmod(t * 0.55f, 1.0f), sx = a.x + 12.0f + run * (bw - 24.0f);
    dl->AddRectFilledMultiColor(ImVec2(std::max(a.x + 12.0f, sx - 40.0f), b.y - 1.6f), ImVec2(sx, b.y), U(g_accent, 0.0f), U(g_accent, 1.0f), U(g_accent, 1.0f), U(g_accent, 0.0f));
    const ImVec2 kc(a.x + 24.0f, a.y + bh * 0.5f);
    const ImU32 kcol = U(AMix(0.70f, White()));
    if (st.licenseBusy) {
        dl->PathArcTo(kc, 7.5f, t * 7.0f, t * 7.0f + 4.4f, 24);
        dl->PathStroke(kcol, 0, 1.8f);
    } else {
        dl->AddCircle(ImVec2(kc.x - 4.0f, kc.y + 2.0f), 4.5f, kcol, 20, 1.6f);
        dl->AddLine(ImVec2(kc.x - 0.5f, kc.y - 1.5f), ImVec2(kc.x + 8.5f, kc.y - 8.5f), kcol, 1.6f);
        dl->AddLine(ImVec2(kc.x + 4.5f, kc.y - 5.5f), ImVec2(kc.x + 8.0f, kc.y - 2.0f), kcol, 1.6f);
    }
    TextCenter(dl, g_f.body, ImVec2(cx + 10.0f, a.y + bh * 0.5f), U(H(st.licenseBusy ? kTextHi : kTextMid)), st.licenseBusy ? "CHECKING..." : "ENTER KEY LICENSE");

    const std::string& status = st.licenseStatus;
    if (!status.empty() && status != "Enter your license key" && !st.licenseBusy)
        TextCenter(dl, g_f.small, ImVec2(cx, b.y + 13.0f), U(H(status == "Logged out" ? kTextMid : 0xFFD05E)), status.c_str());

    TextCenter(dl, g_f.body, ImVec2(cx, b.y + 34.0f), U(H(kTextMid)), "Buying key");
    const char* handle = "@rez_exploit";
    const float hw = TextSize(g_f.body, handle).x, tgw = 40.0f + hw + 16.0f;
    const ImVec2 ta(cx - tgw * 0.5f, b.y + 48.0f), tb(ta.x + tgw, ta.y + 36.0f);
    ImGui::SetCursorScreenPos(ta);
    if (Tapped(Btn("##gatetg", ImVec2(tgw, 36.0f))) && st.open) st.openTelegram = true;
    const bool tgHeld = ImGui::IsItemActive();
    dl->AddRectFilled(ta, tb, U(H(0x229ED9), tgHeld ? 0.34f : 0.16f), 18.0f);
    dl->AddRect(ta, tb, U(H(0x229ED9), 0.75f), 18.0f, 0, 1.25f);
    const ImVec2 ic(ta.x + 18.0f, ta.y + 18.0f);
    const float ring = std::fmod(t * 0.8f, 1.0f);
    dl->AddCircle(ic, 12.5f + ring * 8.0f, U(H(0x229ED9), 0.55f * (1.0f - ring)), 32, 1.2f);
    dl->AddCircleFilled(ic, 12.5f, U(H(0x229ED9)), 32);
    const ImVec2 plane[4] = {ImVec2(ic.x - 7.0f, ic.y - 0.5f), ImVec2(ic.x + 6.5f, ic.y - 6.0f), ImVec2(ic.x + 4.0f, ic.y + 6.0f), ImVec2(ic.x - 0.5f, ic.y + 2.5f)};
    dl->AddTriangleFilled(plane[0], plane[1], plane[3], U(H(0xFFFFFF)));
    dl->AddTriangleFilled(plane[3], plane[1], plane[2], U(H(0xFFFFFF)));
    dl->AddTriangleFilled(ImVec2(ic.x - 2.5f, ic.y + 1.2f), plane[3], ImVec2(ic.x - 1.2f, ic.y + 5.5f), U(H(0xC8DAEA)));
    dl->AddLine(ImVec2(ic.x - 2.5f, ic.y + 1.2f), ImVec2(ic.x + 4.5f, ic.y - 3.5f), U(H(0x229ED9)), 1.0f);
    Text(dl, g_f.body, ImVec2(ta.x + 39.0f, ta.y + 11.0f), U(H(0xE6F6FF)), handle);

    const ImVec2 xc(viewW - 30.0f, 28.0f);
    ImGui::SetCursorScreenPos(ImVec2(xc.x - 20.0f, xc.y - 20.0f));
    if (Tapped(Btn("##gateclose", ImVec2(40.0f, 40.0f)))) st.open = false;
    const ImU32 xcol = U(H(ImGui::IsItemActive() ? 0xFF7FAE : kTextMid));
    dl->AddCircleFilled(xc, 13.0f, U(H(kCardBg), 0.85f));
    dl->AddCircle(xc, 13.0f, U(H(kBorder)), 32, 1.2f);
    dl->AddLine(ImVec2(xc.x - 4.5f, xc.y - 4.5f), ImVec2(xc.x + 4.5f, xc.y + 4.5f), xcol, 1.7f);
    dl->AddLine(ImVec2(xc.x + 4.5f, xc.y - 4.5f), ImVec2(xc.x - 4.5f, xc.y + 4.5f), xcol, 1.7f);

    ImGui::End();
    ImGui::PopStyleVar(2);
    g_alpha = 1.0f;
}

} // namespace

// ------------------------------------------------------------------------------------------------
// Public API
// ------------------------------------------------------------------------------------------------
void Init(float dpiScale) {
    ImGuiIO& io = ImGui::GetIO();
    const float dpi = Clamp(dpiScale, 1.0f, 4.0f);
    io.FontGlobalScale = 1.0f / dpi;
    ImFontConfig fc;
    fc.OversampleH = 1;
    fc.OversampleV = 1;
    fc.PixelSnapH = false;
    auto load = [&](const unsigned char* data, unsigned size, float pt) {
        return io.Fonts->AddFontFromMemoryCompressedTTF(data, static_cast<int>(size), pt * dpi, &fc);
    };
    g_f.body = load(font_roboto_compressed_data, font_roboto_compressed_size, 12.2f);
    g_f.small = load(font_roboto_compressed_data, font_roboto_compressed_size, 10.0f);
    g_f.title = load(font_roboto_compressed_data, font_roboto_compressed_size, 16.0f);
    g_f.logo = load(font_roboto_compressed_data, font_roboto_compressed_size, 14.5f);
    g_f.mono = load(font_mono_compressed_data, font_mono_compressed_size, 9.2f);
    g_f.hero = load(font_roboto_compressed_data, font_roboto_compressed_size, 26.0f);
    g_f.esp = load(font_roboto_compressed_data, font_roboto_compressed_size, 9.5f);  // ESP labels: deliberately small
    ImGuiStyle& st = ImGui::GetStyle();
    st = ImGuiStyle();
    st.WindowRounding = 0;
    st.ScrollbarSize = 0;
    st.WindowPadding = ImVec2(0, 0);
    st.ItemSpacing = ImVec2(0, 0);
    st.ItemInnerSpacing = ImVec2(0, 0);
    st.FramePadding = ImVec2(0, 0);
}

void Draw(Settings& s, State& st, const game::Frame& f, const Diag& d, float viewW, float viewH, std::vector<Rect>& hit) {
    ImGuiIO& io = ImGui::GetIO();
    g_dt = Clamp(io.DeltaTime, 1.0f / 240.0f, 1.0f / 15.0f);
    g_now = ImGui::GetTime();
    g_bg = Clamp(s.guiOpacity, 40.0f, 100.0f) / 100.0f;
    g_alpha = 1.0f;
    if (s.rainbowGui) g_accent = Hsv(static_cast<float>(g_now / 8.0), 0.6f, 1.0f);
    else g_accent = FromRgb(s.guiColor);
    // open/close animation
    const float target = st.open ? 1.0f : 0.0f;
    st.openT += (target - st.openT) * (1.0f - std::exp(-13.0f * g_dt));
    if (std::fabs(target - st.openT) < 0.003f) st.openT = target;
    if (st.savedFlash > 0) st.savedFlash = std::max(0.0f, st.savedFlash - g_dt);
    for (float& pf : st.profileFlash) if (pf > 0) pf = std::max(0.0f, pf - g_dt);

    for (const auto& v : f.camps)
        if (v.primaryId > 0 && !v.label.empty() && (st.creepNames.size() < kMaxHiddenCreeps || st.creepNames.count(v.primaryId))) st.creepNames[v.primaryId] = v.label;
    if (st.licensed) DrawEnemyPanel(s, f, viewW, viewH, hit);
    DrawLauncher(s, st, viewW, viewH, hit);
    if (st.licensed && !st.wasLicensed) { st.openT = 0.0f; st.pageT = 0.0f; }    // just unlocked: the menu animates in
    st.wasLicensed = st.licensed;
    if (st.openT > 0.004f) {
        if (st.licensed) DrawWindow(s, st, f, d, viewW, viewH, hit);
        else DrawLoginGate(st, viewW, viewH, hit);
    }
}

float MenuScale(const Settings& s) {
    const int lvl = s.uiSize < 1 ? 1 : (s.uiSize > 5 ? 5 : s.uiSize);
    return cfg::kUiScaleLevels[lvl - 1];
}

void ScaleMenu(float scale) {
    if (!(scale > 0.0f) || scale == 1.0f) return;
    ImGuiContext* g = ImGui::GetCurrentContext();
    if (!g) return;
    std::vector<const ImDrawList*> done;   // a draw list shared between a window and its child must be scaled once
    for (ImGuiWindow* w : g->Windows) {
        if (!w || !w->WasActive || !w->DrawList) continue;
        if (std::find(done.begin(), done.end(), w->DrawList) != done.end()) continue;
        const char* n = w->Name ? w->Name : "";
        if (std::strncmp(n, "##rez", 5) != 0) continue;   // the menu window, the launcher and their child panes ("##rez/...")
        ImDrawList* d = w->DrawList;
        done.push_back(d);
        for (int i = 0; i < d->VtxBuffer.Size; ++i) { d->VtxBuffer[i].pos.x *= scale; d->VtxBuffer[i].pos.y *= scale; }
        for (int i = 0; i < d->CmdBuffer.Size; ++i) {
            ImVec4& c = d->CmdBuffer[i].ClipRect;
            c.x *= scale; c.y *= scale; c.z *= scale; c.w *= scale;
        }
    }
}

// Copies at most `maxChars` characters (UTF-8 aware) and appends ".." when something was cut.
static void Ellipsize(const char* in, char* out, size_t outSize, size_t maxChars) {
    size_t n = 0, o = 0;
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(in); *p; ++p) {
        if ((*p & 0xC0) != 0x80) {
            if (n == maxChars) { if (o + 3 < outSize) { out[o++] = '.'; out[o++] = '.'; } break; }
            ++n;
        }
        if (o + 1 >= outSize) break;
        out[o++] = static_cast<char>(*p);
    }
    out[o] = 0;
}

static ImVec2 EspPillSize(const char* name, const char* sub) {
    ImFont* f = g_f.esp ? g_f.esp : g_f.small;
    char buf[48];
    Ellipsize(name ? name : "", buf, sizeof buf, 12);
    const ImVec2 ns = TextSize(f, buf);
    const float subW = (sub && *sub) ? TextSize(f, sub).x + 5.0f : 0.0f;
    return ImVec2(ns.x + subW + 10.0f, ns.y + 3.0f);
}

void DrawEspName(ImDrawList* dl, ImVec2 c, const char* name, const char* sub, ImU32 accent, ImU32 textCol, ImU32 subCol) {
    ImFont* f = g_f.esp ? g_f.esp : g_f.small;
    if (!f || !name || !*name) return;
    char buf[48];
    Ellipsize(name, buf, sizeof buf, 12);
    const ImVec2 ns = TextSize(f, buf);
    const bool hasSub = sub && *sub;
    const float subW = hasSub ? TextSize(f, sub).x + 5.0f : 0.0f;
    const float w = ns.x + subW + 10.0f, h = ns.y + 3.0f;
    const ImVec2 a(c.x - w * 0.5f, c.y - h - 3.0f), b(c.x + w * 0.5f, c.y - 3.0f);
    dl->AddRectFilled(a, b, IM_COL32(8, 8, 14, 150), 3.0f);
    ImVec4 ac = ImGui::ColorConvertU32ToFloat4(accent);
    ac.w = 0.55f;
    dl->AddRectFilled(ImVec2(a.x, a.y + 2.0f), ImVec2(a.x + 2.0f, b.y - 2.0f), ImGui::ColorConvertFloat4ToU32(ac), 1.0f);  // team/colour tick on the left edge
    Text(dl, f, ImVec2(a.x + 6.0f, a.y + 1.5f), textCol, buf);
    if (hasSub) Text(dl, f, ImVec2(a.x + 6.0f + ns.x + 5.0f, a.y + 1.5f), subCol, sub);
}

void DrawRadar(ImDrawList* dl, const Settings& s, const game::Frame& f, const hud::Basis& basis, float viewW, float viewH) {
    if (!s.radar || f.status != game::Status::Ready || !f.haveLocal) return;
    const float sz = std::min(kRadarSize, std::min(viewW, viewH)), half = sz * 0.5f;
    const ImVec2 p(Clamp(s.radarX * viewW, 0.0f, viewW - sz), Clamp(s.radarY * viewH, 0.0f, viewH - sz));
    const ImVec2 c(p.x + half, p.y + half);
    const esp::Vec3 center = f.haveMapCenter ? f.mapCenter : esp::Vec3{};
    if (s.radarFrame) dl->AddRect(p, ImVec2(p.x + sz, p.y + sz), EspColor(s, C_RadarFrame, 0.9f), 0.0f, 0, 1.5f);   // no fill: the minimap stays visible
    auto place = [&](const esp::Vec3& pos, hud::MapDot& dot, ImVec2& q) {
        if (!hud::ToMiniMap(basis, center, pos, kRadarMapHalf, dot)) return false;
        q = ImVec2(c.x + dot.at.x * half, c.y + dot.at.y * half);
        return true;
    };
    hud::MapDot dot;
    ImVec2 q;
    for (const auto& e : f.players) {
        if (e.addr == f.local.addr || !esp::IsEnemy(e, f.local) || e.dead || e.hp <= 0 || !place(e.pos, dot, q)) continue;
        // hollow = the game does not flag it as in sight (meaning of that flag is unverified)
        const float r = dot.clamped ? 2.5f : 4.0f;
        if (e.canSight) dl->AddCircleFilled(q, r, EspColor(s, C_RadarEnemy));
        else dl->AddCircle(q, r, EspColor(s, C_RadarEnemy, 0.85f), 0, 1.6f);
    }
    if (place(f.local.pos, dot, q)) dl->AddCircle(q, 4.5f, EspColor(s, C_RadarSelf), 0, 1.6f);   // align this ring with your own minimap icon
    if (!basis.fromCamera) TextCenter(dl, g_f.mono, ImVec2(c.x, p.y + sz - 10.0f), IM_COL32(255, 208, 94, 230), "no camera angle");
    if (!f.haveMapCenter) TextCenter(dl, g_f.mono, ImVec2(c.x, p.y + 10.0f), IM_COL32(255, 208, 94, 230), "no map centre");
}

void DrawUltAlerts(ImDrawList* dl, const Settings& s, const std::vector<ultalert::Entry>& alerts, float viewW, float ttlMs) {
    ImFont* f = g_f.body ? g_f.body : g_f.small;
    if (!f || alerts.empty()) return;
    const float scale = s.ultAlertScale;
    const float kW = 230.0f * scale, kH = 30.0f * scale, kGap = 6.0f * scale, kBar = 4.0f * scale;
    const float fontPx = FS(f) * scale;
    constexpr size_t kMax = 4;   // a jungle gank does not need a 7th stacked toast
    float y = 54.0f;
    size_t shown = 0;
    for (const ultalert::Entry& a : alerts) {
        if (s.ultAlertEnemiesOnly && !a.enemy) continue;
        if (shown++ >= kMax) break;
        const float t = ttlMs > 0.0f ? Clamp(static_cast<float>(a.ageMs) / ttlMs, 0.0f, 1.0f) : 1.0f;
        // fully visible for the first half of the window, fading out over the second half
        const float alpha = t < 0.5f ? 1.0f : Clamp(1.0f - (t - 0.5f) * 2.0f, 0.0f, 1.0f);
        if (alpha <= 0.01f) continue;
        const ImVec2 p(viewW * 0.5f - kW * 0.5f, y);
        const ImU32 accent = EspColor(s, a.enemy ? C_Arrow : C_Ally, alpha);
        dl->AddRectFilled(p, ImVec2(p.x + kW, p.y + kH), IM_COL32(10, 9, 16, static_cast<int>(190 * alpha)), 8.0f);
        dl->AddRectFilled(p, ImVec2(p.x + kBar, p.y + kH), accent, 8.0f);
        const std::string who = a.name.empty() ? (a.enemy ? std::string("Enemy") : std::string("Ally")) : a.name;
        const std::string text = who + " ultimate ready";
        dl->AddText(f, fontPx, ImVec2(p.x + kBar + 12.0f * scale, p.y + kH * 0.5f - fontPx * 0.5f), IM_COL32(240, 240, 248, static_cast<int>(235 * alpha)), text.c_str());
        y += kH + kGap;
    }
}

void DrawEdgeMarker(ImDrawList* dl, const esp::Vec2& at, const esp::Vec2& dir, const char* label, const char* sub, ImU32 col) {
    const ImVec2 d(dir.x, dir.y), n(-dir.y, dir.x);
    // slim arrow: 18 long, 12 wide, with a dark outline so it reads on any background
    auto tri = [&](float grow, ImU32 c) {
        const ImVec2 tip(at.x + d.x * (14.0f + grow), at.y + d.y * (14.0f + grow));
        const ImVec2 base(at.x - d.x * (4.0f + grow), at.y - d.y * (4.0f + grow));
        dl->AddTriangleFilled(tip, ImVec2(base.x + n.x * (6.0f + grow), base.y + n.y * (6.0f + grow)), ImVec2(base.x - n.x * (6.0f + grow), base.y - n.y * (6.0f + grow)), c);
    };
    tri(2.0f, IM_COL32(0, 0, 0, 150));
    tri(0.0f, col);
    // label pill: placed inward along -dir so its near edge is 10 pt behind the arrow, whatever its width (left/right edges) or height (top/bottom)
    const ImVec2 sz = EspPillSize(label, sub);
    const float off = 10.0f + 4.0f + std::fabs(d.x) * sz.x * 0.5f + std::fabs(d.y) * sz.y * 0.5f;
    const ImVec2 lc(at.x - d.x * off, at.y - d.y * off);
    DrawEspName(dl, ImVec2(lc.x, lc.y + 3.0f + sz.y * 0.5f), label, sub, col);  // DrawEspName draws the pill above the given y: shift so it is centred on lc
}

void DrawEspSkills(ImDrawList* dl, ImVec2 edgeTop, bool leftSide, const std::vector<esp::SkillToken>& tokens, const std::string& spell, bool spellReady,
                   ImU32 readyCol, ImU32 cooldownCol) {
    ImFont* f = g_f.esp ? g_f.esp : g_f.small;
    if (!f) return;
    float y = edgeTop.y;
    constexpr float kPad = 4.0f, kGap = 2.0f;
    auto tag = [&](const std::string& text, bool ready, uintptr_t iconTex = 0) {
        const ImVec2 ts = TextSize(f, text.c_str());
        const float iconSz = iconTex != 0 ? std::max(11.0f, ts.y + 1.0f) : 0.0f;
        const float iconLead = iconTex != 0 ? (iconSz + 3.0f) : 0.0f;
        const float w = ts.x + iconLead + kPad * 2.0f, h = std::max(ts.y, iconSz) + 3.0f;
        const float x = leftSide ? edgeTop.x - w : edgeTop.x;
        const ImU32 tc = ready ? readyCol : cooldownCol;
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), IM_COL32(8, 11, 18, 175), 3.0f);
        dl->AddRect(ImVec2(x, y), ImVec2(x + w, y + h), (tc & ~IM_COL32_A_MASK) | (95u << IM_COL32_A_SHIFT), 3.0f);
        if (iconTex != 0) {
            const float iy = y + (h - iconSz) * 0.5f;
            dl->AddImage(static_cast<ImTextureID>(iconTex), ImVec2(x + kPad, iy), ImVec2(x + kPad + iconSz, iy + iconSz));
        }
        Text(dl, f, ImVec2(x + kPad + iconLead, y + (h - ts.y) * 0.5f), tc, text.c_str());
        y += h + kGap;
    };
    for (const esp::SkillToken& t : tokens) tag(esp::FormatSkillToken(t), t.ready);
    if (!spell.empty()) tag(spell, spellReady, SpellIconTex(spell));
}

void DrawFakeName(ImDrawList* dl, ImVec2 c, const Settings& s) {
    ImFont* f = g_f.esp ? g_f.esp : g_f.small;
    if (!f) return;
    const ImVec2 a(c.x - s.fakeNameW * 0.5f, c.y - s.fakeNameH * 0.5f), b(c.x + s.fakeNameW * 0.5f, c.y + s.fakeNameH * 0.5f);
    dl->AddRectFilled(a, b, IM_COL32(0, 0, 0, 255), 3.0f);          // opaque: the real name must not show through
    dl->PushClipRect(a, b, true);
    const ImVec2 ts = TextSize(f, s.fakeNameText.c_str());
    Text(dl, f, ImVec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f), EspColor(s, C_Name), s.fakeNameText.c_str());
    dl->PopClipRect();
}

void DrawEspLine(ImDrawList* dl, ImVec2 pos, ImU32 col, const char* text) {
    ImFont* f = g_f.esp ? g_f.esp : g_f.small;
    if (!f) return;
    dl->AddText(f, FS(f), ImVec2(pos.x + 1, pos.y + 1), IM_COL32(0, 0, 0, 200), text);
    dl->AddText(f, FS(f), pos, col, text);
}

void DrawCounterRow(ImDrawList* dl, ImVec2 topCenter, bool showItems, const std::string& heroName) {
    constexpr float icon = 20.0f, gap = 3.0f;
    constexpr int kMax = 5;
    const char* slugs[kMax];
    int n = 0;
    if (showItems) {
        if (const item_counters::HeroItemCounters* ic = item_counters::Lookup(heroName))
            for (const char* itemName : ic->items) {
                if (n >= kMax) break;
                const items::Item* it = items::Lookup(itemName);
                slugs[n++] = it ? it->slug : "";   // "" -> dot fallback below: the name resolved, the icon did not
            }
    } else {
        if (const heroes::HeroEntry* he = heroes::LookupCounters(heroName))
            for (const heroes::CounterEntry& ce : he->counters) {
                if (n >= kMax) break;
                slugs[n++] = ce.slug;
            }
    }
    if (n == 0) return;
    const float totalW = n * icon + (n - 1) * gap;
    float x = topCenter.x - totalW * 0.5f;
    const float y = topCenter.y + 2.0f;
    for (int i = 0; i < n; ++i) {
        const uintptr_t tex = *slugs[i] ? hero_icons::Get(slugs[i]) : 0;
        const ImVec2 p0(x, y), p1(x + icon, y + icon);
        if (tex != 0) dl->AddImage(static_cast<ImTextureID>(tex), p0, p1);
        else dl->AddCircleFilled(ImVec2((p0.x + p1.x) * 0.5f, (p0.y + p1.y) * 0.5f), icon * 0.35f, IM_COL32(90, 86, 110, 220));
        x += icon + gap;
    }
}

ImU32 BoxColor(const Settings& s, bool enemy, float alpha) {
    ImVec4 c;
    if (!enemy) return EspColor(s, C_Ally, alpha);
    if (s.rainbowBox) c = Hsv(static_cast<float>(ImGui::GetTime() / 2.6), 0.65f, 1.0f);
    else c = FromRgb(s.boxColor);
    c.w = alpha;
    return ImGui::ColorConvertFloat4ToU32(c);
}

ImU32 EspColor(const Settings& s, ColorId id, float alpha) {
    ImVec4 c = s.pal.rainbow[id] ? Hsv(static_cast<float>(ImGui::GetTime() / 2.6), 0.65f, 1.0f) : FromRgb(s.pal.rgb[id]);
    c.w = alpha;
    return ImGui::ColorConvertFloat4ToU32(c);
}

ImU32 LineColor(const Settings& s, float alpha) {
    ImVec4 c = s.rainbowLine ? Hsv(static_cast<float>(ImGui::GetTime() / 2.6), 0.65f, 1.0f) : FromRgb(s.lineColor);
    c.w = alpha;
    return ImGui::ColorConvertFloat4ToU32(c);
}

void DrawEspBox(ImDrawList* dl, const esp::Box& b, ImU32 col, BoxStyle style, float th) {
    const ImU32 shadow = IM_COL32(0, 0, 0, 170);
    if (style == BoxStyle::Full) {
        dl->AddRect(ImVec2(b.x0 - 1, b.y0 - 1), ImVec2(b.x1 + 1, b.y1 + 1), shadow, 0, 0, th + 2.0f);
        dl->AddRect(ImVec2(b.x0, b.y0), ImVec2(b.x1, b.y1), col, 0, 0, th);
        return;
    }
    const float w = b.x1 - b.x0, h = b.y1 - b.y0;
    const float L = std::max(4.0f, std::min(w, h) * 0.28f);
    auto corner = [&](float cx, float cy, float dx, float dy) {
        const ImVec2 pts[3] = {ImVec2(cx + dx * L, cy), ImVec2(cx, cy), ImVec2(cx, cy + dy * L)};
        dl->AddPolyline(pts, 3, shadow, ImDrawFlags_None, th + 2.0f);
        dl->AddPolyline(pts, 3, col, ImDrawFlags_None, th);
    };
    corner(b.x0, b.y0, 1, 1);
    corner(b.x1, b.y0, -1, 1);
    corner(b.x0, b.y1, 1, -1);
    corner(b.x1, b.y1, -1, -1);
}

} // namespace ui
