# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)
"""Verify acquisition failure boundaries without network or a shared-cache mutation."""

import io
import os
from pathlib import Path
import shutil
import sys
import tarfile
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import acquire_vulkan_headers as headers


class Acquisition(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.tree = self.root / "vulkan-headers"
        self.cache = self.root / (headers.ARCHIVE + ".tar.gz")
        network = patch.object(headers.urllib.request, "urlopen", side_effect=AssertionError("unexpected network access"))
        network.start()
        self.addCleanup(network.stop)

    def test_missing_pin(self):
        with self.assertRaises(FileNotFoundError):
            headers.acquire(self.root, verify_only=True)
        with self.assertRaisesRegex(ValueError, "missing offline archive"):
            headers.acquire(self.root, offline=True)
        self.assertFalse(self.tree.exists())

    def test_corrupt_archive(self):
        self.cache.write_bytes(b"invalid")
        with self.assertRaisesRegex(ValueError, "archive checksum mismatch"):
            headers.acquire(self.root)
        self.assertFalse(self.tree.exists())

    @unittest.skipUnless(hasattr(os, "mkfifo"), "requires filesystem FIFO support")
    def test_nonregular_installed_file(self):
        self.tree.mkdir()
        os.mkfifo(self.tree / "header")
        with self.assertRaisesRegex(ValueError, "unexpected cache entry type"):
            headers.acquire(self.root, verify_only=True)

    def test_cached_install_and_tamper(self):
        shutil.copyfile(headers.ROOT / self.cache.name, self.cache)
        headers.acquire(self.root, offline=True)
        self.cache.unlink()
        headers.acquire(self.root, verify_only=True)
        manifest = self.tree / headers.MANIFEST
        original = manifest.read_bytes()
        manifest.write_text("{}", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "wrong header pin"):
            headers.acquire(self.root, verify_only=True)
        manifest.write_bytes(original)
        (self.tree / "include/vulkan/vulkan_core.h").write_bytes(b"")
        with self.assertRaisesRegex(ValueError, "tree checksum mismatch"):
            headers.acquire(self.root, verify_only=True)

    def test_unsafe_members(self):
        for name, kind in (("../escape", tarfile.REGTYPE), ("include/link", tarfile.SYMTYPE),
                           ("include/hard", tarfile.LNKTYPE), ("C:/escape", tarfile.REGTYPE),
                           ("include/NUL", tarfile.REGTYPE), ("include/pipe", tarfile.FIFOTYPE)):
            with self.subTest(name=name):
                data = io.BytesIO()
                with tarfile.open(fileobj=data, mode="w") as package:
                    member = tarfile.TarInfo(f"{headers.ARCHIVE}/{name}")
                    member.type = kind
                    member.linkname = "../outside" if kind in (tarfile.SYMTYPE, tarfile.LNKTYPE) else ""
                    package.addfile(member)
                data.seek(0)
                with tarfile.open(fileobj=data) as package, self.assertRaisesRegex(ValueError, "unsafe"):
                    headers.extract(package, self.tree)
                self.assertFalse(self.tree.exists())


if __name__ == "__main__":
    unittest.main(verbosity=2)
