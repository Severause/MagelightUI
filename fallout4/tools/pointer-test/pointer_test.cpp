// Fallout 4's pointer (fallout4/src/PointerCore.h): the Windows cursor's place in back-buffer pixels and back, and
// which of the Windows cursor and the host moves the pointer. Exit 0 when every check passes.
#include "PointerCore.h"

#include <cstdio>

namespace P = Magelight::Pointer;

namespace
{
    int g_fails = 0;

    void Check(bool ok, const char* what)
    {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
        if (!ok) ++g_fails;
    }

    bool At(const P::Point& p, float x, float y) { return p.x == x && p.y == y; }
}

int main()
{
    // A client area the size of the back buffer: pixel for pixel.
    Check(At(P::FromClient(0, 0, 3440, 1440, 3440, 1440), 0.0f, 0.0f), "same size: the origin");
    Check(At(P::FromClient(1720, 720, 3440, 1440, 3440, 1440), 1720.0f, 720.0f), "same size: the middle");
    Check(At(P::FromClient(3439, 1439, 3440, 1440, 3440, 1440), 3439.0f, 1439.0f), "same size: the last pixel");

    // Outside the client area: the nearest edge.
    Check(At(P::FromClient(-50, -1, 3440, 1440, 3440, 1440), 0.0f, 0.0f), "left of and above the window: the origin");
    Check(At(P::FromClient(5000, 2000, 3440, 1440, 3440, 1440), 3439.0f, 1439.0f), "right of and below the window: the last pixel");

    // A client area of another size than the back buffer: scaled, fractions kept.
    Check(At(P::FromClient(960, 540, 1920, 1080, 3840, 2160), 1920.0f, 1080.0f), "half-size window: doubled");
    Check(At(P::FromClient(1, 1, 3840, 2160, 1920, 1080), 0.5f, 0.5f), "double-size window: halved, the half pixel kept");
    Check(At(P::FromClient(3, 0, 3840, 2160, 1920, 1080), 1.5f, 0.0f), "double-size window: three window pixels are one and a half");

    // Nothing to map with.
    Check(At(P::FromClient(10, 10, 0, 1080, 1920, 1080), 0.0f, 0.0f), "no client width: the origin");
    Check(At(P::FromClient(10, 10, 1920, 1080, 1920, 0), 0.0f, 0.0f), "no back-buffer height: the origin");

    // Back to the client area.
    long x = -1, y = -1;
    Check(P::ToClient({ 1720.0f, 720.0f }, 3440, 1440, 3440, 1440, x, y) && x == 1720 && y == 720, "to client, same size");
    Check(P::ToClient({ 1920.0f, 1080.0f }, 1920, 1080, 3840, 2160, x, y) && x == 960 && y == 540, "to client, half-size window");
    Check(P::ToClient({ 0.5f, 0.5f }, 3840, 2160, 1920, 1080, x, y) && x == 1 && y == 1, "to client, double-size window");
    Check(P::ToClient({ 9999.0f, -5.0f }, 1920, 1080, 1920, 1080, x, y) && x == 1919 && y == 0, "to client: kept inside the client area");
    Check(!P::ToClient({ 1.0f, 1.0f }, 0, 0, 1920, 1080, x, y), "to client: no client area");
    {
        bool round = true;
        for (long cx = 0; cx < 1920 && round; cx += 7) {
            long bx = 0, by = 0;
            round = P::ToClient(P::FromClient(cx, 5, 1920, 1080, 2560, 1440), 1920, 1080, 2560, 1440, bx, by) && bx == cx && by == 5;
        }
        Check(round, "a client place mapped out and back is the same place");
    }

    // The Windows cursor moves the pointer.
    {
        P::Follower f;
        Check(!f.Placed(), "a new pointer is nowhere yet");
        Check(f.Read(100, 200, { 100.0f, 200.0f }) && f.Placed() && At(f.At(), 100.0f, 200.0f), "the first reading places it");
        Check(!f.Read(100, 200, { 100.0f, 200.0f }) && At(f.At(), 100.0f, 200.0f), "the same reading again is no move");
        Check(f.Read(101, 200, { 101.0f, 200.0f }) && At(f.At(), 101.0f, 200.0f), "one pixel is a move");
        Check(f.Read(101, 199, { 101.0f, 199.0f }) && At(f.At(), 101.0f, 199.0f), "one pixel on the other axis is a move");
    }

    // The host places the pointer; the Windows cursor went along.
    {
        P::Follower f;
        f.Read(100, 200, { 100.0f, 200.0f });
        f.Put({ 500.5f, 300.25f }, 501, 300);
        Check(At(f.At(), 500.5f, 300.25f), "a placed pointer keeps its fraction");
        Check(!f.Read(501, 300, { 501.0f, 300.0f }) && At(f.At(), 500.5f, 300.25f), "the cursor where it was sent is no move");
        Check(f.Read(502, 300, { 502.0f, 300.0f }) && At(f.At(), 502.0f, 300.0f), "the mouse takes the pointer back");
    }

    // The host places the pointer; Windows left its cursor where it was.
    {
        P::Follower f;
        f.Read(100, 200, { 100.0f, 200.0f });
        f.Put({ 500.0f, 300.0f }, 100, 200);
        Check(!f.Read(100, 200, { 100.0f, 200.0f }) && At(f.At(), 500.0f, 300.0f), "a cursor that did not go along is no move");
        f.Put({ 510.0f, 300.0f }, 100, 200);
        Check(!f.Read(100, 200, { 100.0f, 200.0f }) && At(f.At(), 510.0f, 300.0f), "the host moves it again from there");
        Check(f.Read(103, 200, { 103.0f, 200.0f }) && At(f.At(), 103.0f, 200.0f), "the mouse moves it to the Windows cursor");
    }

    // The host places a pointer whose Windows cursor cannot be read.
    {
        P::Follower f;
        f.Put({ 960.0f, 540.0f });
        Check(f.Placed() && At(f.At(), 960.0f, 540.0f), "placed with no reading");
        Check(f.Read(10, 10, { 10.0f, 10.0f }) && At(f.At(), 10.0f, 10.0f), "the first reading after that is a move");
    }

    std::printf("%s: %d failed\n", g_fails ? "FAIL" : "PASS", g_fails);
    return g_fails;
}
