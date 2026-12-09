#!/usr/bin/env python3
"""Isolated, pinned Arduino CLI setup/build/upload. Python standard library only."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
import tarfile
import tempfile
import urllib.request
import zipfile

ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / ".cache"
LOCK = json.loads((ROOT / "dependencies.json").read_text())
INDEX = "https://espressif.github.io/arduino-esp32/package_esp32_index.json"


def download(url, target):
    if not target.exists():
        target.parent.mkdir(parents=True, exist_ok=True)
        print("Downloading", url, flush=True)
        temporary = target.with_suffix(target.suffix + ".part")
        urllib.request.urlretrieve(url, temporary)
        temporary.replace(target)
    return target


def cli_path():
    return CACHE / "cli" / ("arduino-cli.exe" if os.name == "nt" else "arduino-cli")


def run_cli(*args):
    subprocess.run([str(cli_path()), "--config-file", str(CACHE / "arduino-cli.yaml"), *map(str, args)], check=True)


def setup():
    CACHE.mkdir(exist_ok=True)
    if not cli_path().exists():
        host = "Windows_64bit.zip" if os.name == "nt" else "Linux_64bit.tar.gz"
        if platform.machine().lower() not in ("amd64", "x86_64"):
            raise SystemExit("This bootstrap supports Windows/Linux x86-64 hosts.")
        version = LOCK["arduino_cli"]
        name = f"arduino-cli_{version}_{host}"
        base = f"https://github.com/arduino/arduino-cli/releases/download/v{version}/"
        archive = download(base + name, CACHE / name)
        checksums = download(base + f"{version}-checksums.txt", CACHE / f"{version}-checksums.txt")
        expected = next(line.split()[0] for line in checksums.read_text().splitlines() if line.split()[-1] == name)
        if hashlib.sha256(archive.read_bytes()).hexdigest() != expected:
            raise SystemExit("Arduino CLI checksum mismatch")
        destination = CACHE / "cli"
        destination.mkdir(exist_ok=True)
        if os.name == "nt":
            with zipfile.ZipFile(archive) as z:
                z.extract("arduino-cli.exe", destination)
        else:
            with tarfile.open(archive) as t:
                member = t.getmember("arduino-cli")
                with t.extractfile(member) as source, cli_path().open("wb") as target:
                    shutil.copyfileobj(source, target)
            cli_path().chmod(0o755)
    config = {
        "board_manager": {"additional_urls": [INDEX]},
        "directories": {"data": str(CACHE / "data"), "downloads": str(CACHE / "downloads"), "user": str(CACHE / "user")},
    }
    # JSON is also valid YAML; paths are escaped correctly on Windows.
    (CACHE / "arduino-cli.yaml").write_text(json.dumps(config, indent=2))
    libraries = CACHE / "libraries"
    libraries.mkdir(exist_ok=True)
    for name, revision in LOCK["libraries"].items():
        marker = libraries / (name + ".revision")
        if marker.exists() and marker.read_text() == revision:
            continue
        archive = download(f"https://codeload.github.com/Xinyuan-LilyGO/{name}/zip/{revision}", CACHE / f"{name}-{revision}.zip")
        with tempfile.TemporaryDirectory(dir=CACHE) as stage:
            with zipfile.ZipFile(archive) as z:
                z.extractall(stage)
            source = next(Path(stage).iterdir())
            if name == "LilyGoLib":
                shutil.copytree(source, libraries / name, dirs_exist_ok=True)
            else:
                for folder in source.iterdir():
                    if folder.is_dir() and (folder / "library.properties").exists():
                        shutil.copytree(folder, libraries / folder.name, dirs_exist_ok=True)
        marker.write_text(revision)
    installed = CACHE / "data" / "packages" / "esp32" / "hardware" / "esp32" / LOCK["esp32_core"]
    if not installed.exists():
        run_cli("core", "update-index")
        run_cli("core", "install", "esp32:esp32@" + LOCK["esp32_core"])


def fqbn(radio):
    return LOCK["board"] + ":USBMode=hwcdc,CDCOnBoot=default,CPUFreq=160,PartitionScheme=app3M_fat9M_16MB,Revision=Radio_" + radio


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("command", choices=["setup", "build", "check-hardware", "upload", "ports", "monitor"])
    parser.add_argument("--port", help="Required for upload/monitor, e.g. COM5 or /dev/ttyACM0")
    parser.add_argument("--radio", default="SX1262", choices=["SX1262", "SX1280", "CC1101", "LR1121", "SI4432"])
    args = parser.parse_args()
    if args.command in ("upload", "monitor") and not args.port:
        parser.error("--port is required")
    setup()
    sketch = ROOT / "firmware" / "WatchOS"
    if args.command in ("build", "check-hardware", "upload"):
        if args.command == "check-hardware":
            sketch = ROOT / "examples" / "HardwareCheck"
        output = ROOT / "build" / sketch.name
        run_cli("compile", "--fqbn", fqbn(args.radio), "--libraries", CACHE / "libraries", "--build-path", output,
                "--warnings", "default", sketch)
        if args.command == "upload":
            run_cli("upload", "--fqbn", fqbn(args.radio), "--port", args.port, "--input-dir", output, sketch)
    elif args.command == "ports":
        run_cli("board", "list")
    elif args.command == "monitor":
        run_cli("monitor", "--port", args.port, "--config", "baudrate=115200")


if __name__ == "__main__":
    main()
