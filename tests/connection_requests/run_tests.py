# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)

"""Run Connection request regressions in separately bounded processes."""

import argparse
import json
from pathlib import Path
import subprocess
import time


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, required=True)
    parser.add_argument("--output-directory", type=Path, required=True)
    args = parser.parse_args()
    binary = args.binary.resolve()
    output = args.output_directory.resolve()
    output.mkdir(parents=True, exist_ok=True)
    cases = ['pod-reciprocal', 'pod-rejected', 'bulk-first', 'bulk-second', 'invalid', 'unavailable', 'correlations', 'pod-delayed-closing', 'pod-delayed-closed', 'pod-delayed-successor', 'pod-replacement', 'bulk-delayed-closing', 'bulk-delayed-closed', 'bulk-delayed-successor', 'bulk-replacement']
    cases.extend(["same-module", "distinct-instance", "changed-mode", "configured-wake-failure"])
    results = []
    for case in cases:
        started = time.monotonic()
        timed_out = False
        exit_code = None
        with (output / f"{case}.log").open("w", encoding="utf-8") as console:
            try:
                result = subprocess.run(
                    [str(binary), f"--connection-requests={case}",
                     f"--log-tag=connection-requests-{case}", f"--output-directory={output / case}"],
                    cwd=Path(__file__).resolve().parents[2],
                    stdout=console, stderr=subprocess.STDOUT, timeout=20)
                exit_code = result.returncode
            except subprocess.TimeoutExpired:
                timed_out = True
                console.write("\nConnectionRequests subprocess exceeded 20 seconds and was terminated.\n")
        # Require the report as well as successful exit: an ignored selector must fail.
        log = (output / f"{case}.log").read_text(encoding="utf-8", errors="replace")
        passed = exit_code == 0 and "ConnectionRequests:" in log and ", 0 failed" in log
        results.append(dict(case=case, exit_code=exit_code, timed_out=timed_out,
                            elapsed_seconds=time.monotonic() - started, passed=passed))
        print(f"ConnectionRequests {case}: {'PASS' if passed else 'FAIL'} ({results[-1]['elapsed_seconds']:.3f}s)")
        if not passed:
            print(log)
    (output / "results.json").write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")
    return 0 if all(result["passed"] for result in results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
