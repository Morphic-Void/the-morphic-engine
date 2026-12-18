# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)

"""Independent XTEST peer for a freshly authenticated, disposable X server."""

from ctypes import CDLL, c_void_p, c_uint
from pathlib import Path
import os
import socket
import struct
import subprocess
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "host_pump"))
from run_x11 import isolated, verify_worker_count


def run(args, runtime, env, console):
    with isolated(args.server, env, runtime) as server:
        display = env["DISPLAY"]
        if display == os.environ.get("DISPLAY") or server.poll() is not None:
            raise RuntimeError("Nested display unavailable")
        xcb = CDLL("libxcb.so.1")
        xtest = CDLL("libxcb-xtest.so.0")
        xcb.xcb_connect.restype = c_void_p
        old = os.environ.get("XAUTHORITY")
        os.environ["XAUTHORITY"] = env["XAUTHORITY"]
        try:
            connection = c_void_p(xcb.xcb_connect(display.encode(), None))
        finally:
            if old is None:
                del os.environ["XAUTHORITY"]
            else:
                os.environ["XAUTHORITY"] = old
        try:
            if not connection or xcb.xcb_connection_has_error(connection):
                raise RuntimeError("Nested display connection failed")
            with socket.fromfd(xcb.xcb_get_file_descriptor(connection), socket.AF_UNIX, socket.SOCK_STREAM) as peer:
                pid, _, _ = struct.unpack("3i", peer.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, 12))
            if pid != server.pid:
                raise RuntimeError("Unexpected display peer")
            if args.host_workers == 1:
                probe = dict(env, MORPHIC_TEST_ISOLATED_X11=display, MORPHIC_TEST_SERVER_PID=str(pid))
                subprocess.run([args.engine.resolve().with_name("MorphicTests"), "--platform-input-native"],
                               cwd=runtime, env=probe, check=True, timeout=20)
            subprocess.run(["setxkbmap", "-layout", "us"], env=env, check=True, timeout=4)
            xcb.xcb_set_input_focus(connection, 0, 0, 0)
            xcb.xcb_flush(connection)
            process = subprocess.Popen([args.engine.resolve(), runtime / "bootstrap.cfg"], cwd=runtime,
                                       env=env, stdout=console, stderr=subprocess.STDOUT)
            idle_cpu = None
            with (runtime / "console.log").open() as messages:
                until = time.monotonic() + 60
                while process.poll() is None:
                    if time.monotonic() > until or server.poll() is not None:
                        raise RuntimeError(f"Isolated Host watchdog; inspect {runtime}")
                    line = messages.readline()
                    if not line:
                        time.sleep(.002)
                    elif line.startswith("X11,"):
                        _, step, client = line.strip().split(",")
                        if step == "idle":
                            def cpu():
                                stat = Path(f"/proc/{process.pid}/stat").read_text(encoding="ascii")
                                return sum(map(int, stat.split()[13:15])) / os.sysconf("SC_CLK_TCK")

                            before = cpu()
                            time.sleep(.35)
                            idle_cpu = cpu() - before
                            print(f"Idle 350 ms, Host process CPU {idle_cpu:.3f} s", flush=True)
                        else:
                            drive(xcb, xtest, connection, env, step, int(client))
            return process.returncode, idle_cpu
        finally:
            if connection:
                xcb.xcb_disconnect(connection)


def drive(xcb, xtest, connection, env, step, client):
    def event(kind, code, x=0, y=0):
        xtest.xcb_test_fake_input(connection, kind, code, 0, 0, x, y, 0)

    def key(code):
        event(2, code)
        event(3, code)

    def resize(width):
        xcb.xcb_configure_window(connection, client, 15, (c_uint * 4)(120, 90, width, 360))

    if step in ("focus", "replacement", "restore"):
        resize(512)
        xcb.xcb_set_input_focus(connection, 0, client, 0)
    elif step == "press":
        resize(518)
        key(38)
        event(6, 0, 160, 120)
        event(4, 4)
        event(5, 4)
        event(4, 1)
    elif step == "editing":
        for code in (56, 22, 40):
            key(code)
    elif step == "queue":
        key(41)
    elif step == "drag":
        subprocess.run(["setxkbmap", "-layout", "de"], env=env, check=True, timeout=4)
        for i in range(64):
            resize(400 + i)
            event(6, 0, 130 - i, 122)
            if i == 32:
                key(29)
        resize(530)
        event(5, 1)
    elif step == "hold":
        event(2, 38)
    elif step == "blur":
        xcb.xcb_set_input_focus(connection, 0, 0, 0)
    elif step == "rearm":
        event(3, 38)
        key(38)
    elif step == "unread":
        key(38)
    else:
        raise RuntimeError("Unexpected fixture step")
    if xcb.xcb_flush(connection) <= 0:
        raise RuntimeError("Nested server disconnected")


def verify(args, runtime, events):
    workers = verify_worker_count(args.source, runtime, events, args.host_workers)
    required = ["Module unloaded on Host worker, mount platform", "Module unloaded on Host worker, mount executive",
                "X11 desktop ready cycle 2"]
    if args.source == "x11-isolated":
        if not (runtime / "window-refresh.bsd").stat().st_size:
            raise RuntimeError(f"Missing live display refresh; inspect {runtime}")
        required += ["X11 resize, ordered press, wheel and button read during pending display refresh", "X11 ordered actions", "X11 retarget with queued text", "X11 shutdown with unread input",
                     "consumer access ended; configuration retirement remains with Platform shutdown"]
    if any(marker not in events for marker in required):
        raise RuntimeError(f"Incomplete X11 acceptance; inspect {runtime}")
    return workers
