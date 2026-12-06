#pragma once
// MagelightCP's C++ API for other RED4ext plugins. Get it once the game has loaded the plugins:
//   auto get = reinterpret_cast<MagelightCP::GetApiFn>(GetProcAddress(GetModuleHandleW(L"MagelightCP.dll"),
//                                                                      "MagelightCP_GetApi"));
//   auto api = get ? static_cast<const MagelightCP::Api1*>(get(1)) : nullptr;
// A view is named by its mod id (the folder under r6/magelight) and its name in the manifest. Every call returns at
// once: it queues work for the page thread or reads what that thread published. Listeners run on the game thread,
// never while a game is loading.
#include <cstdint>

namespace MagelightCP {

// What a page sent with magelight.send, or the host's '__ready' / '__uimode'. The strings live for the call only.
using ListenerFn = void (*)(const char* mod, const char* view, const char* channel, const char* payload, void* user);

struct Api1 {
    std::uint32_t version;   // 1
    bool (*IsReady)();   // drawing works: the views are made and the host has not given up
    bool (*HasView)(const char* mod, const char* view);
    bool (*Show)(const char* mod, const char* view, bool show);
    bool (*IsVisible)(const char* mod, const char* view);
    bool (*Send)(const char* mod, const char* view, const char* channel, const char* text);
    bool (*OpenUIMode)(const char* mod, const char* view);
    void (*CloseUIMode)();
    bool (*Reload)(const char* mod, const char* view);
    // mod "" hears every mod. Not removable: register once, at load.
    void (*AddListener)(const char* mod, ListenerFn fn, void* user);
};

// What came after Api1, asked for on its own: get(2) is nullptr on a MagelightCP that does not have it.
struct Api2 {
    std::uint32_t version;   // 2
    // Views with "curve": true drawn bent like the game's HUD (on), or flat. Every mod's views; settings.json's
    // "curve" sets it at start.
    void (*SetCurve)(bool on);
    bool (*CurveOn)();
};

// The mod list (docs/CYBERPUNK.md, 4.1): the host's own page of cards for the views whose manifest says "launcher".
struct Api3 {
    std::uint32_t version;   // 3
    // The host has its list this session (docs/CYBERPUNK.md 4.1 says when it does not) and its page was made. False
    // before the views are made and once drawing is off, as IsReady.
    bool (*HasModList)();
    // Opens the list, for a mod that binds its own key or button to it. Like the list's key it does nothing while
    // another view holds UI mode (false); unlike the key it never closes the list (true when it is already open:
    // CloseUIMode closes it). False with no list, during a load, or once drawing is off.
    bool (*OpenModList)();
};

// get(1) is an Api1, get(2) an Api2, get(3) an Api3.
using GetApiFn = const void* (*)(std::uint32_t version);
}
