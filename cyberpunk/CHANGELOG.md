# MagelightCP — changelog

Versions are `MAJOR.MINOR.PATCH`, from `project(... VERSION)` in `CMakeLists.txt`. `window.__MAGELIGHT__.versionNumber`
is `MAJOR*10000 + MINOR*100 + PATCH`.

## 0.1.0 - Unreleased

The first version: Magelight manifest mods on Cyberpunk 2077 2.5 (`../docs/CYBERPUNK.md`).

- Pages drawn over the game in the Present hook, on D3D12, from Ultralight's CPU renderer on a thread of its own.
- Manifest views: `path`, `layer`, `anchor`, `x`/`y`/`w`/`h`, `fullscreen`, `clickThrough`, `startVisible`, `hotkey`.
- The mod list: a view with `"launcher"` in its manifest gets a card on one page of the host's own, opened with
  Page Up (`settings.json` `"launcherKey"` moves the key, `"launcher": false` turns the list off). A pick opens the
  view as its hotkey would. The page and its rules are the Skyrim host's.
- The mod list's settings take `Magelight.json`'s shape too: `"launcher": { "enabled": false }`, and
  `{ "hide": ["ModId/viewName"] }` leaves cards out. A `vrChord` or `padChord` is logged: this host reads no
  controller.
- `Magelight_HasModList()` and `Magelight_OpenModList()` (C++: `MagelightCP_GetApi(3)`): a mod asks whether the list
  exists and opens it from a binding of its own. A page reads `window.__MAGELIGHT__.capabilities.launcher`.
- `"curve": true` draws a view bent like the game's HUD, measured from the game's own HUD layer. A curved view
  that takes the mouse is hit-tested where it is drawn. Off for every view with `{"curve": false}` in the plugin
  folder's `settings.json`, or live with `Magelight_SetCurve` / `MagelightCP_GetApi(2)`'s `SetCurve`.
- UI mode: a panel's hotkey opens and closes it, Escape closes it; the mouse, keys and typed text go to the page and
  the game never sees them; a key or button held before UI mode is released to the game.
- Keys reach the page with their modifiers (Ctrl+A, Shift+arrows), built with `Input::MakeKeyEvent`. A modifier is
  held while either side of it is: one Shift tapped while the other is held still types capitals.
- WebKit's context menu is guarded as in Magelight: a right click on selected text in a field no longer crashes.
- A page's errors are logged, at most 50 a load; its other console lines and its messages' payloads are not.
- UI mode closes at a load or a session end, is refused during a load, and stays closed once drawing has died; a
  page gets the release of what it holds as UI mode closes (a key held through the close stays from the game to its
  release), and nothing stays held when the game loses focus. Alt+F4 still closes the game in UI mode.
- A page gets a leave when the pointer moves to another view; a press holds its view until every button is up.
- A page channel with a control character is refused; the natives are bound even when the pages cannot start.
- Dead keys compose ("´" + "a" = "á"); a request's query string is dropped, as in Magelight.
- A view reloaded while it holds UI mode keeps it; redscript event names use the manifest's `modId` spelling.
- Scripts: redscript natives `Magelight_*`, Codeware events `Magelight/<ModId>/<channel>`, a CET door, and a C++
  export `MagelightCP_GetApi(1)`; messages wait through a game load.
- Ultralight's DLLs ship under Magelight's names, as in the Skyrim build, with the license texts beside them
  (`red4ext/plugins/MagelightCP/license/`: `NOTICES.txt` names each).
- Once drawing is off for the session, the page thread stops; after a stall it does not run its missed ticks back
  to back; a show is never undone by a resize in the same tick.
- The DLL carries a Windows file version, the same three numbers, for other plugins to read off the loaded module.
- `IsReady` / `Magelight_IsReady` mean drawing works: false before the views are made and after the host gave up.
- The page core is Magelight's own, built by the same function as on Skyrim (`src/PageCoreScript.h`); a part this
  host leaves out reaches it by a switch, once the host can drive it.
- Libraries from vcpkg, as the root's: RED4ext.SDK is the overlay port `cyberpunk/ports/red4ext-sdk` (outside the root's `ports/`, so the Skyrim build's library tree is untouched), pinned to game 2.5's types.
