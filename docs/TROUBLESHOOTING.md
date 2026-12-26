# Troubleshooting

Everything below starts in **`Magelight.log`**, in `Documents\My Games\<game>\SKSE\`, where
`<game>` is `Skyrim Special Edition` (Steam SE/AE), `Skyrim Special Edition GOG` (GOG) or
`Skyrim VR`. On a PC whose Documents folder is in OneDrive, that is
`OneDrive\Documents\My Games\...`. The host logs one line per view it creates, per manifest it
reads, per page that fails to load, and per hotkey press. Read it before anything else, and copy
it before you start the game again: each launch overwrites it. Line one names the running
version (`Magelight v1.12.5 loading`). The lines after it name the game (SE, AE or VR, its version and
SKSE's), Windows (or the Wine under Proton), the CPU and RAM, and, once the game's data has loaded,
every graphics adapter with its driver version, the one the game renders on marked. Paths in the
log show your user folder as `%USERPROFILE%`. Each line starts with the date and time, a level
letter (`I`, `W`, `E`) and the thread id.

## Nothing from any Magelight mod appears

- **`the Ultralight runtime under ... is version '...', but this Magelight.dll was built for ...`**
  (0.31.5): a mod manager paired `Magelight.dll` from one mod with the runtime DLLs of another
  (two mods bundle Magelight and neither wins every file). The host stays off for the session
  rather than running a runtime it was not built for. Let ONE copy win every Magelight file: in MO2
  the newer copy lowest in the left pane.
- **`failed to load <runtime DLL> (GetLastError=126)`**: Windows could not load the Ultralight
  runtime. With no Visual C++ redistributable at all the line names `Magelight1Core.dll` (the
  first one loaded); with an old one it usually names `MgWCore.dll`. First check that `Magelight1Core.dll`, `MgWCore.dll` and
  `Magelight1.dll` are in `Data\SKSE\Plugins\Magelight\` (a missing file gives the same code;
  a leftover `MgACore.dll` from an older install is never loaded and does no harm). If they are, install or repair the **Microsoft Visual C++ Redistributable
  2015-2022 (x64)**, latest version: the runtime needs `MSVCP140_2.dll` and
  `VCRUNTIME140_1.dll`, which older builds of it lack.
- **`Ultralight runtime not found — overlay disabled this session`**: the runtime folder is
  missing or incomplete. Reinstall Magelight UI, and if another mod also ships Magelight, see
  "Two copies of Magelight" below.
- **Pages open (the game pauses, the sound plays) but nothing shows, with an HDR back buffer** (1.9.3): Community
  Shaders' HDR keeps the game's UI in a buffer of its own and copies its finished HDR picture over the whole back
  buffer at Present, which erased pages drawn there. Pages drawn at Present now go into that buffer, with the game's
  menus: `the back buffer is HDR (format 24) and the game's UI draws into a separate ... target`. The warning
  `the back buffer is 10-bit or float ... views draw into the back buffer` with an HDR mod on means it has
  no such buffer; send the log.
