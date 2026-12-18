# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)

"""Portable real-module pump lifecycle acceptance, using a fresh runtime per case."""

import argparse
from contextlib import contextmanager
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time


REJECTED = ("bad-size", "bad-invocation-layout", "bad-progress-layout", "bad-version", "bad-flags", "bad-callback",
            "bad-old-size", "bad-contract-omitted", "bad-contract-wrong",
            "bad-provider-size", "bad-provider-version", "bad-provider-flags", "bad-provider-count",
            "bad-provider-stride", "bad-provider-mode", "bad-provider-null", "bad-provider-contract", "bad-provider-duplicate", "bad-provider-query")
PREPARATION_CASES = ("report-preparation-finish", "report-preparation-cancel")
CASES = ("platform-report-preparation", "facility", "normal", "sequence", "empty-provider", "schema-process", "platform-shell", "platform-report", "platform-report-injected",
         "platform-report-cancel", "platform-report-shutdown", "platform-report-departure") + REJECTED + (
         "duplicate-owner", "mixed", "ordered-unload", "ordered-shutdown", "activation-failed", "activation-null", "unauthorised-native-stop", "unauthorised-native-events", "invalid-submission", "pump-failed",
         "deactivate-failed", "shutdown-pending", "replacement", "inbox-full", "emergency",
         "cleanup-credits", "threaded-credits", "activation-timeout", "stop-timeout",
         "borrow-normal", "borrow-cancel", "borrow-abandoned", "borrow-shutdown", "borrow-provider-failed",
         "notify-normal", "notify-cancel", "notify-abandoned", "notify-replacement", "notify-shutdown",
         "modal-normal", "modal-full", "modal-shutdown", "modal-activation")
if sys.platform == "linux":
    CASES += ("linux-owner", "linux-malformed", "linux-failed")
NATIVE_CASES = ("platform-native-move", "platform-native-size", "platform-native-menu", "platform-native-report", "platform-native-preparation")


def verify_worker_count(case, runtime, events, requested):
    configurations = re.findall(
        r"\[executable:host\].* Host: Background workers ([12]), dedicated conditioning workers ([01]), "
        r"reported hardware threads (\d+)$", events, re.MULTILINE)
    if len(configurations) != 1:
        raise RuntimeError(f"{case}: expected one effective Host worker configuration; inspect {runtime}")
    workers, conditioning, hardware_threads = map(int, configurations[0])
    expected = min(requested, 2 if hardware_threads >= 8 else 1)
    if workers != expected or conditioning != workers - 1:
        raise RuntimeError(f"{case}: invalid effective Host worker configuration {configurations[0]}; inspect {runtime}")
    return workers


