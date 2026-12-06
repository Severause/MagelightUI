#pragma once
#include "Manifest.h"

#include "../../src/LauncherCore.h"

#include <nlohmann/json_fwd.hpp>

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

// The mod list: one page of the host's own that lists the views whose manifest says "launcher", opened with the
// host's key. Picking a row opens that view as its hotkey would. The rules (titles, order, the page's message and its
// pick) are Magelight's, src/LauncherCore.h, and the page is the Skyrim host's (views/launcher/index.html, staged as
// resources/launcher/index.html). The rows are fixed once Prepare ran: views only come from manifests here.
namespace mlcp::launcher {

inline constexpr std::uint32_t kDefaultKey = 0xC9;   // Page Up (DirectInput), the Skyrim host's toggle key

// The player's say, settings.json: "launcher" is true, false, or Magelight.json's { "enabled", "hide" } ("hide" names
// rows to leave out, "ModId/viewName", any letter case); "launcherKey" moves the list's key (0 = no key, so no
// list). What is wrong is logged and left at its default.
struct Settings {
    bool enabled = true;
    std::uint32_t key = kDefaultKey;
    std::vector<std::string> hide;
};
Settings SettingsFrom(const nlohmann::json& root);

// Before Prepare only: a call after it changes nothing.
void Configure(Settings settings);

// The rows these views give the list, in the page's order: the listed ones `hide` does not name. Entry::view is
// the view's place in `specs`, from 1.
std::vector<Magelight::Launcher::Entry> RowsFor(const std::vector<manifest::ViewSpec>& specs,
                                                const std::vector<std::string>& hide);

// The list's own view, appended to `specs` when a view is listed and not hidden, the list is on, its page is
// installed and no view is bound to its key.
// Before the page thread starts: a view's id is its place in `specs`, from 1.
void Prepare(const std::filesystem::path& pluginDir, std::vector<manifest::ViewSpec>& specs);

// The list's view id; 0 when there is no list this session. Any thread.
int View();

// The list's page exists and can be opened: View() is set before the page thread makes the views, and stays set
// when the list's own view could not be made or drawing died. Any thread.
bool Usable();

// A script opens the list. As its key, it does nothing under another view that holds UI mode (false); unlike the
// key it never closes the list (true when the list is already open). False with no list this session, during a
// load and once drawing is off. Any thread.
bool Open();

// The mod id the list's view carries: no manifest may take it, and no script may drive it. Any letter case.
bool IsHostMod(const std::string& mod);

// The list is taking UI mode (input::Open): it gets its rows under a new number, so a pick made in an older list is
// dropped. Any thread.
void OnOpening();

// The list page sent on '__launcher' (it asks for its rows) or '__launch' (a pick, or 'close'). Page thread.
void OnPageMessage(const std::string& channel, const std::string& payload);
}
