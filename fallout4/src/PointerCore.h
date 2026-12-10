#pragma once

// Fallout 4's pointer rules (std only, no engine): the game's own menu cursor is the Windows cursor's place in the
// window's client area, so the host's pointer follows the Windows cursor. fallout4/tools/pointer-test checks them.

#include <algorithm>

namespace Magelight::Pointer
{
    struct Point { float x = 0, y = 0; };

    // A place in the client area in back-buffer pixels, kept inside the back buffer.
    inline Point FromClient(long x, long y, long clientW, long clientH, int bufferW, int bufferH)
    {
        if (clientW <= 0 || clientH <= 0 || bufferW <= 0 || bufferH <= 0) return {};
        const float px = static_cast<float>(x) * static_cast<float>(bufferW) / static_cast<float>(clientW);
        const float py = static_cast<float>(y) * static_cast<float>(bufferH) / static_cast<float>(clientH);
        return { std::clamp(px, 0.0f, static_cast<float>(bufferW - 1)), std::clamp(py, 0.0f, static_cast<float>(bufferH - 1)) };
    }

    // The client-area place nearest a back-buffer place. false: no size to map with.
    inline bool ToClient(const Point& p, long clientW, long clientH, int bufferW, int bufferH, long& x, long& y)
    {
        if (clientW <= 0 || clientH <= 0 || bufferW <= 0 || bufferH <= 0) return false;
        const float cx = p.x * static_cast<float>(clientW) / static_cast<float>(bufferW);
        const float cy = p.y * static_cast<float>(clientH) / static_cast<float>(bufferH);
        x = std::clamp(static_cast<long>(cx + 0.5f), 0L, clientW - 1);
        y = std::clamp(static_cast<long>(cy + 0.5f), 0L, clientH - 1);
        return true;
    }

    // The pointer has two movers: the Windows cursor, and the host placing it (the gamepad's cursor). A reading of the
    // Windows cursor that differs from the last one takes the pointer; one that does not leaves it where it was put.
    class Follower
    {
    public:
        [[nodiscard]] const Point& At() const { return m_at; }
        [[nodiscard]] bool Placed() const { return m_placed; }

        // A reading of the Windows cursor, already in back-buffer pixels. true: it moved the pointer.
        bool Read(long clientX, long clientY, const Point& mapped)
        {
            const bool moved = !m_read || clientX != m_readX || clientY != m_readY;
            m_read = true;
            m_readX = clientX;
            m_readY = clientY;
            if (moved) Put(mapped);
            return moved;
        }

        // The host put the pointer here; no Windows cursor to follow, or none read yet.
        void Put(const Point& at)
        {
            m_at = at;
            m_placed = true;
        }

        // The host put the pointer here and the Windows cursor reads (clientX, clientY) after being sent there: that
        // reading is not a move, wherever Windows let the cursor go.
        void Put(const Point& at, long clientX, long clientY)
        {
            Put(at);
            m_read = true;
            m_readX = clientX;
            m_readY = clientY;
        }

    private:
        Point m_at;
        long m_readX = 0, m_readY = 0;
        bool m_placed = false;
        bool m_read = false;
    };
}
