# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)

"""Exercise the actual PowerShell checker against small Git index/worktree fixtures."""

import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


CHECKER = Path(__file__).resolve().parents[1] / "check_line_endings.ps1"
POWERSHELL = shutil.which("pwsh")
GIT = shutil.which("git")
ATTRIBUTES = (
    b"* text=auto eol=lf\n"
    b"*.txt text eol=lf\n"
    b"*.sln text eol=crlf\n"
    b"*.vcxitems text eol=crlf\n"
    b"*.filters text eol=crlf\n"
    b"*.tga -text\n"
)
BINARY = b"\x00binary\r\n\x00payload"


@unittest.skipUnless(POWERSHELL and GIT, "PowerShell 7 and Git are required")
class LineEndingTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory(prefix="morphic-line-endings-")
        self.addCleanup(self.directory.cleanup)
        self.root = Path(self.directory.name)
        self.environment = dict(os.environ)
        self.environment["GIT_CONFIG_NOSYSTEM"] = "1"
        self.environment["GIT_CONFIG_GLOBAL"] = os.devnull
        self.environment["NO_COLOR"] = "1"
        self.git("init", "--quiet")
        self.git("config", "core.autocrlf", "false")
        self.git("config", "core.safecrlf", "false")
        self.write(".gitattributes", ATTRIBUTES)

    def git(self, *arguments):
        return subprocess.run(
            [GIT, "-C", str(self.root), *arguments], env=self.environment,
            check=True, capture_output=True, text=True, timeout=30,
        )

    def write(self, name, content):
        (self.root / name).write_bytes(content)

    def stage(self):
        self.git("add", "--all")

    def check(self, expected_code, *messages):
        result = subprocess.run(
            [POWERSHELL, "-NoProfile", "-File", str(CHECKER), "-RepositoryRoot", str(self.root)],
            env=self.environment, capture_output=True, text=True, timeout=30,
        )
        output = result.stdout + result.stderr
        self.assertEqual(result.returncode, expected_code, output)
        for message in messages:
            self.assertIn(message, output)

    def test_auto_detected_binary_without_extension_rule(self):
        self.write("payload.asset", BINARY)
        self.stage()
        self.check(0)

    def test_explicit_binary_without_final_newline(self):
        self.write("payload.tga", b"binary-format-without-a-newline")
        self.stage()
        self.check(0)

    def test_valid_text_and_visual_studio_exceptions(self):
        self.write("source.txt", b"source\n")
        self.write("solution.sln", b"solution\r\n")
        self.write("items.vcxitems", b"first\r\nlast")
        self.write("project.filters", b"first\r\nlast")
        self.stage()
        self.check(0)

    def test_auto_text_with_wrong_working_tree_endings(self):
        self.write("notes.data", b"notes\n")
        self.stage()
        self.write("notes.data", b"notes\r\n")
        self.check(1, "notes.data: working tree is crlf; expected lf")

    def test_auto_text_without_final_newline(self):
        self.write("notes.data", b"notes")
        self.stage()
        self.check(1, "notes.data: missing final newline")

    def test_forced_text_does_not_skip_binary_bytes(self):
        self.write("source.txt", BINARY)
        self.stage()
        self.check(1, "source.txt: index is -text; expected normalized LF")

    def test_text_index_replaced_by_binary_working_tree(self):
        self.write("notes.data", b"notes\n")
        self.stage()
        self.write("notes.data", BINARY)
        self.check(1, "notes.data: working tree is -text; expected lf")

    def test_binary_index_replaced_by_text_working_tree(self):
        self.write("payload.asset", BINARY)
        self.stage()
        self.write("payload.asset", b"notes\n")
        self.check(1, "payload.asset: index is -text; expected normalized LF")

    def test_visual_studio_file_still_requires_crlf(self):
        self.write("solution.sln", b"solution\r\n")
        self.stage()
        self.write("solution.sln", b"solution\n")
        self.check(1, "solution.sln: working tree is lf; expected crlf")


if __name__ == "__main__":
    unittest.main()
