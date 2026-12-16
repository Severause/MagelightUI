# Magelight UI — the C++ tier

The C++ tier is for an SKSE plugin that needs more than a manifest or Papyrus
can do: per-frame data into a page, texture images (render an actor into the
UI), custom JS listeners, owning UI mode, VR controller bindings. If a static
HUD or a hotkey-toggled config page is all you need, use the
[manifest tier](MANIFEST.md) — no DLL required.

There are two headers, both in `api/`, both header-only (no import library —
the host is reached by `GetModuleHandle`/`GetProcAddress`):

- **`MagelightUI_API.h`** — the raw C ABI. One struct of function pointers per
  API version; you acquire it and call the vtable. This is the whole contract.
- **`MagelightUI_Mod.h`** — an *optional* convenience wrapper over it. Owns
  `RegisterMod`/`UnregisterMod`, pre-fills the `size` fields, and turns the one
  `onEvent` callback into per-view `onClose`/`onError` slots. Use it to skip
  ~50 lines of boilerplate; ignore it if you want zero abstraction.

Vendor both headers into your plugin (copy them in, or add `api/` to your
include path). They depend only on the standard library and, for the raw
header, `<d3d11.h>` forward decls. Include CommonLib (or your precompiled
header) first: the raw header includes `<windows.h>`, and CommonLibVR stops
with "Windows API detected" when that comes before it.

## Minimum viable plugin

This is a complete SKSE plugin that puts a page on screen and logs when the
user closes it. It uses the wrapper; the raw-header equivalent is in the
comments.

```cpp
#include <SKSE/SKSE.h>               // CommonLib first (see above)
#include "MagelightUI_Mod.h"        // pulls in MagelightUI_API.h
#include <filesystem>

static MAGELIGHT_API::MagelightMod g_mod;
static MAGELIGHT_API::ViewId       g_view = 0;

// Your pages live under Data\Magelight\<modId>\...  — resolve that from the
// running exe, NOT a relative path (the host loads an absolute file:/// URL).
static std::string PagePath()
{
    wchar_t buf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    auto p = std::filesystem::path(buf).parent_path()
           / L"Data" / L"Magelight" / L"MyMod" / L"views" / L"panel" / L"index.html";
    const auto u = p.u8string();   // UTF-8: p.string() throws for a folder the ANSI code page cannot spell
    return std::string(reinterpret_cast<const char*>(u.data()), u.size());
}

static void OnMessage(SKSE::MessagingInterface::Message* m)
{
    if (m->type != SKSE::MessagingInterface::kDataLoaded) return;

    // acquire: false = Magelight absent or older than 0.16.0 (it logs why).
    if (!g_mod.acquire("MyMod", "My Mod", 0, 16, 0)) {
        SKSE::log::warn("MyMod: Magelight UI 0.16.0+ not present — UI disabled");
        return;
    }
    const std::string page = PagePath();
    g_view = g_mod.createView("panel", page.c_str(),
                              MAGELIGHT_API::Layer::Panel,
                              { .fullscreen = true });     // a self-scaling page
    if (!g_view) {
        SKSE::log::error("MyMod: view refused — {}", g_mod.v4()->GetLastErrorMessage(g_mod.id()));
        return;
    }
    g_mod.onClose(g_view, [](MAGELIGHT_API::ViewId) {
        SKSE::log::info("MyMod: the user closed the panel");
    });

    // Open it with F13 (DirectInput scancode 0x64); a page in the Panel layer
    // takes UI mode (cursor + suspended game controls) when its key fires.
    g_mod.v4()->BindHotkey(g_view, 0x64, MAGELIGHT_API::kHotkeyActionToggleUIMode);
}

extern "C" __declspec(dllexport) bool SKSEPlugin_Load(const SKSE::LoadInterface* skse)
{
    SKSE::Init(skse);
    SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
    return true;
}
```

The page (`Data\Magelight\MyMod\views\panel\index.html`) is any HTML. To talk
to the plugin, the page uses `window.magelight.send(name, arg)` and
`window.magelight.on(name, fn)`; on the C++ side you push with
`v4()->InvokeJS(view, "window.foo(...)")` or the typed `EvalJS`, and receive
with `v4()->RegisterJSListenerEx(view, "name", cb, user)`.

