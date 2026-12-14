# Manifest mods — `Data/Magelight/<modId>/manifest.json`

A folder under `Data/Magelight/` is a Magelight mod. Its `manifest.json` names the pages the
host should create at data-load, with no DLL and no script. A static HUD widget is a zero-code
mod; a config page bound to a hotkey is also fully zero-code (hotkeys landed in 0.12.0). A DLL that calls
`RegisterMod` with the same `modId` **adopts** the manifest mod (its views, session and identity
are already there) and can then drive them through the v4 API.

## Layout

```
Data/Magelight/CompassPlus/manifest.json
Data/Magelight/CompassPlus/views/hud/index.html      (+ assets, relative paths)
```

The folder name is the `modId`: leave `modId` out, or give the folder's name (letter case aside). A
manifest whose `modId` differs from its folder name is refused with a log line naming its path, so
a folder whose name is not a valid slug (`My HUD`, say) cannot hold a manifest mod: rename the
folder. A manifest can claim only the slug of the folder it sits in, and the folder is the
identity: a `manifest.json` added to another mod's folder claims that mod's slug, and a DLL that
registers the slug adopts the views it declares, whether it registers before or after Magelight
reads the manifests (see "What happens at runtime"). A plugin whose DLL adopts a manifest mod
should ship that manifest itself. Everything the manifest
references must live inside the folder (relative paths only, no `..`).

## Schema

```json
{
  "modId": "CompassPlus",
  "name": "Compass Plus",
  "version": "1.2.0",
  "minHost": "0.11.0",
  "session": "isolated",
  "network": "file",
  "views": {
    "hud": {
      "path": "views/hud/index.html",
      "layer": "hud",
      "anchor": "top-right",
      "x": 24, "y": 24, "w": 320, "h": 96,
      "clickThrough": true,
      "startVisible": true
    },
    "config": {
      "path": "views/config/index.html",
      "layer": "panel",
      "fullscreen": true
    }
  }
}
```

