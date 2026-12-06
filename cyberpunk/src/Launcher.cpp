#include "Launcher.h"

#include "Input.h"
#include "Log.h"
#include "Views.h"

#include "../../src/HotkeyNames.h"
#include "../../src/PathTextCore.h"

#include <nlohmann/json.hpp>

#include <atomic>
#include <mutex>

namespace mlcp::launcher {
namespace {
namespace fs = std::filesystem;
namespace core = Magelight::Launcher;

constexpr const char* kHostMod = "Magelight";
constexpr const char* kPage = "launcher/index.html";   // under <plugin>/resources

std::atomic<bool> g_prepared{false};
std::atomic<int> g_view{0};

// Written by Configure, read by Prepare, both before any other thread can ask.
auto& g_settings = *new Settings();

// Written by Prepare, before any other thread can ask; never changed after.
auto& g_entries = *new std::vector<core::Entry>();   // the rows in the page's order; Entry::view is the view's id

std::mutex g_mutex;                    // the number and the message of the list last sent
std::uint32_t g_open = 0;
auto& g_payload = *new std::string();
}

Settings SettingsFrom(const nlohmann::json& root) {
    Settings out;
    if (!root.is_object()) return out;
    if (const auto it = root.find("launcher"); it != root.end()) {
        if (it->is_boolean()) {
            out.enabled = it->get<bool>();
        } else if (it->is_object()) {
            for (const auto& [k, v] : it->items()) {
                if (k == "enabled") {
                    if (v.is_boolean()) out.enabled = v.get<bool>();
                    else Log("settings: launcher.enabled is not true or false, left on");
                } else if (k == "hide") {
                    if (!v.is_array()) {
                        Log("settings: launcher.hide is not a list of \"ModId/viewName\", ignored");
                        continue;
                    }
                    for (const auto& h : v) {
                        if (h.is_string()) out.hide.push_back(h.get<std::string>());
                        else Log("settings: launcher.hide holds an entry that is not text, ignored");
                    }
                } else if (k == "vrChord" || k == "padChord") {
                    Log("settings: launcher.%s is the Skyrim host's: this host reads no controller", k.c_str());
                } else {
                    Log("settings: launcher: unknown key '%s', ignored", k.c_str());
                }
            }
        } else {
            Log("settings: 'launcher' is not true, false or { \"enabled\", \"hide\" }, left on");
        }
    }
    if (const auto it = root.find("launcherKey"); it != root.end()) {
        std::string err;
        const std::uint32_t code = Magelight::HotkeyNames::Parse(*it, err);
        if (err.empty()) out.key = code;
        else Log("settings: launcherKey %s, Page Up kept", err.c_str());
    }
    return out;
}

void Configure(Settings settings) {
    if (!g_prepared) g_settings = std::move(settings);
}

bool IsHostMod(const std::string& mod) { return core::LowerAscii(mod) == core::LowerAscii(kHostMod); }

int View() { return g_view.load(std::memory_order_relaxed); }

std::vector<core::Entry> RowsFor(const std::vector<manifest::ViewSpec>& specs, const std::vector<std::string>& hide) {
    std::vector<core::Entry> entries;
    for (std::size_t i = 0; i < specs.size(); ++i) {
        const auto& s = specs[i];
        if (!s.listed || s.host) continue;
        core::Entry e;
        e.view = i + 1;
        e.key = core::KeyOf(s.mod, s.name);
        if (core::IsHidden(hide, e.key)) continue;
        e.modName = core::CleanTitle(s.modName.empty() ? s.mod : s.modName);
        e.title = core::CleanTitle(s.listTitle.empty() ? e.modName : s.listTitle);
        if (e.title.empty()) e.title = core::CleanTitle(s.mod);
        if (!s.listIcon.empty()) e.iconUrl = Magelight::PathText::ToRelativeFileUrl(s.mod + "/" + s.listIcon);
        entries.push_back(std::move(e));
    }
    core::Sort(entries);
    return entries;
}

void Prepare(const fs::path& pluginDir, std::vector<manifest::ViewSpec>& specs) {
    if (g_prepared.exchange(true)) return;
    std::size_t listed = 0;
    for (const auto& s : specs) listed += s.listed;
    if (!listed) return;
    std::vector<core::Entry> entries = RowsFor(specs, g_settings.hide);
    if (entries.empty()) {
        Log("launcher: %zu view(s) listed, every one hidden by \"hide\" in settings.json: no mod list", listed);
        return;
    }
    const std::uint32_t key = g_settings.key;
    if (!g_settings.enabled || !key) {
        Log("launcher: %zu view(s) listed, but the mod list is off in settings.json", entries.size());
        return;
    }
    std::error_code ec;
    if (!fs::is_regular_file(pluginDir / "resources" / fs::path(kPage), ec)) {
        Log("launcher: resources/%s is missing, no mod list this session", kPage);
        return;
    }
    if (entries.size() > core::kMaxEntries) {
        Log("launcher: %zu views are listed; the list shows the first %zu", entries.size(), core::kMaxEntries);
        entries.resize(core::kMaxEntries);
    }
    // A view on the list's key keeps it, and there is then no list: which of two rows a key reaches would depend on
    // their layers.
    for (const auto& s : specs) {
        if (s.hotkey != key) continue;
        Log("launcher: %s/%s is bound to the mod list's key (%u) and keeps it: no mod list this session. Set "
            "\"launcherKey\" in settings.json to another key", s.mod.c_str(), s.name.c_str(), key);
        return;
    }
    manifest::ViewSpec list;
    list.mod = kHostMod;
    list.name = "launcher";
    list.path = kPage;
    list.host = true;
    list.layer = 2;
    list.fullscreen = true;   // the page centres its own panel
    list.hotkey = key;
    specs.push_back(std::move(list));
    g_entries.swap(entries);
    g_view = static_cast<int>(specs.size());
    Log("launcher: %zu view(s) listed, key %u", g_entries.size(), key);
}

bool Usable() {
    const int list = View();
    if (!list || input::Disabled()) return false;
    for (const auto& r : views::Layout())
        if (r.id == list) return true;
    return false;
}

bool Open() {
    const int list = View();
    return list && input::OpenUIModeIfFree(list);
}

void OnOpening() {
    const int list = View();
    if (!list) return;
    std::string payload;
    {
        std::lock_guard lock(g_mutex);
        g_payload = core::PayloadJson(g_entries, ++g_open);
        payload = g_payload;
    }
    views::Send(list, "__launcher", payload);
}

void OnPageMessage(const std::string& channel, const std::string& payload) {
    const int list = View();
    if (!list) return;
    if (channel == "__launcher") {
        // The page asks as it loads. One that reloaded with the list up lost its rows: it gets them again.
        if (input::UiModeView() != list) return;
        std::string again;
        {
            std::lock_guard lock(g_mutex);
            again = g_payload;
        }
        if (!again.empty()) views::Send(list, "__launcher", again);
        return;
    }
    if (payload == "close") {
        input::CloseUIMode(list);
        return;
    }
    std::uint32_t open = 0;
    std::size_t index = 0;
    if (!core::ParsePick(payload, open, index) || index >= g_entries.size()) return;
    {
        std::lock_guard lock(g_mutex);
        if (open != g_open) return;
    }
    // The picked view takes UI mode from the list, which closes as any view does when another opens.
    if (!input::SwitchUIMode(list, static_cast<int>(g_entries[index].view)))
        Log("launcher: %s was not opened", g_entries[index].key.c_str());
}
}
