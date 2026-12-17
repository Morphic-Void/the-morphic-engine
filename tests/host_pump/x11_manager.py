# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)

"""Minimal XCB redirecting manager for run_x11's own disposable server."""

from ctypes import (CDLL, POINTER, Structure, byref, c_int, c_uint, c_void_p,
                    cast, string_at)
import os
import select
import signal
import struct
import time


ATOM, CARDINAL, STRING = 4, 6, 31
WM_NAME, WM_NORMAL_HINTS, WM_SIZE_HINTS, WM_CLASS = 39, 40, 41, 67
P_SIZE = 1 << 3


class Screens(Structure):
    _fields_ = [("data", POINTER(c_uint)), ("remaining", c_int), ("index", c_int)]


class Manager:
    def __init__(self, server, env, name):
        self.server = server
        self.name = name
        self.maps = self.frames = 0
        self.started = time.monotonic()
        self.lib = lib = CDLL("libxcb.so.1")
        self.free = CDLL(None).free
        self.free.argtypes = [c_void_p]
        for method in ("xcb_connect", "xcb_get_setup", "xcb_intern_atom_reply",
                       "xcb_get_property_reply", "xcb_poll_for_event", "xcb_request_check"):
            getattr(lib, method).restype = c_void_p
        lib.xcb_setup_roots_iterator.restype = Screens
        # Only connect to the display allocated by this invocation.
        old = os.environ.get("XAUTHORITY")
        os.environ["XAUTHORITY"] = env["XAUTHORITY"]
        try:
            self.c = c_void_p(lib.xcb_connect(env["DISPLAY"].encode(), None))
        finally:
            if old is None:
                del os.environ["XAUTHORITY"]
            else:
                os.environ["XAUTHORITY"] = old
        if not self.c or lib.xcb_connection_has_error(self.c):
            raise RuntimeError("manager connection failed")
        self.fd = lib.xcb_get_file_descriptor(self.c)
        setup = c_void_p(lib.xcb_get_setup(self.c))
        self.root = lib.xcb_setup_roots_iterator(setup).data[0]
        self.atoms = {}
        for atom in ("_NET_SUPPORTED", "_NET_REQUEST_FRAME_EXTENTS", "_NET_FRAME_EXTENTS",
                     "_NET_WM_STATE", "_NET_WM_STATE_FULLSCREEN", "_NET_WORKAREA", "WM_STATE",
                     "WM_PROTOCOLS", "WM_DELETE_WINDOW", "_MORPHIC_TEST_DISCONNECT", "_MORPHIC_WINDOW_ID"):
            cookie = lib.xcb_intern_atom(self.c, 0, len(atom), atom.encode())
            reply = lib.xcb_intern_atom_reply(self.c, cookie, None)
            if not reply:
                raise RuntimeError("atom setup failed")
            self.atoms[atom] = cast(reply, POINTER(c_uint))[2]
            self.free(reply)
        mask = c_uint(1 << 20)  # SubstructureRedirect
        cookie = lib.xcb_change_window_attributes_checked(self.c, self.root, 1 << 11, byref(mask))
        if lib.xcb_request_check(self.c, cookie):
            raise RuntimeError("cannot claim redirect on disposable server")
        self.set(self.root, "_NET_WORKAREA", 6, 24, 32, 896, 544)
        self.set(self.root, "_NET_SUPPORTED", 4, self.atoms["_NET_REQUEST_FRAME_EXTENTS"],
                 self.atoms["_NET_WM_STATE"], self.atoms["_NET_WM_STATE_FULLSCREEN"])
        self.get(self.root, self.atoms["_NET_SUPPORTED"], ATOM)  # processed before Host startup

    def set(self, window, prop, kind, *values):
        data = (c_uint * len(values))(*values)
        self.lib.xcb_change_property(self.c, 0, window, self.atoms[prop], kind, 32, len(values), data)

    def get(self, window, prop, kind, bits=32, *, optional=False):
        cookie = self.lib.xcb_get_property(self.c, 0, window, prop, 0, 0, 128)
        reply = self.lib.xcb_get_property_reply(self.c, cookie, None)
        if not reply:
            raise RuntimeError("failed property read")
        try:
            response, fmt, words, actual, after, count = struct.unpack("=BB2xIIII", string_at(reply, 20))
            if response != 1 or after or words > 128:
                raise RuntimeError(f"invalid or incomplete property {prop}")
            if optional and not (actual or fmt or words or count):
                return None
            if actual != kind or fmt != bits or fmt not in (8, 16, 32):
                raise RuntimeError(f"unexpected type or format for property {prop}")
            # The reply length includes alignment padding. value_len counts
            # only elements of the declared format, including embedded NULs.
            size = count * (fmt // 8)
            if words != (size + 3) // 4:
                raise RuntimeError(f"inconsistent length for property {prop}")
            return string_at(reply + 32, size)
        finally:
            self.free(reply)

    def extent(self, window, process):
        self.frames += 1
        if self.name == "early" and self.frames == 1:
            # Both gestures precede the decoration estimate and mapping.
            event = struct.pack("=BBHIII16x", 33, 32, 0, window, self.atoms["WM_PROTOCOLS"],
                                self.atoms["WM_DELETE_WINDOW"])
            for _ in range(2):
                self.lib.xcb_send_event(self.c, 0, window, 0, event)
        if self.name == "slow":
            return
        paused = self.name == "suspend" and self.frames == 1
        if paused:
            self.lib.xcb_grab_server(self.c)
        self.set(window, "_NET_FRAME_EXTENTS", 6, 8, 8, 32, 8)
        if paused:
            self.get(window, self.atoms["_NET_FRAME_EXTENTS"], CARDINAL)
            # The property event prompts Platform to issue a read which cannot
            # complete during our grab. Cross the optional timer and check idle CPU.
            time.sleep(0.05)
            self.server.send_signal(signal.SIGSTOP)
            try:
                def cpu():
                    with open(f"/proc/{process.pid}/task/{process.pid}/stat", encoding="ascii") as stat:
                        return sum(map(int, stat.read().split()[13:15])) / os.sysconf("SC_CLK_TCK")

                before = cpu()
                time.sleep(0.55)
                used = cpu() - before
                print(f"Suspended server for 550 ms, Host thread CPU {used:.3f} s", flush=True)
                if used > 0.20:
                    raise RuntimeError("Host spinning while frame reply is outstanding")
            finally:
                self.server.send_signal(signal.SIGCONT)
                self.lib.xcb_ungrab_server(self.c)

    def placement(self):
        if self.name == "slow" or (self.name == "suspend" and not self.maps):
            return 24, 52, 896, 504
        return 24, 36, 880, 495

    def map(self, window):
        expected_size = self.placement()[2:]
        self.maps += 1
        lib, c, atoms = self.lib, self.c, self.atoms
        if self.name == "timeout":
            return
        if self.name == "preloss":
            self.server.terminate()
            return
        if self.name == "preclose":
            lib.xcb_destroy_window(c, window)
            return
        if self.get(window, WM_NAME, STRING, 8) != b"Morphic Engine":
            raise RuntimeError("bad title")
        if self.get(window, WM_CLASS, STRING, 8) != b"morphic\0Morphic\0":
            raise RuntimeError("bad class")
        normal = self.get(window, WM_NORMAL_HINTS, WM_SIZE_HINTS)
        if len(normal) != 72:
            raise RuntimeError("bad WM_NORMAL_HINTS length")
        hints = struct.unpack("=18I", normal)
        if not hints[0] & P_SIZE or hints[3:5] != expected_size:
            raise RuntimeError(f"bad WM_NORMAL_HINTS PSize, expected {expected_size}")
        if self.get(window, atoms["WM_PROTOCOLS"], ATOM) != struct.pack("=I", atoms["WM_DELETE_WINDOW"]):
            raise RuntimeError("missing WM_DELETE_WINDOW")
        if len(self.get(window, atoms["_MORPHIC_WINDOW_ID"], CARDINAL)) != 16:
            raise RuntimeError("missing identity")
        full = self.maps == 1 and self.name in ("full", "decline")
        state = self.get(window, atoms["_NET_WM_STATE"], ATOM, optional=True)
        if state != (struct.pack("=I", atoms["_NET_WM_STATE_FULLSCREEN"]) if full else None):
            raise RuntimeError("unexpected pre-map mode")
        if self.name == "iconic" and self.maps == 1:
            self.set(window, "WM_STATE", atoms["WM_STATE"], 3, 0)
            return
        if self.name == "badid":
            self.set(window, "_MORPHIC_WINDOW_ID", 6, 1, 2, 3)
        self.set(window, "WM_STATE", atoms["WM_STATE"], 1, 0)
        if full and self.name == "full":
            lib.xcb_configure_window(c, window, 15, (c_uint * 4)(0, 0, 960, 600))
            self.set(window, "_NET_WM_STATE", 4, atoms["_NET_WM_STATE_FULLSCREEN"])
        lib.xcb_map_window(c, window)
        if self.name == "flood" and self.maps == 1:
            for i in range(4096):
                lib.xcb_configure_window(c, window, 4, byref(c_uint(510 + (i & 1))))

    def drive(self, process):
        while process.poll() is None and self.server.poll() is None:
            if time.monotonic() - self.started > 14:
                raise TimeoutError("manager watchdog")
            event = self.lib.xcb_poll_for_event(self.c)
            if not event:
                if self.lib.xcb_connection_has_error(self.c):
                    break
                select.select([self.fd], [], [], 0.02)
                continue
            data = string_at(event, 32)
            self.free(event)
            kind = data[0] & 127
            window, atom = struct.unpack_from("=II", data, 4)
            if kind == 33 and atom == self.atoms["_NET_REQUEST_FRAME_EXTENTS"]:
                self.extent(window, process)
            elif kind == 33 and atom == self.atoms["_MORPHIC_TEST_DISCONNECT"] and self.name == "loss":
                self.server.terminate()
                break
            elif kind == 23:  # ConfigureRequest
                x, y, width, height = struct.unpack_from("=hhHH", data, 16)
                expected = self.placement()
                if (x, y, width, height) != expected:
                    raise RuntimeError(f"unexpected placement {(x, y, width, height)}, expected {expected}")
                self.lib.xcb_configure_window(self.c, atom, 15, (c_uint * 4)(x, y, width, height))
            elif kind == 20:  # MapRequest
                self.map(atom)
            elif kind == 0 and data[1] != 3:
                raise RuntimeError(f"manager error {data[1]}")
            self.lib.xcb_flush(self.c)
        if not self.frames or not self.maps or (self.name == "decline" and self.maps < 3):
            raise RuntimeError("manager did not observe required client preparation")

    def close(self):
        self.lib.xcb_disconnect(self.c)
