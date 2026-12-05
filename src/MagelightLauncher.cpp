// The mod list - see MagelightLauncher.h.

#include <SKSE/SKSE.h>

#include "Magelight.h"
#include "MagelightApi4.h"
#include "MagelightGameTask.h"
#include "MagelightLauncher.h"
#include "MagelightSysInfo.h"
#include "LauncherCore.h"
#include "PathTextCore.h"

#include <atomic>
#include <filesystem>
#include <string>
#include <vector>

namespace Magelight::Launcher {

    using namespace MAGELIGHT_API;
    namespace fs = std::filesystem;

    namespace {

        constexpr const char* kPage = "views/launcher/index.html";
        constexpr const char* kHostSlug = "magelight";   // Api4::HostMod's modId, lower case
        constexpr std::uint32_t kHibernateMs = 60000;

        // The two atomics are read from any thread. Everything else is the game thread's: the settings load, the
        // toggle key's task, the tasks the page's messages are posted as and the host mod's UIModeExited task.
        std::atomic<bool> s_enabled{ true };
        std::atomic<std::uint64_t> s_view{ 0 };
        std::vector<std::string> s_hide;

        struct Target { ViewId view; std::string label; };
        std::uint32_t s_open = 0;           // counts the lists sent: a pick names the one it was made in
        std::vector<Target> s_targets;      // that list's rows, in the page's order; empty once one was opened
        std::string s_payload;              // its message, for a page that reloads while the list is up
        ViewId s_pendingOpen = 0;           // a picked view its mod opens, until the list's exit has run
        std::string s_pendingLabel;

        bool IsView(ViewId view)
        {
            return view != 0 && view == static_cast<ViewId>(s_view.load());
        }

        // "" = the page draws a letter tile. The manifest loader logged a wrong kind or a missing file; here an icon
        // that is gone or grew past the limit is only left out.
        std::string IconUrl(const std::string& iconPath)
        {
            if (iconPath.empty() || !IconKindOk(iconPath)) return {};
            const fs::path p = PathText::FromUtf8(iconPath);
            std::error_code ec;
            if (!fs::is_regular_file(p, ec)) return {};
            const std::uintmax_t size = fs::file_size(p, ec);
            if (ec || size == 0 || size > kMaxIconBytes) return {};
            return PathText::ToFileUrl(p);
        }

        std::vector<Entry> Build()
        {
            std::vector<Entry> out;
            const bool atMenu = Magelight::AtMainMenu();
            if (atMenu && !Magelight::MainMenuPagesAvailable()) return out;   // nothing opens over the main menu
            for (const Api4::LauncherRow& row : Api4::LauncherRows()) {
                if (!Magelight::IsViewValid(row.view)) continue;
                if (!ListedHere(atMenu, Magelight::IsMainMenuPage(row.view))) continue;
                // A view of the host's own mod would take UI mode from the list by a switch, not through the queue.
                if (LowerAscii(row.modId) == kHostSlug) continue;
                Entry e;
                e.view = row.view;
                e.key = KeyOf(row.modId, row.viewName);
                if (IsHidden(s_hide, e.key)) continue;
                e.modName = CleanTitle(row.modName);
                e.title = CleanTitle(row.title.empty() ? row.modName : row.title);
                if (e.title.empty()) e.title = CleanTitle(row.modId);
                e.iconUrl = IconUrl(row.iconPath);
                out.push_back(std::move(e));
            }
            Sort(out);
            if (out.size() > kMaxEntries) {
                SKSE::log::warn("Magelight[launcher]: {} views are listed; the list shows the first {}", out.size(), kMaxEntries);
                out.resize(kMaxEntries);
            }
            return out;
        }