Use `InteropCall` to send data as a string. From 1.12.1 the host passes the channel and payload directly
to JavaScript. The [page replay limits](SDK.md#the-page-contract-host-side) apply until a listener subscribes.

For a changing texture, register once and use `UpdateTextureImage` or `InvalidateImage`. Detach every page
reference before `UnregisterImage`. From 1.12.1 the host releases the image on its render thread and the
async driver retires it after earlier recorded work. Previously returned URL pointers stay valid.

## The rules that bite

- **Names and handles.** `modId` (`ModDesc::modId`, a manifest's `modId`, the page's `__MAGELIGHT__.modId`) is
  your mod's name, a string. `ModId` is the number `RegisterMod` returns and every per-mod call takes; `ViewId` is a
  view's number. From 1.10.1 the header also calls them `ModHandle` and `ViewHandle`: the same types, so code
  written with either name works with any host.
- **Threads.** Only your `onEvent` (and the wrapper's `onClose`/`onError`)
  and `EvalJS` results arrive on the callback thread you pass to `acquire` —
  default `GameThread`, the only thread where `RE::` engine state is safe.
  JS listeners (`RegisterJSListenerEx`, and v1 `RegisterJSListener`) are called
  inline on the **render thread**, mid-frame, whatever thread you chose: copy
  the argument (it is valid only during the call) and post the work with
  `v4()->PostGameTask(fn, user)` (host 0.30.1+) before you touch anything
  `RE::`, never SKSE's `AddTask`: these callbacks run inside the game's Present,
  where on Skyrim VR an `AddTask` can hang the game (the threading contract in
  `MagelightUI_API.h` says why). By default on host 1.7.0+ (flat; `Magelight.json`
  `"pageThread": false` opts out) the render thread is Magelight's own page thread instead,
  running beside the game: the same rules hold there, and `RE::` from a
  listener is then a race with the game, not merely bad form.
  `QueryCapability("pagethread")` is 1 in that mode. Magelight's own functions are safe to call from
  there; every one is callable from any thread. VR button callbacks
  (`BindVRHotkeyCallback`, `SetVRButtonListener`) run on the **present thread**;
  post from them the same way. `fn` is a plain function pointer, so box the copy:

  ```cpp
  void OnClick(MAGELIGHT_API::ViewId, const char* arg, void*)
  {
      auto* copy = new std::string(arg ? arg : "");
      auto run = [](void* user) {
          std::unique_ptr<std::string> text(static_cast<std::string*>(user));
          // RE:: is safe here
      };
      if (v4()->hostVersionNumber >= 3001) {
          v4()->PostGameTask(run, copy);
      } else {   // an older host: post from a thread of your own
          std::thread([run, copy]() { SKSE::GetTaskInterface()->AddTask([run, copy]() { run(copy); }); }).detach();
      }
  }
  ```
- **Exceptions.** A C++ exception your JS listener, event handler, EvalJS, DOM-ready or UI-mode exit callback or VR
  button callback lets out ends that call and nothing else (1.7.2): the log names the callback, the exception and the
  stack that threw it, and the page gets no error. A fault (an access violation) in a JS listener or a DOM-ready, UI-mode
  exit or VR callback still turns the overlay off for the session, and one in an event handler or EvalJS callback still
  disables that mod's event sink.
- **Versioning.** Anything added after your `minHost` must be gated:
  `if (v4()->hostVersionNumber >= 2100) v4()->BindVRHotkeyCallback(...)`, or
  `if (v4()->QueryCapability("vr")) ...`. The packed number is
  `MAJOR*10000 + MINOR*100 + PATCH`. See [CHANGELOG.md](../CHANGELOG.md) for
  which version added which call.
- **Absolute page paths.** The host loads a `file:///` URL and serves files
  from the `Data\Magelight` tree and from the directory of every page kept
  elsewhere (a page laid out under another UI mod's own folder, e.g.
  `Data\<OtherUI>\views\...`; pages outside `Data\Magelight` load as of
  0.28.1). The file system cannot tell which page asks, so every page reads
  that whole union. Such a page reads only its own folder: pages that share
  files above it need `AddPageRoot` (1.9.2, "Pages that share files above
  their own folder" below).
  Resolve the path from `GetModuleFileNameW`, not the working directory.
- **Network.** Since 0.30.0 every mod's pages are file-only by default
  (`NetworkPolicy::FileOnly`): they read their own files (see the previous
  point) and the host's runtime folder, and nothing over the network. Opt in with
  `SetNetworkPolicy(mod, policy)` once after `RegisterMod`:
  `NetworkPolicy::LoopbackOnly` adds `http(s)` and `ws(s)` to this machine
  (`localhost`, `127.0.0.1`), for your own local server or a companion app;
  `NetworkPolicy::Any` reaches any host with any scheme (the internet:
  catalogs, indexes, a user-set endpoint). It applies to all of that mod's
  views and each change is logged. (`FileOnly` as a value is new in 0.30.0;
  an older host reads it as `LoopbackOnly`.) Before 0.30.0 the default was
  `LoopbackOnly`, so a mod that relied on reaching a local server must now
  call `SetNetworkPolicy(mod, NetworkPolicy::LoopbackOnly)`; the call exists
  since 0.28.2 (`hostVersionNumber >= 2802`), and on 0.28.2 to 0.29.x it only
  restates the old default. Views created through the v1-v3 `CreateView`
  belong to no mod: they are file-only and cannot opt in. A page that needs
  `LoopbackOnly` or `Any` must be created with `CreateViewEx` under a
  registered mod.
- **Register early.** Call `RegisterMod` at `kDataLoaded` at the latest, before
  any script runs. A script that registers your slug first, or touches the
  manifest mod you ship under it, owns that mod for the session, and your
  `RegisterMod` then returns `InvalidMod`. If you adopt a manifest mod and your
  DLL's name sorts before `Magelight.dll`, your `kDataLoaded` comes first and
  the manifest's views appear only after Magelight's: find them with `FindView`
  on their `ViewDomReady` or later, not right after `RegisterMod` (see
  "What happens at runtime" in `MANIFEST.md`).
- **One UI-mode owner.** Only one view holds UI mode (cursor + input) at a
  time; `RequestUIMode` returns `Busy` (or queues with `kUIModeFlagQueue`) if
  someone else holds it. A HUD/click-through view never takes UI mode.
- **Polled keys read up under another mod's page.** From 0.31.10, while a page
  holds UI mode, `GetAsyncKeyState` and `GetKeyState` called from an SKSE plugin
  read every keyboard key as up (mouse buttons and toggle bits pass). Your DLL is
  exempt while your own view holds UI mode, provided your `RegisterMod`
  callbacks (`onEvent`, else `onLog`) live in that DLL. From 1.8.0 your page
  can let other plugins' reads through: see "Letting other plugins read keys".

## Trust model: views are addressable, not owned

The C ABI carries no caller identity. Any plugin that knows a view id can
call `ShowView`, `Navigate`, `DestroyView`, `EvalJS` and the
listener-registration functions on it — including another mod's ids. That
is deliberate: the Skyrim modding ecosystem is cooperative and cross-mod UI
coordination is a feature (see `FindView`). But it is **not** isolation.
What the host does isolate per mod: storage (per-mod sessions), network
(file-only unless the mod opts in with `SetNetworkPolicy`; reads stay inside
the page roots, but not inside the page's own mod folder), hotkeys (first registrant wins), and
page calls (since 0.30.0 a page's `window.magelight.send` reaches only the
listeners of the view it is in; it cannot call another view's). What it does
not isolate between plugins: view control and JS execution inside an
already-created view. The etiquette follows: drive only your own views, and
coordinate with other mods through the channels they document — never by
reaching into their pages.

Storage jars are shared by name. The default `sessionName` (isolated) gives
your mod a jar named after its `modId`, which only your mod uses. A custom
`sessionName` is shared with every mod that names it and with any mod whose
`modId` is that name; `"default"` is the jar all v1-v3 views use. Scripts
cannot drive a mod whose jar a plugin uses, but another mod's pages can still
run in it. If your storage must stay out of other mods' reach, keep the
isolated default.

Scripts get less reach (0.30.0). A mod registered through this API
(`RegisterMod`/`RegisterModEx`, including a manifest mod your DLL adopted) is
**plugin-owned**: Papyrus `RegisterMod`, `CreateView`, `ReleaseUIMode` and
`SetNetworkPolicy` refuse its slug, and every Papyrus call that acts on its
views (`ShowView`, `RequestUIMode`, `Call`, `Eval`, `EvalAsync`,
`RegisterListener`, `BindHotkey`, …) does nothing and returns false. Scripts
can still read: `FindView`, `IsVisible`, `IsUIModeActive`, `GetUIModeView`,
`GetLastError`. The same refusals cover a script-tier mod whose storage jar
is the default one or a plugin's session name. If scripts should open your
panel, register a Papyrus native
of your own that does it (`examples/Magelight.InspectTarget`). See
[PAPYRUS.md](PAPYRUS.md#which-mods-a-script-can-drive).

## Adopting a manifest mod from C++

If you also ship a `manifest.json` under the same `modId`, your DLL adopts it:
call `RegisterMod` with that id and you can drive its declared views. Resolve
each view's id from its name with `v4()->FindView(id(), "viewName", &out)`
(0.26.8+). This lets a designer lay out views in the manifest and the DLL fill
them with live data. Adopting makes the mod plugin-owned, so scripts can no
longer drive its views (see the trust model above).

## IME (Chinese, Japanese, Korean input)

Nothing to do. When a text field in your page takes focus while the page holds
UI mode, the host attaches the window's IME context (never for a password
field or an `<input type="number">`, where the player types plain digits with
the IME on, as in a browser); the composition text shows inline in the field, a
field in a same-origin iframe or a `contenteditable` region included, with the
`compositionstart`, `compositionupdate` and `compositionend` events a browser
fires; the committed text replaces it as the composition ends. While a
composition is open, Enter, Space, Escape, the arrow keys and the number keys
belong to the IME and your key handlers do not see them. Escape is the IME's
whole: the first one closes the candidate list, the next cancels the reading
(text already committed stays), and neither, nor the key-up or auto-repeat of
the one that ended the composition, leaves UI mode or reaches your page as a
key, captured Escape or not; only an Escape with no composition open does what
Escape does. An IME that commits on Escape and passes the key on, as the
Korean IME commits a syllable (and as IMEs pass on Enter and Space after a
commit), gives your page that Escape like any other, after the commit is in the
field: one Escape commits the syllable and closes or reaches the page. A click in the field mid-composition keeps the reading: it goes on
composing where it was, and the IME commits it there; a click in another field
keeps it as typed, and so does UI mode ending or moving to another view, and a
composition the IME ends while the game window has lost the keyboard focus
(Alt+Tab). Not
available in VR, where the VR keyboards own text entry.

The Windows IME windows do not draw over the game, so the host shows none and
the page core draws the IME's candidate list in a box at the composition: below
the reading's first character (the clause the IME converts next, once it has
converted clauses), above it when there is no room below, kept in the window.
The row the IME selected is highlighted: the one Space or Enter acts on (none
for the Japanese IME's predictions before converting, where Space converts to
its own choice). Since 1.5.0; `QueryCapability("imeCandidates")`
(`window.__MAGELIGHT__.capabilities.imeCandidates`). The box follows your theme
through CSS custom properties: `--ml-ime-bg`, `--ml-ime-fg`, `--ml-ime-border`,
`--ml-ime-font`, `--ml-ime-selected-bg`, `--ml-ime-selected-fg` and
`--ml-ime-max-width` (34em by default, never past 90% of the window; a longer
candidate is cut with an ellipsis). Without `--ml-ime-font` the box takes the
focused field's font family at the size the field's text is drawn at (in an
iframe or under another zoom too), with a line height of 1.4, so the list
matches the text being typed; with no field it is 14px sans-serif.
`--ml-ime-font` (a `font` shorthand) replaces all of that. The box's padding is
in em, so it follows the font. Each colour the page leaves unset comes from the
first of: the page's matching `--ml-tooltip-bg`, `--ml-tooltip-fg` or
`--ml-tooltip-border`; the focused field (its text colour; what is painted under
its centre: the background colours and gradients of every element there, in
front of it or behind it, `pointer-events: none` layers such as a backdrop or a
vignette included, a linear gradient read at that point and a radial or conic
one averaged, composited front to back down to an opaque ground, through an
iframe into its page, over black where the game shows through; its border or a
mix of the two; `url()` images and `backdrop-filter` are not read); the
defaults (`#1e1e20` ground, `#f0f0f0` text, `#5c5c60`
border). Unless the page sets `--ml-ime-bg` or `--ml-ime-fg`, text and ground
under 3:1 apart fall back to the defaults. The selected row, without
`--ml-ime-selected-*`, is the ground mixed toward the text with the text on it
(the text and ground swapped when that would read under 3:1), and the default
grey over the default colours. Colours are read each time the list changes. The box lives in `<body>`, so a UI scale applied as a `zoom` on
`<body>` scales it with the page, and it is placed in the page's own
coordinates at any zoom or device scale. A field in a same-origin iframe (an
editor written into `about:blank`, such as CodeMirror) gets the box in the top
page, at its composition.

Every change first fires a cancelable `magelight:ime` window event whose detail
is the whole state, before the page core draws the box for it:

```json
{ "state": "candidates", "text": "",
  "composition": "東京", "caret": 2,
  "candidates": ["東京", "とうきょう", "トウキョウ", "東京都"], "selectedIndex": 0,
  "clauses": [0, 2], "target": 0,
  "anchor": { "x": 222, "y": 104, "h": 24 } }
```

`state` is `start`, `compose`, `commit`, `candidates` (a list opened, changed
or closed) or `end` (empty: hide what you draw); `text` is the committed string
on `commit` and the composition on `compose` (empty otherwise), as before 1.5.0;
`caret` counts UTF-16 units into `composition`; `candidates` is the page the IME
shows and `selectedIndex` is within it (`-1` for none); `clauses` are the clause
boundaries in UTF-16 units (`0` first, the composition's length last; `[]` when
the IME reports none) and `target` is the index of the clause the IME converts
next (`-1`: none, as while the reading is unconverted); `anchor` is where the
IME's window would open, the top-left and height of the character it anchors
on (else of the caret), in the view's CSS px (`getBoundingClientRect`'s at no
zoom, for a field in an iframe too), or `null`. The composition is the field's
own: when the event fires the field already holds it. A page that draws its own
candidate list sets `data-ml-ime="off"` on the field, an ancestor or an iframe
on the way to it (`<html>` for the whole page), and the page core then draws no
box. Cancelling the event (`preventDefault()`) does the same for that one
change only, so a page that opts out that way cancels every event.
`QueryCapability("ime")` says the host attaches the IME to text fields at all
(flat only: 0 in VR since 1.5.0).

## Escape, loopback, and the other 0.28.0 hooks

- **Escape.** By default Escape leaves UI mode (never while an IME composition
  is open: that Escape is the IME's, see "IME"). When a modal or an editing
  control should handle it instead, call `SetEscapeCapture(view, true)` (or
  from the page: `magelight.send('__escapecapture','1')`); Escape then
  arrives as an ordinary keydown/keyup and UI mode stays. Clear it when the
  control closes. Feature-detect with `QueryCapability("escapecapture")`.
  From 1.9.0 the keyboard's Escape asks the view that has the keyboard (see
  "Sharing the keyboard"), and the gamepad's B the view holding UI mode.
  The host's toggle key (PageUp unless `Magelight.json` sets `toggleKey`)
  always leaves UI mode, captured or not. With UI mode off it opens the mod list when a
  manifest view is listed (1.11.0, `MANIFEST.md`).
- **Local servers.** Once the mod has called
  `SetNetworkPolicy(mod, NetworkPolicy::LoopbackOnly)` (required since
  0.30.0, see Network above), a page may `fetch()`
  `http://127.0.0.1:<port>` (or `localhost`), or open a WebSocket there —
  your own server on this machine. Anything else is refused.
  `QueryCapability("loopback")`.
- **Inspector, z-order, scroll step.** `ShowInspector`, `SetViewOrder`,
  `SetScrollStep` — see the header (`QueryCapability("inspector")`,
  `"vieworder"`, `"scrollstep"`). Page console output reaches you as the
  `ConsoleMessage` host event; there is no separate console callback. The
  event carries every message in full; `Magelight.log` records only what the
  player's `consoleLog` allows (0.31.0: warnings and errors by default, cut at
  2 KB, 20 lines a second per view). `QueryCapability("consolelog")` answers
  that level (0 none, 1 errors, 2 warnings, 3 all); forward your own lines
  from the event when you need them and it is below 3. Keep secrets out of a
  page's console output either way. Since 1.5.0 (`QueryCapability("scripterrors")`)
  an `Error` argument arrives as its message, the JSON of its own fields when
  it has any (`Error: x {"code":"E_FOO"}`), and its stack (it was that JSON
  alone, `{}` for an Error with no fields of its own), and an exception your
  `InvokeJS` script or an `InteropCall` handler leaves uncaught arrives as a
  level-2 `ConsoleMessage` too (`y` = the line it was made at, 0 when that is
  not known, the detail its message and stack) and is logged as
  `[view N InvokeJS/ERROR]` or `[view N InteropCall('fn')/ERROR]`; `EvalJS`
  hands its exception to your callback instead. Your script runs unnamed,
  which lets a relative `import()` in it resolve against the page, and its
  stack frames carry no location. What decides the line is who is on the stack
  when the error is made, not who owns the code. With no frame that names a
  script, `y` and the log line (`line 3:31 of an unnamed script`) give the line
  of the unnamed code that made it: your script's, or the line of a page's eval
  or `new Function` code your script called directly. When a page file is on
  the stack, `y` is the line in the page file that made the error, or 0 when
  unnamed code it reached made it: eval or `new Function` code, or a function
  of yours that the page's code called (a callback you passed it), whose frame
  is a bare `@` above the page's; the first frame with a file is then where the
  page reached it, and nothing gives the line in your function. An `Error`
  subclass is made at its constructor's `super(...)` call, so one with no
  constructor of its own, yours or the page's, made from your script reports
  JSC's built-in constructor, `line 1:28`, and made from page code reports no
  line. A value thrown with no stack (a string, a plain object, a
  `DOMException` from a DOM call) has `y` 0 and no frames: only its text.

## UI sounds (0.29.0)

Ultralight has no media stack — `<audio>` and Web Audio do nothing — so the
host plays through the game's own audio, which also respects the player's UI
volume. Three ways in, all the same names:

- **Markup, no code.** `data-ml-sound="click"` on any element plays on click
  (keyboard activation too); `data-ml-sound-hover="focus"` plays on entering
  the element. The injected bridge wires both up; hover is throttled host-side
  (one per ~60 ms per view). Page-driven sounds play only while the view is
  visible.
- **Page script.** `magelight.sound('cancel')` (SDK: `host.sound`, React:
  `useSound()`).
- **C++ / Papyrus.** `PlayUISound(view, "cancel")` on a refused action, no page
  round-trip; `Magelight.PlaySound(view, name)`. Gate on `hostVersionNumber
  >= 2900` or `QueryCapability("sound")`.

Names: `ok`/`click`, `cancel`, `prevnext`, `focus`/`hover`, `open`, `close`,
`inactive` — the vanilla `UIMenu*` descriptors, resolved by FormID (EditorIDs
are unreliable at runtime on VR); **any vanilla `UI*` / `ITM*` descriptor by its
EditorID** (`UIJournalOpen`, `UISelectOn`, `ITMGoldUpSD`, `ITMBookOpenSD` — all
134, case-insensitive, from a generated FormID table); `none` for explicit
silence; or `Plugin.esp|0xFormID` for any SNDR your mod ships. An unknown name logs once and stays silent. `SetViewSounds(view,
"open", "close")` (manifest `"sounds"`) makes a menu sound like a menu on
UI-mode enter/exit with zero page code; it is off unless you ask. There is
deliberately no file playback: a loose `.wav` path would be a new attack
surface (SECURITY.md) and would bypass the audio settings.

## Asking for UI mode again

`UIModeEntered` says the mode came to a view: a view entered UI mode, or the mode moved to it from another of
your views. A `RequestUIMode` that moves nothing sends none, so do not wait for one after it (the one exception
is a reclaim, the fourth row). The event is the same in every row: it carries no detail, so a switch and a first
entry look alike.

| `RequestUIMode(view, flags)` when | Returns | `UIModeEntered` |
|---|---|---|
| nobody holds UI mode | `Ok` | one, when the entry runs (or `UIModeRefused`) |
| another of your views holds it | `Ok` | one (or `UIModeRefused`) |
| `view` already holds it | `Ok` | none, with the same flags or others. `kUIModeFlagPause` and `kUIModeFlagPassPolledKeys` take the request's value in place (leaving one out turns it off; "Pause retarget", below); `kUIModeFlagNoTextEntry` stays as it was at entry, and a hidden view is not shown again |
| `view` already holds it, and `kUIModeFlagReclaim` withdrew a release of yours that had not run | `Ok` | one (or `UIModeRefused`; "A quick close and reopen", below) |
| your earlier request has not entered yet | `Busy` (`Ok` with `kUIModeFlagQueue`: see below) | none for this call; the earlier request still gets its `UIModeEntered` or `UIModeRefused` |
| someone else holds it | `Busy`, or `Ok` with `kUIModeFlagQueue` | one when your turn comes, if queued |

Do not repeat a request with `kUIModeFlagQueue` while your earlier one has not entered: the repeat waits behind
your own entry. It is entered when that mode ends any way but your own release (Escape, for one), so the page
opens again, or at once if the first entry is refused. `ReleaseUIMode`, `CancelUIModeRequest` or destroying the
view withdraws it.

## A quick close and reopen (1.1.0)

`RequestUIMode` and `ReleaseUIMode` only queue the entry or the exit: the host runs it on a later
game-thread task, and a busy frame (a page's first parse, a save's load) can hold it for hundreds of
milliseconds. Two orders catch a mod that closes and reopens quickly:

- **A close before the entry ran.** `ReleaseUIMode` withdraws no entry that is already posted (only your
  queued requests): it returns
  `Ok` and the entry still runs, so the mod gets a `UIModeEntered` it no longer wants and has to give the
  mode back. Call `CancelUIModeRequest(mod)` instead, before any `ReleaseUIMode`: `Ok` means the entry
  (and any `kUIModeFlagQueue` request of yours) was withdrawn, and no `UIModeEntered` or `UIModeRefused`
  follows for it. `Denied` means it already ran: its event is on its way, and you release once it is
  entered, as before.
- **A reopen before the exit ran.** A `RequestUIMode` from the mod that still holds the mode retargets it
  in place and returns `Ok`, and then the release's queued exit takes the mode away (`UIModeExited`).
  Add `kUIModeFlagReclaim` to the reopen: your release that has not run is withdrawn and the mode is kept,
  retargeted to the new view and pause, with no `UIModeExited` for that release; a `UIModeEntered`
  confirms it, the same view included. A view you hid with the release needs `ShowView(view, true)`.

Both are opt-in: a mod that never calls `CancelUIModeRequest` or passes the flag sees the earlier
behaviour, events included. Gate on `hostVersionNumber >= 10100` and `QueryCapability("uimodecancel") == 1`;
an older host ignores the flag.

## Device scale and the pause retarget

- **Real DPI (0.26.9).** `ViewDesc::uiScale` is Ultralight's device scale:
  the page's `devicePixelRatio`, rasterised at that scale (0 = the host
  default). `SetViewScale(view, scale)` changes it on a live view and keeps
  the page (no reload): the render thread applies it at the start of its
  next frame, in one Ultralight call with any size a `SetViewBounds` left
  pending, the page lays out again in that frame and is painted at the new
  scale. Its `resize`, `matchMedia` `change` and `ResizeObserver` callbacks
  run once, in that frame's paint (a hidden view's in the paint of its next
  show or prepaint, whichever comes first: a `SetViewPrepaint` view is
  prepainted about 1.5 s after the change, still hidden, never in VR), never
  inside the call. A `SetViewScale` with the scale the view already has, like
  a `SetViewBounds` that ends at the size it has, makes no call from 1.5.0
  (on 2.0 such a call lays the page out again; see below). Before 0.28.5 the
  host made the change on the caller's
  thread, where it crashed the game for a consumer three times out of three;
  it has not run in game since, which is why `RebuildViewAtScale` below
  exists. Offline, on real mod pages changed live from
  1.0 to 1.25, 1.35 or 1.5 and back, on Magelight's GPU driver and the CPU
  renderer, a live change draws like a page loaded at that scale, text
  included, on Ultralight 1.4 (hosts before 1.5.0) and 2.0 (1.5.0) alike
  wherever the view's width and height divided by the scale are whole
  numbers (1.4 leaves a few small spots, 2.0 a few edge pixels a few levels
  of anti-aliasing apart). Where they are not, as at most real UI scales,
  1.4 still matches, but 2.0 lays the two out a pixel apart. On 2.0 a View
  that is resized or rescaled after it was created gets that CSS size
  rounded up, and a View created at that size and scale gets it rounded down
  (`innerWidth` 1423 against 1422 for 1920 px at 1.35, 854 against 853 for
  1280 px at 1.5; 1.4 rounds down both ways). That is not only `SetViewScale`:
  a `SetViewBounds` to a new size and a fullscreen view following a new
  resolution or VR panel size give the rounded-up size too (a view loaded at
  1600x900 at 1.35 reads 1185x666, and 1423x800 once resized to 1920x1080), while its first
  load, its wake from hibernation and `RebuildViewAtScale` create the View
  and round down. So what fills the view can sit a pixel apart between two
  opens, and the page created at the scale can leave its last pixel column or
  row undrawn. Until a live change is confirmed in
  game, prefer `RebuildViewAtScale` on a page that has loaded. Clamped 1.0..3.0 since 0.30.3
  (below 1 Ultralight clipped the page to scale squared of the view; shrink a
  page with a CSS transform instead). Cutout and
  image rects are in VIEW pixels = CSS px x scale. `GetViewInfo` reads it
  back. Gate on `hostVersionNumber >= 2609`.
