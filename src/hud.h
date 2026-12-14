// Pure math for the HUD (radar). No game, iOS or ImGui calls.
#pragma once
#include <cmath>
#include "esp_logic.h"

namespace hud {

// How the world's ground axes appear on screen (unit vectors, screen y grows downwards). Measured every frame by projecting my hero and the
// points one unit along +X and +Z, so the radar is oriented like the game view for either team. Not valid -> +X right, +Z up.
struct Basis { esp::Vec2 x{1, 0}, z{0, -1}; bool fromCamera = false; };

inline Basis MakeBasis(const esp::Vec2& me, const esp::Vec2& plusX, const esp::Vec2& plusZ) {
    Basis b;
    const float ax = plusX.x - me.x, ay = plusX.y - me.y, cx = plusZ.x - me.x, cy = plusZ.y - me.y;
    const float la = std::hypot(ax, ay), lc = std::hypot(cx, cy);
    if (!std::isfinite(la) || !std::isfinite(lc) || la < 0.5f || lc < 0.5f) return b;
    if (std::fabs(ax * cy - ay * cx) / (la * lc) < 0.2f) return b;      // the two axes project onto one line: useless
    // The minimap is top-down, so its axes are perpendicular. The tilted camera skews them: spread the error equally over both.
    const float ux = ax / la, uy = ay / la, vx = cx / lc, vy = cy / lc;
    float sx = ux + vx, sy = uy + vy, dx = ux - vx, dy = uy - vy;
    const float ls = std::hypot(sx, sy), ld = std::hypot(dx, dy);
    sx /= ls; sy /= ls; dx /= ld; dy /= ld;
    const float k = std::sqrt(0.5f);
    b.x = esp::Vec2{(sx + dx) * k, (sy + dy) * k};
    b.z = esp::Vec2{(sx - dx) * k, (sy - dy) * k};
    b.fromCamera = true;
    return b;
}

struct MapDot { esp::Vec2 at; bool clamped = false; };   // at = offset from the box centre in half-box units, each axis -1..1

// Position on a square minimap. center = world point shown in the middle of the minimap; halfExtent = world distance from it to an edge.
inline bool ToMiniMap(const Basis& b, const esp::Vec3& center, const esp::Vec3& pos, float halfExtent, MapDot& out) {
    if (!(halfExtent > 0.0f)) return false;
    const float dx = pos.x - center.x, dz = pos.z - center.z;
    const float sx = (dx * b.x.x + dz * b.z.x) / halfExtent, sy = (dx * b.x.y + dz * b.z.y) / halfExtent;
    if (!std::isfinite(sx) || !std::isfinite(sy)) return false;
    out.at = esp::Vec2{std::fmax(-1.0f, std::fmin(1.0f, sx)), std::fmax(-1.0f, std::fmin(1.0f, sy))};
    out.clamped = out.at.x != sx || out.at.y != sy;
    return true;
}

// Frame cost of the last `kSize` samples (milliseconds), for the diagnostics page.
struct TimeMeter {
    static constexpr int kSize = 600;       // about 10 s at 60 FPS
    float v[kSize] = {};
    int count = 0, next = 0;
    void Add(float ms) {
        if (!std::isfinite(ms) || ms < 0.0f) return;
        v[next] = ms;
        next = (next + 1) % kSize;
        if (count < kSize) ++count;
    }
    float Average() const { float s = 0; for (int i = 0; i < count; ++i) s += v[i]; return count ? s / static_cast<float>(count) : 0.0f; }
    float Worst() const { float w = 0; for (int i = 0; i < count; ++i) w = std::fmax(w, v[i]); return w; }
};

} // namespace hud
