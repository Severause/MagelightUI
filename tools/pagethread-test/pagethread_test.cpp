// The page thread's handoff (src/PageThreadCore.h, 1.7.0), on the desktop: whether the page thread may run, and how a
// page frame reaches the game thread. build.bat builds and runs this; exit 0 when every check passes.

#include "PageThreadCore.h"
#include "CxxThrowCore.h"

#include <d3d11.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <random>
#include <stdexcept>
#include <vector>

using namespace Magelight::PageThread;
using Clock = std::chrono::steady_clock;

static int s_failed = 0;

static void Check(bool ok, const char* what)
{
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++s_failed;
}

static bool Same(const char* a, const char* b) { return a && b && std::strcmp(a, b) == 0; }

static double MsSince(Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); }

struct Packet {
    int serial = 0;
};

// One frame per Go, each costing 0..30 ms, as a page of uneven weight.
struct Producer {
    Handoff<Packet>* handoff = nullptr;
    HANDLE           stop = nullptr;
    bool             stuck = false;   // never comes back from its first frame
    int              made = 0;
};

static DWORD WINAPI ProducerMain(void* p)
{
    auto& pr = *static_cast<Producer*>(p);
    std::mt19937 rng(1187);
    while (pr.handoff->WaitGo(pr.stop, INFINITE)) {
        if (pr.stuck) WaitForSingleObject(pr.stop, INFINITE);   // a page in a script loop
        if (WaitForSingleObject(pr.stop, 0) == WAIT_OBJECT_0) break;
        Sleep(rng() % 31);
        auto packet = std::make_unique<Packet>();
        packet->serial = pr.made++;
        pr.handoff->Push(std::move(packet));
    }
    return 0;
}

// A fault inside a lock_guard on another thread, caught by an SEH guard further up the stack, as the page thread's
// GuardedPageFrame catches one: built /EHsc like the host, no destructor runs on the way out, so the lock stays held
// unless the guard gives it back. The lock_guard sits in its own function: __try may not share a frame with one.
static std::mutex  g_plain;
static OwnedMutex  g_owned;

__declspec(noinline) static void FaultHoldingPlain()
{
    std::lock_guard<std::mutex> lk(g_plain);
    *static_cast<volatile int*>(nullptr) = 1;
}

__declspec(noinline) static void FaultHoldingOwned()
{
    std::lock_guard<OwnedMutex> lk(g_owned);
    *static_cast<volatile int*>(nullptr) = 1;
}

struct FaultRun {
    void (*fn)();
    bool release;     // the guard gives back what this thread still holds
    bool faulted;
    bool released;
};

static void GuardedFault(FaultRun& r)
{
    __try {
        r.fn();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        r.faulted = true;
        if (r.release) r.released = g_owned.ReleaseIfHeldByThisThread();
    }
}

static DWORD WINAPI FaultThread(void* p)
{
    GuardedFault(*static_cast<FaultRun*>(p));
    return 0;
}

static void RunOnThread(FaultRun& r)
{
    HANDLE t = CreateThread(nullptr, 0, &FaultThread, &r, 0, nullptr);
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
}

static DWORD WINAPI HoldOwned(void* p)
{
    g_owned.lock();
    SetEvent(static_cast<HANDLE>(p));
    Sleep(200);
    g_owned.unlock();
    return 0;
}

// ---- A mod's exception -------------------------------------------------------------------------------------------
namespace ns { struct Inner { struct Own : std::runtime_error { using std::runtime_error::runtime_error; }; }; }
struct Plain {};
struct NullWhat : std::exception { const char* what() const noexcept override { return nullptr; } };

using namespace Magelight;
static CxxThrow::Info g_noted;
static int            g_notes = 0;
static void Noted(const char*, std::uint64_t, EXCEPTION_POINTERS* ep)
{
    ++g_notes;
    g_noted = {};
    CxxThrow::Read(ep->ExceptionRecord, g_noted);
}