def verify_report_preparation(case, runtime, events, worker):
    def one(pattern):
        matches = list(re.finditer(r"^\[(\d+)\].*?" + pattern + r"$", events, re.MULTILINE))
        if len(matches) != 1:
            raise RuntimeError(f"{case}: expected one {pattern}; inspect {runtime}")
        return matches[0]

    def precedes(*matches):
        sequence = [int(match[1]) for match in matches]
        if any(before >= after for before, after in zip(sequence, sequence[1:])):
            raise RuntimeError(f"{case}: invalid milestone order {sequence}; inspect {runtime}")

    for marker in ("Host schema request conditioning", "Host schema output reclamation"):
        placements = [line for line in events.splitlines() if marker in line]
        if not placements or any(f"[executable:{worker}]" not in line for line in placements):
            raise RuntimeError(f"{case}: expected {marker} on {worker}; inspect {runtime}")
    prelude = one(r"H2 historical P0 (\d+) acquired before unload; P1 (\d+) edge ([1-9]\d*)")
    p0, p1 = prelude[2], prelude[3]
    if p0 == p1:
        raise RuntimeError(f"{case}: repeated Platform instance; inspect {runtime}")
    admitted = one(rf"H2 capture (\d+) instance {p1} schema accepted ([1-9]\d*) service request (\d+) operation ([1-9]\d*)")
    capture, request = admitted[2], admitted[4]
    finish = case == "report-preparation-finish"
    revision = 2 if finish else 1
    withdrawal = one(rf"Platform report withdrawal settled instance {p1} registration ([1-9]\d*)")
    published = one(rf"H2 publication settled capture {capture} request ([1-9]\d*) revision {revision} withdrawal {str(not finish).lower()}")
    pressured = one(rf"H2 closure and publication observed with 1025 ordinary results held; refresh {request}")
    preparing = one(rf"H2 consumer preparing token ([1-9]\d*) snapshot provider {p0} revision 1 grant ([1-9]\d*)")
    terminal = one(rf"H2 original terminal refresh {request} grant (\d+) success {str(finish).lower()}")
    historical = one(rf"H2 consumer release grant {preparing[3]} from snapshot 1")
    drained = one("H2 consumer settled original result, 1025 FIFO replies and all acquisition releases")
    consumer_retired = one("Module unloaded on Host worker, mount executive")
    provider_prepares = one(rf"H2 provider preparation instance {p1} token ([1-9]\d*)")
    provider_stop = one(rf"H2 provider stop with all obligations settled instance {p1}")
    source_release = one(rf"H2 provider release instance {p1} capture {capture} grant ([1-9]\d*) declaration false")
    disposed = one(rf"Platform report disposal settled instance {p1} capture {capture} declaration false")
    precedes(prelude, admitted, published, pressured, terminal, drained)
    precedes(preparing, historical, drained, consumer_retired, provider_prepares, provider_stop)
    precedes(admitted, source_release, disposed, provider_stop)
    if finish:
        delayed = one(rf"H2 delayed accepted publication {published[2]} before withdrawal ([1-9]\d*)")
        late_release = one(rf"H2 consumer release grant {terminal[2]} from snapshot 0")
        precedes(admitted, delayed, withdrawal, published, terminal, late_release, drained)
    elif terminal[2] != "0":
        raise RuntimeError(f"{case}: cancellation returned a grant; inspect {runtime}")
    for role, count in (("executive", 1), ("platform", 2)):
        if events.count(f"Module unloaded on Host worker, mount {role}") != count:
            raise RuntimeError(f"{case}: expected {count} actual {role} retirements; inspect {runtime}")


def verify_descriptor(case, runtime, events):
    last = -1

    def milestone(pattern):
        nonlocal last
        matches = list(re.finditer(r"^\[(\d+)\].*?" + pattern + r"$", events, re.MULTILINE))
        if len(matches) != 1 or int(matches[0][1]) <= last:
            raise RuntimeError(f"{case}: expected one ordered {pattern}; inspect {runtime}")
        last = int(matches[0][1])
        return matches[0]

    idle = milestone(r"Descriptor owner: idle deadline after (\d+) passes")
    milestone("Descriptor owner: generation 1 hangup delivered once, replaced fd 0 with generation 2")
    traffic = milestone(r"Descriptor owner: 2048 messages, 255 bytes, (\d+) overlapping slices, stopping while readable")
    milestone("Pump provider: begin stop")
    milestone("Descriptor owner: retired generation 2 on stop")
    milestone("Pump provider: stopped after continued progress")
    milestone("Pump provider: deactivated")
    milestone("Module unloaded on Host worker, mount rendering")
    milestone(r"Host: native wait timeouts [1-9]\d*, readiness [1-9]\d*, source failures 1")
    if not 0 < int(idle[2]) <= 128 or not 64 <= int(traffic[2]) <= 255:
        raise RuntimeError(f"{case}: unexpected idle or traffic dispatch counts; inspect {runtime}")


def create_runtime(args, case):
    repository = Path(__file__).resolve().parents[2]
    manifest = repository / "development/root-manifest.json"
    runtime = Path(tempfile.mkdtemp(prefix=f"{case}-{args.host_workers}-", dir=args.output_directory)).resolve()
    development = runtime / "development"
    development.mkdir()
    shutil.copyfile(manifest, development / "root-manifest.json")
    for root in json.loads(manifest.read_text(encoding="utf-8"))["roots"].values():
        (development / root["source"]).mkdir(parents=True, exist_ok=True)
    config = runtime / "bootstrap.cfg"
    shutil.copyfile(repository / "tests/host_pump/modules.json", runtime / "modules.json")
    config.write_text("module-inventory=modules.json\n"
                      "log-tag=pump\n"
                      f"host-workers={args.host_workers}\n"
                      "log-directory=development/logical-roots/test-logs\n", encoding="utf-8")
    return runtime, development, config


