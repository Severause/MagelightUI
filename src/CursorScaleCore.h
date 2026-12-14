#pragma once
// The drawn cursor's position while a page holds the mouse. The game's menu cursor is used while the game moves it.
// When a game menu above the page stops it (one without kDontHideCursorWhenTopmost), the host moves the cursor
// itself from the raw mouse counts, at the pixels-per-count it learned from the game's own movement.
//
// A sample is one mouse event's counts against the distance the game's cursor moved since the last event seen.
// That distance is the mouse's only when both ends were seen in a row: the first movement after a page takes
// the mouse or gives it back is no sample (Forget), and one no mouse movement explains is dropped, not blended in.
//
// std only: tools/cursorscale-test runs all of it on the desktop.

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>

namespace Magelight::CursorScale {

    // A sample outside this is not a mouse movement (the game re-centred its cursor, a pad moved it).
    inline constexpr float kMinRatio = 0.1f;
    inline constexpr float kMaxRatio = 10.0f;
    // The share a sample takes of the learned scale.
    inline constexpr float kBlend = 0.15f;
    // Mouse events with the game's cursor standing still before the host takes the cursor over.
    inline constexpr int kStallEvents = 12;
    // Magelight.json "cursorScale": 0 = learned.
    inline constexpr float kMinFixed = 0.1f;
    inline constexpr float kMaxFixed = 10.0f;

    struct Tracker
    {
        int   ownX = 0, ownY = 0;                  // the drawn cursor
        int   lastX = INT_MIN, lastY = INT_MIN;    // the game's cursor at the last event seen; INT_MIN = none
        int   stallEvents = 0;
        bool  integrating = false;
        bool  rebase = false;                      // the next movement seen is no sample (Forget)
        float scale = 1.0f;                        // pixels per raw count, learned
    };

    enum class Edge { None, Stalled, Moving };

    inline float ClampFixed(float v)
    {
        if (!(v > 0.0f)) return 0.0f;
        return std::clamp(v, kMinFixed, kMaxFixed);
    }

    // The scale the host moves the cursor at: the player's when set.
    inline float InUse(const Tracker& t, float fixedScale)
    {
        return fixedScale > 0.0f ? fixedScale : t.scale;
    }

    // The game's cursor went from (lastX, lastY) to (mx, my) in a (width, height) picture while the mouse reported
    // (dx, dy). True when learned.
    inline bool Learn(Tracker& t, int mx, int my, int dx, int dy, int width, int height)
    {
        if (t.lastX == INT_MIN || (dx == 0 && dy == 0)) return false;
        // The screen's edge cuts the distance short: an axis the mouse moved on and the cursor did not, or a cursor
        // that ended on the picture's border.
        if ((std::abs(dx) >= 2 && mx == t.lastX) || (std::abs(dy) >= 2 && my == t.lastY)) return false;
        if (mx <= 0 || my <= 0 || mx >= width - 1 || my >= height - 1) return false;
        const float rawLen  = std::sqrt(static_cast<float>(dx) * dx + static_cast<float>(dy) * dy);
        const float mdx     = static_cast<float>(mx) - static_cast<float>(t.lastX);
        const float mdy     = static_cast<float>(my) - static_cast<float>(t.lastY);
        const float menuLen = std::sqrt(mdx * mdx + mdy * mdy);
        if (!(rawLen > 0.0f) || !(menuLen > 0.0f)) return false;
        const float r = menuLen / rawLen;
        if (r < kMinRatio || r > kMaxRatio) return false;
        t.scale = (1.0f - kBlend) * t.scale + kBlend * r;
        return true;
    }

    // A page took the mouse or gave it back: the game's cursor may have moved with no mouse event seen (a pad, the
    // game re-centring it), so the next movement seen only sets the position again. A takeover and the drawn cursor
    // stand: a page that takes the mouse back with the game's cursor still stopped goes on where it was.
    inline void Forget(Tracker& t)
    {
        t.rebase = true;
    }

    // The game's cursor is at a new place (mx, my): a sample, unless the last place is not to be trusted.
    inline void Moved(Tracker& t, int mx, int my, int dx, int dy, int width, int height)
    {
        if (t.rebase) t.rebase = false;
        else Learn(t, mx, my, dx, dy, width, height);
        t.lastX = mx;
        t.lastY = my;
        t.stallEvents = 0;
        t.integrating = false;
    }

    // A mouse movement while no page holds the mouse: the game's own menus move its cursor, which is where the scale
    // is learned for a page whose menu stops the cursor from its first frame. Never moves the drawn cursor.
    inline void Observe(Tracker& t, int mx, int my, int dx, int dy, int width, int height)
    {
        if (mx != t.lastX || my != t.lastY) Moved(t, mx, my, dx, dy, width, height);
    }

    // An input event while a page holds the mouse; (dx, dy) are 0 for a button. The drawn cursor is (ownX, ownY)
    // after it, inside a (width, height) picture: the game's cursor, except during a takeover.
    inline Edge Step(Tracker& t, int mx, int my, int dx, int dy, int width, int height, float fixedScale)
    {
        Edge edge = Edge::None;
        if (mx != t.lastX || my != t.lastY) {
            if (t.integrating) edge = Edge::Moving;
            Moved(t, mx, my, dx, dy, width, height);
        } else if (dx != 0 || dy != 0) {
            if (!t.integrating && ++t.stallEvents >= kStallEvents) {
                t.integrating = true;
                edge = Edge::Stalled;
            }
            if (t.integrating) {
                const float s = InUse(t, fixedScale);
                t.ownX = std::clamp(t.ownX + static_cast<int>(std::lround(dx * s)), 0, std::max(0, width - 1));
                t.ownY = std::clamp(t.ownY + static_cast<int>(std::lround(dy * s)), 0, std::max(0, height - 1));
            }
        }
        if (!t.integrating) {
            t.ownX = mx;
            t.ownY = my;
        }
        return edge;
    }

}  // namespace Magelight::CursorScale
