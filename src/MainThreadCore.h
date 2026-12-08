#pragma once
// Which thread is the game's main thread (1.11.1). Magelight starts Ultralight, and composites, only inside a Present
// on that thread (CLAUDE.md invariant 1). It is first taken as the thread SKSE loaded the plugin on, which is the
// game's main thread on a usual setup; on some it is a short-lived loader thread instead, and then no frame ever
// presents on it, so the renderer never starts and every page is refused. At kDataLoaded the host reads two
// independent answers, the engine's own (Main::threadID) and the thread that owns the game's window, and moves to
// them only when both agree.
//
// std only: tools/mainthread-test runs all of it on the desktop.

#include <cstdint>

namespace Magelight::MainThread {

    enum class Verdict {
        kKeep,       // keep the load thread: both answers name it, or one is missing (0)
        kAdopt,      // both answers name the same other thread: that is the game's main thread
        kDisagree,   // the answers differ: keep the load thread and say so
    };

    // load: the thread SKSE loaded the plugin on; engine: Main::threadID; window: the game window's thread.
    inline Verdict Decide(std::uint32_t load, std::uint32_t engine, std::uint32_t window)
    {
        if (engine == 0 || window == 0) return Verdict::kKeep;
        if (engine != window) return Verdict::kDisagree;
        return engine == load ? Verdict::kKeep : Verdict::kAdopt;
    }

    // In-game frames in a row from one thread other than the main thread, with the world ready and neither a loading
    // screen nor the main menu up (their frames can come from another thread), before the host says why no page can
    // open: about ten seconds at 60 fps.
    inline constexpr int kForeignRunBeforeWarning = 600;

    // Counts that run: a frame on the main thread, a loading screen or the main menu, or a world not ready yet ends it;
    // a frame from a thread other than the run's starts a new one. Returns true once, on the frame that completes it.
    class ForeignRun {
    public:
        bool Note(bool onMain, bool worldReady, bool otherScreen, std::uint32_t tid)
        {
            if (onMain || !worldReady || otherScreen) {
                count_ = 0;
                return false;
            }
            if (tid != tid_) {
                tid_ = tid;
                count_ = 0;
            }
            if (warned_ || ++count_ < kForeignRunBeforeWarning) return false;
            warned_ = true;
            return true;
        }

    private:
        std::uint32_t tid_ = 0;
        int count_ = 0;
        bool warned_ = false;
    };
}
