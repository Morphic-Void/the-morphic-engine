# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)

"""Run input acceptance through real Host and independently scheduled modules."""

import argparse
import errno
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time
import platform

CASES = ("lifecycle", "pressure", "transitions", "history-freshness", "work-pressure", "second-consumer", "shutdown-blocked",
         "ingress-loss", "acquisition-cleanup", "source-cleanup", "load-smoke", "load")
EVDEV = ("evdev-empty", "evdev-denied", "evdev-delivery", "evdev-smoke", "evdev-observe")
EVIDENCE = ("STATE ", "DEVICE ", "FOCUS ", "OVERLAP ", "COMMAND ", "ENDPAD ", "SESSION close ", "EDGE ", "AXIS ")


def observe(process, runtime, timeout, deadline):
    from evdev_panel import Panel, fields, panel_rows
    print(f"Controller observation in {runtime}. Focus the window. 1-4 select, C context, R assign, U unassign, Esc finish.", flush=True)
    panel, pending = None, ""
    pads, latest = {}, {}
    try:
        with (runtime / "console.log").open(encoding="utf-8", errors="replace") as log:
            while True:
                status = process.poll()
                lines = (pending + log.read()).split("\n")
                pending = lines.pop()
                for line in lines:
                    if line.startswith("WINDOW ") and status is None and not panel:
                        panel = Panel(int(line.split()[1]))
                    elif line.startswith("EDGE "):
                        edge = fields(line)
                        latest[edge["pipe"], edge["token"]] = edge["button"] + (" down" if int(edge["active"]) else " up")
                    elif line.startswith("PAD "):
                        pads[line.split()[1].strip("*")] = fields(line)
                    elif line.startswith("SESSION live ") and panel and status is None:
                        panel.draw(panel_rows(fields(line), pads, latest))
                    if line.startswith(("STATE ", "DEVICE ", "FOCUS ", "OVERLAP ", "COMMAND ", "ENDPAD ", "SESSION close ")):
                        print(line, flush=True)
                if status is not None:
                    return status
                if time.monotonic() >= deadline:
                    raise subprocess.TimeoutExpired(process.args, timeout)
                time.sleep(0.05)
    finally:
        if panel:
            panel.close()


def wait_for_observation(process, runtime, timeout):
    deadline = time.monotonic() + timeout
    try:
        return observe(process, runtime, timeout, deadline), None
    except subprocess.TimeoutExpired:
        raise
    except Exception as error:
        # A display failure leaves the independently bounded Host in charge
        # of closing its readers, retiring borrows and unloading the modules.
        failure = f"Controller panel failed ({type(error).__name__}): {error}"
        print(f"{failure}. Waiting for Host PID {process.pid} to exit.", file=sys.stderr, flush=True)
        return process.wait(timeout=max(0.0, deadline - time.monotonic())), failure


