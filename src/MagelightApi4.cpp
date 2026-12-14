// API v4 — the mod registry behind api/MagelightUI_API.h's MagelightApi4.
//
// Everything a consumer creates is scoped to a ModId: views (owner map),
// listeners (user pointer), texture images (namespaced name), UI-mode
// ownership, the per-mod error string and the per-mod event sink.
//
// Ownership of UI mode is decided where entry is decided — on the game
// thread, by the host — and mirrored here from the UIModeEntered/Exited/
// Refused events. RequestUIMode only latches a PENDING request so a second
// caller in the posted-entry window is told Busy; a refusal clears the latch and
// tells the requester (Event::UIModeRefused). This layer therefore never
// holds an ownership claim the host does not agree with (0.10.1 review fix:
// the 0.10.0 skeleton claimed before entry and could wedge every mod Busy).
//
// Delivery threads: GameThread mods get events as posted SKSE tasks (never
// inside a lock). RenderThread mods are called inline on the EMITTING
// thread (render thread for page/console/resize events, the page thread with
// pageThread; game thread for UI-mode events; the requester's thread for
// FocusDenied) under a small SEH
// guard, so one mod's fault disables that mod's sink, not the overlay.

#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>

#include "Magelight.h"
#include "MagelightSysInfo.h"
#include "MagelightApi4.h"
#include "MagelightSound.h"
#include "MagelightVR.h"
#include "MagelightDevWatch.h"
#include "MagelightFiles.h"
#include "MagelightLauncher.h"
#include "MagelightGameTask.h"
#include "CxxThrowCore.h"
#include "FocusShareCore.h"
#include "LauncherCore.h"
#include "HitTestCore.h"
#include "PageRootCore.h"

#include <windows.h>
#include "PathTextCore.h"   // after windows.h

#include <algorithm>
#include <atomic>
#include <cctype>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <deque>
#include <filesystem>
#include <fstream>
#include <set>

namespace Magelight::Api4 {

    using namespace MAGELIGHT_API;

    namespace {

        constexpr std::size_t kMaxSlugLen = 32;   // leaves room for "<slug>.<image>" under the 64-char image-name cap
        constexpr std::size_t kMaxImageNameLen = 64;

        struct ViewRec {
            std::string name;
            std::string htmlPath;   // registry-owned storage behind GetViewInfo's pointers
            // 1.11.0: the view's row in the mod list (SetViewLauncherEntry). title "" = the mod's display name.
            bool listed = false;
            bool listedPause = false;
            std::string listedTitle;
            std::string listedIcon;   // absolute path, UTF-8; "" = none
            MAGELIGHT_API::LauncherOpenFn listedOpen = nullptr;   // null = the host opens the view
            void* listedUser = nullptr;
        };

        struct Mod {
            ModId id = 0;
            std::string modId;
            std::string displayName;
            std::uint32_t version = 0;
            CallbackThread thread = CallbackThread::GameThread;
            EventFn onEvent = nullptr;
            LogFn onLog = nullptr;
            void* user = nullptr;
            std::string lastError;
            std::string sessionName;   // "" = shared default session; else per-mod persistent
            bool manifestOnly = false; // registered from a manifest, no DLL attached yet
            std::string manifestDir;   // the folder a manifest mod came from ("" otherwise)
            // Papyrus has no caller identity, so the script tier may act only
            // on mods no plugin registered: set for a Papyrus registration and
            // a manifest mod, cleared when a DLL adopts the manifest mod.
            bool scriptOwned = false;
            Magelight::NetLevel net = Magelight::NetLevel::File;   // NetworkPolicy, pushed to every view of the mod
            bool netChosen = false;   // SetNetworkPolicy was called: a manifest that joins the mod later keeps it
            Magelight::CursorSet cursor;   // 0.31.0: the manifest's default cursor, pushed to every view of the mod
            std::vector<std::filesystem::path> pageRoots;   // 1.9.2 AddPageRoot, Normalize'd; served at `net`
            std::vector<std::filesystem::path> readFolders;   // 1.12.0 manifest "readFolders", relative to Data
            std::map<ViewId, ViewRec> views;
            MAGELIGHT_API::AccessibilityFn a11yFn = nullptr;   // 1.10.0 SetAccessibilityListener
            void* a11yUser = nullptr;
            // Generation token: queued game-thread deliveries check it, so an
            // event queued just before UnregisterMod never reaches a freed user.
            std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);
        };

        // What Deliver needs — snapshotted under the lock, used outside it.
        struct Sink {
            ModId id = 0;
            std::string modId;
            CallbackThread thread = CallbackThread::GameThread;
            EventFn fn = nullptr;
            void* user = nullptr;
            std::shared_ptr<std::atomic<bool>> alive;
        };

        std::mutex s_mutex;
        std::map<ModId, Mod> s_mods;
        std::map<ViewId, ModId> s_viewOwner;
        ModId s_nextMod = 1;
        ModId s_uiOwner = 0;      // mirrored from UIModeEntered/Exited (0 = none / a v1-v3 or host view)
        // The image base of s_uiOwner's DLL, for the polled-key filter, which runs on any thread and must not lock.
        std::atomic<const void*> s_uiOwnerModule{ nullptr };
        // Polled keys (1.8.0, PolledKeysCore.h): each view's SetViewPolledKeys rule, and the kUIModeFlagPassPolledKeys
        // of the pending request and of the mode it entered. s_uiPolledRule is what the filter reads, on any thread,
        // without s_mutex: the UI-mode view's rule, the pass-everything rule for the flag, or null (hide every key).
        std::map<ViewId, std::shared_ptr<const PolledKeys::Rule>> s_polledRules;
        bool s_uiPendingPassKeys = false;
        bool s_uiPassKeys = false;
        // A switch's flag, by the view it moves to, until its UIModeSwitched (taken) or UIModeRefused (dropped): the
        // view that holds UI mode until then keeps its own rule.
        std::map<ViewId, bool> s_uiSwitchPassKeys;
        std::atomic<std::shared_ptr<const PolledKeys::Rule>> s_uiPolledRule;
        ViewId s_uiPending = 0;   // a RequestUIMode whose game-thread entry has not been decided yet
        // The posted entry of s_uiPending, set with it under s_mutex, so CancelUIModeRequest can withdraw it (1.1.0).
        std::uint64_t s_uiPendingTicket = 0;
        // The posted exit of the holder's last ReleaseUIMode, until UIModeExited; a kUIModeFlagReclaim request of
        // that mod withdraws it (1.1.0).
        std::uint64_t s_uiExitTicket = 0;
        ModId s_uiExitMod = 0;
        bool s_sinkInstalled = false;

        // kUIModeFlagQueue: requests waiting for the holder to release, FIFO.
        struct Queued { ViewId view; std::uint32_t flags; };
        std::deque<Queued> s_uiQueue;
        void DropQueuedLocked(ViewId view)
        {
            for (auto it = s_uiQueue.begin(); it != s_uiQueue.end();)
                it = (it->view == view) ? s_uiQueue.erase(it) : it + 1;
        }

        // The module of a mod's callbacks (its event handler, else its log sink); a manifest-only or Papyrus mod has
        // neither and so no module. Call after every write of s_uiOwner, under s_mutex.
        void PublishUiOwnerLocked()
        {
            const void* base = nullptr;
            if (const auto it = s_mods.find(s_uiOwner); s_uiOwner != 0 && it != s_mods.end()) {
                const void* code = it->second.onEvent ? reinterpret_cast<const void*>(it->second.onEvent)
                                                      : reinterpret_cast<const void*>(it->second.onLog);
                PVOID image = nullptr;
                if (code && RtlPcToFileHeader(const_cast<void*>(code), &image)) base = image;
            }
            s_uiOwnerModule.store(base);
        }

        // uiView = the view holding UI mode, 0 for none. Call under s_mutex after a change to the mode, its flag or the
        // view's rule.
        void PublishPolledRuleLocked(ViewId uiView)
        {
            static const auto kPassAll = std::make_shared<const PolledKeys::Rule>();
            std::shared_ptr<const PolledKeys::Rule> rule;
            if (uiView != 0) {
                if (s_uiPassKeys) rule = kPassAll;
                else if (const auto it = s_polledRules.find(uiView); it != s_polledRules.end()) rule = it->second;
            }
            s_uiPolledRule.store(std::move(rule));
        }

        void DrainUIQueue();
        std::vector<std::pair<std::string, std::uint32_t>> s_tooOld;   // HostTooOld refusals (version gate)

        std::map<std::string, std::uint32_t> s_hotkeyOverrides;   // "modid/view" (lower) -> code, 0 = disabled

        // BindHotkey registry: one binding per DX scancode, process-wide.
        struct Hotkey { ViewId view; std::uint32_t action; };
        std::map<std::uint32_t, Hotkey> s_hotkeys;
        void DropHotkeysLocked(ViewId view)
        {
            for (auto it = s_hotkeys.begin(); it != s_hotkeys.end();)
                it = (it->second.view == view) ? s_hotkeys.erase(it) : std::next(it);
        }

        constexpr std::uint32_t kHostVersionNumber =
            PackVersion(PLUGIN_VERSION_MAJOR, PLUGIN_VERSION_MINOR, PLUGIN_VERSION_PATCH);

        bool ValidSlug(const char* s)
        {
            if (!s || !*s) return false;
            std::size_t n = 0;
            bool anyAlnum = false;
            for (const char* p = s; *p; ++p) {
                const unsigned char c = static_cast<unsigned char>(*p);
                if (!(std::isalnum(c) || c == '_' || c == '.' || c == '-')) return false;
                if (std::isalnum(c)) anyAlnum = true;
                if (++n > kMaxSlugLen) return false;
            }
            // A slug becomes a directory name (persistent session storage
            // under cache_path/<slug>): refuse the spellings that are not
            // names on Windows — dot-only ("." / ".." is traversal, reachable
            // from a manifest modId), a trailing dot (the OS strips it, so
            // "mod" and "mod." would collide), and the device basenames
            // (matched on the part before the first dot, case-insensitively).
            if (!anyAlnum || s[n - 1] == '.') return false;
            static const char* const kReserved[] = {
                "con", "prn", "aux", "nul",
                "com1", "com2", "com3", "com4", "com5", "com6", "com7", "com8", "com9",
                "lpt1", "lpt2", "lpt3", "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9"
            };
            std::size_t baseLen = 0;
            while (baseLen < n && s[baseLen] != '.') ++baseLen;
            for (const char* r : kReserved) {
                std::size_t i = 0;
                for (; i < baseLen && r[i]; ++i)
                    if (std::tolower(static_cast<unsigned char>(s[i])) != r[i]) break;
                if (i == baseLen && !r[i]) return false;
            }
            return true;
        }

        std::string Lower(std::string s)
        {
            for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return s;
        }

        // s_mutex held.
        Mod* FindLocked(ModId id)
        {
            auto it = s_mods.find(id);
            return it == s_mods.end() ? nullptr : &it->second;
        }
        // s_mutex held.
        ModId OwnerLocked(ViewId view)
        {
            auto it = s_viewOwner.find(view);
            return it == s_viewOwner.end() ? 0 : it->second;
        }
        ModId OwnerOf(ViewId view)
        {
            std::lock_guard<std::mutex> lk(s_mutex);
            return OwnerLocked(view);
        }
        Sink SinkOf(const Mod& m)
        {
            return Sink{ m.id, m.modId, m.thread, m.onEvent, m.user, m.alive };
        }

        // Pushes a mod's network level to views outside s_mutex (the host's
        // view lock must never nest in it), then repeats with the stored
        // level while a concurrent SetNetworkPolicy changed it meanwhile, so
        // the last level each view receives is the one the mod holds.
        void PushNetLevel(ModId mod, std::vector<ViewId> views, Magelight::NetLevel level)
        {
            for (;;) {
                for (const ViewId v : views) Magelight::SetViewNetworkLevel(v, level);
                std::lock_guard<std::mutex> lk(s_mutex);
                const Mod* m = FindLocked(mod);
                if (!m || m->net == level) return;
                level = m->net;
                views.clear();
                for (const auto& [id, rec] : m->views) views.push_back(id);
            }
        }

        // Serves the mod's page roots at its network level. Reads again after serving: a SetNetworkPolicy or
        // AddPageRoot that ran meanwhile may have served a root at the level read before it, so this serves again
        // until both stood still.
        void PushRootLevels(ModId mod)
        {
            for (;;) {
                std::vector<std::filesystem::path> roots;
                Magelight::NetLevel level;
                {
                    std::lock_guard<std::mutex> lk(s_mutex);
                    const Mod* m = FindLocked(mod);
                    if (!m) return;
                    roots = m->pageRoots;
                    level = m->net;
                }
                for (const auto& r : roots) Magelight::ServePageRoot(r, level);
                std::lock_guard<std::mutex> lk(s_mutex);
                const Mod* m = FindLocked(mod);
                if (!m || (m->net == level && m->pageRoots.size() == roots.size())) return;
            }
        }

        // Every storage jar a plugin has used, kept across sessions: the jar's
        // data stays on disk, so it stays off limits to scripts in a session
        // without that plugin. Lowercase names. s_jarMutex may be taken while
        // s_mutex is held, never the reverse; the file is read and appended
        // with neither held.
        std::mutex s_jarMutex;
        std::set<std::string> s_pluginJars;
        std::once_flag s_pluginJarsLoaded;
        std::mutex s_jarFileMutex;

        // The space keeps the name out of the slug alphabet, so no jar
        // directory under the cache dir can collide with it.
        std::filesystem::path PluginJarsFile()
        {
            const std::filesystem::path dir = Magelight::CacheDirPath();
            return dir.empty() ? dir : dir / L"plugin jars.txt";
        }

        // Never with s_mutex held.
        void LoadPluginJars()
        {
            std::call_once(s_pluginJarsLoaded, [] {
                std::set<std::string> jars;
                if (const auto file = PluginJarsFile(); !file.empty()) {
                    std::ifstream f(file);
                    std::string line;
                    while (std::getline(f, line)) {
                        while (!line.empty() && std::isspace(static_cast<unsigned char>(line.back()))) line.pop_back();
                        if (ValidSlug(line.c_str())) jars.insert(Lower(line));
                    }
                }
                if (!jars.empty())
                    SKSE::log::info("Magelight[v4]: {} plugin storage jar(s) on record; scripts stay out of them", jars.size());
                std::lock_guard<std::mutex> lk(s_jarMutex);
                s_pluginJars.insert(jars.begin(), jars.end());
            });
        }

        bool IsRecordedPluginJar(const std::string& lowerJar)
        {
            std::lock_guard<std::mutex> lk(s_jarMutex);
            return s_pluginJars.count(lowerJar) != 0;
        }

        // Never with s_mutex held (file IO). "" (the default jar) needs no record.
        void RecordPluginJar(const std::string& jar)
        {
            if (jar.empty()) return;
            LoadPluginJars();
            const std::string lower = Lower(jar);
            {
                std::lock_guard<std::mutex> lk(s_jarMutex);
                if (!s_pluginJars.insert(lower).second) return;
            }
            const auto file = PluginJarsFile();
            if (file.empty()) return;
            std::lock_guard<std::mutex> lk(s_jarFileMutex);
            std::error_code ec;
            std::filesystem::create_directories(file.parent_path(), ec);
            std::ofstream f(file, std::ios::app);
            if (f << lower << '\n')
                SKSE::log::info("Magelight[v4]: storage jar '{}' recorded as a plugin's", lower);
            else
                SKSE::log::warn("Magelight[v4]: could not record storage jar '{}' in {}", lower, Magelight::SysInfo::ForLog(file));
        }