@contextmanager
def report_display(args, env, runtime):
    env.pop("MORPHIC_ISOLATED_REPORT", None)
    if not args.isolated_report:
        yield
        return
    from run_x11 import isolated
    with isolated(args.isolated_report, env, runtime):
        private = runtime / "authority-private"
        try:
            shutil.copy(env["XAUTHORITY"], private)
            env.update(XAUTHORITY=str(private), MORPHIC_ISOLATED_REPORT="1")
            yield
        finally:
            private.unlink(missing_ok=True)
            (runtime / "authority-held").unlink(missing_ok=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine", type=Path, required=True)
    parser.add_argument("--output-directory", type=Path, required=True)
    parser.add_argument("--host-workers", type=int, choices=(1, 2), default=2)
    parser.add_argument("--isolated-report", choices=("Xvfb", "Xephyr"), help="Exercise real X11 report failure and recovery")
    parser.add_argument("--x11-report", action="store_true", help="Read the current DISPLAY for platform-report")
    parser.add_argument("--native", action="store_true", help="Explicit Windows visible-window/modal acceptance")
    parser.add_argument("--cases", nargs="+", choices=CASES + NATIVE_CASES)
    args = parser.parse_args()
    if args.isolated_report and (sys.platform != "linux" or args.x11_report or args.cases != ["platform-report"]):
        parser.error("--isolated-report requires Linux and --cases platform-report alone")
    if args.x11_report and (sys.platform != "linux" or not os.environ.get("DISPLAY")):
        parser.error("--x11-report requires Linux and DISPLAY.")
    if args.native and sys.platform != "win32":
        parser.error("Native acceptance requires a Windows interactive desktop.")
    if args.cases is None:
        args.cases = NATIVE_CASES if args.native else CASES
    if not args.native and any(case in NATIVE_CASES for case in args.cases):
        parser.error("Visible native cases require --native.")
    args.output_directory.mkdir(parents=True, exist_ok=True)
    selected = [scenario for case in args.cases for scenario in
                (PREPARATION_CASES if case == "platform-report-preparation" else (case,))]
    for case in selected:
        runtime, development, config = create_runtime(args, case)
        env = dict(os.environ, MORPHIC_PUMP_CASE=case)
        if case == "platform-report" and sys.platform == "linux" and not args.x11_report:
            env.pop("DISPLAY", None)
        started = time.monotonic()
        result = None
        try:
            with report_display(args, env, runtime), (runtime / "console.log").open("w", encoding="utf-8") as console:
                result = subprocess.run([str(args.engine.resolve()), str(config)], cwd=runtime, env=env,
                                        stdin=subprocess.DEVNULL if case.startswith("linux-") else None,
                                        stdout=console, stderr=subprocess.STDOUT, timeout=35)
        finally:
            elapsed = time.monotonic() - started
            # Preserve timing even when the process or subsequent validation fails.
            (runtime / "process-result.json").write_text(json.dumps({
                "case": case, "requested_workers": args.host_workers,
                "elapsed_seconds": elapsed, "completed": result is not None,
                "exit_code": result.returncode if result is not None else None,
                "watchdog_seconds": 35,
            }, indent=2) + "\n", encoding="utf-8")
        logs = list((development / "logical-roots/test-logs").glob("morphic_debug*.log"))
        events = "\n".join(log.read_text(encoding="utf-8") for log in logs)
        fatal_cases = ("linux-malformed", "linux-failed", "activation-failed", "activation-null", "activation-timeout", "unauthorised-native-stop",
                       "unauthorised-native-events", "invalid-submission", "pump-failed", "borrow-provider-failed")
        expected_exit = 1 if case in fatal_cases + ("deactivate-failed", "emergency", "stop-timeout") else 0
        if result.returncode != expected_exit or f"Pump fixture: {case} passed" not in events or "Pump fixture failed" in events:
            raise RuntimeError(f"{case}: exit {result.returncode}, expected {expected_exit}, after {elapsed:.3f}s; inspect {runtime}")
        for line in events.splitlines():
            if not re.search(r"\[(assert|error|critical|fatal):", line):
                continue
            if case in fatal_cases + ("deactivate-failed",) and re.search(r"\[host_endpoints\.cpp:\d+\] Host: module coordinator failed, module \d+, instance \d+, endpoint \d+$", line):
                continue
            if case == "stop-timeout" and "Host: shutdown grace expired; continuing progress with live resources retained" in line:
                continue
            raise RuntimeError(f"{case}: unexpected diagnostic {line}; inspect {runtime}")
        if case not in REJECTED + ("activation-null", "schema-process", "platform-shell", "platform-report", "platform-report-injected",
                                   "platform-report-cancel", "platform-report-shutdown", "platform-report-departure") + NATIVE_CASES + PREPARATION_CASES:
            for marker in ("activation context and foreign-thread rejection passed", "begin stop", "stopped after continued progress"):
                if marker not in events:
                    raise RuntimeError(f"{case}: missing {marker}; inspect {runtime}")
            terminal = "quiescent state retained" if case == "deactivate-failed" else "deactivated"
            if terminal not in events:
                raise RuntimeError(f"{case}: missing {terminal}; inspect {runtime}")
        if case == "facility":
            for marker in ("Facility worker activated after both readiness gates",
                           "Facility consumer cancelled before master admission",
                           "Facility consumer drained the committed success after cancellation under full output",
                           "Facility consumer cancelled after master admission and observed later publication",
                           "Facility consumer verified independent bytes and descriptors after provider unload",
                           "Module rendering endpoint retired", "Module unloaded on Host worker, mount rendering"):
                if events.count(marker) != 1:
                    raise RuntimeError(f"{case}: expected one {marker}; inspect {runtime}")
        if case == "deactivate-failed":
            for marker in ("Pump provider: quiescent state retained",
                           "Pump fixture: destroy refusal unload_failed received",
                           "Host: workers and batch runners stopped; retaining the complete runtime graph"):
                if events.count(marker) != 1:
                    raise RuntimeError(f"{case}: expected one {marker}; inspect {runtime}")
            for marker in ("Pump provider: deactivated", "Host: Module rendering endpoint retired",
                           "Module unloaded on Host worker, mount rendering", "fatal shutdown could not prove quiescence"):
                if marker in events:
                    raise RuntimeError(f"{case}: unexpected {marker}; inspect {runtime}")
        if case in ("ordered-unload", "ordered-shutdown"):
            markers = ["Ordered shutdown: both children ready",
                       "Ordered shutdown: ready provider load result received",
                       "Ordered shutdown: child 0 cleanup completed",
                       "Ordered shutdown: child 0 retired with affine destruction",
                       "Ordered shutdown: child 1 cleanup completed",
                       "Ordered shutdown: child 1 retired with affine destruction",
                       "Pump provider: stopped after continued progress",
                       "Pump provider: deactivated",
                       "Module unloaded on Host worker, mount rendering"]
            if case == "ordered-unload":
                markers.append("Ordered shutdown: correlated provider unload succeeded")
            sequence = []
            for marker in markers:
                values = [int(match.group(1)) for line in events.splitlines()
                          if marker in line and (match := re.match(r"\[(\d+)\]", line))]
                if len(values) != 1:
                    raise RuntimeError(f"{case}: expected one {marker}; inspect {runtime}")
                sequence.append(values[0])
            if sequence != sorted(sequence) or len(set(sequence)) != len(sequence):
                raise RuntimeError(f"{case}: coordinator/child retirement order invalid; inspect {runtime}")
        worker_summary = f"{args.host_workers} requested worker(s)"
        if case in PREPARATION_CASES + ("schema-process", "facility"):
            workers = verify_worker_count(case, runtime, events, args.host_workers)
            worker_summary += f", {workers} effective"
            worker = "bg_conditioning" if workers == 2 else "bg_file_io"
            if case in PREPARATION_CASES:
                verify_report_preparation(case, runtime, events, worker)
            else:
                expected_count = 3 if case == "facility" else 2
                for marker in ("Host schema request conditioning", "Host schema output reclamation"):
                    placements = [line for line in events.splitlines() if marker in line]
                    if len(placements) != expected_count or any(f"[executable:{worker}]" not in line for line in placements):
                        raise RuntimeError(f"{case}: expected {expected_count} {marker} events on {worker} "
                                           f"({workers} effective workers); inspect {runtime}")
        if case == "platform-report":
            workers = verify_worker_count(case, runtime, events, args.host_workers)
            worker_summary += f", {workers} effective"
            if args.isolated_report:
                if ("Isolated XCB failure capture 3 retained revision 2" not in events or
                        "Isolated XCB recovery capture 4 revision 3" not in events or
                        (runtime / "retained.bsd").read_bytes() != (runtime / "refresh.bsd").read_bytes() or
                        not (runtime / "recovery.bsd").stat().st_size):
                    raise RuntimeError(f"Report failure or recovery unproved; inspect {runtime}")
        if case == "platform-report" and (sys.platform == "win32" or args.x11_report or args.isolated_report):
            for original, historical in (("cold", "historical"), ("refresh", "historical-refresh")):
                if (runtime / f"{original}.bsd").read_bytes() != (runtime / f"{historical}.bsd").read_bytes():
                    raise RuntimeError(f"Historical {original} changed across unload/reload; inspect {runtime}")
        if case in ("platform-report", "platform-report-cancel", "platform-report-shutdown", "platform-report-departure", "platform-report-injected"):
            expected = 2 if case == "platform-report-departure" else 1
            for marker in (f"Pump fixture: {case} passed", "Host: Module executive service thread joined",
                           "Host: Module executive endpoint retired", "Module unloaded on Host worker, mount executive"):
                if events.count(marker) != expected:
                    raise RuntimeError(f"{case}: expected {expected} {marker}; inspect {runtime}")
            expected_platform = 2 if case in ("platform-report", "platform-report-injected") else 1
            if events.count("Module unloaded on Host worker, mount platform") != expected_platform:
                raise RuntimeError(f"{case}: missing Platform retirement; inspect {runtime}")
            for marker in ("Host: Module platform service thread started", "Host: Module platform service thread joined"):
                if events.count(marker) != expected_platform:
                    raise RuntimeError(f"{case}: expected {expected_platform} {marker}; inspect {runtime}")
        if case == "shutdown-pending" and "cleanup reply received after Executive exit request" not in events:
            raise RuntimeError(f"Shutdown progress missing; inspect {runtime}")
        if case == "shutdown-pending":
            markers = ("provider confirmed pending work before Executive exit request",
                       "global admission closed with delayed operation pending", "Pump provider: delayed operation completed",
                       "cleanup reply received after Executive exit request", "Pump provider: begin stop")
            ordinals = []
            for marker in markers:
                matches = re.findall(r"^\[(\d+)\][^\n]*" + re.escape(marker), events, re.MULTILINE)
                if len(matches) != 1:
                    raise RuntimeError(f"Expected one {marker}; inspect {runtime}")
                ordinals.append(int(matches[0]))
            ready, closed, completed, received, stopped = ordinals
            if not (ready < closed < completed < stopped and closed < received):
                raise RuntimeError(f"Shutdown pending-work handshake out of order; inspect {runtime}")
        if case == "threaded-credits":
            pending = re.findall(r"Pump fixture: threaded stop received with ([1-9]\d*) results pending", events)
            if len(pending) != 1:
                raise RuntimeError(f"Stop did not retain pending credit results; inspect {runtime}")
            for marker in ("Pump fixture: threaded self-stop published with",
                           "Pump fixture: threaded 600 retained disposals, releases and self-exit passed",
                           "Host: Module executive service thread joined", "Host: Module executive endpoint retired",
                           "Module unloaded on Host worker, mount executive"):
                if events.count(marker) != 1:
                    raise RuntimeError(f"Expected one {marker}; inspect {runtime}")
        if case == "replacement" and "independent provider survived Executive replacement" not in events:
            raise RuntimeError(f"Replacement did not preserve provider; inspect {runtime}")
        if case == "schema-process":
            for marker in ("Pump fixture: schema-process passed", "Host: Module executive service thread joined",
                           "Host: Module executive endpoint retired", "Module unloaded on Host worker, mount executive",
                           "Host schema output reclamation, backing"):
                if events.count(marker) != 2:
                    raise RuntimeError(f"{case}: expected two {marker}; inspect {runtime}")
            # Release removes MV_DETAIL calls. The replacement pass above is
            # gated by both typed/correlated disposal acknowledgements, and the
            # two reclamation events remain required in every configuration.
            if "[detail:event]" in events:
                for marker in ("Host asset disposal completed at client slot 291",
                               "Host asset disposal completed at client slot 293"):
                    if events.count(marker) != 1:
                        raise RuntimeError(f"{case}: expected one {marker}; inspect {runtime}")
        if case in ("inbox-full", "emergency") and "bounded inbox and outbound traffic exercised" not in events:
            raise RuntimeError(f"Backpressure not reached; inspect {runtime}")
        required = {
            "duplicate-owner": ("second native owner rejected while first had no source",),
            "linux-malformed": ("malformed renewal after successful start",),
            "linux-failed": ("failed renewal after successful start", "domain failure reported once"),
            "schema-process": ("Replacement composed retained declarations and read remapped text and span",),
            "platform-report-departure": ("consumer disposition 2",
                                          "Replacement Executive acquired current after requester departure"),
            "platform-report-injected": ("capture 4 published revision 2",),
            "sequence": ("shared sequence pointer, wrap and reload passed",),
            "platform-shell": ("Platform unsupported service commands completed and route remained usable",
                               "Platform shell loaded on demand, routed and retired"),
            "cleanup-credits": ("512 disposal credits retained by live acquisitions",
                                "zero-reply cancellation admitted with 512 reserved replies",
                                "512 retained disposals completed through common FIFO settlement"),
            "threaded-credits": ("threaded 600 retained disposals, releases and self-exit passed",),
            "activation-timeout": ("activation deadline initiated cooperative stop",),
            "stop-timeout": ("Host: shutdown grace expired", "live state survived shutdown grace expiry"),
        }
        for marker in required.get(case, ()):
            if marker not in events:
                raise RuntimeError(f"{case}: missing {marker}; inspect {runtime}")
        if case == "duplicate-owner":
            if ("Host: Module platform execution activated" in events or
                    events.count("Module unloaded on Host worker, mount platform") != 1):
                raise RuntimeError(f"{case}: second owner activation or retirement mismatch; inspect {runtime}")
        if case in ("linux-malformed", "linux-failed"):
            if "Host: native wait timeouts" in events:
                raise RuntimeError(f"{case}: waited after invalid progress; inspect {runtime}")
            for marker in ("renewal after successful start", "Host: module coordinator failed",
                           "Pump provider: deactivated", "Module unloaded on Host worker, mount rendering"):
                if events.count(marker) != 1:
                    raise RuntimeError(f"{case}: expected one {marker}; inspect {runtime}")
        if case == "linux-owner":
            verify_descriptor(case, runtime, events)
        if case == "platform-shell":
            if events.count("Host: Module platform service thread joined") != 1:
                raise RuntimeError(f"Platform report child did not join; inspect {runtime}")
            for marker in ("Host: Module platform execution activated", "Module unloaded on Host worker, mount platform"):
                if events.count(marker) != 1:
                    raise RuntimeError(f"{case}: expected one {marker}; inspect {runtime}")
        if case == "platform-native-report" and "maximum window response ns" not in events:
            raise RuntimeError(f"Missing live refresh response sample; inspect {runtime}")
        if case == "platform-native-preparation":
            if events.count("observed modal unwind with live HWND, descriptor and notification") != 1:
                raise RuntimeError(f"{case}: missing retained native lifetime observation; inspect {runtime}")
        if case in NATIVE_CASES:
            for marker in ("Platform native modal scope authenticated by Host",
                           "Platform native shutdown retired borrow and destroyed window",
                           "Host: Module executive service thread joined", "Host: Module executive endpoint retired",
                           "Module unloaded on Host worker, mount executive", "Module unloaded on Host worker, mount platform"):
                if events.count(marker) != 1:
                    raise RuntimeError(f"{case}: expected one {marker}; inspect {runtime}")
        if case.startswith("borrow-"):
            for marker in ("borrowed descriptor observed", "consumer quiescence received", "provider-owned storage destroyed after publisher drain"):
                if marker not in events:
                    raise RuntimeError(f"{case}: missing {marker}; inspect {runtime}")
            if case == "borrow-abandoned":
                order = []
                for marker in ("Pump fixture: consumer departed with a live borrow",
                               "Host: Module executive service thread joined",
                               "Pump provider: consumer quiescence received",
                               "Pump provider: provider-owned storage destroyed after publisher drain",
                               "Host: Module executive endpoint retired",
                               "Module unloaded on Host worker, mount executive"):
                    values = [int(match.group(1)) for line in events.splitlines()
                              if marker in line and (match := re.match(r"\[(\d+)\]", line))]
                    if len(values) != 1:
                        raise RuntimeError(f"{case}: expected one {marker}; inspect {runtime}")
                    order.append(values[0])
                if order != sorted(order) or len(set(order)) != len(order):
                    raise RuntimeError(f"{case}: native consumer retirement order invalid; inspect {runtime}")
        if case.startswith("modal-"):
            for marker in ("nested modal maintenance preserved accepted command state",
                           "modal budgets, deferred replies and borrowed retirement passed",
                           "modal borrow retired after invocation and quiescence",
                           "Host: Module executive service thread joined",
                           "Host: Module executive endpoint retired",
                           "Module unloaded on Host worker, mount executive"):
                if events.count(marker) != 1:
                    raise RuntimeError(f"{case}: expected one {marker}; inspect {runtime}")
            if case == "modal-activation" and "activation excluded simulated restriction beyond five seconds" not in events:
                raise RuntimeError(f"{case}: missing eligible activation evidence; inspect {runtime}")
        if case.startswith("notify-"):
            expected = 2 if case == "notify-replacement" else 1
            for marker in ("registered notification published durable data before wake",
                           "final notification signal drained after consumer quiescence",
                           "provider-owned storage destroyed after publisher drain",
                           "Host: Module executive service thread joined",
                           "Host: Module executive endpoint retired",
                           "Module unloaded on Host worker, mount executive"):
                if events.count(marker) != expected:
                    raise RuntimeError(f"{case}: expected {expected} {marker}; inspect {runtime}")
            if case in ("notify-abandoned", "notify-replacement"):
                order = []
                for marker in ("notification consumer relinquished local access before departure",
                               "Host: Module executive service thread joined",
                               "Pump provider: consumer quiescence received",
                               "final notification signal drained after consumer quiescence",
                               "provider-owned storage destroyed after publisher drain",
                               "Host: Module executive endpoint retired",
                               "Module unloaded on Host worker, mount executive"):
                    values = [int(match.group(1)) for line in events.splitlines()
                              if marker in line and (match := re.match(r"\[(\d+)\]", line))]
                    order.append(min(values))
                if order != sorted(order) or len(set(order)) != len(order):
                    raise RuntimeError(f"{case}: notification native-retirement order invalid; inspect {runtime}")
        if (case == "activation-timeout" and elapsed < 4.5) or (case == "stop-timeout" and elapsed < 10.0):
            raise RuntimeError(f"{case}: deadline was not exercised ({elapsed}s); inspect {runtime}")
        print(f"PASS {case} ({worker_summary}): {runtime}", flush=True)


if __name__ == "__main__":
    main()
