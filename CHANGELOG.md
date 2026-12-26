# Magelight UI — changelog

Versions are `MAJOR.MINOR.PATCH`. The C++ ABI is **append-only**: a field is
only ever added to the end of a struct, never reordered or retyped, so a
plugin built against an older header keeps working against a newer host. Gate
any call added after your minimum on `hostVersionNumber >= PACKED` (packed =
`MAJOR*10000 + MINOR*100 + PATCH`), or ask `QueryCapability("name")`.

The **"added in"** column is the version to put in `minHost` (manifest) /
`minHostVersion` (C++ `RegisterMod`) if your mod needs that feature.

## API feature history

| Added | Gate | Feature |
|---|---|---|
| 1.12.1 | 11201 | *magelight.replayLatest(channel, on)* for state updates, bounded pre-mount replay and independent file replies |
| 1.12.0 | 11200 | Reading files: a manifest's `"readFolders"` names folders inside Data that its pages list and read with `magelight.files` (`list`, `stat`, `read` as text or base64; promises; read-only, 8 MB a read, 4096 entries a listing); `Magelight.json` `"readFolders"` (`false`, or `{ "deny": [modId] }`); `QueryCapability("readFolders")`; SDK `host.files` and the mock's `files` |
| 1.11.1 | 11101 | Main-menu pages draw in the game's UI pass (`MagelightOverlay` / end-of-frame fallback) behind swapchain wrappers, Streamline and upscalers instead of bypassing to `Present` |
| 1.11.0 | 11100 | The mod list: a manifest view's `"launcher"` (`true`, or `{ "title", "icon" }`) lists it in a page of the host's own that the toggle key opens while no page holds UI mode; a pick opens the view as its hotkey would; `Magelight.json` `"launcher"` (`enabled`, `hide`); `QueryCapability("launcher")` (0 when the list is off or nothing opens it). `SetViewLauncherEntry(view, desc)` lists a view a plugin created, opened by the host or by the plugin's own `open` callback; Papyrus `SetLauncherEntry` / `ClearLauncherEntry` and the `Magelight_LauncherOpen` ModEvent do the same for a script. `Magelight.json` `launcher.vrChord` / `launcher.padChord` open the list from a VR controller or a gamepad; over the main menu the list shows main-menu pages. A manifest whose `modId` is `Magelight`, the host's own, is refused |
| 1.10.1 | — | `ModHandle` and `ViewHandle` in `MagelightUI_API.h`: other names for `ModId` and `ViewId` (the header only: no `minHost` needed) |
| 1.10.1 | 11001 | A manifest's views join the mod of a DLL that registered its slug before Magelight read the manifests (a DLL whose name sorts before `Magelight.dll`); before, the manifest was refused |
| 1.10.0 | 11000 | Loading-screen pages: `SetViewLoadingScreen(view, on)` lets a view draw while the game's loading screen is up (opt-in per view, off by default), manifest `"loadingScreen"`, `QueryCapability("loadingScreen")` (flat, page thread); `Magelight.json` `"loadingScreenPages": false` turns it off |
| 1.10.0 | 11000 | Screen readers: `SetAccessibilityListener(mod, fn, user)` hears what a screen reader would say about every mod's shown pages (focus, active items, states, edits, live regions, dialogs, the page on UI-mode entry), read by the page core while a listener exists; page `window.magelight.a11y.announce(text, { assertive })` and `data-ml-a11y="off"`; `QueryCapability("a11y")` |
| 1.10.0 | 11000 | `GetUIModeView()`: the view that holds UI mode, any mod's (0 when none); `QueryCapability("uiModeView")` |
| 1.10.0 | — | `SetViewHibernate` / manifest `hibernateMs` also release a view that was never shown, its budget counted from its page's DOM ready; the first show loads the page again (a second `ViewDomReady`); not a prepaint view; `Magelight.json` `hibernateNeverShown` |
| 1.9.3 | 10903 | Manifest `"hiddenTimers": "full"`: a view's repeating timers keep their rate while it is hidden (hidden pages' timers are throttled by default from 1.9.3) |
| 1.9.2 | 10902 | `AddPageRoot(mod, folder)`: a folder inside the game's Data folder that the mod's pages read from, for pages kept outside `Data\Magelight` that share files above their own folder (a page set laid out for another UI host); `QueryCapability("pageRoot")` |
| 1.9.2 | 10902 | Content hit testing: a view takes the pointer only where its page has an element, so the empty parts of a fullscreen view let it through to the view below: `SetViewHitTest` with `kHitTestRect` / `kHitTestContent`, manifest `"hitTest"`, the page's `'__hittest'` message, `QueryCapability("hitTest")` |
| 1.9.0 | 10900 | The keyboard shared on a click while one view holds UI mode: `SetViewFocusSharing` with `kFocusShareGive` / `kFocusShareTake`, the `KeyFocusGained` / `KeyFocusLost` events, manifest `"shareFocus"` / `"acceptFocus"`, `QueryCapability("focusShare")` |
| 1.8.1 | — | Low memory: `UIModeRefused` `low memory` only when one reading is short of what that view's page needs (to show a built page, else to load it), no longer for as long as the guard is up; a view shown without UI mode loads when its load fits, guard up or not; hidden loads also wait while they would bring free commit under the guard's floor; the view that last held UI mode is not released; `lowMemoryFloorMB` is what a 1920x1080 page needs to load, default 320 |
| 1.8.0 | 10800 | Other plugins' key reads a page lets through while it holds UI mode: `kUIModeFlagPassPolledKeys` on `RequestUIMode`, `SetViewPolledKeys` (named DLLs, named keys, or both), manifest `"polledKeys"`, `QueryCapability("polledKeys")` |
| 1.8.0 | — | The low-memory guard: while Windows is nearly out of memory, `UIModeRefused` with the detail `low memory` for a view not already on screen, first loads and wakes wait, hidden views are released whether or not they hibernate (`ViewReloaded` on the next load of one that never does); `Magelight.json` `lowMemoryFloorMB` |
| 1.7.1 | 10701 | UI mode asked at the main menu opens the page there; `SetViewMainMenu`, manifest `"mainMenu"`, `QueryCapability("mainMenu")` (flat, page thread); `UIModeRefused` detail `view does not show here` |
| 1.7.0 | 10700 | `QueryCapability("pagethread")`, `capabilities.pageThread`: whether render-thread callbacks run on Magelight's page thread (`Magelight.json` `"pageThread"`, flat only) |
| 1.6.1 | 10601 | `VRPlacementDesc::flags` with `kVRPlacementAtGaze` and manifest `vr.atGaze`: a view placed where the player is looking, pitch included; `QueryCapability("vrGaze")` |
| 1.6.0 | 10600 | The gamepad layer: `SetViewGamepad` / `GetViewGamepadState`, manifest `"gamepad"`, page `window.magelight.gamepad`; a `keys` style (A Enter, B Escape, d-pad and stick the arrows) and a `navigation` style (actions, focus scopes, prompts, an optional stick cursor); flat only; `QueryCapability("gamepad")`, `capabilities.gamepad` |
| 1.5.0 | 10500 | Key events as in a browser: `KeyboardEvent.code`, a `key` from the player's layout and `location`, on flat and in VR; Alt, F10 and Alt+key reach the page; `QueryCapability("keyboardcode")`, `capabilities.keyboardCode` |
| 1.5.0 | 10500 | Mouse buttons 4 and 5 as back / forward with `auxclick` (never `click` or `dblclick`); no middle-click autoscroll; `QueryCapability("auxbuttons")`, `capabilities.auxButtons` |
| 1.5.0 | 10500 | Hidden pages pause: `document.visibilityState` / `visibilitychange` follow `ShowView`, `requestAnimationFrame` and CSS animations stop while hidden, `resize` / `scroll` / `matchMedia` / observer callbacks wait for the next show or prepaint; timers, messages and `InteropCall` keep running; `QueryCapability("pagevisibility")`, `capabilities.pageVisibility` |
| 1.5.0 | 10500 | Script errors reported: an exception `InvokeJS`, Papyrus `Eval` or an `InteropCall` handler leaves uncaught is a level-2 `ConsoleMessage` event with its stack, a log line and the devMode banner; an `Error` in the console reads as its message and stack; `QueryCapability("scripterrors")`, `capabilities.scriptErrors` |
| 1.5.0 | 10500 | The IME candidate list drawn in the page: `--ml-ime-*` variables, `data-ml-ime="off"`, a cancelable `magelight:ime` event carrying the whole state; `QueryCapability("imecandidates")`, `capabilities.imeCandidates` (flat only); `QueryCapability("ime")` is 0 in VR |
| 1.5.0 | 10500 | The VR keyboard follows the focused field: `inputmode` layouts, `enterkeyhint`, the Undo / Redo / Select all / Cut / Copy / Paste bar; fields in iframes and `contenteditable` regions count; VR text arrives as `beforeinput` / `input` edits; window focus only while a page holds UI mode |
| 1.5.0 | 10500 | Papyrus `LogMemoryUsage()` and `Magelight.json` `memoryLogMinutes`: Ultralight's memory figures in `Magelight.log` |
| 1.5.0 | 10500 | A `Navigate` or `ReloadView` that replaces nothing (a fragment change, a page that fails to load) keeps the page and its calls flowing; a woken or rebuilt view loads its last `Navigate`'s URL; an older host keeps later calls to the view queued |
| 1.2.0 | 10200 | `title` tooltips: the host passes the title under the pointer to the page core, which draws it (400 ms, below the cursor); `data-ml-tooltip="off"` or a cancelled `magelight:tooltip` event opts out, `--ml-tooltip-bg/-fg/-border/-font` style it; `capabilities.tooltips` |
| 1.1.0 | 10100 | `CancelUIModeRequest(mod)` — withdraw your UI-mode entry the host has not run yet (and your queued requests), with no `UIModeEntered` or `UIModeRefused` for it; `kUIModeFlagReclaim` on `RequestUIMode` — withdraw your own release that has not run and keep the mode; `QueryCapability("uimodecancel")` |
| 1.1.0 | 10100 | `magelight.hostTheme`: a part with a bad value is refused alone (the other still applies), and `reply: true` answers on the `__hostthemeresult` channel; `QueryCapability("hostthemereply")` |
| 1.0.0 | 10000 | No new API: 0.31.11's host under a stable version. Every gate above holds (10000 is above each packed number), and the npm packages follow at 1.0.0 |
| 0.31.11 | 3111 | `SetViewPrepaint(view, on)` — paint a hidden view once about 1.5 s after its DOM ready (again after a reload or resize), so its first show composites a finished page; page `magelight.send('__prepaint', '1')`; manifest `"prepaint"`; never in VR; `QueryCapability("prepaint")` |
| 0.31.9 | 3109 | `SetViewKeyboardTheme(view, theme)` with `KeyboardTheme` — Magelight's own VR keyboard in a view's colours while it holds UI mode (eight required colours, five filled in, text under 3:1 refused); page `magelight.hostTheme({ v: 1, keyboard, cursor })` sets the keyboard theme and the cursor tint; `QueryCapability("keyboardtheme")` |
| 0.31.7 | 3107 | `RebuildViewAtScale(view, scale)` — change a loaded page's device scale by releasing its View and loading the page again in a new one created at that scale (the page reloads; `ViewReloaded` follows); `QueryCapability("rebuildscale")` |
| 0.31.5 | 3105 | The network policy is a Content-Security-Policy written into every page: loopback = `localhost` / `127.0.0.1` over `http(s)` and `ws(s)` only (`[::1]` and other `127.x` no longer reach), a page cannot `fetch()` its own files, and a view shows only its own HTML files; `QueryCapability("csp")` |
| 0.31.1 | 3101 | `SetViewCursorTint(view, tint)` with `CursorTint` — the host's drawn cursor (arrow, hover glow, I-beam) and the VR laser dot in your colours over a view; `QueryCapability("cursortint")` |
| 0.31.0 | 3100 | `SetViewFreezeWorld(view, freeze)` — the game skips its 3D world render behind a paused page (flat only); Papyrus `SetFreezeWorld`; `QueryCapability("freezeworld")` |
| 0.31.0 | 3100 | Page console lines in `Magelight.log` are opt-in (`Magelight.json` `consoleLog`); `QueryCapability("consolelog")` says what the log records (0-3); the `ConsoleMessage` event is unchanged |
| 0.31.0 | 3100 | Staggered first page loads (`Magelight.json` `loadStagger`, `loadBudgetMs`; `QueryCapability("loadstagger")`); `SetViewLoadOnShow(view, onShow)` and manifest `loadOnShow` — no page load until the view is first shown; `QueryCapability("loadonshow")` (not in every unreleased 0.31.0 build: gate on 3101 or the capability) |
| 0.31.0 | 3100 | Per-view cursors: `SetViewCursor(view, desc)` with `CursorDesc`, manifest `cursor` (per view and mod-wide), Papyrus `SetCursor` / `ClearCursor`; CSS `cursor: none` hides the host cursor over a page on flat; `Magelight.json` `cursorForce`, `modCursors`; `QueryCapability("cursor")` (not in every unreleased 0.31.0 build: gate on 3101 or the capability) |
| 0.30.1 | 3001 | `PostGameTask(fn, user)` — post game-thread work from any thread; from a callback inside a frame it never waits on SKSE's task lock |
| 0.30.0 | 3000 | `NetworkPolicy::FileOnly` (the new default), manifest `"network": "file" \| "loopback"`, Papyrus `SetNetworkPolicy(modId, policy)`; the Papyrus tier acts only on script-owned mods |
| 0.29.0 | 2900 | `PlayUISound(view, name)`, `SetViewSounds(view, open, close)`; page `magelight.sound()` / `__sound`, `data-ml-sound` markup, manifest `sounds`, Papyrus `PlaySound`; `QueryCapability("sound")` |
| 0.28.2 | 2802 | `SetNetworkPolicy(mod, policy)` — per-mod escape from the file + loopback sandbox; `QueryCapability("networkpolicy")` |
| 0.28.0 | 2800 | `SetEscapeCapture`, `ShowInspector` / `IsInspectorVisible`, `SetViewOrder` / `GetViewOrder`, `SetScrollStep`; loopback `http(s)` allowed; capabilities `escapecapture` `loopback` `vieworder` `scrollstep` |
| 0.27.0 | — | Native IME (CJK composition) on flat; `QueryCapability("ime")` |
| 0.26.11 | 2611 | `RequestUIMode` on the holding view retargets `kUIModeFlagPause` in place |
| 0.26.9 | 2609 | `SetViewScale(view, scale)`; `ViewDesc::uiScale` is the real Ultralight device scale and round-trips through `GetViewInfo` |
| 0.26.8 | 2608 | `FindView(mod, name, &id)` — resolve a view name to its id from C++ (the Papyrus tier already had it) |
| 0.26.8 | — | Manifest robustness (a mistyped scalar warns instead of throwing); capability list single-sourced |
| 0.26.6 | 2606 | `kUIModeFlagNoTextEntry` (a page with no text field asks the host not to raise the engine text-entry gate — on Skyrim VR that gate summons OpenComposite's keyboard) |
| 0.26.4 | — | Host pinning: a page reads only its own `Data/Magelight/<Mod>/` folder and the runtime dir (removed in 0.31.5: `file:` reads never reached the hook, so it never held; pages read the union of page roots) |
| 0.26.3 | — | OpenComposite (OCU) detected and render-model tip-aim skipped there (its stub pops a dialog) |
| 0.26.0 | 2600 | `SetVRButtonListener` — raw controller button edges for press-to-bind chord UIs |
| 0.21.0 | 2100 | `BindVRHotkeyCallback` — a VR controller chord that calls YOU instead of running a built-in action |
| 0.18.0 | 1800 | VR presenter: `SetViewVRPlacement` / `GetViewVRPlacement` / `RecenterVRView` / `BindVRHotkey`, `VRPlacementDesc`, manifest `vr`/`vrHotkey` |
| 0.16.0 | 1600 | `SetViewCutout` (compositor cutout), `SetViewHibernate` (release a hidden view's texture); Papyrus `SetCutout`, `SetHibernate` |
| 0.15.0 | — | `window.magelight` page bridge installed on every page; SDK (`@magelight/sdk`, `@magelight/react`, vite plugin, `create-magelight-view`) |
| 0.14.0 | 1400 | `EvalJS` — run script and read the result / catch the exception back; Papyrus `EvalAsync` |
| 0.13.0 | 1300 | Papyrus tier (`Magelight.psc`: `RegisterMod`, `CreateView`, `FindView`, `ShowView`, `RequestUIMode`, `Call`, `Eval`, `BindHotkey`, `RegisterListener` and the rest); the version gate page |
| 0.12.0 | — | `BindHotkey` registry; manifest `hotkey` |
| 0.11.0 | — | Sessions / manifest docs |
| 0.10.0 | — | API v4 (`MagelightApi4`): per-mod registration, texture images, UI mode, events |

## 1.12.6 - Unreleased

- **VR on OpenComposite: the laser points where the controller points.** Under OpenComposite Unleashed the laser
  took a fixed -35 degree tilt from the controller's grip, since OpenComposite does not serve the controller models
  Magelight takes the aim from on SteamVR, and on Quest controllers it pointed well above the hand. It now points
  with the aim pose OpenComposite publishes for UI hosts (`OC_AIM_POSES`, the one PrismaUI and OCU's own lasers use),
  OCU's laser calibration included. A hand OpenComposite gives no usable pose for keeps the fixed tilt
  (`vr.aimPitchDeg`); `vr.aimUseTip: false` forces it. `Magelight.log` names each hand's aim: `hand 0 aim =
  OpenComposite aim pose`. SteamVR is unchanged.
- Offline gate: `tools/ocaim-test` (`src/OcAimCore.h`: the layout against OCU's struct, and the checks a pose passes
  first: marked valid, finite, a rotation, within 0.5 m of the controller).
- **VR: a closing page no longer keeps the game's cursor up for 1.5 s.** A page closed with a controller button
  pressed keeps the focus menu and the suspended controls until that button is up (the controls hold). It took a
  button as down while either the VR runtime's reading of the controllers or the game's own button events said so.
  Under OpenComposite Unleashed the game reported the trigger's release only once the paused focus menu had closed,
  and the hold kept that menu open until it saw the release, so every hold ran to its 1.5 s limit, a click that
  closes on the trigger's release included. The hold now goes by the runtime's reading, taken every frame: a
  button from the game's events counts only until the runtime has read the controllers since its press (a B that
  closes a page can exit first), then only while the runtime reads it down too (`src/HeldButtonsCore.h`, offline
  gate `tools/heldbuttons-test`). The game's quill also stays hidden while a hold waits: it showed for the hold's
  length after a B/Y close, since the hold keeps the game's Cursor Menu open after the page has gone.
- VR: the controls hold's log lines name its buttons. `controls held off until the controller buttons are
  released (runtime: ...; engine: ...)` lists them by half (`runtime`: left and right controller; `engine`: the
  game's primary and secondary hand), and a hold the time limit ends first logs which of them never read as
  released and what was down then (`controls hold still waiting at its time limit for ...`).

## 1.12.5 - 2026-12-16

The first release since 1.11.0. It also carries the 1.11.1 to 1.12.4 entries below, which were not released
on their own; a host at 1.12.5 passes every gate they list.

- Slow button presses and releases now report the receiving view ID, whether the
  pointer was captured, and time inside and outside Ultralight's `FireMouseEvent`.
  The page thread batches these measurements with its existing two-second report.

## 1.12.4 - Unreleased

- The page thread breaks down slow input by event type, hit testing, editing and tooltips.
  Reports count consecutive moves already merged by the queue. Pointer routing is unchanged.
- Async replay reports peak drain time, queue depth before replay and the slowest operation,
  including its name, upload bytes and draw command count. The replay budget is unchanged.

## 1.12.3 - Unreleased

- The staggered loader reserves up to three slots for hidden pages awaiting DOM ready. A slot
  expires after two seconds so a missing callback cannot hold up the queue indefinitely.
  Opening a page still bypasses the queue. Large batches may take longer to finish.
- The page thread reports the slowest setup, load, lifecycle, input, bridge and image work
  together for the frame with the highest pre-update cost in each interval above 8 ms.
- Prepaint timing and behavior are unchanged.

## 1.12.2 - Unreleased

- After the first second of staggered loading, Skyrim starts at most two hidden pages per frame.
  Large batches can take longer to reach DOM ready. Showing a page still skips the queue.
- The log breaks down the slowest page frame in each two-second interval if it exceeds 16.67 ms.
- Process-wide first-chance exceptions get one entry per captured stack. Application-defined
  codes appear as warnings. Stall reports include the gap and group stack details by thread.

## 1.12.1 - Unreleased

- Skyrim passes messages to JavaScript as strings. Large file replies avoid generating and evaluating a script.
- File responses have their own queue for each document. They survive an ordinary message burst and expire with
  the document. A full request or reply budget rejects the request with `busy`.
- The page core and SDK mock retain up to 256 messages or 4 MiB of UTF-16 channel and payload text per document
  before subscription. Use `magelight.replayLatest('stats')` for state that supersedes older updates.
- After the caller detaches a texture image, unregistering it retires its GPU resources and preserves the URL.
  Hidden prepaints wait while the async recorder is full.
- Developer mode logs stage percentiles, packet age, UI-pass cost and the slowest async replay operation.
  The existing async backlog reading now follows replay.

## 1.12.0 - Unreleased

### What players notice

- **Index controllers: the grip is a squeeze.** Resting your fingers on an Index controller's handle no longer
  counts as the grip, so a page is no longer grabbed or recentred when you only shift your hand, and a grip chord
  needs a real squeeze. With bindings that put the grip's pull on its axis (VRIK's Index bindings do), Magelight
  read that finger-contact value as the grip. Other controllers are unchanged. `Magelight.json`
  `"vr": { "gripAxis": true }` brings the old reading back, `false` ignores the axis on every controller, and
  `Magelight.log` says which each hand uses (`controller type`).
- **Mods that read files.** A page-only mod can now read files from folders its manifest names, without a program of
  its own running beside the game. `Magelight.log` names each folder a mod reads at load.
  `Magelight.json` `"readFolders": false` turns this off for every mod, `"readFolders": { "deny": ["ModId"] }` for
  the mods named.

### For mod authors

- **Manifest `"readFolders"`**: folders inside `Data` the mod's pages may read, e.g.
  `["SKSE/Plugins/MyTool/data"]`. Pages call `magelight.files.list(path)`, `.stat(path)` and
  `.read(path, { as: 'text' | 'base64' })`, each a promise; a refusal rejects with an `Error` whose `code` says why.
  Read-only; paths stay inside the named folders (no `..`, drives, streams or device names, and no folder link
  below a named folder); `Data` itself, `SKSE` and `SKSE/Plugins` are too wide to name; 8 MB a read, 4096 entries
  a listing, 16 requests waiting per view; the reads run on a thread of their own. On the Cyberpunk host
  `magelight.files` rejects `unavailable`; a host older than 1.12.0 has no `magelight.files` at all. SDK: `host.files`, the `FilesHelper` / `FileEntry` / `FileStat` types, and
  `installMock({ files })`. See `docs/MANIFEST.md`, "Reading files".
- Offline gate: `tools/readfolder-test` (`src/ReadFolderCore.h`: the path rules, which folder a request reads, the
  deny list, base64); `tools/pagecore-test` checks the `files` part.

## 1.11.1 - Unreleased

### What players notice

- **Pages open on setups that load SKSE plugins on a thread of their own.** Magelight starts its pages only on the
  game's main thread, which it took to be the thread SKSE loaded it on. Where a plugin loader runs on a short-lived
  thread instead, no page ever opened: every view was refused with `renderer not initialised yet (world not ready)`.
  Magelight now asks the game which thread is its main one, and moves to it when the engine and the game window both
  name the same thread. `Magelight.log` names the threads when they differ, and says so when in-game frames never
  reach the main thread.
- **The log names the toggle key you set.** `Magelight.log` said `Page Up toggles UI mode` whatever `toggleKey` held,
  so a working rebind looked as if it had been ignored. It now says `toggle key F6 (scancode 64)` once
  `Magelight.json` has been read, or the default when there is no file.
- **The cursor keeps its speed over a page that shares the mouse with a game menu.** Over a page that sits on a game
  menu (a RaceMenu interface, for one), the cursor Magelight draws got faster every time the page handed the mouse
  to that menu and took it back, until it was too fast to use. It now moves at the same speed every time: the
  game's own, which Magelight also learns while you move the cursor in the game's menus, so such a page no longer
  starts with a slow cursor once you have used one.
- **`Magelight.json` `"cursorScale"`** sets that speed yourself (0.1 to 10, larger is faster; `0`, the default,
  uses the learned one). It applies while Magelight moves the cursor itself, which the log reports as
  `MenuCursor stalled under mouse input`.
- **Typing with an IME no longer leaves parts of a page deaf to the mouse.** After a composition (Chinese, Japanese
  or Korean input), layers a page had marked click-through caught the mouse and blocked whatever lay under them:
  no hover, click or wheel there until the page reloaded. Each composition left one more style sheet behind that
  forced `pointer-events: auto` on every element. Found and fixed by simonlsp.

### How it works

- The learned cursor scale took the distance the game's cursor travelled while no page held the mouse as one mouse
  event's movement, which hit the 10x cap and was blended in at every return to UI mode (1.00, 2.35, 3.50, 4.47
  ...). The host now follows the game's cursor in the game's own menus too, and learns there. The first movement
  after a page takes the mouse or gives it back is no sample, and neither is one outside 0.1 to 10 pixels per
  count, one that ended on the picture's border, or one with an axis the edge held still. A takeover stands when
  the mouse changes hands with the game's cursor still stopped. The rule is `src/CursorScaleCore.h`, with
  `tools/cursorscale-test`.

### Fixed

- **Main-menu pages now show on render pipelines that draw the game's UI on a target of their own (Theo's Render Pipeline).** Main-menu pages were drawn at `Present`, after the game's UI pass, and such a pipeline discards what is drawn there: a main-menu page stayed invisible while every in-game page showed. Main-menu pages now draw as in-game pages do: in the game's UI pass (the `MagelightOverlay` carrier, or the end-of-frame fallback behind a wrapper) wherever in-game pages draw there, and at `Present` on a plain swapchain. If the page thread is refused at the main menu, the carrier is hidden when UI mode ends. Contributed by heathbrownkeyworks.

## 1.11.0 - 2026-12-05

### What players notice

- **One list for mod pages.** A mod can now put its page in a list instead of taking a key for it. Press the Magelight
  key (PageUp unless you changed `toggleKey`) while no page is open: the list comes up as a grid of cards, each with
  the mod's icon or a drawn letter. The arrow keys or the mouse choose a mod, Enter or a click opens its page, typing
  searches, Escape closes. A gamepad works in the open list. The
  list shows only pages whose mods asked to be in it, so with none installed the key does what it did before.
  `Magelight.json` `"launcher": { "enabled": false }` turns the list off and `"hide": ["ModId/viewName"]` leaves
  rows out.
- **The list without a keyboard.** From a VR controller or a gamepad nothing opens the list until you give it a
  chord in `Magelight.json`: one control held and one pressed, for example
  `"launcher": { "vrChord": { "modifier": "grip", "button": "a" } }` for a VR controller or
  `"launcher": { "padChord": { "modifier": "leftShoulder", "button": "start" } }` for a gamepad. The VR chord also
  closes the list; on a gamepad B does. `docs/TROUBLESHOOTING.md` lists the names.
- **The list at the main menu.** The key also opens the list over the main menu, with the pages that work there.

### For mod authors

- **Manifest `"launcher"`** on a view: `true`, or `{ "title": "...", "icon": "icon.png" }`. The view gets a row in the
  host's mod list and `hotkey` becomes optional. A pick opens the view as its hotkey would (same `__uimode`, same
  `UIModeEntered`, paused with `hotkeyPause`), so the page needs no change. A `hud` or click-through view cannot be
  listed. A mod that relies on the list alone must set `"minHost": "1.11.0"`: an older host ignores the key. See
  `docs/MANIFEST.md`, "The mod list".
- **`SetViewLauncherEntry(view, desc)`** (v4, gate 11100) lists a view your plugin created: a title, an icon, and
  either the host opens the view as a `BindHotkey` toggle would (`kLauncherFlagPause` pauses), or it calls your
  `open` callback on the game thread once the list has closed and you open your page your own way. `nullptr` removes
  the row. See `docs/CPP.md`, "The mod list".
- **Papyrus `SetLauncherEntry(view, title, iconPath, pauseGame, openEvent)`** and `ClearLauncherEntry(view)` list a
  view a script drives (guard with `GetVersion() >= 11100`). With `openEvent` the host only closes the list and
  sends the ModEvent `Magelight_LauncherOpen` (`strArg` the modId, `numArg` the view), and the script opens the view
  its own way. See `docs/PAPYRUS.md`.
- **Over the main menu** the list shows only views that are main-menu pages (`"mainMenu": true`, `SetViewMainMenu`).
- `QueryCapability("launcher")` is 1 with the toggle key off when the player set a chord this runtime reads.
- **Cyberpunk.** MagelightCP reads the manifest's `"launcher"` too and has the same list, on a key of its own
  (`cyberpunk/CHANGELOG.md`).
- **One page core for every host.** The script the host installs in each page moved out of `Magelight.cpp` into
  `src/PageCoreScript.h` (with `src/ImeScript.h` and `src/TooltipScript.h`), and MagelightCP builds its pages' core
  with the same function. Nothing a page sees changes: the script each host installs is byte for byte what it was.
  `tools/pagecore-test` checks what goes in for each host; `tools/ime-box-test` no longer needs node.
- A message from the host reaches `window.<channel>` before `magelight.on(channel)`, so a channel named after a
  global function never reaches a subscriber, a listener's own name included (the host installs `window.<name>` for
  each): `docs/SDK.md` now says so.
- Offline gate: `tools/launcher-test` (`src/LauncherCore.h`: a title's cleaning and limit, the hide list, the icon
  kinds, the order, the page's message and its pick, the chord names and rule, the main-menu rule).

## 1.10.1 - Unreleased

### What players notice

- **Pages get normal typing when the game holds the keyboard exclusively.** Skyrim asks for the keyboard exclusively for
  whatever window is active while it starts. On PCs where that succeeds Windows sends the game's window no keys, so a
  page got none until an alt-tab, or (from 1.7.0) only what the key fallback passed on. Magelight now turns the window's
  key messages on while a page has the keyboard, and off again after it. `Magelight.log`: `the game holds the keyboard
  exclusively`. Flat only. `"keyMessages": false` in `Magelight.json` turns it off.
- **Held keys repeat when the game's window gets no keys.** On some PCs, and with SimpleIME, Magelight passes keys to
  the page itself (`Magelight.log`: `reached DirectInput but not the window - passed on`). A key held down there acted
  once, so Backspace had to be tapped for every letter. It now repeats at the player's Windows keyboard delay and rate;
  Escape, the modifiers and the lock keys do not. Flat only: VR already did. While SimpleIME types into a field
  (Japanese, Chinese or Korean, or once it has typed there) its text repeats by itself, and Backspace, the arrows and
  the other keys still do not: during a composition they would go on into the text around it.

### For mod authors

- **A DLL that registers before Magelight reads the manifests adopts its manifest mod.** SKSE sends `kDataLoaded`
  in load order, by DLL file name, so a plugin whose name sorts before `Magelight.dll` could register its slug
  before Magelight read `Data/Magelight/<modId>/manifest.json`. The manifest was then refused ("modId already
  registered by a DLL") and its views were never created, so `FindView` found nothing. The manifest's views now join
  the plugin's mod when Magelight reads the folder. They exist only after Magelight's own `kDataLoaded`: find them
  on their `ViewDomReady` or later. The mod keeps the plugin's session, and its name and version when it gave them; a
  network policy the plugin set first stands over the manifest's `network`, and an error in one of the manifest's
  views reaches the plugin's `onLog` too. Gate on `hostVersionNumber >= 11001`. See "What happens at runtime" in
  `docs/MANIFEST.md`.
- **`ModHandle` and `ViewHandle`.** `ModId`, the number `RegisterMod` returns, differs from `modId`, the mod's name,
  only by a capital letter. The header now also names the two handle types `ModHandle` and `ViewHandle`. They are
  the same types (`using`), so nothing changes for a built plugin and `ModId` and `ViewId` stay. Code that uses the new
  names needs the 1.10.1 header to compile, and runs on any host, 1.10.0 and older included.

## 1.10.0 - Unreleased

### What players notice

- **Loading screens: nothing changes unless a mod asks for it.** No page draws on them. A mod can now make
  one of its views a loading-screen page, which then draws over the loading screen the game draws (its art and 3D
  model stay), so the loading screen can show what the mod puts there (the character, the date, the quest objective).
  Flat with the page thread only (the default). `Magelight.json` `"loadingScreenPages": false` keeps every page off
  loading screens.
- **Controls come back after a scene that starts while a page is open.** The game keeps copies of the player's
  controls and writes them back later: the free camera (which OStim turns on for its scenes) copies them when it
  starts and restores them when it ends, and sitting down or a crafting menu does the same. A copy made while a page
  held the controls had them off, so after the page closed and the scene ended, moving, looking and the rest stayed
  off. Closing a page now also turns its controls on in the game's shared copy when that copy was made while the
  page was open, and once a free camera that started during a page has ended, Magelight turns back on the controls
  its copy had off only because of the page. A free camera that ends while a page is open no longer lets the player
  move under the page either. The free camera parts are flat only; VR has no free camera.

- **Pages can be read by a screen reader.** With an assistive plugin that speaks through NVDA or another screen
  reader, every Magelight page can be heard: the control that has focus, the item selected in a list or a row of
  tabs, a field's text as it is typed, chat lines and notifications once they settle, dialogs as they open, and the
  page's title as it opens. A password field's text is never passed on. Without such a plugin nothing changes and
  pages do no extra work.

- **Pages you have not opened stop holding memory.** Every page loads when the game starts, and it kept its memory
  and a full-screen texture until it was first opened and closed, however long that took. A page whose mod lets it
  free its memory while closed now also frees it when it has not been opened yet, that long after it loaded,
  and loads again when opened (unless its mod paints it ahead of its first open). With twenty or more pages installed that can be a few hundred MB of
  video memory and some RAM back for the session; the first open of such a page takes the short load its later
  opens already took. `Magelight.json` `"hibernateNeverShown": false` turns it off.

### For mod authors

- **`SetViewLoadingScreen(view, on)`** (API v4, gate `hostVersionNumber >= 11000` and `QueryCapability("loadingScreen")`),
  manifest `"loadingScreen": true`. The view's page loads ahead of the world, as a main-menu page's does (Ultralight
  starts at the main menu for it), and a shown view draws whenever the Loading Menu is open, the first load from the
  main menu included. Show it when the Loading Menu opens (or before the load) and hide it when that menu closes. See
  "Pages on loading screens" in `docs/CPP.md`.
- **The game's main thread is loading meanwhile:** game tasks (`PostGameTask`, SKSE tasks) and Papyrus wait for the
  load to end. Read what the page shows before the load and send it to the page then; the page thread delivers it and
  keeps the page painting through the load (scripts, `requestAnimationFrame` and CSS animations run).
- A loading-screen page takes no input (no UI mode, cursor, keys or gamepad): make the view click-through. It is not
  drawn in engine mode (`"composite": "engine"`) or behind a swapchain that refused its device.
- While a loading-screen view is shown during a load, the page thread runs every page, not only that one: other
  mods' pages run their timers and scripts through the load too, and their render-thread callbacks may be called
  then (none of them can reach the game's main thread until the load ends).
- **`SetAccessibilityListener(mod, fn, user)`** (gate `hostVersionNumber >= 11000` and `QueryCapability("a11y")`;
  `MagelightMod::setAccessibilityListener`): for an assistive plugin. While any mod has one, the page core in every
  page reads its page and sends JSON messages `focus`, `active`, `state`, `edit`, `announce`, `dialog` and `page`
  (docs/CPP.md "Screen readers" lists their fields). Only shown views' messages are delivered, at most 20 a second
  per view after a burst of 40; the listener runs on the mod's callback thread.
- **`GetUIModeView()`** (`QueryCapability("uiModeView")`, `MagelightMod::uiModeView`): the view holding UI mode.
- **The page side:** `window.magelight.a11y.announce(text, { assertive })` for a line that is nowhere on the page,
  and `data-ml-a11y="off"` on an element (or `<html>`) to keep it out. Real controls, labels,
  `aria-activedescendant` / `aria-selected` for selection and `aria-live` regions for chat and notifications are what
  make a page read well (docs/SDK.md "Screen readers").
- Offline gate: `tools/a11y-test` (the rules, then the reader in Ultralight's WebKit). In game:
  `tools/a11y-test/ingame` (MgA11yTest, a listener that logs every message).
- **`SetViewHibernate` / manifest `hibernateMs` now count a view that was never shown.** Its budget runs from
  its page's DOM ready (again after a `Navigate`, a `ReloadView`, a resize or a scale change); past it the View is released and the
  first show loads the page again, with a second `ViewDomReady`. Nothing changes for a view with no budget. If you
  sent a hibernating view its state once at its first `ViewDomReady` and show it later, send it on every
  `ViewDomReady` or when you show it, as a show after hibernation always needed. `Magelight.log` says
  `view N hibernated after M ms loaded and never shown`. A view that also prepaints (`SetViewPrepaint`, manifest
  `prepaint`) is not released before its first show: you asked for a painted first open.

### How it works

- The engine presents its loading screens from a thread of its own while the main thread loads. Magelight skipped
  every such frame: Ultralight lives on one thread, which before the page thread (1.7.0) was the main thread itself.
  With the page thread, that thread now does what the game thread's Present does with Direct3D alone, and no
  Ultralight call: it takes the finished page frames, lets the next one start, replays what they recorded and draws
  the newest frame's loading-screen views at its own Present, after the engine drew the Loading Menu there from the
  same thread. One lock (`s_presentMutex`, taken with try-lock by both) keeps that apart from the game thread's own
  composite at the first and last frames of a load; neither thread ever waits on the other.

## 1.9.3 - Unreleased

1.9.2 was never released: its changes ship here.

### What players notice

- **Less video memory and RAM held for pages nobody is looking at.** Magelight now reads how much video memory
  Windows gives the game (its DXGI budget). While the game is over that budget, Windows starts moving its textures
  out to system RAM and the game stutters; Magelight then releases its hidden pages the way it already did when
  Windows ran short of RAM, and loads them again, hidden, about a minute after the game is back under 85% of the
  budget (longer each time a reload brought it straight back, and only once the low-memory guard allows it too).
  A page a mod is showing, or about to show, is never released for this and never refused. `Magelight.json`
  `"videoMemoryGuard": false` turns it off.
- **Idle memory given back.** When either guard rises, Ultralight is asked to free its caches
  (`Renderer::PurgeMemory`, at most every 5 minutes), and with nothing shown for 30 s the page thread's recorded-frame pool and upload buffers
  are handed back (`pageGpu` async). The memory line in `Magelight.log` now also shows the video memory against its
  budget, and says which guard is up.
- **Painting uses 4 threads instead of up to 8** (`Magelight.json` `"rendererThreads"`, 1 to 8): Ultralight's own
  default takes up to 8, which competes with the game's threads for no gain on pages this small.
- **Hidden pages' timers slow down.** A hidden page's repeating timers (`setInterval`) run throttled, so hidden
  pages cost less CPU (`Magelight.json` `"throttleHiddenTimers": false` restores the full rate for every view).
- **Pages show with Community Shaders' HDR on.** Its HDR keeps the game's UI in a buffer of its own and copies
  its finished picture over the whole screen at Present, so pages drawn there were erased: they opened (the game
  paused) but nothing showed. Where Magelight draws at Present (a plain swapchain, no upscaler or wrapper, and
  click-through HUD pages everywhere) it now draws into that buffer, so pages show with the game's menus, at the
  UI brightness Community Shaders sets. With the UI pass (Streamline or another wrapper) pages already showed, and
  still do the same way. Flat only.
- **No black page parts with Community Shaders' HDR or frame generation.** Both make the game's graphics context
  swap every blend state it is given for one of their own, so pages replayed there (`pageGpu` `"async"`, the
  default) drew some dark, see-through rows and panels solid black. Magelight now checks this when the page thread
  starts and uses a deferred context instead, which the swap does not reach (the log says `the game's context
  replaces the blend states it is given`). Turning HDR on in game needs a restart for this.
- **A control another mod turned off stays off after a page closes.** A page in UI mode turns off moving, looking,
  activating, the menus, the POV switch and the zoom, and its close turned all of them back on, even one another mod
  had already turned off before the page opened. It now turns back on only the ones it turned off.

### For mod authors

- **Manifest `"hiddenTimers": "full"`** on a view keeps its timers at their rate while hidden, for a page that
  must poll in the background (`"throttled"`, the default, is the other value). It is read when the view's page is
  created. `requestAnimationFrame` and CSS animations already stop while hidden (1.5.0), throttled or not. Views
  made with `CreateView` have no switch of their own yet; the player's `throttleHiddenTimers: false` covers them.
- **A hidden view can be released for video memory** (`videoMemoryGuard`), as for low memory: one you never set to
  hibernate comes back with `ViewReloaded`, so send its state again.
- **`PurgeMemory` on a guard rise drops compiled scripts** (Ultralight Free): a live page keeps working, and its next
  script runs a little slower while it compiles again. Nothing calls it otherwise.
- `MagelightGPU.dll` contract 5: `MgGpu_AsyncPurge(handle)`, called on the recorder's thread.

## 1.9.2 - Unreleased

1.9.1 was never released: its changes ship here.

### What players notice

- **A mod's fullscreen page no longer has to block the pages under it.** A mod whose page covers the whole screen
  for a drawer or a few movable panels can now let clicks, hover and the wheel through its empty parts to another
  mod's page below, on flat and in VR. Each mod turns this on for its own page; nothing changes for the others.
- **VR: clicks follow the laser between two fullscreen pages.** Two pages that cover the same screen rectangle
  (two fullscreen ones) are two panels in VR; with one moved aside, the laser's clicks on the lower one could reach
  the upper one's page. They now go to the panel the laser is on. A button also stops looking hovered once the
  laser leaves every panel.
- **The game's own menus work while a mod keeps a page on screen.** Where Magelight draws pages anywhere but at
  plain Present (Streamline, an upscaler, a replaced `d3d11.dll` or `dxgi.dll`, NVIDIA Smooth Motion, or
  `"composite": "ui"` / `"engine"`), an invisible menu stays open while a page is shown, and it took the mouse and
  the keys from every game menu under it, and for a second after the last page hid: with another mod's page up, the
  Tween, Stats and Level Up menus could not be clicked, moved through or closed. It now passes them on. Pages are
  unchanged: they take the mouse and keys only in UI mode, as before. Flat only; VR never opens that menu.
- Nothing on its own. A mod whose pages live outside `Data\Magelight` (a mod that also supports another UI host
  from the same files) can now show them with their scripts and styles, where before the page came up bare.

### For mod authors

- **`SetViewHitTest(view, kHitTestContent)`** (manifest `"hitTest": "content"`, or from the page
  `magelight.send('__hittest', 'content')`): the pointer takes the view only where its page has an element. The host
  asks the page `document.elementFromPoint` at the point; nothing, `<html>` and `<body>` are empty, and
  `pointer-events: none` hides an element from it, so a fullscreen wrapper takes `pointer-events: none` and the
  panels inside it `pointer-events: auto`. Moves, presses, the wheel, hover, the cursor and a click's keyboard move
  (`SetViewFocusSharing`) go to the view that takes the pointer; a press still keeps its moves and release. A page
  that has not reached DOM ready takes the pointer as a rectangle. Off by default (`kHitTestRect`). See "Letting
  the pointer through a view's empty parts" in `docs/CPP.md`.
- The `Magelight.Badge` example has a fullscreen `drawer` view (Home) over its note that shows it; its `minHost`
  is now 1.9.2.
- Offline gate: `tools/hittest-test` (`src/HitTestCore.h`: which view takes the pointer, which pages are asked, the
  cursor's rule) and `tools/input-test`'s `hittest` section (the page function in Ultralight's WebKit: what
  `pointer-events`, `<html>`, `<body>` and an iframe answer). Not yet checked in game, flat or VR.
- **`AddPageRoot(mod, folder)`**: your pages may read any file under `folder`. A page kept outside `Data\Magelight`
  (passed as an absolute path) reads only its own folder and what lies under it, so a page in `views\Hud\` that
  loads `../Scripts/Global.js` had that load refused (`file read outside Data\Magelight or any page root
  refused`). Call it before `CreateViewEx`: a view whose page lies under the folder takes it as its own, so
  relative cursor images resolve against it and devMode watches all of it. Your pages keep your mod's network
  policy. The folder must exist and lie inside the game's Data folder, below it, outside `Data\Magelight` and
  outside Magelight's own folder and the folders holding it. `MagelightMod::addPageRoot` gates it for you. See
  "Pages that share files above their own folder" in `docs/CPP.md`.
- Offline gate: `tools/pageroot-test` (`src/PageRootCore.h`: containment, the folder rules, which root a page
  reads from). In game: `tools/pageroot-test/ingame` (MgPageRootTest, a plugin with pages laid out for another UI
  host; CMake `-DMG_TEST_PLUGINS=ON`). Not yet checked in game.


## 1.9.0 - Unreleased

### What players notice

- **Two mods' pages on screen can share the keyboard.** When both mods opt in, a click on the other mod's page moves
  the typing there (a chat box beside a scene menu, say), and a click back returns it, without closing either page.
- **ENB setups that drew pages in the game's frame get the page thread back.** Since 1.8.0, a setup that draws with
  the game's own device behind ENB (`"composite": "engine"`, or NVIDIA Smooth Motion with Streamline wrapping the
  game) ran pages in the game's frame, because the page thread's drawing crashed there. The page thread now hands its
  drawing to the game as recorded frames and makes no graphics call itself (`"pageGpu": "async"`, the new default),
  so those setups keep it (`forceCpu` still takes 1.8's path). If pages misbehave, `"pageGpu": "deferred"` in
  `Magelight.json` goes back to 1.8's path; send the log.

### For mod authors

- **`SetViewFocusSharing`** (and manifest `"shareFocus"` / `"acceptFocus"`): while a view that gives holds UI mode,
  a left click on a view that takes moves the keyboard, the IME and the page's focus there. UI mode itself (the
  cursor, the pause, the gamepad, the close) stays the holder's. `KeyFocusGained` and `KeyFocusLost` tell both mods;
  no UI-mode hotkey fires while the keyboard is shared (show/hide bindings still do). See "Sharing the keyboard with
  another mod's view" in `docs/CPP.md`.

### Ultralight 2.0.0-beta.3 and `pageGpu` async

- **Ultralight 2.0.0-beta.3** is the SDK build of record. The GPU driver appends command lists (beta.3
  may hand over more than one before a draw), takes immutable storage from the flag alone and uploads whole blocks
  of a block-compressed texture.
- **`"pageGpu": "async"` is the default** (`Magelight.json`, with the page thread): the page thread records its
  graphics work as frames through Ultralight's async driver and makes no device or context call; the game thread
  replays them at Present and starts no further operation once `asyncBudgetMs` (1.5) or `asyncBudgetMB` (8) are spent
  in a frame. No deferred context is involved, so a replaced `d3d11.dll` does not turn the page thread off (a
  single-threaded device still does), nor does the engine's own device behind one, which the deferred path refuses.
  `"deferred"` keeps 1.7.0's deferred context. `MagelightGPU.dll` contract 4. Checked offline (`tools/deferred-test
  --mode async`, byte for byte against the in-frame path) and in game on flat: several sessions behind Community
  Shaders, and on ENB with ENB Anti-Aliasing with each device: the swapchain's, and the engine's own (`composite`
  `engine`, the setup whose page thread faulted on its first draw in 1.7.1), with pages, a live 3D view and a page
  of large pictures open. VR is unaffected (pages there run in the game's frame).
- Offline gates run on beta.3: deferred-test, fiber-gc-test (GATE PASS), pagethread-test, bridge-test, editor-test,
  font-test, input-test, visibility-test, ime-test, ime-box-test, gamepad-page-test, tooltip-test, hosttheme-test,
  gamepad-test, lowmemory-test, memreport-test, pathtext-test, polledkeys-test, and the stage lint.
- `tools/bench-test`: the per-frame cost of a page through `MagelightGPU.dll`, for comparing two SDK builds.

## 1.8.1 - Unreleased

### What players notice

- **Pages open again on a PC that runs close to its memory limit.** 1.8.0's low-memory guard stopped every page
  opening while Windows had less than 768 MB left to give (free commit: what is left under the RAM plus the page
  file), and kept them closed until 1,152 MB were free. That is several times what a page takes, so a PC that plays
  within a few hundred MB of its limit got "Windows is nearly out of memory" for pages that opened without trouble
  before. Now:
  - A page you ask for is checked once, when you ask, against what that page needs: about 128 MB when it is already
    loaded and 320 MB when it has to load first, on a 1920x1080 screen (more on a larger one). It opens the moment
    that much is free. Nothing has to recover first.
  - The guard itself now only lets go of hidden pages and holds back loading in the background. It comes up below
    what the largest page needs to load, so when a page cannot open Magelight is already giving back what it held.
    The page you last had open stays loaded, so opening it again stays cheap.
  - `lowMemoryFloorMB` in `Magelight.json` now means what a 1920x1080 page needs before it loads. Its default is 320
    (it was 768). `0` still turns the guard off.
- **What the page file can still grow by counts as free.** The guard read only the room under Windows' current
  commit limit (the RAM plus the page files' current sizes). A page file that can still grow (one Windows manages, or
  one whose maximum is above its minimum) lets Windows give more than that, so the guard could refuse pages while
  Windows still had plenty to give. It now counts what the page files can still grow by, up to their maximum and
  their disk's free space. For a page file Windows manages it uses the maximum Microsoft documents (three times the
  RAM or 4 GB, whichever is larger, and at most an eighth of the disk) when Windows reports less. A fixed page file
  (the same minimum and maximum) is read as before.
- **The message says what is short.** The HUD line is now `Magelight UI: the page was not opened - Windows' memory
  limit (RAM + page file) is reached`. That limit is not the memory percentage Task Manager shows, which is RAM in
  use: it is the second number of "Committed" under Performance > Memory in Task Manager, and a modded game can reach
  it well before the RAM is full. A larger page file raises it. The log lines now name the limit, each page file and
  its maximum (`page files - ...`), the game's own share and Windows' own reading of its commit. See "Pages stop
  opening: the game is low on memory" in `docs/TROUBLESHOOTING.md`.

### For mod authors

- `UIModeRefused` with the detail `low memory` now comes only when one reading is short of what that view's page
  needs (to show it when its page is built, else to load it too), not for as long as the guard is up. Asking again
  works the moment the memory is there.
- A view you show without UI mode loads when its load fits the guard's last reading (at most a second old), guard
  up or not. Loads of hidden views wait while the guard is up, and after it for as long as they would bring free
  commit back under its floor. Views that load together are counted together: a load's need counts as taken for two
  seconds after it starts.
- The guard lifts at twice its floor (it was the floor and a half).
- While the guard is up, the view that last held UI mode is not released.
- Nothing in the ABI changed. See "When the game runs low on memory" in `docs/CPP.md`.

## 1.8.0 - Unreleased

### What players notice

- **Magelight stops opening pages when Windows is nearly out of memory**, instead of risking the failure that turned
  the overlay off until the game restarted. With less than 768 MB of commit left (shared by the game and every other
  program), Magelight opens and loads no new page until memory recovers, says so on the HUD and in the log, and lets
  go of the pages that are hidden; they load again when opened, and most on their own a minute or more after memory
  recovers. Pages already on screen stay. Before, the next page to open could fail to allocate inside Ultralight, and
  the overlay then turned off for the session. The game's own memory use is not Magelight's to fix: a game whose
  memory keeps growing still runs out. `lowMemoryFloorMB` in `Magelight.json` sets the floor (`0` turns the guard
  off). See "Pages stop opening: the game is low on memory" in `docs/TROUBLESHOOTING.md`.
- **SimpleIME types into Magelight pages.** SimpleIME types through a window of its own, which keeps keyboard focus
  once its IME has run. Magelight's key fallback used to take that focus back while Magelight turned its own IME on for
  the same keyboard. With Google Japanese Input that stalled the game for half a minute in one report, and Japanese
  input in other programs stayed broken until Windows restarted. Magelight now follows SimpleIME's mod author guide:
  - The game's text-entry flag is raised while a page text field that takes an IME has focus, so SimpleIME's IME
    turns on there.
  - What SimpleIME types reaches the field.
  - Magelight leaves keyboard focus with SimpleIME and keeps its own IME off until the game restarts.
  - In SimpleIME's tool window (F2), set the IME window position update policy to "Based on cursor position" or
    "None", since it cannot see a page's caret.
  
  What is still less than typing without it:
  - Keys reach the page through the key fallback: each a few frames late, held keys do not repeat, left Alt and
    Windows-key combinations stay with the system, and `"keyFallback": false` leaves a page no keys at all.
  - While SimpleIME is composing, Backspace, Enter, the arrows and Escape reach the page too, and Escape closes it:
    SimpleIME does not tell other mods when it is composing.
  - With SimpleIME loaded, a mod that reads the keyboard itself and stands down only for the text-entry flag can act
    on keys pressed in a page outside a text field that takes an IME, password and number fields included.
  
  For the smoothest typing in pages, set SimpleIME's `enable_mod = false` before starting the game. Magelight's own
  IME then handles Japanese, Chinese and Korean, and SimpleIME no longer covers the console and other game text fields.
- **A right-click on selected text in a page's text box no longer turns the UI off.** Ultralight crashed building a
  context menu it never shows, and the overlay then stayed off until the game restarted (`MgWCore.dll +0x1D635DC` in
  `Magelight.log`). It happened in any text field, `contenteditable` region or field inside an iframe, with the right
  button, the keyboard's Menu key or Shift+F10.

### For mod authors

- Magelight now cancels WebKit's default for each `contextmenu` event, in the page and its iframes: Ultralight shows
  no menu of its own, and building one over selected text in a field crashed it. Pages are not told, so a page's or a
  library's own right-click menu opens as before: `defaultPrevented` and `returnValue` report only the page's own
  `preventDefault()`. What differs: a page's `dispatchEvent()` of a cancelable `contextmenu` returns false, and one
  that is not cancelable reaches the listeners as a cancelable copy of it (its default could not be cancelled).
- With SimpleIME loaded, UI mode no longer raises the game's text-entry flag for its whole length: Magelight raises it
  while a page text field that takes an IME has focus, as SimpleIME's guide asks, and lowers it when the field loses focus or UI mode
  ends. Without SimpleIME nothing changes, and `kUIModeFlagNoTextEntry` keeps its meaning.
- Since 0.31.10, while a page holds UI mode, every other SKSE plugin that reads keys with `GetAsyncKeyState` or
  `GetKeyState` gets the keyboard as all keys up. A page that works together with another mod can now let reads
  through: `kUIModeFlagPassPolledKeys` on `RequestUIMode` lets every read through for that UI mode, and
  `SetViewPolledKeys` (or the manifest's `"polledKeys"`) names the plugins, the keys, or both that get through while
  the view holds UI mode. A side-neutral Shift, Ctrl or Alt covers both sides. Gate on `hostVersionNumber >= 10800`
  and `QueryCapability("polledKeys")`. See "Letting other plugins read keys" in `docs/CPP.md`.
- While Windows is low on memory, `RequestUIMode` for a view not already on screen is refused with `UIModeRefused`
  and the detail `low memory` (a switch with `switch: low memory`), first loads and wakes wait until memory is back,
  and hidden views are released whether or not they hibernate. One that never hibernates loads again, hidden, a
  minute or more after memory recovers, and gets `ViewReloaded` after that load's `ViewDomReady`: send its state
  again.
  `Navigate`, `ReloadView` and `RebuildViewAtScale` run as usual. See "When the game runs low on memory" in
  `docs/CPP.md`.
- A refused UI-mode entry now gives the next `kUIModeFlagQueue` request its turn; before, the rest of the queue waited
  for another mod's UI mode to end.
- A hibernation that drops a pending `ReloadView` or `RebuildViewAtScale` now sends the `ViewReloaded` the request
  would have.

## 1.7.2 - Unreleased

### What players notice

- **Pages no longer stop working at load with ENB and NVIDIA Smooth Motion.** Smooth Motion put Magelight on the game
  engine's graphics device, which crashes the page thread behind ENB. There Smooth Motion now draws pages in the game's
  UI pass and the page thread keeps running. ENB without Smooth Motion was never affected. Any other replaced `d3d11.dll`
  or `dxgi.dll` that leaves Magelight on the engine's device runs pages in the game's frame, as before 1.7.0.
- **One mod's error no longer shuts off every page.** A C++ exception a mod's page button or field handler lets out now
  ends that one call. Before, it turned the overlay off until the game restarted.

### For mod authors

- A C++ exception leaving a JS listener, or a DOM-ready, UI-mode exit or VR button callback, no longer ends the overlay,
  and one leaving an event handler or EvalJS callback no longer disables your event sink. It is still your bug: the call
  is lost, and the log names the callback, the exception's type and text, and the stack that threw it. Faults behave as
  before.
- A C++ exception that still ends the overlay, one thrown outside those callbacks, is now named in the log the same way,
  under its `SEH exception 0xE06D7363` line.

## 1.7.1 - Unreleased

### What players notice

- **Pages can open at the main menu** when a mod asks for them there (flat only, with the page thread, which is on by
  default). A mod that does not ask behaves as before: its pages start with the game, and they are not drawn over the
  main menu when you quit back to it.

### For mod authors

- Asking for UI mode at the main menu used to be refused with "renderer not ready" until the renderer was up. It now
  opens the page: Ultralight starts if it has not, and the view becomes a main-menu page. So guard the ask if your page
  needs a world: there is no player or cell yet. A request before the game's main thread presents the menu, in its first
  seconds, is still refused. If the page thread cannot start, UI mode ends again.
- `SetViewMainMenu(view, true)` or the manifest key `"mainMenu": true` does it ahead of time: the view loads and shows
  at the main menu, a return to it included, and its hotkey works there unless another menu is up.
  `QueryCapability("mainMenu")` is 1 when it can (0 on VR and with `"pageThread": false`, where nothing changes). With the
  page thread only main-menu pages load early and are drawn there, at Present, or in the UI pass in engine mode. UI mode
  closes when a load starts; a page shown without UI mode is yours to hide. A world freeze is ignored at the main menu.

## 1.7.0 - Unreleased

### What players notice

- **Pages run on a thread of their own** (from ColdSun's PR #9; flat only; `Magelight.json` `"pageThread": false` puts
  them back in the game's frame). A page's scripts, layout and painting no longer take time out of the game's frame: the game
  thread only runs the GPU work the page thread recorded and draws the result, so a page that runs heavy script every
  frame costs its own frame rate, not the game's. A page stuck in a script freezes every page (they share the one
  page thread) but not the game: the game keeps running, the page's key and the toggle key still close it (Escape
  too, unless the page took Escape), and
  `Magelight.log` names the stall once with the page thread's stack. A page shows each frame one game frame later than in the game's frame; the cursor does not lag. Magelight
  turns the thread off for the session on Skyrim VR, and, with a log line saying why, on a graphics device that cannot
  be used from a second thread, when the device (or a wrapper of it) refuses a deferred context, or when Ultralight
  gets no renderer on the thread; pages then run in the game's frame as before. A crash while it starts Ultralight
  turns the UI off for the session: set `"pageThread": false`.
- Page rows no longer turn black behind Community Shaders' frame generation (the thread avoids it). It still happens
  with `"pageThread": false`.
- A page no longer ignores the keyboard until you alt-tab. Keys that reach DirectInput but never reach the game's
  window (seen on a few PCs, cause unknown) are passed to the page, so Escape, a page's own key and typing keep working.
  It only acts in a UI-mode session where the window has had no key press. `Magelight.json` `"keyFallback": false`
  turns it off, and `Magelight.log` says where keyboard focus was (`keyboard at UI mode entry`, `keyboard key lost`).
- With the thread on, `Magelight.log`'s cost line every 2 s is the game thread's (`prelude`, `execute`,
  `composite`), and a second line gives the page thread's own (`ul.update`, `ul.render`, frames per second).
  `tools/load-test` is a page that burns a chosen load, with the before/after protocol.
- A page frame that runs long no longer loses input: the pointer's moves that pile up meanwhile become one, and the
  releases and the focus change always reach the page, so a page that comes back from a long frame never holds a
  click, a key or key focus outside UI mode (with the page thread, a page frame can run for seconds).

### For mod authors

- `QueryCapability("pagethread")` (`capabilities.pageThread` on a page) is 1 while the render thread is Magelight's
  page thread: from the settings' load unless the player set `"pageThread": false`, until a refusal or a failed start
  at render init turns it 0 for the session; always 0 on VR. Log it, or refuse the mode until your callbacks follow the rules below.
- A page event can still enter a `RenderThread` mod's handler after `UnregisterMod` has returned on another thread:
  keep `user` and the handler alive for the rest of the process. Read `GetLastErrorMessage` on the thread that made
  the failing call: a failing call from a render-thread callback can replace it meanwhile (`ModDesc.onLog` hands
  each message over on its own thread).
- With `pageThread` on, the render thread of the threading contract is Magelight's page thread: JS
  listeners, DOM-ready and console callbacks, and a `RenderThread` mod's page, console and resize events and
  `EvalJS` results run there, no longer inside the game's Present, at the same time as the game thread. A
  `RenderThread` mod's handler can then be entered from two threads at once (page events from the page thread,
  UI-mode events from the game thread). Never use the game's Direct3D immediate context in these callbacks. The rules are the ones `MagelightUI_API.h` already states (copy the argument,
  post game work with `PostGameTask`, never touch `RE::` there). A mod that reached into `RE::` from a JS listener
  got away with it on the game's main thread; on the page thread it races the game.
- Texture images (`RegisterTextureImage`) keep working unchanged: the page thread's recorded draws sample your SRV
  when the game thread runs them at Present, as before. Keep rendering on the game thread and `InvalidateImage`
  after each update.

### Packaging, licences and tools

- `MagelightGPU.dll` contract 3: `MgGpu_Create` may be given a deferred context of the game's device. The driver
  then records (no pipeline backup), splits its recording at each flush (new export `MgGpu_TakeCommandList`; the
  host flushes between the parts, as the in-frame driver flushes there), and points a boxed `UpdateSubresource`'s
  source at the bitmap's
  origin, not the box's first texel, where Direct3D emulates command lists (`tools/deferred-test` proves the placement
  on WARP).
- New offline tests: `tools/deferred-test` (the driver on a deferred context driven from a page thread against the
  immediate context, byte for byte; a View freed while its target is held), `tools/pagethread-test` (the handoff:
  no page frame dropped, the game thread never waits, a stuck page included; a page thread that faults gives back
  the registry locks it held). `tools/fiber-gc-test --thread` shows
  pages on a real thread need no VM lock (its `build.bat` gates it), and `FiberRun.h`'s `MG_PAGE_THREAD=1` runs any
  page-facing tool there.
- `tools/load-test/MgLoadTest`: the in-game load kit (`package.ps1` zips it).

## 1.6.1 - Unreleased

### What players notice

- **A game installed under a folder whose name is not plain English no longer crashes at start** (`D:\游戏\Skyrim
  Special Edition`, say: the log named "No mapping for the Unicode character exists in the target multi-byte code
  page"). Magelight read some of its paths in Windows' ANSI code page and some as UTF-8, so a Chinese, Japanese,
  Cyrillic or accented folder name either threw on the first file a page asked for or left the page unfound. Every
  path is UTF-8 now, and a page's `file:///` URL is plain ASCII whatever the folder is called.
- **In VR, the grip grabs a page.** Point at a page and squeeze the grip: the page hangs on your laser and goes where
  you point until you let go, then stays there while it is open, even with `panelFollow` on. While you hold it, the
  same hand's stick turns it left or right (up to 60 degrees either way) and pushes it away (up) or pulls it closer
  (down), and does not scroll the page. A grip that points at no page still brings every page back in front of you.
- **In VR, the game's red quill pointer no longer shows at the edges of a page** while a page holds UI mode, whichever
  mod's page it is (SeverActions hid it for its own pages only).

### For mod authors

- Path strings the API takes (`ViewDesc.htmlPath`, the v1-v3 `CreateView`, cursor image paths, Papyrus `CreateView`)
  are UTF-8. Text that is not valid UTF-8 is still read in the ANSI code page, so a plugin that passed
  `path::string()` keeps working; ASCII paths are the same either way.
- `GetViewInfo`'s `htmlPath` is UTF-8 too (it was ANSI for manifest and Papyrus views). Build a path from it with
  `std::filesystem::path(std::u8string(...))` or `MultiByteToWideChar(CP_UTF8, ...)`, never `path(std::string)`.
- The C++ quick start (`docs/CPP.md`) and the two C++ examples built their page path with `path::string()`, which
  throws in your own plugin for such a folder: they use `u8string()` now; copy that.

### For mod authors: new API and capabilities

- **`VRPlacementDesc::flags`**, appended to the struct (an older host accepts the larger struct and ignores the field).
  `kVRPlacementAtGaze` places a view where the player is looking, pitch included and held within 60 degrees of level,
  tilted to face them, instead of level at eye height; manifest `"vr": { "atGaze": true }` does the same. It
  applies at each placement (show, recentre), so pair it with WorldLocked. `QueryCapability("vrGaze")`.

## 1.6.0 - Unreleased

### What players notice

- **Pages that opt in can be used with a gamepad** (from ColdSun's PR #8, a port of ColdSun's controller layer from
  Meridian UI; flat only). While such a page holds UI mode the pad is the
  page's: the d-pad and left stick move between its controls (or type the arrow keys), A presses, B goes back or
  closes, and nothing reaches the game: Magelight takes the pad ahead of the game's own input handling, so no button
  draws a weapon, attacks or shouts behind the page. The button that opened the page (a favorite power cast with a
  shoulder, say) does nothing in it until you let go of it, and the B that closes a page never reaches the game, so it
  does not open the Tween menu behind you. Pages that did not opt in, and every mod's own gamepad handling,
  behave as before. `Magelight.json` `"gamepad": { "enabled": false }` turns the layer off for every page;
  `"glyphs": "playstation"` (or `"generic"`) labels the buttons for another pad.

### For mod authors: new API and capabilities

Gate each on `hostVersionNumber >= 10600` or `QueryCapability("gamepad")` (page `capabilities.gamepad`; 0 on VR and
when the player switched the layer off).

- **The gamepad layer** (`SetViewGamepad(view, &GamepadConfig)`, `GetViewGamepadState`, manifest view key
  `"gamepad"`). A view opts in with one of two styles. `keys` types the pad as keys: south (A) is Enter, east (B)
  Escape, the d-pad and left stick the arrows with key repeat, the right stick scrolls under the pointer, so a page that works with a keyboard works with a pad
  and needs no script (`"gamepad": true` in a manifest). `navigation` hands the page actions (up, down, left, right,
  accept, cancel, previous and next tab, secondary, tertiary, the cursor toggle) through `window.magelight.gamepad`,
  which moves focus between the controls of the scopes the page attaches (`attachNavigation`, newest scope first, a
  modal's dispose restoring the page's selection), steps through `role=tab` buttons on the shoulders, edits range and select
  controls in place, scrolls with the right stick and labels buttons for prompts (`getPrompt`). The focused control
  carries `data-ml-focused`; `<html>` carries `data-ml-input` (`gamepad` | `keyboardMouse`) for styling. B follows
  Escape's rule in both styles: it closes the view unless the page holds Escape (`SetEscapeCapture` /
  `__escapecapture`), and then the page gets it. With `allowCursor`, a right-stick click switches to a cursor the
  left stick moves and A clicks. A mod running its own gamepad bridge steps it aside where the capability is 1:
  opt the view in with the keys style and stop the bridge for it (docs/CPP.md).

## 1.5.1 - Unreleased

### What players notice

- **No more crash with a mod that reads the game's cursor every frame.** A mod that reads the game's cursor menu
  from its input hook every frame could crash the game alongside Magelight, often right after a chat page
  opened. Magelight hid the game's cursor by writing into that menu from SKSE tasks, which the game runs on other
  threads while it updates the menu; two mods reaching into the same Flash movie at once is what broke. The cursor
  is now hidden inside the cursor menu's own update, as PrismaUI does, so Magelight never touches it from another
  thread. Flat only (VR leaves the game's cursor alone, as before).
- **Opening a menu over a page no longer rebuilds the game's cursor.** When another menu opened while a page held
  the mouse (an item's context menu, a mirror's carrier menu), the game closed its Cursor Menu and opened a new one
  within a frame or two, another moment such a mod could crash in. While a page holds UI mode the Cursor Menu is
  now kept open, as PrismaUI keeps it for its own pages; it still closes when the page does. `Magelight.json`
  `"pinGameCursor": false` leaves it to the game as before.
- **The Windows cursor stays in the game while a page holds the mouse.** A page's cursor follows the game's own
  mouse input, so when something left the Windows cursor free (a second UI host taking focus, a non-exclusive mouse)
  it could wander onto another monitor while the page's cursor kept moving, and each click landed on both. While a
  page holds the mouse and the game is in front, the Windows cursor is now kept inside the game window; it is let go
  when the page closes, when you Alt+Tab away and when the game loses focus, and any clip that was there before is
  put back. Flat only. `Magelight.json` `"clipCursor": false` turns it off.

## 1.5.0 - Unreleased

The first Magelight on Ultralight 2.0. It follows 1.3.0 (there is no Magelight 1.4; "1.4" below always means the
Ultralight version 1.3.0 runs) and carries every fix made since 1.3.0. A 1.3.x patch, if one is ever needed, stays
on Ultralight 1.4.

### What players notice

- **Magelight runs on Ultralight 2.0** (2.0.0-beta.2, the Free edition). Pages look as they did: text renders the
  same, and Ultralight's compositor is now on, which made every SeverActions page measured cheaper per frame (its
  idle main page 0.04 ms of CPU against 0.10, its quick wheel's hovers 0.08 ms of GPU time against 0.25) at the cost
  of about 70 MB more video memory for its five pages. Text gamma is now the engine's own 2.2 unless `Magelight.json`
  sets `fontGamma` (1.3.0 used 1.8).
- **Memory goes back on its own.** Magelight keeps Ultralight 2.0's memory defaults and never forces a collection
  (a forced one stalls a frame and throws away every page's compiled script); a hidden view that hibernates hands
  back its script heap within about 2 s and its video memory within about 20 s. A view that hibernates while no
  view is shown now gives its video memory back too: Magelight renders once a second while nothing is shown, which
  paints nothing and costs a few microseconds.
- **A prepainted page opens with its images drawn.** Ultralight 2.0 decodes a page's images only when it paints the
  page, so a prepaint left them for the first open (29 ms for a page with 5 images, 86 ms with 19). A prepaint view
  is now painted once more, still hidden, when its page settles, and its first open costs about 0.3 ms.
- **Japanese fonts in a collection keep their face.** MS UI Gothic and MS PGothic drew as MS Gothic when Magelight
  read the font file itself (the last-resort font, or a font under a non-ASCII profile path).
- **The IME's candidate list shows in the page** (from Dekana's PR #7, ported to the native composition). Windows
  draws the candidates in a window that never appears over the game, so players typing Chinese, Japanese or Korean
  picked their characters blind. Magelight now asks Windows for no IME window and the page draws the list in a box
  at the composition, in the field's own font and size, in the page's colours, with the row Space or Enter acts on
  highlighted.
- **IME typing is the field's own composition.** The reading goes into the focused field through the engine's
  editor, with `compositionstart` / `compositionupdate` / `compositionend` and the clause being converted underlined.
  The IME attaches in iframes and `contenteditable` regions too, never in a password or number field. A click
  elsewhere, UI mode ending or Alt+Tab keeps the reading as typed instead of losing it.
- **Escape while composing belongs to the IME.** The first Escape closes the candidate list and the next cancels
  the reading, without closing the page or reaching the page's own Escape handler (a chat page lost the text
  being typed). An Escape the Korean IME commits a syllable on is the page's after the commit, so one Escape commits
  and closes the chat where it took two (reported by Dekana).
- **An error in a page can no longer end the overlay or the game.** Pages run on their own 8 MB stack again, with
  the page engine's lock held whenever the game's thread is off it: on Ultralight 2.0 the garbage collector
  otherwise crashed scanning that thread (`MgWCore.dll+0x2B34EA`, or an illegal instruction at `+0x1866F30`). On the
  game's own stack, with CrashLogger 1.23 or later, the first error a page left uncaught ended the overlay or the
  game with a stack overflow (0xC00000FD at `MgWCore.dll+0x173F003`); it now reaches the page's `error` event, and a
  runaway script ends in `RangeError`, as in a browser.
- **No exception at exit when the runtime did not load.** With the runtime folder missing or one of its DLLs
  unloadable, Magelight stays loaded but off; quitting the game then no longer raises 0xC06D007E from
  `Magelight.dll`.
- **Click-through HUD views show behind a swapchain wrapper.** With a `d3d11.dll` or `dxgi.dll` proxy (ENB,
  ReShade), a HUD view on its own was drawn at Present, which such a setup may never show, so it appeared only once
  another page opened. It is now drawn from the engine's end of frame (`the views draw from the engine's end-of-frame
  call, not at Present` in the log).
- **A page no longer puts your weapons and spells away.** Opening a page suspended the game's fighting controls,
  and the game sheathes a weapon and drops a readied spell when they go off. Fighting stays on while Magelight's
  focus menu is in place, whose input context already keeps attack and block from the game.
- **The game's cursor is no longer rebuilt as a page opens and closes.** Magelight opened and closed the Cursor
  Menu itself beside its focus menu, which the engine already does, so the cursor was torn down and rebuilt within a
  millisecond on most entries and exits, and a cursor mod that keeps state on that menu could crash (a page opened
  over a menu that already shows the cursor still rebuilds it once). The Journal and the Inventory also keep their
  cursor when a page closed a moment before they opened.
- **No false stall reports from an alt-tabbed game.** The game stops presenting while it is in the background, and
  the stall watchdog read that as a hang and filled `Magelight.log` with `Magelight stall` stacks. On flat it now
  counts only from the game's return to the foreground, with one `none sampled` line for the time away; a game
  window that stops responding is still sampled.
- **The VR keyboard follows the focused field.** It rises for a field in an iframe or a `contenteditable` region
  too, comes back on a click in the field after closing it, and goes down when the field loses focus, UI mode moves
  to another view or the page navigates. It picks its layout from the field (a keypad for numbers and phone numbers,
  `@` and `.com` for email, `/` and `.com` for URLs), labels Enter from `enterkeyhint`, and carries Undo, Redo,
  Select all, Cut, Copy and Paste. SteamVR's keyboard opens in password mode for a password field and multi-line for
  a textarea, and Enter from it now fires `keydown`, so a page's Enter-to-send works from it.
- **The mouse behaves as in a browser.** A drag ends where it began: while a button or a VR trigger is held, moves
  and the release go to the view it was pressed on, each VR hand on its own. The wheel scrolls what is under the
  pointer, in VR where each hand's ray points. A middle click no longer starts autoscroll. Leaving a view clears its
  hover, and leaving UI mode or Alt+Tab releases every button and modifier the page saw held.

### For mod authors: new API and capabilities

Gate each on `hostVersionNumber >= 10500` or its capability.

- **Key events carry the player's keyboard** (`QueryCapability("keyboardcode")`, page `capabilities.keyboardCode`).
  `KeyboardEvent.code` is filled (`KeyA`, `Numpad5`, `ArrowLeft`, `ShiftRight`; it was `""`), `key` follows the
  player's layout (`"ñ"`, `"Dead"`, `"@"` for AltGr+Q on a Spanish layout) and `location` tells left, right and keypad
  apart, on flat and in VR (where Shift, Ctrl and Alt now reach the page too: Ctrl+A selected nothing). Alt, F10 and
  Alt+key now reach the UI-mode page as system keys (`altKey` was false on every click; an `accesskey` is not
  triggered, and the game still gets them).
- **Mouse buttons 4 and 5 reach the page as back and forward** (`QueryCapability("auxbuttons")`,
  `capabilities.auxButtons`): `button` 3 and 4 on `mousedown` / `mouseup`, then `auxclick`, never `click` or
  `dblclick`. A middle click gives `mousedown`, `mouseup` and `auxclick` and focuses, scrolls and follows nothing:
  this changes a default for every page.
- **The IME candidate box is the page's to style or replace** (`QueryCapability("imecandidates")`,
  `capabilities.imeCandidates`; flat only). `--ml-ime-bg`, `-fg`, `-border`, `-font`, `-selected-bg`, `-selected-fg`
  and `-max-width` (34em by default) style it; a colour left unset falls back to the `--ml-tooltip-*` one, then to the
  field's own colours and the ground painted under it, else grey, always 3:1 readable. `data-ml-ime="off"` or cancelling the
  `magelight:ime` event draws your own: that event now fires before the box for each change and carries the whole
  state (`composition`, `caret`, `candidates`, `selectedIndex`, `clauses`, `target`, `anchor` in the view's CSS px)
  beside `state` and `text`, with a `candidates` state for a list that opened, changed or closed.
- **Field attributes drive the VR keyboard**: `inputmode` (`numeric`, `decimal`, `tel`, `email`, `url`, `none` for a
  page with its own keypad; an `<input type=number>` with none gets the decimal keypad) and `enterkeyhint` (Done, Go,
  Next, Prev, Search, Send).
- **Memory in the log.** `Magelight.log` gives Ultralight's footprint (script heap, engine heap, caches, tiles, video
  memory, views live and hibernated, the game's process memory) about a minute after the first load, every
  `memoryLogMinutes` (new `Magelight.json` key, default 10, `0` = none) and about 5 s after UI mode ends. Papyrus
  `LogMemoryUsage()` (console: `cgf "Magelight.LogMemoryUsage"`) writes one on the next frame with the full report,
  at most once every 10 s.
- **`Navigate` and `ReloadView` that replace nothing keep the view working.** A `Navigate` that only adds or changes
  the fragment scrolls the page (`hashchange`, no DOM ready, no `ViewReloaded`), and one whose page fails to load
  keeps it (`ViewLoadFailed`, `it keeps its page`); before, every later `InteropCall`, `InvokeJS` and `EvalJS` to the
  view stayed queued for the session. A navigated view wakes from hibernation or is rebuilt on the URL `Navigate`
  loaded, query and fragment included, and `GetViewInfo`'s `htmlPath` names the page's file, decoded, with no query
  or fragment.
- **A prepainted page sees its paints.** The view is shown for the one frame each prepaint paint takes (usually two
  a load), so a round of `requestAnimationFrame` and the held `resize`, `scroll`, `matchMedia` and observer callbacks
  run in it, and `document.visibilityState` reads `'visible'` there: do not take a `'visible'` read in such a callback
  as the player opening the page. No API change.
- **`SetViewScale` and `SetViewBounds` that change nothing make no engine call**, and a new scale reaches the engine
  with the size in one `Resize`. On a view with no page yet or a hibernated one, the log says
  `device scale X (applies at its next load)`.
- **An `Error` in the console reads as its message and stack** (`console.error(err)`), with any fields of its own
  after the message as JSON; it read as that JSON alone (`{}` for most Errors). Console lines in the log end with the
  column as well as the line.
- **`__mlNative` is a real function** (`[object Function]`, its own `name` and `length`); every call form behaves as
  before.

### Behaviour changes to check

- **Pages animate and repaint at most 60 times a second.** The Free edition of Ultralight 2.0 caps each view's
  `requestAnimationFrame`, CSS animations and transitions, smooth scrolling and script-driven repaints at 60 a
  second; on 1.3.0 they followed the game's frame rate. Input, a resize and a show still paint at once.
  `animationTimerDelay` in `Magelight.json` is ignored, with a warning.
- **`KeyboardEvent.code` names the physical key**, as in a browser: the key labelled A on AZERTY reads `KeyQ`. A page
  that turns a keydown into a Windows virtual-key code (a hotkey capture for a plugin that polls
  `GetAsyncKeyState`) must read `keyCode`, which is unchanged and follows the layout. A hotkey capture
  that prefers `code` binds the wrong key on a non-US keyboard until it reads `keyCode` first.
- **`metaKey` is always false**: the engine reads no Windows key. A key-up's `repeat` is false.
- **Hidden pages pause, as a background tab does** (`QueryCapability("pagevisibility")`,
  `capabilities.pageVisibility`). `document.visibilityState` and `visibilitychange` follow `ShowView`;
  `requestAnimationFrame`, CSS animations and transitions stop while a view is hidden, and `resize`, `scroll`,
  `matchMedia` and `ResizeObserver` / `IntersectionObserver` callbacks wait for the next show or prepaint, once,
  coalesced. Timers, messages, promises, `InteropCall`, `EvalJS` and `magelight.send` keep running, and what a page
  changed while hidden is on screen in its first shown frame. A hide made in a paint-time callback (`transitionend`,
  a `requestAnimationFrame`) takes effect at once, but a show made there is painted a frame later, so a hand-over
  between views made in one leaves a frame with neither drawn.
- **A page has window focus only while it holds UI mode.** `document.hasFocus()` was true from load for a page that
  never held it. A page now gets `focus` when it takes UI mode and `blur` when it loses it; animations, timers and
  typing are unaffected.
- **Text focus comes from the engine.** The `focusin` / `focusout` script Magelight injected into every page is gone,
  with `window.__mlIsText`, and a `__textfocus` a page sends is ignored. Only the page holding UI mode raises the VR
  keyboard or attaches the IME. `QueryCapability("ime")` is 0 in VR, where the IME never attaches.
- **VR typing is an edit.** Text from every VR keyboard reaches a field as `beforeinput` / `input` (`insertText`),
  so `maxlength`, a cancelled `beforeinput` and React's `onChange` work; letters no longer fire `keypress` or
  `textInput` (with no field focused they still arrive as `keypress`). Backspace, Enter, Tab, the arrows and Escape
  stay key events.
- **`Magelight_DeliverChar` and `Magelight_DeliverVKey`.** `DeliverChar` no longer sends a `keydown` with `key`
  `Unidentified` before each character. `DeliverVKey(VK_RETURN)` and OpenComposite's Enter also type the character a
  physical Enter types, so they submit a form. Every key Magelight makes up carries the scancode and extended bit
  Windows would send, so an arrow reads `ArrowLeft`, not `Numpad4`.
- **Script errors are reported** (`QueryCapability("scripterrors")`, `capabilities.scriptErrors`). An exception left
  uncaught by `InvokeJS`, Papyrus `Eval` or an `InteropCall` handler used to vanish; it is now a
  `[view N InvokeJS/ERROR]` or `[view N InteropCall('fn')/ERROR]` line with its message, location and up to 12 stack
  frames, a level-2 `ConsoleMessage` event with the whole stack, and the devMode banner. `EvalJS` and `EvalAsync` still
  hand the exception to the caller. A mod's script still runs unnamed, so its relative `import()` resolves as before.
  The host's messages to the page core arrive as `InteropCall`s, so a page that replaced `window.magelight` sees them
  reported as `InteropCall('__uimode')` and the like.
- **A one-pixel layout difference at fractional scales.** On Ultralight 2.0 a view resized or rescaled after it was
  created gets its CSS size rounded up, and one created at that size and scale rounded down (`innerWidth` 1423 against
  1422 for 1920 px at 1.35), so a page can sit a pixel apart between an open after a resize and one after the view
  woke from hibernation. Text was never garbled or soft at any scale tested. `RebuildViewAtScale` still reloads the
  page; a live `SetViewScale` has not been run in game since hosts before 0.28.5, and the docs no longer call it
  unsafe.
- **`ulFiberMB` takes 8 to 64** (8 by default; it took 2 to 64). Below about 6 MB a page's first uncaught error
  overflows on Ultralight 2.0, so a smaller number is raised to 8, with a log line. With `"ulFiberMB": 0` pages run
  on the game's stack and Magelight sets the engine's stack reserve past the stack guarantee the thread holds when
  the first save loads (CrashLogger 1.23+ holds 64 KB), so uncaught errors are survived there too, but a script gets
  at most 384 KB of stack (enough for a 32768-argument `apply`), and a layout from the bottom of a deep
  recursion can still run the stack out. A guarantee another plugin sets later is not covered, and a runtime that
  lacks an engine export the page stack needs falls back to the game's stack; the log says which.

### Packaging, licences and tools

- **AppCore.dll is no longer shipped.** Magelight used only its Windows font loader, whose zlib source the SDK
  publishes; it is compiled into `Magelight.dll`, unmodified, and gives byte-identical pages. Ultralight 2.0's AppCore
  imports CoreMessaging.dll and the WinRT api-sets (reported missing under Proton), which would leave the host off.
  The runtime folder holds `Magelight1.dll`, `Magelight1Core.dll`, `MgWCore.dll` and `MagelightGPU.dll`; a
  `MgACore.dll` left by an older install is never loaded.
- **Licences follow the 2.0 layout.** `MagelightGPU.dll` is adapted from the SDK's zlib D3D11 reference driver, so
  `license\LGPL-2.1.txt` is gone; `THIRD_PARTY_LICENSES.txt` carries the zlib text for the driver and the font loader,
  and `NOTICES.txt` names Ultralight 2.0.0-beta.2 and its Free License Agreement v2.
- **Build and stage checks.** `build.ps1` refuses any other SDK build, removes a stale `MgACore.dll` and recreates
  `license\` on every run. `tools\check_stage.ps1` fails on a `MgACore.dll` or a staged binary naming it (ASCII or
  UTF-16), and loads the staged host with the runtime out of reach: it must load, register a view and exit cleanly.
  The GPU driver contract is 2 (`MgGpu_GetStats`), so a `MagelightGPU.dll` from an earlier 1.5.0 test build is
  refused.
- **Log lines.** The MSAA line says it applies to the page targets Ultralight asks to antialias (2.0 asked for none
  on any page measured), and the memory line says whether any did. For three seconds after UI mode ends the log
  shows the Cursor Menu, the focus menu and the overlay opening and closing. While UI mode is on it names each
  Escape's route (20 lines a session) and every release of UI mode. The devMode banner names a script URL that ends
  in `/` in full, and the Papyrus registration line counts the natives it registers (28).
- **New offline tests**, each to re-run at every SDK bump: `tools/input-test` (keys on the flat and VR paths, the
  polled-keys filter, the releases and the pointer routing), `tools/editor-test` (text focus, typed text, the VR
  keyboard's layouts), `tools/ime-test` and `tools/ime-box-test` (the candidate list and where its box lands),
  `tools/fiber-gc-test` (the page stack's lock: must crash without it), and new sections of `tools/visibility-test`
  (hidden pages, the settle paint). `MgStackTest` opens on F7 and adds an uncaught error in a timer and in a click
  listener.
- `EvalJS`'s header comment now says an `undefined` result gives `"undefined"`, as it always has.

## 1.3.0

- **Pages run on a stack of their own.** The game gives its main thread 1 MB of stack and calls Magelight
  deep inside its frame, below every other plugin that hooks it, so pages ran in whatever was left. A page
  whose script recursed and then laid itself out, or a page nested hundreds of levels deep, could use that
  up, and so could any script that ran into the engine's recursion limit on a game where another plugin
  holds the end of that stack back for its crash handler (a stack guarantee, which the engine's limit does
  not count): `SEH exception 0xC00000FD ... in frame work` in `Magelight.log`, and Magelight then turned its
  overlay off for the session. Magelight now runs all its page work on an 8 MB stack of its own, a fiber on the
  game's main thread, so pages still run on that one thread and a runaway script gets "Maximum call stack
  size exceeded" like in a browser. `"ulFiberMB"` in `Magelight.json` sizes it (2 to 64), and `0` runs the
  pages on the game's stack as before.
- **`Magelight.log` says how much stack the game's frame leaves**: `the game's frame leaves ... KB of its stack
  at Present`, with the stack guarantee on it, at the first frame and at each new low.
- **`Magelight.log` names the page that holds UI mode**: the `SetUIMode` and `UI mode switched` lines, and the
  `overlay disabled` line after an exception, give the view's name and its mod (`view 4 'config' of
  CompassPlus`), so a report shows which page was open.

## 1.2.0

- **`title` tooltips show.** Ultralight reports the title under the pointer but draws nothing, so a
  page's `title` attributes were invisible in game. The host now hands each change to the page core,
  which draws the tooltip inside the page: after 400 ms on the element, below the drawn cursor and kept
  on screen, with the title's line breaks. A click, a key or the wheel hides it and the same title stays
  hidden until the pointer finds another; a scroll hides it until the pointer moves; leaving the page, a
  hide and the end of UI mode hide it until the pointer is back. `capabilities.tooltips` says the host has it.
- **A page that draws its own tooltips** sets `data-ml-tooltip="off"` on those elements (or on `<html>`
  for the whole page), or cancels the `magelight:tooltip` event (`detail.text`, `detail.target`), or
  the user sees both. The look follows `--ml-tooltip-bg`, `--ml-tooltip-fg`, `--ml-tooltip-border` and
  `--ml-tooltip-font` where the page sets them.
- **The exception log can no longer get in CrashLogger's way.** Magelight's exception handler (the
  `Magelight VEH` lines) runs before CrashLogger for every serious exception, a real crash included. It
  never handled them, but it wrote its log line from inside the handler, so a crash in the middle of
  Magelight's own logging could hang the game there instead of letting CrashLogger write its report, and a
  fault while writing the line (a damaged heap) re-entered the handler. The handler now only notes the fault
  and its stack, with no lock of its own, no allocation and no loader call, and wakes the watchdog thread,
  which writes the lines; it never re-enters itself. A call through null names its caller again in the stack
  lines.
- **The log says what the lines are**: the first `Magelight VEH` line of a session is preceded by a note
  that each records the first exception at an address, whoever raised it, that most are handled by the mod
  that raised them, and that a crash is in CrashLogger's report.
- **`"exceptionTelemetry": false`** in `Magelight.json` takes the handler out entirely (from kDataLoaded).
- **The game's cursor no longer flashes over a page when another menu opens.** The game does not keep its
  Cursor Menu open: a mod's menu opening while a page holds the mouse (SeverActions' item previews on its
  Outfits page, for one) can make the game close it and show it again, which builds a new, visible cursor
  above the pages. Magelight hid it only at its next once-a-second check, so the game's cursor showed over
  Magelight's for up to a second each time, or most of the time with a mod that does it often. A reopened
  Cursor Menu is now hidden at once, and again over the next few frames.
- **While a page holds the mouse, the game's cursor is not drawn at all** (flat): Magelight skips the
  Cursor Menu's draw, so the game's Cursor Menu cannot draw over Magelight's cursor, whatever shows it
  again (a cursor replacer's script, another mod). The log says once a session that the skip is working. The menu stays open and the cursor still moves. `"skipGameCursor": false`
  in `Magelight.json` turns this off.
- **The log names what draws over a page, and a second cursor's source.** In the UI-pass composite pages
  draw inside one of Magelight's engine menus, so a menu another mod draws higher covers them and their
  cursor. Shortly after a page takes the mouse the log lists the menus drawn over the pages, and says how
  the game's own cursor stands (its menu's depth, hidden or drawn, over or under the pages, the movie a
  cursor replacer loads) and whether Windows' cursor shows over the game; each line again only when it
  changes, and the menu list is re-checked every second while the page holds the mouse. Something that
  shows the game's cursor again after Magelight hid it, and Windows' cursor showing over the game, get a
  warning the first few times a session. Every menu's depth and flags are logged the first time it opens.
  See TROUBLESHOOTING, "Something draws over the page or its cursor".

## 1.1.0

- **A quick close and reopen no longer need repairing afterwards.** `RequestUIMode` and `ReleaseUIMode`
  only queue the entry or the exit, so a mod that closed before its entry ran still got a `UIModeEntered`
  and had to give the mode back, and one that reopened before its exit ran retargeted the mode and then
  lost it to that exit. `CancelUIModeRequest(mod)` withdraws an entry that has not run (and the mod's
  `kUIModeFlagQueue` requests), and no `UIModeEntered` or `UIModeRefused` follows for it; `Denied` says it
  already ran. `kUIModeFlagReclaim` on a `RequestUIMode` withdraws the mod's own release that has not run,
  so it keeps the mode, retargeted, with no `UIModeExited`. Both are opt-in: a mod that uses neither sees
  the earlier behaviour, events included. Gate on 10100 and `QueryCapability("uimodecancel")`. The log
  notes each withdrawal.
- **A page theme's bad keyboard no longer drops its cursor tint.** `magelight.hostTheme` refused the
  whole message for one bad value, so a keyboard that failed the contrast rules also lost the cursor
  colours sent with it, and the page could not tell. A part with a bad value is now refused alone and the
  other part applies; a message that asks with `reply: true` is answered on the `__hostthemeresult`
  channel with each part's outcome and the reason for a refusal, and nothing is sent to a page that does
  not ask. `QueryCapability("hostthemereply")`, page `capabilities.hostThemeReply`.
- **The npm packages stay at 1.0.0** until their next publish, which carries `HostTheme.reply`, the
  `HostThemeResult` type and the SDK mock's two new capabilities; a page reads the reply today with
  `magelight.on` (the payload is JSON text) or the SDK's `bridge.on`.

## 1.0.0

- **Magelight UI 1.0.** The same host as 0.31.11, released under a stable version: no code,
  behaviour or API change. The host number is now 10000 (major × 10000 + minor × 100 + patch),
  above every earlier one, so a mod that gates on `hostVersionNumber >= 3111` (or any earlier
  number) and a manifest's `"minHost"` keep working. The API stays append-only, as it has been
  since API v4: nothing published moves, and a feature a mod needs is gated on its version and
  its capability as before.
- **The npm packages** (`@magelight/sdk`, `@magelight/react`, `@magelight/vite-plugin`,
  `create-magelight-view`) move to 1.0.0 with the host, and the template and the example ask for
  `^1.0.0`. From 1.0 a caret range takes every later 1.x, which the append-only page contract
  allows; a project on `^0.30.0` stays on 0.30.x until it moves its range.

## 0.31.11

- **`SetViewPrepaint(view, on)`: a page's first open no longer paints the whole page in one frame.** Magelight
  draws only visible views, so the first show of a hidden page painted all of it, decoded its images and, the
  first time in a session, started Ultralight's worker threads, in the frame the player opened it: one long
  frame (192 ms for one mod's dashboard in a field log, 86 ms for another's main page). A view with
  prepaint on is painted once while hidden, about 1.5 s after its page reaches DOM ready (again after a reload
  or resize), one view per frame and never on a frame already over the load budget, so its first show
  composites a finished texture. Opt in per view: the texture stays allocated while the view lives (about
  74 MB for a 2560x1440 view with MSAA 4x). A page opts in itself with `magelight.send('__prepaint', '1')`, a
  manifest view with `"prepaint": true`. A page that hides its content while hidden (`display: none`) gains
  nothing, and a page that fills its content only when opened gains its layout and the worker start-up, not
  its paint. The paint is still one long frame: it lands during play, about 1.5 s after the page loads, where
  a frame is rarely missed, instead of on the open. Never in VR, where it would be a dropped frame in the
  headset (the option is accepted and does nothing there). `QueryCapability("prepaint")`, host 3111. The log
  notes each paint: `view N prepainted while hidden in X ms`.

## 0.31.10

- **Typing into a page no longer fires other mods' hotkeys.** Magelight already mutes the game's
  keyboard and takes the window's key messages while a page is open, but a plugin that asks Windows
  for the key state itself (`GetAsyncKeyState` / `GetKeyState`) still saw every key. A plugin that
  polls its hotkeys that way, with one bound to a letter, acted on that letter typed into a page: in
  the field report it opened a chat window behind the page that took the keyboard, and the field
  stopped taking input until Escape closed it (three openings while typing one item name). While a
  page holds UI mode both calls now read keyboard keys as up for another mod's SKSE plugin (a DLL
  under `SKSE\Plugins`). Not
  filtered: the DLL of the mod whose page holds UI mode (it may poll its own close key; the DLL its
  event or log callback lives in, so a v1-v3 view or a Papyrus or manifest mod exempts none), Magelight and its runtime
  folder, the game, Windows itself (the IME reads modifier state), and the mouse buttons;
  `GetKeyState` keeps the Caps Lock and Num Lock toggle bits. The log names each plugin once, the
  first time it polls a held key with a page open: `keys <dll> polls are hidden while a page holds UI
  mode`. `Magelight.json` `"blockPolledKeys": false` installs no filter.

## 0.31.9

- **A view's theme reaches Magelight's VR keyboard.** The keyboard is one host page shared by every mod,
  in Magelight's own brown and brass; nothing could change it, so a mod with its own themes had a
  keyboard that matched none of them. `SetViewKeyboardTheme(view, theme)` (C++) and
  `magelight.hostTheme({ v: 1, keyboard: { ... } })` (page) give a view thirteen keyboard colours,
  shown whenever the keyboard is raised while that view holds UI mode; another view in UI mode shows
  its own theme or the host's look, and the keyboard switches at once when UI mode moves. Eight
  colours are required (`panel`, `panelBorder`, `key`, `keyBorder`, `keyHover`, `text`, `muted`,
  `accent`); the host fills in `action`, `danger`, `pressed`, `pressedText` and `barHover` from them.
  The theme stays with the view (hibernation and `RebuildViewAtScale` keep it) until it is changed or
  the view is destroyed. Gate on `hostVersionNumber >= 3109` and `QueryCapability("keyboardtheme")`;
  the page sees `capabilities.keyboardTheme`.
- **Every label stays readable, light themes included.** Labels are held to 3:1 contrast (WCAG) on a key
  and on a key under the laser, which in VR hovers every key before it is pressed. A theme whose text
  has less on `key`, `keyHover` or `panel` is refused. The `action` fill-in copies `accent` only when it
  reads there, else it takes `text`, and the red for Close must read on both too. A given `action` or
  `danger` under 3:1, or a given `pressedText` under 4.5:1 on `pressed`, is replaced by its fill-in with
  a warning, never refusing the theme for an optional colour; an `accent` under 3:1 on `key` is kept
  with a warning. Under a theme, a held Bksp, Enter, Close, Shift or Caps shows `pressedText` like a
  held letter.
- **A page can tint the drawn cursor too.** The same `hostTheme` message takes a `cursor` part
  (`lit`, `shade`, `ink`, `glow`, `ibeam`), which writes the slot `SetViewCursorTint` writes, with its
  rules. Each part: an object sets it, `null` clears it, left out keeps it; `hostTheme(null)` clears
  both.
- **The keyboard page stays the host's.** Its keys go to the UI-mode view, so it never sees what a page
  sent: the host takes the message only from the view that sends it and never from the keyboard,
  refuses one over 2 KB, without `"v": 1`, with any colour that is not exactly `#rrggbb`, or with too
  little text contrast (the whole message, never part of it), then sends the keyboard a message of its
  own built from the numbers, which replaces any not yet delivered. The page sets only its thirteen
  `--kb-*` properties, each checked again.
- **No other view's colours on a show.** The keyboard page follows the UI-mode view's theme while it is
  down too, and after a hide it stays blank until its next show's own message arrives (queued together
  with the show), so it never shows another view's colours, the default look under a theme, or a theme
  that has since changed; at worst it is blank for a frame. Its first load stays hidden until the first
  message, or 150 ms. With no theme the keyboard looks exactly as before.
- **The log keeps up with a busy page.** A page may send its theme on every change (a colour picker, a
  fade): its first change is logged, then at most one line a second with a count of the changes between,
  and a view's first 32 refusals. A plugin's `SetViewKeyboardTheme` logs each change.
- **A page's dropped calls are logged.** Calls to a page that has not reached DOM ready wait in a queue
  of 256 per view and the rest were dropped silently; the first drop per view now writes one warning.
- `capabilities.csp` and the header's capability list now carry `csp`, which `QueryCapability` has
  answered since 0.31.5; the page and the SDK mock never had it.
- `tools/hosttheme-test` checks the colour rules (`src/HostThemeCore.h`) on the desktop.

## 0.31.8

- **Pages show behind a swapchain wrapper without a `Magelight.json`.** When the game's swapchain is
  not dxgi's own (a `d3d11.dll` or `dxgi.dll` proxy such as ENB's or ReShade's, or another wrapper in
  front of it), `"composite": "auto"` now draws pages in the game's own UI pass, as it already did
  behind NVIDIA Streamline and Skyrim Upscaler. Not behind a frame-generation swapchain on Direct3D 12
  (Community Shaders' frame generation, for one), which keeps drawing at Present into the engine's
  framebuffer, nor with NVIDIA Smooth Motion when engine mode is off. Drawn at Present, a page could be lost: a wrapper may
  present a buffer other than the one Magelight draws into, so a hotkey paused the game and nothing
  appeared (a LoreRim report: a `d3d11.dll` proxy with ShadowBoost and SSE Display Tweaks hooking
  Present), and the cure was `"composite": "ui"` by hand. Click-through HUD pages draw at Present
  while no interactive page is open, and the UI pass still falls back to Present when the game's menus
  are hidden or it finds nothing to draw on. While an interactive page is up, Escape does not open the
  Journal (the carrier menu that hosts the UI pass is open), as behind an upscaler. `"composite": "present"` restores the old behaviour. The log line says why:
  `composite 'auto' - views draw in the game's UI pass ('MagelightOverlay') - the game swapchain is a
  wrapper, not dxgi's own`.

## 0.31.7

- **`RebuildViewAtScale(view, scale)`: a new device scale for a loaded page without a live re-layout.**
  `SetViewScale` on a page that has loaded calls Ultralight's `set_device_scale`, which re-lays the
  page out inside the frame; that crashed the game for SeverActions three times out of three, and it
  has not been verified since it moved to the render thread in 0.28.5. The new call does what
  hibernation already does every session: at the view's next frame the host releases its View and
  texture, keeps the record (bounds, visibility, UI mode, listeners, cursor, sounds, session, VR
  placement) and loads the page again in a new View created with `initial_device_scale` at the new
  scale, in the same frame when the view is visible, so the page lays out and rasterizes at that DPI
  from its first paint. Calls sent meanwhile wait for the new page's DOM ready, and `onDomReady`,
  `ViewDomReady` and `ViewReloaded` fire again. The cutout is kept in view pixels: send it again at
  the new scale. A hidden view reloads at once unless it hibernates or loads on show (then when
  shown), a view with no page yet takes the scale at its first load, the scale its View already has
  is a no-op (and withdraws a pending rebuild), and a page hosting a Web Inspector is not rebuilt.
  Clamped 1.0..3.0 like `SetViewScale`. The UI-mode view can be rebuilt in place: the focus marker
  runs again on the new View, and a focused text field's IME, keyboard and VR keyboard claims are
  dropped with the old page. Gate on `hostVersionNumber >= 3107` or `QueryCapability("rebuildscale")`;
  the page sees `capabilities.rebuildScale`.
- **VR: a hibernated view keeps its placement.** Waking from hibernation (and a rebuild) used to
  create the new overlay at the layer default, so a `SetViewVRPlacement` choice was lost and
  `GetViewVRPlacement` answered nothing until the view was shown again. The effective placement now
  stays with the view, and a panel placed when it was released reappears where it was.

## 0.31.6

Diagnostics and build hygiene, after a review of langfod's fork.

- **`Magelight.log` keeps its own first lines.** `SKSE::Init` ran CommonLib's log setup after ours,
  which reopened (truncated) the same file and replaced the logger, so the "loading (built ...)" line
  never reached the log and the format was CommonLib's. Magelight now keeps its own logger: each line
  carries the date, the level letter and the thread id, and the level is `info` unless
  `Magelight.json` `"logLevel"` says otherwise.
- **The top of the log says what the game runs on:** Skyrim SE/AE/VR and its version, SKSE's version,
  Windows (build, update revision and release, or the Wine version under Proton), the CPU and RAM,
  and at kDataLoaded every graphics adapter with its VRAM and driver version (the NVIDIA number too),
  the game's own marked. DXGI is loaded from the system folder by full path, so a proxy `dxgi.dll` is
  never asked, and no game device is touched.
- **Paths in the log show the user folder as `%USERPROFILE%`**, so a posted log does not name the
  Windows user. Ultralight's own startup lines (its cache folder) are covered too.
- **A Windows user name the ANSI code page cannot spell no longer ends the game at load.** The log file
  was opened by a narrow path, which throws for such a name, and the failure ended the game; it is now
  opened by its wide path, and every logged path is written as UTF-8.
- **The crash telemetry logs every distinct fault, with its stack.** It used to stop after the first
  eight exceptions of a session, which one mod faulting in a loop could spend in a millisecond. It now
  logs each fault site once (up to 64), keyed on the raw address, and under it the faulting thread's
  calls as `module+offset`, up to 23 frames; a call through a null pointer is walked from its caller. A
  stack overflow gets the one line only, and when the overflowed thread has too little stack left to
  write it, another thread writes it a moment later: logging there could overflow it again and kill a
  process that handles it. CrashLogger's own probes while it writes a report are skipped.
- **A `MagelightGPU.dll` from another build is refused.** The GPU backend now reports its C ABI revision,
  the size of Ultralight's draw state and commands, and the Ultralight version it was built against
  (`MgGpu_GetInfo`), and the host compares them with its own. A mod manager could pair this
  `Magelight.dll` with another mod's `MagelightGPU.dll`; one built for another Ultralight SDK reads every
  draw command at the wrong offsets. A mismatch, including any `MagelightGPU.dll` from before 0.31.6, is
  one log line, and pages draw on the CPU instead.
- **No throwaway device behind a `dxgi.dll` proxy (ReShade).** To draw inside dxgi's own Present behind a
  swapchain wrapper (`presentHook: "late"`, or Smooth Motion with engine mode off), Magelight finds it
  through a throwaway device. Behind a `dxgi.dll` proxy that device binds to the proxy, so the search
  could only find the proxy's swapchain again: it is now skipped with one log line, and pages draw in the
  vtable hook.
- Build: the Ultralight headers are a system include (their hundred-odd unreferenced-parameter
  warnings are gone), CommonLib is a precompiled header for the host (an edit to `Magelight.cpp`
  rebuilds in about 8 s instead of 15), CommonLib is built without xbyak, the unused `directxtex` and
  `xbyak` packages (and Xbyak's notice) and the dead colorglass registry are gone, the port declares
  itself static-only, CI restores the vcpkg binary archives of unchanged packages after a manifest
  change and keeps only the archives the build used, and the garbled dashes in CMakeLists.txt (one of
  them in the missing-SDK error) are fixed.

## 0.31.5

Found while testing Magelight against the Ultralight 2.0 beta; every item is a 1.4 fix.

- **The network policy is a Content-Security-Policy now.** Ultralight 1.4 hands the host's request
  hook only `http(s)` loads: synchronous XHR, WebSockets and `file:` reads never reach it, so a
  file-only page could open a WebSocket, a document's synchronous XHR could read any file on the
  disk, and the per-page file pin never ran. The host now writes the mod's policy into every page it
  serves (`CspFor`), stops a main-frame navigation to anything but the view's own HTML files (a
  `file:` SVG or a `data:` document would run with no policy), and keeps the request hook as the
  second line. Loopback is `localhost` and `127.0.0.1` over `http(s)` and `ws(s)`; CSP cannot name
  `127.x.x.x` or `[::1]`, so a page that reached its server at `[::1]` switches to `localhost`. A
  page cannot `fetch()` its own files any more (Vite's `modulePreload` polyfill logs one refusal
  per page; set `build.modulePreload.polyfill = false`, which `@magelight/vite-plugin` does), and
  file: iframes between pages are refused: every `file:///` document shares one origin, so a
  frame would lend a looser mod's policy. Known limit: `<link rel="preload" as="fetch">` still
  sends one GET to any host. The docs now say that pages are not kept out of each other's
  folders: the file system serves the union of the page roots and cannot tell which page asks.
  `QueryCapability("csp")` answers 1.
- **The game's pipeline state survives a Magelight frame.** `StateBackup` now saves and restores the
  index buffer, pixel and vertex shader resource slots 0-3, the vertex constant buffer, the scissor
  rects and the unordered-access views, and captures before `Render` (which creates geometry and
  binds an input layout). A harness run with sentinel state had shown those slots left changed.
- **A missing border segment at `msaa` 4.** The core can name the texture behind the bound render
  target as a draw's source; binding it resolved the target mid-layer, so the layer's last draws
  were lost. The driver skips such a bind.
- **`requestAnimationFrame` runs at the frame rate.** Ultralight's rAF timer (1/60 s) aliased against
  the per-frame pump: 40 callbacks a second on a 60 Hz game, 48 at 144 Hz, with alternating 17 and
  33 ms gaps. `Magelight.json` `animationTimerDelay` (seconds, default `0.001`) sets it. CSS
  animations and transitions were never affected.
- **A runtime from another Ultralight version leaves the host inert** instead of crashing: a mod
  manager can install `Magelight.dll` from one mod over the runtime DLLs of another. The log names
  both versions.
- Comments and docs corrected: Ultralight's own file system has a static MIME table (the registry
  claim was wrong; `.mjs` and query strings are why Magelight has its own), the request hook runs on
  the render thread, and with no `cache_path` WebKit writes page storage under the game root, not in
  memory.

## 0.31.4

- **VR: closing a page with a controller button no longer hands that button to the game.** A page
  closes on the press of the button that closes it (a mod's chord such as Trigger + Y, or the B/Y
  back button), and the game got its menu context and
  controls back while the button was still held, so it acted on it: closing with Trigger + Y also
  did whatever Y does in the game. When a page closes with a controller button down that was
  pressed while the page was open, Magelight's engine menu and the suspended controls now stay
  until those buttons have been up for 100 ms (1.5 s at most; a button resting down from before
  the page opened, or pressed after the close, does not count, and a paused page keeps the game
  paused that long). The log says so: `controls held off until the controller
  buttons are released`, then `controls restored (controller buttons released)`. A load ends the
  hold at once. Flat play is unchanged.
- The VR presenter is now six source files (`src/MagelightVR/`) instead of one; no behaviour change.

## 0.31.3

- **A PC whose last-resort font cannot be loaded no longer turns the UI off.** When none of the
  fonts a page asks for loads, Ultralight falls back to the font loader's last resort (Arial) and
  uses it without checking that it loaded, so on a PC where Arial is missing or cannot be read the
  first such page crashed inside Ultralight. Magelight caught the crash and switched its overlay
  off for the rest of the session, which players saw as the UI randomly turning off. The log shows
  it as `Magelight VEH: exception 0xC0000005 ... (module MgWCore.dll +0xFB7F77)` followed by
  `SEH exception ... in frame work — overlay disabled`. Magelight now checks at startup that the last
  resort loads (Arial, then Segoe UI, Tahoma, Verdana, Calibri, Microsoft Sans Serif, Times New
  Roman) and otherwise uses DejaVu Sans, which `Magelight.dll` carries (about 740 KB), so text
  always has a font. The log names the font in use (`fonts: last-resort font 'Arial'`) and says
  why when Arial had to be replaced.
- **A font in a folder with a non-ASCII name loads.** Ultralight opens font files through the
  ANSI code page, so a font stored under such a name (one installed for a Windows user whose name
  is not ASCII, for example) never loaded. Magelight now reads those files itself.
- **An installed font that cannot be loaded is logged**, once per family (`fonts: '<family>' is
  installed but cannot be loaded`): when Windows' font loader hands nothing over for it, or when
  Magelight read its file itself (the last-resort font, a non-ASCII path) and could not use it. A
  family a page names that the PC does not have stays out of the log, as before.
- `tools/font-test` runs the stock loader and Magelight's against a page on imitations of broken
  systems (no fonts at all, unreadable font files, a font in a non-ASCII folder). The stock loader
  crashes at the field log's offset (`WebCore.dll +0xFB7F77`, checked); Magelight's draws every
  page, and on a normal system it measures the same text the same as the stock one.

## 0.31.2

- **`toggleKey` takes a key name.** `Magelight.json` `"toggleKey"` now accepts the same names as
  `hotkeys` (`"F3"`, `"PageDown"`, `"Insert"`) as well as a DirectInput scancode, and `0` or
  `"none"` turns the toggle key off. A number that is not a key DirectInput reports now logs a
  warning, and one in Windows' F1-F12 key-code range (112-123) names the scancode that was meant: a
  player who wrote `114` for F3 got a toggle key that never fired, with no message. `hotkeys`
  entries get the same warning.

## 0.31.1

- **A mod can recolour Magelight's cursor over its pages.**
  `SetViewCursorTint(view, tint)` takes five colours (the arrow's lit and
  shaded facets, the outline, the hover glow and the I-beam) and the host
  draws its own cursor in them over that view: the same shape, glow,
  press-shrink and sharpness at every resolution, at the player's
  `cursorHeight`, with no image files. The VR laser dot takes the lit colour
  for its core and the outline colour for its rim. A colour with alpha 0 keeps
  the host's and any other alpha is drawn opaque; `nullptr` gives every colour
  back. The view's own cursor images still win; on flat the player's
  `cursorFile` replaces the drawn cursor, and `"cursorForce": true` or
  `"modCursors": false` drop the tint as they drop images. Each tint's cursor
  is built once per resolution and kept (four at a time). C++ only (no
  manifest key or Papyrus call). The cursor art was checked offline (the
  host's colours draw byte-identical to 0.31.0, a tint changes colour only);
  not yet run in game.
- Version gate: 0.31.0 was never released, and its test builds lack parts of
  the 0.31.0 appendix (`SetViewLoadOnShow`, `SetViewCursor`, Papyrus
  `SetCursor` / `ClearCursor`). Gate those, and the tint, on
  `hostVersionNumber >= 3101`, or keep `>= 3100` together with
  `QueryCapability("loadonshow")` / `("cursor")` == 1 as docs/CPP.md does.
  `SetViewFreezeWorld` is in every 0.31.0 build.

## 0.31.0

- **The world can stop rendering behind a fullscreen page.** A mod calls
  `SetViewFreezeWorld(view, true)` once for a view; whenever that view holds
  UI mode with the game paused (`kUIModeFlagPause`), the game is expected to
  show a frozen frame instead of drawing its 3D world. This is the Journal's
  freeze flag without the Journal's `kTopmostRenderedMenu`, which would stop
  Magelight's UI-pass drawing; the flag alone has not been run in game yet.
  How much frame time it gives back is to be measured. The host puts the
  freeze on and takes it off itself: it starts with the pause, and it stops
  before the pause does when the view is unpaused in place, another view
  takes UI mode (the inspector included), UI mode closes, a load starts, or
  another mod lets the game run. The HUD is expected to keep drawing under
  the page, so use it for opaque pages. Papyrus: `SetFreezeWorld(view,
  freeze)`. `QueryCapability("freezeworld")` is 1 on flat Skyrim; on VR the
  call returns `Unsupported` (untested there, so excluded as a precaution). A
  player can turn it off for every mod with `"freezeWorld": false` in
  `Magelight.json`, which also gives back 0.30.6's menu flags.
- `Magelight.json` `freezeWorldSkipCapture` (default `true`): in UI-pass
  composite, meant to keep Magelight's drawing out of the frame the game
  captures as the frozen background, so a translucent page cannot show a
  stale copy of itself underneath. Set it to `false` if a page flickers when
  the freeze starts. No effect with composite `present` or `engine`, or when
  `freezeWorld` is `false`.
- `Magelight.log` notes when the UI pass stops drawing while a page is open
  (its views then draw at Present, which frame generation drops) and when it
  comes back, with the world freeze's state.
- **Page console output in `Magelight.log` is opt-in.** Every `console.log`
  of every page used to be written to the log, and a page that logged its own
  settings put the start of an API key into a log players post with bug
  reports. The log now records a page's warnings and errors only;
  `console.log`, `info` and `debug` lines are written with `"devMode": true`
  or with `"consoleLog": "all"` in `Magelight.json` (`"errors"` keeps errors
  only, `"none"` nothing; an explicit `consoleLog` wins over devMode). Each
  logged message is cut at 2 KB with its full length noted, and a view writes
  at most 20 lines a second, followed by a count of the lines left out. The
  `ConsoleMessage` event still delivers every message, in full, to the mod
  that owns the view, and the devMode error banner is unchanged, so a mod
  that forwards its console lines itself keeps working.
  `QueryCapability("consolelog")` answers what the log records (0 none,
  1 errors, 2 warnings and errors, 3 all), for a mod that wants its own
  lines and should forward them itself when the answer is below 3. There is
  no manifest key or API to turn a mod's lines on: what goes into the log is
  the player's choice. The settings line in the log names the level in effect.
  Not yet run in game or in the desktop harness.
- **Pages load over several frames after a save loads.** The host used to
  start every registered view's page in the frame the world became ready, so
  every page's parse and first script run landed in the same few frames (in
  one field log, 16 views cost about 0.75 s of frames and a 96 ms frame). The
  pages of views that have not been opened now start one per frame, in the
  order they were created, and the next only once the previous page reached
  DOM ready or failed (or 100 ms passed) and the last frame's Ultralight
  update took under `loadBudgetMs` (default 8). A batch lasts at most about
  a second: whatever is still waiting then starts together. A view that is
  visible at creation (`startVisible`), is shown or enters UI mode before its
  page loaded loads at once. DOM ready still arrives some time after
  `CreateView`, never inside it; calls made before it (listeners,
  `InteropCall`, `InvokeJS`, `EvalJS`) are still delivered after it. What
  changes for a mod is how long after a load a page it has not opened becomes
  ready: up to about a second plus the page's own load. A mod that waits for
  DOM ready before it shows a view (or refuses to show it until then) waits
  for the queue too, so showing the view is the way to have it at once.
  `Magelight.log` sums each batch (`staggered load - N views over F frames in
  T ms`). A player turns it off with `"loadStagger": false` in
  `Magelight.json`; `QueryCapability("loadstagger")` says whether it is on.
  Not yet run in game: the frame-time gain and the batch length are to be
  measured, and the batch line is how a test reads them.
- `SetViewLoadOnShow(view, true)` (manifest `loadOnShow`): a view's page is
  not loaded at all until the view is first shown, for panels that are rarely
  opened. It decides only a load that has not started, so call it right after
  `CreateViewEx`, before the world loads; a loaded page stays loaded. Such a
  view's DOM ready comes after its first show. Opt-in: nothing changes for a
  mod that does not call it. `QueryCapability("loadonshow")` is 1.
- A view destroyed before its page loaded is no longer loaded first only to
  be torn down in the same frame.
- **A mod can bring its own cursor.** Until now the cursor was the host's,
  for every view of every mod; only the player could swap it, for one still
  image everywhere (`cursorFile`). A view can now carry its own images, one
  for each page state: `arrow`, `pointer` (over `cursor: pointer`, `grab` and
  `grabbing`) and `text`, each with its hotspot in image pixels, a height at
  1080p, and an opt-in press shrink. A missing pointer image uses the arrow
  image; a missing text image keeps the host's I-beam. Declare it in the
  manifest (`"cursor"` on a view, or at the top level as the default for
  every view of the mod), from C++ with `SetViewCursor(view, &desc)` (one
  call per state, `nullptr` clears) or from Papyrus with `SetCursor` /
  `ClearCursor`. Images are PNG or DDS (anything Windows' image decoder
  reads), at most 256x256, relative to the mod folder (`Data/Magelight/<Mod>/`
  for a page there, else the page's own folder). They decode on a worker the
  first time they are drawn, never inside a frame; until then, and when one
  fails (logged once), the host cursor shows. `QueryCapability("cursor")` is
  1. A mod that sets no cursor gets the same cursor as before; the one
  difference is that a page's hover state is now forgotten when UI mode
  closes (below), so after reopening, the glow over a button waits for the
  first mouse move. None of the cursor changes has been run in game yet.
- **`cursor: none` now means "the page draws its own pointer".** Over a page
  whose CSS cursor is `none`, or a view whose cursor is `"none"`, the host
  draws no cursor on flat (before, the arrow was drawn over the page's own,
  so such a page showed two). The host cursor comes back the moment the
  pointer leaves that view, and every page's cursor is forgotten when UI
  mode closes, so a page cannot leave the player without a pointer. A CSS
  `cursor: url(...)` whose image loaded shows the view's own arrow image
  when it has one (the host cannot read the page's image), else the host
  arrow, as before. Neither SeverActions nor SkyrimNet uses either.
- The player keeps the last word: `"cursorForce": true` in `Magelight.json`
  draws the host cursor (their `cursorFile`, else the drawn art) everywhere,
  over mod images and over pages that hide the pointer; `"modCursors": false`
  ignores mod images but still lets a page that draws its own pointer hide
  the host's. With neither, a view's own cursor wins over its mod's default,
  which wins over the host cursor, so a mod's cursor now shows instead of a
  player's `cursorFile` over that mod's views.
- In VR the laser end stays a dot. With `vr.cursorDot` false it shows the
  view's own image (sized from the panel like the arrow) when it has one,
  else the arrow or `cursorFile` as before; `cursor: none` and `"none"` are
  ignored there, because the laser has to show where it points.
- **Anti-aliased page shapes.** The GPU driver draws pages with 4x MSAA again
  (Ultralight's reference driver uses 8x; Magelight had turned it off).
  Ultralight fills SVG paths and other non-rectangular shapes as plain
  triangles and leaves their edges to MSAA, so without it every curve and
  diagonal was stair-stepped; boxes, rounded corners and text were smooth
  either way. `Magelight.json` `"msaa"` sets the samples (1 off, 2, 4, 8);
  each count above 1 adds that many copies of every page target in video
  memory (about 15 MB each at 2560x1440) while the page exists, hidden or not,
  until the view hibernates: at 4x about 60 MB per full-screen page, plus about
  the same again for each full-size layer the page composites (a
  transform-scaled shell is one). A count the graphics card cannot do steps
  down, and a fractional number such as `8.0` is read. A multisampled target resolves
  into the plain texture the compositor and Ultralight sample, so nothing that
  reads a page changes. `MagelightGPU.dll` gains the optional export
  `MgGpu_SetSampleCount`; an older backend keeps working without MSAA. The
  CPU path (`forceCpu`) is unchanged. `Magelight.log` names the count in
  effect (`MSAA 4x`) and the settings line lists `msaa`. Run in game on flat
  at 4x: SVG edges are smooth.
- `build.ps1` builds into `MG_BUILD_DIR` when it is set (default `C:\b\mgl`).

## 0.30.6

- **A second, Windows mouse pointer after closing a page (fixed).** Leaving a
  page forced the Windows cursor on instead of putting back what was there
  before. On some installs (most likely those where Skyrim does not hold the
  mouse exclusively, such as `bBackgroundMouse=1` in `Skyrim.ini`) it then
  stayed on screen beside the game's pointer until the game window was
  minimized and restored. Magelight no longer touches the Windows cursor at
  all; the game keeps it hidden as it always does. `Magelight.log` now notes
  the cursor's state shortly after the first page open and close of a session,
  and after up to five later closes that leave the Windows pointer over the game.
- **VR: arrows, Delete, Insert, Home, End, Page Down, numpad Enter and numpad
  Divide now type into pages.** These keys were dropped in VR typing, where the
  game's keyboard device feeds the page. Pause is passed on as Pause. (Page Up
  is the host toggle key and leaves UI mode, unless `Magelight.json` sets
  `toggleKey`.)
- **VR: held keys repeat.** A held key sent a key release every frame instead
  of repeating; it now repeats at the Windows keyboard delay and rate, so
  holding an arrow or Backspace moves or deletes as on flat.
- **VR: the numpad types digits with NumLock on**, and Shift, Ctrl and Alt
  reach pages as the same key codes the flat window sends.
- No API changes; the npm packages stay at 0.30.0.

## 0.30.5

- **No UI with Community Shaders frame generation (fixed).** Community Shaders'
  frame-generation swapchain answers `IDXGISwapChain1` with an 18-slot vtable.
  Magelight wrote its Present1 hook into slot 22, past the end, over the
  interface id that swapchain's `GetDevice` compares. `GetDevice` then failed,
  and the renderer gave up at start ("render-thread init failed"). On other
  Community Shaders versions the same write broke the device interfaces other
  plugins ask for, a crash risk. Magelight now checks that IDXGISwapChain1's
  slots are code before patching. A swapchain whose vtable is short, or that
  refuses its device, is treated as untrusted:
  - no Present1 hook and no late composite;
  - the engine's device when the swapchain refuses its own;
  - the overlay drawn into the game's own framebuffer view, which is
    Community Shaders' UI buffer while frame generation runs, so pages
    stay sharp and are not interpolated;
  - a back buffer never released unless the swapchain gave a reference (an
    over-release freed the game's buffer on Community Shaders 1.6-1.8.3).
- **NVIDIA Smooth Motion: pages show steadily instead of freezing the game.**
  Behind Streamline the swapchain hands out its own wrapper device, and
  Magelight drew with it; under Smooth Motion (the driver's frame generation,
  `NvPresent64.dll`) mixing those wrappers with the engine's own objects
  removed the graphics device, and the game froze until it was killed. With
  Smooth Motion loaded, Magelight now runs in engine mode: it renders with the
  engine's own device and context and draws from the engine's end-of-frame
  call into the target the engine has bound, never at Present, so Smooth
  Motion's generated frames carry the page too. `Magelight.json`
  `"composite": "engine"` forces the mode on any flat setup. If a game
  version moves that engine call, it falls back to drawing late, inside dxgi's
  own Present (pages flicker, nothing freezes; not behind an ENB or ReShade
  `d3d11.dll`).
- **A lost graphics device stops the overlay.** Magelight checks the device
  after every frame; once it is gone it logs the reason, turns the renderer off
  and drops UI mode, so the game is never left paused under a menu that cannot
  draw.
- **A UI pass with nothing bound hands pages to Present.** Thirty passes in a
  row with no render target switch the composite to Present for the session,
  rather than leaving an open page invisible.
- **A disabled renderer says why.** Every failed start step is logged (a device
  call with its HRESULT),
  and the reason travels with the `RenderDead` event and the `RenderDead` error
  text of `CreateViewEx` and `RequestUIMode`. A HUD notice pointing to
  `Magelight.log` shows once the HUD is up.
- The log names the present layers it recognises: NVIDIA's driver present
  layer (Smooth Motion), Streamline, Community Shaders' frame-generation proxy,
  and Skyrim Upscaler.
- No API changes; the npm packages stay at 0.30.0.

## 0.30.4

- **Pages invisible with NVIDIA Streamline upscaling (fixed).** Behind
  Streamline's swapchain (`sl.interposer.dll`: Community Shaders' and Open
  Shaders' DLSS and frame generation), a page opened (sound, paused game) but
  never showed, because frame generation drops what is drawn at Present.
  `composite` `auto` now draws in the game's UI pass when the game swapchain is
  Streamline's, not only when Skyrim Upscaler is loaded.
- **Two cursors at once with the UI-pass composite (fixed).** Only the Windows
  cursor was ever hidden; the game's own menu cursor kept drawing, under the page at
  Present but on top of it in the UI pass. Its cursor movie is now transparent while
  a page has the mouse (any reskinned cursor too) and visible again on exit. (The
  Windows cursor was not restored on exit but forced on; fixed in 0.30.6.)
- **A new cursor, drawn in code.** The flat cursor is a faceted steel arrowhead
  rasterized at the exact size it is drawn, so it is crisp at any resolution, and
  it follows the page: a brass glow fades in over anything clickable (CSS
  `cursor: pointer`), it shrinks while you click, and it becomes an I-beam over
  text. It is 24 px tall at 1080p (was 36): 48 px at 4K. The College pin image
  (`cursor.png`) no longer ships; `Magelight.json` `"cursorFile"` still loads your
  own image (its `cursorHotspotX/Y` now default to 0, the top-left pixel), and
  `"cursorHeight"` still sets the size. In VR with `"cursorDot": false` the laser
  end shows the plain arrow instead of the pin.
- No API changes; the npm packages stay at 0.30.0.

## 0.30.3

Three fixes for 0.30.2.

- **Crash at startup with Community Shaders, or minutes into play with ENB or
  an upscaler (fixed).** 0.30.2 asked the game's swapchain for its device on
  every frame, to skip swapchains on other devices, and released it. A swapchain
  wrapper that hands the device out without adding a reference lost one of the
  game's own each time, and the device was freed: within a second at a loading
  screen, about 8 minutes into a loaded game (an access violation in
  `d3d11.dll`, with or without `Magelight.json`). The vtable hooks now compare
  the swapchain with the game's own; only the dxgi detours, which see dxgi's own
  swapchain, ask for its device.
- **Crash at startup with ENB (fixed).** Behind a swapchain proxy (ENB's or
  ReShade's `d3d11.dll`, Skyrim Upscaler), 0.30.2 created a throwaway Direct3D
  device to find dxgi's own Present, and with ENB that killed the game with no
  crash log. `presentHook` `auto` now draws in the vtable hook behind a proxy, as
  0.30.1 did; only `"presentHook": "late"` still looks past one.
- **Pages cut off at low resolutions (fixed).** Below a device scale of 1,
  Ultralight drew only the top-left part of a page (scale squared of it: 64% at
  0.8), which hit screens under about 1067 pixels tall. `ViewDesc::uiScale` and
  `SetViewScale` now clamp to 1.0..3.0 (was 0.5..3.0) and log the raise; a page
  that wants to be smaller scales itself with a CSS transform.
- No API additions; the npm packages stay at 0.30.0.

## 0.30.2

Compatibility with mods that wrap the game's window or its frame output: a crash fix, and the
pages drawing behind upscalers and frame generation.

- **Crash with mods that subclass the game window (fixed).** Skyrim's window is
  ANSI, and many SKSE plugins subclass it with `SetWindowLongPtrA` and call the
  previous procedure directly. Magelight's input subclass is a Unicode one, so
  such a plugin got a handle it could only call through `CallWindowProc`, and a
  direct call crashed inside USER32 (an address like `0xFFFF...`). An ANSI shim
  now sits on top of the input subclass and hands every later subclass a real
  function.
- **Pages behind another Present hook.** Magelight now also hooks `Present1`,
  and when another plugin hooked Present first (an upscaler, a camera mod), it
  draws inside dxgi's own Present instead, after that plugin, so nothing draws
  over the pages. Behind a swapchain proxy it finds dxgi's own Present through a
  throwaway swapchain. It steps back to the plain hook when that Present is never
  reached. `Magelight.json` `"presentHook"`: `auto` (default), `late`, `vtable`.
- **Pages with Skyrim Upscaler and frame generation.** Skyrim Upscaler's HUD Fix
  keeps the game's UI apart from the scene and drops anything drawn at Present,
  so the pages opened (sound, paused game) but stayed invisible. Magelight can now
  draw the pages in the game's own UI pass: an invisible engine menu, open only
  while a page the player can click is visible, draws them into the UI's render
  target. When that pass does not run (loading screens, the console's `tm`), the
  pages are drawn at Present again within two frames. Click-through HUD pages
  still draw at Present, so they stay hidden behind the HUD Fix: the menu would
  keep Escape from opening the Journal for as long as one is up. `Magelight.json` `"composite"`: `auto`
  (default: the UI pass when Skyrim Upscaler is installed, never on VR),
  `present`, `ui`.
- **Diagnostics.** The log names the plugin whose Present hook Magelight found,
  the game swapchain (size, format, swap effect, flags), each swapchain presented
  and the plugin that presented it, and the UI-pass render target; every ten
  seconds it counts presents to swapchains other than the game's, while there are
  any.
- Third-party: MinHook (BSD-2-Clause), in `NOTICES.txt` and
  `THIRD_PARTY_LICENSES.txt`.
- No API changes; the npm packages stay at 0.30.0.

## 0.30.1

A fix for a hang on Skyrim VR, and the API call that lets a mod avoid the same one.

- **No more SKSE task posts from inside Present.** On Skyrim VR, SKSE also
  drains its task queue on game job threads and holds the queue's lock until
  the queue is empty. Magelight posted game-thread work straight to SKSE from
  inside the game's Present (GameThread events, EvalJS results, the Papyrus
  tier's events, sounds and cursor work) and from the main thread's input,
  window-message, engine-menu, SKSE-message and Papyrus handling. Such a post waited for that lock, and when the job
  being drained waited for the frame to finish, the game froze for good. It
  showed on the first load of a large save, when every view loads in the same
  frames as the save's post-load work. Those entry points now hold a scope,
  and every post made inside one goes to a queue that a host thread hands to
  SKSE, in order. Posts made elsewhere (inside SKSE tasks, from other threads)
  go straight to SKSE as before, so work a mod sequences
  after a UI-mode call keeps its order.
- **`PostGameTask(fn, user)`** (v4, gate 3001). The same handoff for mods: call
  it instead of SKSE's `AddTask` from a JS listener, a VR callback or, for a
  `RenderThread` mod, an event or EvalJS result.   Hang-safe from the host's
  callbacks; anywhere else it posts straight to SKSE, so a mod's own
  main-thread entry points still need their own handoff. A fault in `fn` is logged with its module
  and skipped. On an older host, post from a thread of your own. The threading
  contract in `MagelightUI_API.h`, [docs/CPP.md](docs/CPP.md) (with an example)
  and the C++ examples now say so.
- The cursor re-assert that follows a UI-mode entry no longer hides the
  cursor after an exit that landed first.
- **Stall watchdog.** The first stall sample of a session now logs every other
  thread's stack too (up to 64 threads, 24 frames each), so a hang names the
  thread holding things up, not only the one waiting. Each walk stays inside
  that thread's own stack.
- The npm packages stay at 0.30.0: the page contract did not change.

## 0.30.0

Three breaking changes to the sandbox, made before the first public release
because tightening them later would break mods that had come to rely on
them. No fields reordered; `NetworkPolicy` gains a value and `Magelight.psc`
one native.

- **Changed: the release is three plain zips, not a FOMOD.** The main
  download is the runtime alone, in the game's Data layout, so a mod
  manager installs it with no options to get wrong; the Web Inspector
  and the host's dev pages ship as `MagelightUI-<ver>-DevTools.zip` and
  the example mods as `MagelightUI-<ver>-Examples.zip`, both for mod
  authors. `tools/package.ps1` replaces `package_fomod.ps1`, and the
  `fomod/` folder is gone.
- **Breaking: network access is file-only by default.** A page reads files
  under its own mod folder and the host's runtime dir and reaches nothing
  over the network. Before 0.30.0 every page could fetch `http(s)` on
  loopback (`localhost`, `127.x.x.x`, `[::1]`) with no opt-in, so a
  data-only manifest mod could talk to any service running on the machine.
  A mod that relied on its own local server now opts in, per mod:
  - C++: `SetNetworkPolicy(mod, NetworkPolicy::LoopbackOnly)` for loopback,
    `NetworkPolicy::Any` for any host and scheme (unchanged), and the new
    `NetworkPolicy::FileOnly` for the default. The enum is now
    `{ LoopbackOnly = 0, Any = 1, FileOnly = 2 }`; the existing values keep
    their numbers. Gate `FileOnly` on `hostVersionNumber >= 3000`.
  - Manifest: a top-level `"network": "file"` (the default) or
    `"loopback"`. `"any"` is refused with a log line: internet reach stays a
    plugin's call.
  - Papyrus: `bool Magelight.SetNetworkPolicy(string modId, string policy)`
    takes `"file"` or `"loopback"` (any case) for a script-owned mod;
    `"any"`, an unknown word or a plugin-owned mod returns false.

  Each change is logged once per mod. Views created through the v1-v3
  `CreateView` belong to no mod: they are file-only now and cannot opt in.
  A page that needs loopback or `Any` must be created with `CreateViewEx`
  under a mod registered through v4 `RegisterMod`.
- **Breaking: the Papyrus tier acts only on script-owned mods.** A mod
  registered through the C++ API (`RegisterMod`/`RegisterModEx`, including
  a manifest mod a DLL adopted) is plugin-owned; a mod registered by
  Papyrus `RegisterMod`/`CreateView`, or declared by a manifest no DLL
  adopted, is script-owned. Papyrus `RegisterMod`, `CreateView`,
  `ReleaseUIMode` and `SetNetworkPolicy` refuse a plugin-owned slug (false
  or 0, one log line), and `DestroyView`, `ShowView`, `RequestUIMode`,
  `ReloadView`, `Call`, `Eval`, `EvalAsync`, `BindHotkey`, `SetCutout`,
  `SetHibernate`, `RegisterListener` and `PlaySound` do nothing (false or 0)
  on a plugin-owned mod's view. `FindView`, `IsVisible`, `IsUIModeActive`,
  `GetUIModeView`, `GetLastError`, `GetVersion`/`GetVersionString` and
  `IsReady` still answer for any mod. Before 0.30.0 a script could reuse a
  plugin's slug and create views under it (inheriting its network reach and
  storage), and could drive, `Eval` into and read the storage of any
  plugin's views. Among script-owned mods nothing changes: Papyrus cannot
  tell scripts apart, so any script still drives any script-owned mod's
  views, and their page storage is only as private as the script tier.

  Storage jars are shared by name, so the same refusals cover a
  script-owned mod whose jar a plugin uses: a manifest mod with
  `"session": "default"` (the jar of every v1-v3 view), a mod whose
  modId equals a plugin's custom `sessionName`, or a mod whose jar a plugin
  used in an earlier session: the host records every jar a plugin uses (its
  modId or its custom session name) in `Magelight-cache\plugin jars.txt`
  and keeps scripts out of those jars in later sessions, even with that
  plugin uninstalled, since the jar's data stays on disk. A manifest whose
  modId equals a plugin's custom session name is refused at load, and a plugin
  registering a session a script-owned mod already uses is warned in the
  log. A relative `CreateView` path must now exist under
  `Data/Magelight/<modId>/` (it used to fall back to the host's runtime
  folder). Each refusal is logged once per function and target, not once
  per function.
- **Breaking: a manifest's `modId` must equal its folder name** (letter
  case aside). A manifest naming another `modId` is not loaded, and the log
  names its path; leave `modId` out or give the folder's name. A folder
  whose name is not a valid slug (`[A-Za-z0-9_.-]`, 1..32 characters;
  `My HUD`, say) can no longer be rescued with an explicit `modId`: rename
  the folder. Before 0.30.0 a manifest in any folder could claim any slug,
  and a plugin registering that slug later adopted its views. A manifest
  now claims only its own folder's slug; the folder is the identity (see
  docs/MANIFEST.md).
- **Fixed (security): a page acts only as its own view.** The native
  bridge took the view id from the page's own argument, so a page could
  call `__mlNative('<another view id>', ...)` and fire that view's JS
  listeners (which then ran with that view's id), play sounds or change
  its Escape capture as it, and send keys through the VR keyboard's
  channel into whichever page held UI mode. A script could reach any
  plugin listener this way by evaluating that call in a page of its own.
  The bridge function now carries its page's view id and refuses a call
  made as any other view; only the host's keyboard page may send keys.
- **Fixed (security): the inspector is sandboxed like a page.** The
  DevTools view `ShowInspector` opens had no request filter, so it could
  read every file the host serves (its runtime folder, every mod folder
  under Data\Magelight and every registered page folder) and reach any
  host. It now reads only the host's runtime
  folder (where its own files are) and the inspected page's folder, and
  reaches nothing over the network.
- **Fixed: a view no longer keeps a stale network level** when
  `SetNetworkPolicy` runs while another thread creates a view of the same
  mod (Papyrus calls now run on parallel VM threads).
- **Fixed: a listener registered after the page loaded no longer replaces
  `window.magelight`.** A late `RegisterJSListener`/`RegisterJSListenerEx`
  or Papyrus `RegisterListener` (from a DOM-ready handler, or on every game
  load) re-ran the whole page bridge, which built a new `window.magelight`.
  `@magelight/sdk` and every `magelight.on` subscription stayed on the old
  object, so `useChannel`, `useUIMode` and host events stopped arriving from
  then on. The bridge core and its document listeners now install once per
  page; a later registration re-creates `__mlNative` and every listener's
  `window.<name>` shim, and keeps `window.magelight` and its subscriptions.
- **Fixed: `data-ml-sound` click sounds no longer repeat.** The same re-run
  added the click delegation again, so each late registration made a click
  play once more.
- **Changed: `magelight` and listener names starting `__` are the
  host's.** A listener under such a name replaced part of the host's page
  script (`window.magelight`, `__mlNative`, the reserved channels) and broke
  the page. `RegisterJSListenerEx` now returns `InvalidArgument` for them
  (`GetLastErrorMessage` says why), the v1-v3 `RegisterJSListener` drops
  them, and Papyrus `RegisterListener` returns false; the log names each
  refused name once.
- **Changed: example and doc hotkeys moved off the game's own keys and off
  each other.** F5 is Skyrim's Quicksave, F9 its Quickload and F12 Steam's
  screenshot key, and a HUD toggle leaves the key press to the game too.
  `Magelight.Badge`: badge F6, panel F7. `Magelight.ReactConfig` stays F8
  and the CppPanel example F13. The README Quick Start uses F11, the
  `create-magelight-view` template F10 and the docs/PAPYRUS.md minimal
  example Home (DIK 199). PageUp (DIK 201) is the host's default toggle key
  and is refused as a mod hotkey.
- **Fixed: a `<label>` wrapping its control plays its `data-ml-sound`
  once.** The label re-dispatches the click on the control, which played
  the sound a second time.
- **npm packages (0.30.0).** `@magelight/sdk`'s ESM import specifiers carry
  `.js`, so it loads under native Node ESM and `moduleResolution: nodenext`.
  `host.sound` no longer falls back to `send('__sound')` on hosts before
  0.29.0 (they have no such channel and logged a warning per call).
  `@magelight/react`'s `HostGate` installs the browser mock before its first
  check, so a page in a plain browser renders instead of the fallback. The
  `create-magelight-view` template dedupes React, so a `--local` scaffold
  no longer loads two copies and renders blank.
- **Packaging.** The standalone zip writes
  `SKSE/Plugins/Magelight/VERSION.txt`, the stamp SeverActions writes into
  its bundled copy. The host's test pages (`views/app`, `views/probe`,
  `views/*.html`, used only by the `demoViews` and `imageProbe` settings)
  moved from the required core to the Developer Tools group.
  `THIRD_PARTY_LICENSES.txt` is also at the root of the zip. `build.ps1`
  refuses an Ultralight SDK other than the build of record
  (`1.4.0b.081c48b`).
- **Example: `Magelight.InspectTarget`.** Its native is now
  `bool Open(Actor)`, which fills, shows and focuses the plugin-owned view
  (it was `Fill`, with the script showing the view, which 0.30.0 refuses).
- **Docs.** Papyrus ModEvent handlers take the standard four arguments
  (`string eventName, string strArg, float numArg, Form sender`); the
  two-argument form documented before does not match what the host sends.
  The host keeps mods, views, listeners and hotkeys in memory only, so a
  Papyrus mod registers again on every game load and finds its views with
  `FindView` rather than a saved id. JS listener callbacks
  (`RegisterJSListener`/`RegisterJSListenerEx`) run on the render thread,
  not on the mod's callback thread: copy the argument and `AddTask` before
  touching game state.

## 0.29.0

Two functions appended to the v4 table; one new capability.

- **Runs on Skyrim 1.7.99 / 1.7.104.** The CommonLib pin moved to MinLL/CommonLibVR
  4.39.5, which reads the format-5 address library the 1.7.99+ runtimes ship; earlier
  builds could not load on them. No API change; the VR build is unaffected.
- **UI sounds.** Ultralight has no media stack — `<audio>` and Web
  Audio do nothing — so the host now plays through the game's
  own audio (`BSAudioManager`, game thread), which also respects the player's
  UI volume. Names are the vanilla `UIMenu*` descriptors — `ok`/`click`,
  `cancel`, `prevnext`, `focus`/`hover`, `open`, `close`, `inactive`, resolved
  by FormID (VR has no reliable EditorIDs) — or `Plugin.esp|0xFormID` for any
  SNDR a mod ships — and every vanilla `UI*`/`ITM*` descriptor by EditorID
  (`UIJournalOpen`, `UISelectOn`, `ITMGoldUpSD`: 134 names from a generated
  table, so a page can pick the exact sound the vanilla menu uses there);
  `none` opts an element out. An unknown name logs once and stays silent. Four ways in:
  the markup convention `data-ml-sound="click"` / `data-ml-sound-hover="focus"`
  (the injected bridge delegates both; hover throttled to one per ~60 ms per
  view, page-driven sounds only while the view is visible); the page verb
  `magelight.sound(name)` (SDK `host.sound`, React `useSound()`); the C++
  `PlayUISound(view, name)` and Papyrus `Magelight.PlaySound(view, name)`; and
  per-view open/close sounds on UI-mode enter/exit — `SetViewSounds(view, open,
  close)` or manifest `"sounds": { "open": "open", "close": "close" }`, off
  unless asked for. `QueryCapability("sound")`. No file playback by design
  (SECURITY.md).
- **Flat cursor a little smaller.** Default `cursorHeight` 44 → 36 px at 1080p (still scales
  with resolution; `Magelight.json` overrides as before). VR's `vr.cursorScale` is unchanged.
- **Only visible views are rendered.** The present loop calls `Renderer::RenderOnly`
  with the visible views instead of `Render()`, which painted every dirty page —
  a hidden popup with a spinner or a closed dashboard with a blinking caret was
  repainted every frame whenever any other view kept the loop rendering. Hidden
  pages keep their dirty flag and paint on their next Show.
- **VR: the built-in B/Y exit yields to a mod that bound B/Y.** While a view is
  in UI mode, B/Y on either controller leaves UI mode (0.17.3). When the view's
  own mod has bound B/Y as a VR hotkey (bare or chorded, `BindVRHotkey` /
  `BindVRHotkeyCallback` / manifest `vrHotkey`) the built-in exit now stands
  down and the binding alone decides — before, one Grip+B/Y press ran both, and
  whichever game-thread task landed first decided whether the menu closed or
  closed-and-reopened 12 ms later (SeverActions, Skyrim VR field log
  2026-09-12: the menu could not be dismissed). Views whose mod did not bind B/Y
  keep the built-in way out. New internal `VR::ViewBindsButton`; no ABI change.
- **Removed: the PrismaUI compatibility surface.** The `PrismaVR_DeliverChar`
  / `PrismaVR_DeliverVKey` DLL exports are gone (OpenComposite's keyboard
  reaches a focused page through the window message instead);
  `Magelight_DeliverChar` / `Magelight_DeliverVKey` remain. The
  `window.__prismaNativeImeFocusChanged` page shim is gone too: the bridge
  detects text-field focus by itself, and a page that still calls the
  global unguarded now throws.

## 0.28.2

One function appended to the v4 table.

- **Per-mod network policy.** `SetNetworkPolicy(mod, NetworkPolicy::Any)` lets a
  mod's pages reach any host over any scheme — the reach a page has in a browser —
  for that mod only; every other mod keeps file + loopback. Set
  it once after `RegisterMod`; it covers views created before and after, and the
  log names the mod that opted in. `QueryCapability("networkpolicy")`. Added for
  SkyrimNet's dashboard (model catalogs on openrouter.ai, presets and plugin
  indexes on raw.githubusercontent.com, whatever the user set as provider).

## 0.28.0

The host-side prerequisites for running SkyrimNet's in-game dashboard on
Magelight. No fields reordered; six functions appended to the v4 table.

- **Loopback allowed.** Pages may fetch `http(s)://127.0.0.1`, `localhost`
  and `[::1]` (a mod's own local server); every other network request stays
  refused. `QueryCapability("loopback")`.
- **Escape ownership.** `SetEscapeCapture(view, true)` (or, from a page,
  `magelight.send('__escapecapture','1')`) delivers Escape to the page as a
  key instead of leaving UI mode — a modal or an editing control closes
  itself. Honoured on both Escape paths (window proc on flat, the input sink
  on VR).
- **Inspector API.** `ShowInspector(view, show)` / `IsInspectorVisible`.
- **View order.** `SetViewOrder` / `GetViewOrder` (explicit z within the
  layer; `RaiseView` still means "above everything").
  `QueryCapability("vieworder")`.
- **Scroll step.** `SetScrollStep(view, px)` — pixels per wheel notch.
  `QueryCapability("scrollstep")`.
- **Keyboard mute drains DirectInput.** While a page has focus on flat, the
  keyboard mute now drains the device's buffered queue each poll instead of
  skipping the poll — keys typed into a page no longer replay into the game
  (journal, map) the moment the menu closes.
- Console messages need no new API: they already arrive as the
  `ConsoleMessage` host event (level, line, text).


## 0.27.0

- **Native IME (CJK input).** The window's
  IME context attaches only while a text field in the UI-mode view has focus
  (the bridge detects focus, so pages need no code) and detaches otherwise,
  so gameplay keys never raise a composition. Composition text is drawn
  inline in the field (it rides as the selection; the commit arrives as
  ordinary characters and replaces it, a cancel deletes it). The OS candidate
  list opens at the caret the page reports. Keys the IME consumed
  (VK_PROCESSKEY) are swallowed before the page sees them, so Enter, Space
  and Escape mid-composition go to the IME, not to your handlers. Characters
  outside the BMP arrive as one event instead of two broken halves.
  `magelight:ime` window event `{state, text}` for
  indicators; `QueryCapability("ime")`. Flat only.


## 0.26.12

- **VR: the laser-end pointer is a point.** A small white disc with a dark
  rim replaces the 32px arrow sprite at the end of the laser, drawn at
  `vr.cursorScale` x the view height (default now 0.012, was 0.05; floor
  0.004) with a centred hotspot. `"cursorDot": false` in the `vr` block
  brings the arrow (or your custom cursor PNG) back. The desktop cursor is
  unchanged.


## 0.26.11

- **RequestUIMode retargets the pause flag on a same-view re-request, in
  place.** A mod that already holds UI mode on a view can re-request it with
  or without `kUIModeFlagPause` to unpause / pause the game without leaving
  the mode: the live focus menu's `kPausesGame` and the engine's pause
  counter are adjusted directly. Cursor, controls and text entry are
  untouched, and no menu is hidden or re-shown — 0.26.10 did it by hide +
  show, and a holder's close detection read that as the engine taking its
  menu away (SeverActions auto-closed on the spot); withdrawn. Before 0.26.10
  the re-request returned Ok and silently kept the old pause. Internal
  `SetUIModePause`.

## 0.26.9

- **Real device scale.** `ViewDesc::uiScale` is Ultralight's device scale
  (the page's `devicePixelRatio`), and `SetViewScale(view, scale)` changes
  it on a live view; the render thread applies it. Clamped 0.5..3.0; cutout
  and image rects are in view pixels (CSS px x scale). Gate on
  `hostVersionNumber >= 2609`.

## 0.26.8

- **`FindView(mod, name, &id)`** appended to the v4 table — the C++ twin of
  the Papyrus FindView, for driving a manifest-declared view from a DLL.
  Gate on `hostVersionNumber >= 2608`.
- Manifest robustness (a mistyped scalar warns and falls back instead of
  aborting the file; unknown keys are logged with a did-you-mean) and the
  `MagelightUI_Mod.h` header-only wrapper.

## Runtime / packaging (no ABI change)

- **0.28.7** — vcpkg baseline moved from 2022-12-20 to 2025-12-12 (`ee12231b`, the commit upstream CommonLibSSE-NG 4.17.0 builds against): fmt 9.1.0 → 12.1.0, spdlog 1.11 → 1.16, DirectXTK/DirectXTex 2022 → 2025-10-27, xbyak 6.60 → 7.28, nlohmann-json 3.11 → 3.12. fmt 9.1.0 no longer compiles on MSVC 14.51 (VS 18's STL removed `stdext::checked_array_iterator`), which broke CI and would have broken the next local Visual Studio update; the overlay port now carries upstream's dependency floors so the library can't be paired with 2022 dependencies again. No source changes were needed; CI builds on the VS 18 image again.
- **0.28.6** — trust-boundary hardening (no ABI change). Slug validation refuses dot-only values, a trailing dot and the Windows device basenames (CON, PRN, AUX, NUL, COM1-9, LPT1-9) — a manifest-only mod could point its session storage outside the cache root. Papyrus `CreateView`: an absolute `htmlPath` must resolve inside the game root; a non-absolute one must be genuinely relative (no root name or root directory — a root-relative or UNC path replaces the base on join) and free of `..`, and the probed file must still sit inside `Data\Magelight\<modId>\`; the C++ tier keeps unrestricted absolute paths. Mod-supplied view and listener names are JSON-quoted before landing in generated page script. The trust model is documented (`docs/CPP.md`, `api/MagelightUI_API.h`): views are addressable, not owned.
- **0.28.5** — review fixes: the stall watchdog's heartbeat is stamped at the present hook's entry, so loading screens and menus (which present from a foreign thread) no longer read as stalls and burn the sample budget; the watchdog captures the thread context under suspension and walks the stack only after `ResumeThread` (the walk takes ntdll function-table locks a suspended thread may hold); `SetViewScale` is applied by the render thread instead of re-laying out WebKit on the caller's thread; the loopback allow-list accepts `127.x.x.x` as a dotted quad only (a `127.` hostname prefix passed); the 0.26.11 pause retarget does its `RE::UI` work on the game thread; the engine `Cancel` path honours `SetEscapeCapture`; the 0.28.0 view setters share the v4-view gate and record a `GetLastErrorMessage` on refusal; `GetViewInfo` returns the live `uiScale`; `host.caps` gains `networkPolicy` and the header/mock lists are synced; manifest `vr`/`vrHotkey` blocks use the non-throwing reads; `MagelightUI_Mod.h` compiles (`DomReadyFn`) and its snippet names a real key (F13, 0x64).

- **0.28.4** — a hibernated view keeps its controller binding. Hibernation (a view hidden past its `SetViewHibernate` budget) released the overlay through the same path a destroy takes, and that path also dropped the view's VR hotkey — so a popup bound to a chord went deaf 30 s after it was last hidden and only answered again after a rebind (SeverActions' quick wheel: worked once per session or per rebind, then never). Only a destroy unbinds now; the chord fires on the dormant view and wakes it.
- **0.28.3** — stall watchdog: when no frame has been presented for 1.5 s while the world is live, the thread that presented the last frame (and the main thread, if different) is suspended, its stack walked with the OS unwinder, resumed, and the frames logged as `module+offset` — a process dump's headline, captured automatically, for the freezes and soft stalls testers cannot otherwise document. One sample per 5 s, 12 per session; `Magelight.json` `"stallWatchdog": false` disables, `"stallThresholdMs"` tunes.
- **0.28.1** — a page living OUTSIDE `Data\Magelight` (an absolute path, e.g. a dashboard shipped under another mod's own folder) now actually loads: the per-view pin already granted its own folder, but the view-blind file-system layer beneath it only served `Data\Magelight` and refused every read, so the view came up empty. That layer now serves the union of registered page roots.
- **0.26.7** — review fixes: VR chord latch/debounce/seed correctness, laser hit-test clamp, thread-safe `GetPlacement`, `SetViewVRPlacement(nullptr)` restores the layer default, `EvalJS` context no longer leaks on view destroy.
- **0.26.5** — `Magelight.json` `fontHinting` / `fontGamma` (text rasterization tuning).
- **0.26.x** — `tools/package_fomod.ps1 -Tester` (runtime-only zip); the probe page moved behind `-Examples`.

For the full commit history see the git log; the API contract itself lives in `api/MagelightUI_API.h`.