        // s_mutex held. A script-owned mod whose storage jar a plugin's pages
        // also use (now or, per the record, in an earlier session) is off
        // limits to scripts: through its views a script could read that
        // storage. The default jar is always such a jar (v1-v3 views and
        // plugins choosing "default" keep theirs there).
        ScriptAccess AccessLocked(const Mod* m)
        {
            if (!m) return ScriptAccess::Unknown;
            if (!m->scriptOwned) return ScriptAccess::PluginMod;
            if (m->sessionName.empty()) return ScriptAccess::PluginJar;
            const std::string jar = Lower(m->sessionName);
            for (const auto& [id, o] : s_mods)
                if (!o.scriptOwned && Lower(o.sessionName) == jar) return ScriptAccess::PluginJar;
            if (IsRecordedPluginJar(jar)) return ScriptAccess::PluginJar;
            return ScriptAccess::Allowed;
        }

        // Record + log a failure. The consumer's onLog runs OUTSIDE the lock
        // (it may call back into this API).
        void SetError(ModId id, const std::string& msg)
        {
            LogFn fn = nullptr;
            void* user = nullptr;
            {
                std::lock_guard<std::mutex> lk(s_mutex);
                if (Mod* m = FindLocked(id)) {
                    m->lastError = msg;
                    fn = m->onLog;
                    user = m->user;
                }
            }
            if (id) SKSE::log::warn("Magelight[v4]: mod {} — {}", id, msg);
            if (fn) fn(2, msg.c_str(), user);
        }

        // Log a warning about a call that succeeded (onLog level 1); lastError stays as it was.
        void Warn(ModId id, const std::string& msg)
        {
            LogFn fn = nullptr;
            void* user = nullptr;
            {
                std::lock_guard<std::mutex> lk(s_mutex);
                if (Mod* m = FindLocked(id)) {
                    fn = m->onLog;
                    user = m->user;
                }
            }
            SKSE::log::warn("Magelight[v4]: mod {} — {}", id, msg);
            if (fn) fn(1, msg.c_str(), user);
        }

        // "<call>: the overlay is disabled for this session (<why>)", the reason when one is known.
        std::string DeadMessage(const char* call)
        {
            const char* why = Magelight::RenderDeadReason();
            std::string msg = std::string(call) + ": the overlay is disabled for this session";
            if (why && *why) msg += std::string(" (") + why + ")";
            return msg;
        }

        Result Fail(ModId id, Result r, const std::string& msg)
        {
            SetError(id, msg);
            return r;
        }

        // SEH boundary for inline (RenderThread) delivery: POD-only frame. A fault disables the sink; a C++ exception
        // ends that call only (CallMod).
        LONG FilterLog(unsigned long code, ModId id)
        {
            SKSE::log::error("Magelight[v4]: mod {} event handler faulted (0x{:08X}) — its sink is disabled",
                id, code);
            return EXCEPTION_EXECUTE_HANDLER;
        }
        bool CallGuardedResult(MAGELIGHT_API::JsResultFn fn, ViewId view, const char* result, const char* exception,
                               void* user, ModId id)
        {
            __try {
                Magelight::CallMod("an EvalJS callback", view, [&] { fn(view, result, exception, user); });
                return true;
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                SKSE::log::error("Magelight[v4]: mod {} EvalJS callback raised an SEH exception — its sink is disabled", id);
                return false;
            }
        }

        bool CallGuardedOpen(MAGELIGHT_API::LauncherOpenFn fn, ViewId view, void* user, ModId id)
        {
            __try {
                Magelight::CallMod("a mod list callback", view, [&] { fn(view, user); });
                return true;
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                SKSE::log::error("Magelight[v4]: mod {} mod list callback raised an SEH exception - its row is removed", id);
                return false;
            }
        }

        bool CallGuarded(EventFn fn, const EventData* ev, void* user, ModId id)
        {
            __try {
                Magelight::CallMod("an event handler", ev->view, [&] { fn(ev, user); });
                return true;
            } __except (FilterLog(GetExceptionCode(), id)) {
                return false;
            }
        }
        void DisableSink(ModId id)
        {
            std::lock_guard<std::mutex> lk(s_mutex);
            if (Mod* m = FindLocked(id)) m->onEvent = nullptr;
        }

        // Deliver one event to one mod on its chosen thread. Never called
        // with s_mutex held. Strings are copied so a queued task owns them.
        void Deliver(const Sink& s, Event type, ViewId view, std::int32_t x, std::int32_t y,
                     std::string detail)
        {
            if (!s.fn || !s.alive || !s.alive->load()) return;
            if (s.thread == CallbackThread::RenderThread) {
                EventData ev{ type, view, x, y, detail.c_str() };
                if (!CallGuarded(s.fn, &ev, s.user, s.id)) DisableSink(s.id);
                return;
            }
            Magelight::GameTask::Post(
                [fn = s.fn, user = s.user, alive = s.alive, id = s.id, type, view, x, y, d = std::move(detail)]() {
                    if (!alive->load()) return;
                    EventData ev{ type, view, x, y, d.c_str() };
                    if (!CallGuarded(fn, &ev, user, id)) DisableSink(id);
                });
        }

        // The host's event sink (render thread for page/console/resize, the page
        // thread with pageThread; the present thread for render death; game thread
        // for UI mode). Routes to the owning mod, the
        // UI-mode owner, or everyone.
        void HostSink(HostEvent type, ViewId view, int x, int y, const char* detail)
        {
            std::string d = detail ? detail : "";
            std::vector<std::pair<Sink, Event>> targets;
            bool drainQueue = false;
            {
                std::lock_guard<std::mutex> lk(s_mutex);
                auto ownerSink = [&](ViewId v, Event ev) {
                    if (Mod* m = FindLocked(OwnerLocked(v))) targets.emplace_back(SinkOf(*m), ev);
                };
                switch (type) {
                case HostEvent::ViewDomReady:   ownerSink(view, Event::ViewDomReady); break;
                case HostEvent::ViewLoadFailed: ownerSink(view, Event::ViewLoadFailed); break;
                case HostEvent::ViewReloaded:   ownerSink(view, Event::ViewReloaded); break;
                case HostEvent::ConsoleMessage: ownerSink(view, Event::ConsoleMessage); break;
                case HostEvent::ViewDestroyed:
                    if (Mod* m = FindLocked(OwnerLocked(view))) {
                        targets.emplace_back(SinkOf(*m), Event::ViewDestroyed);
                        m->views.erase(view);
                    }
                    s_viewOwner.erase(view);
                    s_polledRules.erase(view);
                    if (s_uiPending == view) { s_uiPending = 0; s_uiPendingTicket = 0; }
                    DropQueuedLocked(view);
                    DropHotkeysLocked(view);
                    break;
                case HostEvent::UIModeSwitched:
                    // Same owner by construction (RequestUIMode only switches within a mod).
                    s_uiOwner = OwnerLocked(view);
                    PublishUiOwnerLocked();
                    if (const auto it = s_uiSwitchPassKeys.find(view); it != s_uiSwitchPassKeys.end()) {
                        s_uiPassKeys = it->second;
                        s_uiSwitchPassKeys.erase(it);
                    }
                    PublishPolledRuleLocked(view);
                    ownerSink(view, Event::UIModeEntered);
                    break;
                case HostEvent::UIModeEntered:
                    // The host decided: the entered view's owner (0 for a host/v3 view) holds UI mode.
                    s_uiOwner = OwnerLocked(view);
                    PublishUiOwnerLocked();
                    s_uiPassKeys = s_uiPending == view && s_uiPendingPassKeys;
                    PublishPolledRuleLocked(view);
                    if (s_uiPending == view || s_uiPending != 0) { s_uiPending = 0; s_uiPendingTicket = 0; }
                    if (Mod* m = FindLocked(s_uiOwner)) targets.emplace_back(SinkOf(*m), Event::UIModeEntered);
                    break;
                case HostEvent::UIModeExited:
                    if (Mod* m = FindLocked(s_uiOwner)) targets.emplace_back(SinkOf(*m), Event::UIModeExited);
                    s_uiOwner = 0;
                    PublishUiOwnerLocked();
                    s_uiPassKeys = false;
                    s_uiSwitchPassKeys.clear();
                    PublishPolledRuleLocked(0);
                    s_uiPending = 0;
                    s_uiPendingTicket = 0;
                    s_uiExitTicket = 0;
                    s_uiExitMod = 0;
                    if (!s_uiQueue.empty()) drainQueue = true;
                    break;
                case HostEvent::UIModeRefused:
                    // A refused entry ends its turn: the next queued request is entered or refused in its own.
                    if (s_uiPending == view) {
                        s_uiPending = 0;
                        s_uiPendingTicket = 0;
                        if (!s_uiQueue.empty()) drainQueue = true;
                    }
                    s_uiSwitchPassKeys.erase(view);
                    ownerSink(view, Event::UIModeRefused);
                    break;
                case HostEvent::DisplayResized:
                    for (auto& [id, m] : s_mods) targets.emplace_back(SinkOf(m), Event::DisplayResized);
                    break;
                case HostEvent::KeyFocusGained:
                case HostEvent::KeyFocusLost: {
                    // detail: the other view's mod ("" for none, or a host or v1-v3 view); x stays its id.
                    const Mod* other = FindLocked(OwnerLocked(static_cast<ViewId>(std::strtoull(d.c_str(), nullptr, 10))));
                    d = other ? other->modId : std::string();
                    ownerSink(view, type == HostEvent::KeyFocusGained ? Event::KeyFocusGained : Event::KeyFocusLost);
                    break;
                }
                case HostEvent::RenderDead:
                    for (auto& [id, m] : s_mods) targets.emplace_back(SinkOf(m), Event::RenderDead);
                    break;
                }
            }
            for (auto& [s, ev] : targets) Deliver(s, ev, view, x, y, d);
            // The next queued request enters on a later game-thread task, so
            // the leaving mod's UIModeExited lands first and the host's exit
            // has fully settled.
            if (drainQueue) Magelight::GameTask::Post([]() { DrainUIQueue(); });
        }

        void DrainUIQueue()
        {
            while (true) {
                Queued q{};
                {
                    std::lock_guard<std::mutex> lk(s_mutex);
                    if (s_uiQueue.empty() || Magelight::IsUIModeActive() || s_uiPending) return;
                    q = s_uiQueue.front();
                    s_uiQueue.pop_front();
                }
                const std::string detail = "queued request for view " + std::to_string(q.view);
                if (RequestUIMode(q.view, q.flags & ~kUIModeFlagQueue) == Result::Ok) return;
                SKSE::log::info("Magelight[v4]: {} skipped — {}", detail, LastErrorText(OwnerOf(q.view)));
            }
        }

