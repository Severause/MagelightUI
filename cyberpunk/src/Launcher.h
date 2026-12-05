#pragma once
#include "Manifest.h"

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

// settings.json: "launcher": false turns the list off, "launcherKey" moves its key (0 = no key, so no list). Read
// by Prepare only: a call after it changes nothing.
void Configure(bool enabled, std::uint32_t key);

// The list's own view, appended to `specs` when a view is listed, the list is on, its page is installed and no
// view is bound to its key.
// Before the page thread starts: a view's id is its place in `specs`, from 1.
void Prepare(const std::filesystem::path& pluginDir, std::vector<manifest::ViewSpec>& specs);

// The list's view id; 0 when there is no list this session. Any thread.
int View();

// The mod id the list's view carries: no manifest may take it, and no script may drive it. Any letter case.
bool IsHostMod(const std::string& mod);

// The list is taking UI mode (input::Open): it gets its rows under a new number, so a pick made in an older list is
// dropped. Any thread.
void OnOpening();

// The list page sent on '__launcher' (it asks for its rows) or '__launch' (a pick, or 'close'). Page thread.
void OnPageMessage(const std::string& channel, const std::string& payload);
}
