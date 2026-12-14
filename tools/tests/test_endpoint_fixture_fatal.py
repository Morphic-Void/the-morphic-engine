# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)

"""Verify that invalid endpoint fixture construction stops the child process."""

import argparse
from pathlib import Path
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, required=True)
    parser.add_argument("--output-directory", type=Path, required=True)
    args = parser.parse_args()
    output = args.output_directory.resolve()
    output.mkdir(parents=True, exist_ok=True)
    child = subprocess.run(
        [str(args.binary.resolve()), "-t0", "--endpoint-fixture-fatal",
         "--log-tag=endpoint-fixture-fatal", f"--output-directory={output}"],
        cwd=Path(__file__).resolve().parents[2], capture_output=True, timeout=20,
    )
    (output / "stdout.txt").write_bytes(child.stdout)
    (output / "stderr.txt").write_bytes(child.stderr)
    expected = b"SCommonEndpointFixture: execution initialisation failed"
    if child.returncode != 1 or expected not in child.stderr or b"capacity 0" not in child.stderr:
        raise AssertionError(f"Unexpected endpoint fixture exit {child.returncode}: {child.stderr!r}")
    print("Endpoint fixture rejected zero capacity with exit 1 and the expected diagnostic.")


if __name__ == "__main__":
    main()