- **Rebuild at a scale (0.31.7).** `RebuildViewAtScale(view, scale)`: the
  host releases the View at its next frame and loads the page again in a new
  View created at that scale (what hibernation does), instead of re-laying
  the live page out. The page reloads, so keep what it must survive in
  `localStorage` and send again on `ViewReloaded` (or your `onDomReady`)
  whatever you set only when you opened it, the cutout included: it is kept
  in view pixels, so re-send it at the new scale. Bounds, visibility, UI
  mode, listeners, cursor, sounds and VR placement stay. A hidden view
  reloads at once unless it hibernates or loads on show (then when shown);
  the scale the View already has is a no-op. Gate on
  `hostVersionNumber >= 3107` (the capability `rebuildscale` is 1 on every
  such host), e.g.
  `if (v4()->hostVersionNumber >= 3107) v4()->RebuildViewAtScale(view, 1.5f);`
  reloads the page at 150 %. It still reloads on 1.5.0, `ViewReloaded`
  included; `SetViewScale` is the call that keeps the page.
- **Pause retarget (0.26.11).** Re-requesting UI mode on the view that
  already holds it re-targets `kUIModeFlagPause` in place: the live focus
  menu's pause flag and the engine's pause counter move on the game thread,
  nothing is hidden or re-shown, so your close detection never fires. Gate
  on `hostVersionNumber >= 2611`.

## Freezing the world behind a fullscreen page (0.31.0)

`SetViewFreezeWorld(view, true)` asks the game to skip its 3D world render
while `view` holds UI mode with `kUIModeFlagPause`: the engine shows a frozen
frame instead (expected from the Journal's freeze flag; the flag alone is
untested in game as of 0.31.0, and the saving is still to be measured).
It is a per-view preference, callable from any thread and kept until you
change it or destroy the view; the host applies it on the game thread.

- **Pause is required.** A freeze over a running game hangs it, so the host
  sets the freeze only while its own menu holds the pause, and drops it
  before the pause whenever the view is unpaused in place, another view takes
  UI mode, UI mode closes or a load starts. If another mod lets the game run
  under it, the host drops it within a fraction of a second.
- **Opaque pages only.** The HUD is expected to keep drawing under the page,
  and anything translucent shows the frozen frame, not the live world.
- **Flat only.** Untested on VR, so excluded as a precaution (the frozen frame
  may never be drawn in the headset): `QueryCapability("freezeworld")` answers 0 and the call returns
  `Unsupported`. The player can turn it off for every mod with
  `"freezeWorld": false` in `Magelight.json`; then it answers 0 too.
