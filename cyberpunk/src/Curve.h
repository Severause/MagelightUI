#pragma once
#include <atomic>

// The game's HUD bend, measured from a straight grid drawn on its HUD layer (2.5, 16:9): with u, v in -1..1 from the
// screen's centre, a flat point lands at u' = u(1 + kX v^2), v' = v(1 + kY u^2). Fits every grid line within ~1 px at 4K.
namespace mlcp::curve {

constexpr float kY = 0.0895f;   // a row bows away from the middle row toward the left and right edges
constexpr float kX = 0.0091f;   // a column bows away from the middle column toward the top and bottom

// The player's switch over every view's "curve": settings.json's "curve" at start, then Magelight_SetCurve.
inline std::atomic<bool> g_on{true};
inline bool On() { return g_on.load(std::memory_order_relaxed); }
inline void SetOn(bool on) { g_on.store(on, std::memory_order_relaxed); }

struct Point {
    double x, y;
};

// Where the game would draw the flat screen pixel (x, y).
inline Point Bend(double x, double y, int sw, int sh) {
    const double hw = sw / 2.0, hh = sh / 2.0, u = (x - hw) / hw, v = (y - hh) / hh;
    return {hw + u * (1 + kX * v * v) * hw, hh + v * (1 + kY * u * u) * hh};
}

// The flat pixel the game draws at (x, y): Bend's inverse, by fixed point (the bend is small; 8 steps are exact to
// well under a pixel at 8K).
inline Point Unbend(double x, double y, int sw, int sh) {
    const double hw = sw / 2.0, hh = sh / 2.0, bu = (x - hw) / hw, bv = (y - hh) / hh;
    double u = bu, v = bv;
    for (int i = 0; i < 8; ++i) {
        u = bu / (1 + kX * v * v);
        v = bv / (1 + kY * u * u);
    }
    return {hw + u * hw, hh + v * hh};
}
}
