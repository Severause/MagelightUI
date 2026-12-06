# Contributing to Magelight UI

Thanks for helping. The short version: keep the ABI append-only, respect the invariants,
and check rendering changes in the desktop harness before asking for a game test.

## Building the host

1. Put the Ultralight SDK (the build of record, 2.0.0-beta.3 Free) in `extern/ultralight/` — see
   [extern/README.md](extern/README.md) (third-party binaries and sources, never committed).
2. Install standalone vcpkg (`git clone https://github.com/microsoft/vcpkg C:\vcpkg`, then
   `C:\vcpkg\bootstrap-vcpkg.bat`), or set `VCPKG_ROOT` to an existing standalone one;
   `build.ps1` falls back to `C:\vcpkg` and ignores the copy Visual Studio bundles.
   Then `powershell -ExecutionPolicy Bypass -File build.ps1` — configures with CMake/Ninja/MSVC
   + vcpkg, builds `Magelight.dll` and `MagelightGPU.dll`, and stages an installable
   layout at `C:\b\mgl\stage`. Add `-Examples` to stage the example mods too. It refuses
   any Ultralight SDK but the pinned build of record, and compiles `Magelight.pex` with the
   game's Papyrus compiler, found through Steam's library folders or the
   `MAGELIGHT_SKYRIM_DIR` environment variable (the Skyrim Special Edition game folder).
3. `tools/check_stage.ps1` lints the stage (namespaced runtime names patched everywhere,
   required files, version coherence). It runs in CI on every PR.

### The Ultralight SDK pin

`build.ps1` builds only against the SDK build of record, `2.0.0-beta.3` (`VERSION.txt` in
the SDK):

- **Locally**, any other SDK is refused. Copy a verified `extern/ultralight/` from a machine
  that has one, or open an issue: moving the pin is the maintainer's call, because the renamed
  runtime, the compiled-in platform sources and the notices have to be re-verified against the
  new build (RELEASING.md section 0).
- **In CI**, pull requests build against the pinned SDK the Actions cache holds from `main`.
  If that cache has expired, the fetch step downloads the pinned archive from Ultralight and
  checks its SHA-256. Once Ultralight no longer serves that build, it fails with the pin message
  on every run until a maintainer re-seeds the cache (RELEASING.md section 2); nothing in a pull
  request can fix it.

The npm packages need no game: `npm ci && npm run build` at the repo root builds all
of `packages/` and the React example (run it before `build.ps1 -Examples`, which builds
the example against them). Scaffold a throwaway mod against your clone with
`node packages/create-magelight-view/index.js MyTest --local`.

## Testing a change

- **Rendering / page behavior:** `tools/desktop-harness` runs the GPU driver (or AppCore's
  reference) on any page without the game — always the first stop. See the README in that
  folder.
- **In game:** deploy the stage to a test install (game closed) and check `Magelight.log`
  in `Documents\My Games\Skyrim Special Edition\SKSE\` (`Skyrim VR` on VR,
  `Skyrim Special Edition GOG` on GOG). There is no automated test suite yet — say in the
  PR what you ran.
- **The headers shared with the Cyberpunk host:** `src/InputCore.h`, `src/JsBridgeCore.h`,
  `src/PathTextCore.h`, `src/HotkeyNames.h`, `src/MagelightCursorArt.h`, `src/LauncherCore.h` (with the
  `src/GamepadCore.h` it includes), `src/PageCoreScript.h` (with the page scripts it includes:
  `A11yScript.h`, `GamepadScript.h`, `HitTestCore.h`, `ImeScript.h`, `TooltipScript.h`) and the page
  `views/launcher/index.html` are built into
  `cyberpunk/` too. After changing one, run `.\build.ps1 -Cyberpunk`: it builds `cyberpunk/` and runs
  its offline test (`mlcp_view_test`) after the Skyrim build. Say in the PR that it passed.

## The Cyberpunk host

`cyberpunk/` (MagelightCP) was written by blackpotoftea, who knows that host and its game best. GitHub's
CODEOWNERS only takes people with write access, so this is a rule the maintainer keeps too, not a file:

- A pull request that changes `cyberpunk/`, `docs/CYBERPUNK.md` or one of the shared files listed above
  mentions `@blackpotoftea` in its description, so he sees it before it merges. His review is asked for,
  not required.
- The maintainer's own changes to those files reach `main` as a pull request with that mention, never as
  a direct push.

## The rules that get PRs rejected

- **The ABI is append-only** (`api/MagelightUI_API.h`). New calls go at the struct tail,
  the export table initializer stays in struct member order, and
  `python tools/check_abi.py` must pass (CI enforces it). Never reorder, retype, or
  renumber — a swapped pair compiles fine and calls the wrong function in every consumer.
- **The invariants in [CLAUDE.md](CLAUDE.md) are law.** Each one cost a debugging arc:
  one Ultralight thread, the load-listener locking rules, view lifetime in
  `ApplyPendingLifecycle`, POD-only frames inside SEH guards, keyboard containment in UI
  mode. Read them before touching `src/`.
- **Ultralight's platform code stays in the SDK** (invariant 4). The D3D11 driver adapted
  from it lives in `gpu/` only, reached from the host only through `gpu/MagelightGpuApi.h`
  (C ABI), with the zlib notice kept and modifications marked `// MG:`; the font loader and the
  async path's recorder are compiled from the SDK folder unmodified. Never copy SDK files into the repository (the
  compiled shaders are Ultralight's, licensed only for use with Ultralight), and never
  include `<AppCore/...>` in `src/`: AppCore.dll is not shipped.
- **Bump the version** (`CMakeLists.txt` `project(... VERSION x.y.z)`) and add a
  CHANGELOG.md entry for every deployable change. The "added in" table is how consumers
  pick their `minHost`. The full release checklist is [RELEASING.md](RELEASING.md).
- Docs and code ship together: behavior changes update MANIFEST/PAPYRUS/CPP/SDK docs in
  the same PR.

## Style

Match the file you are in. Comments say only what the code cannot: why, the contract
other code relies on, a warning that stops a known regression. One or two sentences, no
history (dates and incidents belong in the commit message or the CHANGELOG). No
reformatting sweeps, no drive-by refactors — a tidy, reviewable diff.

## Licensing of contributions

Contributions are accepted under the licence of the folder they land in: MIT for the
repository, zlib for `gpu/`.

## AI-assisted contributions

Welcome — this project is developed heavily with AI assistance. If you use an agent,
point it at [CLAUDE.md](CLAUDE.md) (architecture, invariants, build) and the review
rubrics in [.claude/agents/](.claude/agents/) (threading, ABI, GPU driver, packaging,
frontend, docs), and say in the PR that it was involved.

## Security issues

Never put the details of a security problem in a public issue — see
[SECURITY.md](SECURITY.md).