        ViewId EnsureView()
        {
            const ViewId have = static_cast<ViewId>(s_view.load());
            if (have && Magelight::IsViewValid(have)) return have;
            s_view.store(0);
            // A view whose page is missing would show the host's developer page: never created.
            std::error_code ec;
            const fs::path page = Magelight::RuntimeDirPath() / PathText::FromUtf8(kPage);
            if (!fs::is_regular_file(page, ec)) {
                static bool s_logged = false;
                if (!s_logged) SKSE::log::error("Magelight[launcher]: {} is missing - the mod list is off", SysInfo::ForLog(page));
                s_logged = true;
                return 0;
            }
            const ModId host = Api4::HostMod();
            if (!host) return 0;
            ViewDesc vd{};
            vd.size = sizeof(ViewDesc);
            vd.name = "launcher";
            vd.htmlPath = kPage;
            vd.anchor = Anchor::TopLeft;
            vd.fullscreen = true;   // the page centres its own panel, so no geometry follows the display
            vd.layer = Layer::Popup;
            ViewId id = 0;
            if (Api4::CreateViewEx(host, &vd, &id) != Result::Ok) {
                SKSE::log::warn("Magelight[launcher]: the list's view was refused - {}", Api4::GetLastErrorMessage(host));
                return 0;
            }
            Api4::SetViewHibernate(id, kHibernateMs);
            GamepadConfig gc{};
            gc.size = sizeof(gc);
            gc.enabled = true;
            gc.style = kGamepadStyleKeys;   // the d-pad is the arrow keys, A is Enter, B is Escape: the page needs no pad code
            Api4::SetViewGamepad(id, &gc);
            s_view.store(id);
            return id;
        }

        // A new list for the page: a new number, so a pick made in the one before it is dropped.
        void SendList(ViewId list, const std::vector<Entry>& entries)
        {
            ++s_open;
            s_targets.clear();
            for (const Entry& e : entries)
                s_targets.push_back(Target{ static_cast<ViewId>(e.view), e.key });
            s_payload = PayloadJson(entries, s_open);
            Magelight::InteropCall(list, "__launcher", s_payload);
        }

        void Close(ViewId list)
        {
            if (IsView(list) && HoldsUIMode()) Api4::DispatchViewAction(list, kHotkeyActionToggleUIMode, "launcher");
        }

        // Game thread. The picked view is queued behind the list, then the list lets go: the queue enters the view
        // once the list's exit has run, so its mod sees the UIModeEntered its own hotkey would give it. A view its
        // mod opens is not queued: the list lets go, and OnHostUIModeExited calls the mod once that exit has run.
        void Pick(std::uint32_t open, std::size_t index)
        {
            if (open != s_open || index >= s_targets.size() || !HoldsUIMode()) return;
            const ViewId list = static_cast<ViewId>(s_view.load());
            const Target t = s_targets[index];
            // What stops a hotkey stops a pick: a menu the game raised over the open list.
            if (Api4::HotkeyOpenBlocked(t.view, /*holdsUIMode=*/true)) {
                SKSE::log::info("Magelight[launcher]: {} not opened - an engine menu or the console is open", t.label);
                Close(list);
                return;
            }
            // The row as it is now, not as the list was sent: a plugin can change or remove its row at any time.
            Api4::LauncherRow row;
            const bool listed = Magelight::IsViewValid(t.view) && Api4::LauncherRowOf(t.view, row);
            if (listed && row.callback) {
                s_pendingOpen = t.view;
                s_pendingLabel = t.label;
                if (Api4::ReleaseUIMode(Api4::HostMod()) != Result::Ok) {
                    s_pendingOpen = 0;
                    Close(list);
                    return;
                }
                s_targets.clear();   // one view opened a list
                Magelight::ShowView(list, false);
                return;
            }
            const std::uint32_t flags = kUIModeFlagQueue | (listed && row.pause ? kUIModeFlagPause : kUIModeFlagNone);
            if (!listed || Api4::RequestUIMode(t.view, flags) != Result::Ok) {
                // The row cannot be opened: the page gets the list again without it, or the list closes when it
                // was the last one.
                SKSE::log::warn("Magelight[launcher]: {} could not be opened - left out of the list", t.label);
                std::vector<Entry> entries = Build();
                std::erase_if(entries, [&](const Entry& e) { return e.view == t.view; });
                if (entries.empty()) Close(list);
                else SendList(list, entries);
                return;
            }
            s_targets.clear();   // one view opened a list
            SKSE::log::info("Magelight[launcher]: opening {}", t.label);
            Api4::ReleaseUIMode(Api4::HostMod());
            Magelight::ShowView(list, false);   // a release alone leaves the page on screen
        }

    }  // namespace

