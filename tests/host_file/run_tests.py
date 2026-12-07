# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)

"""Run isolated Host/file acceptance cases and retain exact command evidence."""

import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import time


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--case", choices=("host", "native", "ownership", "abi"), required=True)
    parser.add_argument("--runtime", type=Path, help="Isolated runtime root, e.g. native Linux /tmp rather than a mounted Windows volume")
    args = parser.parse_args()
    binary = args.binary.resolve()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    runtime = args.runtime.resolve() if args.runtime else output / "runtime"
    option = {"host": "--host-file", "native": "--native-files",
              "ownership": "--bundle-requests", "abi": "--module-preamble"}[args.case]
    command = [str(binary), option, "--log-tag=stage1a4-host-file",
               f"--output-directory={runtime}"]
    timeout = 120 if args.case == "native" else 30
    record = {"case": args.case, "command": command, "timeout_seconds": timeout,
              "binary_sha256": hashlib.sha256(binary.read_bytes()).hexdigest(),
              "runner_sha256": hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
              "cwd": str(Path.cwd()), "runtime": str(runtime),
              "started_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())}
    started = time.monotonic()
    with (output / "console.log").open("wb") as console:
        try:
            completed = subprocess.run(command, stdout=console, stderr=subprocess.STDOUT,
                                       timeout=timeout, check=False)
            record["exit"] = completed.returncode
        except subprocess.TimeoutExpired:
            record["exit"] = None
            record["failure"] = "watchdog timeout; no quiescence or retirement inferred"
    record["elapsed_seconds"] = time.monotonic() - started
    if args.runtime and runtime.exists():
        shutil.copytree(runtime, output / "runtime-evidence")
    record["console_sha256"] = hashlib.sha256((output / "console.log").read_bytes()).hexdigest()
    (output / "result.json").write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(record, indent=2), flush=True)
    return 0 if record["exit"] == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