- **Dark, see-through parts of pages show solid black with Community Shaders' HDR or frame generation** (1.9.3):
  both swap the blend states the game's context is given, which breaks page frames replayed there. Magelight then
  logs `the game's context replaces the blend states it is given` and `pageGpu async needs a game context that
  keeps its blend states ... - using a deferred context`. If HDR was turned on in game after the page thread
  started, restart the game. Without the page thread (`pageThread` false, or the log's `the page thread is off`)
  pages draw on that context and can still show black.
- **No `Magelight.log` at all**: SKSE did not load the plugin. Check the requirements for your
  runtime (SKSE64 or SKSEVR, and the matching Address Library) and SKSE's own log.

## Blank page?

The number one question for any web-in-game UI. In order of likelihood:

1. **The page did not load.** Look for `view N page '...' missing — inline banner fallback` or
   `view N FAILED to load - ...` (the mod also gets a `ViewLoadFailed` event). The path is
   printed exactly as resolved. Manifest and Papyrus paths are relative to the mod folder (a
   Papyrus page that is not there is refused); C++ paths are relative to
   `Data/SKSE/Plugins/Magelight/` unless they start with a drive letter.
2. **Vite put `crossorigin` on the script tag.** Over `file://` the page origin is null and the
   module is refused silently. Use `@magelight/vite-plugin`, or strip the attribute and set
   `base: './'` yourself.
3. **Modern syntax.** Ultralight's WebKit (615, in 1.4 and 2.0) parses through `es2022`; newer is
   unverified. Target `es2022` (the vite-plugin's default) — and do not lower the Ultralight
   SDK without dropping to `es2019` (1.3-era WebKit 610 rejected `?.`/`??`).
4. **A JS exception during mount.** With `"devMode": true` in `Magelight.json` it paints a red
   banner on the page; with or without it, it is in the log as `[view N console/ERROR]`. An
   exception thrown inside a call the mod made into the page is logged by the call that ran it
   (1.5.0): `[view N InvokeJS/ERROR]` (C++ `InvokeJS`, Papyrus `Eval`) or
   `[view N InteropCall('receivePageData')/ERROR]` (the page function the mod called), with the
   page file, line and column the error was made at and the stack. `line 3:31 of an unnamed
   script` there means no stack frame named a script when it was made, so it was made in code
   that runs unnamed: usually the mod's own script (its stack frames end in `@`, with no file),
   though a page's eval or `new Function` code that script called directly reads the same way.
   With no place on that first line but stack frames below it, a page file was on the stack and
   unnamed code it reached made the error: eval or `new Function` code, or a function of the
   mod's own that the page's code called (a callback, whose frame is a bare `@` above the page's).
   The first frame with a file is where the page reached that code, not the line that failed.
   With no place and no frames, the value thrown was not an Error made by script: a thrown
   string or object, or a DOMException from a DOM call (`querySelector` with a bad selector reads
   `SyntaxError: The string did not match the expected pattern.`), and only its text is known.
   An `Error` subclass is made at its constructor's `super(...)` call, and for a class with no
   constructor of its own (`class E extends Error {}`) that is JSC's built-in one, so whoever
   owns the class it reads `line 1:28 of an unnamed script` when the mod's script makes it and
   no place when page code does: give the class a constructor to have a line in your script.
   `InteropCall('__uimode')` or `InteropCall('__tooltip')` at `magelight:dispatch` means the
   page replaced `window.magelight` without its `_dispatch`, so the host's own messages fail.
   `[view N EvalJS/caught]` (devMode only) is an exception the mod's `EvalJS` or `EvalAsync` asked
   to catch. `the bridge script (page core) failed on view N` means the page has no
   `window.magelight` at all.
5. **It loaded but is transparent.** Pages start with a transparent background; if your CSS
   sets `html { background: transparent }` and nothing else paints, you see the game. Give the
   root element a background.
6. **The view exists but is hidden.** `startVisible` defaults to false; a manifest panel shows
   only when its hotkey (or a DLL/script) opens it. Check the `hotkey <scancode> -> view N`
   lines.
7. **Windows is low on memory** (1.8.0): `view N's first load waits until memory recovers` (or
   `wake`). The page loads once there is room again; see "Pages stop opening: the game is low on
   memory".

## A page cannot reach its server

Since 0.30.0 a page reaches nothing over the network unless its mod opts in: loopback (a server
on this machine) through the manifest (`"network": "loopback"`), Papyrus `SetNetworkPolicy` or
the mod's DLL; any other host only through the DLL. The log names a mod's policy when the mod
changes it. Since 0.31.5 the policy is a Content-Security-Policy written into the page, so a
refused request shows in the page console as `Refused to connect to ...` (in `Magelight.log` with
`consoleLog` at `warnings` or above); the log's own `blocked network request` line covers only
what the policy let through. Loopback means `localhost` or `127.0.0.1`: a page that used `[::1]`
or another `127.x` address switches to one of those. A page cannot `fetch()` or XHR its own files
either (import or inline the data; a Vite build sets `build.modulePreload.polyfill = false`, which
`@magelight/vite-plugin` does, or it logs one refused fetch per page). Views created through the
v1-v3 C++ `CreateView` belong to no mod: they are file-only and cannot opt in.

## The hotkey does nothing

- A refused binding is logged with the mod and the reason:
  `BindHotkey: scancode N is bound by <mod>` (the first binder keeps a key), or
  `BindHotkey: that scancode is the host's own toggle key` (PageUp unless `toggleKey` in
  `Magelight.json` says otherwise). A manifest adds its file and view name to the line.
- A hotkey never *opens* a page while an engine menu, the console, or a game text field is
  active (`hotkey ignored — an engine menu, the console or text entry is open`), and while a
  page has key focus only that page's own key fires (to close it), and not even that while it has
  shared the keyboard with another view (1.9.0).
- The user may have rebound or disabled it in `Magelight.json` (`"hotkeys"`); the log says
  `hotkey for 'Mod/view' rebound ...` or `disabled by Magelight.json`.
- When Windows cannot give the memory a page needs (1.8.0), the page does not open: `UI mode refused for
  view N - not enough free memory to load its page` (or `to show its page`). See "Pages stop opening: the game is
  low on memory".

## A gamepad does nothing in a page

Since 1.6.0 a page can be driven with a gamepad, on flat only, when its mod opted it in (`SetViewGamepad`, a
manifest's `"gamepad"`): the pad is the page's while it holds UI mode, the game window has focus, the game has the pad
connected and enabled (its Controls settings), and no engine menu that takes menu input (a message box, another
mod's menu) is open over it. A page that did not opt in gets the pad as before 1.6.0, the game's own handling of
it. Check, in `Magelight.log`:

- `view N gamepad on (keys)` or `on (navigation)`: the mod opted the view in. Without it, the mod has its own gamepad
  handling or none.
- `settings loaded (... gamepad=true)`: `false` means `Magelight.json` turned the layer off. The next line,
  `gamepad layer: deadZone ...`, gives the tuning in effect, after any value outside its range was brought inside it.
- `"gamepad": { "trace": true }` logs, once a second, `gamepad batches N (empty N) connected true owner N contexts [..]`:
  `owner 0` while the page is open means one of the conditions above is not met. It also logs each pad press and
  release with the name the game gave it and the game's input contexts (0 gameplay, 1 menu mode, 9 the cursor).

The `Magelight.json` `"gamepad"` block (or `"gamepad": false`): `enabled` (`true`; `false` turns the layer off for every page),
`glyphs` (`"xbox"`; `"playstation"` or `"generic"` labels the buttons a page shows for another pad), `deadZone`
(0.25) and `exitDeadZone` (0.18) for the sticks, `repeatDelay` (0.35 s) and `repeatInterval` (0.09 s) for a held
direction, `cursorSpeed` (900: pixels a second at 1080p in a page's cursor mode), and `trace` (`false`). Values outside
their range are brought inside it: `deadZone` 0.05-0.90, `exitDeadZone` 0 up to just under `deadZone` (0.89 at most),
`cursorSpeed` 100-3000, `repeatDelay` 0.1-2 s, `repeatInterval` 0.03-0.5 s; an unknown `glyphs` reads as `xbox`.

## I can move but the page stays / I cannot move

UI mode = cursor up + game controls suspended + keyboard to the page. To leave it: Escape,
unless the page has taken Escape for itself (a dialog closing itself); the page's own hotkey,
which always closes it; or the host toggle key (PageUp by default), which always leaves UI mode.
On VR, B or Y leaves it unless the mod bound those buttons itself. On VR the game gets its
controls back only once the buttons pressed to close the page are released (`controls held off until
the controller buttons are released (runtime: ...; engine: ...)`, then `controls restored (...)`, 1.5 s at most), so the
closing press never reaches the game. The brackets name the buttons it waits for: `runtime` as the VR runtime reports
them (left and right controller), `engine` as the game's input events did (its primary and secondary hand). A hold
the time limit ends says first which of them never read as released (`controls hold still waiting at its time
limit for ...`) and what was down then; none of them down there means the release check did not run. An `engine`
button counts until the VR runtime has read the controllers once since its press, then only while the runtime
reads that button down too: the game's own events can report a release late while a menu pauses it. Leaving UI mode does not hide
a page by itself (a mod may want it visible, HUD-style); a hotkey close does hide. If controls
stay suspended after a crash-to-menu, load again: the host resets UI mode on every load.
Leaving UI mode turns back on only the controls entering it turned off: a control another mod had
already turned off stays off until that mod turns it back on. A mod that saves the controls itself
while a page is open and restores them after the page closed restores them off: that mod has to
save them before the page opens. The game's own copies (the free camera, sitting, crafting menus)
are covered; when the free camera's exit turned them off and Magelight turned them on again,
`Magelight.log` says `controls 0x... given back after the free camera's exit`.

## Two mods fight over the screen

One view holds UI mode at a time, across all mods. The second requester is told `Busy`, the
holder hears `FocusDenied`, and `kUIModeFlagQueue` waits its turn instead. This is by design; a
mod that must be on top uses the `popup` or `system` layer for stacking, not UI mode.

## Clicks do not reach the page under another page

A view takes the pointer anywhere in its rectangle, so a fullscreen view, however transparent, takes every click
meant for a view below it. The mod that owns the upper view can let them through (host 1.9.2): manifest
`"hitTest": "content"`, `SetViewHitTest`, or `magelight.send('__hittest', 'content')` from the page. The log says
`view N hit test: content` when it is on. If clicks still stop at the upper page, an element of it covers the spot:
a wrapper that fills the window needs `pointer-events: none` (and the panels inside it `pointer-events: auto`). If
they pass through a panel that should take them, an ancestor's `pointer-events: none` is inherited: set
`pointer-events: auto` on the panel. See "Letting the pointer through a view's empty parts" in `CPP.md`.

## Two copies of Magelight

A mod such as SeverActions can ship its own copy of Magelight. If you also install Magelight UI
by itself, the copy that wins the file conflict is the one that runs; in MO2 that is the mod
lower in the left pane. Let the newer copy win, and let it win every file: a `Magelight.dll` from one
copy over the runtime DLLs of another is refused at load (0.31.5; the log names both versions)
and the host stays off. A `MagelightGPU.dll` built for another Ultralight SDK or GPU contract, or from
before 0.31.6, is refused too (0.31.6): pages still show, drawn on the CPU, which costs frame time, and
the log says `MagelightGPU.dll does not match this Magelight.dll - ...` with what differs. Line one of `Magelight.log` names the running version, and a "Magelight
UI needs updating" page means an older copy won.

## Text fields do not type / paste

Ctrl+C/V/X work as of 0.10.2. If typing lands in the game instead of the page, the view is not
the UI-mode view: only the focused view receives keys.

In VR, Magelight's keyboard rises when a field of the page holding UI mode takes the focus. Closed with its
Close key, it comes back when you click inside that field again; a click elsewhere on the page leaves it down,
and a field with `inputmode="none"` never raises it (the page has its own keypad). From 1.5.0 `Magelight.log` has
a line for each change: `text focus view N {"mode":"text",...} -> keyboard up` (`null` when no field
wants a keyboard; on flat the line ends `-> IME on` or `off`; the first 32 of a session). If a page reacts to Backspace, Enter or the arrows but not to
letters from a VR keyboard, it reads letters from `keypress` or `keydown` in a text field: since 1.5.0 typed text
reaches a field as `input` events, as on a phone, and only those keys are key events.

**With SimpleIME.** From 1.8.0 Magelight follows SimpleIME's mod author guide.
- **The text-entry flag:** while SimpleIME is loaded, the game's text-entry flag is raised only while a page text
  field that takes an IME has focus, so SimpleIME's IME turns on there.
- **Its text:** what SimpleIME types reaches the field (`Magelight.log`: `text from SimpleIME reaches the page's
  field`).
- **Focus:** SimpleIME keeps keyboard focus in a window of its own once its IME has run. Magelight leaves the focus
  there and keeps its own IME off until the game restarts (`another window in this process holds keyboard focus`).
- **Its IME window:** in SimpleIME's tool window (F2), set the IME window position update policy to "Based on cursor
  position" or "None". It cannot follow a page's caret.

What that costs:
- **Keys come through the key fallback:** each key arrives a few frames late, left Alt and Windows-key combinations
  are not passed on, and nothing arrives at all with `"keyFallback": false`. From 1.10.1 a held key repeats, except in
  a text field while SimpleIME types there (Japanese, Chinese or Korean, or once it has typed in the field): its own
  text repeats, Backspace, Enter, the arrows and the other keys do not.
- **Keys during a composition:** while SimpleIME is composing, Backspace, Enter, the arrows and Escape reach the page
  too, and Escape closes it.
- **Other mods' hotkeys:** with SimpleIME loaded, a mod that reads the keyboard itself and stands down only for the
  text-entry flag can act on keys pressed in a page outside a text field that takes an IME (password and number
  fields included).

For the smoothest typing in pages, set `enable_mod = false` in `SimpleIME.toml` with the game closed (SimpleIME
rewrites the file when the game exits). Magelight's own IME then handles Japanese, Chinese and Korean, and
SimpleIME no longer covers the console and the game's other text fields.

## A key or a mouse button reads wrong in a page

From 1.5.0 a page's key events carry `code`, `location` and a `key` from the player's own keyboard
layout, on flat and in VR, and Alt and F10 reach the page. `code` names the key's place on a US keyboard,
as in a browser (the key labelled A on a French AZERTY keyboard reads `KeyQ`), so a page that binds a
hotkey by turning `code` into a Windows key code binds the key at that place on a US keyboard: on
AZERTY, pressing A binds Q. A capture written that way does so until it reads `keyCode` (unchanged)
first; report such a page to its mod. If a page sees Ctrl, Shift or Alt missing from
its key events (Ctrl+A selects nothing), report it with `Magelight.log`: the page's events read those keys
through Magelight's runtime, which the polled-keys filter leaves alone by its folder's name
(`SKSE\Plugins\Magelight\`). `metaKey` is always false. The
first press of mouse button 4 or 5 over a page in a session is logged (`mouse button 4 pressed over a
page (sent as back)`); with no such line the game never reported the button. Those buttons, and a
middle click, give the page `auxclick`, never `click` or `dblclick`, so they do not press buttons, follow
links or run double-click handlers.

## Performance

Each visible view costs a texture and a paint when it changes; idle pages cost nothing. Keep
HUD widgets small, avoid `position: fixed` full-screen containers on HUD layers, and prefer
`startVisible: false` for panels. Fullscreen views repaint on resolution change. A page's
JavaScript runs on the game's main thread in VR and with `"pageThread": false`, so there heavy script work, or
console output in a loop, costs frame time; strip console logging from release builds.

By default since 1.7.0 (flat only; `"pageThread": false` turns it off) a page's script, layout, loading, prepaints
and painting run on Magelight's own page thread instead, beside the game: the game thread only runs the GPU work the page recorded and
draws it, and a page shows each frame one game frame later (the cursor does not lag). The log's cost line every 2 s
then comes in two. `present cost` covers the game thread's work in Magelight's timed Present section.
`page thread` covers the page work, Update and Render, including animation callbacks inside Render.
A busy page thread can reuse the previous page packet for several Presents. See `tools/load-test`.
From 1.12.2, if a page frame exceeds 16.67 ms, the `slowest page frame` line breaks down the
single longest frame in the interval. It also shows the hidden view prepainted that frame
(0 for none) and whether a full recorder delayed rendering. A prepaint ID alone cannot
tell you which page took the time.

From 1.12.3, `slowest page work` reports the largest pre-update cost of at least 8 ms
in the same interval. It can describe a different frame. Setup includes memory guards,
hibernation and rebuilds. Loads cover page creation and load requests. Lifecycle includes
resizes, listener setup and visibility changes. Input includes editing and tooltips. Bridge
includes queued calls, script evaluation and file replies. Images covers texture registration
and updates. The timings include time waiting for locks and callbacks.

From 1.12.4, `slowest input` describes one page frame per two-second interval when input
takes at least 4 ms. Each pair gives total milliseconds and the number of messages in
that frame. Queue time includes setup, routing, focus changes and synchronous page handlers.
Hit tests are already included in pointer timings. The merged count covers adjacent moves
from the same pointer replaced before this drain. Key values and entered text are omitted.
Editing and IME updates follow the queue, then tooltips. This frame can differ from the
one with the most total page work.

From 1.12.5, `slow button down` and `slow button up` identify individual deliveries
that took at least 4 ms anywhere in the interval. Match `view` to its registration
line. A captured pointer follows the held view even if focus or hover changed.
`FireMouseEvent` includes synchronous browser work and any page handlers it runs.
`outside` covers the rest of that message, including routing and any focus or menu
guard work. Neither value measures work deferred to later frames. The first eight
slow events are shown in order, followed by the count and slowest of any additional
events. These timings overlap the input totals. No coordinates or page data are logged.

The 1.12.4 GPU driver reports `async replay peaks` when a drain takes at least
1.5 ms, a timed Present takes at least 4 ms or at least four frames are waiting before
replay. The longest drain, greatest queue depth and slowest operation are independent
peaks in the interval. An individual draw list counts as one operation. Its command
count and the number of bytes in an upload describe the slowest operation only.
The replay budget is checked between operations. A single expensive operation can
exceed it. These CPU timings exclude GPU completion.

With `devMode` on, both lines also appear below their thresholds. From 1.12.1 the host
also reports CPU p95/p99 timings by stage in this mode, covering the most recent 512 samples
per reporting interval. The deferred UI pass has a separate draw timer. Packet age runs from the end of
recording to the end of the timed Present section for drawn packets, including reused ones. The async queue
snapshot in `present cost` follows replay. Older drivers with the original profiling
export provide only the peak time and upload bytes from the second interval onward.

Since 1.5.0 (Ultralight 2.0, Free edition) a page animates and repaints at most 60 times a second, whatever the
game's frame rate: its `requestAnimationFrame` callbacks, CSS animations and transitions, smooth scrolling and the
changes its script makes wait for the next of those frames, while input, a resize and opening the page paint at once.
On a 90-144 Hz display or a VR headset a page's animations step at 60 a second; before 1.5.0 they followed the frame
rate. `Magelight.log` states the cap at startup (`pages animate and repaint at most 60 times a second`), and
`animationTimerDelay` no longer changes anything.

Since 1.5.0 a hidden page runs no `requestAnimationFrame` or CSS animation and is never painted, so
a closed panel's spinner costs nothing; its timers still run, so a closed page that polls with
`setInterval` costs script time until it hibernates (from 1.9.3 about once a second, unless its view's manifest says
`"hiddenTimers": "full"` or `Magelight.json` says `"throttleHiddenTimers": false`). A page that finishes closing on
`transitionend` or `animationend` after its view is hidden does that at its next open instead. Its
`resize` and `scroll` events, `matchMedia` `change` events and `ResizeObserver` /
`IntersectionObserver` callbacks wait for the next open too and arrive once in its first frame, so a
panel that fits its layout to the window after a debounce timer opens at its old layout after a
resolution change (or a `SetViewBounds` / `SetViewScale` while it was closed) and jumps when the timer
fires; do that work in the handler.

Parsing a page and running its first scripts costs frame time. Hidden views start loading at most
one per frame after a save loads. From 1.12.2, after one second up to two can start per frame.
From 1.12.3, each hidden start also needs one of three slots. DOM ready, failure, or removing
the page frees the slot. After two seconds the slot expires and the page may continue loading.
Large batches can take longer than a second. A page you open skips the queue. The
`staggered load` line gives the time to start the batch, peak hidden starts per frame, peak
occupied slots, frames waiting for slots and expired slots observed during the batch.
Use the last `DOM ready` timestamp to check when the pages finished initializing. A single page whose own
parse is long still costs one long frame. If a mod's page is not ready right after a load because
of this (a mod that waits for its page before it opens it), set `"loadStagger": false` in
`Magelight.json` (and tell the mod's author: a page that is shown loads at once).

A view with prepaint on (`SetViewPrepaint`, manifest `"prepaint"`) is painted while hidden about 1.5 s
after it loads (`view N prepainted while hidden`) and, from 1.5.0, once more when its page settles
(`view N page settled - ...`, then `view N prepainted while hidden again, its page settled`): Ultralight
2.0 decodes a page's images only once it is painted, so the second paint is the one that takes them off
the first open, and it is the longer of the two on a page with many images. Each is one frame during
play, never in VR, and the second comes at most once per load. A page settles only after it has been
painted (shown or prepainted) since its last navigation, once per navigation: a change of the URL's
fragment (`location.hash`) is one, so a page that changes it as it runs can settle many times in a load,
and one that changes it after its last paint does not settle until it is painted again.
The first 64 settles of a session are logged. A prepaint view whose page never settled while hidden keeps
only its first paint, and has no such line after its `prepainted while hidden` one: it kept changing its
layout from a timer (CSS animations and `requestAnimationFrame` are paused while it is hidden, so they do
not stop it), kept making requests, or changed its fragment after that paint (`location.hash` set from a
`visibilitychange` handler, a timer or a host call while hidden). A settle that came while another thread
held the view registry logs `a page settled while the view registry was busy - no settle repaint for it
this load` instead (the first 64 of those, counted apart from the settles), with no view number; that page
also keeps only its first paint for the load.

Ultralight 2.0 (Magelight 1.5.0) draws page shapes analytically, and no page target measured has
asked for MSAA, so `msaa` costs nothing unless one does: the memory line below says
(`MSAA 4x offered, no page target asked for it`). Pages run with Ultralight's compositor on: what it
composites (animated or transformed layers, such as a transform-scaled shell) holds tiles of its own,
the memory line's `page tiles`. Measured on SeverActions' five pages (desktop, 2560x1440 main page),
that is about 70 MB more video memory than with the compositor off (113 MB of render targets against
43 MB), for pages that paint correctly at any scale and tell Magelight exactly when they changed, which
the VR panel upload depends on.

### Memory

`Magelight.log` has a memory line about a minute after the first save loads, then every
`memoryLogMinutes` (10), about 5 s after UI mode ends (at most one a minute), and when a script or
the console asks for one (`cgf "Magelight.LogMemoryUsage"`, which also writes Ultralight's full
memory report):

```
Magelight: memory (periodic) - JS 5.1 MB in 5 documents, WebCore 16.9 MB, script cache 11.1 MB, image cache 0.0 MB,
page tiles 72.4 MB, GPU textures 16.3 MB + render targets 112.6 MB; game process private 7.8 GB; views 5 live,
0 hibernated, 2 not loaded; MSAA 4x offered, no page target asked for it; system RAM ...; read in 0.9 ms
```

`JS` is the pages' script heap and `documents` the pages loaded, `WebCore` the engine's own heap, the
two caches what it keeps of loaded scripts and decoded images, `page tiles` the compositor's layer
tiles, and `GPU textures` and `render targets` Ultralight's video memory (each page's own target and
its tiles). `game process private` is the whole game, not Magelight. A `?` is a figure this
Ultralight version no longer reports. A view that hibernates (`SetViewHibernate`) gives its script
heap, caches and process memory back within a few seconds, and its share of Ultralight's video memory
(`page tiles`, `GPU textures`, `render targets`) within about 20 s, whether or not another view is
shown: a memory line taken in between still counts that video memory, which is not a leak. Magelight forces a
collection (`PurgeMemory`) only when a memory guard comes up, at most every 5 minutes, because on Ultralight 2.0 that
throws away the compiled script of every page. From 1.9.3 the line also gives `video memory X of Y GB budget`: what
the whole game uses of the video memory Windows gives it. A line that ends in `; low-memory guard up` was taken while
Magelight was holding pages back for lack of memory (see "Pages stop opening: the game is low on memory"), and one
that ends in `; video-memory guard up` while the game was over its video-memory budget, when hidden pages are
released the same way.

## A page's console lines are missing from the log

Since 0.31.0 `Magelight.log` records a page's console warnings and errors only, as
`[view N console/warn]` and `[view N console/ERROR]`: pages log whatever they like, settings and
keys included, and the log is the file players post. To see `console.log`, `info` and `debug`
lines too, set `"consoleLog": "all"` (or `"devMode": true`) in `Magelight.json`, reproduce, and
set it back before posting the log anywhere. Other rules:

- A line ends with where the message was written: `(file:///.../app.js:12:34)` is line 12,
  column 34 (1.5.0; earlier hosts give the line only). An `Error` passed to `console.error`
  reads as its message, the JSON of any fields of its own (`Error: x {"code":"E_FOO"}`), then its
  stack, one frame a line (1.5.0; it was that JSON alone, `{}` for an Error with no fields). An error
  nothing caught in a timer or an event handler has no stack: Ultralight passes only its message.
- A message longer than 2 KB is cut, ending in `… [N bytes]` with its full length.
- An exception a mod's call left uncaught (`[view N InvokeJS/ERROR]`,
  `[view N InteropCall('fn')/ERROR]`, 1.5.0) is an error line: it is written unless `consoleLog`
  is `none`, shares the view's 20 lines a second, and its stack is cut to 12 frames in the log.
- A view writes at most 20 console lines a second; the rest are counted, and the view's next
  logged line, or its destruction, is preceded by `[view N console] N lines not logged (over 20 a
  second)`.
- The mod that owns the view still receives every message in full through its `ConsoleMessage`
  event, whatever the log records; a mod that forwards its console lines elsewhere is unaffected.
- The settings line (`settings loaded (... consoleLog=warnings)`) names the level in effect.

## The cursor looks different over one mod, or disappears

Since 0.31.0 a mod can bring its own cursor images for its views, and a page that draws its own
pointer can hide the host's (CSS `cursor: none`, or `"none"` in its manifest). Over such a view
you see the mod's cursor, or the page's own, instead of Magelight's; elsewhere, and as soon as
the pointer leaves that view, Magelight's cursor is back. A mod's cursor images win over your
`cursorFile` over that mod's views; a mod's cursor colours (0.31.1) never do. To keep your own cursor everywhere set `"cursorForce": true`
in `Magelight.json`; to drop mods' images but let pages that draw their own pointer keep doing so,
set `"modCursors": false` (since 0.31.1 that also drops a mod's cursor colours, `view N cursor
tint: ...` in the log). `Magelight.log` names each view's cursor (`view N cursor: ...`) and
each image it loads, or why one failed (`cursor image ... - not an image Windows can read`); a
failed image shows Magelight's cursor instead. In VR the laser keeps its dot; with
`vr.cursorDot` `false` it shows the mod's image. If another cursor or a menu draws over
Magelight's, see "Something draws over the page or its cursor".

## The cursor is too slow or too fast over one page

Over most pages the cursor is the game's own and moves at the game's speed. When a game menu above the page stops
the game's cursor (the log says `MenuCursor stalled under mouse input — integrating raw deltas (scale N)`),
Magelight moves the drawn cursor itself at the speed it learned from the game's menus, `N` pixels per mouse count.
Before 1.11.1 that speed rose every time the page gave the mouse to a game menu and took it back (`scale` 2.35,
3.50, 4.47 ... in the log); it now stays. To choose the speed yourself, set `"cursorScale"` in `Magelight.json`
(see the table below): the log line then says `set by cursorScale`.

## Something draws over the page or its cursor

In the UI-pass composite (`composite` `ui`, or `auto` behind an upscaler or a swapchain wrapper)
pages are drawn while one of Magelight's own engine menus draws, at depth 9. A menu another mod
draws higher, or one at the same depth opened later, therefore covers the pages and the cursor:
a second cursor on top of Magelight's, for one. Shortly after a page takes the mouse,
`Magelight.log` names those menus (`menus drawn over the pages: <menu> (<depth>), ...`, or
`none`; Magelight's own focus menu and the game's cursor are left out of the list), again only when
that list changes, re-checked every second while a page holds the mouse; outside the UI pass it says
the views draw after every menu instead. It also records every menu's depth and flags the first time
the menu opens (`menu '<name>' depth <n> flags ...`). Something drawn at Present, an ImGui overlay for
one, is not a menu: it can cover the pages whatever the composite, and is not listed.

For a second cursor over the page, read these lines:

- `the game's cursor while a page holds the mouse: ...` (at each UI-mode entry, when it changes): the
  Cursor Menu's depth, whether its sprite is `hidden` (Magelight hides it) or `DRAWN`, whether it draws
  over or under the pages, the movie it loads (a cursor replacer names its own file), and whether
  Windows' cursor shows over the game. Since 1.5.1 it reads `(movie visible false)`: the cursor is hidden in
  its own menu's update (`the game's cursor is hidden in its own menu's update ...` at startup), never from
  another thread, since a mod reading the cursor every frame crashed when both did.
- `the game's cursor draw is being skipped ...` (once a session): `skipGameCursor` is working, so the
  game's own cursor cannot be the second one; read the menu list and the Windows line instead.
- `something showed the game's cursor again ...` (before 1.5.1; since then the cursor is hidden in its own
  menu's update every frame and this line no longer appears): after Magelight hid the sprite, something set it
  visible again, usually a cursor replacer's own script or another mod. With `skipGameCursor` (the
  default) it is only noted, since the sprite is not drawn anyway. With `skipGameCursor` false it is a
  warning: Magelight hides it again every second, so it flickers or seems stuck; try without the cursor
  mod the line's movie names.
- `Windows' own cursor shows over the game ...` (a warning): the second cursor is Windows' arrow, not the
  game's. Alt-tabbing out and back usually hides it.
- `Windows cursor kept inside the game window ...` (the first few UI-mode entries): since 1.5.1 Windows' cursor
  is clipped to the game window while a page holds the mouse, so a freed one (a second UI host such as PrismaUI
  holding focus, a non-exclusive mouse) can no longer reach another monitor and click there as well as on the
  page. `Windows cursor released (...)` says when it was let go. `"clipCursor": false` turns it off.
- `the Cursor Menu kept open while a page holds UI mode ...` (at most every 10 s): since 1.5.1 another menu
  opening over a page no longer makes the game rebuild its cursor, which a mod reading the cursor's movie every
  frame could crash on. `"pinGameCursor": false` turns it off.
- `menu 'Cursor Menu' CLOSED` then `OPENED while UI mode is on`, usually right after another menu opens: the
  game rebuilt its cursor, which starts visible (since 1.5.1 rarely, unless `pinGameCursor` is false). Since 1.2.0 it is not drawn at all with `skipGameCursor`,
  and hidden at once otherwise; before, it showed for up to a second each time.
- `menu 'Cursor Menu' CLOSED after UI mode ended` (for three seconds after a page closes, with the focus menu
  and `MagelightOverlay`): the cursor's menus closing. One close per exit is normal; a CLOSED then OPENED pair
  there is the game rebuilding its cursor.

`"composite": "engine"` draws the pages after every menu, from the engine's end of frame; it has
not been tried with an upscaler's frame generation, so check that the pages still show with it on.

## Text after a page's scale changes

A mod changes a loaded page's scale one of two ways. `SetViewScale` keeps the page: it lays out again at
the new scale in the next frame (`view N device scale X` in `Magelight.log`). The same call made before
the page loads (a view created with a `ViewDesc::uiScale` logs it once) or while it is hibernated only
stores the scale, and from 1.5.0 its line says so: `view N device scale X (applies at its next load)`;
before 1.5.0 the two lines read alike, so a `device scale` line from before the view's DOM ready is its
creation, not a live change. `RebuildViewAtScale` loads
the page again at the new scale (`view N released for a rebuild at device scale X`, then the page's DOM
ready), so what the page held in script is gone. Measured offline on real mod pages,
going from 1.0 to 1.25, 1.35 or 1.5 and back, on Magelight's GPU driver and on the CPU renderer, a page
rescaled with `SetViewScale` draws as one loaded at that scale, text included, on Ultralight 1.4 and 2.0.
One difference is new on 1.5.0 (Ultralight 2.0): where the view's width or height divided by the scale is
not a whole number, as at most UI scales, a page whose view was resized or rescaled after it loaded
(`SetViewScale`, `SetViewBounds` to a new size, a fullscreen view after a resolution change) lays out a
pixel wider or taller than one loaded at that size and scale (`innerWidth` 1423 against 1422 for 1920 px
at 1.35), so an edge can sit a pixel off, and can move back after the view hibernates and wakes.
Mods use `RebuildViewAtScale` because `SetViewScale` crashed the game on hosts before 0.28.5, which made
the change on the caller's thread, and it has not run in game since. If text overlaps or goes soft after a
scale change on 1.5.0, report which of the two log lines came before it, with `Magelight.log`.

## Rendering oddities (Ultralight 1.4 GPU path)

A rounded box whose borders differ per side and is not fully opaque can draw wedge artifacts.
Keep such boxes opaque or drop the radius. Known engine defect.

## Where things are

`<My Games>` is `Documents\My Games\<game>` as described at the top.

| | |
|---|---|
| Log | `<My Games>\SKSE\Magelight.log` (overwritten each launch) |
| Settings | `<My Games>\SKSE\Magelight.json`, created by hand (see "Magelight.json" below) |
| Page storage | `<My Games>\SKSE\Magelight-cache\<modId>\`: one folder per mod, shared by every save, character and mod-manager profile, not rolled back when a save loads. Delete a mod's folder (game closed) to reset it |
| Runtime | `Data\SKSE\Plugins\Magelight\` |
| Manifest mods | `Data\Magelight\<modId>\` |

## Magelight.json

Optional; every key has a default. Create it by hand beside `Magelight.log` (a copy in
`Data\SKSE\Plugins\Magelight\` is read only when there is none there). The log names the file
it read, or says that defaults are in effect, and then the toggle key in use (`toggle key F6 (scancode 64)`). A file
that is not valid JSON (a comment, a trailing comma) is ignored whole: the log says `Magelight.json unreadable`.

```json
{ "toggleKey": "PageUp", "logLevel": "info", "hotkeys": { "Magelight.Badge/panel": "F4", "Magelight.Badge/badge": 0 } }
```

| Key | Default | Meaning |
|---|---|---|
| `toggleKey` | `201` (Page Up) | The host toggle key, which always leaves UI mode and, from 1.11.0, opens the mod list when no page holds it (see `launcher`): a DirectInput scancode or a key name, as in `hotkeys` (key names since 0.31.2). `0` or `"none"` turns it off; Escape and each mod's own keys still leave UI mode, but the mod list can then be opened only by a chord (see `launcher`; without one, rebind the key instead). A Windows key code is not a scancode: F3 is `61` or `"F3"`, not `114` (the log warns about that mistake since 0.31.2) |
| `hotkeys` | none | Rebind or disable any mod's hotkey: `"ModId/viewName": "F7"` (a key name or scancode), `0`, `"none"` or `"off"` disables |
| `launcher` | on | 1.11.0: the mod list, which the toggle key opens while no page holds UI mode and at least one mod listed a page (`MANIFEST.md`, "The mod list"). `false` or `{ "enabled": false }` turns it off: the key then only leaves UI mode, as before 1.11.0. `{ "hide": ["ModId/viewName"] }` leaves rows out. `{ "vrChord": { "modifier": "grip", "button": "a" } }` opens and closes the list from a VR controller (`grip`, `a`, `stick`, `trigger`, `touchpad`; not `menu`, since B / Y leaves every page; optional `"hand": "left"` or `"right"`), and `{ "padChord": { "modifier": "leftShoulder", "button": "start" } }` opens it from a gamepad (`start`, `back`, `leftShoulder`, `rightShoulder`, `leftThumb`, `rightThumb`, `south`, `east`, `west`, `north`, `dpadUp`, `dpadDown`, `dpadLeft`, `dpadRight`, `leftTrigger`, `rightTrigger`; needs the `gamepad` layer on). Neither is set by default; a chord needs both controls, a wrong name is logged and the chord ignored, and with the list off no chord is read. The `settings loaded` log line names the chord in use as `launcherChord` |
| `devMode` | `false` | Hot reload of page files and the on-page JS error banner; also writes every page console line to the log unless `consoleLog` says otherwise |
| `consoleLog` | `"warnings"` | Which page console messages go into the log (0.31.0): `none`, `errors`, `warnings` (warnings and errors) or `all` (`console.log`, `info` and `debug` too). Unset, it is `all` with `devMode` and `warnings` otherwise. See "A page's console lines are missing from the log" |
| `logLevel` | `"info"` | `trace`, `debug`, `info`, `warn` or `error` |
| `forceCpu` | `false` | Skip the GPU driver and use Ultralight's CPU renderer |
| `presentHook` | `"auto"` | Where pages are drawn onto the frame. `auto` draws inside dxgi's own Present when another mod hooked Present first on a plain dxgi swapchain (an upscaler, for one) and could otherwise draw over the pages, or for NVIDIA Smooth Motion when engine mode is off, it is not drawing in the UI pass and d3d11.dll is not a proxy such as ENB's; never on VR. `late` tries it wherever dxgi's own Present can be reached: not behind a dxgi.dll proxy such as ReShade's, where it logs why and draws in the vtable hook. `vtable` never does. Try `late` when a page opens (sound, paused game) but stays invisible, but not with ENB: behind ENB's `d3d11.dll`, `late` can crash the game at start |
| `composite` | `"auto"` | The stage pages are drawn at. `present` draws them over the finished frame at Present; `engine` draws them from the engine's end of frame, after every menu, with the engine's own device (flat only; what `auto` uses under NVIDIA Smooth Motion, unless a replaced `d3d11.dll` or `dxgi.dll` is loaded, Streamline does not wrap the game's swapchain or device (ENB Anti-Aliasing only loads it beside them) and the swapchain is trusted, 1.7.2, where `auto` uses `ui`); `ui` draws them in the game's own UI pass, as part of the game's menus (while no interactive page is open, click-through HUD pages draw from the engine's end of frame behind a swapchain wrapper (1.5.0), else at Present). `auto` uses `ui` when Skyrim Upscaler is installed or the game's swapchain is not dxgi's own: NVIDIA Streamline's (`sl.interposer.dll`: Skyrim Upscaler, Community Shaders' and Open Shaders' upscaling), since a HUD Fix keeps the game's UI apart from the scene and frame generation drops anything drawn at Present, or another wrapper such as ENB's or ReShade's `d3d11.dll` / `dxgi.dll` proxy (0.31.8), which may present a buffer other than the one pages are drawn into, but not a frame-generation swapchain on Direct3D 12 or NVIDIA Smooth Motion when the engine hook could not be installed; never on VR. Try `ui` when a page opens (sound, paused game) but stays invisible, and `present` if a page misbehaves only in the UI pass |
| `freezeWorld` | `true` | Lets mods stop the game's 3D world render behind a paused fullscreen page (0.31.0; flat only). `false` turns it off for every mod and restores 0.30.6's menu flags; try it if the background behind a page goes black or a page stops answering when it opens |
| `freezeWorldSkipCapture` | `true` | In UI-pass composite (`composite` `ui`, or `auto` behind an upscaler or a swapchain wrapper), keeps pages out of the frame the game freezes as the background. `false` if a page flickers when the freeze starts. No effect with composite `present` or `engine`, or with `freezeWorld` `false` |
| `msaa` | `4` | 0.31.0: MSAA samples for the page targets Ultralight asks to antialias on the GPU path. `1` turns it off, `2`, `4` or `8`; a count the graphics card cannot do steps down, any other number rounds down to one of these. On Ultralight 2.0 (1.5.0) pages draw their shapes analytically and no page target measured has asked for it, so it costs nothing unless one does; the memory line says (see "Memory"). A target that takes it holds that many more copies of itself in video memory (about 15 MB each at 2560x1440) |
| `memoryLogMinutes` | `10` | 1.5.0: minutes between the periodic memory lines (0-1440; `0` = none). The lines after UI mode and on request stay. See "Memory" |
| `videoMemoryGuard` | `true` | 1.9.3: while the game uses all the video memory Windows gives it (its DXGI budget), hidden pages are released and nothing loads in the background, as with low memory; they load again once it is under 85%. Never refuses a page. See "Memory" |
| `hibernateNeverShown` | `true` | 1.10.0: a page its mod set to free its memory while hidden (`hibernateMs`) also frees it when it has not been opened yet this session, that long after it loaded; opening it loads it again. A page its mod paints ahead of its first open (`prepaint`) is kept. `false` keeps such a page loaded until it has been opened and then closed that long, as before 1.10.0: try it if a mod's page opens empty the first time |
| `rendererThreads` | `4` | 1.9.3: Ultralight's painting threads (1-8). Ultralight's own default is up to 8 |
| `throttleHiddenTimers` | `true` | 1.9.3: a hidden page's `setInterval` runs about once a second; `false` keeps every page's rate (a view's manifest `"hiddenTimers": "full"` keeps its own) |
| `lowMemoryFloorMB` | `320` | 1.8.0. From 1.8.1: the free commit a page on a 1920x1080 screen needs before it loads (in 1.8.0 the default was 768 and no page opened below it). A page already loaded needs two fifths of it, a larger screen more; below what the largest page needs, hidden pages are released (0-16384; `0` = off). See "Pages stop opening: the game is low on memory" |
| `ulFiberMB` | `8` | 1.3.0: the stack pages run on, in MB (8-64; since 1.5.0 a smaller number is raised to 8, with a line in the log, because on Ultralight 2.0 a page's first uncaught error overflows a page stack under about 6 MB): a fiber on the game's main thread, so a page that recurses or nests deeply, or leaves an error uncaught, cannot run out the game's own stack. `0` runs pages on the game's stack, as Magelight 1.2 did; since 1.5.0 the engine's stack reserve is then set past the main thread's stack guarantee. See "A page error ends the UI or the game". With `pageThread` it sizes the page thread's stack instead (`0` = 8) |
| `keyMessages` | `true` | 1.10.1, flat only: when the game holds the keyboard exclusively, Windows sends its window no keys. While a page has the keyboard Magelight takes `RIDEV_NOLEGACY` off the process's raw input registration, so keys come as on any other PC, and puts it back once the page is closed and no key is down (`the game holds the keyboard exclusively ... key messages on`, `the keyboard is the game's alone again`). Set it to `false` if keys misbehave after a page closes, and report it with the log |
| `keyFallback` | `true` | 1.7.0, flat only: while UI mode is on the game's keyboard is muted and pages get keys from the window. If a key reaches DirectInput and no key press has reached the window this session, the key is passed to the page anyway (`key scan 0x.. reached DirectInput but not the window - passed on`), and from 1.10.1 a held key repeats at the Windows keyboard delay and rate (not Escape, the modifiers or the lock keys). Set it to `false` if a page gets a key twice, and report it with the log |
| `pageThread` | `true` | 1.7.0, flat only (main-menu pages need it, 1.7.1): pages run on a thread of their own, so their scripts, layout and painting take no time out of the game's frame (the game thread only runs the GPU work they recorded and draws them). A page stuck in a script freezes every page (they share the one page thread) but not the game, and the log names it. Pages show one frame later. Turned off for the session, with a line in the log saying why, on VR, on a graphics device that cannot be used from a second thread, on the deferred path (`pageGpu` `"deferred"`, or when async cannot be used: `forceCpu`, or no usable `MagelightGPU.dll`) when the device (or a wrapper of it) refuses a deferred context or the device in use is the engine's own object behind a replaced `d3d11.dll` or `dxgi.dll` (1.7.2: ENB with `composite` `engine`, say; the first page draw faults on that device, and the log lists the DLLs after `not Windows' own graphics DLLs:` and says which device is in use), or when the thread cannot be created: `the page thread is off - <why>; pages run in the game's frame` (on VR, `pageThread is ignored on Skyrim VR`, when the file asks for it). A thread that starts but gets no renderer from Ultralight logs `the page thread could not start Ultralight; pages run in the game's frame`. `false` puts pages back in the game's frame, for a mod whose page callbacks touch game state (the threading rules in `CPP.md`) or a graphics problem only the thread shows. In the game's frame, behind Community Shaders' frame generation, rounded page rows that only have a hover background can paint black. When it runs: `pages run on a thread of their own (<thread>, N MB stack); it records their GPU work and the game thread replays it (pageGpu async; ...)`, or on the deferred path `...; the graphics driver's command lists are native` (or `emulated by Direct3D`). Set it back to `false` if pages misbehave with it on, and report it with the log |
| `pageGpu` | `"async"` | With `pageThread`, how the page thread's graphics work reaches the game's device. `"async"` (the default since 1.9.0): the page thread makes no device or context call; it records frames and the game thread replays them at Present, within `asyncBudgetMs` and `asyncBudgetMB`, so the engine's own device behind a replaced `d3d11.dll` or `dxgi.dll`, or a refused deferred context, does not turn the page thread off (a single-threaded device still does). When async cannot be used (`forceCpu`, no usable `MagelightGPU.dll`, or a game context whose blend states another mod swaps, 1.9.3: Community Shaders' HDR or frame generation) it takes the deferred path, with a line in the log. `"deferred"` (1.7.0 to 1.8.x): the page thread records into a Direct3D deferred context and the game thread runs its lists. Try `"deferred"` if pages misbehave since 1.9.0, and report it with the log |
| `asyncBudgetMs` | `1.5` | `pageGpu` `"async"`: once one frame of the game has spent this long replaying page frames, in milliseconds, it starts no further operation (the one under way always finishes, so a single large one can run over). A page frame cut short goes on at the next frame, so a heavy page appears a few frames later instead of in one long frame. `0` = no limit |
| `asyncBudgetMB` | `8` | `pageGpu` `"async"`: the same limit for the texture and geometry data one frame of the game uploads for pages, in MB. `0` = no limit |
| `fontHinting`, `fontGamma` | `"normal"`, unset | Text rendering: `smooth`, `normal`, `monochrome` or `none`; gamma 1.0-3.0. Since 1.5.0 `normal` and an unset gamma keep Ultralight's font profile's (gamma 2.2; 1.8 before 1.5.0) |
| `animationTimerDelay` | none | Ignored since 1.5.0, with a warning in the log: Ultralight 2.0 has no animation timer, and pages animate at most 60 times a second (see "Performance") |
| `cursorFile`, `cursorHeight` | `""`, `24` | The cursor is drawn in code (it glows over a clickable element and becomes an I-beam over text); `cursorFile` replaces it with your own image (relative to the runtime folder, or absolute, placed by `cursorHotspotX/Y`). `cursorHeight` is its height in pixels at 1080p (8-256), scaled with the resolution: 24 is 48 px at 4K |
| `cursorHotspotX`, `cursorHotspotY` | `0`, `0` | The pointer pixel of a `cursorFile` image, 0-1 across and down |
| `cursorForce`, `modCursors` | `false`, `true` | 0.31.0: mods may bring their own cursor. `cursorForce` `true` shows yours (your `cursorFile`, else the drawn cursor) everywhere, over every mod's cursor and over pages that hide the pointer. `modCursors` `false` ignores mods' cursor images and colours (0.31.1), but a page that draws its own pointer still hides yours. See "The cursor looks different over one mod, or disappears" |
| `loadStagger`, `loadBudgetMs` | `true`, `8` | With a free slot, hidden starts wait for the previous page to settle and the last update to run under budget (1–100 ms), or 100 ms since the last start. After one second, eligible frames start one page, or two when settled, under budget and two slots are free. Opened pages skip the queue. `false` disables staggering and the slot limit. |
| `skipGameCursor` | `true` | 1.2.0: while a page holds UI mode, the game's own cursor is not drawn (its Cursor Menu's draw is skipped), so the game's Cursor Menu cannot draw over Magelight's cursor (a mod drawing a cursor of its own still can). Flat only. `false` installs nothing |
| `cursorScale` | `0` | 1.11.1: how far the drawn cursor moves per mouse count while Magelight moves it itself, which it does when a game menu above the page stops the game's own cursor (`MenuCursor stalled under mouse input` in the log). `0` uses the speed learned from the game's menus; `0.1` to `10` sets it, a larger number being faster. No effect while the game moves its own cursor, or on VR |
| `clipCursor` | `true` | 1.5.1: while a page holds the mouse and the game is in front, Windows' cursor is kept inside the game window, and let go on exit and on focus loss (a clip that was there before is put back). Flat only. `false` never clips |
| `pinGameCursor` | `true` | 1.5.1: while a page holds UI mode, the game's Cursor Menu is not closed when another menu opens over the page (the engine would close it and build a new one, which a mod reading it every frame can crash on); it still closes with the page. Flat and VR. `false` installs nothing |
| `blockPolledKeys` | `true` | 0.31.10: while a page holds UI mode, other SKSE plugins that ask Windows for the key state themselves (`GetAsyncKeyState` / `GetKeyState`) read every keyboard key as up, so typing into a page cannot fire their hotkeys. The plugin whose page it is is exempt, and from 1.8.0 a page can let named plugins or keys through (`SetViewPolledKeys`, manifest `polledKeys`). `false` installs no filter |
| `stallWatchdog`, `stallThresholdMs` | `true`, `1500` | Log the present and main threads' stacks when no frame is presented for this long (250-60000 ms); the first time per session, every other thread's too. On flat, not while another program's window is in the foreground (alt-tab): the gap counts from the game's return, unless the game's window stops responding |
| `exceptionTelemetry` | `true` | The `Magelight VEH` lines (see "Magelight VEH" below). `false` takes Magelight's exception handler out of the game entirely, from the main menu on |
| `gamepad` | see below | 1.6.0: the gamepad layer for pages that opt in (flat only). See "A gamepad does nothing in a page" |
| `vr` | see below | Skyrim VR only |

The `vr` block: `enabled` (`true`), `mirror` (`true`: keep drawing pages on the desktop mirror),
`panelFollow` (`false`: a panel stays where it opened; `true` glides it back when you look away, except a panel you grabbed with the grip, which stays put until it is next opened (1.6.1),
tuned by `followAngleDeg` 45, `followMinDeg` 80 and `followDistM` 0.5), `panelDistanceM` (1.2),
`panelWidthM` (1.6), `panelHeightOffsetM` (-0.1), `panelWidth` / `panelHeight` (1600 / 900, the
page size of fullscreen views), `keyboard` (`true`: Magelight's own laser keyboard for text
fields; since 0.31.9 in the colours of the mod whose page you type into when it gives some: `view N hostTheme` or `view N keyboard theme` in the log; since 1.5.0 laid out for the field's `inputmode`, with edit buttons in its bar), `runtimeKeyboard` (`false`), `beam` (`true`) and `beamAlpha` (0.55) for the laser,
`cursorScale` (0.012) and `cursorDot` (`true`) for its pointer, `suppressRuntimeLaser` (`true`:
hide OpenComposite's own menu laser over Magelight pages), `aimUseTip` (`true`: the runtime's own aim for each
controller, its render-model tip on SteamVR and, from 1.12.6, OpenComposite Unleashed's aim pose there) and
`aimPitchDeg` (-35: the tilt used where neither is had) for the controller's aim (the log's `hand N aim =` lines
say which each hand got), and `gripAxis` (unset: the grip's analog axis counts
as the grip beside its button on every controller but the Index, where the axis rises from
fingers resting on the handle and only a squeeze counts; `true` counts it on every controller,
`false` on none; the log's `controller type` line says which each hand got).

## The UI stopped working partway through a session

`Magelight: SEH exception ... in frame work — overlay disabled, UI mode will drop` means something
crashed inside a frame, in Ultralight or in Magelight's own frame code. Magelight caught the crash so
the game keeps running, and turned its overlay off for the rest of the session: restart the game to
bring the UI back (loading a save does not). Post the whole log with the report. The
`Magelight VEH: exception ... (module <dll> +0x...)` line just after it (written a moment later by another
thread, with its `#NN` caller lines under it) names the module and offset; a place that faulted earlier in the session is named by its first
line, and new places stop being logged after 64: `MgWCore.dll` is Ultralight's web engine (see the VEH section below). `MgWCore.dll +0xFB7F77` before 0.31.3
was a PC where Arial could not be loaded. Since 0.31.3 the `fonts:` lines near the top of the log
name the last-resort font the session uses and, when Arial could not be used, why. `MgWCore.dll +0x1D635DC` before
1.8.0 was a right-click (or the Menu key, or Shift+F10) on selected text in a page's text field. An exception
`0xC00000FD` is a stack overflow: see the next section. With `pageThread` the line reads `... in page frame work`
(or `in the page thread's start`), and may be followed by `the page thread faulted holding the view registry ...;
given back`; the game thread keeps running either way. A fault while the page thread starts Ultralight logs
`render-thread init failed on the page thread — overlay disabled`: nothing falls back to the game's frame after a
fault, so set `pageThread` to `false` for that session and report it with the log.

`0xE06D7363` is a C++ exception nobody caught. Since 1.7.2 the next line names it,
`the exception: C++ exception std::bad_alloc: bad allocation`, with the stack that threw it under that line.
`std::bad_alloc` means the process ran out of memory: read `commit N of M GB free` in the last `memory (periodic)` line, and
give Windows a bigger page file before blaming a mod. A C++ exception that came out of a mod's page callback no longer
turns the overlay off: the log says `<listener> on view N threw - that call is lost, the overlay stays on`, with the
same lines under `mod call:`, and that page may look stuck until it is reopened. Report that one to the mod's author.
Since 1.8.0 Magelight stops opening and loading pages before memory runs out (see the next section).

## Pages stop opening: the game is low on memory

When a page is asked to open and Windows cannot give the memory it needs, the HUD says `Magelight UI: the page was
not opened - Windows' memory limit (RAM + page file) is reached` (at most every 30 s) and the page stays closed.

**The limit is not the memory percentage in Task Manager.** That percentage is RAM in use. The limit here is commit:
the memory Windows has promised to every program, which can never be more than the RAM plus the page file. Task
Manager shows it under Performance > Memory as "Committed" (used / limit). A modded game commits far more than the
RAM it touches, so a PC can sit at 40% memory and still be at its commit limit. When commit runs out, the next
program to ask for memory is refused, the game included.

What helps, most first:

- **A larger page file.** It raises the limit. Windows Settings > System > About > Advanced system settings >
  Performance > Advanced > Virtual memory. A page file Windows manages, or a custom one with a high maximum, grows
  when it is needed as long as its disk has room; from 1.8.1 that growth counts as free.
- Fewer programs open beside the game.
- Saving and restarting the game: a private memory that grows minute after minute (see the log line below) is a
  leak in the game or another mod, and a restart gives it back.

**What Magelight does (1.8.1).** A page that is asked for opens whenever its own need fits: about 128 MB of free
commit when the page is already loaded and 320 MB when it has to load first, on a 1920x1080 screen, and more on a
larger one. It is checked once, when it is asked for, so the page opens the moment the memory is there. Separately,
when free commit falls below what the largest page needs to load, Magelight lets go of its hidden pages and stops
loading in the background, which gives memory back before a page has to be refused. The page you last had open stays
loaded, so opening it again stays cheap. Pages already on screen stay up and still take the mouse and keys. Pages
that were let go load again when they are next opened, and most come back on their own a minute or more after
memory recovers. (1.8.0 used one 768 MB floor for everything and kept every page closed until 1,152 MB were free
again.)

The log has lines like these:

```
Magelight: page files - C: 8.0 GB, at most 8.0 GB (they can still grow by 0.00 GB, counted as free commit)
Magelight: low memory - 0.28 GB of commit free of a 23.9 GB limit, the game's private memory 15.6 GB, Windows'
commit reading: at the maximum (the page files cannot grow) (under the 320 MB the largest page needs to load). Until
it recovers hidden views are released and nothing loads or prepaints in the background; a page that is asked for
still opens while its own need fits, and pages already shown stay up
Magelight: low memory - hidden views released: 4, 5, 9 (each loads its page again when shown, or once memory has
been back a while when it never hibernates)
Magelight: UI mode refused for view 7 - not enough free memory to load its page (0.21 GB of commit free of a 23.9 GB
limit, the game's private memory 15.6 GB, Windows' commit reading: at the maximum (the page files cannot grow); it
needs 320 MB). Windows' limit is the RAM plus the page file: a larger page file raises it
Magelight: low memory - view 12's first load waits until memory recovers
Magelight: memory recovered - 0.62 GB of commit free of a 23.9 GB limit, the game's private memory 15.2 GB,
Windows' commit reading: at the maximum (the page files cannot grow); background loads go on (1 views waited)
Magelight: views released for low memory load again, hidden: 4, 5
```

Reading them:

- `of commit free of a ... limit`: the room left, and the limit (the RAM plus the page files' sizes now). With `(...
  of it the page files can still grow by)`, part of the room is growth Windows has not made yet.
- `the game's private memory`: the whole Skyrim process, which tells whether the game is the one using the memory.
  Magelight's own share is the figures at the start of a `memory` line (see "Memory").
- `Windows' commit reading`: what Windows itself says, for whoever reads the log: `low use` or `normal` (plenty
  left), `high` (near the limit, the page files may still grow), `at the maximum` (near the limit, and they cannot)
  or `unread` (Windows did not let Magelight ask). Magelight decides nothing on it.
- `page files - ...` comes the first time the room under the limit runs short, and again when a page file's size
  changes: each file's size now and the most Windows may grow it to, and what that leaves (no more than the disk's
  free space, less 1 GB). A file whose size and maximum are equal is fixed and never grows.

On a PC whose page file can still grow, the line reads like this, and the growth is part of the free commit the
other lines give. For a file Windows manages, Magelight uses the maximum Microsoft documents when Windows reports
less, and the line says so:

```
Magelight: page files - C: 4.0 GB, at most 48.0 GB (Windows manages its size; it reported 4.0 GB) (they can still
grow by 44.00 GB, counted as free commit)
```

Before 1.8.0 a page that opened with too little memory could fail to allocate inside Ultralight, and the overlay then
turned itself off until the game restarted (the `std::bad_alloc` case above): nothing can say what a failure there
left half done, so Magelight does not try to carry on after one. A page already on screen can still hit that failure
if memory runs out completely.

`lowMemoryFloorMB` in `Magelight.json` is what a 1920x1080 page needs before it loads (320 MB). `0` turns the guard
off, which brings back the risk it guards against: when memory does run out, a page that opens can fail inside
Ultralight and the overlay turns itself off until the game restarts.

## A page error ends the UI or the game (stack overflow, 0xC00000FD)

`SEH exception 0xC00000FD ... in frame work — overlay disabled` in `Magelight.log`, or a crash whose
CrashLogger log names `EXCEPTION_STACK_OVERFLOW` with `MgWCore.dll+0x173F003` at the top (Magelight
1.5.0, Ultralight 2.0; `MgWCore.dll+0x18CB970` on Magelight 1.3.x and earlier, which crash logs name
`JSC::VM::throwException+0x160`, the nearest name the DLL exports, not the code that failed).

**Why.** Every page runs its scripts on a stack, and the web engine stops a runaway script some way
short of that stack's end. CrashLogger SSE AE VR 1.23.0 and later holds back the last 64 KB of the
game's main-thread stack for its own crash handler (a stack guarantee; the log line `the game's frame
leaves ... KB of its stack at Present (...; 64 KB of it held back by a stack guarantee)` says so). The
engine does not count that: when a page leaves an error uncaught (in a timer, a click handler, a
`requestAnimationFrame` callback), or a script reaches the recursion limit, the engine first claims
stack inside the held-back part, and Windows raises 0xC00000FD: Magelight turns its overlay off when it
can catch that, and otherwise the game crashes. Pages on the game's own stack meet this; pages on
Magelight's page stack do not.

**Magelight 1.5.0.** Pages run on a stack of their own by default, an 8 MB fiber on the game's main
thread (`pages run on a stack of their own (8 MB, a fiber on the game's main thread)` in the log, then
`WebKit's VM is up ...; the main thread holds its lock whenever it is off the page stack` once the first
page loads), where an uncaught error reaches the page's `error` event and a runaway script ends in
`RangeError: Maximum call stack size exceeded`, as in a browser. With the page thread (the default since 1.7.0) pages
run on Magelight's page thread instead, whose own stack is `ulFiberMB` (8 MB when 0) with no fiber
(`pages run on a thread of their own ...`, then `WebKit's VM is up ...; the page thread holds its lock between
frames`), and behave the same. `ulFiberMB` below 8 is raised to 8
(`ulFiberMB 4 is below 8, ...` in the log). With `"ulFiberMB": 0` in
`Magelight.json` and pages in the game's frame (VR, or `"pageThread": false`), pages run on the game's stack, and Magelight sizes the engine's stack reserve past the
guarantee the main thread holds when the first save loads (`JavaScript stack zones for pages on the game's stack, past a
64 KB stack guarantee ...` in the log): those errors are survived there too, but a page that lays itself
out from the bottom of a deep recursion, or one nested hundreds of elements deep, can still run the game's
stack out, and a script gets at most 384 KB of stack there (about 5 MB on the page stack), so a deep
recursion, or one call that spreads a very large array into arguments (`fn.apply(null, bigArray)`; 32768
numbers fit), ends in `RangeError` sooner. A guarantee another plugin sets after the first save loads is
not covered: the log then says
`the game's main thread now holds back ... KB of its stack (a stack guarantee), more than ...`. Magelight
1.2 and earlier always ran pages on the game's stack; 1.3.x runs them on the page stack unless
`"ulFiberMB": 0`.

**If it still happens on 1.5.0**, send: the whole `Magelight.log` (it holds the main thread's id, the
stack lines above, which view was open and the exception lines), the CrashLogger log if the game
crashed, your `Magelight.json` if you have one, your CrashLogger version, and what you clicked or opened
just before. If you can, install `MgStackTest` (`tools/stack-test` in Magelight's source: F7, then
**Run all tests**) and say how far it got. A crash in a thread other than the main thread at
`MgWCore.dll+0x2B34EA`, or an illegal instruction at `MgWCore.dll+0x1866F30`, is the page stack without
its lock (the 1.5.0 test builds before this fix crashed so at load with `"ulFiberMB"` set): report it,
with the log, and set `"ulFiberMB": 0` until a fix.

## "Magelight VEH" and "Magelight stall" lines

`Magelight VEH: exception ...` records each serious exception raised on any thread of the
game, once per place it happens (up to 64 places a session), including ones another mod raises and
handles itself. Each entry includes the stack and says `first chance`. The exception may be handled
later. Application-defined codes with the customer bit set appear as warnings, system faults as errors.
Keep the default `info` log level to see the thread stacks under a stall warning.
The `Magelight VEH:   #01 <module>+0x...` lines under it are the calls that led there, most recent
first: they tell a fault Magelight caused from another mod's or the game's own (a stack overflow
gets the one line only). Magelight never handles these exceptions, so the mod that raised one, the
game and CrashLogger see each as if Magelight were not there, and its faults while writing a crash
report are left out. The handler only notes the fault and returns; another thread writes the lines
a moment later, so this handler can no longer hang a crash before CrashLogger writes its report. A
game that dies at once (no CrashLogger) can end before the line is written: the crash report is the
record. `"exceptionTelemetry": false` in `Magelight.json` turns the handler off. `Magelight stall: ...`
records the stacks of the present and main threads when no frame was presented for longer than
`stallThresholdMs` (a long save or a hitch can do that). On flat it does not sample while
another program's window is in the foreground, since an alt-tabbed game stops presenting; when the game
presented nothing for longer than the threshold while away, one `none sampled` line gives that time. A
game window that stops responding is sampled even then. The first sample of a session also
records every other game thread (up to 64, labelled `other`), which names the thread a hang is
waiting on: post the whole block with a hang report. They are diagnostics written only to the log, and on their
own they do not mean Magelight crashed. Nothing is sent anywhere. With `pageThread`, a page frame that runs for 5 s
or more (a script that never returns) is named once: `the page thread has been in <stage> for N s - its pages are
frozen; the game goes on`, then `Magelight stall: page frame running for N ms — page thread ... stack`. Every page
is frozen then, since they share the one page thread, and a page opened afterwards does not appear; the game, and
the keys that close pages, keep working. `"stallWatchdog": false` turns it off too.

## A key typed into a page triggered another mod

On flat, while UI mode is on, Magelight mutes the engine's keyboard device: its DirectInput poll reads and discards the buffered keys instead of turning them into button events, so no keyboard button event exists anywhere in the engine — not for SKSE input sinks, not for mods that hook the input dispatcher (Immersive Equipment Displays' Backspace UI key was the field case), not for Papyrus `OnKeyDown` — and nothing replays into the game when the page closes. The page keeps typing through the window's own key messages, and so do Escape and Magelight's bound hotkeys. It also raises the engine's text-entry flag for the mods that check it. The mouse is untouched, and so is a gamepad unless the page opted in to the gamepad layer (1.6.0), whose pad events then end at Magelight's input sink. On VR the device is not muted (the page is typed from the engine's key events); Magelight takes each key out of the event chain before the input sinks registered after its own. A mod that asks Windows for the key state itself (`GetAsyncKeyState` or `GetKeyState`, which is how some plugins read their hotkeys) reads every keyboard key as up while a page holds UI mode, since 0.31.10; the log names each such plugin once (`keys <dll> polls are hidden while a page holds UI mode`), and `"blockPolledKeys": false` turns this off. Exempt: the plugin whose page holds UI mode, what that page lets through (1.8.0: `SetViewPolledKeys`, manifest `polledKeys`, `kUIModeFlagPassPolledKeys`; the log says `SetViewPolledKeys(<view>): reads pass for ...` or `RequestUIMode(<view>) lets every plugin's key reads through`, and names a plugin as hidden only at a read that really was), the mouse buttons, and Magelight's own runtime folder (`SKSE\Plugins\Magelight\`), whose web engine reads Shift, Ctrl and Alt that way for the page's own key events. A mod that still reacts reads the keyboard some other way (`GetKeyboardState`, raw input); report it with the mod name.