// Called through a plain function pointer, as a mod's listener is.
static __declspec(noinline) void ThrowsRuntime(const char*) { throw ns::Inner::Own("the text"); }
static __declspec(noinline) void ThrowsBadAlloc(const char*) { throw std::bad_alloc(); }
static __declspec(noinline) void ThrowsPlain(const char*) { throw Plain{}; }
static __declspec(noinline) void ThrowsNullWhat(const char*) { throw NullWhat{}; }
static __declspec(noinline) void Faults(const char* p) { *const_cast<char*>(p) = 1; }
static __declspec(noinline) void Fine(const char*) {}

static bool ReachesGuard(void (*fn)(const char*))
{
    __try {
        CxxThrow::Call(&Noted, "test", 1, [&] { fn(nullptr); });
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return true;
    }
    return false;
}

int main()
{
    // Hidden starts are paced on both frame paths. Replay the 17-view tail seen at 1112 ms.
    Check(HiddenLoadLimit(999, 99, false, 1, 8, false) == 0, "load: wait for DOM ready");
    Check(HiddenLoadLimit(999, 99, true, 8, 8, false) == 0, "load: wait at the update budget");
    Check(HiddenLoadLimit(999, 99, true, 7, 8, false) == 1, "load: one settled page under budget");
    Check(HiddenLoadLimit(999, 100, false, 20, 8, false) == 1, "load: progress after 100 ms");
    Check(HiddenLoadLimit(1000, 20, true, 7, 8, false) == 2, "load: a settled frame can catch up");
    Check(HiddenLoadLimit(1112, 20, false, 1, 8, false) == 1, "load: no pair until settled");
    Check(HiddenLoadLimit(1112, 20, true, 131, 8, false) == 1, "load: no pair after a costly update");
    Check(HiddenLoadLimit(1112, 100, true, 1, 8, true) == 0, "load: show takes priority even in catch-up");
    Check(HiddenLoadLimit(1112, 100, true, 1, 8, false, 2) == 1, "load: a pair cannot exceed the available slots");
    Check(HiddenLoadLimit(1112, 100, true, 1, 8, false, 3) == 0, "load: catch-up respects pending pages");
    Check(HiddenLoadLimit(800, 500, false, 40, 8, false, 3) == 0, "load: 100 ms fallback respects pending pages");
    {
        int expired = 0;
        const auto t = Clock::time_point{};
        HiddenInit a, b;
        Check(!a.Pending(t, expired), "load: a new view takes no slot");
        a.Start(t);
        b.Start(t + std::chrono::milliseconds(500));
        Check(a.Pending(t + std::chrono::milliseconds(1999), expired), "load: an earlier page can still be pending");
        b.Finish();
        Check(!b.Pending(t + std::chrono::milliseconds(750), expired) && expired == 0,
              "load: DOM ready, failure or release returns a slot immediately");
        Check(!a.Pending(t + std::chrono::seconds(2), expired) && expired == 1,
              "load: timeout frees a slot even without DOM ready");
        Check(!a.Pending(t + std::chrono::seconds(3), expired) && expired == 1, "load: timeout is counted only once");
        a.Start(t + std::chrono::seconds(3));
        Check(a.Pending(t + std::chrono::seconds(4), expired), "load: a rebuilt view has its own deadline");
    }
    {
        WorkPeak work;
        work.Observe(52, 1, 3, 7, 9, 51);
        work.Observe(18, 1, 2, 3, 15, 16);
        Check(work.total == 52 && work.setup == 1 && work.loads == 2 && work.lifecycle == 4 &&
              work.input == 2 && work.bridge == 42 && work.images == 1, "work: stages belong to the same slow sample");
        work.Observe(60, 1, 1, 1, 60, 60);
        Check(work.input == 59 && work.bridge == 0 && work.images == 0, "work: replace the sample, including zeros");
        work = {};
        Check(work.total == 0 && work.input == 0, "work: interval reset clears timings");
    }
    {
        int pending = 17, frames = 0;
        while (pending > 0 && frames < 18) {
            const int limit = HiddenLoadLimit(1112 + frames * 20, 20, true, frames == 0 ? 131 : 1, 8, false);
            pending -= (std::min)(pending, limit);
            ++frames;
        }
        Check(pending == 0 && frames == 9, "load: the 17-view tail drains in nine frames with cheap follow-ups");
    }
    {
        PagePeak peak;
        peak.Observe(3, 1, 25, 26, false);
        peak.Observe(8, 4, 2, 0, true);
        Check(peak.total == 29 && peak.work == 3 && peak.update == 1 && peak.render == 25 &&
              peak.prepaint == 26 && !peak.backlog, "peak: costs and prepaint belong to one frame");
        peak.Observe(1, 60, 0, 0, true);
        Check(peak.total == 61 && !peak.prepaint && peak.backlog, "peak: a larger sample replaces all fields");
        peak = {};
        Check(peak.total == 0 && !peak.backlog, "peak: no stale sample in the next interval");
    }

    // ---- CxxThrow ----------------------------------------------------------------------------------------------------
    void (*volatile fn)(const char*) = &ThrowsRuntime;
    Check(!ReachesGuard(fn), "throw: a std::exception stops at the call");
    Check(g_notes == 1, "throw: and is noted once");
    Check(Same(g_noted.type, "ns::Inner::Own"), "throw: its type, nested and undecorated");
    Check(Same(g_noted.what, "the text"), "throw: its what(), through the std::exception base");
    fn = &ThrowsBadAlloc;
    Check(!ReachesGuard(fn), "throw: bad_alloc stops at the call");
    Check(Same(g_noted.type, "std::bad_alloc") && Same(g_noted.what, "bad allocation"), "throw: bad_alloc is named");
    fn = &ThrowsPlain;
    Check(!ReachesGuard(fn), "throw: a type that is no std::exception stops too");
    Check(Same(g_noted.type, "Plain") && g_noted.what[0] == 0, "throw: named, with no text");
    fn = &ThrowsNullWhat;
    Check(!ReachesGuard(fn) && Same(g_noted.type, "NullWhat") && g_noted.what[0] == 0, "throw: a null what() reads as no text");
    g_notes = 0;
    fn = &Fine;
    Check(!ReachesGuard(fn) && g_notes == 0, "throw: a call that returns notes nothing");
    fn = &Faults;
    Check(ReachesGuard(fn) && g_notes == 0, "throw: a fault still reaches the guard, un-noted");
    EXCEPTION_RECORD notThrow{};
    notThrow.ExceptionCode = EXCEPTION_ACCESS_VIOLATION;
    CxxThrow::Info none;
    Check(!CxxThrow::Read(&notThrow, none) && !CxxThrow::Read(nullptr, none), "throw: only a C++ throw reads as one");
    EXCEPTION_RECORD bad{};
    bad.ExceptionCode = CxxThrow::kCode;
    bad.NumberParameters = 4;
    bad.ExceptionInformation[2] = 1;
    Check(CxxThrow::Read(&bad, none) && none.type[0] == 0, "throw: unreadable tables leave the type empty");

    // ---- Decide -----------------------------------------------------------------------------------------------------
    Check(Decide(0, true) == nullptr, "decide: a free-threaded device with a deferred context: the thread runs");
    Check(Same(Decide(D3D11_CREATE_DEVICE_SINGLETHREADED, true), "the game's device is single-threaded"),
          "decide: a single-threaded device refuses");
    Check(Same(Decide(0, false), "the device refused a deferred context"), "decide: a refused deferred context refuses");
    Check(Same(Decide(D3D11_CREATE_DEVICE_SINGLETHREADED, false), "the game's device is single-threaded"),
          "decide: the device's threading is named before the deferred context");
    Check(Decide(D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_DEBUG, true) == nullptr,
          "decide: other creation flags do not refuse");
    Check(Same(Decide(0, true, true), "the engine's device is behind a replaced d3d11.dll or dxgi.dll (ENB, ReShade)"),
          "decide: the engine's device over a replaced DLL refuses");
    Check(Same(Decide(0, false, true), "the device refused a deferred context"),
          "decide: the deferred context is named before a replaced DLL");
    Check(SmoothMotionTakesEngineMode(false, false), "smooth motion: a plain install takes engine mode");
    Check(SmoothMotionTakesEngineMode(false, true), "smooth motion: Streamline takes engine mode");
    Check(!SmoothMotionTakesEngineMode(true, false), "smooth motion: ENB or ReShade alone takes the UI pass");
    Check(SmoothMotionTakesEngineMode(true, true), "smooth motion: Streamline or an untrusted chain over a replaced DLL takes engine mode");

    constexpr std::wstring_view kSys = LR"(C:\Windows\System32)";
    Check(!IsReplacedGraphicsDll(LR"(C:\Windows\System32\d3d11.dll)", kSys), "dll: Windows' own d3d11");
    Check(!IsReplacedGraphicsDll(LR"(c:\WINDOWS\system32\DXGI.DLL)", kSys), "dll: Windows' own dxgi, any case");
    Check(!IsReplacedGraphicsDll(LR"(\\?\C:\Windows\System32\d3d11.dll)", kSys), "dll: a long-path prefix");
    Check(!IsReplacedGraphicsDll(LR"(C:\Windows\System32\dxgi.dll)", LR"(C:\Windows\System32\)"), "dll: a trailing slash");
    Check(IsReplacedGraphicsDll(LR"(D:\Steam\Skyrim Special Edition\d3d11.dll)", kSys), "dll: ENB's in the game folder");
    Check(IsReplacedGraphicsDll(LR"(D:\Steam\Skyrim Special Edition\dxgi.dll)", kSys), "dll: ReShade's in the game folder");
    Check(IsReplacedGraphicsDll(LR"(C:\Windows\System32\Other\d3d11.dll)", kSys), "dll: a folder under the system one");
    Check(!IsReplacedGraphicsDll(LR"(D:\Steam\Skyrim Special Edition\d3dcompiler_47.dll)", kSys), "dll: other names are not asked about");
    Check(!IsReplacedGraphicsDll(L"d3d11.dll", kSys), "dll: a bare name has no folder to judge");

    // ---- Main-menu pages ----------------------------------------------------------------
    Check(StartsAtMainMenu(true, true, true), "start: the page thread starts at the main menu for a main-menu page");
    Check(!StartsAtMainMenu(false, true, true), "start: not once it is refused or already running");
    Check(!StartsAtMainMenu(true, false, true), "start: not with no main-menu page");
    Check(!StartsAtMainMenu(true, true, false), "start: not once the main menu has closed");
    Check(MainMenuAskOpens(true, true, true, false), "ask: opens the page at the main menu");
    Check(!MainMenuAskOpens(false, true, true, false), "ask: not without the page thread");
    Check(!MainMenuAskOpens(true, false, true, false), "ask: not away from the main menu");
    Check(!MainMenuAskOpens(true, true, false, false), "ask: not before the main thread takes over Present");
    Check(!MainMenuAskOpens(true, true, true, true), "ask: not on a dead overlay");
    Check(InGameAskOpens(true, true, false, true, false), "in game: opens the page while the renderer comes up");
    Check(!InGameAskOpens(false, true, false, true, false), "in game: not before the host is ready");
    Check(!InGameAskOpens(true, false, false, true, false), "in game: not before the world is ready");
    Check(!InGameAskOpens(true, true, true, true, false), "in game: not during a load");
    Check(!InGameAskOpens(true, true, false, false, false), "in game: not before the main thread takes over Present");
    Check(!InGameAskOpens(true, true, false, true, true), "in game: not on a dead overlay");
    Check(ViewShowsNow(false, true, true, false), "view: a main-menu page shows at the first main menu");
    Check(ViewShowsNow(false, true, true, true), "view: and on a return to it");
    Check(ViewShowsNow(false, true, false, false), "view: and through the load");
    Check(ViewShowsNow(false, true, false, true), "view: and in the game");
    Check(!ViewShowsNow(false, false, true, false), "view: another page waits at the first main menu");
    Check(!ViewShowsNow(false, false, false, false), "view: and through the load, until the first in-game frame");
    Check(ViewShowsNow(false, false, false, true), "view: and shows in the game");
    Check(!ViewShowsNow(false, false, true, true), "view: and is not drawn over a return to the main menu");
    Check(ViewShowsNow(true, false, true, true), "view: without the page thread every view shows, as before");

    // ---- Loading-screen pages (1.10.0) -------------------------------------------------------------------------------
    // ViewShowsNow(pageThreadOff, menuPage, mainMenuOpen, viewsReleased, loadingPage, loadingMenuOpen)
    Check(ViewShowsNow(false, false, true, false, true, true), "loading view: shows on the first load's loading screen");
    Check(ViewShowsNow(false, false, false, false, true, true), "loading view: and once the main menu has closed");
    Check(ViewShowsNow(false, false, false, true, true, true), "loading view: and on a load in the game");
    Check(!ViewShowsNow(false, false, true, false, true, false), "loading view: not at the main menu itself");
    Check(!ViewShowsNow(false, false, true, true, true, false), "loading view: nor over a return to it");
    Check(ViewShowsNow(false, false, false, true, true, false), "loading view: in the game, as any view (the mod hides it)");
    Check(!ViewShowsNow(false, false, true, false, false, true), "loading view: another view does not show on a loading screen at the first load");
    Check(ViewShowsNow(false, false, false, true, false, false) == ViewShowsNow(false, false, false, true),
          "loading view: the default arguments leave every other view as it was");
    Check(!ViewShowsNow(false, false, true, false, false, false) && ViewShowsNow(false, true, true, false, false, false),
          "loading view: main-menu pages are unchanged");
    // LoadingScreenDraws(pageThreadOn, settingOn, loadingMenuOpen, anyLoadingPage, engineComposite, untrustedChain)
    Check(LoadingScreenDraws(true, true, true, true, false, false), "loading draw: the loading screen draws an opted-in view");
    Check(!LoadingScreenDraws(false, true, true, true, false, false), "loading draw: never without the page thread (Ultralight would be on the main thread)");
    Check(!LoadingScreenDraws(true, false, true, true, false, false), "loading draw: not with loadingScreenPages false");
    Check(!LoadingScreenDraws(true, true, false, true, false, false), "loading draw: not on another foreign-thread frame (the first main-menu frames)");
    Check(!LoadingScreenDraws(true, true, true, false, false, false), "loading draw: not when no view opted in (loading screens as before)");
    Check(!LoadingScreenDraws(true, true, true, true, true, false), "loading draw: not in engine mode");
    Check(!LoadingScreenDraws(true, true, true, true, false, true), "loading draw: not behind a swapchain that refused its device");
    Check(StartsAtMainMenu(true, true, true), "start: a loading-screen page starts the page thread at the main menu as a main-menu page does");

    // ---- Handoff: a page of uneven weight ---------------------------------------------------------------------------
    {
        Handoff<Packet> handoff;
        Check(handoff.Valid(), "handoff: it has the event that paces the page thread");
        Producer pr;
        pr.handoff = &handoff;
        pr.stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        HANDLE t = StartThread(&ProducerMain, &pr, 8, L"pagethread_test producer");
        Check(t != nullptr, "start: the thread starts");
        std::vector<int> seen;
        std::size_t maxPending = 0;
        double worstTake = 0;
        for (int round = 0; round < 600; ++round) {
            maxPending = std::max(maxPending, handoff.Pending());
            const auto t0 = Clock::now();
            handoff.Go();
            auto got = handoff.TakeAll();
            worstTake = std::max(worstTake, MsSince(t0));
            for (auto& p : got) seen.push_back(p->serial);
            Sleep(16);
        }
        SetEvent(pr.stop);
        handoff.Go();   // wakes a producer waiting for its next frame
        WaitForSingleObject(t, INFINITE);
        for (auto& p : handoff.TakeAll()) seen.push_back(p->serial);
        bool inOrder = static_cast<int>(seen.size()) == pr.made;
        for (std::size_t i = 0; inOrder && i < seen.size(); ++i) inOrder = seen[i] == static_cast<int>(i);
        std::printf("      %d frames made, %zu taken, at most %zu waiting, the slowest Go+TakeAll %.3f ms\n", pr.made,
                    seen.size(), maxPending, worstTake);
        Check(pr.made > 100, "handoff: the page thread made frames");
        Check(inOrder, "handoff: every frame reaches the game thread exactly once, in order (none dropped)");
        Check(maxPending <= 2, "handoff: at most two frames ever wait");
        Check(worstTake < 1.0, "handoff: the game thread's Go and TakeAll never take a millisecond");
        CloseHandle(t);
        CloseHandle(pr.stop);
    }

    // ---- Handoff: a page that never comes back ---------------------------------------------------------------------
    {
        Handoff<Packet> handoff;
        Producer pr;
        pr.handoff = &handoff;
        pr.stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        pr.stuck = true;
        HANDLE t = StartThread(&ProducerMain, &pr, 8, L"pagethread_test stuck producer");
        double worst = 0;
        std::size_t taken = 0;
        for (int round = 0; round < 100; ++round) {
            const auto t0 = Clock::now();
            handoff.Go();
            taken += handoff.TakeAll().size();
            worst = std::max(worst, MsSince(t0));
            Sleep(5);
        }
        Check(worst < 1.0 && taken == 0, "handoff: a stuck page thread never holds the game thread up");
        SetEvent(pr.stop);
        WaitForSingleObject(t, INFINITE);
        CloseHandle(t);
        CloseHandle(pr.stop);
    }

    // ---- WaitGo: the stop event and the timeout ----------------------------------------------------------------------
    {
        Handoff<Packet> handoff;
        HANDLE stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        Check(!handoff.WaitGo(stop, 0), "wait: no Go yet is a false after the timeout");
        handoff.Go();
        handoff.Go();
        Check(handoff.WaitGo(stop, 0), "wait: a Go wakes the page thread");
        Check(!handoff.WaitGo(stop, 0), "wait: two Gos before a wait are one frame, not two");
        handoff.Go();
        SetEvent(stop);
        Check(!handoff.WaitGo(stop, INFINITE), "wait: a set stop event wins over a pending Go");
        Check(handoff.WaitGo(nullptr, 0), "wait: with no stop event, the pending Go still wakes it");
        CloseHandle(stop);
    }

    // ---- A fault inside a held lock -----------------------------------------------------------------------------
    {
        FaultRun plain{ &FaultHoldingPlain, false, false, false };
        RunOnThread(plain);
        const bool stillHeld = !g_plain.try_lock();
        if (!stillHeld) g_plain.unlock();
        Check(plain.faulted && stillHeld,
              "fault: a plain mutex a faulting thread held stays held after its SEH guard (no destructor ran, /EHsc)");

        FaultRun owned{ &FaultHoldingOwned, true, false, false };
        RunOnThread(owned);
        const bool free = g_owned.try_lock();
        if (free) g_owned.unlock();
        Check(owned.faulted && owned.released && free,
              "fault: an OwnedMutex the faulting thread still held is given back by its guard");

        HANDLE held = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        HANDLE t = CreateThread(nullptr, 0, &HoldOwned, held, 0, nullptr);
        WaitForSingleObject(held, INFINITE);
        const bool releasedOther = g_owned.ReleaseIfHeldByThisThread();
        const bool otherStillHolds = !g_owned.try_lock();
        if (!otherStillHolds) g_owned.unlock();
        Check(!releasedOther && otherStillHolds, "fault: another thread's hold is never released by mistake");
        WaitForSingleObject(t, INFINITE);
        CloseHandle(t);
        CloseHandle(held);
    }

    std::printf("%d check(s) failed\n", s_failed);
    return s_failed ? 1 : 0;
}
