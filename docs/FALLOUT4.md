# Magelight on Fallout 4

The code is `fallout4/`: an F4SE plugin, `Magelight.dll`, for Fallout 4 1.10.163, 1.10.984 and 1.11.x through
CommonLibF4RD. It is the Skyrim host. The same `src/` files are compiled into both plugins, and each game supplies its
side of the game layer.

**Status, 2026-12-08: it builds and stages. It has not been run in a game.** Everything under "Engine points" was read
in CommonLibF4RD's and F4SE's headers, not seen working. The first run's `Magelight.log` settles most of it; "The first
test" says what to look for.

Players need F4SE and CommonLibF4RD's Runtime Database, `Data/F4SE/Plugins/f4rd-runtime.bin`. The plugin needs it while
it loads: CommonLibF4RD's headers resolve a game address (`fWorldGravity`) in every plugin's static initialisers and
check it against the game's executable. Without the file the load ends with a `failed to open ... f4rd-runtime.bin`
message. For the same reason the DLL cannot be loaded outside the game, so `tools/stage-load`, which loads the staged
Skyrim host under Wine, has no Fallout 4 run.

## How the two games share one host

| Part | Where | On Fallout 4 |
|---|---|---|
| The host: views, pages, the page thread, the GPU driver, UI mode, the v4 API, manifests, the mod list | `src/*.cpp`, `gpu/` | The same files, compiled by `fallout4/CMakeLists.txt` |
| What the host asks of a game, in types that name no engine | `src/Game.h` | `fallout4/src/Game.cpp` (Skyrim: `src/skyrim/Game.cpp`, `Controls.cpp`) |
| The engine's own classes the host derives from or hooks: menus, sinks, the keyboard device, the Cursor Menu | `Engine*.inl`, included by `src/Magelight.cpp` | `fallout4/src/Engine*.inl` (Skyrim: `src/skyrim/Engine*.inl`) |
| The engine library | `Engine.h` | `fallout4/src/Engine.h` |
| The plugin entry | `src/main.cpp` | `fallout4/src/Plugin.cpp` |
| The VR presenter | `src/MagelightVR/` | `fallout4/src/NoVR.cpp`, which answers as a flat game |
| The version | the root `CMakeLists.txt` | Read from it: manifests' `minHost` is checked against it |

Each plugin's include path picks its own `Engine.h` and `Engine*.inl`, and it links its own `Game.cpp`, so the shared
files hold no `#ifdef` and no game test. The `.inl` sections are part of the host's translation unit and may use its
statics: they are where the engine's types meet the host's state. Skyrim's were moved out of `src/Magelight.cpp`
verbatim.

## Engine points

| What | How it is reached | Known from |
|---|---|---|
| The swapchain, device and adapter | `BSGraphics::RendererData`: `renderWindow[0].swapChain`, `device`, `adapter` | CommonLibF4RD |
| The frame | The swapchain's `Present`, hooked in its vtable as on Skyrim | The shared host |
| Each frame's input | `PerformInputProcessing`, slot 0 of `PlayerControls`, `MenuControls`, `UI` and `PlayerCamera` (each a `BSInputEventReceiver`; the camera's is its second base and takes the third-person zoom) | CommonLibF4RD |
| Keyboard button ids | Virtual-key codes (`BS_BUTTON_CODE`), turned into the DirectInput codes hotkeys are bound in | CommonLibF4RD |
| Mouse button ids | 0 left, 1 right, 2 middle, 3 and 4 the side buttons; the wheel is 0x800 up and 0x900 down, its value the notch's delta (120, -120), with a value 0 event after each | The log, 1.10.163 (the side buttons: F4SE's `InputMap`) |
| Menu open and close | `UI` as a `BSTEventSource<MenuOpenCloseEvent>` | CommonLibF4RD |
| The pause count | `UI::menuMode`, which F4SE names `numPauseGame` | F4SE's `GameMenus.h` |
| Game tasks, load messages | F4SE's task and messaging interfaces: `kGameLoaded` installs the hooks, `kPostLoadGame` and `kNewGame` mark the world ready | F4SE's `PluginAPI.h` |
| Menu names | `HUDMenu`, `Console`, `CursorMenu` | F4SE, MCM |
| The menu cursor's place | The Windows cursor's place in the client area: `WM_MOUSEMOVE` to the mouse device, a `CursorMoveEvent`, `MenuCursor::cursorPosX` / `cursorPosY`. No setting scales it | The 1.10.163 executable, disassembled |
| The menu cursors in use | `MenuCursor::RegisterCursor` / `UnregisterCursor`, counted in `registeredCursors`; the Cursor Menu registers one while it exists | CommonLibF4RD; the 1.10.163 executable |
| Menu names | `MainMenu`, `LoadingMenu` | **Memory only.** The log names every menu it sees |

