# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)

"""Run the nine lifecycle Rendering cases in isolated headless Host processes."""

import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time

from process_checks import check_process

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests"))
from host_pump.run_tests import verify_worker_count

# Keep the cases and expected exits aligned with module_lifecycle/run_tests.ps1.
CASES = {"startup": 0, "drain": 0, "child-first": 0, "late-create": 0, "pressure": 0,
         "failure": 1, "link-failure": 1, "independent": 0, "platform": 0}
WATCHDOG = 30


def configure(runtime, case, workers):
    development = runtime / "development"
    development.mkdir()
    manifest = ROOT / "development/root-manifest.json"
    shutil.copyfile(manifest, development / manifest.name)
    for entry in json.loads(manifest.read_text(encoding="utf-8"))["roots"].values():
        (development / entry["source"]).mkdir(parents=True, exist_ok=True)
    modules = json.loads((ROOT / "tests/module_lifecycle/modules.json").read_text(encoding="utf-8"))
    if case == "platform":
        modules["defaults"]["platform"] = "platform.workers-fixture"
    (runtime / "modules.json").write_text(json.dumps(modules, indent=2) + "\n", encoding="utf-8")
    config = runtime / "bootstrap.cfg"
    config.write_text("module-inventory=modules.json\nlog-tag=workers\n"
                      f"host-workers={workers}\nlog-directory=development/logical-roots/test-logs\n",
                      encoding="utf-8")
    return config


def ordered_events(runtime, pid):
    rows = []
    for suffix in ("", "_direct"):
        log = runtime / f"development/logical-roots/test-logs/morphic_debug{suffix}.workers.p{pid}.log"
        for line in log.read_text(encoding="utf-8").splitlines():
            match = re.match(r"^\[(\d+)\]", line)
            if not match:
                raise RuntimeError(f"missing event sequence in {log.name}: {line}")
            rows.append((int(match[1]), line))
    events = "\n".join(line for _, line in sorted(rows)) + "\n"
    (runtime / "ordered.log").write_text(events, encoding="utf-8")
    if len({sequence for sequence, _ in rows}) != len(rows):
        raise RuntimeError("duplicate event sequence")
    return events


def run_lifecycle(engine, output, case, workers, selector, expected_exit, check):
    runtime = Path(tempfile.mkdtemp(prefix=f"{case}-{workers}-", dir=output))
    command = [str(engine), str(configure(runtime, case, workers))]
    environment = dict(os.environ, MORPHIC_LIFECYCLE_CASE=selector)
    environment.pop("DISPLAY", None)
    environment.pop("MORPHIC_INVENTORY_FIXTURE", None)
    result = dict(case=selector, command=command, requested_workers=workers, effective_workers=None,
                  expected_exit=expected_exit, watchdog_seconds=WATCHDOG, timed_out=False, passed=False)
    started = time.monotonic()
    try:
        with (runtime / "console.log").open("w", encoding="utf-8") as console, subprocess.Popen(
                command, cwd=runtime, env=environment, stdin=subprocess.DEVNULL,
                stdout=console, stderr=subprocess.STDOUT) as child:
            result["pid"] = child.pid
            try:
                child.wait(timeout=WATCHDOG)
            except subprocess.TimeoutExpired:
                result["timed_out"] = True
                child.kill()
                child.wait()
            result.update(exit_code=child.returncode, elapsed_seconds=time.monotonic() - started)
        events = ordered_events(runtime, child.pid)
        result["effective_workers"] = verify_worker_count(selector, runtime, events, workers)
        if result["timed_out"] or child.returncode != expected_exit:
            raise RuntimeError(f"timeout or wrong exit {child.returncode}, expected {expected_exit}")
        check(case, events)
        result["passed"] = True
    except (RuntimeError, OSError, UnicodeError) as error:
        result["error"] = str(error)
    finally:
        (runtime / "process-result.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    outcome = "passed" if result["passed"] else f"FAILED {result['error']}"
    print(f"{selector} ({workers} requested, {result['effective_workers']} effective) {outcome} in {runtime}",
          flush=True)
    return result["passed"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine", type=Path, required=True)
    parser.add_argument("--output-directory", type=Path, required=True)
    parser.add_argument("--host-workers", type=int, choices=(1, 2), required=True)
    args = parser.parse_args()
    output = args.output_directory.resolve()
    output.mkdir(parents=True, exist_ok=True)
    passed = [run_lifecycle(args.engine.resolve(), output, case, args.host_workers,
                            f"render-workers-{case}", expected, check_process) for case, expected in CASES.items()]
    return 0 if all(passed) else 1


if __name__ == "__main__":
    raise SystemExit(main())