- **Never set menu flags yourself.** `kFreezeFrameBackground` and
  `kTopmostRenderedMenu` on `MagelightFocus` (the PrismaUI recipe) would not
  outlive a pause retarget safely, and `kTopmostRenderedMenu` stops the UI
  pass that draws your page behind an upscaler or a swapchain wrapper.

```cpp
if (v4()->hostVersionNumber >= 3100 && v4()->QueryCapability("freezeworld") == 1)
    v4()->SetViewFreezeWorld(dashboard, true);   // once; takes effect while it holds UI mode paused
```

## When pages load (0.31.0)

A view's page loads some time after `CreateViewEx`, never inside it; DOM ready
(your `onDomReady`, the `ViewDomReady` event) follows the load. Since 0.31.0
the host spreads first loads over frames instead of starting every registered
view in the frame the world becomes ready (each page's parse and first script
run otherwise land in the same few frames after a save loads):

- A view loads at once when it is visible at creation (`startVisible`) or is
  shown (`ShowView(true)` or UI-mode entry) before its page has loaded, so an
  open never waits behind other views.
- Other pages queue in creation order. During the first second, at most one starts per
  frame. It waits for the previous page to settle and the last Ultralight update to run
  under `loadBudgetMs` (default 8 ms), or until 100 ms have elapsed since the last start.
  From 1.12.2, after one second an eligible frame starts one page, or two if the previous
  page settled and the update was under budget. Immediate starts take priority over the
  queue. From 1.12.3, at most three queued first loads hold slots at a time. A page releases
  its slot at DOM ready, failure, release or destruction. After two seconds it can keep
  loading without holding a slot. Immediate loads bypass this limit. The `staggered load`
  line records peak slot use, frames blocked by the limit and timeouts during the batch.
- Calls made before DOM ready (`RegisterJSListenerEx`, `InteropCall`,
  `InvokeJS`, `EvalJS`) stay queued on the view and are delivered after it, as
  for any view created before the world loaded. A consumer that waits for DOM
  ready before it shows a view (or refuses to show it until then) waits for
  the queue as well. Large batches can take longer than a second. Showing a view skips the queue.
- `QueryCapability("loadstagger")` is 1 while staggering is on; the player
  turns it off with `"loadStagger": false` in `Magelight.json` (every waiting
  view then loads in one frame, as before 0.31.0).

`SetViewLoadOnShow(view, true)` goes further for a panel that is rarely
opened: its page is not loaded at all until the view is first shown. Call it
right after `CreateViewEx`, before the world loads (manifest views take the
`loadOnShow` key); it decides only a load that has not started, and a loaded
page stays loaded. Such a view's DOM ready comes after its first show, so
never wait for it before showing the view.

A view you set to hibernate (`SetViewHibernate`, manifest `hibernateMs`) still
loads with the others, so its first `ViewDomReady` arrives as before. From
1.10.0 its budget also runs while it has never been shown, counted from its
page's DOM ready (again after a `Navigate` or `ReloadView`, and after a
resize or a scale change): past it the View and its texture are released, one such view per
frame, and the first show loads the page again, as any show after
hibernation does. A prepaint view (`SetViewPrepaint`) is the exception: it
keeps its page and its painted texture until it has been shown and hidden, so
its first open is still painted. Before 1.10.0 every view never shown kept its
page and its full-screen texture for the whole session. What you sent the first page is
gone with it: send a hibernating view its state on every `ViewDomReady`, or
when you show it. The player can turn this off for every view with
`"hibernateNeverShown": false` in `Magelight.json`.

`ReloadView` and `Navigate` load the page again: calls made from then on wait
for the new page's DOM ready, and `ViewReloaded` follows it. From 1.5.0 a
`Navigate` to the page's own URL with only its fragment added or changed
(`MyMod/index.html#settings` while `index.html` or `index.html#home` is shown)
keeps the page, as a link to `#settings` would: the page scrolls and gets a
`hashchange`, there is no DOM ready and no `ViewReloaded`, and calls keep
flowing. The page's URL with the fragment it already has, or with none, loads
the page again. On an older host such a `Navigate` leaves every later call to
the view queued, so change the fragment from the page itself there
(`location.hash`).

A `ReloadView` or `Navigate` whose page does not load (its file is missing)
keeps the page shown, as a failed link would: `ViewLoadFailed` reports the
failure, there is no `ViewReloaded`, and from 1.5.0 calls flow to the page
again and a focused text field keeps its VR keyboard and IME (an older host keeps
every later call queued until a load succeeds). A view that wakes from
hibernation or is rebuilt (`RebuildViewAtScale`) loads the URL its last
`Navigate` loaded, query and fragment included, and `GetViewInfo`'s `htmlPath`
names that page's file (no query or fragment, no percent-encoding). On an
older host, a view navigated with a fragment, or to an absolute path with a
space or `#` in it, wakes as the page-missing card.

```cpp
if (v4()->hostVersionNumber >= 3100 && v4()->QueryCapability("loadonshow") == 1)
    v4()->SetViewLoadOnShow(settingsPanel, true);   // right after CreateViewEx
```

## A painted first open (0.31.11)

Magelight draws only visible views, so a hidden page's first show paints the
whole page, decodes its images and may start Ultralight's worker threads, all
in the frame the player opens it. `SetViewPrepaint(view, true)` paints it
while it is still hidden, about 1.5 s after its page reaches DOM ready (again
after a reload or resize), so the first show composites a finished texture.
One view is painted per frame, never on a frame already over the load budget.

```cpp
if (v4()->hostVersionNumber >= 3111 && v4()->QueryCapability("prepaint") == 1)
    v4()->SetViewPrepaint(mainView, true);   // any time; the paint waits for the page
```

- The texture stays allocated while the view lives, unless it hibernates or
  the game runs low on memory (1.8.0). For a 2560x1440 view that is about
  74 MB with MSAA 4x on hosts before 1.5.0 (Ultralight 1.4), and on
  1.5.0 (Ultralight 2.0) about 15 MB for the view's own target plus the tiles
  of the layers the page composites. Opt in for the view the player opens
  often, not every popup.
- It paints what the page shows while hidden. A page that hides its own
  content then (`display: none`, an empty shell until the first open) gets
  nothing from it: keep the page laid out and pause its polling instead.
- The paint is still one long frame. It moves from the open to a moment
  about 1.5 s after the page loads, during play. Never in VR, where that frame
  would be dropped in the headset: there the option is accepted and does
  nothing.
- From 1.5.0 the view is painted once more, at most once per load, when its
  page settles: Ultralight's `OnPageSettled`, once network and layout have
  stayed quiet for a moment
  (about 120-150 ms after the first paint for a page that is already
  complete). Ultralight 2.0 decodes a page's images only once the page is
  painted, so the first paint draws none of them, and without the second one
  their decode and paint landed on the first open (measured offline on
  Magelight's GPU driver: 29 ms for a page with 5 images, 86 ms for one with
  19, against 0.3 ms with it). The second paint is not gated on a change; one
  of a page that did not change costs well under a millisecond. A page that
  keeps changing its layout from a timer, or keeps making requests, never
  settles while hidden and keeps only the first paint (CSS animations and
  `requestAnimationFrame` are paused while it is hidden, so they do not keep
  it from settling). So does a page whose URL's fragment changes after its
  first paint (`location.hash` set from a `visibilitychange` handler, a timer
  or a host call while hidden): it settles again only once it is painted
  again, at its first open. Settling waits for no timer, request or host
  call, so content the page fills in after it is painted at the first open,
  as before. `Magelight.log` notes each settle: `view N page settled`. A settle
  that comes while another thread holds Magelight's view registry (an API
  call at that moment; rare) loses its paint for that load, and the log says
  `a page settled while the view registry was busy` instead.
- A page that fills its content only when it opens (data it asks for on open)
  is painted as that empty shell, so it saves the layout and the worker
  start-up but not the paint of its content.
- A page can opt in itself: `magelight.send('__prepaint', '1')`. A manifest
  view takes `"prepaint": true`.
- From 1.5.0 the page sees each paint: its view is shown for the one frame a
  paint takes, usually twice a load (after DOM ready and when the page
  settles, about 120-150 ms apart), so one round of `requestAnimationFrame`
  callbacks runs in each such frame, and so do the `resize`, `scroll`,
  `matchMedia` and observer callbacks held while it was hidden (what they
  change, and work the page deferred to a `requestAnimationFrame` while
  hidden, is in the texture), and in the frame after each it gets two
  `visibilitychange` events that both read `'hidden'`. Code that treats its
  first such callback as a one-time signal runs twice.
  Inside such a frame's callbacks `document.visibilityState` reads
  `'visible'`: the page is painted as shown. So a `'visible'` read in a
  `requestAnimationFrame`, `resize`, `scroll` or observer callback does not
  mean the player opened the page (do not mark notifications read or send an
  "opened" from there); read the state in a `visibilitychange` handler, or
  outside those callbacks, rather than counting events ("Hidden pages").

## Pages at the main menu (1.7.1)

Asking for UI mode at the main menu opens your page there, on flat with the page thread. The view becomes a main-menu
page for the session and Ultralight starts if it has not. **So guard the ask if your page needs a world:** there is no
player or cell yet, and a mod that sends its key there unguarded opens with nothing behind it.

To go further, make the view a main-menu page ahead of time. Its page then loads at the main menu and a hotkey opens it
there, as long as no other menu is up. A manifest view sets `"mainMenu": true`.

```cpp
if (v4()->hostVersionNumber >= 10701 && v4()->QueryCapability("mainMenu") == 1)
    v4()->SetViewMainMenu(mainView, true);
```

- A request in the first seconds of the main menu, before the game's main thread presents it, is refused with
  `UIModeRefused`. Asking again works.
- On VR and with `"pageThread": false` the capability is 0: a request needs a renderer, as before, and the call does
  nothing. It also turns 0 at render init when the page thread is refused, as on a single-threaded device, or on the
  deferred path (`"pageGpu": "deferred"`, or `forceCpu`) with the engine's device behind a replaced `d3d11.dll` or
  `dxgi.dll`.
- If the page thread cannot start, UI mode ends again (`UIModeExited`) and pages start with the game.
- UI mode closes when a load starts. A page shown without UI mode is yours to hide when the main menu closes.
- A world freeze is ignored at the main menu.
- With the page thread, any view that is not a main-menu page waits for the first in-game frame and is not drawn over
  the main menu, a return to it included.

## Pages on loading screens (1.10.0)

Loading screens show no page unless a view asks: make it a loading-screen page and, while it is shown, it draws over
the loading screen the game draws (its art and 3D model stay). Flat with the page thread (the default) only.

```cpp
if (v4()->hostVersionNumber >= 11000 && v4()->QueryCapability("loadingScreen") == 1)
    v4()->SetViewLoadingScreen(loadingView, true);   // a click-through view; manifest: "loadingScreen": true
```