def verify_evdev(args, runtime, events, report):
    from evdev_panel import fields, panel_rows
    sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "host_pump"))
    from run_tests import verify_worker_count
    report["effective_workers"] = verify_worker_count(args.source, runtime, events, args.host_workers)
    report.pop("rate")
    report["controllers"] = 4
    console = (runtime / "console.log").read_text().splitlines()
    report["evidence"] = [line for line in console if line.startswith(EVIDENCE)]
    required = ["Input Host: evdev windowless catalogue and four controller pipes ready",
                "Input Host: evdev borrows quiescent", "Host: Module platform endpoint retired",
                "Module unloaded on Host worker, mount platform", "Host: Module executive endpoint retired",
                "Module unloaded on Host worker, mount executive"]
    if args.source in ("evdev-empty", "evdev-denied", "evdev-delivery"):
        required.append("Input fixture: evdev calls retired and files closed")
    if args.source == "evdev-delivery":
        required += ["evdev 64 desktop actions and 128 actions per controller plus 250 more on pipe 4", "evdev replacement ",
                     "evdev controls, metadata, context and assignment passed, Escape observed with pending recovery"]
    snapshots = re.findall(r"Input Host: evdev backend (\d+) devices (\d+) error (\d+) overflow (\d+) revision (\d+)", events)
    if len(snapshots) != 1 or any(events.count(marker) != 1 for marker in required):
        raise RuntimeError(f"Missing evdev lifecycle evidence in {runtime}")
    order = [int(re.search(r"^\[(\d+)\].*?" + re.escape(marker), events, re.MULTILINE)[1]) for marker in required[:6]]
    if any(a >= b for a, b in zip(order, order[1:])):
        raise RuntimeError(f"Invalid evdev retirement order in {runtime}")
    report["retirement"] = dict(zip(required[:6], order))
    report["catalogue"] = dict(zip(("backend", "devices", "error", "overflow", "revision"), map(int, snapshots[0])))
    if args.source == "evdev-denied" and report["catalogue"]["error"] != errno.EACCES:
        raise RuntimeError(f"Expected a denied controller open in {runtime}")
    if args.source in ("evdev-delivery", "evdev-observe"):
        pads = {line.split()[1].strip("*"): fields(line) for line in console if line.startswith("PAD ")}
        sessions = [fields(line) for line in console if line.startswith("SESSION close ")]
        if len(sessions) != 1 or set(pads) != set("1234"):
            raise RuntimeError(f"Incomplete controller observation in {runtime}")
        report.update(final_pipes=pads, session=sessions[0], final_display=panel_rows(sessions[0], pads, {}))
    if args.source == "evdev-delivery":
        session = report["session"]
        if (session["exit"] != "escape" or session["omitted"] != "0" or session["observed_overlap"] != "f"
                or pads["1"]["pending"] != "1"):
            raise RuntimeError(f"Missing controlled observation outcomes in {runtime}")
        edges = [fields(line) for line in console if line.startswith("EDGE ")]
        axes = [fields(line) for line in console if line.startswith("AXIS ")]
        motion = [row for row in axes if row["pipe"] == "4" and row["axis"] == "LX"][64:]
        times = [int(row["ns"]) for row in motion]
        ages = [int(row["awake_ns"]) - int(row["ns"]) for row in motion]
        if (pads["4"]["usb"] != "054c:0ce6" or pads["4"]["loss"] != "0/0" or
                [float(row["value"]) for row in motion] != [1.0, 0.0] * 125 or
                any(b - a != 4_000_000 for a, b in zip(times, times[1:])) or min(ages) < 0):
            raise RuntimeError(f"Invalid 250 Hz controller burst in {runtime}")
        report["burst"] = dict(reports=len(times), source_span_ns=times[-1] - times[0],
                               elapsed_ns=int(motion[-1]["awake_ns"]) - times[0], max_age_ns=max(ages))
        if (len(edges) != int(session["edges"]) or len(axes) != int(session["axes"]) or
                {row["axis"] for row in axes} != {"LX", "LY", "RX", "RY", "LT", "RT"}):
            raise RuntimeError(f"Incomplete controlled event evidence in {runtime}")
        for slot in "1234":
            rows = [row for row in edges if row["pipe"] == slot]
            if ([int(row["active"]) for row in rows[:64]] != [1, 0] * 32 or
                    any(int(a["seq"]) >= int(b["seq"]) for a, b in zip(rows, rows[1:])) or
                    any(not int(row["awake_ns"]) or not int(row["ns"]) for row in rows)):
                raise RuntimeError(f"Invalid ordered button evidence on pipe {slot} in {runtime}")


def show_load_expiry(events):
    if "Input fixture: controller history expired" not in events:
        return
    for line in events.splitlines():
        if any(marker in line for marker in ("Platform report instance ", "Platform report disposal settled ",
                                             "Input Host: five independent pipes", "Input fixture: controller history expired",
                                             "Input fixture: expiry ", "Input Host: source loss ")):
            print(line, flush=True)


