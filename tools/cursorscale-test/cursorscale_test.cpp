// The drawn cursor's rule (src/CursorScaleCore.h): learning the game's pixels per mouse count, taking the cursor
// over when the game's stands still, and what changes when the mouse changes hands. Exit 0 when every check passes.
#include "CursorScaleCore.h"

#include <cmath>
#include <cstdio>

namespace CS = Magelight::CursorScale;

namespace
{
    int g_fails = 0;

    void Check(bool ok, const char* what)
    {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
        if (!ok) ++g_fails;
    }

    bool Near(float a, float b, float eps = 0.01f) { return std::fabs(a - b) <= eps; }

    constexpr int kW = 2560, kH = 1440;

    CS::Edge Step(CS::Tracker& t, int mx, int my, int dx, int dy, float fixed = 0.0f)
    {
        return CS::Step(t, mx, my, dx, dy, kW, kH, fixed);
    }

    // A page holds the mouse and the game moves its cursor `ratio` pixels per count for `events` events of (dx, 0).
    void Drive(CS::Tracker& t, int& mx, int my, int dx, float ratio, int events)
    {
        for (int i = 0; i < events; ++i) {
            mx += static_cast<int>(std::lround(dx * ratio));
            Step(t, mx, my, dx, 0);
        }
    }

    // The same in one of the game's own menus, no page holding the mouse.
    void Watch(CS::Tracker& t, int& mx, int my, int dx, float ratio, int events)
    {
        for (int i = 0; i < events; ++i) {
            mx += static_cast<int>(std::lround(dx * ratio));
            CS::Observe(t, mx, my, dx, 0, kW, kH);
        }
    }

    // `events` mouse events of (dx, dy) with the game's cursor standing at (mx, my), a page holding the mouse.
    CS::Edge Stall(CS::Tracker& t, int mx, int my, int dx, int dy, int events, float fixed = 0.0f)
    {
        CS::Edge last = CS::Edge::None;
        for (int i = 0; i < events; ++i) {
            const CS::Edge e = Step(t, mx, my, dx, dy, fixed);
            if (e != CS::Edge::None) last = e;
        }
        return last;
    }
}

