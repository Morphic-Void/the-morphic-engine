# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)

"""Display the public-reader status inside the observation window. No event selection."""

import ctypes as ct


def fields(line):
    return dict(word.split("=", 1) for word in line.split() if "=" in word)


def panel_rows(session, pads, latest):
    focus = {"0": "unknown", "1": "away", "2": "focused"}[session["focus"]]
    backend = ("initialising", "ready", "unavailable", "failed", "closing")[int(session["backend"])]
    rows = ["MORPHIC   /   Controller observation",
            "1-4 select pipe    C change context    U unassign    R assign    Esc finish",
            f'{focus}   {backend}   devices {session["devices"]}   error {session["error"]}   '
            f'desktop actions {session["desktop"]}   omitted {session["omitted"]}']
    for slot in "1234":
        pad = pads[slot]
        mark = ">" if slot == session["selected"] else " "
        state = "waiting" if int(pad["pending"]) else ("active" if int(pad["token"]) else "unassigned")
        last = latest.get((slot, pad["token"]), "-")
        rows += ["", f'{mark} PIPE {slot}   {state}   token {pad["token"]}   {pad["usb"]}   context {pad["ctx"]}   clock {pad["clock"]}',
                 f'  buttons {pad["mask"]}   L {pad["L"]}   R {pad["R"]}   triggers {pad["T"]}',
                 f'  last {last}   records {pad["records"]}   cancels {pad["cancel"]}   losses {pad["loss"]}']
    rows += ["", "Losses show ingress / action. Waiting includes an outstanding baseline."]
    return rows


class Panel:
    """Draw only to the client XID supplied by this running fixture."""

    def __init__(self, window):
        self.window = window
        self.x = x = ct.CDLL("libxcb.so.1")
        ptr, u32 = ct.c_void_p, ct.c_uint32
        x.xcb_connect.argtypes = [ct.c_char_p, ptr]
        x.xcb_connect.restype = ptr
        x.xcb_connection_has_error.argtypes = [ptr]
        x.xcb_disconnect.argtypes = [ptr]
        x.xcb_disconnect.restype = None
        x.xcb_generate_id.argtypes = [ptr]
        x.xcb_generate_id.restype = u32
        x.xcb_open_font_checked.argtypes = [ptr, u32, ct.c_uint16, ct.c_char_p]
        x.xcb_open_font_checked.restype = u32
        x.xcb_create_gc_checked.argtypes = [ptr, u32, u32, u32, ptr]
        x.xcb_create_gc_checked.restype = u32
        x.xcb_request_check.argtypes = [ptr, u32]
        x.xcb_request_check.restype = ptr
        x.xcb_image_text_8.argtypes = [ptr, ct.c_uint8, u32, u32, ct.c_int16, ct.c_int16, ct.c_char_p]
        x.xcb_image_text_8.restype = u32
        x.xcb_flush.argtypes = [ptr]
        self.connection = connection = x.xcb_connect(None, None)
        try:
            if not connection or x.xcb_connection_has_error(connection):
                raise RuntimeError("Cannot open the controller status display")
            font = x.xcb_generate_id(connection)
            self.gc = x.xcb_generate_id(connection)
            self.check(x.xcb_open_font_checked(connection, font, 5, b"fixed"))
            # GCForeground, GCBackground and GCFont in mask order.
            values = (u32 * 3)(0xf3f6fa, 0x142338, font)
            self.check(x.xcb_create_gc_checked(connection, self.gc, window, 4 | 8 | (1 << 14), values))
        except Exception:
            self.close()
            raise

    def check(self, cookie):
        error = self.x.xcb_request_check(self.connection, cookie)
        if error:
            ct.CDLL(None).free(ct.c_void_p(error))
            raise RuntimeError("Cannot create X11 status graphics on the observation window")

    def draw(self, rows):
        for i, line in enumerate(rows):
            data = line.ljust(102)[:102].encode("ascii")
            self.x.xcb_image_text_8(self.connection, len(data), self.window, self.gc, 12, 24 + 18 * i, data)
        if self.x.xcb_flush(self.connection) <= 0:
            raise RuntimeError("The controller status display disconnected")

    def close(self):
        if self.connection:
            self.x.xcb_disconnect(self.connection)
            self.connection = None
