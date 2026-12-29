#pragma once
// The page thread (1.7.0, "pageThread"): whether it may run, and how a page frame reaches the game thread. With it on,
// a thread of Magelight's own owns Ultralight and records each frame's GPU work (as async driver frames, or with
// pageGpu "deferred" into a deferred context); the game thread, at Present, takes every finished frame (TakeAll) and at
// once lets the page thread start the next one (Go), then runs what the taken frames recorded in order and composites
// the newest while that one records. The page
// thread makes at most one frame per Go and the game thread takes them all, so none is dropped (each carries uploads
// later frames build on) and at most a couple ever wait. The game thread never waits on the page thread: TakeAll and
// Go hold only the queue's own lock, for a swap. Windows and the standard library only, so tools/pagethread-test runs
// it on the desktop.

#ifndef NOMINMAX
#define NOMINMAX   // a no-op when <windows.h> came first; otherwise keeps std::min / std::max usable
#endif
#include <windows.h>
#include <d3d11.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cwctype>
#include <memory>
#include <mutex>
#include <string_view>
#include <utility>
#include <vector>

namespace Magelight::PageThread {

    // Hidden first loads on either frame path. A show always gets the frame to itself.
    // After a second keep making progress even on slow frames, without starting the
    // whole remaining batch together. Only pair loads when the last update was cheap.
    inline constexpr double kCatchUpMs = 1000.0;
    inline constexpr int kHiddenSlots = 3;

    // Only queued first loads hold a slot. Expiry lets the queue progress even if a
    // page never signals DOM ready or failure. It does not cancel the page.
    struct HiddenInit {
        using Clock = std::chrono::steady_clock;
        Clock::time_point deadline{};

        void Start(Clock::time_point now) { deadline = now + std::chrono::seconds(2); }
        void Finish() { deadline = {}; }
        bool Pending(Clock::time_point now, int& expired)
        {
            if (deadline == Clock::time_point{}) return false;
            if (now < deadline) return true;
            Finish();
            ++expired;
            return false;
        }
    };

    inline constexpr int HiddenLoadLimit(double batchMs, double sinceLoadMs, bool settled,
                                         double updateMs, double budgetMs, bool immediate, int pending = 0)
    {
        if (immediate || pending >= kHiddenSlots) return 0;
        if (batchMs >= kCatchUpMs) return settled && updateMs < budgetMs && pending + 1 < kHiddenSlots ? 2 : 1;
        return sinceLoadMs >= 100.0 || (settled && updateMs < budgetMs) ? 1 : 0;
    }

    // Independent of PagePeak: the largest pre-update cost can be hidden by a
    // different frame with a particularly expensive Update or Render.
    struct WorkPeak {
        double total = 0, setup = 0, loads = 0, lifecycle = 0, input = 0, bridge = 0, images = 0;

        void Observe(double ms, double setupEnd, double loadsEnd, double lifecycleEnd, double inputEnd, double bridgeEnd)
        {
            if (ms > total)
                *this = { ms, setupEnd, loadsEnd - setupEnd, lifecycleEnd - loadsEnd, inputEnd - lifecycleEnd,
                          bridgeEnd - inputEnd, ms - bridgeEnd };
        }
    };

    struct PagePeak {
        double total = 0, work = 0, update = 0, render = 0;
        std::uint64_t prepaint = 0;
        bool backlog = false;

        void Observe(double w, double u, double r, std::uint64_t pre, bool full)
        {
            const double ms = w + u + r;
            if (ms > total) *this = { ms, w, u, r, pre, full };
        }
    };

    // Magelight.json "pageThread": Off (the in-frame path), Wanted (the default, not yet checked against the device),
    // On (running). VR never asks for it (the setting is ignored there when it is read).
    enum class Mode { Off, Wanted, On };

    // Whether render init runs ahead of the world: the page thread is still to start, at the main menu, for a main-menu
    // page.
    inline bool StartsAtMainMenu(bool pageThreadWanted, bool anyMenuPage, bool mainMenuOpen)
    {
        return pageThreadWanted && anyMenuPage && mainMenuOpen;
    }

    // Whether a UI-mode request at the main menu opens its page. Before the main thread takes over Present no frame
    // would run the page, so the request is refused as it always was.
    inline bool MainMenuAskOpens(bool pagesAvailable, bool mainMenuOpen, bool mainThreadPresents, bool renderDead)
    {
        return pagesAvailable && mainMenuOpen && mainThreadPresents && !renderDead;
    }

    // Whether a UI-mode request in the game opens its page while the renderer is still to come up: with the world
    // ready, no loading screen up and the main thread presenting, the next frame starts it, and a renderer that cannot
    // start ends UI mode. Before the world, during a load or before the main thread takes over Present no frame would
    // start it, so the request is refused as it always was.
    inline bool InGameAskOpens(bool hostReady, bool worldReady, bool loadingMenuOpen, bool mainThreadPresents,
                               bool renderDead)
    {
        return hostReady && worldReady && !loadingMenuOpen && mainThreadPresents && !renderDead;
    }