## Input

Fallout 4's device manager has no event source to add a sink to, so the four receivers are hooked instead
(`fallout4/src/EngineKeyboard.inl`). An event's `timeCode` is its serial, counted per event, and the receivers are
not always handed the same list, so each event is read for the host once, by whichever receiver is handed it first,
and every receiver's list is handed on without the events the game is not to get:

- **No page open:** a key press is tried as the host's toggle key and as a view's hotkey, and every event goes on to
  the game.
- **A page holds UI mode:** mouse buttons, the wheel and moves go to the page. The game is handed no key, button,
  stick or pointer event, with one exception: the release of a key or button that was down before the page opened.
  A release goes where its press went, so a key pressed into a page and released after it closed never reaches the
  game either.
- **Typing** rides the window's key messages, as on Skyrim. The host already turns them on when a game holds the
  keyboard through raw input, and passes on keys the window never hears (`Input::LostKeys`).
- **Escape** seen in the engine's events closes UI mode too, so a page can always be left.
- **The gamepad layer** (`window.magelight.gamepad`, `docs/SDK.md`) is the shared one: the hooks hand every pad button
  and stick to its router (`GamepadCore.h`), which consumes what an opted-in page owns. Fallout 4's pad button ids
  are XInput's masks, with 9 and 10 for the triggers; the pad's state at a connect comes from XInput itself.
- **The pointer** is the game layer's own and drawn by the host; the game's Cursor Menu is not opened. It is where the
  Windows cursor is: see "The pointer".

## The pointer

Fallout 4 has no cursor speed of its own. Its menu cursor is the Windows cursor: the window procedure hands each
`WM_MOUSEMOVE`'s client position to the mouse device, the next poll turns it into a `CursorMoveEvent`, and `MenuCursor`
stores that position, kept inside its limits. `MenuCursor` takes no `MouseMoveEvent`, the raw counts that turn the
camera. So in the game's menus the cursor moves as fast as the Windows pointer does, acceleration included, and the
`[Controls]` mouse settings (`fMouseHeadingSensitivity` and the rest) do not touch it. This was read in the 1.10.163
executable; the newer runtimes were not disassembled.

The host's pointer follows the same thing (`fallout4/src/Game.cpp`, the rules in `fallout4/src/PointerCore.h`):

- `Game::GetCursor` reads the Windows cursor's place in the client area, scaled to the back buffer when the two
  differ in size. A reading that differs from the last one moves the pointer there.
- `Game::SetCursor`, which the gamepad's stick cursor and UI mode's entry use, puts the pointer somewhere and sends
  the Windows cursor there too. Wherever Windows lets the cursor go, that reading is not taken for a move.
- The mouse events' raw counts only carry the pointer while the Windows cursor stands still under them, at the scale
  the host learned while it moved (the shared host's `PackCursorPos`, as on Skyrim).
- The host's window procedure swallows `WM_MOUSEMOVE` while a page holds UI mode, so the game makes no
  `CursorMoveEvent` then and its own `MenuCursor` stands still.

With no menu cursor registered, no gamepad connected and `bBackgroundMouse` off, the game keeps the Windows cursor
inside the middle half of its window, clipping it there each frame around its message loop. So while a page holds UI
mode the host registers a menu cursor, as the game's own menus do, and gives it back at the exit
(`HoldMenuCursor`, `fallout4/src/EngineCursor.inl`). The host's own clip then keeps the Windows cursor inside the
window (`Magelight.json` `clipCursor`).

`fallout4/tools/pointer-test` checks `PointerCore.h` with no game (`build.bat`; the file is std only and builds with
any C++20 compiler).

## The engine menu

UI mode opens a menu of its own, `MagelightFocus` (`fallout4/src/EngineFocusMenu.inl`), as on Skyrim, but only for what
a menu alone can ask of the engine: the pause (`hotkeyPause`, `SetUIModePause`) and the world freeze. It takes no
cursor and no input. Its movie is `Interface/magelightfocus.swf`, an empty ActionScript 3 movie that
`fallout4/tools/make_blank_swf.py` writes (Skyrim's is a version 6 movie). Without the file UI mode runs with no menu
and nothing pauses. The pattern is F4SE's own custom menu (`CustomMenu.cpp`): a `GameMenuBase` registered with
`UI::RegisterMenu` that loads its movie through `BSScaleformManager::LoadMovie`.

## Papyrus

The natives are the Skyrim tier's: `src/MagelightPapyrus.cpp` holds them in types that name no engine, one template
(`src/MagelightPapyrusNatives.h`) binds them to an engine's, and each game registers them (`fallout4/src/Papyrus.cpp`,
`src/skyrim/Papyrus.cpp`). Two things differ for a script author, and `fallout4/papyrus/Magelight.psc` is the script
to compile against:

- **The script is `Native`.** Fallout 4's compiler wants that flag on a script that declares native functions.
- **Events are F4SE external events, not ModEvents.** `RegisterForExternalEvent("Magelight_ViewDomReady", "OnMlDomReady")`
  with `Function OnMlDomReady(string eventName, string strArg, float numArg)`. The event names and arguments are
  Skyrim's (`docs/PAPYRUS.md`), without the sender.

The call into a script builds its arguments in the running game's `std::function` layout, which changed with
1.10.980 (`RE::msvc::function`, `function_ngae`).

## Sounds

A sound plays by its sound descriptor's EditorID (`UIUtils::PlayMenuSound`, F4SE's `PlayUISound`); CommonLibF4RD has no
call that plays a form. So `magelight.sound('UIPipBoyOKPress')` works for any SNDR EditorID, and `Plugin.esp|0xFormID`
resolves to that record's EditorID. The short names map to `Fallout4.esm`'s `UIMenuOK`, `UIMenuCancel`,
`UIMenuPrevNext`, `UIMenuFocus` and `UIMenuInactive`, the same EditorIDs Skyrim has. Fallout 4 has no blade open and
close pair: `open` is `UIMenuPopUpGeneric` and `close` is `UIMenuCancel`.

