# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)

"""Run reflection hybrid allocation failures in disposable child processes."""

import argparse
from pathlib import Path
import signal
import subprocess
import sys
import uuid


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, required=True)
    parser.add_argument("--output-directory", type=Path, required=True)
    args = parser.parse_args()
    binary = args.binary.resolve(strict=True)
    #  Retain evidence, but never accept logs from a previous invocation.
    root = args.output_directory.resolve() / uuid.uuid4().hex
    root.mkdir(parents=True)
    print(f"Reflection arena fatal evidence: {root}")
    for mode, live, requested in (
        ("growth-manager", "65536", "1 x 1"),
        ("tracked-index", "0", "1 x 65537"),
        ("tracked-payload", "0", "1 x 65537"),
        ("oversized", "0", "1 x 2147483649"),
        ("overflow", "0", None),
    ):
        output = root / mode
        output.mkdir(exist_ok=True)
        child = subprocess.run(
            [str(binary), "-t0", f"--reflection-arena-fatal={mode}",
             f"--output-directory={output}", f"--log-tag=arena-fatal-{mode}"],
            cwd=Path(__file__).resolve().parents[2],
            capture_output=True, text=True, timeout=30,
        )
        (output / "stdout.txt").write_text(child.stdout, encoding="utf-8")
        (output / "stderr.txt").write_text(child.stderr, encoding="utf-8")
        # Require the intended fatal mechanism, not just any nonzero return.
        #  Windows uses RaiseFailFastException, then a TerminateProcess fallback.
        expected = (0xC0000602, 0xC0000409) if sys.platform == "win32" else (-signal.SIGABRT,)
        if child.returncode not in expected:
            raise AssertionError(f"{mode}: exit {child.returncode}, expected {expected}\n{child.stdout}\n{child.stderr}")
        records = [path.read_text(errors="replace") for path in output.rglob("*direct*") if path.is_file()]
        evidence = next((record for record in records if "SPIRV-Reflect allocation failed:" in record), "")
        for field in ("identity=arena-fatal-fixture", "input=20", f"live={live}",
                      "requested=", "managers=1", "tracked=0", "owned="):
            if field not in evidence:
                raise AssertionError(f"{mode}: missing panic evidence {field!r}")
        if requested is not None and f"requested={requested} bytes" not in evidence:
            raise AssertionError(f"{mode}: wrong requested allocation")
        print(f"Reflection arena {mode}: isolated fatal exit and diagnostic verified")


if __name__ == "__main__":
    main()