def process_cpu_seconds(process):
    if os.name != "nt":
        import resource
        usage = resource.getrusage(resource.RUSAGE_CHILDREN)
        return usage.ru_utime + usage.ru_stime
    import ctypes
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.GetProcessTimes.argtypes = [ctypes.c_void_p] + [ctypes.POINTER(ctypes.c_uint64)] * 4
    kernel.GetProcessTimes.restype = ctypes.c_int
    values = [ctypes.c_uint64() for _ in range(4)]
    if not kernel.GetProcessTimes(int(process._handle), *(ctypes.byref(value) for value in values)):
        return None
    return (values[2].value + values[3].value) / 10_000_000


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine", type=Path, required=True)
    parser.add_argument("--output-directory", type=Path, required=True)
    parser.add_argument("--host-workers", type=int, choices=(1, 2), default=2)
    parser.add_argument("--case", choices=CASES, default="lifecycle")
    parser.add_argument("--source", choices=("synthetic", "native", "ordinary", "x11-isolated", "x11-passive", "x11-physical", *EVDEV), default="synthetic")
    parser.add_argument("--trace", choices=("on", "off"), default="on")
    parser.add_argument("--rate", type=int, choices=(120, 500, 1000), default=1000)
    parser.add_argument("--pipes", type=int, choices=(1, 4), default=4)
    parser.add_argument("--seconds", type=int, choices=(60, 120), default=60)
    parser.add_argument("--server", choices=("Xephyr", "Xvfb"), default="Xephyr")
    parser.add_argument("--fullscreen", action="store_true")
    args = parser.parse_args()
    x11 = args.source.startswith("x11-")
    if args.source in EVDEV and not sys.platform.startswith("linux"):
        parser.error("evdev requires Linux")
    if x11 or args.source in EVDEV:
        args.trace = "off"
    if x11 and not sys.platform.startswith("linux"):
        parser.error("X11 requires Linux")
    if args.fullscreen and args.source not in ("x11-passive", "x11-physical"):
        parser.error("Fullscreen is for desktop observations only")
    if args.source != "synthetic" and args.case != "lifecycle":
        parser.error("Native/ordinary sources support the interactive lifecycle case only.")
    if args.source in ("native", "ordinary") and os.name != "nt":
        parser.error("Native observation currently requires Windows.")
    repository = Path(__file__).resolve().parents[2]
    subprocess.run([sys.executable, "-B", str(repository / "tests/input_host/check_sources.py"),
                    "--root", str(repository)], check=True)
    args.output_directory.mkdir(parents=True, exist_ok=True)
    runtime = Path(tempfile.mkdtemp(prefix=f"{args.case}-{args.host_workers}-", dir=args.output_directory)).resolve()
    development = runtime / "development"
    development.mkdir()
    manifest = repository / "development/root-manifest.json"
    shutil.copyfile(manifest, development / "root-manifest.json")
    for root in json.loads(manifest.read_text(encoding="utf-8"))["roots"].values():
        (development / root["source"]).mkdir(parents=True, exist_ok=True)
    config = runtime / "bootstrap.cfg"
    shutil.copyfile(repository / "tests/input_host/modules.json", runtime / "modules.json")
    config.write_text("module-inventory=modules.json\n"
                      "log-tag=input-host\n"
                      f"host-workers={args.host_workers}\n"
                      "log-directory=development/logical-roots/test-logs\n", encoding="utf-8")
    env = dict(os.environ, MORPHIC_INPUT_CASE=args.case, MORPHIC_INPUT_SOURCE=args.source, MORPHIC_INPUT_TRACE=args.trace,
               MORPHIC_INPUT_RATE=str(args.rate), MORPHIC_INPUT_PIPES=str(args.pipes), MORPHIC_INPUT_DURATION=str(args.seconds))
    if args.source in EVDEV and args.source != "evdev-observe":
        env.pop("DISPLAY", None)
    if x11:
        import x11_driver
        env["MORPHIC_INPUT_FULLSCREEN"] = str(int(args.fullscreen))
        env.pop("MORPHIC_INPUT_RATE", None)
        env.pop("MORPHIC_INPUT_PIPES", None)
    if os.name == "nt" and args.source == "synthetic":
        # Use the fixture's controlled display report during synthetic input tests.
        env["MORPHIC_PUMP_CASE"] = "platform-report-injected"
    panel_error = None
    with (runtime / "console.log").open("w", encoding="utf-8") as console:
        prior_cpu = process_cpu_seconds(None) if os.name != "nt" else 0.0
        started = time.perf_counter()
        if args.source == "x11-isolated":
            process = None
            result, idle_cpu = x11_driver.run(args, runtime, env, console)
        else:
            process = subprocess.Popen([str(args.engine.resolve()), str(config)], cwd=runtime, env=env,
                                       stdout=None if args.source == "x11-physical" else console, stderr=subprocess.STDOUT)
            try:
                timeout = max(120, args.seconds + 30)
                if args.source == "evdev-observe":
                    result, panel_error = wait_for_observation(process, runtime, timeout)
                else:
                    result = process.wait(timeout=timeout)
            except subprocess.TimeoutExpired:
                # Do not turn a watchdog into permission to reclaim live borrows.
                raise RuntimeError(f"Watchdog expired; cleanup unconfirmed for PID {process.pid}. "
                                   f"The runner did not terminate it. Inspect {runtime}") from None
        elapsed = time.perf_counter() - started
        cpu = process_cpu_seconds(process)
        if cpu is not None:
            cpu -= prior_cpu
    logs = list((development / "logical-roots/test-logs").glob("morphic_debug*.log"))
    events = "\n".join(log.read_text(encoding="utf-8") for log in logs)
    errors = [line for line in events.splitlines() if re.search(r"\[(assert|error|critical|fatal):", line)]
    passed = not result and "Input Host: acceptance passed" in events and not errors
    rows = [line.split(",") for line in (runtime / "console.log").read_text().splitlines()
            if line.startswith(("METRIC,", "WINDOW,", "PIPE,", "COUNTER,", "SOURCE,", "EXPECTED,", "DIAGNOSTIC,"))]
    report = {"source": args.source, "trace": args.trace, "workers": args.host_workers,
              "case": args.case, "engine": str(args.engine.resolve()), "rate": args.rate, "controllers": args.pipes,
              "passed": passed, "exit_code": result, "errors": errors,
              "elapsed_seconds": elapsed, "process_cpu_seconds": cpu,
              "platform": platform.platform(), "processor": platform.processor(), "logical_processors": os.cpu_count(),
              "metrics": [], "windows": [], "pipes": [], "expected_outputs": []}
    if args.source in EVDEV and passed:
        try:
            verify_evdev(args, runtime, events, report)
        except Exception as error:
            if not panel_error:
                raise
            errors.append(f"Host evidence check failed: {error}")
    if panel_error:
        report.update(host_passed=(passed and not errors), panel_error=panel_error, passed=False)
        errors.append(panel_error)
    if x11:
        report.pop("rate")
        report.update(effective_workers=x11_driver.verify(args, runtime, events), controllers=0, fullscreen=args.fullscreen)
        if args.source == "x11-isolated":
            report.update(idle_cpu_seconds=idle_cpu, server=args.server, process_cpu_seconds=None)
            if idle_cpu is None or idle_cpu > 0.15:
                raise RuntimeError(f"Idle Host CPU check failed; inspect {runtime}")
    for row in rows:
        if row[0] == "METRIC":
            report["metrics"].append(dict(zip(("window", "stage", "samples", "p50_ns", "p95_ns", "p99_ns", "max_ns"),
                                               [int(row[1]), row[2], *map(int, row[3:])])))
        elif row[0] == "WINDOW":
            report["windows"].append(dict(zip(("window", "rate", "controllers", "duration_ns", "offered", "admitted",
                                                "generator_max_late_ns", "wait_requests", "service_passes", "missing", "invalid", "excluded", "stale"), map(int, row[1:]))))
        elif row[0] == "PIPE":
            report["pipes"].append(dict(zip(("pipe", "action_high_water", "text_high_water", "published_actions", "published_text",
                                              "applied", "cancellations", "action_loss", "text_loss", "ingress_loss"), map(int, row[1:]))))
        elif row[0] == "COUNTER":
            report["counter_ticks_per_second"] = int(row[1])
        elif row[0] == "EXPECTED":
            report["expected_outputs"].append(dict(zip(("window", "pipe", "expected", "traced_applied"), map(int, row[1:]))))
        elif row[0] == "DIAGNOSTIC":
            report["diagnostics"] = dict(zip(("source_failed", "clock_errors", "publication_trace_overflow",
                                                "pump_trace_overflow", "consumer_trace_overflow"), map(int, row[1:])))
        else:
            report["source_losses"] = {"feed": int(row[1]), "history": int(row[2])}
    (runtime / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    if panel_error:
        raise RuntimeError(f"{panel_error}. Host exited with status {result}. Inspect {runtime}")
    if not passed:
        if args.case in ("load-smoke", "load"):
            show_load_expiry(events)
        raise RuntimeError(f"Input acceptance failed (exit {result}); inspect {runtime}")
    workers = report.get("effective_workers", args.host_workers)
    print(f"PASS {args.case}, workers={workers}, source={args.source}, trace={args.trace}: {runtime}", flush=True)


if __name__ == "__main__":
    main()