## Not built on Fallout 4

- **The UI-pass composite:** views draw at Present, never in the game's UI pass (no carrier menu).
- **VR.**
- **A Windows build:** there is no `build.ps1 -Fallout4` and no CI job. See "Building".

## Building

On Linux, with clang-cl, lld-link and llvm-rc on `PATH`, a bootstrapped vcpkg and an xwin splat:

```
export VCPKG_ROOT=<vcpkg> MAGELIGHT_XWIN=<the splat's folder, holding crt/ and sdk/>
cd fallout4
cmake --preset linux-clang-cl -B <build dir>
cmake --build <build dir>
python3 ../tools/stage.py <build dir> --game fallout4 --examples
```

`<build dir>/stage` is laid out as `Data`. The same preset at the repository root builds the Skyrim host
(`cmake/cross/` holds the toolchain file, the triplet and a DirectXTK port without its shaders).

## The first test

Install `<build dir>/stage` as a mod, with F4SE and `f4rd-runtime.bin`. The log is
`My Games/Fallout4/F4SE/Magelight.log`. With `--examples`: F6 shows a badge, F7 opens a panel, Home a drawer, Page Up
the mod list, Escape closes.

| In the log | Means |
|---|---|
| `Magelight v... loading`, then `Fallout 4 <version>, F4SE <version>` | The plugin loads on this runtime |
| No log at all | F4SE refused the plugin, or `f4rd-runtime.bin` is missing: see `f4se.log` |
| `input receivers hooked`, then `input receiver <name> is called` for each | Which receivers the engine really calls, and on which thread |
| `input via <receiver>: device .. value .. held ..` | How this runtime reports presses and releases (the first 40; a key's id is never logged) |
| `menu '<name>' seen` | The real menu names, `MainMenu` and `LoadingMenu` among them or not |
| `main thread <id>` and `present thread now <id>` | Pages run only on frames the plugin's load thread presents |
| `no page can start - the world is ready, but ... every frame has been presented by thread <id>` | Gameplay is presented from another thread than the plugin loaded on, so nothing will draw. The gate needs a Fallout 4 answer for which thread owns the pages |
| `world ready`, then the renderer's start lines | Ultralight started on the game's device |
| `the game holds the keyboard exclusively ... key messages on` | Fallout 4 keeps keys from the window, and the host turned them on for the page |
| `key scan ... reached DirectInput but not the window - passed on` | The window still hears no keys; they are passed on from the engine's events |
| `Escape via the input receivers - leaving UI mode` | Escape closed the page from the engine's events |
| `menu cursor registered with the game (N registered, M before)`, then `given back to` at the exit | The game is told a cursor is in use, so it does not keep the Windows cursor in the middle half of the window |
| `pointer at UI mode entry X,Y of WxH; the Windows cursor was sent there and reads X2,Y2` | The two agree when Windows moved its cursor where the host sent it. When they differ, the pointer jumps to the Windows cursor at the first mouse move |
| `MenuCursor stalled under mouse input`, then `integrating raw deltas` | The Windows cursor did not move while the mouse did, so the raw counts carry the pointer until it moves again |
| `engine menu 'MagelightFocus' registered`, then `menu 'MagelightFocus' seen` at the first UI mode | The engine built the menu from the blank movie |
| `the focus menu's movie ... did not load`, or `focus menu is not open while UI mode is on` every second | The engine refused the movie or the menu. Delete `Interface/magelightfocus.swf` to run without it |
