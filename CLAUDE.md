# Magelight UI — Claude Code Project Instructions

Magelight is a GPU-rendered web UI host for Skyrim SE/AE and VR: an SKSE plugin that
hooks `IDXGISwapChain::Present`, runs Ultralight 2.0 (2.0.0-beta.3 Free, WebKit 615) on the game's D3D11 device
through our own driver DLL, composites views over the game, routes input, and
exposes a versioned C ABI (`api/MagelightUI_API.h`) that other SKSE plugins consume. The
first consumer is SeverActions; the goal is a public framework.

Repo: `https://github.com/Severause/MagelightUI`. Work on a branch and open a PR; the
maintainer reviews and merges. Run `git remote -v` before any push and push only to the
remote you mean. A PR that changes `cyberpunk/`, `docs/CYBERPUNK.md` or a header that host shares
mentions its author (CONTRIBUTING.md, The Cyberpunk host); such a change never reaches `main` by a
direct push. No double quotes in commit messages; trailer
`Co-Authored-By: Claude <model> <noreply@anthropic.com>`.

## Layout

```
src/Magelight.cpp/.h        the host (hook, thread rules, views, input, cursor, images, events)
src/MagelightApi4.cpp/.h    the v4 mod registry (identity, events, UI-mode owner, results)
src/MagelightApiExport.cpp  the exported C ABI tables (v1..v4) — ORDER = struct member order
src/MagelightManifest.cpp   Data/Magelight/<modId>/manifest.json loader (docs/MANIFEST.md)
src/MagelightPapyrus.cpp    the Papyrus tier natives (papyrus/Magelight.psc, docs/PAPYRUS.md)
src/MagelightDevWatch.cpp   devMode hot reload (folder watchers -> ReloadView)
src/MagelightFonts.cpp      the font loader: wraps the SDK's Windows loader (compiled in) with a last resort that always loads (src/fonts: DejaVu Sans, an RCDATA resource)
src/MagelightVR.h           the VR presenter's interface to the host (docs/VR_PRESENTER.md)
src/MagelightVR/            the VR presenter: Runtime, Overlays, Laser, Input, Bindings, Lifecycle; State.h = the state they share and its rules
src/GamepadCore.h           the gamepad layer's rules (1.6.0): who holds the pad, dead zones, repeat, held buttons, the keys style, the page packet; engine-free
src/PathTextCore.h          paths as text: every std::string path is UTF-8 (FromUtf8 / ToUtf8, ToFileUrl, what the file system is asked for); never path(std::string) or path::string()
src/GamepadScript.h         the page core's gamepad helper, window.magelight.gamepad (focus scopes, prompts)
src/PageThreadCore.h        the page thread's rules (1.7.0): when it may run (Decide), the handoff of page frames to the game thread, OwnedMutex (a faulting page thread gives back its locks)
src/CursorScaleCore.h       the drawn cursor while a game menu stops the game's own: the learned pixels per mouse count, the takeover, what a page taking the mouse forgets, Magelight.json "cursorScale" (std only)
src/LowMemoryCore.h         the low-memory guard's rules (1.8.0): what a page needs to open, the guard's floor and hysteresis, the page files' growth, the setting's clamp; the clock a hibernate budget runs from (1.10.0: a view never shown counts from `MlView::paintableAt` unless it prepaints, one such release per frame in `HibernateIdleViews`)
src/FocusShareCore.h        focus sharing's rules (1.9.0): which view a press moves the keyboard to, when it goes back
src/HitTestCore.h           content hit testing's rules (1.9.2): which view under the pointer takes it, which pages are asked, the cursor's rule, the page function
src/PageRootCore.h          page roots (1.9.2): the file system's containment test, the folders AddPageRoot takes, which root a page reads from
src/MainThreadCore.h        which thread is the game's main thread (1.11.1): the load thread, or the one the engine and the game window both name; the warning when in-game frames never reach it
src/HeldButtonsCore.h       which buttons a VR controls hold waits for (1.12.6): the engine half against the runtime's reading (std only)
src/OcAimCore.h             OpenComposite Unleashed's aim poses (1.12.6): the OC_AIM_POSES layout and the checks before the VR laser points with one (std only)
src/A11yCore.h              the accessibility channel's rules (1.10.0): which reader messages pass, the per-view rate gate, which views deliver
src/MagelightLauncher.cpp   the mod list (1.11.0): the host's own page of the views mods listed, the toggle key's open, the hand-over to a picked view
src/MagelightFiles.cpp      magelight.files (1.12.0): a manifest's readFolders, the page's '__files' requests, the reader thread
src/ReadFolderCore.h        readFolders' rules: the path rules, which declared folder a request reads, the deny list, base64
src/LauncherCore.h          the mod list's rules: a title's cleaning and limit, the hide list, the icon kinds, the order, the page's message and its pick, the chord names and rules, what is listed at the main menu (also compiled into cyberpunk/)
src/A11yScript.h            the page core's accessibility reader, window.magelight.a11y (names, roles, states, live regions, dialogs)
src/PageCoreScript.h        the page core every host installs: PageCore::Build composes __MAGELIGHT__, window.magelight and the parts a host has the other half of (shared with cyberpunk/)
src/ImeScript.h             the page core's IME candidate box ('__ime'; ImeCore.h has the host's rules)
src/TooltipScript.h         the page core's tooltip ('__tooltip'; TooltipCore.h has the host's half)
papyrus/Magelight.psc       the script consumers compile against (staged as Scripts/Magelight.pex)
views/gate/                 the version-gate notice page
views/launcher/             the mod list's page (also staged into the Cyberpunk host, whose capabilities hold `launcher` only: keep it working without the others)
examples/                   manifest example mods (build.ps1 -Examples stages them)
api/MagelightUI_API.h       the PUBLIC header consumers vendor (SA: Native/src/MagelightUI_API.h)
gpu/                        MagelightGPU.dll — D3D11 GPUDriver adapted from the SDK's reference driver (Zlib), C ABI only
extern/ultralight/          the Ultralight SDK, not committed (platform/ = its Zlib reference sources); extern/appcore-ref/ = the 1.4 driver's LGPL base, history only
frontend/, views/           React demo (Vite, es2022) + probe/badge pages (dev surfaces)
assets/, interface/         loose runtime files, the blank focus-menu SWF (the cursor is drawn in code: src/MagelightCursorArt.h)
tools/desktop-harness/      run our driver (or AppCore's) on the desktop — no game needed
tools/font-test/            the stock font loader vs ours on imitated broken systems (build.bat builds and runs it)
tools/hosttheme-test/       src/HostThemeCore.h's keyboard-theme colour rules (build.bat builds and runs it)
tools/tooltip-test/         src/TooltipCore.h's coalescing, clipping and payload rules (build.bat builds and runs it)
tools/memreport-test/       src/MemoryReportCore.h against captured GetMemoryUsage reports (build.bat builds and runs it)
tools/bridge-test/          src/JsBridgeCore.h and the page's __mlNative on a CPU view (build.bat builds and runs it)
tools/visibility-test/      View::set_visible on CPU and GPU views: hidden pages, the prepaint, the frame order SyncViewVisibility relies on (build.bat)
tools/pathtext-test/        src/PathTextCore.h's conversions, and a page loaded through Ultralight from a folder named in Chinese and Cyrillic with # and % (build.bat)
tools/input-test/           src/InputCore.h's key events on the flat and VR paths, the polled-keys exemption, the releases, the leave, the pointer guard (the context-menu guard in every frame, with its menufault and armfault controls), the input queue's rule, content hit testing's page function and the lost keys (build.bat; MinHook from the build dir)
tools/ime-test/             src/ImeCore.h's candidate-list parsing and '__ime' payload rules (ime_test), the Editor calls the native composition relies on (imeprobe); build.bat builds and runs both
tools/ime-box-test/         the page core's IME candidate box in Ultralight's own WebKit: a reading the Editor composed, zoom, an iframe editor, device scale, the opt-outs (build.bat)
tools/editor-test/          src/EditStateCore.h's text-focus rules on real EditableState reports, typed text as the host fires it, views/keyboard's layouts (build.bat)
tools/gamepad-test/         src/GamepadCore.h's ledger, router, keys style and packet (build.bat)
tools/gamepad-page-test/    the gamepad helper in Ultralight's own WebKit: focus by geometry under zoom and device scale, scopes, editing, stale packets (build.bat)
tools/fiber-gc-test/        the page fiber's gate (invariant 1): src/PageStackCore.h's VM lock in Magelight's frame model, must crash without it; --thread: pages on the page thread, which must pass without it (build.bat); FiberRun.h runs the other tools on the fiber (MG_PAGE_FIBER=1) or the page thread (MG_PAGE_THREAD=1)
tools/stack-test/           MgStackTest (the in-game stack tests, package.ps1 zips it) and stack_probe (pages on the game's stack, with the host's JavaScript zones)
tools/deferred-test/        the GPU driver on the page thread's deferred context against the immediate context, byte for byte, MSAA, WARP's emulated lists, a View freed while held; then the async path (`--mode async`, contract 4; a `MgGpu_AsyncPurge` halfway, contract 5) against the immediate context, with and without a budget (build.bat)
tools/bench-test/            what a page costs per frame through MagelightGPU.dll, for comparing two SDK builds: bench.cpp, run.ps1 (both builds, alternating passes), compare.py
tools/polledkeys-test/      src/PolledKeysCore.h's rule for the key reads a page lets through, its list checks and the manifest's key names (build.bat)
tools/cursorscale-test/     src/CursorScaleCore.h's learning, takeover and re-entry rules (build.bat)
tools/vrgrip-test/          src/VRGripCore.h's rule for when a VR controller's grip is held (build.bat)
tools/heldbuttons-test/     src/HeldButtonsCore.h's rule: a late engine release, a press the runtime has not read, either hand (build.bat)
tools/ocaim-test/           src/OcAimCore.h's layout against OCU's struct and its pose checks (build.bat)
tools/lowmemory-test/       src/LowMemoryCore.h's needs, floor, hysteresis, growth room and setting clamp, the video-memory guard, ReleasedMayReload and hibernation's clock (build.bat)
tools/mainthread-test/      src/MainThreadCore.h's decision and its run of foreign frames (build.bat)
tools/focusshare-test/      src/FocusShareCore.h's press and settle rules (build.bat)
tools/hittest-test/         src/HitTestCore.h's walk, cursor, mode and answer rules (build.bat)
tools/pagecore-test/        src/PageCoreScript.h's Build: what a host with every part gets, what one with none gets, each switch's own part (build.bat)
tools/readfolder-test/      src/ReadFolderCore.h's path rules, folder match, deny list and base64 (build.bat)
tools/launcher-test/        src/LauncherCore.h's title, hide, icon, order, message, pick, chord and main-menu rules (build.bat)
tools/pageroot-test/        src/PageRootCore.h's containment, folder rules and deepest root (build.bat); ingame/ = MgPageRootTest, AddPageRoot in game (-DMG_TEST_PLUGINS=ON, README)
tools/a11y-test/            src/A11yCore.h's rules, then the page core's reader in Ultralight's WebKit (build.bat); ingame/ = MgA11yTest, a listener that logs every message (-DMG_TEST_PLUGINS=ON, README)
tools/pagethread-test/      src/PageThreadCore.h: Decide, a replaced d3d11/dxgi, the handoff (no page frame dropped, the game thread never waits, a stuck page included), OwnedMutex released after a fault; src/CxxThrowCore.h: a thrown exception named and stopped at a mod's call, a fault not (build.bat)
tools/load-test/            MgLoadTest, the in-game load kit for pageThread off and on (package.ps1 zips it; README has the protocol)
docs/                       MANIFEST.md, CPP.md, SDK.md, PAPYRUS.md, VR_PRESENTER.md
build.ps1                   build → C:\b\mgl (or MG_BUILD_DIR), stage → <that>\stage (namespaced runtime patch)
```