- **Push the data before the load.** While the loading screen is up the game's main thread is loading: game tasks
  (`PostGameTask`, SKSE tasks) and Papyrus wait until the load ends, so nothing there can read the player, the date or
  a quest for you. Keep the page's data current as it changes, or read it when the Loading Menu opens (a
  `MenuOpenCloseEvent` sink) and send it then with `InvokeJS`, `InteropCall` or `EvalJS`. The page thread delivers
  those calls and keeps the page painting through the load: scripts, `requestAnimationFrame` and CSS animations run.
- **Show it and hide it yourself.** A shown loading-screen view draws whenever the Loading Menu is open, and in the
  game as any other view does. Show it when the Loading Menu opens (or before you start a load) and hide it when that
  menu closes. It is not drawn over the main menu.
- **No input.** The page gets no UI mode, cursor, keys or gamepad on a loading screen. Make the view click-through.
- **Its page loads ahead of the world**, as a main-menu page's does, and Ultralight starts at the main menu for it,
  so the first load from the main menu shows it too (unless the player starts that load in the first seconds of the
  main menu, before the game's main thread presents it: Ultralight has not started yet then).
- **A slow page shows its last finished frame**; the loading screen never waits for a page, and a frame or two at the
  start and end of a load may show the game's loading screen without the page.
- While your view is shown during a load the page thread runs every page, other mods' included.
- **Where it does nothing:** on VR, with `Magelight.json` `"pageThread": false` or `"loadingScreenPages": false`, once
  the page thread is refused at render init (the capability is 0 in all of these, and the call still succeeds), in
  engine mode (`"composite": "engine"`) and behind a swapchain that refused its device. Loading screens there show no
  page, as before 1.10.0.

## Hidden pages (1.5.0)

From 1.5.0 (Ultralight 2.0) a hidden view's page is paused the way a browser
pauses a background tab:

- `document.visibilityState` is `'hidden'` and `document.hidden` is true while
  the view is hidden, from the page's first script when it loads hidden.
  `visibilitychange` fires on each hide and show, within a frame of the call;
  a page that loads hidden gets none until its first show.
- `requestAnimationFrame` callbacks, CSS animations and transitions stop.
  `animationend` and `transitionend` wait for the next show, and a CSS
  animation's time jumps to the wall clock then. A page that finishes its close
  (unmounting, resetting) on one of those events now does that at its next
  open.
- The rest of what a browser runs when it paints waits too: the window's
  `resize` and `scroll` events, `matchMedia` `change` events, and
  `ResizeObserver` and `IntersectionObserver` callbacks. A hidden view that
  the host resizes (a new resolution, a VR panel size) or whose page scrolls or
  changes size gets them in the frame it is next shown or prepainted, before
  that frame is painted, coalesced: one `resize` and one `scroll` however many
  changes there were (the positions between are lost), and an observer
  callback only for a target whose state differs from the last one reported.
  What a script reads itself (`innerWidth`, a new `matchMedia(q)`'s `matches`,
  `getBoundingClientRect()`, `scrollY`) is current while hidden, but a
  `MediaQueryList` the page keeps (a `useMediaQuery` hook's) keeps its last
  reported `matches` until its `change` event, in the render of that first
  frame, so a page that re-renders while hidden from a kept list renders the
  old branch. A handler that changes the page at once is in that first frame;
  one that defers its work (a debounce timer) lands that much later, so a page
  that fits its layout to the window shows its old layout for that long after
  it opens.
- Messages and calls run at full rate: `setTimeout`, `MessageChannel` (React's
  scheduler), promises, `fetch`, `InteropCall`, `InvokeJS`, `EvalJS` and
  `magelight.send`. Repeating timers (`setInterval`) are throttled to about
  once a second while hidden (1.9.3; manifest `"hiddenTimers": "full"` keeps
  their rate, and the player's `throttleHiddenTimers: false` keeps every
  page's). What a page changes while hidden,
  directly or in a `requestAnimationFrame` callback it asked for while hidden,
  is on screen in the first frame it is shown. A callback that asks for
  another, or hands its update to a scheduler (React state set outside an
  event), lands a frame or two later, as in a browser.
- A hidden page is never painted, so it costs no render time; its timers still
  cost some script time, so pause polling on `visibilitychange`. A hidden view keeps
  its texture: hibernation (`SetViewHibernate`) is still what frees it, its
  video memory within about 20 s, whether or not another view is shown (and,
  from 1.8.0, the low-memory guard: "When the game runs low on memory").
- `ShowView` changes `IsViewVisible` at once; the View follows on the render
  thread at two points in each frame, before the input and again between
  `Renderer::Update` and the paint. A show from the game thread (a game task,
  an event or an `EvalJS` callback a `GameThread` mod receives, which is the
  default) runs between frames and is painted in the next one; a show from
  another thread, in the first frame whose second point comes after it. A show
  made on the render thread during a frame is painted in that frame when it
  comes before the paint:
  - the input: a page's click, key or focus handler, and the VR keyboard a
    click or key focuses;
  - a call the host delivers before `Update`: an `InteropCall` or `InvokeJS`
    handler, and for a `RenderThread` mod its `EvalJS` callback and the event
    it gets from them;
  - `Update`: the view's `onDomReady` callback (and its `ViewDomReady` event
    for a `RenderThread` mod), timers, `MessageChannel` messages, promise
    callbacks;
  - a JS listener the page calls from any of these.

  It is painted a frame later when it comes from page code that runs inside
  the paint: a `requestAnimationFrame` callback, the window's `resize` and
  `scroll` events, `matchMedia` `change` events, `ResizeObserver` and
  `IntersectionObserver` callbacks, `transitionend` and `animationend` (and a
  JS listener they call, or the VR keyboard a focus made there raises). A hide
  made during a frame takes effect in it, so two views handed over (hide one,
  show the other) from one of these paint callbacks, a `transitionend` at the
  end of a close animation included, leave a frame with neither drawn: hand
  over from one of the calls in the list above (an input event such as a
  click or a key, a timer, a message, an `InteropCall`) instead.

```cpp
if (v4()->QueryCapability("pagevisibility") == 1) {
    // hidden pages pause: the page can stop its own work on visibilitychange
}
```

A shown page animates and repaints at most 60 times a second (the cap of
Ultralight 2.0's Free edition), whatever the game's frame rate:
`requestAnimationFrame` callbacks, CSS animations and transitions, smooth
scrolling and the changes its script makes wait for the next such frame, while
input, a resize and a show paint at once. Before 1.5.0 they followed the frame
rate. `Magelight.json` `animationTimerDelay` is ignored.

## Keys and the mouse (1.5.0)

From 1.5.0 (Ultralight 2.0) a page's input matches a browser's more closely
([SDK.md](SDK.md) lists what a page sees):

- Key events are built from the key's Windows message, so `KeyboardEvent.code`,
  `location` and a `key` that follows the player's keyboard layout are filled
  on flat and in VR (VR builds the message from the engine keyboard's
  scancode). `keyCode` is as before. `Magelight_DeliverVKey` keys get the
  scancode the key has on the player's layout. `metaKey` is always false.
  As in a browser, `code` names the key's place on a US keyboard (the key
  labelled A on a French AZERTY keyboard reads `KeyQ`): a page that hands
  your plugin a key to poll with `GetAsyncKeyState` must send its `keyCode`,
  which follows the layout, not a code derived from `code` or `key`.
- Alt, F10 and Alt+key reach the UI-mode page as system keys; the game still
  gets them too (Alt+F4 still closes it).
- Mouse buttons 4 and 5 reach the page as back and forward, with `auxclick`
  and never `click` or `dblclick`. A middle click no longer starts autoscroll
  (and two give no `dblclick`).
- Moves and releases follow the press: while a button is held they go to the
  view it was pressed on, wherever the pointer is, so a drag released over
  another view or the game ends there. In VR each hand is its own pointer, with
  its own press and hover. When the pointer moves to another view
  with no button held, the view it left gets a move outside itself
  (`mouseout`, `mouseleave`, `:hover` cleared). The wheel always goes to the
  view under the pointer and scrolls the element there. The view under the
  pointer is the topmost one whose rectangle holds it, or, for a view in
  content mode (1.9.2, below), the topmost one whose page has an element
  there. Leaving UI mode, or
  the game losing focus, releases what the page saw go down: each held mouse
  button and each held modifier key.

```cpp
if (v4()->QueryCapability("keyboardcode") == 1) {
    // KeyboardEvent.code / key / location are the platform's
}
if (v4()->QueryCapability("auxbuttons") == 1) {
    // mouse 4/5 arrive as back/forward + auxclick; middle clicks never autoscroll
}
```

## Letting other plugins read keys (1.8.0)

While a page holds UI mode, another SKSE plugin that reads keys itself with `GetAsyncKeyState` or `GetKeyState`
gets every keyboard key as up, so letters typed into the page cannot fire its hotkeys (the plugin whose page it is,
Magelight and the mouse buttons are never hidden). A page that works together with another mod can let reads
through. A barter page the player haggles on by voice is the case it was made for: the voice mod reads its
push-to-talk key that way.

- `kUIModeFlagPassPolledKeys` on `RequestUIMode` lets every read through for that UI mode. A re-request (the same view, a
  switch to another of your views, a reclaim) takes the new request's flag.
- `SetViewPolledKeys(view, &config)` names what gets through while that view holds UI mode: the plugins in
  `modules` (DLL file names, no path, case-insensitive), the keys in `keys` (Windows virtual-key codes, not
  DirectInput scancodes), or both, in which case a read passes only when its plugin and its key are both listed.
  An empty list matches all, so both empty is the same as the flag. `VK_SHIFT`, `VK_CONTROL` and `VK_MENU` also
  cover their left and right keys; a listed side covers itself only. At most 32 modules and 64 keys. It is kept
  across reloads and hibernation, `nullptr` puts back the default, and a change to the view holding UI mode
  applies at once.
- The manifest's `"polledKeys"` does the same for a manifest view (see [MANIFEST.md](MANIFEST.md)).

Name only what the page needs. Every read you let through is a key typed into your page that the other mod also
acts on: with a voice mod's push-to-talk bound to a letter, typing that letter in your text field talks. When you
do not know which key the player bound, name the plugin and leave `keys` empty. Gate on `hostVersionNumber >= 10800`
and `QueryCapability("polledKeys") == 1`; an older host ignores the flag and has no `SetViewPolledKeys`, so the
reads stay hidden there. With `Magelight.json` `"blockPolledKeys": false` nothing is hidden in the first place.

```cpp
if (api->hostVersionNumber >= 10800 && api->QueryCapability("polledKeys") == 1) {
    const char* modules[] = { "VoiceChat.dll" };
    MAGELIGHT_API::PolledKeysConfig pk{};
    pk.size = sizeof(pk);
    pk.moduleCount = 1;
    pk.modules = modules;                              // every key VoiceChat.dll reads; add keys to narrow it
    api->SetViewPolledKeys(barterView, &pk);           // kept across reloads; nullptr hides every key again
}
api->RequestUIMode(barterView, MAGELIGHT_API::kUIModeFlagPause);
```

## Sharing the keyboard with another mod's view (1.9.0)

Only one view holds UI mode, and the keyboard goes to it. A page another mod shows beside yours (a chat box over
your dashboard, a scene menu beside your panel) gets the mouse while yours holds UI mode, but no keys. When both
mods opt in, each on its own view, a click moves the keyboard instead:

- `SetViewFocusSharing(view, kFocusShareGive)` on the view that will hold UI mode: while it holds it, a left click
  (or the VR trigger) on a view that takes moves the keyboard there.
- `SetViewFocusSharing(view, kFocusShareTake)` on a view that should take it (any mod's, yours included). A view may
  do both. The setting is kept across reloads, hibernation and rebuilds, until the view is destroyed.
- The manifest's `"shareFocus": true` and `"acceptFocus": true` do the same for a manifest view
  (see [MANIFEST.md](MANIFEST.md)).

What moves to the clicked view:
- keys and typed text, the VR keyboard included;
- the IME;
- the keyboard's Escape: if that page captured it (`SetEscapeCapture`), it gets the key, otherwise Escape closes UI
  mode as before;
- the page's focus: `window` gets `focus`, `document.hasFocus()` turns true, and the view the keyboard left gets
  `blur`.

What stays with the holder, who still owns the UI mode:
- the cursor and the pause;
- the gamepad, its keys (A, B, the d-pad) and B's Escape capture;
- which plugins may read keys (`SetViewPolledKeys`);
- `ReleaseUIMode` and the close.

Moving it again, and back:
- a click on the holder's view, or on another view that takes, moves the keyboard there;
- it goes back to the holder's view when the holder stops giving, or the view that has it stops taking, is hidden,
  is destroyed or is rebuilt (`RebuildViewAtScale`);
- the share ends whenever UI mode starts, moves to another view or ends.

While the keyboard is shared, no UI-mode hotkey fires, the holder's own close key included, since the key may be
going into the other mod's text field (a VR controller binding still closes). A show/hide binding
(`kHotkeyActionToggleVisible`, a manifest hud view's key) fires either way, as it does while a page has the keyboard.

Each move sends `KeyFocusGained` to the mod of the view that has the keyboard now and `KeyFocusLost` to the mod of
the view that had it. `x` is the view on the other side and `detail` its modId (empty for a view no mod owns, and
`x` is 0 in a `KeyFocusLost` when UI mode ended). When UI mode moves while the keyboard is shared, the view it moved
to gets a `KeyFocusGained` as well as its `UIModeEntered`. Gate on `hostVersionNumber >= 10900` and
`QueryCapability("focusShare") == 1`; an older host has no `SetViewFocusSharing` and keeps the keyboard on the
holder.

```cpp
// The dashboard's mod, on its own view:
if (api->hostVersionNumber >= 10900 && api->QueryCapability("focusShare") == 1)
    api->SetViewFocusSharing(dashboard, MAGELIGHT_API::kFocusShareGive);

// The chat box's mod, on its own view:
if (api->hostVersionNumber >= 10900 && api->QueryCapability("focusShare") == 1)
    api->SetViewFocusSharing(chatBox, MAGELIGHT_API::kFocusShareTake);
```

## Letting the pointer through a view's empty parts (1.9.2)

A view takes the pointer anywhere in its rectangle, so a fullscreen view covers every view below it, however much
of it is transparent. A page that fills the screen only to place a drawer at one edge, or panels the player can
move anywhere, can ask for content hit testing instead: the pointer then takes the view only where its page has an
element, and everywhere else goes to the next view down, yours or another mod's.

- `SetViewHitTest(view, MAGELIGHT_API::kHitTestContent)` turns it on, `kHitTestRect` (the default) off.
- The manifest's `"hitTest": "content"` does the same for a manifest view, and a page can ask for itself:
  `magelight.send('__hittest', 'content')` (or `'rect'`).

**What counts as an element.** The host asks the page `document.elementFromPoint` at the pointer. `<html>` and
`<body>` never count, and an element with CSS `pointer-events: none` is not found. So a wrapper that covers the
screen has to opt out, and what the player can click opts back in:

```css
.screen { position: fixed; inset: 0; pointer-events: none; }   /* covers everything, takes nothing */
.drawer { pointer-events: auto; }                               /* takes the pointer */
```

A framework's root element (`#root`, `#app`) that fills the window is such a wrapper. A dim backdrop that should
block the views below simply keeps `pointer-events: auto`; a transparent drag handle takes the pointer although
nothing is drawn there. What the page draws does not matter, only what its elements are. An `<iframe>` is an
element whatever its document shows.

**What follows the pointer.** Moves, presses, the wheel, hover (`:hover`, `mouseleave`), tooltips, the cursor image
and a click's keyboard move (`SetViewFocusSharing`) all go to the view that takes the pointer. A press begun on
your view still keeps its moves and its release while the button is held, so a drag across your page's empty part
does not end there. The cursor image follows the page's answer to the last mouse message, so a page that changes
under a still pointer keeps the old cursor until the pointer moves. Where no view takes the pointer it goes to the
view that holds UI mode, as it does outside every view: over its own empty part that page sees a move or a click
on its `<body>`.

**A page that cannot answer** (still loading) takes the pointer as a rectangle, so a view
never lets clicks through before it has drawn anything.

**VR.** Each view is its own panel. The laser asks the page of the panel it hits and, where that page has no
element, goes on to the panel behind it; the beam, the pointer mark and a grip's grab follow the panel that takes
it, and over an empty part with no panel behind there is no beam.

**UI mode is separate.** Content mode decides where the pointer goes, not who has the keyboard. Two fullscreen
views that should both be typed into also need `SetViewFocusSharing` (above): the one that holds UI mode gives, the
other takes, and a click on it then moves the keyboard as well.

The question is asked once per pointer message while the pointer is inside the view's rectangle (moves are merged,
so about once a frame), and in VR when the laser moves or five times a second. Gate on
`hostVersionNumber >= 10902` and `QueryCapability("hitTest") == 1`; on an older host the view stays a rectangle.

```cpp
if (api->hostVersionNumber >= 10902 && api->QueryCapability("hitTest") == 1)
    api->SetViewHitTest(overlay, MAGELIGHT_API::kHitTestContent);
```

## Pages that share files above their own folder (1.9.2)

Pages under `Data\Magelight\<modId>\` read anything in that folder. A page anywhere else (an absolute
`htmlPath`, such as a page set laid out for another UI host under `Data\<OtherUI>\views\MyMod\`) reads only its
own folder and what lies under it, so this layout loses its shared files:

```
Data\<OtherUI>\views\MyMod\Hud\Hud.html              <script src="../Scripts/Global.js">
Data\<OtherUI>\views\MyMod\Minigames\Lock\index.html  <script src="../../Scripts/Global.js">
Data\<OtherUI>\views\MyMod\Scripts\Global.js
```

The page loads, but each `..` load is refused (`Magelight.log`: `file read outside Data\Magelight or any page
root refused`). Name the shared folder once, before you create the views:

```cpp
const auto views = GameDir() / L"Data" / L"OtherUI" / L"views" / L"MyMod";   // GameDir: from GetModuleFileNameW
if (api->hostVersionNumber >= 10902 && api->QueryCapability("pageRoot") == 1)
    api->AddPageRoot(mod, ToUtf8(views).c_str());
// then CreateViewEx with absolute paths under `views`
```

`MagelightMod::addPageRoot(folder)` does the same and returns false on an older host. What it does:

- Every page reads every file under the folder, as every page reads every registered folder (the file system
  cannot tell which page asks; see the Trust model). Your pages keep your mod's `SetNetworkPolicy`, as any page
  does, whoever else adds the same folder.
- A view created afterwards whose page lies under the folder takes it as its own: a relative `SetViewCursor` image
  resolves against it, and devMode watches the whole folder. A view created before still reads the folder.
- The folder must exist and lie inside the game's `Data` folder, below it, outside `Data\Magelight` (served
  already) and outside Magelight's own folder and the folders that hold it (`Data\SKSE`, `Data\SKSE\Plugins`).
  Anything else is `InvalidArgument`, with the reason in `GetLastErrorMessage`. UTF-8, absolute.
- Adding a folder twice does nothing; you may add several. A folder stays readable for the session, after
  `UnregisterMod` too.
- A URL that starts with `/` (`/MyMod/Scripts/Global.js`) does not resolve against the folder. Keep shared files on
  relative paths.

## The mod list (1.11.0)

The host has one page that lists the pages mods put in it. The player opens it with the host's toggle key (PageUp
unless `Magelight.json` sets `toggleKey`) while no page holds UI mode, chooses a card and the page opens. A page
listed there needs no key of its own. A manifest view joins with its `"launcher"` key (`MANIFEST.md`, "The mod
list"); a view your plugin created joins with `SetViewLauncherEntry` (gate `hostVersionNumber >= 11100`):

```cpp
void OnPicked(MAGELIGHT_API::ViewId, void*) { MyMenu::Open(); }   // game thread

if (api->hostVersionNumber >= 11100) {
    MAGELIGHT_API::LauncherEntryDesc d{};
    d.size = sizeof(d);
    d.title = "Compass Plus";                 // nullptr or "" = your ModDesc.displayName
    d.iconPath = iconAbsolutePathUtf8;        // a .png or .jpg in your mod's folder; nullptr = a drawn letter
    d.open = &OnPicked;                       // nullptr = the host opens the view itself
    api->SetViewLauncherEntry(view, &d);
}
```

- **Who opens the view.** With `open` null the host does what a `BindHotkey` toggle does: `RequestUIMode`, paused
  when `flags` has `kLauncherFlagPause`, and you get the usual `UIModeEntered`. With `open` set the host only closes
  its list and calls you on the game thread once UI mode is free; open your page your own way there. Use the
  callback when opening does more than show a view (you gather data first, pass your own UI-mode flags, or show
  the view yourself). If another page took UI mode in between, your `RequestUIMode` answers `Busy` as always.
- **The icon** is read by the host's page, so it must lie where pages may read: your mod's folder under
  `Data\Magelight`, or a folder you gave `AddPageRoot`. PNG or JPEG, at most 256 KB; 256 x 256 is plenty, and
  the card rounds its corners. An icon that is missing or too large is not an error: the card shows the title's
  first letter.
- **The title** is shown as one or two lines, at most 48 characters, with control characters removed.
- **Keep your own way in.** `QueryCapability("launcher")` is 0 when the player turned the list off, or turned the
  toggle key off and set no chord for the list (`Magelight.json`), and the player can hide single rows. On VR and
  on a gamepad the list opens only with a chord the player set there (`launcher.vrChord`, `launcher.padChord`);
  none is set by default. So a page the list is the only way to reach cannot be opened on those installs.
- **At the main menu** the list shows only views that are main-menu pages (`SetViewMainMenu`, or a manifest's
  `mainMenu`), since no other page opens there. Your `open` callback runs there too, for such a view.
- The entry is kept across reloads, hibernation and `RebuildViewAtScale`. Calling again replaces it, `nullptr`
  removes it, `DestroyView` ends it. A Hud or click-through view cannot be listed.

## Screen readers (1.10.0)

Magelight pages are drawn into the game's frame, so a screen reader sees nothing of them. An assistive plugin (a
bridge to NVDA or another screen reader) can hear what a screen reader would say instead, for every mod's pages
at once, with nothing for the page's own mod to do:

```cpp
// RenderThread: the messages arrive as the page changes; queue them for your speech thread, never block here.
g_mod.acquire("MyReader", "My screen reader bridge", 1, 10, 0, CallbackThread::RenderThread);
g_mod.setAccessibilityListener([](ViewId view, const char* json, void*) { SpeechQueue::Push(view, json); }, nullptr);
```

While any mod has a listener, the page core in every page reads its own page and sends one message per change.
Each is a JSON object `{"v":1,"type":...}`:

| `type` | When | Fields |
|---|---|---|
| `focus` | an element takes focus (in the page or a same-origin iframe) | `name`, `role`, `states`, `value`, `description`, `level`, `position`, `setSize`, `shortcut`; `active` for its `aria-activedescendant` |
| `active` | a composite's active item changes: `aria-activedescendant` on the focused element, or an item that becomes `aria-selected` or `aria-current` in the focused composite (or, with nothing focused, anywhere: pages that move a highlight without focus) | as `focus` |
| `state` | a state or value of the focused element (or its active item) changes; a checkbox, select or range changes | as `focus` |
| `edit` | a text field's value changes | `name`, `role`, `value` |
| `announce` | text added to a live region, once the region has been quiet for 250 ms (1.5 s at most, so streamed text reads in phrases); the page's own `magelight.a11y.announce` | `text`, `politeness` (`polite` or `assertive`), `role`, `name`; `source: "page"` for the page's own |
| `dialog` | a dialog opens (`role="dialog"` or `"alertdialog"`, `<dialog open>`, `aria-modal="true"`) | `name`, `role`, `description` |
| `page` | UI mode enters the view, or you register while a view holds it | `title`, `focus`, `dialog` |

- `states` is a list of the words a screen reader says (`checked`, `not checked`, `mixed`, `selected`, `expanded`,
  `collapsed`, `pressed`, `not pressed`, `disabled`, `required`, `read only`, `invalid`, `current`, `has popup`).
  Any field may be absent; ignore keys you do not know, as later hosts may add some. `v` changes only if a field
  changes meaning.
- A password field's value never leaves the page: its messages carry `secret: true` and `length` instead.
- The text is the page's own: parse it as untrusted input. The host checks only that it is a reader message (the
  prefix, at most 8 KB, valid JSON).
- Only a shown view's messages are delivered, at most 20 a second per view after a burst of 40; past that they are
  dropped, never queued (`Magelight.log` counts them).
- A page keeps an element and what it holds out with `data-ml-a11y="off"` (`<html>` for the whole page), for a page
  that speaks through a route of its own.
- `fn` runs on the mod's `callbackThread`. On `RenderThread` it runs inline, inside the page's script, on
  Magelight's render thread (the page thread with `pageThread`): no game state, and never block, since every page
  waits for it. `GameThread` gets each message as an SKSE task. A listener that faults is removed.
- One listener per mod; `nullptr` removes it, as `UnregisterMod` does. The pages stop reading once the last
  listener goes, so a game with no assistive plugin pays nothing.
- `GetUIModeView()` (`MagelightMod::uiModeView()`) names the view that holds UI mode, any mod's, so the plugin can
  say which page has the keyboard; `GetViewInfo` gives a view's name.

How well a page reads is the page's own doing: real buttons and fields, labels on icon-only controls, live regions
for chat and notifications. [SDK.md](SDK.md#screen-readers-1100) has the page author's side.

## When the game runs low on memory (1.8.0)

Free commit is the room left under Windows' commit limit, which the game shares with every other program, plus (from
1.8.1) what the page files can still grow by, up to their maximum and their disk's free space less 1 GB. An
allocation that fails inside Ultralight throws through code Magelight cannot see, and the overlay then turns itself
off for the session (`RenderDead`). The host keeps that throw from happening, in two ways (1.8.1; in 1.8.0 one floor
did both, and nothing opened while the guard was up).

**A page that is asked for opens when its own need fits.** The player's `lowMemoryFloorMB` (320 MB unless they
changed it) is what a page on a 1920x1080 view needs before it loads. Showing a page that is already built needs two
fifths of that (128 MB). The showing part grows with the view's pixel count above 1920x1080 (a smaller view counts
as 1920x1080). One reading is taken when the page is asked for:

- A UI-mode entry whose view is not already on screen (loaded and shown, as after `ReleaseUIMode` without a hide) is
  refused when free commit is under that need: `RequestUIMode` returns `Ok` as before, then `UIModeRefused` arrives
  with the detail `low memory` (Papyrus: `Magelight_UIModeRefused` with `modId|low memory`), and the player gets a
  HUD line, at most one every 30 s. Handle it as any refusal; asking again works the moment the memory is there. A
  `kUIModeFlagQueue` request whose turn comes then is refused the same way, and the next one in the queue gets its
  turn. A switch to another of your views (a reclaim included) is refused with `switch: low memory` unless that view
  is on screen. UI mode then stays where it was, unless the view holding it is hidden (a reclaim whose release hid
  it): then it ends, with `UIModeExited`.
- A view you show without UI mode loads when its load fits the guard's last reading (at most a second old), whether
  or not the guard is up. Views that load together are counted together: for two seconds after a load starts its
  need still counts as taken (a UI-mode entry leaves it out too), so the second of two views shown at once can wait
  that long.

**The guard gives memory back.** It comes up when free commit falls below what the largest view needs to load, and
while it is up:

- The first load of a hidden view and everything else in the background waits. It goes on once the guard is down
  and the load would still leave the guard's floor free. Your calls to the view stay queued, as during any load; no
  event says it waits, and `ViewDomReady` arrives when it lands. A shown view whose load does not fit draws nothing
  until then. The view holding UI mode and the VR keyboard load as usual, and so does the new View of a shown view
  you rebuild (`RebuildViewAtScale`). `Navigate` and `ReloadView` on a loaded page run as usual: they replace the
  page in its own View.
- Hidden views are released as hibernation releases them, whether or not you called `SetViewHibernate`, once their
  page has reached DOM ready and they have been hidden 2 s (a view never shown since it loaded, at once). The view
  that last held UI mode is kept: it is the page most likely to be opened again. A
  released view whose page you set to hibernate comes back when shown, as after hibernation. One you never set to
  hibernate (or load on show) loads again, hidden, about a minute after memory recovers (longer each time that
  reload brought the guard straight back), or when shown if that comes first; its `ViewDomReady` then comes with a
  `ViewReloaded`: send its state again. Until then a page you run hidden
  (timers, a socket) is stopped, calls to it wait (past 256, the newest are dropped), and what it kept only in its
  own script is gone; keep what must survive in your plugin or in the page's `localStorage`.
- No page is prepainted.
- Views already shown stay up and keep painting.

The guard lifts once free commit is back at twice its floor (at least 256 MB above it) and it has been up 10 s. The
log has a line each way. `lowMemoryFloorMB` `0` turns both off.

**Video memory (1.9.3).** A second guard reads the video memory Windows gives the game (its DXGI budget). While the
game uses all of it, hidden views are released and background loads and prepaints wait exactly as above, for the same
views; it never refuses a page that is asked for. It lifts once the game is back under 85% of the budget and it has
been up 10 s, and released views load again only once neither guard holds them. So a view you keep hidden can come
back with `ViewReloaded` on a PC that has plenty of RAM: send its state again. The player's `videoMemoryGuard: false`
turns it off. When either guard comes up, Ultralight is also asked to free its caches (`PurgeMemory`, at most every 5
minutes), which on the Free edition drops every page's compiled script: pages keep working and recompile as they run.

## A gamepad (1.6.0)

`SetViewGamepad` opts a view in to the gamepad layer: while the view holds UI mode on flat, the pad is its page's.
Magelight takes its events ahead of the game's own input handling, so the game and the input sinks registered
before or after Magelight's never see a button the page owns (a sink another plugin prepends later, or a hook on the
input dispatcher, still runs first). Gate on `hostVersionNumber >= 10600`
and `QueryCapability("gamepad") == 1` (0 on VR, where the laser is, and when the player switched the layer off).

```cpp
if (api->hostVersionNumber >= 10600 && api->QueryCapability("gamepad") == 1) {
    MAGELIGHT_API::GamepadConfig pad{};
    pad.size = sizeof(pad);
    pad.enabled = true;
    pad.style = MAGELIGHT_API::kGamepadStyleNavigation;   // or kGamepadStyleKeys
    pad.allowCursor = true;                               // right-stick click: a cursor the left stick moves
    api->SetViewGamepad(view, &pad);                      // kept across reloads; nullptr opts out
}
```

- **Styles.** `kGamepadStyleKeys` types the pad as keys (A Enter, B Escape, the d-pad and left stick the arrows,
  with repeat), and the right stick scrolls what is under the pointer as a mouse wheel would: a page that works
  with a keyboard and mouse works with a pad and needs no script. `kGamepadStyleNavigation`
  hands the page actions and the focus navigation of `window.magelight.gamepad` ([SDK.md](SDK.md), "Gamepad").
- **B** (the control bound to cancel) follows Escape's rule: the host closes the view unless the page holds Escape
  (`SetEscapeCapture`, or the page's `__escapecapture`), and then the page gets Escape (keys) or `cancel`
  (navigation).
- **When the view holds the pad**: while it holds UI mode, its page's helper has started (each document's load),
  the game window has focus, the game has the pad connected and enabled, and no engine menu that takes menu input is
  open over the page. `GetViewGamepadState` reports it (`capturing`), with the glyph family the player chose.
- **Held buttons.** A button down when the view takes the pad does nothing in the page until it is released and
  pressed again (the shoulder that cast a power from the favorites, say); its release goes to the game if the game
  saw the press. A UI-mode exit with a pad button down that was pressed while the page held the pad keeps the game's
  controls suspended until that button is up, as on VR, so the B that closed the page does not reach the game.
- **No opener.** The layer adds no gamepad hotkey: open the view the way your mod already does (a power or spell
  in the favorites, a dialogue option, a keyboard hotkey).
- **Your own bridge.** A mod that reads the pad for its pages itself steps aside per view: where
  `QueryCapability("gamepad")` is 1, opt the view in with `kGamepadStyleKeys` (the semantics of a bridge that sends
  Enter, Escape and the arrows) and stop the bridge for that view; where it is 0 (VR, an older host, the player
  turned it off), keep the bridge. While the view holds the pad a bridge's own input sink gets none of it, but its
  other work (suppressing controls, closing the view) would still run: stop it for that view.
- **Threads.** Any thread; the gamepad sink applies the change at its next input batch.

## Your own cursor (0.31.0)

The flat cursor is the host's by default: a drawn arrow that glows over a
clickable element and turns into an I-beam over text. `SetViewCursor` gives a
view its own images, one per page state, chosen from the page's CSS cursor:

| State | Shown over | Without an image |
|---|---|---|
| `kCursorArrow` | everything not below, `cursor: url(...)` included | the host arrow |
| `kCursorPointer` | `cursor: pointer`, `grab`, `grabbing` | the view's arrow image, else the host arrow |
| `kCursorText` | text (`cursor: text`) | the host I-beam (the caret hint matters more than the look) |

```cpp
if (v4()->hostVersionNumber >= 3100 && v4()->QueryCapability("cursor") == 1) {
    MAGELIGHT_API::CursorDesc d{ sizeof(d) };
    d.state = MAGELIGHT_API::kCursorArrow;
    d.imagePath = "views/cursor/arrow.png";   // relative to the mod folder, or absolute
    d.hotspotX = 3; d.hotspotY = 1;           // image pixels, like CSS cursor: url(x) 3 1
    d.height = 28;                            // px at 1080p, scaled with the resolution; 0 = the image's own
    d.pressShrink = true;                     // shrink about the hotspot on a click, like the host arrow
    v4()->SetViewCursor(view, &d);
    d.state = MAGELIGHT_API::kCursorPointer;
    d.imagePath = "views/cursor/hand.png";
    v4()->SetViewCursor(view, &d);
}
// later: v4()->SetViewCursor(view, nullptr) clears every state
```

- One call per state, kept until changed or the view is destroyed; an empty
  `imagePath` clears that state, `nullptr` clears them all. Any thread.
- Images are PNG or DDS (anything Windows' image decoder reads), at most
  256x256. A relative path resolves against the mod folder (`Data/Magelight/
  <Mod>/` for a page there, else the page's own folder) and may not contain
  `..`; a plugin may pass an absolute path. A missing file is
  `InvalidArgument`. The image decodes on a worker thread the first time it is
  drawn, never inside a frame, and is shared by every view that names the
  same file with the same hotspot, height and press; until it is ready, and
  if it fails (one log line), the host cursor shows.
- `imagePath = "none"` (state `kCursorArrow`) says the page draws its own
  pointer: the host draws nothing over the view. A page can say the same with
  CSS `cursor: none`, on any element. Either only takes effect while the
  pointer is inside that view, and every page's cursor is forgotten when UI
  mode closes, so a page cannot leave the player without a pointer.
- A view with no cursor of its own uses its mod's default (the manifest's
  top-level `"cursor"`), then the host cursor (the player's `cursorFile`, else
  the drawn art).
- The player can override all of it: `Magelight.json` `"cursorForce": true`
  shows the host cursor everywhere, even over a page that hides the pointer;
  `"modCursors": false` ignores mod images (a page that hides the pointer
  still hides it). Design for the host cursor too.
- VR keeps its laser dot. With `vr.cursorDot` false the laser end shows the
  view's image for the page state (text falls back to the arrow image; the
  size comes from the panel, `vr.cursorScale`); `"none"` and `cursor: none`
  are ignored there.
- The hover glow belongs to the drawn art and does not carry over: give the
  pointer state its own image if you want hover feedback.

The manifest equivalent is the `cursor` key ([MANIFEST.md](MANIFEST.md)), and
Papyrus has `SetCursor` / `ClearCursor` ([PAPYRUS.md](PAPYRUS.md)).

## Tinting the host cursor (0.31.1)

To match a page's colours without image files, recolour the host's own drawn
cursor over the view. It keeps its shape, hover glow, press-shrink, I-beam and
the player's `cursorHeight`, and stays sharp at every resolution:

```cpp
if (v4()->hostVersionNumber >= 3101 && v4()->QueryCapability("cursortint") == 1) {
    MAGELIGHT_API::CursorTint t{ sizeof(t) };
    t.lit   = 0xFFDCE6F0;   // 0xAARRGGBB; alpha 0 keeps the host's colour, any other is drawn opaque
    t.shade = 0xFF6E8296;
    t.ink   = 0xFF0B1118;
    t.glow  = 0xFF7CB2CE;   // the hover glow over a clickable element
    t.ibeam = 0xFFDCE6F0;   // the I-beam over text
    v4()->SetViewCursorTint(view, &t);
}
// later: v4()->SetViewCursorTint(view, nullptr) gives the host's colours back
```

- Kept until changed or the view is destroyed. Any thread; the cursor is
  rebuilt on the render thread the next time it is drawn over the view. Set it
  when the colours change, not every frame: each new tint builds its textures,
  and the host keeps four.
- The view's own images (`SetViewCursor`, the manifest's `"cursor"`) win over
  the tint. On flat the player's `cursorFile` replaces the drawn cursor, and
  `"cursorForce": true` or `"modCursors": false` drop the tint, as they drop
  images.
- VR: the laser dot takes `lit` for its core and `ink` for its rim, at the
  panel's next redraw (`"cursorForce": true` and `"modCursors": false` drop it
  there too). With `vr.cursorDot` false the laser end shows the view's image,
  the player's `cursorFile` or the baked arrow, none of them tinted.
- No manifest key or Papyrus call. Since 0.31.9 a page can set the same slot
  itself: `magelight.hostTheme({ v: 1, cursor: { lit: '#dce6f0', ... } })`
  ([SDK.md](SDK.md)); whichever of you sets it last wins.

## Theming the VR keyboard (0.31.9)

On VR, a text field that takes focus in the UI-mode view raises Magelight's
own keyboard (`views/keyboard`, `vr.keyboard` in `Magelight.json`), laid out
for the field's `inputmode` and `enterkeyhint` ([SDK.md](SDK.md), "Text
fields"). It is one page shared by every mod, so it shows the theme of the view
that holds UI mode whenever it is raised, and the host's look for a view that
set none:

```cpp
if (v4()->hostVersionNumber >= 3109 && v4()->QueryCapability("keyboardtheme") == 1) {
    MAGELIGHT_API::KeyboardTheme k{ sizeof(k) };
    k.panel       = 0xFF101820;   // 0xAARRGGBB; alpha 0 = not given, any other alpha is drawn opaque
    k.panelBorder = 0xFF3A4E62;
    k.key         = 0xFF1A2633;
    k.keyBorder   = 0xFF2C3D4F;
    k.keyHover    = 0xFF233344;
    k.text        = 0xFFDCE6F0;
    k.muted       = 0xFF7F93A8;
    k.accent      = 0xFF7CB2CE;
    // action, danger, pressed, pressedText, barHover left at 0: the host fills them in
    v4()->SetViewKeyboardTheme(view, &k);
}
// later: v4()->SetViewKeyboardTheme(view, nullptr) gives the host's look back
```

| Token | Where | Required |
|---|---|---|
| `panel`, `panelBorder` | the keyboard's background and border (the border colour also draws the drag grip and a hovered key's or bar button's border) | yes |
| `key`, `keyBorder`, `keyHover` | a key or a bar button, its border, one under the laser | yes |
| `text`, `muted`, `accent` | key labels; the title bar's hints; the title, Shift and Caps, a pressed key's or bar button's border | yes |
| `action` | Bksp, Tab, Enter, Esc and the arrows, and the bar's Undo, Redo, Select all, Cut, Copy and Paste (1.5.0) | no: `accent` if it has 3:1 on `key` and `keyHover`, else `text` |
| `danger` | Close | no: `#c0392b` or `#e74c3c`, whichever reads better on both `key` and `keyHover`, if it has 3:1 on both; else `text` |
| `pressed` | a key or a bar button held down, Shift or Caps on, the bar while dragged | no: `accent` 20% over `key` |
| `pressedText` | the label of any key or bar button held down, and of Shift or Caps while on | no: `text`, or black or white (the one with more contrast) when `text` has under 4.5:1 on `pressed` |
| `barHover` | the title bar under the laser | no: `panel` and `key` half and half |

Contrast is WCAG 2's ratio. Labels are held to 3:1 on both `key` and
`keyHover`, because in VR the laser hovers every key before it presses it:

- **Refused** (`InvalidArgument`, the reason in `GetLastErrorMessage`, nothing
  stored): a required colour with alpha 0, or a `text` with under 3:1 on
  `key`, `keyHover` or `panel`. `size` must be at least the 0.31.9 struct's;
  the host reads only the fields it knows, so a later, longer struct still
  works.
- **Replaced by the fill-in** (the theme is still stored, with a warning in the
  log and through your `onLog`): a given `action` or `danger` with under 3:1
  on `key` or `keyHover`, a given `pressedText` with under 4.5:1 on `pressed`.
- **Kept, with a warning**: an `accent` with under 3:1 on `key`. Shift, Caps
  and the title are drawn in it, so pick one that reads; the `action` fill-in
  stops copying it.
- So the fill-in makes a light theme work as well as a dark one: give the
  eight required colours and every label the host fills in can be read.
- Without a theme, the keyboard is drawn exactly as before 0.31.9, including
  a held special key, which keeps its own colour there.
- Per view: kept until you change it or destroy the view; hibernation and
  `RebuildViewAtScale` keep it. It shows only while your view has the
  keyboard (it holds UI mode, or from 1.9.0 the keyboard was shared with it)
  and the keyboard is up. From 1.5.0 the keyboard goes down when another view
  takes UI mode (including your own other views), and shows that view's theme
  the next time a field there raises it. Any thread.
- The font is the keyboard's own; there is no font token.
- Flat has no on-screen keyboard (the player types on a real one): the theme
  is stored there and never shown, so set it unconditionally.
- A page can set the same slot itself with `magelight.hostTheme({ v: 1,
  keyboard: { ... } })` ([SDK.md](SDK.md)), with the same rules, and the
  cursor tint in the same message. Whichever of you sets it last wins. From
  1.1.0 a part with a bad value is refused alone: the other part of the
  message still applies, and a page that asks gets a reply saying which part
  was refused and why.
- The keyboard page is privileged (its keys go to the view that has the keyboard), so it
  never sees what you or a page passed: the host checks the colours, builds a
  fresh message from the numbers, and the page checks each value again.
- The keyboard page is kept current while it is down, and after a hide it
  stays blank until the message of its next show arrives, so a show never
  paints another view's colours or a theme that has since changed (at worst
  it is blank for one frame).

## When something doesn't work

Every failure is logged to `My Games\Skyrim Special Edition\SKSE\Magelight.log`
(`Skyrim VR` on VR, `Skyrim Special Edition GOG` on GOG) with your mod id and
the view name. `GetLastErrorMessage(mod)` returns the last
per-mod failure string. Page console warnings and errors go to the same log
(every console line with `"consoleLog": "all"` or `"devMode": true` in
`Magelight.json`, 0.31.0); devMode also adds hot reload and an on-page banner
for script errors. See [TROUBLESHOOTING.md](TROUBLESHOOTING.md).
