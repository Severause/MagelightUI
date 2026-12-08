#!/usr/bin/env python3
"""Run stage_load against a staged Skyrim host on Linux: cross-compile it, then run it under Wine.

    python3 tools/stage-load/check.py <stage dir>

Skyrim's host only: CommonLibF4RD resolves a game address as a Fallout 4 plugin loads and checks it against the
game's own executable, so that DLL loads in the game and nowhere else (docs/FALLOUT4.md).

MAGELIGHT_XWIN names the xwin splat (cmake/cross/clang-cl-xwin.cmake). MAGELIGHT_WINE is the command that runs a
Windows program, "wine" unless set; it is split like a shell line.
"""
import argparse
import os
import shlex
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
RUNS = (
    ("attach", ("loaded",), "the host DLL loads without the runtime"),
    ("exit", ("loaded",), "a process that loaded it exits cleanly"),
    ("create", ("loaded", "created"), "the host without the runtime registers a view (CreateView)"),
)


def build(out: Path) -> Path:
    xwin = os.environ.get("MAGELIGHT_XWIN")
    if not xwin:
        raise SystemExit("MAGELIGHT_XWIN is not set")
    exe = out / "stage_load.exe"
    includes = [f"/imsvc{xwin}/{d}" for d in ("crt/include", "sdk/include/ucrt", "sdk/include/um", "sdk/include/shared")]
    libs = [f"/libpath:{xwin}/{d}" for d in ("crt/lib/x86_64", "sdk/lib/um/x86_64", "sdk/lib/ucrt/x86_64")]
    subprocess.run(
        ["clang-cl", "--target=x86_64-pc-windows-msvc", "-Wno-msvc-not-found", "-fuse-ld=lld-link", "/nologo", "/std:c++20", "/EHsc", "/MT", "/W4", *includes,
         str(HERE / "stage_load.cpp"), f"/Fo{out / 'stage_load.obj'}", f"/Fe{exe}", "/link", *libs],
        check=True)
    return exe


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("stage", type=Path)
    args = parser.parse_args()
    host = args.stage.resolve() / "SKSE" / "Plugins" / "Magelight.dll"
    if not host.is_file():
        raise SystemExit(f"{host} not found")
    wine = shlex.split(os.environ.get("MAGELIGHT_WINE", "wine"))

    failed = 0
    with tempfile.TemporaryDirectory(prefix="mg-attach-", dir=args.stage.resolve().parent) as tmp:
        folder = Path(tmp)
        exe = build(folder)
        shutil.copy2(host, folder / "Magelight.dll")   # alone: the runtime is on none of its search paths
        for mode, lines, what in RUNS:
            try:
                run = subprocess.run([*wine, str(exe), "Magelight.dll", mode], cwd=folder, capture_output=True,
                                     text=True, errors="replace", timeout=120)
                said, code = run.stdout.splitlines(), run.returncode
            except subprocess.TimeoutExpired as e:
                said, code = (e.stdout or "").splitlines() if isinstance(e.stdout, str) else [], None
            ok = code == 0 and all(any(s.startswith(line) for s in said) for line in lines)
            print(f"  {'ok  ' if ok else 'FAIL'} {what}" + ("" if ok else f" (exit {code}, said {said})"))
            if mode == "create":
                for s in said:
                    if s.startswith(("plugin entry", "created")):
                        print(f"       {s}")
            failed += not ok
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