| Key | Default | Meaning |
|---|---|---|
| `modId` | folder name | Must equal the folder name (letter case aside). Slug `[A-Za-z0-9_.-]`, 1..32 chars, unique per load order (case-insensitive). `Magelight` is the host's own and is refused (1.11.0) |
| `name` | `modId` | Display name for user-facing messages |
| `version` | `0.0.0` | Informational (`a.b.c`) |
| `minHost` | `0.0.0` | Refused with a log line if the running Magelight is older |
| `session` | `isolated` | `isolated`: this mod's own localStorage/IndexedDB jar under `Magelight-cache/<modId>/`. `default`: the shared jar (only if you must share with a v1-v3 consumer; scripts then cannot drive the mod, since that jar holds plugins' storage). A manifest whose `modId` equals a plugin's custom session name is refused |
| `network` | `file` | Host 0.30.0+. What the mod's pages may reach. `file`: files under `Data\Magelight`, registered page folders and the host's runtime folder, nothing over the network. `loopback`: also `http(s)` and `ws(s)` to this machine (`localhost`, `127.0.0.1`), e.g. a companion app's local server. `any` is refused with a log line and the mod stays file-only: internet reach is a plugin's call (C++ `SetNetworkPolicy`). Before 0.30.0 every page could reach loopback; a mod that relied on that now declares `"loopback"` |
| `readFolders` | — | Host 1.12.0+. Folders inside the game's `Data` folder that the mod's pages may list and read with `magelight.files` (see "Reading files"), e.g. `["SKSE/Plugins/MyTool/data"]`. Relative to `Data`, `/` or `\`; no `..`, drive, stream or device name; not `Data` itself, `SKSE` or `SKSE/Plugins` (too wide: they hold every SKSE plugin's settings); at most 16. Each folder is named in the log at load. Read-only |
| `views.<name>.path` | required | Page, relative to the mod folder |
| `layer` | `panel` | `hud` < `panel` < `popup` < `system` (z-order tier; `hud` never takes UI mode) |
| `anchor` | `top-left` | `top-left` `top-right` `bottom-left` `bottom-right` — `x`/`y` offset from that corner |
| `x` `y` `w` `h` | 0 | Pixels; `w`/`h` required unless `fullscreen` |
| `fullscreen` | false | Tracks the backbuffer; geometry ignored |
| `clickThrough` | false | Never receives input, never focused (HUD widgets) |
| `startVisible` | false | Shown as soon as it materializes |
| `curve` | false | Cyberpunk host only (MagelightCP): drawn bent like the game's own HUD (`CYBERPUNK.md` §4.1). The Skyrim host logs it as unknown |
| `hotkey` | — | A DirectInput scancode number or a name: `F1`..`F12`, `Insert` `Home` `Delete` `End` `PageDown`, `Numpad0`..`Numpad9`, `Backslash` `Grave` `Minus` `Equals` (`0`, `none` or `off` = no key). A `hud`/click-through view toggles visibility; any other view toggles UI mode (opens with cursor + suspended controls; closes on the same key, or on Escape unless the page has taken Escape, and always on the host's toggle key). `PageUp` is the host's toggle key and is refused. Pick a key neither the game nor the host uses (not F5 Quicksave, F9 Quickload, F12 Steam's screenshot key or PageUp) and one other mods are unlikely to use: the press that opens a view also reaches the game. One binding per key process-wide; a clash is logged and the first binder keeps it. Players can rebind any view's key in `Magelight.json` (`"hotkeys": { "ModId/viewName": "Insert" }`) |
| `vr` | — | VR only. Per-view placement: `{ "mode": "lazy"｜"head"｜"world", "distance": 1.6, "width": 1.4, "heightOffset": -0.15 }`. `lazy` (default for panels) places the panel level in front of you and lets it stay put until your gaze drifts ~30° or you move ~0.5 m, then it glides back. `head` glues it to your view (HUD widgets). `width` is the panel's width in metres; its height follows the page aspect. `"atGaze": true` (1.6.1) places it where you are looking, pitch included, tilted to face you, instead of level at eye height (best with `world`). Ignored on a flat runtime |
| `vrHotkey` | — | VR only. Open the view with a CONTROLLER instead of a key: `{ "button": "a", "modifier": "grip", "hand": "either" }`. Buttons: `menu` (B/Y), `grip`, `a` (A/X), `stick`, `trigger`, `touchpad`. `hand`: `either`｜`left`｜`right`. A bare button with no `modifier` also fires during gameplay, so prefer a modifier. Same gates as a key binding: never over an engine menu, the console or game text entry |
| `hotkeyPause` | false | On a non-hud view: pause the game while the view holds UI mode, whether its `hotkey` or the mod list opened it |
| `launcher` | — | Host 1.11.0+. Lists the view in the host's mod list, which the host's toggle key opens (see "The mod list"). `true`: listed under the mod's `name`. `{ "title": "Compass Plus", "icon": "icon.png" }`: `title` is the row's text (default: the mod's `name`; at most 48 characters, shown as plain text), `icon` a `.png` or `.jpg` inside the mod folder, relative path, at most 256 KB and best kept small (the row draws it about 48 pixels square at 1080p; 128 a side is plenty); a missing or refused icon is logged and the row gets a drawn letter. Only a view that can take UI mode can be listed: a `hud` or click-through view is refused. With it, `hotkey` is optional. The Cyberpunk host reads it too (its list has its own key, `docs/CYBERPUNK.md`) |
| `prepaint` | false | Host 0.31.11+. Paint the page while hidden, about 1.5 s after it loads (and, from 1.5.0, once more when it settles, which is the paint with its images), so its first show does not paint the whole page in one frame (see [CPP.md](CPP.md), "A painted first open"). The texture stays allocated while the view lives, unless it hibernates or the game runs low on memory (1.8.0) |
| `mainMenu` | false | Host 1.7.1+, flat with the page thread. The page loads at the main menu and the view's `hotkey` opens it there. There is no world behind it: no player, no cell. See "Pages at the main menu" in `CPP.md` |
| `loadingScreen` | false | Host 1.10.0+, flat with the page thread. The view draws while the game's loading screen is up (when shown), and its page loads ahead of the world. It takes no input there: make it `clickThrough`. The game's main thread is loading meanwhile, so send the page its data before the load. See "Pages on loading screens" in `CPP.md` |
| `loadOnShow` | false | Host 0.31.0+. The page is not loaded until the view is first shown (its hotkey, a script's `ShowView`/`RequestUIMode`, a driving DLL): no load cost for a panel that is rarely opened. Its DOM ready, and anything a driver queued for the page, come after that first show. A `startVisible` view loads at once anyway |
| `cursor` | — | Host 0.31.0+. The view's own cursor (flat): `"views/cursor.png"` (the arrow image, hotspot at its top-left), `"none"` (the page draws its own pointer, so the host draws none over this view), or `{ "arrow": state, "pointer": state, "text": state, "press": true }` where a state is `"file.png"` or `{ "image": "file.png", "hotspot": [3, 1], "height": 28 }` (hotspot in image pixels; height in px at 1080p, scaled with the resolution, default the image's own). `pointer` shows over `cursor: pointer`/`grab`, `text` over text; a missing `pointer` uses `arrow`, a missing `text` keeps the host I-beam. `press` shrinks the image on a click. PNG or DDS, at most 256x256, relative to the mod folder. Also a top-level key: the default for every view of the mod without its own. The player can override it (`Magelight.json` `cursorForce`, `modCursors`). See [CPP.md](CPP.md), "Your own cursor" |
| `hiddenTimers` | `"throttled"` | Host 1.9.3+. `"full"`: the page's repeating timers (`setInterval`) keep their rate while the view is hidden; by default a hidden page's repeating timers are throttled. Read when the view's page is first created (a `Navigate` or reload keeps the value it was created with). For a page that must poll in the background |
| `hibernateMs` | 0 | Hidden this long → the view frees its texture; showing it reloads the page. Use on panels that are closed most of the time. From host 1.10.0 a view never shown counts from the moment its page loaded, so its first show reloads the page too (not a `prepaint` view: it stays loaded until it has been shown and hidden) |
| `gamepad` | — | Host 1.6.0+, flat only. While the view holds UI mode, a gamepad drives it and is kept from the game. `true` (or `"keys"`): A is Enter, B is Escape, the d-pad and left stick are the arrow keys, the right stick scrolls under the pointer, so a page that works with a keyboard works with a pad and needs no script. `"navigation"`: the page gets actions and moves focus with `window.magelight.gamepad` (see [SDK.md](SDK.md), "Gamepad"). An object takes `"style"` (`"keys"` or `"navigation"`) and `"cursor": true` (a right-stick click switches to a cursor the left stick moves). B (cancel) closes the view unless the page has taken Escape, as Escape does |
| `polledKeys` | — | Host 1.8.0+. While the view holds UI mode, other SKSE plugins that read keys with `GetAsyncKeyState` / `GetKeyState` get every keyboard key as up; this lets some reads through. `true`: every read. `{ "modules": ["VoiceChat.dll"], "keys": ["F5", "Ctrl", 71] }`: the plugins named (DLL file names) and the keys named (a name such as `"G"`, `"F5"`, `"Numpad1"`, `"Ctrl"`, `"PageDown"`, or a Windows virtual-key code, never a DirectInput scancode); with both, a read passes only when its plugin and its key are listed, and a missing list matches all. Each key you let through is also a key typed into your page that the other mod acts on. See [CPP.md](CPP.md), "Letting other plugins read keys" |
| `shareFocus` | false | Host 1.9.0+. While the view holds UI mode, a left click on a view (any mod's, this one's included) that sets `acceptFocus` moves the keyboard there (keys, typed text, the IME, the page's focus); UI mode itself stays this view's, and its hotkey does not close it while the keyboard is shared. See "Sharing the keyboard with another mod's view" in `CPP.md` |
| `acceptFocus` | false | Host 1.9.0+. A left click on this view takes the keyboard from a view that holds UI mode with `shareFocus` (or `kFocusShareGive` from C++); a click on that view takes it back |
| `hitTest` | `rect` | Host 1.9.2+. `"content"`: the pointer takes the view only where its page has an element, so the empty parts of a `fullscreen` view let clicks, hover and the wheel through to the view below. `<html>` and `<body>` never count, and `pointer-events: none` hides an element from the test: give a wrapper that covers the screen `pointer-events: none` and the panels inside it `pointer-events: auto`. `"rect"` (the default): the whole rectangle takes the pointer. See "Letting the pointer through a view's empty parts" in `CPP.md` |
| `sounds` | — | `{ "open": "open", "close": "close" }` — played by the host through the game's audio when this view enters / leaves UI mode (a page cannot play sound itself: Ultralight has no media stack). Names: `ok`/`click`, `cancel`, `prevnext`, `focus`/`hover`, `open`, `close`, `inactive` (the vanilla UIMenu* sounds), any vanilla `UI*`/`ITM*` descriptor by EditorID (`UIJournalOpen`, `ITMGoldUpSD`, …), `none`, or `Plugin.esp\|0xFormID` of any SNDR you ship. Button sounds need no code: put `data-ml-sound="click"` (on click) or `data-ml-sound-hover="focus"` (on hover, throttled) on the element. Host 0.29.0+ |
| `cursor` (top level) | — | Host 0.31.0+. The mod's default cursor, same forms as the view key; a view's own `cursor` replaces it |
| `dev` (top level) | false | Hot reload of PAGE files (HTML/CSS/JS) under the mod folder, after a 400 ms quiet window. Editing `manifest.json` itself (geometry, hotkeys, adding a view) needs a game restart — those are read once at load. Ship it `false` |

Unknown keys are ignored and logged (with a did-you-mean for a case or spelling slip); a wrong-typed value (`"w": "320"`) is logged and the default used. Every problem is logged with the file name and the view name; a bad
view never stops the other views or other mods.

## What happens at runtime

- kDataLoaded: the folder is scanned, the mod registered, views created (they load in the first
  in-game frames: since 0.31.0 a view not yet opened waits its turn and the views start one per
  frame, at most about a second per batch, a view being opened or `startVisible` first; a
  `loadOnShow` view waits for its first show). `Magelight.log` prints
  one line per manifest and one per error.
- Pages see `window.__MAGELIGHT__` and can call any listener a driving DLL or script registered on them.
  Without a driver, a page is static (or self-contained JS).
- A DLL adopting the mod gets its `ModId` back from `RegisterMod` and can `RequestUIMode`,
  `RegisterJSListenerEx`, `ReloadView`, etc. on the manifest's views. Resolve a view's
  id from its name with `FindView(mod, name, &id)` (0.26.8+; the Papyrus tier's `FindView`
  is the same call) — or `CreateViewEx` more of your own. Adoption makes the mod
  plugin-owned: from then on a script can only read it (`FindView`, `IsVisible`, …), not drive
  it. A manifest mod no DLL adopts is script-owned, and any script may drive its views
  ([PAPYRUS.md](PAPYRUS.md#which-mods-a-script-can-drive)). Adopt at `kDataLoaded` at the
  latest: a script that touches the mod first (`RegisterMod`, `CreateView`,
  `SetNetworkPolicy`) owns it for the session, and your `RegisterMod` then returns `InvalidMod`.
- SKSE sends `kDataLoaded` to plugins in load order, by DLL file name, so a DLL whose name sorts
  before `Magelight.dll` registers before the manifests are read. Its `RegisterMod` returns its
  mod as usual and the manifest's views join that mod when Magelight reads the folder, at its own
  `kDataLoaded` (host 1.10.1+; before, the manifest was refused and its views never existed). The
  views do not exist yet when your `RegisterMod` returns, so look them up with `FindView` later:
  on their `ViewDomReady`, which reaches your event sink, or at `kPostLoadGame` / `kNewGame`. The
  mod keeps the session you registered (a different manifest `session` is logged) and the name and
  version you gave, a `SetNetworkPolicy` you called first stands over the manifest's `network`, and
  an error in one of the manifest's views reaches your `onLog` as well as `Magelight.log`.

## The mod list

Host 1.11.0+. A page a player opens now and then, such as a settings page, does not need a key of its own. Give its
view `"launcher"` and it gets a row in the host's mod list:

```json
"views": {
  "config": {
    "path": "views/config/index.html",
    "layer": "panel",
    "fullscreen": true,
    "launcher": { "title": "Compass Plus", "icon": "icon.png" }
  }
}
```

- **Opening it.** The host's toggle key (PageUp unless `Magelight.json` sets `toggleKey`) opens the list while no page
  holds UI mode, and never over an engine menu, the console or the game's own text entry. Arrow keys or the mouse
  choose a card, Enter or a click opens it, typing searches the list, Escape or the toggle key closes it. A gamepad
  works in the open list (d-pad, A, B). With no listed view installed the key does what it always did: it only
  leaves UI mode.
- **What your page sees.** Nothing new. The view enters UI mode as it does from its `hotkey` (the same `__uimode`
  message, the same `UIModeEntered` for a DLL that adopted the mod), paused when `hotkeyPause` is set, and closes
  on Escape or the toggle key.
- **A view may have both** a `hotkey` and a row. A mod with several pages can list each one.
- **Older hosts** log `launcher` as an unknown key and ignore it. A mod whose page has no `hotkey` and relies on
  the list must set `"minHost": "1.11.0"`, or on an older host the page cannot be opened at all.
- **The player's say** (`Magelight.json`): `"launcher": { "enabled": false }` turns the list off, and
  `"launcher": { "hide": ["CompassPlus/config"] }` leaves rows out, by `ModId/viewName` as in `hotkeys`. A page
  that has no `hotkey` cannot be opened on an install where the list is off or its row is hidden.
- **Without a keyboard** the list opens with a chord the player sets, one control held and one pressed; none is
  set by default. In VR: `"launcher": { "vrChord": { "modifier": "grip", "button": "a", "hand": "left" } }`
  (the names of `vrHotkey` except `menu`, since B / Y leaves every page; `hand` is optional), which also closes
  the list. On a gamepad:
  `"launcher": { "padChord": { "modifier": "leftShoulder", "button": "start" } }` (the gamepad
  layer's names for the buttons and triggers; `TROUBLESHOOTING.md` lists them); it opens the list, and B closes it. The pad chord's button
  press is kept from the game, but the held control's own press reaches it, so the player should hold one that does
  little alone. With `"toggleKey": 0` and no chord, nothing opens the list.
- **At the main menu** the list shows only the views that are main-menu pages (`"mainMenu": true`), since no other
  page opens there. With none, the key does nothing there.
- **A view your plugin creates** is listed with `SetViewLauncherEntry` instead (`docs/CPP.md`, "The mod list"),
  and one a script creates with `Magelight.SetLauncherEntry` (`docs/PAPYRUS.md`).
- **Cyberpunk.** MagelightCP reads the same key. Its list has a key of its own, Page Up unless
  `settings.json` sets `launcherKey`, and the same `"launcher"` settings there (`enabled`, `hide`). It does not
  read `minHost`, so the line a list-only mod needs for the Skyrim host costs nothing there, and
  `capabilities.launcher` is 1 on a page while that host has its list (`docs/CYBERPUNK.md`).

The list is a launcher and nothing more: it draws no settings for you. `QueryCapability("launcher")` (a page:
`__MAGELIGHT__.capabilities.launcher`) is 1 while the player can open the list, and 0 when `Magelight.json` turned
the list off, or turned the toggle key off with no chord set for this runtime. It does not say whether a player
with only a controller can reach the list: with the key on and no chord set it is 1 on VR too.

## Reading files

A page cannot `fetch()` files (the network policy is a Content-Security-Policy, see `docs/SDK.md`, "What a page can
reach"). Since 1.12.0 a manifest mod that needs data from another folder names it, and its pages read it through the
page core:

```json
{ "modId": "MyViewer", "minHost": "1.12.0", "readFolders": ["SKSE/Plugins/MyTool/data"], "views": { ... } }
```

```js
const { entries, truncated } = await magelight.files.list('SKSE/Plugins/MyTool/data');
const info = await magelight.files.stat('SKSE/Plugins/MyTool/data/state.json');   // { dir, size, modified }
const text = await magelight.files.read('SKSE/Plugins/MyTool/data/state.json');
const bytes = await magelight.files.read('SKSE/Plugins/MyTool/data/icon.png', { as: 'base64' });
```

- **Paths** are relative to `Data` and must lie inside a folder `readFolders` names (the folder itself can be listed).
  `modified` is milliseconds since 1970; poll `stat` to see a file change. The host reads through the game's own view
  of `Data`, so files another mod installs through a mod manager are there.
- **Read-only, and bounded.** No writes, no deletes. A read takes at most 8 MB, a listing returns at most 4096 entries
  (sorted by name, `truncated` when there were more), and a view may have 16 requests waiting. Text is UTF-8 (a byte
  order mark dropped, invalid bytes read as U+FFFD); anything else, read as `base64`. The reads run on a thread of
  their own, never the game's, so a slow disk does not stall the game.
- **File delivery (1.12.1).** The 16 requests per document include replies waiting for JavaScript. Across all
  documents the host allows 256 requests and 64 MiB of encoded replies, plus room for small refusals. A full
  budget rejects with `busy`. Wait for outstanding reads before retrying. File replies have a separate queue
  from ordinary messages. Each page frame delivers up to 1 MiB across views or one larger reply. Replacing
  or hibernating the document discards its outstanding work.
- **Links.** A folder link (a junction or symbolic link) inside a declared folder is refused, so a page cannot be led
  out of it; the declared folder itself and a file may be links (some mod managers deploy every file as one).
- **Refusals** reject the promise with an `Error` whose `code` says why: `unavailable` (no host, or one older than
  1.12.0), `off` or `denied` (the player turned reads off), `not-declared`, `outside`, `bad-path`, `bad-request`,
  `busy`, `not-found`, `not-a-folder`, `not-a-file`, `too-large`, `link`, `io`.
- **What it does not change.** Reads give a page data, not reach: what it can send anywhere is still its `network`
  policy, and a manifest can never ask for the internet. A folder you name may still hold things a player would not
  want read, such as another mod's settings with an API key in them: name the narrowest folder that holds your data.
- **The player's say** (`Magelight.json`): `"readFolders": false` turns reads off for every mod, and
  `"readFolders": { "deny": ["MyViewer"] }` for the mods named. `QueryCapability("readFolders")` (a page:
  `__MAGELIGHT__.capabilities.readFolders`) is 0 while reads are off for everyone.
- **Older hosts** log `readFolders` as an unknown key, and `magelight.files` is not there: guard with
  `magelight.files` (or the SDK's `host.files`, which rejects `unavailable`), or set `minHost`.

## Sessions

Each mod's views run in an Ultralight Session named after the mod, so `localStorage`,
IndexedDB and cookies never collide between mods. The jar lives under
`My Games\Skyrim Special Edition\SKSE\Magelight-cache\<modId>\` (`Skyrim VR` on VR,
`Skyrim Special Edition GOG` on GOG). Views created through the
v1-v3 API stay in the shared `default` session (SeverActions relies on that today).

The jar belongs to the install, not the save: every save, character and mod-manager profile
shares it, and loading a save does not roll it back. Keep per-playthrough state in the save
(through your script or DLL).

Separate jars keep mods from colliding; they are not a secret store. Any DLL can run JavaScript
in any view, and any script in any view of a script-owned mod (a manifest mod no DLL adopted);
either can read the page's storage that way. Keep secrets (passwords, API keys, tokens) out of
page storage.
