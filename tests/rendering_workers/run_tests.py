# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)

"""Run the controlled Rendering worker handlers under a process watchdog."""

import argparse
import json
from pathlib import Path
import re
import subprocess
import time


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, required=True)
    parser.add_argument("--output-directory", type=Path, required=True)
    args = parser.parse_args()
    output = args.output_directory.resolve()
    output.mkdir(parents=True, exist_ok=True)
    command = [str(args.binary.resolve()), "--rendering-workers",
               "--log-tag=rendering-workers", f"--output-directory={output}"]
    started = time.monotonic()
    exit_code = None
    timed_out = False
    path = output / "workers.log"
    with path.open("w", encoding="utf-8") as log:
        try:
            exit_code = subprocess.run(command, cwd=Path(__file__).resolve().parents[2],
                                       stdout=log, stderr=subprocess.STDOUT, timeout=20).returncode
        except subprocess.TimeoutExpired:
            timed_out = True
            log.write("\nRenderingWorkers exceeded its 20-second watchdog.\n")
    console = path.read_text(encoding="utf-8", errors="replace")
    passed = exit_code == 0 and bool(re.search(r"^RenderingWorkers: [1-9]\d* passed, 0 failed$", console, re.M))
    result = dict(command=command, exit_code=exit_code, timed_out=timed_out,
                  elapsed_seconds=time.monotonic() - started, passed=passed)
    (output / "results.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(console)
    return 0 if passed else 1


if __name__ == "__main__":
    raise SystemExit(main())
