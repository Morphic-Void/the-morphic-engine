# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)
"""Acquire or verify Rendering's pinned Vulkan C headers without installing an SDK."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import stat
import sys
import tarfile
import tempfile
import urllib.request

TAG = "vulkan-sdk-1.4.321.0"
COMMIT = "2cd90f9d20df57eac214c148f3aed885372ddcfe"
ARCHIVE = f"Vulkan-Headers-{COMMIT}"
URL = f"https://codeload.github.com/KhronosGroup/Vulkan-Headers/tar.gz/{COMMIT}"
SHA256 = "e3865307e665f6a4ac4f7bbca7b3ba95e4191c7f8adf9f04b084ef514a2454e9"
TREE = "47ed6461f9e5053df6ff72a2c4a3990576fbb7144e0fad93f553a746ac48909e"
MANIFEST = "morphic-pin.json"
PIN = dict(tag=TAG, commit=COMMIT, url=URL, archive_sha256=SHA256, tree_sha256=TREE)
ROOT = Path(__file__).resolve().parents[1] / "build" / "dependencies"
DEVICES = {"AUX", "CON", "NUL", "PRN", "CONIN$", "CONOUT$"} | {
    prefix + digit for prefix in ("COM", "LPT") for digit in "0123456789¹²³"}


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def plain(path):
    info = path.lstat()
    if stat.S_ISLNK(info.st_mode) or getattr(info, "st_file_attributes", 0) & 0x400:
        raise ValueError(f"linked cache entry: {path}")
    if not (stat.S_ISDIR(info.st_mode) or stat.S_ISREG(info.st_mode)):
        raise ValueError(f"unexpected cache entry type: {path}")


def verify(destination):
    plain(destination)
    hashes = []
    for directory, folders, files in os.walk(destination):
        for name in folders + files:
            path = Path(directory) / name
            plain(path)
        for name in files:
            path = Path(directory) / name
            relative = path.relative_to(destination).as_posix()
            if relative != MANIFEST:
                hashes.append((relative, digest(path)))
    contents = "".join(f"{value}  {path}\n" for path, value in sorted(hashes))
    if hashlib.sha256(contents.encode()).hexdigest() != TREE:
        raise ValueError(f"header/licence tree checksum mismatch: {destination}")
    if json.loads((destination / MANIFEST).read_text(encoding="utf-8")) != PIN:
        raise ValueError(f"wrong header pin: {destination}")


def extract(package, staging):
    seen = set()
    for member in package:
        parts = member.name.split("/")
        if (parts[0] != ARCHIVE or "\\" in member.name or ":" in member.name
                or any(p in ("", ".", "..") or p.endswith((".", " ")) or
                       p.partition(".")[0].rstrip().upper() in DEVICES for p in parts)
                or not (member.isdir() or member.isfile())):
            raise ValueError(f"unsafe Vulkan archive member: {member.name}")
        key = member.name.casefold()
        if key in seen:
            raise ValueError(f"duplicate Vulkan archive member: {member.name}")
        seen.add(key)
        if len(parts) < 2 or parts[1] not in ("include", "LICENSE.md", "LICENSES"):
            continue
        target = staging.joinpath(*parts[1:])
        if member.isdir():
            target.mkdir(parents=True, exist_ok=True)
        else:
            target.parent.mkdir(parents=True, exist_ok=True)
            with package.extractfile(member) as source, target.open("xb") as output:
                shutil.copyfileobj(source, output)
    (staging / MANIFEST).write_text(json.dumps(PIN, indent=2) + "\n", encoding="utf-8")
    verify(staging)


def acquire(root, offline=False, verify_only=False):
    destination = root / "vulkan-headers"
    archive = root / (ARCHIVE + ".tar.gz")
    if archive.exists():
        plain(archive)
        if digest(archive) != SHA256:
            raise ValueError(f"archive checksum mismatch: {archive}")
    if destination.exists() or verify_only:
        verify(destination)
        return
    root.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=root, prefix="vulkan-acquire-") as temporary:
        staging = Path(temporary)
        if not archive.exists():
            if offline:
                raise ValueError(f"missing offline archive: {archive}")
            download = staging / "download"
            with urllib.request.urlopen(URL, timeout=60) as source, download.open("xb") as output:
                shutil.copyfileobj(source, output)
            if digest(download) != SHA256:
                raise ValueError(f"download checksum mismatch for {URL}")
            download.replace(archive)
        headers = staging / "headers"
        headers.mkdir()
        with tarfile.open(archive, "r:gz") as package:
            extract(package, headers)
        try:
            headers.rename(destination)
        except OSError:
            if not destination.is_dir():
                raise
            verify(destination)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--offline", action="store_true", help="allow extraction only from a verified cache")
    modes.add_argument("--verify", action="store_true", help="check installed pin and bytes without writing or downloading")
    args = parser.parse_args()
    try:
        acquire(ROOT, args.offline, args.verify)
    except (OSError, ValueError, tarfile.TarError) as error:
        print(f"Vulkan-Headers: {error}. Restore the pinned cache or run python tools/acquire_vulkan_headers.py "
              "with the invalid cache entry moved aside.", file=sys.stderr)
        return 1
    print(f"Verified Vulkan-Headers {TAG} ({COMMIT}), {ROOT / 'vulkan-headers'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