    // Whether a view counts as shown now. Without the page thread every view does, as before main-menu pages. With it a
    // main-menu page always does; a loading-screen page (1.10.0) does while the Loading Menu is open; any other waits
    // for the first in-game frame (viewsReleased) and is not drawn over the main menu, a return to it included.
    inline bool ViewShowsNow(bool pageThreadOff, bool menuPage, bool mainMenuOpen, bool viewsReleased,
                             bool loadingPage = false, bool loadingMenuOpen = false)
    {
        return pageThreadOff || menuPage || (loadingPage && loadingMenuOpen) || (!mainMenuOpen && viewsReleased);
    }

    // Loading-screen pages (1.10.0). Whether a Present on a thread other than the game's main thread draws the
    // loading-screen views: the engine presents its loading screens from a thread of its own, which never touches
    // Ultralight, so only with the page thread running (it owns Ultralight and keeps painting through the load), the
    // player's switch on (Magelight.json "loadingScreenPages"), the Loading Menu open and some view made a
    // loading-screen page.
    // Never in engine mode (Present is not ours to draw into there) or behind a swapchain that refused its device (the
    // draw would go through the engine's framebuffer, read from that thread). Flat only: VR never has the page thread.
    inline bool LoadingScreenDraws(bool pageThreadOn, bool settingOn, bool loadingMenuOpen, bool anyLoadingPage,
                                   bool engineComposite, bool untrustedChain)
    {
        return pageThreadOn && settingOn && loadingMenuOpen && anyLoadingPage && !engineComposite && !untrustedChain;
    }

    inline bool SameIgnoringCase(std::wstring_view a, std::wstring_view b)
    {
        if (a.size() != b.size()) return false;
        for (std::size_t i = 0; i < a.size(); ++i)
            if (std::towlower(a[i]) != std::towlower(b[i])) return false;
        return true;
    }

    // Whether a loaded module is a d3d11.dll or dxgi.dll other than Windows' own, ENB's and ReShade's usual names. The
    // test is the system folder, not the game's: such a DLL can sit elsewhere (MO2's overwrite, a Root folder).
    inline bool IsReplacedGraphicsDll(std::wstring_view modulePath, std::wstring_view systemDir)
    {
        if (modulePath.starts_with(LR"(\\?\)")) modulePath.remove_prefix(4);
        while (!systemDir.empty() && (systemDir.back() == L'\\' || systemDir.back() == L'/')) systemDir.remove_suffix(1);
        const std::size_t slash = modulePath.find_last_of(L"\\/");
        if (slash == std::wstring_view::npos) return false;
        const std::wstring_view name = modulePath.substr(slash + 1);
        if (!SameIgnoringCase(name, L"d3d11.dll") && !SameIgnoringCase(name, L"dxgi.dll")) return false;
        return !SameIgnoringCase(modulePath.substr(0, slash), systemDir);
    }

    // Whether Smooth Motion takes engine mode under composite "auto". Engine mode keeps Streamline's wrapper objects
    // away from the engine's, or the device is lost; a swapchain that cannot be trusted has never had the UI pass.
    // Behind a replaced d3d11.dll or dxgi.dll with neither, the engine's device cannot carry the deferred path (Decide)
    // and the UI pass draws without flicker on ENB.
    inline bool SmoothMotionTakesEngineMode(bool graphicsDllReplaced, bool streamlineOrUntrustedChain)
    {
        return !graphicsDllReplaced || streamlineOrUntrustedChain;
    }

    // Why the page thread cannot run on this device, for the log line, or null when it can. A single-threaded device
    // may not be used from a second thread; a device (or a wrapper of one) that refuses a deferred context leaves the
    // driver nothing to record into; the ENGINE's device behind a replaced d3d11.dll or dxgi.dll faults on the first
    // shader recorded under ENB (the swapchain's device there does not). Named in that order. pageGpu async records
    // no deferred context, so it passes the last two as clear.
    inline const char* Decide(UINT deviceCreationFlags, bool deferredContextOk, bool engineDeviceOverReplacedDll = false)
    {
        if (deviceCreationFlags & D3D11_CREATE_DEVICE_SINGLETHREADED) return "the game's device is single-threaded";
        if (!deferredContextOk) return "the device refused a deferred context";
        if (engineDeviceOverReplacedDll) return "the engine's device is behind a replaced d3d11.dll or dxgi.dll (ENB, ReShade)";
        return nullptr;
    }

