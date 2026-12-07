# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)

"""Record affected native module admission and existing H1/H2 protocol checks."""

import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import time


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    engine = args.engine.resolve()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    runner = Path(__file__).resolve().parents[1] / "host_pump/run_tests.py"
    records = []
    for workers in (1, 2):
        command = [sys.executable, str(runner), "--engine", str(engine),
                   "--output-directory", str(output / f"workers-{workers}"),
                   "--host-workers", str(workers), "--cases", "bad-old-size",
                   "bad-contract-omitted", "bad-contract-wrong", "normal",
                   "schema-process", "platform-report-preparation"]
        record = {"command": command, "started_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
                  "engine_sha256": hashlib.sha256(engine.read_bytes()).hexdigest(),
                  "runner_sha256": hashlib.sha256(runner.read_bytes()).hexdigest(),
                  "watchdog": "existing native protocol runner: 35 seconds per process; 300 second outer guard"}
        with (output / f"workers-{workers}.log").open("wb") as log:
            try:
                completed = subprocess.run(command, stdout=log, stderr=subprocess.STDOUT, timeout=300, check=False)
                record["exit"] = completed.returncode
            except subprocess.TimeoutExpired:
                record["exit"] = None
                record["failure"] = "outer watchdog; no quiescence or retirement inferred"
        records.append(record)
        (output / "result.json").write_text(json.dumps(records, indent=2) + "\n", encoding="utf-8")
        print(json.dumps(record), flush=True)
    return 0 if all(record["exit"] == 0 for record in records) else 1


if __name__ == "__main__":
    raise SystemExit(main())