int main()
{
    // Learning from the game's own movement
    {
        CS::Tracker t;
        int mx = 100;
        Drive(t, mx, 500, 10, 2.0f, 60);
        Check(Near(t.scale, 2.0f), "the scale settles on the game's pixels per count");
        Check(t.ownX == mx && t.ownY == 500, "the drawn cursor is the game's while it moves");
        Check(!t.integrating, "and the host has not taken the cursor over");
    }
    {
        CS::Tracker t;
        Step(t, 400, 400, 0, 0);
        Step(t, 420, 400, 0, 0);
        Check(Near(t.scale, 1.0f), "a button event teaches nothing");
    }

    // The reported case: a page over a game menu that stops the cursor hands the mouse to that menu and takes it back
    {
        CS::Tracker t;
        int   mx = 400, my = 400;
        float worst = 0.0f;
        Step(t, mx, my, 0, 0);
        for (int round = 0; round < 6; ++round) {
            Stall(t, mx, my, 3, 1, 40);               // the page: the game's cursor stands still, the host moves its own
            CS::Forget(t);                            // the mouse goes to the game's menu
            mx = 300;
            my = (round % 2) ? 300 : 1100;            // the game put its cursor somewhere else
            Watch(t, mx, my, 10, 2.0f, 30);           // and the player moves it across the menu
            CS::Forget(t);                            // the page takes the mouse back
            Step(t, mx, my, 2, 1);
            worst = std::max(worst, t.scale);
        }
        Check(worst <= 2.01f, "round trips through the game's menu never raise the scale past the game's own");
        Check(Near(t.scale, 2.0f, 0.05f), "they teach it the game's pixels per count");
        Check(t.ownX == mx && t.ownY == my && !t.integrating, "and the page's cursor starts where the game's cursor is");
    }
    {
        // The game's cursor moved with no mouse event seen (a pad, the game re-centring it): only the first movement
        // after the mouse changed hands is kept out.
        CS::Tracker kept, forgot;
        Step(kept, 200, 200, 3, 0);
        Step(forgot, 200, 200, 3, 0);
        CS::Forget(forgot);
        Step(kept, 260, 200, 10, 0);
        Step(forgot, 260, 200, 10, 0);
        Check(Near(kept.scale, 1.75f), "(a 60 pixel trip against 10 counts is a sample to anyone who saw both ends)");
        Check(Near(forgot.scale, 1.0f), "a trip made while the mouse was changing hands teaches nothing");
        Step(forgot, 280, 200, 10, 0);
        Check(Near(forgot.scale, 1.15f), "and the movement after it is a sample again");
    }
    {
        CS::Tracker t;
        Step(t, 200, 200, 3, 0);
        Step(t, 2300, 1300, 2, 1);
        Check(Near(t.scale, 1.0f), "a jump no mouse movement explains is dropped, not blended in at the cap");
        Step(t, 2301, 1301, 200, 200);
        Check(Near(t.scale, 1.0f), "and so is a movement far below the floor");
    }

    // The mouse changing hands with the game's cursor stopped throughout
    {
        CS::Tracker t;
        Step(t, 500, 500, 0, 0);
        Stall(t, 500, 500, 4, 0, 20);
        const int x = t.ownX;
        Check(t.integrating && x > 500, "(the host holds the cursor)");
        CS::Forget(t);
        CS::Observe(t, 500, 500, 6, 0, kW, kH);
        CS::Forget(t);
        Check(Step(t, 500, 500, 4, 0) == CS::Edge::None && t.integrating, "a page taking the mouse back keeps the takeover");
        Check(t.ownX == x + 4 && t.ownY == 500, "and its cursor goes on from where it was, at once");
    }
    {
        CS::Tracker t;
        Step(t, 500, 500, 0, 0);
        Stall(t, 500, 500, 4, 0, 20);
        CS::Forget(t);
        CS::Observe(t, 640, 500, 6, 0, kW, kH);
        Check(!t.integrating && t.stallEvents == 0, "the game moving its cursor in its own menu ends a takeover");
        CS::Forget(t);
        Step(t, 640, 500, 2, 0);
        Check(t.ownX == 640 && t.ownY == 500, "so the page's cursor is the game's when it takes the mouse back");
    }

    // Held at the screen's edge
    {
        CS::Tracker t;
        int mx = 100;
        Drive(t, mx, 1, 10, 2.0f, 60);
        for (int i = 0; i < 40; ++i) {   // up and right with the cursor at the top already: only x moves
            mx += 20;
            Step(t, mx, 1, 10, -30);
        }
        Check(Near(t.scale, 2.0f), "an axis the edge held still teaches nothing");
    }
    {
        CS::Tracker t;
        int mx = 100;
        Drive(t, mx, 500, 10, 2.0f, 60);
        Step(t, kW - 12, 500, 0, 0);
        Step(t, kW - 1, 500, 10, 0);   // 20 pixels asked for, 11 left before the border
        Check(Near(t.scale, 2.0f), "nor does a movement that ended on the picture's border");
    }

    // Taking the cursor over
    {
        CS::Tracker t;
        int mx = 1000;
        Drive(t, mx, 700, 10, 2.0f, 60);
        Check(Stall(t, mx, 700, 5, 0, CS::kStallEvents - 1) == CS::Edge::None, "a short stall is not a takeover");
        Check(t.ownX == mx, "and the cursor has not moved by itself");
        Check(Step(t, mx, 700, 5, 0) == CS::Edge::Stalled, "the twelfth event with the game's cursor still takes it over");
        Check(t.ownX == mx + 10 && t.ownY == 700, "at the learned scale");
        Stall(t, mx, 700, 0, -400, 10);
        Check(t.ownY == 0, "never past the picture's top");
        Stall(t, mx, 700, 2000, 2000, 10);
        Check(t.ownX == kW - 1 && t.ownY == kH - 1, "nor its far corner");
        Check(Step(t, mx + 4, 700, 2, 0) == CS::Edge::Moving, "the game's cursor moving again ends the takeover");
        Check(t.ownX == mx + 4 && t.ownY == 700 && !t.integrating, "and the drawn cursor is the game's again");
    }

    // The player's own scale
    {
        CS::Tracker t;
        Step(t, 300, 300, 0, 0, 3.0f);
        Stall(t, 300, 300, 1, 0, CS::kStallEvents, 3.0f);
        Check(t.ownX == 303, "a set scale moves the cursor, whatever was learned");
        Check(Near(CS::InUse(t, 3.0f), 3.0f) && Near(CS::InUse(t, 0.0f), t.scale), "InUse names the scale in force");
        Check(CS::ClampFixed(0.0f) == 0.0f && CS::ClampFixed(-2.0f) == 0.0f, "0 or less means learned");
        Check(Near(CS::ClampFixed(0.01f), CS::kMinFixed) && Near(CS::ClampFixed(50.0f), CS::kMaxFixed), "a set scale is kept in range");
        Check(CS::ClampFixed(std::nanf("")) == 0.0f, "and a number that is none means learned");
    }

    // Learning in the game's own menus
    {
        CS::Tracker t;
        int mx = 100;
        Watch(t, mx, 600, 10, 2.5f, 60);
        Check(Near(t.scale, 2.5f), "the game's menus teach the scale while no page holds the mouse");
        Check(t.ownX == 0 && t.ownY == 0 && !t.integrating, "without moving a page's cursor");
        CS::Observe(t, mx, 600, 10, 0, kW, kH);
        Check(t.stallEvents == 0, "nor counting a stall");
        CS::Forget(t);
        Step(t, 1800, 900, 1, 1);
        Stall(t, 1800, 900, 4, 0, CS::kStallEvents);
        Check(t.ownX == 1810, "so a page whose menu stops the cursor from its first frame moves at the game's speed");
    }

    std::printf("%s\n", g_fails ? "FAILED" : "ALL PASSED");
    return g_fails ? 1 : 0;
}
