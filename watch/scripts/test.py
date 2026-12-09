#!/usr/bin/env python3
"""Run the portable C++ model tests; bootstrap a pinned compiler on Windows."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import zipfile
from watch import CACHE, ROOT, download

compiler = os.environ.get("CXX") or shutil.which("g++") or shutil.which("clang++")
if compiler:
    command = [compiler]
elif os.name == "nt":
    name = "zig-x86_64-windows-0.14.1"
    executable = CACHE / name / "zig.exe"
    if not executable.exists():
        archive = download(f"https://ziglang.org/download/0.14.1/{name}.zip", CACHE / (name + ".zip"))
        if hashlib.sha256(archive.read_bytes()).hexdigest() != "554f5378228923ffd558eac35e21af020c73789d87afeabf4bfd16f2e6feed2c":
            raise SystemExit("Zig checksum mismatch")
        with zipfile.ZipFile(archive) as z:
            z.extractall(CACHE)
    command = [str(executable), "c++"]
else:
    raise SystemExit("Install g++ or clang++, or set CXX to a C++ compiler executable.")
build = ROOT / "build" / "tests"
build.mkdir(parents=True, exist_ok=True)
executable = build / ("model-tests.exe" if os.name == "nt" else "model-tests")
subprocess.run([*command, "-std=c++17", "-UNDEBUG", "-Wall", "-Wextra", "-Werror", "-pedantic", str(ROOT / "tests" / "model_tests.cpp"), "-o", str(executable)], check=True)
subprocess.run([str(executable)], check=True)
