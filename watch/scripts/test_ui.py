#!/usr/bin/env python3
"""Exercise the real LVGL UI on a headless framebuffer and render PNG evidence."""
import os
import hashlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import shutil
import struct
import subprocess
import zlib
from watch import ROOT, CACHE

compiler = os.environ.get("CXX") or shutil.which("g++") or shutil.which("clang++")
command = [compiler] if compiler else [str(CACHE / "zig-x86_64-windows-0.14.1" / "zig.exe"), "c++"]
c_compiler = os.environ.get("CC") or shutil.which("gcc") or shutil.which("clang")
c_command = [c_compiler] if c_compiler else [command[0], "cc"] if not compiler else None
if not c_command:
    raise SystemExit("Install a C compiler (gcc/clang), or set CC to its executable.")
lvgl = CACHE / "libraries" / "lvgl"
if not lvgl.exists():
    raise SystemExit("Run python watch/scripts/watch.py setup first.")
build = ROOT / "build" / "ui-tests"
build.mkdir(parents=True, exist_ok=True)
common = ["-O1", "-UNDEBUG", "-I" + str(lvgl), '-DLV_CONF_PATH="' + (ROOT / "tests" / "lv_conf.h").as_posix() + '"']
# Compile each language with its own driver. GCC's C++ driver can override the
# language selection of .c inputs when a mixed-language response file is used.
version = subprocess.check_output([*c_command, "--version"])
key = hashlib.sha256(version + (ROOT / "tests" / "lv_conf.h").read_bytes() +
                     (ROOT / "dependencies.json").read_bytes() + repr(common).encode()).hexdigest()[:16]
objects = build / ("lvgl-" + key)
objects.mkdir(exist_ok=True)
sources = sorted((lvgl / "src").rglob("*.c"))


def compile_c(entry):
    index, source = entry
    target = objects / f"{index}-{source.stem}.o"
    if not target.exists() or target.stat().st_mtime < source.stat().st_mtime:
        subprocess.run([*c_command, *common, "-std=gnu11", "-c", str(source), "-o", str(target)], check=True)
    return str(target)


with ThreadPoolExecutor(max_workers=min(4, os.cpu_count() or 1)) as pool:
    compiled = list(pool.map(compile_c, enumerate(sources)))
args = [*common, "-std=gnu++17", str(ROOT / "firmware" / "WatchOS" / "UI.cpp"),
        str(ROOT / "tests" / "ui_tests.cpp"), *compiled]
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