        void EnsureSink()
        {
            bool install = false;
            {
                std::lock_guard<std::mutex> lk(s_mutex);
                if (!s_sinkInstalled) { s_sinkInstalled = true; install = true; }
            }
            if (install) SetHostEventSink(&HostSink);
        }

    }  // namespace

    // ── Public (served through MagelightApiExport.cpp) ──────────────────────

    namespace {
        // ModDesc.sessionName / manifest "session": nullptr or "" or
        // "isolated" = the mod's own jar (named by its slug); "default" =
        // the shared session v1-v3 views use.
        std::string ResolveSession(const char* requested, const std::string& slug)
        {
            if (!requested || !*requested) return slug;
            const std::string r = Lower(requested);
            if (r == "default") return "";
            if (r == "isolated") return slug;
            return ValidSlug(requested) ? std::string(requested) : slug;
        }
    }

    enum class Registrar { Plugin, Script, Manifest };

    static Result RegisterImpl(const char* modId, const char* displayName, std::uint32_t version,
                               std::uint32_t minHost, CallbackThread thread, EventFn onEvent, LogFn onLog,
                               void* user, const char* sessionName, Registrar by, const char* manifestDir,
                               ModId* outMod, bool* outJoined = nullptr)
    {
        const bool manifest = (by == Registrar::Manifest);
        if (outMod) *outMod = 0;
        if (outJoined) *outJoined = false;
        if (!outMod) return Result::InvalidArgument;
        if (!ValidSlug(modId)) {
            SKSE::log::warn("Magelight[v4]: RegisterMod refused — modId must be 1..{} chars of [A-Za-z0-9_.-] and a valid folder name (not dot-only, dot-terminated or a device name)",
                kMaxSlugLen);
            return Result::InvalidArgument;
        }
        if (minHost > kHostVersionNumber) {
            SKSE::log::warn("Magelight[v4]: RegisterMod('{}') — needs host {} but this is {}",
                modId, minHost, kHostVersionNumber);
            std::lock_guard<std::mutex> lk(s_mutex);
            s_tooOld.emplace_back(modId, minHost);
            return Result::HostTooOld;
        }
        EnsureSink();
        LoadPluginJars();
        Sink sink;
        std::string recordJar;   // a plugin's jar, recorded once the lock is gone
        {
            std::lock_guard<std::mutex> lk(s_mutex);
            const std::string lower = Lower(modId);
            for (auto& [id, m] : s_mods) {
                if (Lower(m.modId) != lower) continue;
                if (m.manifestOnly && !manifest) {
                    // A DLL or a script adopting a manifest mod: attach the sink, keep the views/session.
                    m.manifestOnly = false;
                    m.scriptOwned = (by == Registrar::Script);
                    m.displayName = (displayName && *displayName) ? displayName : m.displayName;
                    m.version = version ? version : m.version;
                    m.thread = thread;
                    m.onEvent = onEvent;
                    m.onLog = onLog;
                    m.user = user;
                    *outMod = m.id;
                    SKSE::log::info("Magelight[v4]: mod {} ('{}') adopted by a {} — {} manifest view(s) from {}, events on the {} thread",
                        m.id, m.modId, m.scriptOwned ? "script" : "plugin", m.views.size(), m.manifestDir,
                        m.thread == CallbackThread::RenderThread ? "emitting" : "game");
                    if (by == Registrar::Plugin) recordJar = m.sessionName;
                    sink = SinkOf(m);
                    break;
                }
                // SKSE sends kDataLoaded in plugin load order, so a DLL whose name sorts before Magelight.dll can
                // register its slug before the manifests are read: the manifest's views join that plugin's mod, as
                // if the plugin had adopted them. The plugin's session and network choice stand, and its name and
                // version unless it gave none (RegisterImpl stored the slug and 0).
                if (manifest && !m.manifestOnly && !m.scriptOwned && m.manifestDir.empty()) {
                    m.manifestDir = manifestDir ? manifestDir : "";
                    if (m.displayName == m.modId && displayName && *displayName) m.displayName = displayName;
                    if (!m.version) m.version = version;
                    *outMod = m.id;
                    if (outJoined) *outJoined = true;
                    const std::string asked = ResolveSession(sessionName, modId);
                    if (Lower(asked) != Lower(m.sessionName))
                        SKSE::log::warn("Magelight[v4]: manifest of '{}' asks for session '{}'; its views use the plugin's "
                                        "session '{}'", m.modId, asked.empty() ? "default" : asked,
                                        m.sessionName.empty() ? "default" : m.sessionName);
                    SKSE::log::info("Magelight[v4]: mod {} ('{}') was registered by a plugin before the manifests loaded; "
                                    "the views of {} join it", m.id, m.modId, m.manifestDir);
                    return Result::Ok;
                }
                // A script re-registering its own mod (every load) gets it back;
                // a plugin's mod is refused to scripts (the Papyrus tier logs it).
                if (by == Registrar::Script) {
                    if (!m.scriptOwned) return Result::Denied;
                    *outMod = m.id;
                    return Result::Ok;
                }
                SKSE::log::warn("Magelight[v4]: RegisterMod('{}') refused — already registered as mod {}", modId, id);
                return Result::InvalidMod;
            }
            if (!*outMod) {
                // Jars are shared by name, so a plugin's custom session name
                // and a script-tier slug can meet. A manifest arriving second
                // is refused; a plugin arriving second is warned (script-owned
                // pages may already run there), and AccessLocked keeps scripts out.
                const std::string session = ResolveSession(sessionName, modId);
                if (!session.empty() && by != Registrar::Script) {
                    const std::string jar = Lower(session);
                    for (const auto& [oid, o] : s_mods) {
                        if (Lower(o.sessionName) != jar || o.scriptOwned == manifest) continue;
                        if (manifest) {
                            SKSE::log::warn("Magelight[v4]: manifest mod '{}' refused — its storage jar '{}' belongs to plugin mod '{}'",
                                modId, session, o.modId);
                            return Result::Denied;
                        }
                        SKSE::log::warn("Magelight[v4]: RegisterMod('{}') — session '{}' is also the storage jar of script-owned mod '{}', "
                                        "whose pages run in it; scripts can no longer drive that mod's views", modId, session, o.modId);
                        break;
                    }
                }
                Mod m;
                m.id = s_nextMod++;
                m.modId = modId;
                m.displayName = (displayName && *displayName) ? displayName : modId;
                m.version = version;
                m.thread = thread;
                m.onEvent = onEvent;
                m.onLog = onLog;
                m.user = user;
                m.sessionName = session;
                m.manifestOnly = manifest;
                if (manifest && manifestDir) m.manifestDir = manifestDir;
                m.scriptOwned = (by != Registrar::Plugin);
                if (by == Registrar::Plugin) recordJar = session;
                *outMod = m.id;
                SKSE::log::info("Magelight[v4]: mod {} registered — '{}' ({}) v{}{}, session '{}' (events on the {} thread{})",
                    m.id, m.modId, m.displayName, m.version,
                    manifest ? " [manifest]" : by == Registrar::Script ? " [script]" : "",
                    m.sessionName.empty() ? "default" : m.sessionName,
                    m.thread == CallbackThread::RenderThread ? "emitting" : "game",
                    m.onEvent ? "" : ", no event sink");
                sink = SinkOf(m);
                s_mods.emplace(m.id, std::move(m));
            }
        }
        RecordPluginJar(recordJar);
        // A host that already died says so at once, so the mod can no-op.
        if (Magelight::IsRenderDead()) Deliver(sink, Event::RenderDead, 0, 0, 0, Magelight::RenderDeadReason());
        return Result::Ok;
    }

    Result RegisterMod(const ModDesc* desc, ModId* outMod)
    {
        if (outMod) *outMod = 0;
        if (!desc || desc->size < sizeof(ModDesc) || !outMod) return Result::InvalidArgument;
        return RegisterImpl(desc->modId, desc->displayName, desc->modVersion, desc->minHostVersion,
                            desc->callbackThread, desc->onEvent, desc->onLog, desc->user, desc->sessionName,
                            Registrar::Plugin, nullptr, outMod);
    }

    Result RegisterManifestMod(const char* modId, const char* displayName, std::uint32_t version,
                               std::uint32_t minHostVersion, const char* sessionName, const char* manifestDir,
                               ModId* outMod, bool* outJoined)
    {
        return RegisterImpl(modId, displayName, version, minHostVersion, CallbackThread::GameThread,
                            nullptr, nullptr, nullptr, sessionName, Registrar::Manifest, manifestDir, outMod, outJoined);
    }

    bool NetworkPolicyChosen(ModId mod)
    {
        std::lock_guard<std::mutex> lk(s_mutex);
        const Mod* m = FindLocked(mod);
        return m && m->netChosen;
    }

    Result RegisterModEx(const char* modId, const char* displayName, std::uint32_t version, CallbackThread thread,
                         EventFn onEvent, LogFn onLog, void* user, const char* sessionName, ModId* outMod,
                         bool script)
    {
        return RegisterImpl(modId, displayName, version, 0, thread, onEvent, onLog, user, sessionName,
                            script ? Registrar::Script : Registrar::Plugin, nullptr, outMod);
    }

    ScriptAccess ScriptAccessOfMod(ModId mod, std::string* jar)
    {
        LoadPluginJars();
        std::lock_guard<std::mutex> lk(s_mutex);
        const Mod* m = FindLocked(mod);
        if (m && jar) *jar = m->sessionName.empty() ? "default" : m->sessionName;
        return AccessLocked(m);
    }

    ScriptAccess ScriptAccessOfView(ViewId view, std::string* jar)
    {
        LoadPluginJars();
        std::lock_guard<std::mutex> lk(s_mutex);
        const Mod* m = FindLocked(OwnerLocked(view));
        if (m && jar) *jar = m->sessionName.empty() ? "default" : m->sessionName;
        return AccessLocked(m);
    }

    ModId FindMod(const char* modId)
    {
        if (!modId || !*modId) return 0;
        const std::string lower = Lower(modId);
        std::lock_guard<std::mutex> lk(s_mutex);
        for (const auto& [id, m] : s_mods) if (Lower(m.modId) == lower) return id;
        return 0;
    }

    ViewId FindViewByName(ModId mod, const char* name)
    {
        if (!name || !*name) return 0;
        std::lock_guard<std::mutex> lk(s_mutex);
        const Mod* m = FindLocked(mod);
        if (!m) return 0;
        for (const auto& [v, rec] : m->views) if (rec.name == name) return v;
        return 0;
    }

    // 0.26.8 C-ABI wrapper over FindViewByName (the Papyrus tier already had
    // this; the struct was missing it — review 2026-09-05).
    Result FindView(ModId mod, const char* name, ViewId* out)
    {
        if (out) *out = 0;
        const ViewId v = FindViewByName(mod, name);
        if (!v) return Result::InvalidView;
        if (out) *out = v;
        return Result::Ok;
    }

    std::string TooOldJson()
    {
        std::lock_guard<std::mutex> lk(s_mutex);
        if (s_tooOld.empty()) return {};
        std::string out = "{\"host\":\"" PLUGIN_VERSION "\",\"mods\":[";
        bool first = true;
        for (const auto& [id, needs] : s_tooOld) {
            if (!first) out += ',';
            first = false;
            out += "{\"modId\":\"" + id + "\",\"needs\":" + std::to_string(needs) + "}";
        }
        return out + "]}";
    }

    void UnregisterMod(ModId mod)
    {
        std::vector<ViewId> views;
        bool ownsUi = false, drainAfter = false;
        {
            std::lock_guard<std::mutex> lk(s_mutex);
            Mod* m = FindLocked(mod);
            if (!m) return;
            m->alive->store(false);   // queued deliveries drop
            for (const auto& [v, rec] : m->views) { views.push_back(v); DropQueuedLocked(v); DropHotkeysLocked(v); }
            ownsUi = (s_uiOwner == mod);
            if (ownsUi) {
                s_uiOwner = 0; s_uiPending = 0; s_uiPendingTicket = 0; PublishUiOwnerLocked();
                s_uiPassKeys = false; PublishPolledRuleLocked(0);
            }
            // An entry of this mod that has not run would enter a view the destroys below then cannot remove
            // (DestroyView refuses the UI-mode view), leaving UI mode to a mod that no longer exists.
            if (s_uiPending && OwnerLocked(s_uiPending) == mod) {
                Magelight::CancelUIModeTicket(s_uiPendingTicket);
                s_uiPending = 0;
                s_uiPendingTicket = 0;
                drainAfter = !s_uiQueue.empty();
            }
            if (s_uiExitMod == mod) { s_uiExitTicket = 0; s_uiExitMod = 0; }
            SKSE::log::info("Magelight[v4]: mod {} ('{}') unregistered — {} view(s) queued for destruction",
                mod, m->modId, views.size());
            s_mods.erase(mod);
            // s_viewOwner rows stay until ViewDestroyed erases them (a row
            // pointing at a gone mod routes nowhere, which is the intent).
        }
        Magelight::SyncAccessibility();   // its listener went with it
        // Exit is a game-thread task; the destroys must run AFTER it or the
        // host refuses to destroy the active UI-mode view. Tasks are FIFO.
        if (ownsUi) Magelight::ExitUIMode();
        if (drainAfter) Magelight::GameTask::Post([]() { DrainUIQueue(); });
        Magelight::GameTask::Post([views]() {
            for (ViewId v : views) {
                if (!Magelight::DestroyView(v))
                    SKSE::log::warn("Magelight[v4]: UnregisterMod — view {} could not be destroyed", v);
            }
        });
    }

    Result CreateViewEx(ModId mod, const ViewDesc* desc, ViewId* outView)
    {
        if (outView) *outView = 0;
        if (!desc || desc->size < sizeof(ViewDesc) || !outView) return Result::InvalidArgument;
        std::string session;
        Magelight::NetLevel net = Magelight::NetLevel::File;
        std::vector<std::filesystem::path> roots;
        {
            std::lock_guard<std::mutex> lk(s_mutex);
            const Mod* m = FindLocked(mod);
            if (!m) return Result::InvalidMod;
            session = m->sessionName;
            net = m->net;
            roots = m->pageRoots;
        }
        if (Magelight::IsRenderDead()) return Fail(mod, Result::RenderDead, DeadMessage("CreateViewEx"));
        if (!desc->htmlPath || !*desc->htmlPath) return Fail(mod, Result::InvalidArgument, "CreateViewEx: htmlPath is empty");
        if (!desc->fullscreen && (desc->w <= 0 || desc->h <= 0))
            return Fail(mod, Result::InvalidArgument, "CreateViewEx: w/h must be positive unless fullscreen");

        int x = desc->x, y = desc->y, w = desc->w, h = desc->h;
        if (desc->fullscreen) {
            x = y = w = h = 0;
        } else {
            // v1 geometry: a negative x/y anchors that edge from the right/bottom.
            switch (desc->anchor) {
            case Anchor::TopLeft: break;
            case Anchor::TopRight:    x = -(desc->x + desc->w); break;
            case Anchor::BottomLeft:  y = -(desc->y + desc->h); break;
            case Anchor::BottomRight: x = -(desc->x + desc->w); y = -(desc->y + desc->h); break;
            }
        }
        // A page under one of the mod's AddPageRoot folders reads from that folder (the deepest that holds it).
        const std::filesystem::path pageRoot = Magelight::PageRootRules::Deepest(
            roots, Magelight::PageRootRules::Normalize(Magelight::PathText::FromUtf8(desc->htmlPath)));
        const std::string pageRootText = pageRoot.empty() ? std::string() : Magelight::PathText::ToUtf8(pageRoot);
        const ViewId id = Magelight::CreateView(desc->htmlPath, x, y, w, h, desc->onDomReady,
                                                desc->clickThrough, desc->startVisible, session.c_str(), net,
                                                pageRootText.c_str());
        if (!id) return Fail(mod, Result::Internal, "CreateViewEx: host refused the view");
        if (desc->uiScale > 0.0f) Magelight::SetViewScale(id, desc->uiScale);   // 0.26.9: real device scale
        Magelight::SetViewLayer(id, static_cast<int>(desc->layer));
        {
            std::lock_guard<std::mutex> lk(s_mutex);
            s_viewOwner[id] = mod;
            if (Mod* m = FindLocked(mod)) {
                net = m->net;   // a SetNetworkPolicy since the read above did not list this view
                ViewRec rec;
                rec.name = (desc->name && *desc->name) ? desc->name : std::to_string(id);
                rec.htmlPath = desc->htmlPath;
                SKSE::log::info("Magelight[v4]: view {} '{}' belongs to mod {} ('{}'), layer {}",
                    id, rec.name, mod, m->modId, static_cast<int>(desc->layer));
                m->views[id] = std::move(rec);
            }
        }
        PushNetLevel(mod, { id }, net);
        {
            Magelight::CursorSet cursor;
            {
                std::lock_guard<std::mutex> lk(s_mutex);
                if (const Mod* m = FindLocked(mod)) cursor = m->cursor;
            }
            if (!cursor.Empty()) Magelight::SetViewCursorSet(id, true, cursor);
        }
        if (Magelight::DevModeEnabled()) {
            const std::filesystem::path page = Magelight::PathText::FromUtf8(desc->htmlPath);
            Dev::WatchView(id, !pageRoot.empty() ? pageRoot
                                                 : (page.is_absolute() ? page : Magelight::RuntimeDirPath() / page).parent_path());
        }
        *outView = id;
        return Result::Ok;
    }

    Result DestroyView(ViewId view)
    {
        const ModId owner = OwnerOf(view);
        if (!owner) return Result::InvalidView;
        if (!Magelight::DestroyView(view))
            return Fail(owner, Result::Busy, "DestroyView: the view is the active UI-mode view — release UI mode first");
        return Result::Ok;   // ViewDestroyed follows from the render thread
    }

    Result ReloadView(ViewId view)
    {
        if (!Magelight::ReloadView(view)) return Result::InvalidView;
        return Result::Ok;
    }

    Result Navigate(ViewId view, const char* url)
    {
        if (!url || !*url) return Result::InvalidArgument;
        const std::string u = url;
        if (u.rfind("http://", 0) == 0 || u.rfind("https://", 0) == 0)
            return Fail(OwnerOf(view), Result::Denied, "Navigate: remote URLs are not allowed (file:/// only)");
        if (!Magelight::NavigateView(view, url)) return Result::InvalidView;
        return Result::Ok;
    }

    Result RegisterJSListenerEx(ViewId view, const char* name, JsListenerFn4 cb, void* user)
    {
        if (!name || !*name || !cb) return Result::InvalidArgument;
        if (!Magelight::IsViewValid(view)) return Result::InvalidView;
        if (!Magelight::RegisterJSListenerEx(view, name, cb, user)) {
            if (!Magelight::IsViewValid(view)) return Result::InvalidView;
            return Fail(OwnerOf(view), Result::InvalidArgument, std::string("RegisterJSListenerEx: '") + name +
                        "' is the host's ('magelight' and names starting with '__' are reserved)");
        }
        return Result::Ok;
    }

    Result RequestUIMode(ViewId view, std::uint32_t flags)
    {
        const ModId owner = OwnerOf(view);
        if (!owner) return Result::InvalidView;
        if (Magelight::IsRenderDead()) return Fail(owner, Result::RenderDead, DeadMessage("RequestUIMode"));
        Magelight::ViewInfo info;
        if (!Magelight::GetViewInfo(view, info)) return Fail(owner, Result::InvalidView, "RequestUIMode: the view is gone");
        if (info.clickThrough || info.layer == static_cast<int>(Layer::Hud))
            return Fail(owner, Result::Denied, "RequestUIMode: a Hud / click-through view cannot take UI mode");

        Sink holder;
        bool busy = false, haveHolder = false, switching = false, switchTask = false, queued = false, reclaimed = false;
        const bool passKeys = (flags & kUIModeFlagPassPolledKeys) != 0;
        std::uint64_t ticket = 0;
        {
            std::lock_guard<std::mutex> lk(s_mutex);
            const bool active = Magelight::IsUIModeActive();
            // kUIModeFlagReclaim: this mod's own release has not run yet. Withdraw it, so the request below keeps
            // the mode it still holds instead of retargeting it and losing it to that exit a moment later.
            if ((flags & kUIModeFlagReclaim) && active && s_uiOwner == owner && s_uiExitTicket != 0 &&
                s_uiExitMod == owner && Magelight::CancelUIModeTicket(s_uiExitTicket)) {
                s_uiExitTicket = 0;
                s_uiExitMod = 0;
                reclaimed = true;
            }
            if (active && s_uiOwner == owner && s_uiPending == 0) {
                switching = true;   // intra-mod: retarget the mode you already hold
                // A reclaim always confirms, the same view included: the mod's close already told it the mode was going.
                switchTask = reclaimed || Magelight::GetUIModeView() != view;
                // The flag holds once the switch runs (UIModeSwitched), never if it is refused; a re-request of the
                // view that holds the mode runs no switch, so it holds from now.
                if (switchTask) {
                    s_uiSwitchPassKeys[view] = passKeys;
                } else {
                    s_uiPassKeys = passKeys;
                    PublishPolledRuleLocked(view);
                }
            } else if (active || s_uiOwner != 0 || s_uiPending != 0) {
                busy = true;
                if (Mod* h = FindLocked(s_uiOwner)) { holder = SinkOf(*h); haveHolder = true; }
                if (flags & kUIModeFlagQueue) {
                    queued = true;
                    bool dup = false;
                    for (const auto& q : s_uiQueue) dup = dup || (q.view == view);
                    if (!dup) s_uiQueue.push_back(Queued{ view, flags });
                }
            } else {
                s_uiPending = view;   // decided by the host on the game thread; Entered/Refused clears it
                s_uiPendingPassKeys = passKeys;
                ticket = Magelight::NewUIModeTicket();
                s_uiPendingTicket = ticket;
            }
        }
        if (reclaimed) SKSE::log::info("Magelight[v4]: RequestUIMode({}) reclaimed UI mode from its own release", view);
        if (passKeys && (switching || ticket != 0))
            SKSE::log::info("Magelight[v4]: RequestUIMode({}) lets every plugin's key reads through (kUIModeFlagPassPolledKeys)", view);
        if (switching) {
            // 0.26.10: a re-request carries the flags the holder wants NOW —
            // the pause flag is retargeted even when the view is unchanged
            // (before, a same-view re-request returned Ok and silently kept
            // the old pause: SA's Live Stage asked to unpause and ran frozen).
            const bool wantPause = (flags & kUIModeFlagPause) != 0;
            if (switchTask) Magelight::SwitchUIModeView(view);
            Magelight::SetUIModePause(wantPause);
            return Result::Ok;   // UIModeEntered confirms a view change or a reclaim; a same-view re-request sends none
        }
        if (busy) {
            std::string requester;
            { std::lock_guard<std::mutex> lk(s_mutex); if (Mod* r = FindLocked(owner)) requester = r->modId; }
            if (haveHolder && holder.id != owner) Deliver(holder, Event::FocusDenied, view, 0, 0, requester);
            if (queued) {
                SKSE::log::info("Magelight[v4]: RequestUIMode({}) queued behind {}", view,
                    haveHolder ? holder.modId : std::string("the host or a v3 consumer"));
                return Result::Ok;   // UIModeEntered arrives when the holder releases
            }
            return Fail(owner, Result::Busy, "RequestUIMode: UI mode is held by " +
                (haveHolder ? holder.modId : std::string("the host or a v3 consumer")));
        }
        Magelight::EnterUIModeEx(view, (flags & kUIModeFlagPause) != 0, (flags & kUIModeFlagNoTextEntry) != 0, ticket);
        return Result::Ok;   // UIModeEntered confirms; UIModeRefused reports a lost race
    }

    Result CancelUIModeRequest(ModId mod)
    {
        bool withdrawn = false, dropped = false, drain = false;
        {
            std::lock_guard<std::mutex> lk(s_mutex);
            Mod* m = FindLocked(mod);
            if (!m) return Result::InvalidMod;
            const std::size_t queuedBefore = s_uiQueue.size();
            for (const auto& [v, rec] : m->views) DropQueuedLocked(v);
            dropped = s_uiQueue.size() != queuedBefore;
            // The ticket was set with s_uiPending under this lock, so a pending entry always has one; a false
            // CancelUIModeTicket means the entry task already ran and its Entered or Refused is on its way.
            const bool hadEntry = s_uiPending && OwnerLocked(s_uiPending) == mod;
            if (hadEntry && Magelight::CancelUIModeTicket(s_uiPendingTicket)) {
                s_uiPending = 0;
                s_uiPendingTicket = 0;
                withdrawn = true;
                drain = !s_uiQueue.empty();
            }
            // Ok promises no Entered or Refused follows: never while an entry of this mod is still coming, even
            // when queued requests were dropped (they stay dropped).
            if (hadEntry ? !withdrawn : !dropped) {
                m->lastError = "CancelUIModeRequest: no request of this mod is waiting (an entry that already ran is "
                               "confirmed by UIModeEntered or UIModeRefused; leave it with ReleaseUIMode)";
                return Result::Denied;
            }
        }
        if (drain) Magelight::GameTask::Post([]() { DrainUIQueue(); });
        return Result::Ok;
    }

    // reclaimable: the mod's own release, which its next kUIModeFlagReclaim request may withdraw. A close the
    // player made (the toggle key) is never reclaimable: a mod's request must not undo it.
    static Result ReleaseUIModeAs(ModId mod, bool reclaimable)
    {
        bool active = Magelight::IsUIModeActive();
        std::uint64_t ticket = 0;
        {
            std::lock_guard<std::mutex> lk(s_mutex);
            Mod* m = FindLocked(mod);
            if (!m) return Result::InvalidMod;
            // A release also withdraws every queued request of this mod.
            for (const auto& [v, rec] : m->views) DropQueuedLocked(v);
            if (!active) {
                // Nothing to exit; make sure no stale claim survives.
                if (s_uiOwner == mod) { s_uiOwner = 0; PublishUiOwnerLocked(); s_uiPassKeys = false; PublishPolledRuleLocked(0); }
                if (s_uiPending && OwnerLocked(s_uiPending) == mod) { s_uiPending = 0; s_uiPendingTicket = 0; }
                return Result::Ok;
            }
            if (s_uiOwner != mod) {
                m->lastError = "ReleaseUIMode: this mod does not own UI mode";
                return Result::Denied;
            }
            SKSE::log::info("Magelight[v4]: {} releases UI mode (view {}){}", m->modId, Magelight::GetUIModeView(),
                            reclaimable ? "" : " - its toggle key");
            // This mod's release is already queued: one exit is enough, and a second ticket would leave the first
            // exit for a later reclaim to miss.
            if (reclaimable && s_uiExitTicket != 0 && s_uiExitMod == mod) return Result::Ok;
            if (reclaimable) {
                ticket = Magelight::NewUIModeTicket();
                s_uiExitTicket = ticket;
                s_uiExitMod = mod;
            } else {
                s_uiExitTicket = 0;   // a mod's earlier release is no longer the one that will run
                s_uiExitMod = 0;
            }
        }
        Magelight::ExitUIMode(ticket);   // UIModeExited clears the owner
        return Result::Ok;
    }

    Result ReleaseUIMode(ModId mod)
    {
        return ReleaseUIModeAs(mod, true);
    }

    ModId GetUIModeOwner()
    {
        std::lock_guard<std::mutex> lk(s_mutex);
        return s_uiOwner;
    }

    const void* GetUIModeOwnerModule()
    {
        return s_uiOwnerModule.load();
    }

    Result RaiseView(ViewId view)
    {
        if (!Magelight::IsViewValid(view)) return Result::InvalidView;
        Magelight::RaiseView(view);
        return Result::Ok;
    }

    Result GetViewInfo(ViewId view, ViewDesc* out)
    {
        if (!out || out->size < sizeof(ViewDesc)) return Result::InvalidArgument;
        Magelight::ViewInfo info;
        if (!Magelight::GetViewInfo(view, info)) return Result::InvalidView;
        std::lock_guard<std::mutex> lk(s_mutex);
        Mod* m = FindLocked(OwnerLocked(view));
        if (!m) return Result::InvalidView;   // v4-owned views only (the strings live in the registry)
        auto it = m->views.find(view);
        if (it == m->views.end()) return Result::InvalidView;
        ViewRec& rec = it->second;
        rec.htmlPath = info.htmlPath;   // follows Navigate
        out->name = rec.name.c_str();
        out->htmlPath = rec.htmlPath.c_str();
        // Reconstruct the anchor from the host's signed geometry so the
        // ViewDesc round-trips into CreateViewEx.
        const bool right = info.x < 0, bottom = info.y < 0;
        out->anchor = right ? (bottom ? Anchor::BottomRight : Anchor::TopRight)
                            : (bottom ? Anchor::BottomLeft : Anchor::TopLeft);
        out->x = right ? (-info.x - info.w) : info.x;
        out->y = bottom ? (-info.y - info.h) : info.y;
        out->w = info.w; out->h = info.h;
        out->fullscreen = info.fullscreen;
        out->clickThrough = info.clickThrough;
        out->startVisible = info.visible;   // current visibility on read-back
        out->layer = static_cast<Layer>(std::clamp(info.layer, static_cast<int>(Layer::Hud),
                                                   static_cast<int>(Layer::System)));
        out->uiScale = info.deviceScale;   // 0.26.9: round-trips (review 2026-09-09)
        out->onDomReady = nullptr;
        return Result::Ok;
    }

    void GetDisplaySize(std::int32_t* w, std::int32_t* h)
    {
        int dw = 0, dh = 0;
        Magelight::GetDisplaySize(dw, dh);
        if (w) *w = dw;
        if (h) *h = dh;
    }

    std::int32_t QueryCapability(const char* name)
    {
        if (!name) return 0;
        const std::string n = Lower(name);
        if (n == "gpu") return Magelight::IsGpuAccelerated() ? 1 : 0;
        if (n == "textureimage") return Magelight::IsGpuAccelerated() ? 1 : 0;
        if (n == "clippathhole") return 0;   // even-odd polygon clips: CPU path only, never on the GPU host
        if (n == "pause") return 1;
        if (n == "events") return 1;
        if (n == "clipboard") return 1;
        if (n == "networkdeny") return 1;   // network requests are refused unless the mod opted in
                                            // (SetNetworkPolicy; file-only by default since 0.30.0)
        if (n == "sessions") return 1;      // per-mod persistent Sessions (isolated storage)
        if (n == "manifest") return 1;      // Data/Magelight/<modId>/manifest.json mods
        if (n == "http") return 0;
        if (n == "vr") return Magelight::VR::IsLive() ? 1 : 0;   // the VR presenter is live (0.17.0)
        if (n == "hotkeys") return 1;       // BindHotkey registry (0.12.0)
        // The mod list, manifest "launcher" (1.11.0): 0 when the player turned it off, or the toggle key with no
        // chord set to open it instead.
        if (n == "launcher") {
            const bool chord = Magelight::ListChordUsable();   // first: it loads the settings the other two read
            return Magelight::Launcher::Enabled() && (Magelight::GetToggleKey() != 0 || chord) ? 1 : 0;
        }
        // magelight.files over a manifest's "readFolders" (1.12.0): 0 when the player turned page reads off.
        if (n == "readfolders") return Magelight::ReadFoldersUsable() ? 1 : 0;
        if (n == "ime") return Magelight::VR::IsLive() ? 0 : 1;   // the IME attaches to text fields (0.27.0); flat only, VR has its keyboards (1.5.0)
        if (n == "loopback") return 1;      // http(s)/ws(s) to localhost|127.0.0.1 at LoopbackOnly (0.28.0; opt-in since 0.30.0; a CSP since 0.31.5)
        if (n == "csp") return 1;           // the network policy is a Content-Security-Policy written into every page (0.31.5)
        if (n == "escapecapture") return 1; // SetEscapeCapture / __escapecapture (0.28.0)
        if (n == "vieworder") return 1;     // SetViewOrder / GetViewOrder (0.28.0)
        if (n == "scrollstep") return 1;    // SetScrollStep (0.28.0)
        if (n == "networkpolicy") return 1; // SetNetworkPolicy (0.28.2)
        if (n == "sound") return 1;         // host-played UI sounds: PlayUISound / __sound / data-ml-sound (0.29.0)
        if (n == "evaljs") return 1;        // EvalJS with result/exception (0.14.0)
        if (n == "pagebridge") return 1;    // window.magelight core installed on every page (0.15.0)
        if (n == "cutout") return 1;        // compositor cutout rect (0.16.0)
        if (n == "hibernate") return 1;     // hidden views release their texture (0.16.0)
        if (n == "freezeworld") return Magelight::FreezeWorldAvailable() ? 1 : 0;   // SetViewFreezeWorld (0.31.0; flat only)
        if (n == "consolelog") return Magelight::ConsoleLogLevel();   // 0.31.0: 0 none, 1 errors, 2 warnings, 3 all
        if (n == "loadstagger") return Magelight::LoadStaggerEnabled() ? 1 : 0;   // 0.31.0: hidden views load one per frame
        if (n == "loadonshow") return 1;    // SetViewLoadOnShow / manifest "loadOnShow" (0.31.0)
        if (n == "cursor") return 1;        // SetViewCursor / manifest "cursor" / Papyrus SetCursor (0.31.0)
        if (n == "cursortint") return 1;    // SetViewCursorTint (0.31.1)
        if (n == "rebuildscale") return 1;  // RebuildViewAtScale (0.31.7)
        if (n == "keyboardtheme") return 1; // SetViewKeyboardTheme / magelight.hostTheme (0.31.9)
        if (n == "prepaint") return 1;      // SetViewPrepaint / __prepaint / manifest "prepaint" (0.31.11)
        if (n == "uimodecancel") return 1;  // CancelUIModeRequest / kUIModeFlagReclaim (1.1.0)
        if (n == "hostthemereply") return 1; // hostTheme per-part refusal and its "reply" (1.1.0)
        if (n == "tooltips") return 1;      // page title tooltips, drawn by the page core (1.2.0)
        if (n == "scripterrors") return 1;  // a thrown InvokeJS / InteropCall is a level-2 ConsoleMessage; an Error argument reads as its text and stack (1.5.0)
        if (n == "pagevisibility") return 1; // document.visibilityState follows ShowView; rAF and CSS animations pause while hidden (1.5.0)
        if (n == "keyboardcode") return 1;  // KeyboardEvent.code, a layout-correct key and location; Alt and F10 reach the page (1.5.0)
        if (n == "auxbuttons") return 1;    // mouse back/forward as buttons 3/4 and auxclick, no click or dblclick; no middle-click autoscroll (1.5.0)
        if (n == "imecandidates") return Magelight::VR::IsLive() ? 0 : 1;   // the page core draws the IME's candidate list (1.5.0); flat only
        if (n == "gamepad") return Magelight::GamepadAvailable() ? 1 : 0;   // SetViewGamepad / manifest "gamepad" / magelight.gamepad (1.6.0); flat only
        if (n == "pagethread") return Magelight::PageThreadActive() ? 1 : 0;   // render-thread callbacks run on the page thread (1.7.0); flat only
        if (n == "vrgaze") return 1;        // VRPlacementDesc::flags kVRPlacementAtGaze / manifest vr.atGaze (1.6.1)
        if (n == "mainmenu") return Magelight::MainMenuPagesAvailable() ? 1 : 0;   // SetViewMainMenu / manifest "mainMenu" (1.7.1)
        if (n == "polledkeys") return 1;    // SetViewPolledKeys / kUIModeFlagPassPolledKeys / manifest "polledKeys" (1.8.0)
        if (n == "focusshare") return 1;    // SetViewFocusSharing / KeyFocusGained / KeyFocusLost / manifest "shareFocus", "acceptFocus" (1.9.0)
        if (n == "hittest") return 1;       // SetViewHitTest / manifest "hitTest" / the page's '__hittest' (1.9.2)
        if (n == "pageroot") return 1;      // AddPageRoot (1.9.2)
        if (n == "loadingscreen") return Magelight::LoadingScreenPagesAvailable() ? 1 : 0;   // SetViewLoadingScreen / manifest "loadingScreen" (1.10.0); flat, page thread
        if (n == "a11y") return 1;          // SetAccessibilityListener, the page core's reader, magelight.a11y (1.10.0)
        if (n == "uimodeview") return 1;    // GetUIModeView (1.10.0)
        if (n == "inspector") return (Magelight::DevModeEnabled() && Magelight::InspectorAvailable()) ? 1 : 0;
        return 0;
    }

    const char* GetLastErrorMessage(ModId mod)
    {
        std::lock_guard<std::mutex> lk(s_mutex);
        Mod* m = FindLocked(mod);
        return m ? m->lastError.c_str() : "";
    }

    // The host's own reading of a mod's last error, copied under the lock: the pointer GetLastErrorMessage hands out
    // lives only until the mod's next failing call, which with pageThread can come from the page thread meanwhile.
    std::string LastErrorText(ModId mod)
    {
        std::lock_guard<std::mutex> lk(s_mutex);
        Mod* m = FindLocked(mod);
        return m ? m->lastError : std::string();
    }

    Result BindHotkey(ViewId view, std::uint32_t dxScancode, std::uint32_t action)
    {
        const ModId owner = OwnerOf(view);
        if (!owner) return Result::InvalidView;
        if (action != kHotkeyActionUnbind) {
            // The user's Magelight.json wins over what the mod asked for.
            std::string key;
            std::uint32_t overrideCode = 0;
            bool overridden = false;
            {
                std::lock_guard<std::mutex> lk(s_mutex);
                if (const Mod* m = FindLocked(owner)) {
                    if (auto v = m->views.find(view); v != m->views.end()) key = Lower(m->modId + "/" + v->second.name);
                }
                if (auto o = s_hotkeyOverrides.find(key); !key.empty() && o != s_hotkeyOverrides.end()) {
                    overridden = true;
                    overrideCode = o->second;
                }
            }
            if (overridden) {
                if (overrideCode == 0) {
                    std::lock_guard<std::mutex> lk(s_mutex);
                    DropHotkeysLocked(view);
                    SKSE::log::info("Magelight[v4]: hotkey for '{}' disabled by Magelight.json", key);
                    return Result::Ok;
                }
                SKSE::log::info("Magelight[v4]: hotkey for '{}' rebound {} -> {} by Magelight.json", key, dxScancode, overrideCode);
                dxScancode = overrideCode;
            }
        }
        if (action == kHotkeyActionUnbind) {
            std::lock_guard<std::mutex> lk(s_mutex);
            if (dxScancode == 0) DropHotkeysLocked(view);
            else if (auto it = s_hotkeys.find(dxScancode); it != s_hotkeys.end() && it->second.view == view)
                s_hotkeys.erase(it);
            return Result::Ok;
        }
        if (action > kHotkeyActionToggleVisible) return Fail(owner, Result::InvalidArgument, "BindHotkey: unknown action");
        if (dxScancode == 0 || dxScancode > 0xFF) return Fail(owner, Result::InvalidArgument, "BindHotkey: scancode must be a DirectInput code 1..255");
        if (dxScancode == Magelight::GetToggleKey())
            return Fail(owner, Result::Denied, "BindHotkey: that scancode is the host's own toggle key");
        Magelight::ViewInfo info;
        if (!Magelight::GetViewInfo(view, info)) return Fail(owner, Result::InvalidView, "BindHotkey: the view is gone");
        if (action != kHotkeyActionToggleVisible && (info.clickThrough || info.layer == static_cast<int>(Layer::Hud)))
            return Fail(owner, Result::Denied, "BindHotkey: a Hud / click-through view can only bind ToggleVisible");
        std::string holder;
        {
            std::lock_guard<std::mutex> lk(s_mutex);
            auto it = s_hotkeys.find(dxScancode);
            if (it != s_hotkeys.end() && it->second.view != view) {
                if (Mod* h = FindLocked(OwnerLocked(it->second.view))) holder = h->modId;
                else holder = "another mod";
            } else {
                s_hotkeys[dxScancode] = Hotkey{ view, action };
            }
        }
        if (!holder.empty()) return Fail(owner, Result::Busy, "BindHotkey: scancode " + std::to_string(dxScancode) + " is bound by " + holder);
        SKSE::log::info("Magelight[v4]: hotkey {} -> view {} ({})", dxScancode, view,
            action == kHotkeyActionToggleVisible ? "toggle visible" : action == kHotkeyActionToggleUIModePaused ? "toggle UI mode, paused" : "toggle UI mode");
        return Result::Ok;
    }

    Result ListViewInLauncher(ViewId view, const char* title, const char* iconPath, bool pause,
                              MAGELIGHT_API::LauncherOpenFn open, void* user)
    {
        const ModId owner = OwnerOf(view);
        if (!owner) return Result::InvalidView;
        Magelight::ViewInfo info;
        if (!Magelight::GetViewInfo(view, info)) return Fail(owner, Result::InvalidView, "launcher: the view is gone");
        if (info.clickThrough || info.layer == static_cast<int>(Layer::Hud))
            return Fail(owner, Result::Denied, "launcher: a Hud / click-through view cannot be listed (a listed view opens in UI mode)");
        std::lock_guard<std::mutex> lk(s_mutex);
        Mod* m = FindLocked(owner);
        if (!m) return Result::InvalidView;
        const auto it = m->views.find(view);
        if (it == m->views.end()) return Result::InvalidView;
        it->second.listed = true;
        it->second.listedPause = pause;
        it->second.listedTitle = title ? title : "";
        it->second.listedIcon = iconPath ? iconPath : "";
        it->second.listedOpen = open;
        it->second.listedUser = user;
        return Result::Ok;
    }

    Result SetViewLauncherEntry(ViewId view, const MAGELIGHT_API::LauncherEntryDesc* desc)
    {
        const ModId owner = OwnerOf(view);
        if (!owner) return Result::InvalidView;
        if (!desc) {
            std::lock_guard<std::mutex> lk(s_mutex);
            Mod* m = FindLocked(owner);
            if (!m) return Result::InvalidView;
            const auto it = m->views.find(view);
            if (it == m->views.end()) return Result::InvalidView;
            it->second.listed = false;
            it->second.listedOpen = nullptr;
            it->second.listedUser = nullptr;
            return Result::Ok;
        }
        if (desc->size < sizeof(MAGELIGHT_API::LauncherEntryDesc))
            return Fail(owner, Result::InvalidArgument, "SetViewLauncherEntry: desc->size is smaller than LauncherEntryDesc");
        if (desc->flags & ~MAGELIGHT_API::kLauncherFlagPause)
            return Fail(owner, Result::InvalidArgument, "SetViewLauncherEntry: unknown flag");
        const std::string icon = desc->iconPath ? desc->iconPath : "";
        if (!icon.empty()) {
            const bool absolute = icon.size() > 2 && icon[1] == ':' && (icon[2] == '\\' || icon[2] == '/');
            if (!absolute)
                return Fail(owner, Result::InvalidArgument, "SetViewLauncherEntry: iconPath must be an absolute path");
            if (!Magelight::Launcher::IconKindOk(icon))
                return Fail(owner, Result::InvalidArgument, "SetViewLauncherEntry: iconPath must be a .png or .jpg file");
        }
        return ListViewInLauncher(view, desc->title, icon.c_str(), (desc->flags & MAGELIGHT_API::kLauncherFlagPause) != 0,
                                  desc->open, desc->user);
    }

    bool LauncherRowOf(ViewId view, LauncherRow& out)
    {
        std::lock_guard<std::mutex> lk(s_mutex);
        const Mod* m = FindLocked(OwnerLocked(view));
        if (!m) return false;
        const auto it = m->views.find(view);
        if (it == m->views.end() || !it->second.listed) return false;
        const ViewRec& rec = it->second;
        out = LauncherRow{ view, m->modId, rec.name, m->displayName, rec.listedTitle, rec.listedIcon, rec.listedPause,
                           rec.listedOpen != nullptr };
        return true;
    }

    bool RunLauncherOpen(ViewId view)
    {
        MAGELIGHT_API::LauncherOpenFn fn = nullptr;
        void* user = nullptr;
        ModId owner = 0;
        std::shared_ptr<std::atomic<bool>> alive;
        {
            std::lock_guard<std::mutex> lk(s_mutex);
            Mod* m = FindLocked(OwnerLocked(view));
            if (!m) return false;
            const auto it = m->views.find(view);
            if (it == m->views.end() || !it->second.listed || !it->second.listedOpen) return false;
            fn = it->second.listedOpen;
            user = it->second.listedUser;
            owner = m->id;
            alive = m->alive;
        }
        if (!alive || !alive->load()) return false;
        if (CallGuardedOpen(fn, view, user, owner)) return true;
        std::lock_guard<std::mutex> lk(s_mutex);
        if (Mod* m = FindLocked(owner)) {
            if (const auto it = m->views.find(view); it != m->views.end()) {
                it->second.listed = false;
                it->second.listedOpen = nullptr;
                it->second.listedUser = nullptr;
            }
        }
        return false;
    }

    std::vector<LauncherRow> LauncherRows()
    {
        std::vector<LauncherRow> out;
        std::lock_guard<std::mutex> lk(s_mutex);
        for (const auto& [id, m] : s_mods) {
            for (const auto& [view, rec] : m.views) {
                if (!rec.listed) continue;
                out.push_back(LauncherRow{ view, m.modId, rec.name, m.displayName, rec.listedTitle, rec.listedIcon,
                                           rec.listedPause, rec.listedOpen != nullptr });
            }
        }
        return out;
    }

    std::string ModIdOfView(ViewId view)
    {
        std::lock_guard<std::mutex> lk(s_mutex);
        const Mod* m = FindLocked(OwnerLocked(view));
        return m ? m->modId : std::string();
    }

    void SetReadFolders(ModId mod, std::vector<std::filesystem::path> folders)
    {
        std::lock_guard<std::mutex> lk(s_mutex);
        if (Mod* m = FindLocked(mod)) m->readFolders = std::move(folders);
    }

    bool ReadFoldersOfView(ViewId view, std::string& modId, std::vector<std::filesystem::path>& folders)
    {
        std::lock_guard<std::mutex> lk(s_mutex);
        const Mod* m = FindLocked(OwnerLocked(view));
        if (!m || m->readFolders.empty()) return false;
        modId = m->modId;
        folders = m->readFolders;
        return true;
    }

    namespace {
        // A hotkey must never OPEN over an engine menu, the console, or a
        // text field the game owns; closing is always allowed.
        // holdsUIMode: asked for a view that takes UI mode over from the one holding it, whose own text entry is the
        // count's.
        bool EngineBlocksHotkey(ViewId view, bool holdsUIMode = false)
        {
            if (auto* ui = RE::UI::GetSingleton()) {
                // The main menu pauses the game and a main-menu page opens over it, but over nothing else: a second
                // pause is another menu on top of it, or the load.
                if (ui->GameIsPaused() && !(Magelight::ViewOpensAtMainMenu(view) && ui->numPausesGame <= 1)) return true;
                if (ui->IsMenuOpen(RE::Console::MENU_NAME)) return true;
            }
            if (!holdsUIMode) {
                if (auto* cm = RE::ControlMap::GetSingleton()) {
                    if (cm->GetRuntimeData().textEntryCount > 0) return true;
                }
            }
            return false;
        }
    }

    bool HotkeyOpenBlocked(ViewId view, bool holdsUIMode) { return EngineBlocksHotkey(view, holdsUIMode); }

    std::string ViewLabel(ViewId view)
    {
        std::lock_guard<std::mutex> lk(s_mutex);
        std::string label = "view " + std::to_string(view);
        if (const Mod* m = FindLocked(OwnerLocked(view))) {
            if (auto v = m->views.find(view); v != m->views.end()) label += " '" + v->second.name + "'";
            label += " of " + m->modId;
        }
        return label;
    }

    std::string ViewIdentityJson(ViewId view)
    {
        std::lock_guard<std::mutex> lk(s_mutex);
        if (const Mod* m = FindLocked(OwnerLocked(view))) {
            if (auto v = m->views.find(view); v != m->views.end())
                return "\"modId\":" + Magelight::JsonQuote(m->modId) +
                       ",\"viewName\":" + Magelight::JsonQuote(v->second.name);
        }
        return "\"modId\":\"\",\"viewName\":\"\"";
    }

    std::string CapabilitiesJson()
    {
        // The canonical capability list (QueryCapability is the value
        // authority; it lowercases, so the camelCase spellings here are the
        // PAGE-side keys). MUST match the header doc and the SDK mock — it
        // drifted twice: pagebridge missing (review 2026-09-05), then the
        // 0.27/0.28 names missing from the other two and networkPolicy from
        // here (review 2026-09-09). Add to all three or to none.
        static const char* kNames[] = { "gpu", "textureImage", "clipPathHole", "pause", "events", "clipboard",
                                        "networkDeny", "sessions", "manifest", "http", "vr", "hotkeys", "evaljs",
                                        "pagebridge", "cutout", "hibernate", "inspector", "ime",
                                        "loopback", "csp", "escapeCapture", "viewOrder", "scrollStep", "networkPolicy",
                                        "sound", "freezeWorld", "consoleLog", "loadStagger", "loadOnShow", "cursor",
                                        "cursorTint", "rebuildScale", "keyboardTheme", "prepaint", "uiModeCancel",
                                        "hostThemeReply", "tooltips", "scriptErrors", "pageVisibility",
                                        "keyboardCode", "auxButtons", "imeCandidates", "gamepad", "pageThread", "vrGaze", "mainMenu",
                                        "polledKeys", "focusShare", "hitTest", "pageRoot", "loadingScreen", "a11y", "uiModeView",
                                        "launcher", "readFolders" };
        std::string out = "{";
        bool first = true;
        for (const char* n : kNames) {
            if (!first) out += ',';
            first = false;
            out += "\"" + std::string(n) + "\":" + std::to_string(QueryCapability(n));
        }
        return out + "}";
    }

    // ── 0.18.0 (VR-4): per-view VR placement + controller bindings ─────────
    Result SetViewVRPlacement(ViewId view, const MAGELIGHT_API::VRPlacementDesc* desc)
    {
        if (!Magelight::IsViewValid(view)) return Result::InvalidView;
        if (!desc) {   // documented "restore the layer default" — do exactly that (finding 6)
            Magelight::VR::ClearPlacement(view);
            return Result::Ok;
        }
        // A pre-1.6.1 header's struct ends before flags and is still whole.
        if (desc->size < offsetof(MAGELIGHT_API::VRPlacementDesc, flags)) return Result::InvalidArgument;
        Magelight::VR::Placement p;
        p.distanceMeters = 0.0f;   // 0 = keep the layer's value when the override is merged (Lifecycle)
        p.widthMeters = 0.0f;
        p.mode = static_cast<Magelight::VR::Mode>(desc->mode);
        if (desc->distanceMeters > 0.0f) p.distanceMeters = std::clamp(desc->distanceMeters, 0.2f, 20.0f);
        if (desc->widthMeters > 0.0f)    p.widthMeters    = std::clamp(desc->widthMeters, 0.05f, 20.0f);
        p.heightOffset = std::clamp(desc->heightOffset, -5.0f, 5.0f);
        if (desc->size >= offsetof(MAGELIGHT_API::VRPlacementDesc, flags) + sizeof(desc->flags))
            p.atGaze = (desc->flags & MAGELIGHT_API::kVRPlacementAtGaze) != 0;
        Magelight::VR::SetPlacement(view, p);
        return Result::Ok;
    }

    Result GetViewVRPlacement(ViewId view, MAGELIGHT_API::VRPlacementDesc* out)
    {
        if (!out || out->size < offsetof(MAGELIGHT_API::VRPlacementDesc, flags)) return Result::InvalidArgument;
        if (!Magelight::IsViewValid(view)) return Result::InvalidView;
        Magelight::VR::Placement p;
        if (!Magelight::VR::GetPlacement(view, p)) return Result::NotReady;   // no overlay yet
        out->mode = static_cast<std::uint8_t>(p.mode);
        out->distanceMeters = p.distanceMeters;
        out->widthMeters = p.widthMeters;
        out->heightOffset = p.heightOffset;
        out->curvature = p.curvature;
        out->autoCloseMeters = p.autoCloseMeters;
        if (out->size >= offsetof(MAGELIGHT_API::VRPlacementDesc, flags) + sizeof(out->flags))
            out->flags = p.atGaze ? MAGELIGHT_API::kVRPlacementAtGaze : 0;
        return Result::Ok;
    }

    Result RecenterVRView(ViewId view)
    {
        if (!Magelight::IsViewValid(view)) return Result::InvalidView;
        Magelight::VR::Recenter(view);
        return Result::Ok;
    }

    Result BindVRHotkey(ViewId view, const MAGELIGHT_API::VRHotkeyDesc* desc)
    {
        if (!Magelight::IsViewValid(view)) return Result::InvalidView;
        if (!desc) { Magelight::VR::BindHotkey(view, 0, 0, 0, 0); return Result::Ok; }
        if (desc->size < sizeof(MAGELIGHT_API::VRHotkeyDesc)) return Result::InvalidArgument;
        if (desc->hand > 2) return Result::InvalidArgument;
        Magelight::VR::BindHotkey(view, desc->button, desc->modifier, desc->hand, desc->action);
        return Result::Ok;
    }

    Result BindVRHotkeyCallback(ViewId view, const MAGELIGHT_API::VRHotkeyDesc* desc,
                                MAGELIGHT_API::VRHotkeyFn cb, void* user)
    {
        if (!Magelight::IsViewValid(view)) return Result::InvalidView;
        if (!desc || !cb) { Magelight::VR::BindHotkeyCallback(view, 0, 0, 0, nullptr, nullptr); return Result::Ok; }
        if (desc->size < sizeof(MAGELIGHT_API::VRHotkeyDesc)) return Result::InvalidArgument;
        if (desc->hand > 2) return Result::InvalidArgument;
        Magelight::VR::BindHotkeyCallback(view, desc->button, desc->modifier, desc->hand,
                                          reinterpret_cast<Magelight::VR::HotkeyFn>(cb), user);
        return Result::Ok;
    }

    Result SetVRButtonListener(MAGELIGHT_API::VRButtonEdgeFn cb, void* user)
    {
        // No view: this is process-wide capture mode, not a per-view binding.
        Magelight::VR::SetButtonListener(reinterpret_cast<Magelight::VR::ButtonEdgeFn>(cb), user);
        return Result::Ok;
    }

    void SetHotkeyOverride(const char* modSlashView, std::uint32_t dxScancode)
    {
        if (!modSlashView || !*modSlashView) return;
        std::lock_guard<std::mutex> lk(s_mutex);
        s_hotkeyOverrides[Lower(modSlashView)] = dxScancode;
    }

    namespace {
        struct EvalCtx { Sink sink; MAGELIGHT_API::JsResultFn cb; void* user; };
        // Render thread, right after the script ran. Hands the strings to the
        // mod on ITS thread; the alive token drops a result queued for a mod
        // that unregistered meanwhile.
        void EvalTrampoline(ViewId view, const char* result, const char* exception, void* user)
        {
            std::unique_ptr<EvalCtx> ctx(static_cast<EvalCtx*>(user));
            if (!ctx || !ctx->cb || !ctx->sink.alive || !ctx->sink.alive->load()) return;
            if (ctx->sink.thread == CallbackThread::RenderThread) {
                if (!CallGuardedResult(ctx->cb, view, result, exception, ctx->user, ctx->sink.id)) DisableSink(ctx->sink.id);
                return;
            }
            Magelight::GameTask::Post([cb = ctx->cb, u = ctx->user, alive = ctx->sink.alive, id = ctx->sink.id,
                                               view, r = std::string(result ? result : ""),
                                               e = std::string(exception ? exception : "")]() {
                if (!alive->load()) return;
                if (!CallGuardedResult(cb, view, r.c_str(), e.c_str(), u, id)) DisableSink(id);
            });
        }
    }

    Result SetViewCutout(ViewId view, std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h)
    {
        if (!OwnerOf(view)) return Result::InvalidView;
        if (!Magelight::IsViewValid(view)) return Result::InvalidView;
        Magelight::SetViewCutout(view, x, y, w, h);
        return Result::Ok;
    }

    // Per-view setters share one gate (review 2026-09-09): the view must be a
    // v4 view (OwnerOf — the same gate SetViewCutout/SetViewHibernate use; the
    // C ABI carries no caller id, so this is API-created, not caller-owned)
    // and alive, and every refusal records a message for GetLastErrorMessage
    // and the mod's onLog instead of a bare Result.
    static Result GateView(ViewId view, const char* fn)
    {
        const ModId owner = OwnerOf(view);
        if (!owner) return Fail(0, Result::InvalidView, std::string(fn) + ": not a v4 view");
        if (!Magelight::IsViewValid(view)) return Fail(owner, Result::InvalidView, std::string(fn) + ": view is gone");
        return Result::Ok;
    }

    Result SetViewScale(ViewId view, float scale)
    {
        if (const Result g = GateView(view, "SetViewScale"); g != Result::Ok) return g;
        if (!(scale > 0.0f) || scale != scale)
            return Fail(OwnerOf(view), Result::InvalidArgument, "SetViewScale: scale must be a positive number");
        Magelight::SetViewScale(view, scale);
        return Result::Ok;
    }

    // ── 0.28.0 ──
    Result SetEscapeCapture(ViewId view, bool capture)
    {
        if (const Result g = GateView(view, "SetEscapeCapture"); g != Result::Ok) return g;
        Magelight::SetViewEscapeCapture(view, capture);
        return Result::Ok;
    }
    Result ShowInspector(ViewId view, bool show)
    {
        if (const Result g = GateView(view, "ShowInspector"); g != Result::Ok) return g;
        Magelight::ShowInspectorFor(view, show);
        return Result::Ok;
    }
    Result IsInspectorVisible(ViewId view, bool* outVisible)
    {
        if (!outVisible) return Fail(OwnerOf(view), Result::InvalidArgument, "IsInspectorVisible: outVisible is null");
        if (const Result g = GateView(view, "IsInspectorVisible"); g != Result::Ok) { *outVisible = false; return g; }
        *outVisible = Magelight::IsInspectorVisibleFor(view);
        return Result::Ok;
    }
    Result SetViewOrder(ViewId view, std::uint64_t order)
    {
        if (const Result g = GateView(view, "SetViewOrder"); g != Result::Ok) return g;
        Magelight::SetViewOrder(view, order);
        return Result::Ok;
    }
    Result GetViewOrder(ViewId view, std::uint64_t* outOrder)
    {
        if (!outOrder) return Fail(OwnerOf(view), Result::InvalidArgument, "GetViewOrder: outOrder is null");
        if (const Result g = GateView(view, "GetViewOrder"); g != Result::Ok) { *outOrder = 0; return g; }
        *outOrder = Magelight::GetViewOrder(view);
        return Result::Ok;
    }
    Result SetScrollStep(ViewId view, int px)
    {
        if (const Result g = GateView(view, "SetScrollStep"); g != Result::Ok) return g;
        Magelight::SetViewScrollStep(view, px);
        return Result::Ok;
    }

    // Stored on the mod (so views created later inherit it) and pushed to the
    // views it already has (PushNetLevel). Logged only when the level
    // changes, so a script re-applying it on every load stays quiet.
    Result SetNetworkPolicy(ModId mod, MAGELIGHT_API::NetworkPolicy policy)
    {
        using Magelight::NetLevel;
        NetLevel level = NetLevel::File;
        switch (policy) {
        case MAGELIGHT_API::NetworkPolicy::FileOnly:     level = NetLevel::File; break;
        case MAGELIGHT_API::NetworkPolicy::LoopbackOnly: level = NetLevel::Loopback; break;
        case MAGELIGHT_API::NetworkPolicy::Any:          level = NetLevel::Any; break;
        default:
            return Fail(mod, Result::InvalidArgument,
                        "SetNetworkPolicy: unknown policy " + std::to_string(static_cast<int>(policy)));
        }
        std::vector<ViewId> views;
        std::string name;
        bool changed = false;
        {
            std::lock_guard<std::mutex> lk(s_mutex);
            Mod* m = FindLocked(mod);
            if (!m) return Result::InvalidMod;
            changed = (m->net != level);
            m->net = level;
            m->netChosen = true;
            name = m->modId;
            for (const auto& [id, rec] : m->views) views.push_back(id);
        }
        const std::size_t viewCount = views.size();
        PushNetLevel(mod, std::move(views), level);
        PushRootLevels(mod);
        if (changed) {
            SKSE::log::info("Magelight[v4]: mod {} ('{}') network policy {} ({} view(s))", mod, name,
                level == NetLevel::Any      ? "ANY — its pages may reach the internet" :
                level == NetLevel::Loopback ? "loopback — its pages may also reach http(s) servers on this machine" :
                                              "file only — its pages reach nothing over the network",
                viewCount);
        }
        return Result::Ok;
    }

    // 0.29.0. Any thread: the play is a game-thread task
    // (BSAudioManager). No visibility gate on this route — a DLL playing
    // `cancel` on a refused action is exactly what the API call is for.
    Result PlayUISound(ViewId view, const char* name)
    {
        if (const Result g = GateView(view, "PlayUISound"); g != Result::Ok) return g;
        if (!name || !*name) return Fail(OwnerOf(view), Result::InvalidArgument, "PlayUISound: empty name");
        const std::string n(name);
        Magelight::GameTask::Post([view, n]() { Magelight::Sound::Play(n, view); });
        return Result::Ok;
    }

    namespace {
        // A mod's task under an SEH net, like its event handler. POD-only frame; 0 = it ran clean.
        DWORD RunGuardedTask(MAGELIGHT_API::GameTaskFn fn, void* user)
        {
            __try {
                fn(user);
                return 0;
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                return GetExceptionCode();
            }
        }

        // The file name of the module holding `address` ("?" when none), to name a faulting mod.
        std::string ModuleNameAt(const void* address)
        {
            HMODULE mod = nullptr;
            char path[MAX_PATH] = "?";
            if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   static_cast<LPCSTR>(address), &mod))
                GetModuleFileNameA(mod, path, MAX_PATH);
            const std::string full(path);
            const auto slash = full.find_last_of("\\/");
            return slash == std::string::npos ? full : full.substr(slash + 1);
        }
    }

    // 0.30.1. Any thread; inside one of the host's scopes (a callback inside a frame, its input, window-message,
    // engine-menu, SKSE-message or Papyrus handling) the post goes through the pump, elsewhere straight to SKSE
    // (MagelightGameTask.h).
    Result PostGameTask(MAGELIGHT_API::GameTaskFn fn, void* user)
    {
        if (!fn) {
            SKSE::log::warn("Magelight[v4]: PostGameTask refused - null function");
            return Result::InvalidArgument;
        }
        if (!SKSE::GetTaskInterface()) return Result::NotReady;
        Magelight::GameTask::Post([fn, user]() {
            if (const DWORD code = RunGuardedTask(fn, user); code != 0)
                SKSE::log::error("Magelight[v4]: a PostGameTask function in {} faulted (0x{:08X}) - logged and skipped",
                                 ModuleNameAt(reinterpret_cast<const void*>(fn)), code);
        });
        return Result::Ok;
    }

    Result SetViewSounds(ViewId view, const char* open, const char* close)
    {
        if (const Result g = GateView(view, "SetViewSounds"); g != Result::Ok) return g;
        Magelight::SetViewSounds(view, open, close);
        return Result::Ok;
    }

    // 0.31.0: the preference is stored per view; the host applies it only while
    // that view holds UI mode paused (Magelight::SetViewFreezeWorld).
    Result SetViewFreezeWorld(ViewId view, bool freeze)
    {
        if (const Result g = GateView(view, "SetViewFreezeWorld"); g != Result::Ok) return g;
        if (!Magelight::FreezeWorldAvailable())
            return Fail(OwnerOf(view), Result::Unsupported,
                        "SetViewFreezeWorld: unavailable (VR, or Magelight.json freezeWorld is false)");
        Magelight::SetViewFreezeWorld(view, freeze);
        return Result::Ok;
    }

    // 0.31.0: decides only a first load that has not started (Magelight::SetViewLoadOnShow).
    Result SetViewLoadOnShow(ViewId view, bool onShow)
    {
        if (const Result g = GateView(view, "SetViewLoadOnShow"); g != Result::Ok) return g;
        if (!Magelight::SetViewLoadOnShow(view, onShow))
            return Fail(OwnerOf(view), Result::InvalidView, "SetViewLoadOnShow: view is gone");
        return Result::Ok;
    }

    // 0.31.0: one state of the view's own cursor, or all of them cleared (Magelight.h "Per-view cursors").
    Result SetViewCursor(ViewId view, const MAGELIGHT_API::CursorDesc* desc)
    {
        if (const Result g = GateView(view, "SetViewCursor"); g != Result::Ok) return g;
        const ModId owner = OwnerOf(view);
        if (!desc) {
            if (!Magelight::SetViewCursorSet(view, false, Magelight::CursorSet{}))
                return Fail(owner, Result::InvalidView, "SetViewCursor: view is gone");
            return Result::Ok;
        }
        if (desc->size < sizeof(MAGELIGHT_API::CursorDesc))
            return Fail(owner, Result::InvalidArgument, "SetViewCursor: desc->size is smaller than CursorDesc");
        if (desc->state >= static_cast<std::uint32_t>(Magelight::kCursorStates))
            return Fail(owner, Result::InvalidArgument, "SetViewCursor: state must be kCursorArrow, kCursorPointer or kCursorText");
        const int state = static_cast<int>(desc->state);
        const std::string path = desc->imagePath ? desc->imagePath : "";
        bool ok = false;
        if (path.empty()) {
            ok = Magelight::SetViewCursorState(view, state, nullptr);
        } else if (Lower(path) == "none") {
            if (state != 0)
                return Fail(owner, Result::InvalidArgument, "SetViewCursor: \"none\" is set through kCursorArrow");
            ok = Magelight::SetViewCursorNone(view);
        } else {
            std::filesystem::path file;
            std::string why;
            if (!Magelight::ResolveViewFile(view, path, true, file, &why))
                return Fail(owner, Result::InvalidArgument, "SetViewCursor: '" + path + "' - " + why);
            auto img = Magelight::MakeCursorImage(file, desc->hotspotX, desc->hotspotY, desc->height, desc->pressShrink, &why);
            if (!img) return Fail(owner, Result::InvalidArgument, "SetViewCursor: " + why);
            ok = Magelight::SetViewCursorState(view, state, std::move(img));
        }
        if (!ok) return Fail(owner, Result::InvalidView, "SetViewCursor: view is gone");
        return Result::Ok;
    }

    // 0.31.1: the drawn cursor's colours over the view (Magelight.h "Cursor tint").
    Result SetViewCursorTint(ViewId view, const MAGELIGHT_API::CursorTint* tint)
    {
        if (const Result g = GateView(view, "SetViewCursorTint"); g != Result::Ok) return g;
        Magelight::CursorTintSet set;
        if (tint) {
            if (tint->size < sizeof(MAGELIGHT_API::CursorTint))
                return Fail(OwnerOf(view), Result::InvalidArgument, "SetViewCursorTint: tint->size is smaller than CursorTint");
            set.lit = tint->lit;
            set.shade = tint->shade;
            set.ink = tint->ink;
            set.glow = tint->glow;
            set.ibeam = tint->ibeam;
        }
        if (!Magelight::SetViewCursorTint(view, set))
            return Fail(OwnerOf(view), Result::InvalidView, "SetViewCursorTint: view is gone");
        return Result::Ok;
    }

    // 0.31.7: a new View at the new device scale instead of a live set_device_scale (Magelight.cpp ApplyPendingRebuilds).
    Result RebuildViewAtScale(ViewId view, float scale)
    {
        if (const Result g = GateView(view, "RebuildViewAtScale"); g != Result::Ok) return g;
        if (!(scale > 0.0f) || scale != scale)
            return Fail(OwnerOf(view), Result::InvalidArgument, "RebuildViewAtScale: scale must be a positive number");
        if (!Magelight::RebuildViewAtScale(view, scale))
            return Fail(OwnerOf(view), Result::InvalidView, "RebuildViewAtScale: view is gone");
        return Result::Ok;
    }

    // 0.31.9: the VR keyboard's colours while the view holds UI mode (Magelight.h "Keyboard theme"); the same
    // rules as the page's magelight.hostTheme (HostThemeCore.h).
    Result SetViewKeyboardTheme(ViewId view, const MAGELIGHT_API::KeyboardTheme* theme)
    {
        // KeyboardTheme as 0.31.9 released it: a longer one from a later header passes, and only these fields are read.
        constexpr std::uint32_t kReleasedSize = 14 * sizeof(std::uint32_t);
        static_assert(sizeof(MAGELIGHT_API::KeyboardTheme) == kReleasedSize, "KeyboardTheme grew: read the new fields");
        if (const Result g = GateView(view, "SetViewKeyboardTheme"); g != Result::Ok) return g;
        const ModId owner = OwnerOf(view);
        if (!theme) {
            if (!Magelight::SetViewKeyboardTheme(view, nullptr))
                return Fail(owner, Result::InvalidView, "SetViewKeyboardTheme: view is gone");
            return Result::Ok;
        }
        if (theme->size < kReleasedSize)
            return Fail(owner, Result::InvalidArgument, "SetViewKeyboardTheme: theme->size is smaller than KeyboardTheme");
        const std::uint32_t argb[HostTheme::kKbTokens] = { theme->panel, theme->panelBorder, theme->key, theme->keyBorder,
                                                           theme->keyHover, theme->text, theme->muted, theme->accent,
                                                           theme->action, theme->danger, theme->pressed,
                                                           theme->pressedText, theme->barHover };
        HostTheme::KbInput in;
        for (int i = 0; i < HostTheme::kKbTokens; ++i) {
            in.given[i] = (argb[i] & 0xFF000000u) != 0;   // alpha 0 = not given; any other alpha draws opaque
            in.rgb[i] = argb[i] & 0xFFFFFFu;
        }
        HostTheme::KbTheme resolved{};
        std::string why, notes;
        if (!HostTheme::ResolveKeyboard(in, resolved, why, &notes))
            return Fail(owner, Result::InvalidArgument, "SetViewKeyboardTheme: " + why);
        if (!Magelight::SetViewKeyboardTheme(view, &resolved))
            return Fail(owner, Result::InvalidView, "SetViewKeyboardTheme: view is gone");
        if (!notes.empty()) Warn(owner, "SetViewKeyboardTheme: " + notes);   // native callers: every call, no rate limit
        return Result::Ok;
    }

    // 0.31.11 (Magelight::SetViewPrepaint).
    Result SetViewPrepaint(ViewId view, bool on)
    {
        if (const Result g = GateView(view, "SetViewPrepaint"); g != Result::Ok) return g;
        if (!Magelight::SetViewPrepaint(view, on))
            return Fail(OwnerOf(view), Result::InvalidView, "SetViewPrepaint: view is gone or is an inspector");
        return Result::Ok;
    }

    // 1.6.0 (Magelight::SetViewGamepad, GamepadCore.h). The public numbers are GamepadCore's enums cast straight
    // across: these pin them, so reordering an enum cannot silently remap every shipped consumer's config.
    namespace Gp = Magelight::Gamepad;
    static constexpr std::uint32_t kGamepadConfigSize = 28, kGamepadStateSize = 24;   // as released in 1.6.0
    static_assert(sizeof(MAGELIGHT_API::GamepadConfig) == kGamepadConfigSize, "GamepadConfig grew: read the new fields");
    static_assert(sizeof(MAGELIGHT_API::GamepadState) == kGamepadStateSize, "GamepadState grew: fill the new fields");
    static_assert(std::size(MAGELIGHT_API::GamepadConfig{}.bindings) == Gp::kBindingCount);
    static_assert(offsetof(MAGELIGHT_API::GamepadConfig, bindings) == 14 &&
                  offsetof(MAGELIGHT_API::GamepadConfig, reserved) == 25, "GamepadConfig's 1.6.0 layout moved");
    static_assert(Gp::Index(Gp::Control::DpadUp) == 1 && Gp::Index(Gp::Control::DpadRight) == 4 &&
                  Gp::Index(Gp::Control::Start) == 5 && Gp::Index(Gp::Control::RightShoulder) == 10 &&
                  Gp::Index(Gp::Control::South) == 11 && Gp::Index(Gp::Control::North) == 14);
    static_assert(static_cast<std::uint32_t>(Gp::Style::Keys) == MAGELIGHT_API::kGamepadStyleKeys &&
                  static_cast<std::uint32_t>(Gp::Style::Navigation) == MAGELIGHT_API::kGamepadStyleNavigation);
    static_assert(static_cast<std::uint32_t>(Gp::Mode::Navigation) == MAGELIGHT_API::kGamepadModeNavigation &&
                  static_cast<std::uint32_t>(Gp::Mode::Cursor) == MAGELIGHT_API::kGamepadModeCursor);
    static_assert(static_cast<std::uint32_t>(Gp::Glyphs::Xbox) == MAGELIGHT_API::kGamepadGlyphsXbox &&
                  static_cast<std::uint32_t>(Gp::Glyphs::PlayStation) == MAGELIGHT_API::kGamepadGlyphsPlayStation &&
                  static_cast<std::uint32_t>(Gp::Glyphs::Generic) == MAGELIGHT_API::kGamepadGlyphsGeneric);

    Result SetViewGamepad(ViewId view, const MAGELIGHT_API::GamepadConfig* config)
    {
        if (const Result g = GateView(view, "SetViewGamepad"); g != Result::Ok) return g;
        Gp::ViewConfig cfg;   // enabled false: the pad is the game's
        if (config) {
            const ModId owner = OwnerOf(view);
            if (config->size < kGamepadConfigSize)
                return Fail(owner, Result::InvalidArgument, "SetViewGamepad: config->size is below the 1.6.0 GamepadConfig");
            for (const std::uint8_t r : config->reserved)
                if (r) return Fail(owner, Result::InvalidArgument, "SetViewGamepad: reserved bytes must be 0");
            if (config->style > MAGELIGHT_API::kGamepadStyleNavigation)
                return Fail(owner, Result::InvalidArgument, "SetViewGamepad: unknown style " + std::to_string(config->style));
            cfg.enabled = config->enabled;
            cfg.style = static_cast<Gp::Style>(config->style);
            cfg.allowCursor = config->allowCursor;
            cfg.startInCursor = config->startInCursorMode;
            for (std::size_t i = 0; i < Gp::kBindingCount; ++i) {
                if (!config->bindings[i]) continue;
                if (config->bindings[i] >= Gp::kControlCount)
                    return Fail(owner, Result::InvalidArgument, "SetViewGamepad: binding " + std::to_string(i) + " names no control");
                cfg.bindings[i] = static_cast<Gp::Control>(config->bindings[i]);
            }
            if (!Gp::ValidBindings(cfg.bindings))
                return Fail(owner, Result::InvalidArgument,
                            "SetViewGamepad: the bindings put one control on two actions, or bind a stick or trigger");
        }
        if (!Magelight::SetViewGamepad(view, cfg))
            return Fail(OwnerOf(view), Result::InvalidView, "SetViewGamepad: view is gone or is an inspector");
        return Result::Ok;
    }

    // 1.7.1 (Magelight::SetViewMainMenu).
    Result SetViewMainMenu(ViewId view, bool on)
    {
        if (const Result g = GateView(view, "SetViewMainMenu"); g != Result::Ok) return g;
        if (!Magelight::SetViewMainMenu(view, on))
            return Fail(OwnerOf(view), Result::InvalidView, "SetViewMainMenu: view is gone or is an inspector");
        return Result::Ok;
    }

    // 1.10.0 (Magelight::SetViewLoadingScreen; the draw is LoadingScreenFrame's).
    Result SetViewLoadingScreen(ViewId view, bool on)
    {
        if (const Result g = GateView(view, "SetViewLoadingScreen"); g != Result::Ok) return g;
        if (!Magelight::SetViewLoadingScreen(view, on))
            return Fail(OwnerOf(view), Result::InvalidView, "SetViewLoadingScreen: view is gone or is an inspector");
        return Result::Ok;
    }

    // 1.8.0 (PolledKeysCore.h; the filter is the Polled keys block in Magelight.cpp).
    Result SetViewPolledKeys(ViewId view, const MAGELIGHT_API::PolledKeysConfig* config)
    {
        if (const Result g = GateView(view, "SetViewPolledKeys"); g != Result::Ok) return g;
        const ModId owner = OwnerOf(view);
        std::shared_ptr<const PolledKeys::Rule> rule;
        std::string what = "every key hidden";
        if (config) {
            if (config->size < sizeof(MAGELIGHT_API::PolledKeysConfig))
                return Fail(owner, Result::InvalidArgument, "SetViewPolledKeys: config->size is below the 1.8.0 PolledKeysConfig");
            if (config->reserved != 0) return Fail(owner, Result::InvalidArgument, "SetViewPolledKeys: reserved must be 0");
            if ((config->moduleCount && !config->modules) || (config->keyCount && !config->keys))
                return Fail(owner, Result::InvalidArgument, "SetViewPolledKeys: a count is set with a null list");
            if (config->moduleCount > PolledKeys::kMaxModules || config->keyCount > PolledKeys::kMaxKeys)
                return Fail(owner, Result::InvalidArgument, "SetViewPolledKeys: at most 32 modules and 64 keys");
            std::vector<std::wstring> modules;
            for (std::uint32_t i = 0; i < config->moduleCount; ++i) {
                const char* m = config->modules[i];
                modules.push_back(m ? Magelight::PathText::FromUtf8(m).wstring() : std::wstring());
            }
            std::vector<int> keys(config->keys, config->keys + config->keyCount);
            PolledKeys::Rule built;
            if (std::string e = PolledKeys::Build(modules, keys, built); !e.empty())
                return Fail(owner, Result::InvalidArgument, "SetViewPolledKeys: " + e);
            what = (built.modules.empty() ? std::string("every plugin") : std::to_string(built.modules.size()) + " module(s)") +
                   ", " + (built.keys.empty() ? std::string("every key") : std::to_string(built.keys.size()) + " key(s)");
            rule = std::make_shared<const PolledKeys::Rule>(std::move(built));
        }
        {
            std::lock_guard<std::mutex> lk(s_mutex);
            if (rule) s_polledRules[view] = rule;
            else s_polledRules.erase(view);
            if (Magelight::IsUIModeActive() && Magelight::GetUIModeView() == view) PublishPolledRuleLocked(view);
        }
        SKSE::log::info("Magelight[v4]: SetViewPolledKeys({}): {} while it holds UI mode", view,
                        rule ? "reads pass for " + what : what);
        return Result::Ok;
    }

    // 1.9.0 (FocusShareCore.h; the moves are DrainInputQueue's, CLAUDE.md invariant 30).
    static_assert(FocusShare::kGive == MAGELIGHT_API::kFocusShareGive && FocusShare::kTake == MAGELIGHT_API::kFocusShareTake,
                  "FocusShareCore's flags must be the API's");
    Result SetViewFocusSharing(ViewId view, std::uint32_t flags)
    {
        if (const Result g = GateView(view, "SetViewFocusSharing"); g != Result::Ok) return g;
        if (!FocusShare::KnownFlags(flags))
            return Fail(OwnerOf(view), Result::InvalidArgument, "SetViewFocusSharing: flags holds a bit other than "
                                                                "kFocusShareGive and kFocusShareTake");
        if (!Magelight::SetViewFocusSharing(view, flags))
            return Fail(OwnerOf(view), Result::InvalidView, "SetViewFocusSharing: view is gone or is an inspector");
        return Result::Ok;
    }

    // 1.9.2 (HitTestCore.h; the routing is DrainInputQueue's, CLAUDE.md invariant 31).
    static_assert(HitTest::kRect == MAGELIGHT_API::kHitTestRect && HitTest::kContent == MAGELIGHT_API::kHitTestContent,
                  "HitTestCore's modes must be the API's");
    Result SetViewHitTest(ViewId view, std::uint32_t mode)
    {
        if (const Result g = GateView(view, "SetViewHitTest"); g != Result::Ok) return g;
        if (!HitTest::KnownMode(mode))
            return Fail(OwnerOf(view), Result::InvalidArgument, "SetViewHitTest: mode is neither kHitTestRect nor "
                                                                "kHitTestContent");
        if (!Magelight::SetViewHitTest(view, mode))
            return Fail(OwnerOf(view), Result::InvalidView, "SetViewHitTest: view is gone or is an inspector");
        return Result::Ok;
    }

    // 1.9.2 (PageRootCore.h). The disk is asked once, here; the file system then serves the folder by name, so
    // whatever is put under it later is served too.
    Result AddPageRoot(ModId mod, const char* folder)
    {
        {
            std::lock_guard<std::mutex> lk(s_mutex);
            if (!FindLocked(mod)) return Result::InvalidMod;
        }
        if (!folder || !*folder) return Fail(mod, Result::InvalidArgument, "AddPageRoot: folder is empty");
        const std::filesystem::path root = Magelight::PageRootRules::Normalize(Magelight::PathText::FromUtf8(folder));
        const std::filesystem::path data = (Magelight::GameRootPath() / L"Data").lexically_normal();
        if (const char* why = Magelight::PageRootRules::Refusal(root, data, data / L"Magelight", Magelight::RuntimeDirPath()))
            return Fail(mod, Result::InvalidArgument, std::string("AddPageRoot: ") + why + ": " + folder);
        std::error_code ec;
        if (!std::filesystem::is_directory(root, ec))
            return Fail(mod, Result::InvalidArgument, std::string("AddPageRoot: no such folder: ") + folder);
        std::string name;
        {
            std::lock_guard<std::mutex> lk(s_mutex);
            Mod* m = FindLocked(mod);
            if (!m) return Result::InvalidMod;
            if (Magelight::PageRootRules::Contains(m->pageRoots, root)) return Result::Ok;
            m->pageRoots.push_back(root);
            name = m->modId;
        }
        PushRootLevels(mod);
        SKSE::log::info("Magelight[v4]: mod {} ('{}') pages may read {}", mod, name, Magelight::SysInfo::ForLog(root));
        return Result::Ok;
    }

    // 1.10.0 (A11yCore.h; CLAUDE.md invariant 32). The pages read while any mod has a listener: Magelight.cpp's
    // SyncAccessibility asks AccessibilityWanted after every change here.
    Result SetAccessibilityListener(ModId mod, MAGELIGHT_API::AccessibilityFn fn, void* user)
    {
        std::string name;
        {
            std::lock_guard<std::mutex> lk(s_mutex);
            Mod* m = FindLocked(mod);
            if (!m) return Result::InvalidMod;
            m->a11yFn = fn;
            m->a11yUser = fn ? user : nullptr;
            name = m->modId;
        }
        SKSE::log::info("Magelight[v4]: mod {} ('{}') {} an accessibility listener", mod, name,
                        fn ? "registered" : "removed");
        Magelight::SyncAccessibility(/*askPage=*/fn != nullptr);
        return Result::Ok;
    }

    bool AccessibilityWanted()
    {
        std::lock_guard<std::mutex> lk(s_mutex);
        for (const auto& [id, m] : s_mods)
            if (m.a11yFn) return true;
        return false;
    }

    ViewId GetUIModeView()
    {
        return Magelight::IsUIModeActive() ? Magelight::GetUIModeView() : 0;
    }

    namespace {
        struct A11ySink {
            ModId id = 0;
            CallbackThread thread = CallbackThread::GameThread;
            MAGELIGHT_API::AccessibilityFn fn = nullptr;
            void* user = nullptr;
            std::shared_ptr<std::atomic<bool>> alive;
        };

        // SEH boundary: POD-only frame. A fault removes the mod's listener; a C++ exception ends that call (CallMod).
        bool CallA11yGuarded(MAGELIGHT_API::AccessibilityFn fn, ViewId view, const char* msg, void* user, ModId id)
        {
            __try {
                Magelight::CallMod("an accessibility listener", view, [&] { fn(view, msg, user); });
                return true;
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                SKSE::log::error("Magelight[v4]: mod {} accessibility listener raised an SEH exception - it is removed", id);
                return false;
            }
        }

        void DropA11yListener(ModId id, MAGELIGHT_API::AccessibilityFn fn)
        {
            {
                std::lock_guard<std::mutex> lk(s_mutex);
                if (Mod* m = FindLocked(id); m && m->a11yFn == fn) { m->a11yFn = nullptr; m->a11yUser = nullptr; }
            }
            Magelight::SyncAccessibility();
        }
    }

    void DeliverAccessibility(ViewId view, const std::string& message)
    {
        std::vector<A11ySink> sinks;
        {
            std::lock_guard<std::mutex> lk(s_mutex);
            for (const auto& [id, m] : s_mods)
                if (m.a11yFn) sinks.push_back({ id, m.thread, m.a11yFn, m.a11yUser, m.alive });
        }
        for (const A11ySink& s : sinks) {
            if (!s.alive->load()) continue;
            if (s.thread == CallbackThread::RenderThread) {
                if (!CallA11yGuarded(s.fn, view, message.c_str(), s.user, s.id)) DropA11yListener(s.id, s.fn);
                continue;
            }
            Magelight::GameTask::Post([s, view, message]() {
                if (!s.alive->load()) return;
                // Removed or replaced since: this message was for the listener that was there.
                {
                    std::lock_guard<std::mutex> lk(s_mutex);
                    Mod* m = FindLocked(s.id);
                    if (!m || m->a11yFn != s.fn || m->a11yUser != s.user) return;
                }
                if (!CallA11yGuarded(s.fn, view, message.c_str(), s.user, s.id)) DropA11yListener(s.id, s.fn);
            });
        }
    }

    std::shared_ptr<const PolledKeys::Rule> GetUIModePolledRule()
    {
        return s_uiPolledRule.load();
    }

    Result GetViewGamepadState(ViewId view, MAGELIGHT_API::GamepadState* out)
    {
        if (const Result g = GateView(view, "GetViewGamepadState"); g != Result::Ok) return g;
        if (!out || out->size < kGamepadStateSize)
            return Fail(OwnerOf(view), Result::InvalidArgument, "GetViewGamepadState: out->size is below the 1.6.0 GamepadState");
        Gp::ViewConfig cfg;
        Gp::Mode mode = Gp::Mode::Navigation;
        bool capturing = false;
        std::uint64_t generation = 0;
        if (!Magelight::GetViewGamepad(view, &cfg, &capturing, &mode, &generation))
            return Fail(OwnerOf(view), Result::InvalidView, "GetViewGamepadState: view is gone or is an inspector");
        out->enabled = cfg.enabled && Magelight::GamepadAvailable();
        out->connected = Magelight::GamepadConnected();
        out->capturing = capturing;
        out->mode = static_cast<std::uint32_t>(mode);
        out->glyphs = static_cast<std::uint32_t>(Magelight::GamepadGlyphs());
        out->generation = generation;
        return Result::Ok;
    }

    void SetModCursor(ModId mod, const Magelight::CursorSet& set)
    {
        std::vector<ViewId> views;
        {
            std::lock_guard<std::mutex> lk(s_mutex);
            Mod* m = FindLocked(mod);
            if (!m) return;
            m->cursor = set;
            for (const auto& [id, rec] : m->views) views.push_back(id);
        }
        for (ViewId v : views) Magelight::SetViewCursorSet(v, true, set);
    }

    Result SetViewHibernate(ViewId view, std::uint32_t idleMs)
    {
        if (!OwnerOf(view)) return Result::InvalidView;
        if (!Magelight::IsViewValid(view)) return Result::InvalidView;
        Magelight::SetViewHibernate(view, idleMs);
        return Result::Ok;
    }

    Result EvalJS(ViewId view, const char* script, MAGELIGHT_API::JsResultFn cb, void* user)
    {
        const ModId owner = OwnerOf(view);
        if (!owner) return Result::InvalidView;
        if (!script || !cb) return Fail(owner, Result::InvalidArgument, "EvalJS: script and callback are required");
        if (!Magelight::IsViewValid(view)) return Fail(owner, Result::InvalidView, "EvalJS: the view is gone");
        Sink sink;
        {
            std::lock_guard<std::mutex> lk(s_mutex);
            const Mod* m = FindLocked(owner);
            if (!m) return Result::InvalidMod;
            sink = SinkOf(*m);
        }
        Magelight::EvalJS(view, script, &EvalTrampoline, new EvalCtx{ sink, cb, user });
        return Result::Ok;
    }

    bool DispatchHotkey(std::uint32_t dxScancode, const char* source)
    {
        static std::uint32_t s_lastCode = 0;
        static std::uint64_t s_lastTick = 0;
        Hotkey hk{};
        {
            std::lock_guard<std::mutex> lk(s_mutex);
            auto it = s_hotkeys.find(dxScancode);
            if (it == s_hotkeys.end()) return false;
            hk = it->second;
            const std::uint64_t now = GetTickCount64();
            if (dxScancode == s_lastCode && now - s_lastTick < 250) return true;   // second source, same press
            s_lastCode = dxScancode;
            s_lastTick = now;
        }
        DispatchViewAction(hk.view, hk.action, source);
        return true;
    }

    void DispatchViewAction(ViewId view, std::uint32_t action, const char* source)
    {
        const Hotkey hk{ view, action };
        const std::string src = source ? source : "sink";
        Magelight::GameTask::Post([hk, src]() {
            Magelight::ViewInfo info;
            if (!Magelight::GetViewInfo(hk.view, info)) return;
            const bool active = Magelight::IsUIModeActive();
            SKSE::log::info("Magelight[v4]: hotkey for view {} pressed via {} (action {}, UI mode {}{})",
                hk.view, src, hk.action, active ? "active on view " : "off",
                active ? std::to_string(Magelight::GetUIModeView()) : std::string());
            if (hk.action == kHotkeyActionToggleVisible) {
                Magelight::ShowView(hk.view, !info.visible);
                return;
            }
            if (active) {
                // While a page has key focus only ITS OWN key closes it — a
                // letter typed into a text field must never open another
                // mod's panel. Other bindings are swallowed, and so is its
                // own key while it has shared the keyboard: the key may be
                // going into another mod's field (invariant 30). A VR binding
                // is a controller chord, never typing.
                const bool typed = src != "vr";
                if (Magelight::GetUIModeView() == hk.view && !(typed && Magelight::GetSharedKeyView())) {
                    const Result r = ReleaseUIModeAs(OwnerOf(hk.view), false);
                    if (r != Result::Ok)
                        SKSE::log::warn("Magelight[v4]: hotkey close refused — {}", LastErrorText(OwnerOf(hk.view)));
                    // A toggle key's close means HIDE. ReleaseUIMode alone keeps
                    // the page rendered (the Free Look contract: leaving UI mode
                    // never hides), which is right for a mod that asked for it
                    // and wrong for a key the user pressed to make the panel go away.
                    else Magelight::ShowView(hk.view, false);
                }
                return;
            }
            if (EngineBlocksHotkey(hk.view)) { SKSE::log::info("Magelight[v4]: hotkey ignored — an engine menu, the console or text entry is open"); return; }
            RequestUIMode(hk.view, hk.action == kHotkeyActionToggleUIModePaused ? kUIModeFlagPause : kUIModeFlagNone);
        });
    }

    Result RegisterTextureImageEx(ModId mod, const char* name, ID3D11ShaderResourceView* srv,
                                  std::uint32_t width, std::uint32_t height, ImageId* out)
    {
        if (out) *out = 0;
        if (!out || !name || !*name || !srv) return Result::InvalidArgument;
        std::string prefix;
        {
            std::lock_guard<std::mutex> lk(s_mutex);
            Mod* m = FindLocked(mod);
            if (!m) return Result::InvalidMod;
            prefix = m->modId;
        }
        if (!Magelight::IsGpuAccelerated()) return Fail(mod, Result::Unsupported, "RegisterTextureImageEx: CPU path — no texture images");
        const std::string full = prefix + "." + name;
        if (full.size() > kMaxImageNameLen)
            return Fail(mod, Result::InvalidArgument, "RegisterTextureImageEx: '<modId>.<name>' exceeds 64 characters");
        const ImageId id = Magelight::RegisterTextureImage(full.c_str(), srv, width, height);
        if (!id) return Fail(mod, Result::InvalidArgument, "RegisterTextureImageEx: name rejected (use [A-Za-z0-9_.-])");
        *out = id;
        return Result::Ok;
    }

    std::uint32_t HostVersionNumber() { return kHostVersionNumber; }

    // ── The host's own views (the probe page, the mod list) ride the v4 path ─
    static void HostViewEvent(const EventData* ev, void*)
    {
        const char* name = "?";
        switch (ev->type) {
        case Event::ViewDomReady: name = "ViewDomReady"; break;
        case Event::ViewLoadFailed: name = "ViewLoadFailed"; break;
        case Event::ViewReloaded: name = "ViewReloaded"; break;
        case Event::ViewDestroyed: name = "ViewDestroyed"; break;
        case Event::UIModeEntered: name = "UIModeEntered"; break;
        case Event::UIModeExited: name = "UIModeExited"; Magelight::Launcher::OnHostUIModeExited(ev->view); break;
        case Event::FocusDenied: name = "FocusDenied"; break;
        case Event::DisplayResized: name = "DisplayResized"; break;
        case Event::ConsoleMessage: return;   // already logged by the host
        case Event::RenderDead: name = "RenderDead"; break;
        case Event::HostShutdown: name = "HostShutdown"; break;
        case Event::UIModeRefused: name = "UIModeRefused"; break;
        }
        SKSE::log::info("Magelight[v4]: host view event {} (view {}, {}x{}{}{})",
            name, ev->view, ev->x, ev->y, ev->detail && *ev->detail ? " — " : "",
            ev->detail ? ev->detail : "");
    }

    ModId HostMod()
    {
        static ModId s_hostMod = 0;
        if (!s_hostMod) {
            ModDesc md{};
            md.size = sizeof(ModDesc);
            md.modId = "Magelight";
            md.displayName = "Magelight UI (host)";
            md.modVersion = kHostVersionNumber;
            md.minHostVersion = kHostVersionNumber;
            md.callbackThread = CallbackThread::GameThread;
            md.onEvent = &HostViewEvent;
            if (RegisterMod(&md, &s_hostMod) != Result::Ok) s_hostMod = 0;
        }
        return s_hostMod;
    }

    ViewId CreateHostProbeView(const char* htmlPath, int x, int y, int w, int h)
    {
        const ModId host = HostMod();
        if (!host) return 0;
        ViewDesc vd{};
        vd.size = sizeof(ViewDesc);
        vd.name = "probe";
        vd.htmlPath = htmlPath;
        vd.anchor = Anchor::TopLeft;
        vd.x = x; vd.y = y; vd.w = w; vd.h = h;
        vd.layer = Layer::Panel;
        ViewId id = 0;
        if (CreateViewEx(host, &vd, &id) != Result::Ok) {
            SKSE::log::warn("Magelight[v4]: host probe view failed — {}", LastErrorText(host));
            return 0;
        }
        return id;
    }

}  // namespace Magelight::Api4
