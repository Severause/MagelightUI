#!/usr/bin/env python3
"""Stage a cross-built host as build.ps1 stages a Windows one: <build>/stage, laid out as Data.

    python3 tools/stage.py <build dir> [--game skyrim|fallout4] [--examples] [--pex Magelight.pex]

Not done here: the npm build of examples that have one, and the Papyrus compile. --pex stages a Magelight.pex compiled
elsewhere from the game's Magelight.psc (papyrus/, fallout4/papyrus/).
"""
import argparse
import shutil
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SDK = ROOT / "extern" / "ultralight"

# same length, so a name is patched in place wherever a binary carries it
RENAMES = {
    "UltralightCore.dll": "Magelight1Core.dll",
    "Ultralight.dll": "Magelight1.dll",
    "WebCore.dll": "MgWCore.dll",
}
EXTENDER_FOLDER = {"skyrim": "SKSE", "fallout4": "F4SE"}
HOST_VIEWS = ("gate", "keyboard", "launcher")
DEV_VIEWS = ("probe", "app")
EXAMPLE_DIRS_LEFT_OUT = ("node_modules", "src", "scripts", ".vite")
EXAMPLE_FILES_LEFT_OUT = ("package.json", "package-lock.json", "vite.config.ts", "tsconfig.json", "index.html")


def patch_module_names(path: Path) -> None:
    data = path.read_bytes()
    total = 0
    for old, new in RENAMES.items():
        for encoding in ("ascii", "utf-16-le"):
            a, b = old.encode(encoding), new.encode(encoding)
            total += data.count(a)
            data = data.replace(a, b)
    path.write_bytes(data)
    print(f"  patched {path.name} ({total} name refs)")


def stage_pex(source: Path, target: Path) -> None:
    """Copies a compiled script without the source path, user name and machine name its header records."""
    data = source.read_bytes()
    order = {bytes.fromhex("fa57c0de"): ">", bytes.fromhex("dec057fa"): "<"}.get(data[:4])   # Skyrim, Fallout 4
    if not order:
        raise SystemExit(f"{source} is not a compiled script")
    at = 16   # magic, version, game id, compile time
    header = bytearray(data[:at])
    for neutral in (b"Magelight.psc", b"", b""):
        (length,) = struct.unpack_from(order + "H", data, at)
        at += 2 + length
        header += struct.pack(order + "H", len(neutral)) + neutral
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(bytes(header) + data[at:])


def fresh_dir(path: Path) -> Path:
    shutil.rmtree(path, ignore_errors=True)
    path.mkdir(parents=True)
    return path


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("build_dir", type=Path)
    parser.add_argument("--game", choices=tuple(EXTENDER_FOLDER), default="skyrim")
    parser.add_argument("--examples", action="store_true", help="also stage the dev views and examples/<ModId>")
    parser.add_argument("--pex", type=Path, help="the game's Magelight.psc, compiled, to stage")
    args = parser.parse_args()

    build = args.build_dir.resolve()
    host = build / "Magelight.dll"
    if not host.is_file():
        print(f"{host} not found: build first", file=sys.stderr)
        return 1
    if (SDK / "VERSION.txt").read_text().strip() != "2.0.0-beta.3":
        print("extern/ultralight is not the SDK build of record, 2.0.0-beta.3", file=sys.stderr)
        return 1

    stage = build / "stage"
    plugins = stage / EXTENDER_FOLDER[args.game] / "Plugins"
    runtime = plugins / "Magelight"
    runtime.mkdir(parents=True, exist_ok=True)

    shutil.copy2(host, plugins)
    patch_module_names(plugins / "Magelight.dll")

    gpu = build / "MagelightGPU.dll"
    if gpu.is_file():
        shutil.copy2(gpu, runtime)
        patch_module_names(runtime / "MagelightGPU.dll")
    else:
        print("  (MagelightGPU.dll not built - CPU fallback only)")

    for old, new in RENAMES.items():
        shutil.copy2(SDK / "bin" / old, runtime / new)
        patch_module_names(runtime / new)

    shutil.copytree(SDK / "resources", fresh_dir(runtime / "resources"), dirs_exist_ok=True)
    if not (runtime / "resources" / "icudt67l.dat").is_file():
        print("resources staging failed (icudt67l.dat missing)", file=sys.stderr)
        return 1

    views = fresh_dir(runtime / "views")
    for name in HOST_VIEWS + (DEV_VIEWS if args.examples else ()):
        shutil.copytree(ROOT / "views" / name, views / name)
    if args.examples:
        for page in (ROOT / "views").glob("*.html"):
            shutil.copy2(page, views)

    shutil.copytree(ROOT / "assets", runtime, dirs_exist_ok=True)
    # the engine menus' blank movie, each game's own
    interface = ROOT / "interface" if args.game == "skyrim" else ROOT / args.game / "interface"
    shutil.copytree(interface, stage / "Interface", dirs_exist_ok=True)

    licenses = fresh_dir(runtime / "license")
    shutil.copy2(ROOT / "LICENSE", licenses / "LICENSE.txt")
    shutil.copy2(ROOT / "NOTICES.txt", licenses)
    shutil.copy2(ROOT / "THIRD_PARTY_LICENSES.txt", licenses)
    shutil.copy2(SDK / "license" / "EULA.txt", licenses)
    shutil.copy2(SDK / "license" / "LICENSE.txt", licenses / "Ultralight-LICENSE.txt")
    shutil.copy2(SDK / "license" / "NOTICES.md", licenses / "Ultralight-NOTICES.md")

    shutil.copytree(SDK / "inspector", fresh_dir(runtime / "inspector"), dirs_exist_ok=True)

    mods = stage / "Magelight"
    shutil.rmtree(mods, ignore_errors=True)
    if args.examples:
        shutil.copytree(ROOT / "examples", mods, ignore=shutil.ignore_patterns(*EXAMPLE_DIRS_LEFT_OUT))
        for mod in mods.iterdir():
            for name in EXAMPLE_FILES_LEFT_OUT:
                (mod / name).unlink(missing_ok=True)
        print(f"  examples staged -> {mods}")

    for readme in stage.rglob("README.md"):
        if readme.parent.name != "license":
            readme.unlink()

    shutil.rmtree(stage / "Scripts", ignore_errors=True)
    shutil.rmtree(stage / "Source", ignore_errors=True)
    if args.pex:
        stage_pex(args.pex, stage / "Scripts" / "Magelight.pex")
        if args.game == "skyrim":
            psc, sources = ROOT / "papyrus" / "Magelight.psc", stage / "Source" / "Scripts"
        else:
            psc, sources = ROOT / args.game / "papyrus" / "Magelight.psc", stage / "Scripts" / "Source" / "User"
        sources.mkdir(parents=True)
        shutil.copy2(psc, sources)
        print("  Papyrus: Magelight.pex staged")
    else:
        print("  WARNING: Magelight.pex NOT staged (pass --pex)")
    print(f"  Stage: {stage}  (install as a mod / copy into Data)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