    void Configure(bool enabled, std::vector<std::string> hide)
    {
        s_enabled.store(enabled);
        s_hide = std::move(hide);
        if (!s_hide.empty()) SKSE::log::info("Magelight[launcher]: {} entr{} hidden (Magelight.json)", s_hide.size(),
                                             s_hide.size() == 1 ? "y" : "ies");
    }

    bool Enabled()
    {
        return s_enabled.load();
    }

    bool HoldsUIMode()
    {
        const ViewId list = static_cast<ViewId>(s_view.load());
        return list && Magelight::IsUIModeActive() && Magelight::GetUIModeView() == list;
    }

    void Toggle(const char* source)
    {
        const std::string src = source ? source : "chord";
        GameTask::Post([src]() {
            if (Magelight::IsUIModeActive()) {
                if (HoldsUIMode()) Close(static_cast<ViewId>(s_view.load()));
                return;
            }
            if (Open()) return;
            static bool s_logged = false;   // game thread only
            if (!s_logged) SKSE::log::info("Magelight[launcher]: chord pressed ({}) - the list is off or nothing is listed here", src);
            s_logged = true;
        });
    }

    bool Open()
    {
        if (!s_enabled.load()) return false;
        s_pendingOpen = 0;
        const std::vector<Entry> entries = Build();
        if (entries.empty()) return false;
        ViewId list = 0;
        if (Magelight::AtMainMenu()) {
            // Only a main-menu page opens over the main menu, so there the list is one: made before the question
            // below, which lets a main-menu page through that menu's own pause.
            list = EnsureView();
            if (!list) return false;
            if (!Magelight::IsMainMenuPage(list)) Magelight::SetViewMainMenu(list, true);
        }
        if (Api4::HotkeyOpenBlocked(list)) {
            SKSE::log::info("Magelight[launcher]: not opened - an engine menu, the console or text entry is open");
            return true;
        }
        if (!list) list = EnsureView();
        if (!list) return false;
        SendList(list, entries);
        Api4::DispatchViewAction(list, kHotkeyActionToggleUIMode, "toggle");
        return true;
    }

    void OnHostUIModeExited(ViewId exited)
    {
        if (!s_pendingOpen || !IsView(exited)) return;
        const ViewId view = s_pendingOpen;
        s_pendingOpen = 0;
        // A later task: a request queued behind the list (another mod's) enters first, as the queue promises it.
        GameTask::Post([view, label = std::move(s_pendingLabel)]() {
            SKSE::log::info("Magelight[launcher]: opening {} (its mod opens it)", label);
            if (!Magelight::IsViewValid(view) || !Api4::RunLauncherOpen(view))
                SKSE::log::warn("Magelight[launcher]: {} was not opened - its view or its row is gone", label);
        });
    }

    void OnPageMessage(ViewId view, const std::string& name, const std::string& arg)
    {
        if (!IsView(view)) return;
        if (name == "__launcher") {
            // The page asks for the list as it loads. A first load already has it waiting (a host message waits for
            // DOM ready); this answers a page that reloaded with the list up, which lost the one it had.
            GameTask::Post([view]() {
                if (IsView(view) && !s_targets.empty()) Magelight::InteropCall(view, "__launcher", s_payload);
            });
            return;
        }
        if (arg == "close") {
            GameTask::Post([view]() { Close(view); });
            return;
        }
        std::uint32_t open = 0;
        std::size_t index = 0;
        if (!ParsePick(arg, open, index)) return;
        GameTask::Post([open, index]() { Pick(open, index); });
    }

}  // namespace Magelight::Launcher
