# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)

"""Run the real Host with Platform and an independent X11 borrow consumer."""

import argparse
from contextlib import contextmanager
import json
import os
from pathlib import Path
import re
import secrets
import select
import signal
import socket
import struct
import subprocess
import tempfile
import time

from run_tests import create_runtime, verify_worker_count
from x11_manager import Manager

MANAGED = ("full", "decline", "slow", "suspend", "timeout", "preloss", "preclose",
           "badid", "iconic", "flood", "early", "loss")


@contextmanager
def isolated(server, env, runtime):
    # Keep the parent desktop authority separate. The nested server reads
    # only the cookie from its private file, clients also need its display ID.
    with tempfile.TemporaryDirectory() as folder, (runtime / "server.log").open("wb") as log:
        auth = Path(folder) / "authority"
        auth.touch(mode=0o600)
        cookie = secrets.token_hex(16)

        def authorise(display):
            subprocess.run(["xauth", "-f", str(auth), "source", "-"], check=True, timeout=3,
                           input=f"add {display} . {cookie}\n", text=True)

        authorise(":9999")
        read, write = os.pipe()
        screen = ["-screen", "960x600"] if server == "Xephyr" else ["-screen", "0", "960x600x24"]
        try:
            child = subprocess.Popen([server, "-displayfd", str(write), "-auth", str(auth),
                                      "-nolisten", "tcp", "-noreset", *screen],
                                     pass_fds=(write,), stdout=log, stderr=log)
        finally:
            os.close(write)
        try:
            if not select.select([read], [], [], 5)[0]:
                raise TimeoutError("nested server startup")
            number = os.read(read, 32).strip()
            if not number.isdigit() or child.poll() is not None:
                raise RuntimeError(f"nested server unavailable, inspect {runtime}")
            display = ":" + number.decode("ascii")
            authorise(display)
            # A client without the cookie must not be admitted, even locally.
            with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as probe:
                probe.settimeout(3)
                probe.connect(f"/tmp/.X11-unix/X{int(number)}")
                probe.sendall(struct.pack("<BBHHHHH", 108, 0, 11, 0, 0, 0, 0))
                if probe.recv(1) != b"\0":
                    raise RuntimeError("nested server did not reject unauthenticated setup")
            env.update(DISPLAY=display, XAUTHORITY=str(auth))
            yield child
        finally:
            os.close(read)
            if child.poll() is None:
                child.send_signal(signal.SIGCONT)
                child.terminate()
            try:
                child.wait(3)
            except subprocess.TimeoutExpired:
                child.kill()
                child.wait(3)


def run(args, name):
    runtime, development, config = create_runtime(args, "x11-" + name)
    case = "x11-" + ("headless" if name in ("absent", "invalid") else name)
    env = dict(os.environ, MORPHIC_PUMP_CASE=case)
    if name == "absent":
        env.pop("DISPLAY", None)
    if name == "invalid":
        env["DISPLAY"] = "invalid-display"
    start = time.monotonic()
    with (runtime / "console.log").open("wb") as console:
        def launch():
            return subprocess.Popen([str(args.engine.resolve()), str(config)], cwd=runtime, env=env,
                                    stdout=console, stderr=subprocess.STDOUT)

        def wait(server=None):
            manager = Manager(server, env, name) if server and name in MANAGED else None
            handshake = server and name == "handshake"
            if handshake:
                server.send_signal(signal.SIGSTOP)
            process = launch()
            try:
                if handshake:
                    # Unlike the asynchronous frame reply this blocks inside
                    # xcb_connect. Only our external driver can resume it.
                    time.sleep(2)
                    server.send_signal(signal.SIGCONT)
                if manager:
                    manager.drive(process)
                return process.wait(6 if manager else 20)
            finally:
                if manager:
                    manager.close()
                if process.poll() is None:
                    process.kill()
                    process.wait(3)

        if args.mode == "isolated":
            with isolated(args.server, env, runtime) as server:
                code = wait(server)
        else:
            code = wait()
    elapsed = time.monotonic() - start
    events = "\n".join(path.read_text(encoding="utf-8") for path in
                       (development / "logical-roots/test-logs").glob("morphic_debug*.log"))
    workers = verify_worker_count(case, runtime, events, args.host_workers)
    (runtime / "process-result.json").write_text(json.dumps(dict(case=name, exit_code=code,
        elapsed_seconds=elapsed, requested_workers=args.host_workers, effective_workers=workers), indent=2) + "\n")
    expected = 1 if name in ("destroy", "loss") else 0
    required = [f"Pump fixture: {case} passed", "X11 retired request 1"]
    if name in ("absent", "invalid", "timeout", "preloss", "preclose", "badid"):
        required.append("X11 expected creation failure")
    else:
        required.append("X11 verified independent identity and negatives")
        if not expected:
            required.append("X11 verification settled during shutdown before quiescence")
            if name != "shutdown":
                required.extend(["X11 close intent", "X11 controller accepted close", "X11 retired request 4"])
    if name in ("ordinary", "desktop", "iconic"):
        required.append("X11 restored drawable client")
    if name == "handshake":
        required.append("native connect took")
    if name == "badid":
        required.append("acquisition identity domain 3 status 12")
    if expected:
        required.extend(["Platform window 1 operation", "Host: module coordinator failed"])
    required.extend(["Module unloaded on Host worker, mount platform", "Module unloaded on Host worker, mount executive"])
    unexpected = [line for line in events.splitlines()
                  if re.search(r"\[(assert|error|critical|fatal):", line) and
                  not (expected and ("Platform window 1 operation" in line or "Host: module coordinator failed" in line))]
    if name in ("suspend", "timeout") and not re.search(r"native wait timeouts [1-9]", events):
        raise RuntimeError(f"{name}: no timed wait, inspect {runtime}")
    if name == "timeout" and elapsed < 4.9:
        raise RuntimeError(f"{name}: deadline not exercised, inspect {runtime}")
    if code != expected or unexpected or "Pump fixture failed" in events or any(marker not in events for marker in required):
        raise RuntimeError(f"{name}: exit {code} after {elapsed:.3f}s, inspect {runtime}")
    print(f"PASS {name} ({args.host_workers} requested, {workers} effective): {runtime}", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine", type=Path, required=True)
    parser.add_argument("--output-directory", type=Path, required=True)
    parser.add_argument("--host-workers", type=int, choices=(1, 2), default=1)
    parser.add_argument("--mode", choices=("headless", "isolated", "desktop"), required=True)
    parser.add_argument("--server", choices=("Xephyr", "Xvfb"), default="Xvfb")
    parser.add_argument("--cases", nargs="+")
    args = parser.parse_args()
    args.output_directory.mkdir(parents=True, exist_ok=True)
    cases = {"headless": ("absent", "invalid"), "desktop": ("desktop", "desktop-full"),
             "isolated": ("ordinary", "fallback", "shutdown", "destroy", "buffered", "handshake") + MANAGED}[args.mode]
    if args.cases and not set(args.cases).issubset(cases):
        parser.error(f"choose cases from {cases}")
    for name in args.cases or cases:
        run(args, name)


if __name__ == "__main__":
    main()
