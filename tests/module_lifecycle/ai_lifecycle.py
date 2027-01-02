# Copyright (c) 2027 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)

"""Exercise the optional AI module through the lifecycle Executive in a real Host."""

import argparse
from pathlib import Path
import re
import sys

# Use the same private inventory, process watchdog and incident ordering as the
# Rendering worker cases driven by this Executive.
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "rendering_workers"))
from run_process import run_lifecycle
from process_checks import HOST, count, one, ordered, require

EXECUTIVE = "executive:executive"
WORKER = "executable:bg_file_io"


def check_process(case, events):
    for diagnostic in re.findall(r"^.*\[(?:warn\w*|assert|error|critical|fatal):.*$", events, re.MULTILINE):
        raise RuntimeError(f"unexpected diagnostic {diagnostic}")
    for marker in ("AI service ready", "AI admission closed", "AI service stopped",
                   "Host: Module ai service thread started,", "Host: Module ai execution activated",
                   "Host: Module ai service thread joined,", "Host: Module ai endpoint retired,",
                   "AI lifecycle: ready and resident", "Module unloaded on Host worker, mount ai"):
        count(events, marker, 3)
    count(events, "AI lifecycle: unloaded and absent", 2)
    pairs = re.findall(r"\[ai:ai\].* AI service ready instance ([1-9]\d*) endpoint ([1-9]\d*)$", events, re.M)
    require(len({i for i, _ in pairs}) == len({e for _, e in pairs}) == 3, "missing or reused AI identity")
    activations = list(re.finditer(r"\[executable:host\].* Host: Module ai execution activated$", events, re.M))
    unloads = list(re.finditer(r"\[executable:bg_file_io\].* Module unloaded on Host worker, mount ai$", events, re.M))
    require(len(activations) == len(unloads) == 3, "wrong AI coordinator or native unload worker")
    previous = one(events, HOST, "Host: Module inventory adopted before Executive selection")
    for index, (instance, endpoint) in enumerate(pairs):
        identity = f"instance {instance} endpoint {endpoint}"
        ready = one(events, "ai:ai", f"AI service ready {identity}")
        started = one(events, HOST, f"Host: Module ai service thread started, endpoint {endpoint}")
        active = one(events, EXECUTIVE, f"AI lifecycle: ready and resident instance {instance}")
        closed = one(events, "ai:ai", f"AI admission closed {identity}")
        stopped = one(events, "ai:ai", f"AI service stopped {identity}")
        joined = one(events, HOST, f"Host: Module ai service thread joined, endpoint {endpoint}")
        retired = one(events, HOST, f"Host: Module ai endpoint retired, endpoint {endpoint}")
        # The child can report ready before Host observes native startup.
        ordered(previous, started, activations[index])
        ordered(previous, ready, activations[index], active, closed, stopped, joined, retired, unloads[index])
        if index < 2:
            previous = one(events, EXECUTIVE, f"AI lifecycle: unloaded and absent instance {instance}")
            ordered(unloads[index], previous)
        else:
            shutdown = one(events, EXECUTIVE, f"AI lifecycle: requesting shutdown with active instance {instance}")
            ordered(active, shutdown, closed)
            ordered(shutdown, one(events, EXECUTIVE, f"Lifecycle fixture: {case} passed"),
                    one(events, WORKER, "Module unloaded on Host worker, mount executive"))
    ordered(unloads[-1], one(events, WORKER, "Worker exited"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine", type=Path, required=True)
    parser.add_argument("--output-directory", type=Path, required=True)
    parser.add_argument("--host-workers", type=int, required=True)
    args = parser.parse_args()
    if not 1 <= args.host_workers <= 0xffffffff:
        parser.error("--host-workers must be a positive 32-bit count")
    output = args.output_directory.resolve()
    output.mkdir(parents=True, exist_ok=True)
    return 0 if run_lifecycle(args.engine.resolve(), output, "ai-lifecycle", args.host_workers,
                              "ai-lifecycle", 0, check_process) else 1


if __name__ == "__main__":
    raise SystemExit(main())