    // A mutex that knows which thread holds it. The host is built /EHsc, so when the page thread's SEH guard catches a
    // fault no C++ destructor runs on the way out: a lock_guard inside the page work never unlocks, and the page
    // thread then parks holding it, where the next game-thread lock would wait forever (a hung game where the frame
    // path only lost the overlay). The guard gives back what its thread still holds (ReleaseIfHeldByThisThread).
    // Otherwise it is a std::mutex: lock_guard, unique_lock and try_to_lock all work on it.
    class OwnedMutex {
    public:
        void lock()
        {
            m_.lock();
            owner_.store(GetCurrentThreadId(), std::memory_order_relaxed);
        }
        bool try_lock()
        {
            if (!m_.try_lock()) return false;
            owner_.store(GetCurrentThreadId(), std::memory_order_relaxed);
            return true;
        }
        void unlock()
        {
            owner_.store(0, std::memory_order_relaxed);
            m_.unlock();
        }
        // After a fault: unlocks it when the calling thread holds it (only the holder ever reads its own id here).
        bool ReleaseIfHeldByThisThread()
        {
            if (owner_.load(std::memory_order_relaxed) != GetCurrentThreadId()) return false;
            unlock();
            return true;
        }

    private:
        std::mutex         m_;
        std::atomic<DWORD> owner_{ 0 };
    };

    // Finished page frames, from the page thread to the game thread. Made once and never destroyed by the host (its
    // packets may hold D3D references at process exit).
    template <class Packet>
    class Handoff {
    public:
        Handoff() : m_go(CreateEventW(nullptr, FALSE, FALSE, nullptr)) {}
        ~Handoff()
        {
            if (m_go) CloseHandle(m_go);
        }
        Handoff(const Handoff&) = delete;
        Handoff& operator=(const Handoff&) = delete;

        // False when its event could not be made: nothing would pace the page thread, so it must not run.
        bool Valid() const { return m_go != nullptr; }

        // Page thread: a finished frame.
        void Push(std::unique_ptr<Packet> packet)
        {
            std::lock_guard<std::mutex> lk(m_mx);
            m_packets.push_back(std::move(packet));
        }

        // Game thread: every finished frame, oldest first.
        std::vector<std::unique_ptr<Packet>> TakeAll()
        {
            std::vector<std::unique_ptr<Packet>> out;
            std::lock_guard<std::mutex> lk(m_mx);
            out.swap(m_packets);
            return out;
        }

        // Game thread: the page thread may make its next frame. Gos made before it wakes are one frame.
        void Go()
        {
            if (m_go) SetEvent(m_go);
        }

        // Page thread: true once a Go came; false when `stop` (may be null) is set first or `ms` passed. A set stop
        // wins over a pending Go, which stays pending. The host waits with no stop and no timeout; the stop and the
        // timeout serve tools/pagethread-test.
        bool WaitGo(HANDLE stop, DWORD ms)
        {
            if (!m_go) return false;
            if (!stop) return WaitForSingleObject(m_go, ms) == WAIT_OBJECT_0;
            const HANDLE both[2] = { stop, m_go };
            return WaitForMultipleObjects(2, both, FALSE, ms) == WAIT_OBJECT_0 + 1;
        }

        std::size_t Pending() const
        {
            std::lock_guard<std::mutex> lk(m_mx);
            return m_packets.size();
        }

    private:
        HANDLE                               m_go;
        mutable std::mutex                   m_mx;
        std::vector<std::unique_ptr<Packet>> m_packets;
    };

    // Game thread, at Present: run a page frame's recorded list on the game's immediate context. TRUE has Direct3D
    // save the game's whole pipeline state first and put it back after: FALSE would leave the context cleared to its
    // defaults, and the game's renderer, which binds again only what it thinks changed, would draw with its own
    // bindings gone (tools/deferred-test, the state case). The list starts from the default state either way, so a
    // predicate the game left set cannot drop one of its uploads.
    inline void RunRecordedList(ID3D11DeviceContext* immediate, ID3D11CommandList* list)
    {
        immediate->ExecuteCommandList(list, TRUE);
    }

    // A thread of Magelight's own: `stackMb` of reserved stack, named for crash logs and debuggers. The handle is the
    // caller's to keep; the host never joins it (the process ends it at exit). SetThreadDescription (Windows 10 1607)
    // is looked up, not imported: an import would keep the host DLL from loading at all on an older Windows.
    inline HANDLE StartThread(LPTHREAD_START_ROUTINE fn, void* arg, int stackMb, const wchar_t* name)
    {
        HANDLE t = CreateThread(nullptr, static_cast<SIZE_T>(stackMb) << 20, fn, arg, STACK_SIZE_PARAM_IS_A_RESERVATION,
                                nullptr);
        using DescribeFn = HRESULT(WINAPI*)(HANDLE, PCWSTR);
        static const auto describe = reinterpret_cast<DescribeFn>(
            reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetThreadDescription")));
        if (t && name && describe) describe(t, name);
        return t;
    }

}  // namespace Magelight::PageThread