## Invariants (each cost a debugging arc — do not regress)

1. **Ultralight lives on ONE thread**: created on the game's main thread (= in-game present
   thread) after `kPostLoadGame`/`kNewGame` (`s_worldReady`, `s_mainThreadId`: the plugin's load thread, corrected at
   kDataLoaded by `ResolveMainThread` when `Main::threadID` and the game window's thread agree on another, since a
   plugin loader can run SKSE on a thread of its own); frames from any
   other thread skip all Ultralight work (the gate compares with `s_mainThreadId`, the thread that composites;
   `s_ulThreadId` is the thread that owns Ultralight, the page thread with `pageThread`). Violations fastfail with no crashlog. Since 1.3.0
   the frame work runs on an 8 MB fiber of that thread (`UlFiberMain`, `"ulFiberMB"`; never less, `kMinFiberMb`:
   under about 6 MB JavaScriptCore's default 5 MB script limit lies past the fiber's end, so its error path commits
   into the fiber's own 64 KB stack guarantee and a page's first uncaught error is 0xC00000FD), and WebKit knows the
   fiber's stack as the thread's: an Ultralight call anywhere outside `FrameWork` would run on the game's
   stack against the fiber's bounds (script limits and the collector's stack scan both wrong). Ultralight 2.0's
   collector helper threads also scan the thread between frames, with those bounds, and crash
   (`MgWCore.dll+0x2B34EA`, or a ud2 at `+0x1866F30`), so the thread holds the page VM's lock whenever it is off
   the fiber (`s_vmLock`, `src/PageStackCore.h`): taken on the fiber at the end of the first frame in which the VM
   exists, never released. Never release it, and never touch it (or any WebKit code) off the fiber: where it is
   first taken is where WebKit counts script depth from, and WebKit keeps its per-thread state in fiber-local
   storage (WebCore imports `FlsAlloc`), so off the fiber the lock's owner is another thread to it. A new way off
   the fiber must leave with the lock held. With `ulFiberMB` 0, or when WebCore
   lacks an export the lock needs, pages run on the game's stack with JavaScriptCore's stack zones set past the
   thread's stack guarantee before `Renderer::Create` (`ApplyGameStackReserve`; `ReserveFor` gives a script 384 KB,
   room for a 32768-argument `apply` and no more, or layout from a script at its limit overflows): without
   them a guarantee (CrashLogger 1.23+ holds 64 KB) turns the first error a page leaves uncaught into 0xC00000FD
   (`MgWCore.dll+0x173F003`). Both reach WebCore through undocumented MSVC export names: re-run
   `tools/fiber-gc-test` (build.bat) at every SDK update; it must still crash without the lock and pass with it,
   CPU and GPU, and `tools/stack-test`'s `stack_probe` checks the zones on the game's stack. The other tools'
   checks hold on the fiber too: run them again with `MG_PAGE_FIBER=1` set (`tools/fiber-gc-test/FiberRun.h`).
   With `"pageThread"` (1.7.0, invariant 27) none of this applies: Ultralight is created on Magelight's page
   thread, whose stack is its own in a frame and between frames, so there is no fiber, no game-stack zones, and
   the collector crash the lock prevents cannot happen (`fiber-gc-test --thread --lock none` must pass). The page
   thread still holds the lock between frames, for speed only (an idle frame about 13 us against 235). The mode
   is decided at render init, before the renderer exists (a page thread that gets no renderer hands render init back
   to the game thread, `TakePageInitFailure`; after a fault nothing does): the fiber and the page thread are never both used, and
   the tools run on it with `MG_PAGE_THREAD=1`.
2. **Listener callbacks fire on the render thread** (JS listeners, DOM ready, console, load
   failed): the game's main thread inside Present, or the page thread with `pageThread` (invariant 27). Game state = `GameTask::Post` (`MagelightGameTask.h` says why), never a raw
   `SKSE::GetTaskInterface()->AddTask`; mods use `PostGameTask`. A new main-thread entry point
   (a hook, a sink, an engine menu) holds a `GameTask::Scope` so its posts go through the pump. UI-mode entry/exit runs on the
   game thread (`SetUIMode` is an SEH-wrapped function: no locals with destructors inside it).
