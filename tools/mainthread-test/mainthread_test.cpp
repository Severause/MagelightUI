// The game's main thread (src/MainThreadCore.h): when the host moves off the thread it was loaded on, and when it says
// that no frame presents on its main thread. Exit 0 when every check passes.
#include "MainThreadCore.h"
#include "StageTimings.h"

#include <cstdio>

namespace MT = Magelight::MainThread;

namespace
{
    int g_fails = 0;

    void Check(bool ok, const char* what)
    {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
        if (!ok) ++g_fails;
    }

    // Frames until Note answers true, or -1 when it never does within `limit`.
    int FramesToWarn(MT::ForeignRun& run, bool onMain, bool worldReady, bool loading, std::uint32_t tid, int limit)
    {
        for (int i = 1; i <= limit; ++i)
            if (run.Note(onMain, worldReady, loading, tid)) return i;
        return -1;
    }
}

int main()
{
    Magelight::StageTimings<1> times;
    for (int i = 100; i >= 1; --i) times.Add({ static_cast<double>(i) });
    Check(times.Report({ "test" }).find("95.000/99.000") != std::string::npos, "nearest-rank percentiles");
    Check(times.Report({ "test" }).empty(), "report clears samples");
    for (int i = 0; i < 600; ++i) times.Add({ i < 88 ? 5.0 : 1.0 });
    Check(times.Report({ "test" }).find("1.000/1.000") != std::string::npos, "only the latest 512 samples");

    // Decide. The field case: loaded on 11792, the game runs on 20628.
    Check(MT::Decide(11792, 20628, 20628) == MT::Verdict::kAdopt, "decide: both answers name another thread");
    Check(MT::Decide(100, 100, 100) == MT::Verdict::kKeep, "decide: the usual setup, all three the same");
    Check(MT::Decide(100, 100, 200) == MT::Verdict::kDisagree, "decide: the window's thread differs");
    Check(MT::Decide(100, 200, 100) == MT::Verdict::kDisagree, "decide: the engine's thread differs");
    Check(MT::Decide(100, 200, 300) == MT::Verdict::kDisagree, "decide: all three differ");
    Check(MT::Decide(100, 0, 200) == MT::Verdict::kKeep, "decide: no engine answer");
    Check(MT::Decide(100, 200, 0) == MT::Verdict::kKeep, "decide: no window answer");
    Check(MT::Decide(100, 0, 0) == MT::Verdict::kKeep, "decide: neither answer");

    // ForeignRun.
    {
        MT::ForeignRun run;
        Check(FramesToWarn(run, false, true, false, 20628, 10000) == MT::kForeignRunBeforeWarning,
              "run: warns after the run of frames");
        Check(FramesToWarn(run, false, true, false, 20628, 10000) == -1, "run: warns once");
    }
    {
        MT::ForeignRun run;
        Check(FramesToWarn(run, false, false, false, 20628, 10000) == -1, "run: not before the world is ready");
        Check(FramesToWarn(run, false, true, true, 4884, 10000) == -1, "run: not on a loading screen");
        Check(FramesToWarn(run, true, true, false, 11792, 10000) == -1, "run: not on the main thread");
    }
    {
        MT::ForeignRun run;
        Check(FramesToWarn(run, false, true, false, 20628, MT::kForeignRunBeforeWarning - 1) == -1, "run: one short");
        run.Note(true, true, false, 11792);
        Check(FramesToWarn(run, false, true, false, 20628, MT::kForeignRunBeforeWarning - 1) == -1,
              "run: a main-thread frame starts it over");
        run.Note(false, true, true, 4884);
        Check(FramesToWarn(run, false, true, false, 20628, MT::kForeignRunBeforeWarning - 1) == -1,
              "run: a loading screen starts it over");
        Check(FramesToWarn(run, false, true, false, 30000, MT::kForeignRunBeforeWarning) == MT::kForeignRunBeforeWarning,
              "run: another thread starts its own run");
    }

    std::printf("\n%s (%d failed)\n", g_fails ? "FAILED" : "all passed", g_fails);
    return g_fails ? 1 : 0;
}
