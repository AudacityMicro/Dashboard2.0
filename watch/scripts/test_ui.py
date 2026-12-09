#!/usr/bin/env python3
"""Exercise the real LVGL UI on a headless framebuffer and render PNG evidence."""
import os
from pathlib import Path
import shutil
import struct
import subprocess
import zlib
from watch import ROOT, CACHE

compiler = os.environ.get("CXX") or shutil.which("g++") or shutil.which("clang++")
command = [compiler] if compiler else [str(CACHE / "zig-x86_64-windows-0.14.1" / "zig.exe"), "c++"]
lvgl = CACHE / "libraries" / "lvgl"
if not lvgl.exists():
    raise SystemExit("Run python watch/scripts/watch.py setup first.")
build = ROOT / "build" / "ui-tests"
build.mkdir(parents=True, exist_ok=True)
args = ["-O1", "-I" + str(lvgl), '-DLV_CONF_PATH="' + (ROOT / "tests" / "lv_conf.h").as_posix() + '"', "-x", "c"]
args += [str(p) for p in sorted((lvgl / "src").rglob("*.c"))]
args += ["-x", "c++", str(ROOT / "firmware" / "WatchOS" / "UI.cpp"), str(ROOT / "tests" / "ui_tests.cpp")]
executable = build / ("ui-tests.exe" if os.name == "nt" else "ui-tests")
args += ["-o", str(executable)]
if os.name != "nt":
    args += ["-lm"]
response = build / "compile.rsp"
# Clang and GCC response files use backslash escapes on all hosts.
response.write_text("\n".join('"' + arg.replace("\\", "/").replace('"', '\\"') + '"' for arg in args))
subprocess.run([*command, "@" + str(response)], check=True)
subprocess.run([str(executable)], cwd=build, check=True)


def chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))


for ppm in build.glob("*.ppm"):
    with ppm.open("rb") as f:
        assert f.readline() == b"P6\n"
        width, height = map(int, f.readline().split())
        assert f.readline() == b"255\n"
        rgb = f.read()
    scanlines = b"".join(b"\0" + rgb[y * width * 3:(y + 1) * width * 3] for y in range(height))
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(scanlines)) + chunk(b"IEND", b"")
    ppm.with_suffix(".png").write_bytes(png)
print("UI render evidence:", build)