3. **Namespaced runtime**: never ship stock Ultralight DLL names (coexistence with other Ultralight-based UI mods; Windows
   binds imports by base name). `build.ps1` byte-patches same-length names; re-verify at every
   SDK bump, and re-capture `tools/memreport-test`'s fixtures (the memory line parses
   `GetMemoryUsage()`'s text, whose layout is not an API). `C:\b\mgl\MagelightGPU.dll` (the build dir's) is the unpatched copy the desktop harness uses.
   Every runtime import of `Magelight.dll` is delay-loaded, and its modules exist in the process only once
   `PreloadRuntime` (SKSEPluginLoad) has loaded each by full path. The runtime folder is never on the search
   path, so a delay-load binds only to a module that list already loaded: a new runtime DLL goes on it. When
   the preload fails the plugin stays loaded but inert, so no namespace-scope object may run Ultralight code
   when constructed or destroyed. The constructor of a class deriving from an SDK class can call the base's
   imported one (a static `FontLoaderWin` did, from DllMain, failing the plugin's load on every install), and
   the bridges' and listeners' base destructors are imports that would run from DLL_PROCESS_DETACH, raising
   0xC06D007E at process exit. Build such objects in `CreateUltralight` and never free them, or hold a stateless
   one in a `constinit NeverDestroyed<T>`. The API stays live while inert (consumers still call `CreateView`), so
   nothing those calls build may reach the runtime either: an SDK struct held by value (`MlView::edit`, an
   `EditableState`) is brace-initialised, because a `UExport` struct with member initialisers has an imported
   default constructor. `tools\check_stage.ps1` loads the staged host with the runtime out of reach and fails if
   it does not load, if a process that loaded it does not exit cleanly, or if `CreateView` there fails.
4. **Ultralight's platform code stays where the SDK puts it.** The SDK's Zlib reference sources
   (`extern/ultralight/platform`, never committed) reach the build three ways only: the D3D11 driver,
   adapted in `gpu/` (its own DLL, `MagelightGPU.dll`, reached only through the C ABI in
   `gpu/MagelightGpuApi.h`; never include driver internals in the host or copy driver code into
   `src/`; the Zlib notice stays and changes carry `// MG:` markers), and `fonts/FontLoaderWin.cpp` +
   `fonts/TextAnalysisSource.cpp`, compiled unmodified into `Magelight.dll` from the SDK folder
   (CMakeLists.txt), and `gpu/async/GPUDriverAsync.cpp` + `GPUAllocator.cpp`, the async path's recorder, compiled
   unmodified into `MagelightGPU.dll` the same way. Nothing else of `platform/` is copied or built: `shaders/generated` is
   proprietary to Ultralight (use with Ultralight only; the driver reads it through an include path),
   `filesystem/FileSystemWin.cpp` is BSD and `fonts/FallbackFont.h` Apache-2.0. No `src/` file
   includes `<AppCore/...>` and AppCore.dll is not shipped: 2.0's imports CoreMessaging.dll and the
   WinRT api-sets, which no other runtime DLL needs, and `PreloadRuntime` fails on any DLL it cannot load.
5. **Own FileSystem** (`MlFileSystem`): fixed MIME table (AppCore's has no `.mjs`, and module
   scripts refuse a non-JS MIME), the path Ultralight asks for read as UTF-8 (`PathText::PathOfFileRequest`:
   Ultralight has already decoded it and dropped the query, so it is never decoded again and a `#` is part of
   the name), absolute drive-letter paths, the page-root union (each absolute page's folder and every mod's `AddPageRoot` folder,
   `src/PageRootCore.h`), and the Content-Security-Policy injected into
   every page. `resources/` must resolve.
6. **Mouse rides the SKSE input sink + MenuCursor**; the window never gets WM mouse messages.
   `ToggleControls(..., storeState=false)`, turning off only the controls that are on and giving back only
   those (`s_suspendedControls`), so a control another mod turned off stays off. The give-back is
   storeState=true only when the game's shared saved copy was made or changed during the hold, and
   `WatchFreeCameraCopy` turns back on what a free camera's copy made during a hold had off once that
   copy is written back; `ForceExitUIMode` on every
   load boundary. The Windows cursor is
   not what a page follows, so while a page holds the mouse it is clipped to the game window (`ConfineCursor`,
   flat only) and let go on exit and on focus loss, or a freed one clicks on another monitor too.
7. **Own engine menu** (`MagelightFocus`, kUsesCursor) on UI-mode entry — the engine drives
   MenuCursor only while a cursor-using menu is topmost. On VR an exit with a controller button
   down that was pressed while the page was open keeps that menu and the suspended controls until
   those buttons have been up 100 ms (`EndControlsHold`, 1.5 s at most): it is the menu context that
   keeps the closing press from the game. On flat the same holds for a view that held the gamepad
   (1.6.0) and a pad button pressed while it did (`s_heldPad`), as a second line: GamepadSink already
   ends the release of the B that closed the page before the engine sees it. A view that did not hold
   the pad never arms it. A kHide is read as the game closing the menu only if the
   menu is still closed once the queue has run (`CheckFocusMenuClosed`). The engine opens and closes
   the Cursor Menu with it: queue no Cursor Menu message of your own while it is registered, open the
   overlay (no kUsesCursor) before it, and keep kAssignCursorToRenderer on the overlay, or the engine
   rebuilds the cursor, which cursor mods can crash on. Another menu opening over a page makes the engine close
   and reopen the Cursor Menu as well, so its ProcessMessage refuses kHide while `s_focused` and the focus
   menu is open (`InstallCursorMenuPin`, `"pinGameCursor"`): the exit's hide arrives after `s_focused` is cleared,
   and a focus menu the game closed itself is off the stack before its cursor hide is read. Never read or write
   the Cursor Menu movie's ActionScript variables from a task: the game updates that movie on another thread, and
   a mod reading it from its input hook crashed when Magelight did. Its own AdvanceMovie hides it
   (`Hook_CursorAdvanceMovie`, after the game's advance, as PrismaUI does; on VR also the movie's `_root`, inside
   the advance, restored on the first advance after UI mode); `HideVanillaCursor`'s `_root` writes run only if that
   hook was not installed (flat only).
8. **es2022 bundles** (the SDK's WebKit 615); `crossorigin` stripped; `base: './'`.
9. **Blank pages must name themselves**: console listener + `OnFailLoading` → log + event.
   Console errors and warnings reach the log by default, gated only by the player's
   `consoleLog`; the `ConsoleMessage` event always gets every message in full. Plain
   `console.log`/`info`/`debug` stay out of the log by default because pages log secrets.
   A script exception reaches no console listener on its own, so a script the host runs for a mod
   reports a throw itself: `InvokeJS` and an `InteropCall` handler through `ReportScriptError` (the log
   line, a level-2 `ConsoleMessage`, the devMode banner), the page core's install as an error line.
   `DrainBridgeQueues` locks the page's JS context per call and calls a mod's EvalJS callback, or
   emits, only after that lock is released. A script a mod supplies (`EvalJS`, `InvokeJS`, Papyrus
   `Eval`/`EvalAsync`) runs unnamed (`JsBridge::Evaluate` with nullptr): a `magelight:*` name makes
   every relative `import()` in it, or in a function it defines, fail to resolve. Only scripts the
   host writes are named (`magelight:bridge`, `magelight:dispatch`); the host's own messages to the
   page core go as InteropCalls on reserved channels (`__tooltip`, `__uimode`), never raw scripts.
10. **Public ABI is append-only** (see `.claude/agents/review-abi.md`). The export table's
    initializer order must equal the struct's member order — a swapped pair compiles fine and
    calls the wrong function in every consumer.
11. **Texture images are session-long**: never unregister an image a page may still reference;
    `UpdateTextureImage` re-points, `InvalidateImage` per change, dirty-gated (an unconditional
    per-frame invalidate repaints the fullscreen page every frame — the frozen-cursor bug).
12. **Known engine defect** (Ultralight core, both drivers): a rounded box with differing border
    sides that is not fully opaque draws wedge triangles. Not ours to fix; pages keep such boxes
    opaque or drop the radius. Repro: `tools/desktop-harness/pages/translucent-borders.html`.
13. **Views are erased only in `ApplyPendingLifecycle`** (render thread): registry entry erased
    BEFORE the View RefPtr drops; LoadURL/Reload/release on live pages happen OUTSIDE
    `s_viewsMutex` (they run page handlers synchronously, which re-enter the locking listeners).
14. **UI-mode ownership is decided on the game thread** (the host's entry task) and mirrored into
    the v4 registry from the Entered/Exited/Refused events — never claimed ahead of entry.

## Build, deploy, test

- Build: `powershell -ExecutionPolicy Bypass -File build.ps1` (toolchain discovery: VS BuildTools
  18 is invisible to vswhere; the script has the fallback). Output `C:\b\mgl`, stage
  `C:\b\mgl\stage`; `MG_BUILD_DIR` moves both, and `tools\check_stage.ps1` / `tools\package.ps1`
  default to the same stage, so a second checkout can build without the shared directory.
- Frontend: `cd frontend && npm run build` → `views/app/` (committed; DLL build needs no node).
- Deploy the stage to your test targets, game closed (`Get-Process SkyrimSE`): Steam
  `...\Skyrim Special Edition\Data` and/or your mod-manager mod folder (e.g.
  `<modlist>\mods\Magelight UI`). Zip: `tools\package.ps1 -Version <ver> -Suffix -dev`
  (never `Compress-Archive`: it writes `\` into entry names).
- Settings: `My Games\Skyrim Special Edition\SKSE\Magelight.json` (`toggleKey`, `demoViews`, `stallWatchdog`/`stallThresholdMs`, `exceptionTelemetry`, `blockPolledKeys`, `skipGameCursor`, `clipCursor`, `pinGameCursor`,
  `imageProbe`, `forceCpu`, `cursorFile/Height/HotspotX/Y`, `cursorForce`, `modCursors`, `freezeWorld`, `freezeWorldSkipCapture`,
  `consoleLog`, `loadStagger`/`loadBudgetMs`, `msaa`, `memoryLogMinutes`, `lowMemoryFloorMB`, `videoMemoryGuard`, `hibernateNeverShown`, `rendererThreads`, `throttleHiddenTimers`, `ulFiberMB`, `pageThread`, `loadingScreenPages`, `launcher` (`enabled`, `hide`, `vrChord`, `padChord`), `pageGpu` / `asyncBudgetMs` / `asyncBudgetMB`, `keyFallback`, `keyMessages`, `gamepad` (`enabled`, `glyphs`, `trace`, the stick and repeat tuning); `animationTimerDelay` is ignored on 2.0, whose
  Free edition caps every View at 60 frames a second). Log: `...\SKSE\Magelight.log`.
- **Desktop first**: any rendering question goes to `tools/desktop-harness` before a game cycle
  (our driver vs AppCore's on the same page; `inject.js` for live CSS bisects).
- Version: CMake `project(... VERSION x.y.z)` is the single source (`PLUGIN_VERSION*` macros).
  Bump it for every deployable change; the zip name follows it.

## Review

`/code-review` (`.claude/commands/code-review.md`) fans out to the rubrics in `.claude/agents/`:
threading, bugs, abi, gpu-driver, packaging, frontend, docs, simplicity. Run it before opening
a PR that touches `src/`, `api/`, `gpu/`, `build.ps1` or the SDK.

15. **Hotkeys never open over the game's own input.** `DispatchHotkey` refuses to
    enter UI mode while an engine menu is up (the Main Menu alone does not stop a
    main-menu page, invariant 27), the console is open or
    `textEntryCount > 0`, and while a page has key focus only the ACTIVE view's
    own binding fires (to close), and not even that while the keyboard is shared
    (invariant 30; a VR binding still closes, and a ToggleVisible binding fires
    either way). Anything looser turns a letter typed into a text field into
    another mod's panel opening.

16. **Ultralight load-listener callbacks can fire synchronously inside the call
    that triggers them.** `OnBeginLoading` runs INSIDE `LoadURL`, which
    `MaterializeViews` calls under `s_viewsMutex`; a listener that takes the
    same (non-recursive) mutex throws `system_error`, the SEH guard disables
    the overlay, and the whole UI is dead for the session (0.16.0 field log).
    So `OnBeginLoading` and the EditorListener (invariant 25) take only the
    leaf `s_editMutex`, under which nothing else runs: no Ultralight call and
    no other lock. `s_viewsMutex` is taken by `OnDOMReady` and
    `OnFailLoading`, which are asynchronous, and by `OnWindowObjectReady`,
    which can fire inside a script run (a View's first one comes with the
    first script that runs there, invariant 25), so the host runs no script
    (`LockJSContext`, `JsBridge::Evaluate`) under `s_viewsMutex`. Other state
    a synchronous callback needs is set by the caller that requested the
    load. `OnPageSettled` has only ever fired inside
    `Renderer::Update` (never inside `LoadURL`, `Reload` or `Render`), but the
    header promises no call it runs in, so it takes the lock with
    `try_to_lock` and, when it is held, skips its work and logs that it did
    (a lost settle never comes back: the page settles once per navigation).
    Section H of `tools/visibility-test` checks that it fires inside `Update`;
    re-run it at every SDK bump. `ApplyPendingLifecycle` also relies on the main-frame
    `OnBeginLoading` firing inside the `LoadURL` or `Reload` that starts a
    load: a call that fired none kept its document (only the fragment added
    or changed; no DOM ready follows), so it puts `domReady` back
    (`s_mainLoadsBegun`). A load that began and fails keeps its document too
    (`OnFailLoading` comes in a later `Update`, with no window object or DOM
    ready before it): `OnFailLoading` puts `domReady` back for a host request
    (`MlView::hostLoad`). A host `LoadURL` or `Reload` stops a load still under
    way with no callback at all, which is why a request made while another is
    pending keeps the first one's record. Re-check all of that at every SDK
    bump too (`tools/editor-test` H23): a load that began later would hand
    calls to a page still loading, and a failure or a stop reported another
    way would hold the calls for good or let them through early. `View::Resize`
    (either form) and `set_device_scale` run no page script inside the call
    (the page lays out in the next `Update`; its `resize`, `matchMedia` and
    `ResizeObserver` handlers run in `Render`), which is why
    `ApplyPendingResizes` may call them under `s_viewsMutex`; section G of
    `tools/visibility-test` checks it on a visible and a hidden View, with
    each of those handlers provoked, and if it ever fails the calls move out
    of the lock as `ApplyPendingLifecycle`'s do. `ApplyPendingResizes` makes
    no call when the size and scale are the View's own: on 2.0 a `Resize` at
    a fractional scale lays the page out again even then, rounding its CSS
    size up where a View created so rounds down.
17. **A key typed into a page must not exist anywhere else in the engine.**
    While UI mode is on, the engine keyboard device's Poll (BSIInputDevice
    vfunc 02) is skipped, so no keyboard button event is ever generated —
    not for SKSE input sinks, not for mods that hook the input dispatcher
    ahead of every sink (Immersive Equipment Displays opened its UI on
    Backspace typed into a search field and froze the cursor, 2026-09-03),
    not for Papyrus `OnKeyDown`. The text-entry flag is raised too, for the
    mods that check it (with SimpleIME loaded, only while a page text field
    that takes an IME has focus: SimpleIME turns its IME on with the flag).
    Typing, Escape and bound hotkeys all ride the window
    proc (WM_KEYDOWN / WM_CHAR are the OS, not DirectInput), so they keep
    working. The mouse device is untouched, and so is the gamepad but for a
    view that opted in to the gamepad layer (1.6.0): while it holds the pad
    (`src/GamepadCore.h`), every pad event ends at GamepadSink, unlinked like a
    typed key, and each release goes where its press went (a press the game saw
    keeps its release; one the page owned ends there too). GamepadSink is
    PREPENDED to the device manager's sinks, ahead of MenuControls and
    PlayerControls: menu context does not keep the pad from the game (the
    Cursor Menu's context is on top while a page is open, so B never arrives as
    Cancel and X still reads as Ready Weapon), and the B close is the router's
    own (`BatchOut::close`), not the focus menu's Cancel, which the focus menu
    ignores while the UI-mode view holds the pad. The input dispatch runs on
    whichever thread the engine's input job lands on, one dispatch at a time.
    Every engine pad event passes the router whether or not a view holds the
    pad, or that bookkeeping breaks. A plugin that polls
    user32 `GetAsyncKeyState` / `GetKeyState` itself gets keyboard keys as up
    (the Polled keys block in Magelight.cpp), except the UI-mode owner's DLL,
    Magelight, non-plugin modules and what the UI-mode page lets through
    (1.8.0: Api4::GetUIModePolledRule, src/PolledKeysCore.h). Two things the sink
    layer alone could NOT do, which is why the mute lives at the device:
    a sink cannot precede a dispatcher hook, and unlinking events only
    shields sinks registered later. An embedding mod's own engine menu
    (SA's live-view carrier) opens ABOVE the focus menu and so receives the
    menu-mode user events; it must swallow them.
18. **The world freeze lives and dies with the pause.** `kFreezeFrameBackground`
    on `MagelightFocus` is set only while that menu carries `kPausesGame` and
    the game is paused, and is cleared BEFORE `kPausesGame` on every unpause
    (`ApplyFreezeWorld` / `DropFreezeWorld`): a freeze over a running game hangs
    it. Never add `kTopmostRenderedMenu` to `MagelightFocus`: menus under it stop
    drawing, `MagelightOverlay`'s PostDisplay (the UI-pass composite) among them,
    and the page falls back to Present, which frame generation drops. Never on VR.
    The flag-only freeze, the HUD drawing under it and skip-capture are inferred
    from the engine and the PrismaUI recipe, not yet run in game: the UI-pass
    stop/resume log lines (`NoteUiPassState`) are how a test confirms them.
19. **The last-resort font must load.** WebCore's `lastResortFallbackFont`
    cannot go on without the font of `FontLoader::fallback_font()`: Ultralight 1.4
    dereferenced it without a null check (an access violation inside a frame,
    and the overlay off for the session: 0.31.2 field log, `MgWCore.dll
    +0xFB7F77`, a PC where Arial could not be loaded), and 2.0.0-beta.3 fails a
    check there and stops at a breakpoint (`WebCore.dll +0x14F1E59` offline). The font loader is
    `MagelightFonts::CreateLoader`'s, never the bare platform one: it checks the
    last resort at startup and serves the bundled DejaVu Sans when nothing else
    loads. `tools/font-test` reproduces the crash on the stock loader, on the game's stack and, with
    `MG_PAGE_FIBER=1`, on the page fiber pages run on by default (invariant 1).
20. **The VR keyboard page never sees what a mod sent.** It is shared by every mod and its
    keys go to the UI-mode view (`__key`), so a theme (`SetViewKeyboardTheme`, a page's
    `__hosttheme`) is checked in full by `src/HostThemeCore.h` before it is stored, a part with
    one bad value changes nothing (a page message's other part still applies), and the keyboard gets a JSON the host builds from
    the stored numbers (`QueueKeyboardThemeLocked`). The keyboard page itself may not set one.
    The focused field's kind goes the same way: fixed literals from `EditState::FieldJson`
    (`inputmode`, `enterkeyhint`, multi-line, password), never the page's text.
    Each message carries the whole state (shown + theme + field), replaces any still queued, and is
    queued under `s_viewsMutex` with the store or visibility change it reports.
21. **The vectored exception handler never logs.** `VectoredLogger` runs before CrashLogger for
    every severe exception, a crash included: it records into `s_seenFaults` and signals
    `s_faultEvent`, nothing else (no `SKSE::log`, no heap, no `GetModuleHandleEx`, no lock of its
    own), and never handles an exception. `DrainFaultReports` on the watchdog thread writes the
    lines. Logging from the handler could hang a crash on Magelight's own log lock.
22. **Every View is created with `kEnableCompositor` (on).** With Ultralight 2.0's compositor
    off, a device scale below 1 paints only the page's top-left scale-squared part, and
    `needs_paint()` stays true on an idle page, so `PresentedView::repainted` would make the VR
    presenter upload every frame. A new `CreateView` site sets it too. The host never calls
    `Renderer::Recycle(Full)`, and calls `PurgeMemory` only on a rise of a memory guard, at most every 5 minutes (`PurgeForGuard`, 1.9.3):
    on Free both drop every live page's compiled script, which a page recompiles as it runs again. The async
    recorder's own `PurgeMemory` (`MgGpu_AsyncPurge`, page thread) runs on every guard rise and once after 30 s with
    nothing shown; it gives back only idle buffers. A rise purges after `HibernateIdleViews`, so it reaches what the
    released views held.
    `FrameWork` calls `Render` at least once a second while no view is shown: 2.0 creates and frees GPU
    resources only inside `Render`, so a View released while nothing is shown (hibernation) would keep its
    video memory until the next show.
23. **A View's Ultralight visibility follows `MlView::visible`, synced before the input and again
    before Render** (`SyncViewVisibility`, render thread; the second call sits between `Update` and
    `RefreshDisplay`, because a View shown after `RefreshDisplay` runs no `requestAnimationFrame` in
    that Render and would show its old texture for a frame). `Render()` paints only the Views
    Ultralight sees visible, and the composite draws a view only when it is both wanted and visible to
    Ultralight, never on `v.visible` alone. A view that loads hidden is hidden before its page exists
    (`LoadViewLocked`). The prepaint is the only place a hidden View is shown, for exactly one Render,
    at the same point in the frame (`TakePrepaintView`: a prepaint view's first paint, and one more when
    its page settles, since 2.0 decodes a page's images only once it is painted; never in VR, so
    `OnPageSettled` asks for none there). That one is latched until the next DOM ready or host
    request that kept its page (`settleRepainted`; the page's own fragment changes never reset it): a
    fragment change is a navigation that settles again with no DOM ready, and
    the shown frame runs the page's rAF, so an unlatched repaint loops on a page that sets `location.hash`
    in rAF. Never call `RenderOnly`
    (deprecated; it paints no hidden View).
    `tools/visibility-test` checks all of this (section H the settle: only after a paint, inside `Update`,
    not again after a resize, again after a fragment change); re-run it at every SDK bump.
24. **Every key event is made by `Input::MakeKeyEvent`** (`src/InputCore.h`) with the key bits captured when
    its message was queued (`InputMsg::keys`), but for the Char of a surrogate pair, which the constructor cannot
    carry: `DrainInputQueue` builds that one by hand, its public `modifiers` from the same bits less the Windows
    keys (a made event never reports `metaKey`). Every key the host makes up from a bare virtual key carries
    `Input::SyntheticKeyLParam`. Ultralight 2.0's Windows KeyEvent constructor reads Shift, Ctrl, Alt and Caps
    Lock from the calling thread's keyboard state while it runs and ignores the public `modifiers` and
    `is_auto_repeat` once it has its platform event, and in VR the window thread sees no key message: a bare
    constructor loses every modifier there (Ctrl+A selected nothing), and a made-up key without the extended
    bit reads as the keypad (`Numpad4`). Never read a made event's public fields: they are unfilled. The
    constructor reads through `GetKeyState`, which the polled-keys filter hooks; it leaves those reads alone only
    because WebCore sits in the runtime folder (`Input::IsForeignPluginPath`). Each pointer source (the flat
    mouse, each VR hand: `InputMsg::source`) has its own press and hover (`Input::PointerRoutes`): while a source
    holds a button, its pointer events go to the view it was pressed on, and a view a source leaves gets
    `MouseMoved(-1,-1)`, its leave, once no other source points at it and no press is held there. A new way of
    choosing the target (per-element hit testing, a VR laser naming its view) keeps both, and a new pointer source
    gets its own `PointerSource`: one shared by two pointers sends one's moves to the view the other holds (a held
    key on the keyboard page sees its `mouseleave` and stops repeating) and a leave to the view the other points at.
    So every pointer source queues the release of each press it sent, also when it loses the pointer while UI mode
    stays on (the laser's `ReleaseTrigger` on a lost pose or controller): until it comes, the pressed view gets
    every pointer event of that source (only UI mode ending, the game losing focus or the view going away free it
    otherwise). `tools/input-test` checks all of this (the routing as `PointerRoutes`, with two hands), the hooked
    reads from the runtime folder and from another plugin's; re-run it at every SDK bump.
25. **Text focus is the EditorListener's report, acted on once a frame.** `MlEditorListener` only
    records `{View*, EditableState, inside the focus marker}` under the leaf `s_editMutex`: it fires
    inside whatever Ultralight call caused it (a click, a key, `Focus` / `Unfocus`, a script,
    `Update`, `Render`, `LoadViewLocked`'s `LoadURL` under `s_viewsMutex`). `DrainEditableStates`,
    right after `DrainInputQueue` and before the bridge drain and the second visibility sync, applies
    the reports to `MlView::edit` and lets `EditState::Tracker` (`src/EditStateCore.h`) decide the VR
    keyboards and the IME: only for the UI-mode view, never raising for the host's own `View::Focus`.
    A replaced page reports nothing, so every path that drops a page or its View calls
    `ForgetEditStateLocked`: before a View is released or destroyed, and at the main-frame window
    object of a document a load brought (`MlLoadListener::OnWindowObjectReady`), which is how a
    host `Reload` or `LoadURL` that replaces a document and a page's own navigation (a link,
    `location`, a reload, a form's submit) are caught; in a View that has had no window object,
    as soon as a host `Reload` or `LoadURL` has begun a load (`DocLoads::HasWindow`). A
    fragment-only navigation and a load that fails keep the page and its field. The window object
    needs `EditState::DocLoads`: only in a View that has had a window object does each new
    document's come as it begins, before its scripts and its reports. A View's first one comes only
    when a script first runs there: during the load it can follow the page's autofocus report (a
    `defer` or end-of-body script), after DOM ready it is the host's first script, so it is never a
    new document's; a load that fails keeps its page, and a released View is forgotten (`Released`:
    a new View can get its address). A new path must reset too, or the keyboard stays up for a field
    that is gone. A reset forgets the caret kept for a click on a scrolled field only when it is the
    UI-mode view's (`s_editResets`), never for a load elsewhere. Views are created with
    `initial_focus = false` and only the UI-mode view has View focus (the focus marker unfocuses the
    view UI mode left). VR typing goes through `QueueTypedText`: printable runs are
    `Editor::InsertText`, while Backspace, Enter and Tab stay key events (`QueueVirtualKey`), because
    pages act on their keydown (an Enter from `Execute(InsertNewline)` fires none). `tools/editor-test`
    checks all of it, the keyboard page's layouts included; re-run it at every SDK bump.
26. **No OS IME window.** The Windows IME windows do not draw over the game: players converted
    blind. While UI mode is on, `WM_IME_SETCONTEXT` reaches DefWindowProc with lParam 0 and the
    candidate list comes by `WM_IME_NOTIFY` (those never passed on). The composition goes into the field
    through the Editor (an edit op, invariant 25's drain), and the page hears of each change on
    `__ime` (`src/ImeCore.h`: the composition, its clauses, the candidate page and the anchor, the
    Editor's bounds in viewport CSS px) from that same drain, after the op it reports has run, so
    the page core draws the list unless the page opts out (`data-ml-ime="off"`, or a cancelled
    `magelight:ime`). The window thread only reads the IME and queues ops: it calls no Ultralight and
    no InteropCall, and its IME handlers throw nothing (the window proc's SEH guard turns the overlay
    off on an escaping exception). 2.0's `View::Unfocus` leaves a composition open, so the focus marker
    finishes it first (`ImeFinishComposition`) and the IME drops its copy (kImeCtlMsg 3, which closes
    its list too); a new place that takes View focus away does the same. Escape while composing is the
    IME's alone (`Ime::EscapeGuard`): never a UI-mode exit or a page key, the Escape the composition
    ended on included (Windows can end it while translating that key: `s_imeEndMsgTime`). Restoring an `ISC_SHOW*` bit brings back an OS window the player cannot see, under
    the drawn box. A number field takes no IME (as a browser): Ultralight reports one as Text, so
    `DrainEditableStates` asks the page (`EditState::kNumberFieldScript`) on a report of a single-line field
    in the UI-mode view, outside `s_viewsMutex` and only in a View that has had a window object (the
    script must not bring a View's first one, invariant 25); the answer also gives the VR keyboard its
    decimal keypad. `tools/ime-test` and `tools/ime-box-test` check it, on the fiber too; re-run them
    at every SDK bump.
27. **The page thread (`pageThread`, 1.7.0, flat only, on unless `false`).** With it on, Magelight's page thread
    (`PageThreadMain`) owns Ultralight from `Renderer::Create` on and is the render thread of invariants 2, 13, 16 and 22-26: every page
    part of the frame (`PageWorkBegin`, `MaterializeImages`, Update, the second sync, the prepaint, Render,
    `CollectView`, `TickMemoryReport`) runs there (`PageThreadFrame`) and nowhere else. By default (`pageGpu`
    `"async"`, 1.9.0) the page thread's driver is the async path's recorder, contract 4: the page thread makes no device or context call, of the device refusals below only the single-threaded one applies, the game thread replays its recorded frames at Present within `asyncBudgetMs` / `asyncBudgetMB`, and a page frame's views are shown once the frame it recorded has run, their SRVs looked up on the game thread every frame. With `"pageGpu": "deferred"`, or when async cannot be had (`forceCpu`, no usable `MagelightGPU.dll`, the async driver not made), `MagelightGPU.dll` gets a deferred context of the game's device instead (contract 3) and only the page thread calls it, and every refusal below applies; the game's immediate
    context is used on the game thread alone. At Present (`ThreadModeFrame`) it takes every page frame finished
    since the last Present and at once lets the next one start (`PageThread::Handoff`), so that frame records while
    the game thread runs the taken frames' command lists in order (none is ever dropped: each carries uploads later
    frames build on) with `PageThread::RunRecordedList`, whose `ExecuteCommandList(list, TRUE)` saves and restores
    the game's whole state (FALSE clears it, and the game's renderer rebinds only what it thinks changed:
    `deferred-test`'s state case), and flushes the immediate context after each part the driver split off at a flush
    (`MgGpu_TakeCommandList`, where the in-frame driver flushes) and between two page frames taken at one Present
    (in the frame a Present always parts them); a page frame that rendered nothing hands over no list. It then draws the newest frame's views that are still wanted. The game thread never waits for a page
    frame: no join, no wait on its frames, and no lock held across page script (the host runs none under
    `s_viewsMutex`, invariant 16). Its per-frame reads of the registry (the views still wanted, read before the Go,
    `PickCursorAt`, the gamepad batch of a view that already holds the pad) take `s_viewsMutex` with `try_to_lock` and
    keep the last reading while the page side holds it, and the writes it makes then (the page-cursor reset after UI
    mode) are left for the next `PageWorkBegin`; so is a page's settle that finds the registry busy
    (`s_pendingSettles`). A blocking lock
    off the page thread (a hook, a task, the window procedure, an API call) can wait for the page side's Ultralight
    or driver work under that lock (a page's load, a resize), never for page script. A page stuck in a script
    freezes every page, as they share the one page thread, but never the game (the stall watchdog names it); a view
    shown after that is not drawn, as the game thread draws only the views of the last frame the page thread
    finished. Input waits for the page thread in `QueueInput`'s queue, drained once a page frame: a move replaces a
    move of the same pointer source at its tail, and past the soft cap only releases and the focus markers still go
    in (`Input::QueueRule`, `tools/input-test`), so a long page frame never drops the exit's unfocus or a release.
    The locks the page work holds across Ultralight or driver calls (`s_viewsMutex`,
    `s_imagesMutex`) are `PageThread::OwnedMutex`es: built /EHsc, a fault the page thread's SEH guard catches runs
    no destructor, so the guard gives back what its thread still holds (`ReleasePageLocksAfterFault`) or the game's
    next lock hangs; a new lock held across such calls on the page side must be one too. A callback into a mod on the
    frame, bridge or v4 delivery paths goes through `CallMod` (`CxxThrowCore.h`): a C++ exception ends that call, not the
    overlay or the sink, and is logged from a filter while the stack that threw it is there; a new callback needs it too. A packet's
    `PresentedView`s hold SRV references of their own (with `pageGpu` async a texture id instead) and never `ul` (a View's
    reference count is Ultralight's); a recorded list keeps every resource it uses alive until it is released, so
    a View Ultralight frees meanwhile needs no retire queue (`tools/deferred-test`). Engine work at Present
    (`GameBookkeeping`, the overlay menu, the UI pass, the cursor quad) stays on the game thread. The mode is decided
    once: VR never asks for it (the setting is ignored there when `Magelight.json` is read); at render init
    (`StartPageThread`, `PageThread::Decide`) a single-threaded device, a refused deferred context, the engine's own device object
    behind a `d3d11.dll` or `dxgi.dll` that is not Windows' own (the shader's first bind on the deferred context faults
    in Windows' d3d11.dll under ENB; ENB's swapchain device is fine, so `SmoothMotionTakesEngineMode` keeps
    Smooth Motion off the engine's device there) or a failed thread turn it Off with a log line, and the next frame starts Ultralight as without the setting (on the fiber, or the
    game's stack with `ulFiberMB` 0). A thread that gets no renderer from Ultralight hands render init back the same way (`TakePageInitFailure`, the frame ends there so the next one reaches the fiber); after a fault, or once the thread runs, a failure turns the overlay off. The page thread holds a
    `GameTask::Scope` for its whole life, so its posts go through the pump as posts made inside Present do.
    **Main-menu pages (1.7.1):** only with the page thread, only while the Main Menu is open and only for a view a mod
    asked UI mode for there (or set with `SetViewMainMenu` or manifest `mainMenu`), the main thread's Present starts
    Ultralight ahead of the world (`PageThread::StartsAtMainMenu`; the page thread still owns it). The engine's own thread
    presents the first seconds of the main menu: those frames stay skipped, and a request before the main thread takes
    over is refused (`MainMenuAskOpens`, `s_mainPresenting`). A page thread refused after such a request ends UI mode
    and hides the carrier (FrameWork), since nothing would draw. Main-menu pages follow the same composite target as
    in-game pages (`ChooseCompositeTarget`, `SyncOverlayMenu`): the UI-pass carrier (or end-of-frame fallback behind a
    wrapper while closed) when UI-pass compositing is active, engine mode from the end-of-frame hook, else Present. A
    view that is not one neither loads nor shows until the
    first in-game frame (`s_viewsReleased`, `ViewShows`) and is not drawn or hit-tested over a return to the main menu.
    With the mode Off `ViewShows` is always true: nothing here changes VR or `"pageThread": false`. No world freeze at
    the main menu.
    **Loading-screen pages (1.10.0):** the engine presents loading screens from a thread of its own while the main thread
    loads; FrameWork skips such a frame (it never touches Ultralight) unless `PageThread::LoadingScreenDraws` lets it into
    `LoadingScreenFrame`: page thread on, `"loadingScreenPages"` not false, the Loading Menu open (`s_loadingMenuOpen`,
    MenuSink), a view set with `SetViewLoadingScreen` or manifest `loadingScreen` (`s_anyLoadingPage`), not engine mode,
    not an untrusted chain. That frame does the game thread's Direct3D part only: `TakeAll`, a `Go` (only while a
    loading-screen view is shown, so the page thread otherwise idles through a load as before), `RunPageFrames` (the
    replay, shared with ThreadModeFrame) and a draw at Present of the loading-screen views alone; no `GameBookkeeping`,
    game task, input, cursor, carrier or UI pass. The replay, the held packet (`s_heldPacket`, `s_asyncWaiting`), the
    async driver's drain and the immediate-context calls of both composites and of the UI pass (`UiPassCompositeImpl`)
    are under `s_presentMutex`, an OwnedMutex each takes with `try_to_lock` (the loser skips its draw; the game thread
    still lets the next page frame go), released by the SEH guards of `GuardedFrameWorkHere` and `UiPassComposite`
    after a fault (`TickImageProbe`, a debug probe, stays outside it). A new use of the immediate context, the async driver's replay side or
    the held packet at Present goes under it. The context is used there only inside the loading thread's own Present,
    where the engine's Loading Menu just drew on it from the same thread. A loading-screen view loads ahead of the world
    and starts Ultralight at the main menu as a main-menu page does, shows while the Loading Menu is open (`ViewShows`),
    and never counts as interactive there (no carrier); with `"loadingScreenPages"` false the flag changes nothing
    (`LoadingPage`). `tools/pagethread-test` checks the rules. With
    the setting off `FrameWork` is unchanged (the input queue's rule above applies in both modes). Today's single
    thread no longer serializes the page parts against the input sinks (`InputSink`, and `GamepadSink` on whichever
    thread the engine's input job runs), the window procedure, game tasks, Papyrus natives and API calls: state they
    share is atomic or under its mutex, and new shared state must be too. `tools/deferred-test`, `tools/pagethread-test`
    and `fiber-gc-test --thread` are its gates; re-run them, and the page-facing tools with `MG_PAGE_THREAD=1`, at
    every SDK bump.
28. **Low memory: prevent the throw, never survive it (1.8.0).** An allocation that fails inside Ultralight throws
    through closed-source frames, and the frame guard turns the overlay off for the session (`LogSehAndDisable`); never
    resume after one. Free commit is the room under the commit limit plus what the page files can still grow by
    (1.8.1, `PageFileGrowthNow`, asked only while the room alone is short of the guard's lift or of what an open
    asks, and never when a job object caps the game's commit; a file the registry says Windows manages gets at least
    the documented maximum; the reading never waits for its lock). Two questions are asked apart (1.8.1;
    `src/LowMemoryCore.h`), and mixing them back into one floor is the 1.8.0 bug that kept every page closed on a PC
    a few hundred MB from its limit:
    - **May this page open?** One reading against what that page needs (`CheckOpenNow`: a show when its page is
      built with no rebuild pending, else a load; the show grows with the view's pixels), with no hysteresis.
      `SetUIModeImpl` and `SwitchUIModeView` refuse a view not already on screen (`OnScreenLocked`) on it
      (`UIModeRefused` "low memory", ahead of a main-menu request). From that check until UI mode holds the view,
      `s_openingView` keeps `HibernateIdleViews` from releasing the page it judged.
    - **Should the host give memory back?** The guard (`s_lowMemory`, raised and lifted by `TickLowMemoryGuard` in
      `PageWorkBegin` before hibernation, below what loading the largest view needs, `s_guardFloorBytes`). While it
      is up no prepaint or new inspector runs, and `HibernateIdleViews` releases every hidden view whose page reached
      DOM ready, but for the view that last held UI mode (`s_lastUIModeView`: released, its next open would need a
      load). The released views that never hibernate load again hidden once the guard has been down a minute
      (doubled each time such a reload brought it back, `Guard::ReloadDue`). Once the guard has sampled, its floor is
      never under an open's need, so when an open is short the guard is up or comes up at its next sample.
    - **Loads come out of a budget.** A page's memory lands over the frames after its load starts, where a reading
      does not show it, so for `kLoadSettleMs` a load is still landing (`SpendLoad` in `LoadViewLocked`,
      `s_startedLoads`). `s_guardBudget` is the guard's last sample held to what should be left once those have
      landed: what the oldest was judged on, less the needs of all of them (`LowMemory::SettledFree`; never the
      reading less their needs, which counts what has landed twice and refused pages at session start).
      `MaterializeViews` starts a view a mod is showing when its own load fits, guard up or down, and a hidden view
      only with the guard down and the guard's floor left over (`JudgeLoad`), so views that load together do not all
      count the same room. `CheckOpenNow` holds its own reading to the same bound (`s_expectedFree`, until
      `s_settledAtMs`, so it ends when page frames stop). The guard lifts at twice its floor, where a background
      load of the largest view fits again, and the released views are sent back to load only once one fits.
    - **The video-memory guard (1.9.3, `"videoMemoryGuard"`).** The game thread samples DXGI's budget once a second
      (`SampleVideoMemory`, `IDXGIAdapter3::QueryVideoMemoryInfo`, an adapter call, never the device's or context's);
      `TickVideoMemoryGuard` raises `s_vramPressure` at the budget and lifts it at `kVideoLiftShare` of it
      (`LowMemory::VideoGuard`). While it is up hidden views are released and none loads or prepaints, as with the
      commit guard; it never refuses an open. Released views load again only once neither guard holds them
      (`TickReleasedReload`, `LowMemory::ReleasedMayReload`), each guard's own reload wait counted.
    Views already shown stay up, the views a UI mode that is on needs (`NeededByUIMode`) load and stay, and a shown
    view a rebuild released that frame loads (`s_rebuiltShown`; holding the rebuild would leave its scale out of step
    with its View). A switch refused for memory while the holder's view is hidden (a reclaim's withdrawn release)
    ends UI mode. `Navigate` and `ReloadView` replace a page in its own View and are not held: holding one stops a
    shown page's calls. A new path that creates a View or shows a page asks one of these questions. Windows' commit
    events (`CommitEventsNow`) are logged and never decided on: their thresholds are not documented. After render
    death nothing is released: on the GPU path every page target is made and freed by Ultralight or the driver, and
    calling either after the throw is the resume this rules out (the CPU path's host copies, `forceCpu` only, are
    left too).
29. **WebKit's context menu never runs.** Its default for a `contextmenu` over selected text in an editable field
    faults in a spelling lookup in Ultralight 2.0 (`MgWCore.dll +0x1D635DC`, 1.7.1 field log: the overlay off for the
    session), in any frame, for a right release, the Menu key, Shift+F10 or a page's own dispatch (one inside a page's
    script can end the process). `Input::kPointerGuardScript` cancels the default of every `contextmenu` in the page
    and in each frame, armed as the frame loads (a page's dispatch of one that is not cancelable is replaced by a
    cancelable copy), and hides that from the page (`defaultPrevented` reports only the page's own calls: libraries skip
    their own menu when it is set). Before each input that can open the menu (`Input::ArmsMenuGuard`: a right release,
    the Menu key, F10) and before its own release of a held right button, `DrainInputQueue` re-arms the guard in the
    page it goes to (`ArmMenuGuard`), which reaches the frames no load arms and, once the page reached DOM ready, a page
    with no script of its own (its window object, and the page core, come with that script). A new way input reaches a
    page that can open the menu needs the re-arm too. Not covered: a frame in a closed shadow root, and a page's own
    dispatch in a frame no load armed before the next such input.
    `tools/input-test`'s `contextmenu` section checks each case, and its `menufault` (no guard) and `armfault` (no
    re-arm) controls, each in a process of its own, must still fault: when an SDK bump stops them faulting, the guard
    may go.
30. **The keyboard follows the key view; UI mode stays the holder's** (1.9.0, `SetViewFocusSharing`,
    `src/FocusShareCore.h`). `KeyViewNow()` (`s_keyView`, else the UI-mode view) is the page that keys, typed text,
    the IME, View focus, text focus (`DrainEditableStates`), the VR keyboard's theme and the keyboard's Escape
    capture follow. The cursor, the pause, the gamepad (its keys are tagged `kKeySourcePad` and go to the holder's
    page, and the flat focus menu's Cancel reads the holder's capture), B/Y, the polled-key rule and the owner stay
    with `s_uiModeView`. Only `DrainInputQueue` writes `s_keyView` (and `s_keyHolder`, the holder it was shared
    under):
    - a left press inside a view moves it, before the press is fired (`FocusShare::OnPress`: back to the holder
      always, elsewhere only when the holder gives and that view takes);
    - `FocusShare::Settle` gives it back once the share no longer holds, checked every frame, input or not, and only
      under the holder it was shared under: a share under another holder is the marker's to end;
    - the focus marker clears it (UI mode starting, moving or ending, and a new View for the view that has it:
      `MaterializeView` re-runs the marker for that view only, since a new View has no focus; the holder's own new
      View is focused by the move that gives it back).

    A move releases the held modifiers and finishes the composition of the page that had the keyboard before its
    `Unfocus`, and `Focus`es the new page under `s_hostFocusCall` (never a keyboard raise: the press that follows
    focuses the field). Its `KeyFocusGained` / `KeyFocusLost` are emitted after the drain, outside every lock. A new
    reader of "the page the player types into" calls `KeyViewNow()`, never `s_uiModeView`. While the keyboard is
    shared no hotkey fires: the key may be going into another mod's field (invariant 15).
31. **The pointer goes to the view that takes it, and a content-mode view takes it only where its page says so**
    (1.9.2, `SetViewHitTest`, `src/HitTestCore.h`). `DrainInputQueue`'s `hitTest` reads the views containing the
    point under `s_viewsMutex`, topmost first, down to the first that is not asked (a rectangle view, or a page that
    has not reached DOM ready), then asks each content-mode page outside the lock (`PageHasElementAt`: a script, so
    invariant 16 applies, and a mod the page reaches can create, destroy or reorder views meanwhile: no `s_views`
    iterator is kept across it, and the view that answered is looked up again before it is used). A document the
    page reloads itself is not seen by the DOM-ready flag: `__mlHit` answers for it as a rectangle while it loads.
    Every other reader follows that answer and never asks a page itself:
    - the cursor's pick runs on the game thread, which cannot ask: it passes a content view whose last answer to
      the mouse was empty (`MlView::hitEmpty`, written by `hitTest` for the mouse source only and cleared at DOM
      ready), so it is as old as the last mouse message; the UI-mode view keeps its own cursor over its own empty
      part, since it still gets those moves;
    - press capture, hover and its leave, the keyboard's move (invariant 30), tooltips and the menu guard read
      the resolved target, so they need nothing;
    - on VR the laser decides, not `hitTest`: it asks the page of the panel its ray hits (`PresentedView::asksPage`,
      on Ultralight's thread with no lock held, at most once per moved hit, trigger edge or 200 ms) and goes on to
      the next quad (never past the view this hand holds a press on: the host keeps that press's moves there),
      and its messages name the view (`InputMsg::view`), which `DrainInputQueue` routes to while that view shows;
      a hand that points at no view any more queues `WM_MOUSELEAVE`, the leave a flat pointer's move to another
      view gives. `hitTest` treats every view as a rectangle while VR is live: a flat point cannot say which
      of two panels sharing a rectangle the ray is on.

    Where no view takes the pointer it goes to the UI-mode view with `inside` false, as outside every view (no
    keyboard move, no text-focus click). A new reader of "the view under the pointer" uses `hitTest`'s result or
    `hitEmpty`, never its own rectangle walk; a new way to ask a page goes through `PageHasElementAt`, outside the
    lock and only for a page that reached DOM ready. `tools/hittest-test` checks the rules, and
    `tools/input-test`'s `hittest` section the page function in Ultralight's WebKit.
32. **Pages read themselves aloud only while an assistive plugin listens** (1.10.0, `SetAccessibilityListener`,
    `src/A11yCore.h`, `src/A11yScript.h`). The page core's reader is installed in every page but adds no listener
    or observer until `'__a11y'` `"on"`: `SyncAccessibility` sends `"on"` / `"off"` to every view (the host's
    keyboard page and inspectors aside) when `Api4::AccessibilityWanted` changes, under its own mutex so the last
    call sends the last state, and a page core installed meanwhile starts in the state `s_a11yOn` held at install.
    The reader never subscribes to `'__uimode'`: a page that subscribes later relies on its replay. UI mode entering
    a view, and the sync turning on while a view holds it, send that view `"page"`. Its messages arrive on the
    reserved `'__a11y'` channel from inside page script (render thread): `OnPageA11y` checks the prefix, the size,
    that the text parses, that the view is shown and the rate gate, under `s_viewsMutex`, and
    `Api4::DeliverAccessibility` calls the listeners outside every lock, on each mod's callback thread, through
    `CallMod` and an SEH guard that removes a faulting listener. A password field's value never leaves the page.
    `tools/a11y-test` checks the rules and the reader, on the page fiber and the page thread too; re-run it at
    every SDK bump.
33. **The mod list opens only what opted in, and only as a hotkey would** (1.11.0, `src/MagelightLauncher.cpp`,
    `src/LauncherCore.h`). The toggle key opens the list (a view of the host's own mod, `views/launcher`) only with
    UI mode off, no dev page on the key and at least one listed view, through `DispatchViewAction`, so invariant 15
    holds for it. A view is listed only by its own manifest or its own plugin's `SetViewLauncherEntry`
    (`Api4::ListViewInLauncher`): never list a view by its hotkey or its mod, because a plugin that opens its page
    with its own bookkeeping must not find it opened behind its back. A pick queues the view behind the list
    (`kUIModeFlagQueue`) and releases the list, so the view's mod gets the `UIModeEntered` its hotkey would give it.
    A view listed with an `open` callback is never entered by the host: the list lets go, and the callback runs on
    the game thread from the host mod's `UIModeExited` (`Launcher::OnHostUIModeExited` ->
    `Api4::RunLauncherOpen`, outside every lock, through `CallMod` and an SEH guard that removes a faulting row).
    The page is shared by every listed mod: it gets cleaned
    titles, and a pick carries only the list's number and an index, so the page cannot name a view to open; it
    shows another mod's text with `textContent`, and its
    `'__launcher'` / `'__launch'` messages are acted on only from the list's own view and on the game thread.
    A script lists a view with `SetLauncherEntry`, under the script tier's own rule (`ScriptMayDrive`), and its
    `open` is a ModEvent. The list's chords (`Magelight.json` `launcher.vrChord` / `padChord`, none by default, both
    halves required) end in `Launcher::Toggle`, which opens the list only with UI mode off and closes only the
    list: the VR one rides `VR::BindHostChord` (the bindings' key 0), the pad one is read in `GamepadSink`, which
    keeps the chord's button from the game from that press to its release. Over the main menu the list is a
    main-menu page and shows only views that are (`LauncherCore.h` `ListedHere`), since nothing else opens there.
    `tools/launcher-test` checks the rules.
