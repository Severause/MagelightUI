#pragma once
// The mod list (1.11.0): one page of the host's own that lists the views mods opted in (a manifest view's
// "launcher" key, SetViewLauncherEntry, or a script's SetLauncherEntry), opened by the host's toggle key while
// nothing holds UI mode, or by the chord Magelight.json gives it. Picking a row opens that view as its hotkey would,
// or has its mod open it. Over the main menu it lists main-menu pages only. The rules are in LauncherCore.h;
// docs/MANIFEST.md has the key and the player's settings, docs/CPP.md the call, docs/PAPYRUS.md the script's.

#include "../api/MagelightUI_API.h"

#include <string>
#include <vector>

namespace Magelight::Launcher {

    // Magelight.json "launcher": { "enabled", "hide" }. Settings load, before any view exists.
    void Configure(bool enabled, std::vector<std::string> hide);

    // False once Magelight.json turned the list off. Any thread.
    bool Enabled();

    // The toggle key, with UI mode off and no dev page on the key. Game thread. True when the key was the list's:
    // it opened, or it would have but an engine menu, the console or game text entry is up. False when the list is
    // off or nothing is listed, and the key then does what it did before the list existed.
    bool Open();

    // The list's chord (Magelight.json launcher.vrChord / padChord) was pressed. Any thread. With no page up it
    // opens the list; with the list up it closes it (the VR chord: the pad's is not read while a page is up, and B
    // closes the list there); while another page holds UI mode it does nothing, as a hotkey that is not that
    // page's own.
    void Toggle(const char* source);

    // The list is up and holds UI mode. Any thread.
    bool HoldsUIMode();

    // A view of the host's own mod left UI mode. Game thread. When it is the list, calls the mod of a picked view
    // that opens itself (SetViewLauncherEntry's open), now that the list's exit has run.
    void OnHostUIModeExited(MAGELIGHT_API::ViewId view);

    // The list page's messages ('__launcher' and '__launch'), from the thread pages run on. `view` is the view the
    // message came from; anything not from the list's own view is dropped.
    void OnPageMessage(MAGELIGHT_API::ViewId view, const std::string& name, const std::string& arg);

}  // namespace Magelight::Launcher
