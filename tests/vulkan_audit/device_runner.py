# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)
"""Exact native stage-1B.1 device, grant and surface evidence checks."""

import ctypes
import json
import os
from pathlib import Path
import re
import socket
import struct
import time

CONTROLLED = ("device", "pipeline-peer-no-compiler", "device-peer-control", "device-peer-reuse", "device-peer-failure", "device-peer-selection-loss",
              "device-peer-busy-cancel", "device-peer-busy-late-cancel",
              "device-peer-result-loss", "device-peer-grant-loss", "device-peer-wake-loss", "device-peer-held-loss",
              "device-peer-return-busy", "device-peer-cancel-before", "device-peer-cancel-after", "device-peer-cancel-created",
              "device-peer-preflight-failure", "device-peer-stale", "device-worker-owner-first", "device-worker-prep-first",
              "selection-worker-owner-first", "selection-worker-prep-first", "device-terminal-peer", "selection",
              "platform-window", "platform-device-window", "platform-device-window-loss",
              *(f"platform-device-reuse-{i}" for i in range(4)),
              "session-window-33", "session-window-34", "session-window-35", "session-window-36",
              "session-window-37", "session-window-39", "session-window-41",
              "platform-availability-input", "input-availability-admission")
PURPOSES = {"compute": 1, "graphics": 2, "presentation": 6, "compute-graphics": 3, "compute-presentation": 7}
SCENARIOS = (*PURPOSES, *(name + "-transition" for name in PURPOSES), "presentation-close", "presentation-unavailable",
             "compute-reuse", "graphics-reuse", "compute-graphics-reuse")


def unavailable(record, text):
    display = os.environ.get("DISPLAY")
    failure = re.search(r"Platform window (\d+) acquisition connect domain 2 status 2 code (\d+)", text)
    expected = r"Vulkan device fixture outcome 17 instance \d+ device 0 previous 0 old retired 0 cleanup 1 purposes 0 candidates 0"
    checks = dict(connect_failed=bool(failure and (int(failure[2]) != 0) == bool(display)),
                  setup_failed_cleanly=bool(re.search(expected, text)),
                  no_creation=not re.search(r"Vulkan (?:created (?:device|surface)|disconnected XCB|XCB verification|device published grant)", text),
                  validation_teardown=bool(re.search(r"Vulkan destroyed instance owner \d+[\s\S]*Vulkan diagnostics total \d+ errors 0 dropped 0 truncated 0", text)))
    record["device_evidence"] = dict(display=display, checks=checks)
    record["passed"] &= all(checks.values())


def act_xcb(process, target, focus_server=None, send_input=False, session_action=None):
    """Act only on the verified client. Its manager handles restoration.
    Direct focus and input are restricted to an authenticated disposable server.
    """
    xcb = ctypes.CDLL("libxcb.so.1")
    free = ctypes.CDLL(None).free
    free.argtypes = [ctypes.c_void_p]
    free.restype = None
    pointer, word = ctypes.c_void_p, ctypes.c_uint32
    xcb.xcb_connect.restype = pointer
    xcb.xcb_connect.argtypes = [ctypes.c_char_p, pointer]
    xcb.xcb_disconnect.argtypes = [pointer]
    xcb.xcb_disconnect.restype = None
    xcb.xcb_connection_has_error.argtypes = [pointer]
    for call in (xcb.xcb_intern_atom_reply, xcb.xcb_get_property_reply):
        call.argtypes = [pointer, word, pointer]
        call.restype = pointer
    xcb.xcb_intern_atom.argtypes = [pointer, ctypes.c_uint8, ctypes.c_uint16, ctypes.c_char_p]
    xcb.xcb_intern_atom.restype = word
    xcb.xcb_get_property.argtypes = [pointer, ctypes.c_uint8, word, word, word, word, word]
    xcb.xcb_get_property.restype = word
    xcb.xcb_send_event_checked.argtypes = [pointer, ctypes.c_uint8, word, word, ctypes.c_char_p]
    xcb.xcb_send_event_checked.restype = word
    xcb.xcb_request_check.argtypes = [pointer, word]
    xcb.xcb_request_check.restype = pointer
    window = target["native"]
    identity = target["identity"]
    if not (0 < window <= 0xffffffff and len(identity) == 4 and any(identity)):
        raise RuntimeError("invalid fixture identity")
    connection = xcb.xcb_connect(os.environ["DISPLAY"].encode(), None)
    if not connection:
        raise RuntimeError("XCB monitor connection unavailable")

    def atom(name):
        cookie = xcb.xcb_intern_atom(connection, 1, len(name), name)
        reply = xcb.xcb_intern_atom_reply(connection, cookie, None)
        if not reply:
            raise RuntimeError("XCB atom query failed")
        try:
            value = word.from_address(reply + 8).value
            if not value:
                raise RuntimeError("missing fixture atom")
            return value
        finally:
            free(reply)

    def verify(prop, kind, values):
        cookie = xcb.xcb_get_property(connection, 0, window, prop, kind, 0, len(values))
        reply = xcb.xcb_get_property_reply(connection, cookie, None)
        if not reply:
            raise RuntimeError("XCB target disappeared")
        try:
            header = struct.unpack("=BBHIIII", ctypes.string_at(reply, 20))
            if header[0:2] != (1, 32) or header[3:] != (len(values), kind, 0, len(values)):
                raise RuntimeError("unexpected XCB property layout")
            if list((word * len(values)).from_address(reply + 32)) != values:
                raise RuntimeError("XCB property mismatch")
        finally:
            free(reply)

    try:
        if xcb.xcb_connection_has_error(connection):
            raise RuntimeError("XCB monitor failed")
        protocols, delete, identifier = map(atom, (b"WM_PROTOCOLS", b"WM_DELETE_WINDOW", b"_MORPHIC_WINDOW_ID"))
        verify(protocols, 4, [delete])
        verify(identifier, 6, identity)
        if process.poll() is not None:
            raise RuntimeError("owned process ended before window action")
        if session_action is not None:
            if (focus_server or send_input or target["pid"] != process.pid
                    or target["display_hex"] != os.fsencode(os.environ["DISPLAY"]).hex()):
                raise RuntimeError("wrong session action target")
            if session_action == "reopen":
                # Subscribe on this independent connection only. Require the
                # server's DestroyNotify before authorising a fresh setup.
                watch = xcb.xcb_change_window_attributes_checked
                watch.argtypes = [pointer, word, word, pointer]
                watch.restype = word
                error = xcb.xcb_request_check(connection, watch(connection, window, 1 << 11, ctypes.byref(word(1 << 17))))
                if error:
                    free(error)
                    raise RuntimeError("cannot observe target destruction")
                verify(protocols, 4, [delete])
                verify(identifier, 6, identity)
                if process.poll() is not None:
                    raise RuntimeError("owned process ended before close")
                event = struct.pack("=BBH7I", 33, 32, 0, window, protocols, delete, 0, 0, 0, 0)
                cookie = xcb.xcb_send_event_checked(connection, 0, window, 0, event)
            elif session_action == "resize":
                configure = xcb.xcb_configure_window_checked
                configure.argtypes = [pointer, word, ctypes.c_uint16, pointer]
                configure.restype = word
                cookie = configure(connection, window, 4 | 8, (word * 2)(1024, 576))
            elif session_action == "minimise":
                # ICCCM IconicState. The manager alone changes WM_STATE.
                event = struct.pack("=BBH7I", 33, 32, 0, window, atom(b"WM_CHANGE_STATE"), 3, 0, 0, 0, 0)
                cookie = xcb.xcb_send_event_checked(connection, 0, target["root"], (1 << 19) | (1 << 20), event)
            elif session_action == "restore" and target["mapped"] == "IsViewable":
                # The compositor has left the iconic client mapped. Ask its
                # manager to restore it, as in the desktop Host probe.
                event = struct.pack("=BBH7I", 33, 32, 0, window, atom(b"_NET_ACTIVE_WINDOW"), 2, 0, 0, 0, 0)
                cookie = xcb.xcb_send_event_checked(connection, 0, target["root"], (1 << 19) | (1 << 20), event)
            elif session_action == "restore":
                xcb.xcb_map_window_checked.argtypes = [pointer, word]
                xcb.xcb_map_window_checked.restype = word
                cookie = xcb.xcb_map_window_checked(connection, window)
            else:
                raise ValueError("unknown session action")
            error = xcb.xcb_request_check(connection, cookie)
            if error:
                free(error)
                raise RuntimeError(f"XCB rejected {session_action}")
            if not cookie or xcb.xcb_connection_has_error(connection):
                raise RuntimeError("XCB session action delivery failed")
            result = dict(action=session_action, xid=window, identity=identity, pid=process.pid)
            if session_action == "reopen":
                xcb.xcb_poll_for_event.argtypes = [pointer]
                xcb.xcb_poll_for_event.restype = pointer
                deadline = time.monotonic() + 3
                while time.monotonic() < deadline and process.poll() is None and not xcb.xcb_connection_has_error(connection):
                    reply = xcb.xcb_poll_for_event(connection)
                    if not reply:
                        time.sleep(0.01)
                        continue
                    try:
                        kind, _, _, event, client = struct.unpack("=BBHII", ctypes.string_at(reply, 12))
                        if kind == 17 and event == client == window:
                            result.update(protocol="WM_DELETE_WINDOW", destroyed_ns=time.monotonic_ns())
                            return result
                    finally:
                        free(reply)
                raise RuntimeError("missing server confirmation of client destruction")
            return result
        if focus_server is not None:
            xcb.xcb_get_file_descriptor.argtypes = [pointer]
            with socket.fromfd(xcb.xcb_get_file_descriptor(connection), socket.AF_UNIX, socket.SOCK_STREAM) as peer:
                credentials = peer.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, 12)
            pid, _, _ = struct.unpack("3i", credentials)
            if pid != focus_server.pid or focus_server.poll() is not None or os.environ["DISPLAY"] == ":0":
                raise RuntimeError("focus requires the authenticated disposable child")
            xcb.xcb_set_input_focus_checked.argtypes = [pointer, ctypes.c_uint8, word, word]
            xcb.xcb_set_input_focus_checked.restype = word
            cookie = xcb.xcb_set_input_focus_checked(connection, 0, window, 0)
            error = xcb.xcb_request_check(connection, cookie)
            if error:
                free(error)
                raise RuntimeError("fixture focus rejected")
            xcb.xcb_get_input_focus.argtypes = [pointer]
            xcb.xcb_get_input_focus.restype = word
            xcb.xcb_get_input_focus_reply.argtypes = [pointer, word, pointer]
            xcb.xcb_get_input_focus_reply.restype = pointer
            reply = xcb.xcb_get_input_focus_reply(connection, xcb.xcb_get_input_focus(connection), None)
            if not reply:
                raise RuntimeError("cannot confirm fixture focus")
            try:
                if word.from_address(reply + 8).value != window:
                    raise RuntimeError("unexpected focus target")
            finally:
                free(reply)
            if send_input:
                xtest = ctypes.CDLL("libxcb-xtest.so.0")
                fake = xtest.xcb_test_fake_input_checked
                fake.argtypes = [pointer, ctypes.c_uint8, ctypes.c_uint8, word, word, ctypes.c_int16, ctypes.c_int16, ctypes.c_uint8]
                fake.restype = word
                for kind in (2, 3):
                    error = xcb.xcb_request_check(connection, fake(connection, kind, 38, 0, 0, 0, 0, 0))
                    if error:
                        free(error)
                        raise RuntimeError("isolated XTEST input rejected")
            return dict(xid=window, identity=identity, server_pid=pid, display=os.environ["DISPLAY"], process_pid=process.pid)
        event = struct.pack("=BBH7I", 33, 32, 0, window, protocols, delete, 0, 0, 0, 0)
        cookie = xcb.xcb_send_event_checked(connection, 0, window, 0, event)
        error = xcb.xcb_request_check(connection, cookie)
        if error:
            free(error)
            raise RuntimeError("WM_DELETE_WINDOW rejected")
        if not cookie or xcb.xcb_connection_has_error(connection):
            raise RuntimeError("XCB close delivery failed")
        return dict(xid=window, identity=identity, process_pid=process.pid, posted=True)
    finally:
        xcb.xcb_disconnect(connection)


def close_monitor(runtime, actions, availability, server, focus, inputs):
    def poll(process):
        if actions:
            return
        markers = [runtime / "vulkan-device-close.ready"]
        if availability and (server is None or focus):
            markers.append(runtime / ("input-overlap.ready" if inputs == [] else "input-availability-close.ready"))
        try:
            if not all(marker.read_bytes() == b"ready\n" for marker in markers):
                return
        except (FileNotFoundError, PermissionError):
            return
        rows = [json.loads(path.read_text()) for path in runtime.glob("vulkan-surface-*.json")]
        if not rows or len({(r["native"], tuple(r["identity"]), r["surface"], r["window"]) for r in rows}) != 1:
            raise RuntimeError("no unique qualification target")
        if server is not None and not focus:
            focus.append(act_xcb(process, rows[0], server))
        elif inputs == [] and server is not None:
            inputs.append(act_xcb(process, rows[0], server, send_input=True))
        elif os.name == "nt":
            close_windows(process, actions, rows[0]["native"])
        else:
            actions.append(act_xcb(process, rows[0]))
    return poll


def close_windows(process, actions, expected):
    user32 = ctypes.WinDLL("user32", use_last_error=True)
    user32.GetWindowThreadProcessId.argtypes = (ctypes.c_void_p, ctypes.POINTER(ctypes.c_uint32))
    user32.GetWindowThreadProcessId.restype = ctypes.c_uint32
    user32.PostMessageW.argtypes = (ctypes.c_void_p, ctypes.c_uint32, ctypes.c_size_t, ctypes.c_ssize_t)
    user32.PostMessageW.restype = ctypes.c_int
    callback_type = ctypes.WINFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.c_ssize_t)
    user32.EnumWindows.argtypes = (callback_type, ctypes.c_ssize_t)
    user32.EnumWindows.restype = ctypes.c_int
    user32.GetClassNameW.argtypes = (ctypes.c_void_p, ctypes.c_wchar_p, ctypes.c_int)
    user32.GetClassNameW.restype = ctypes.c_int

    windows = []

    @callback_type
    def visit(handle, _):
        pid = ctypes.c_uint32()
        thread = user32.GetWindowThreadProcessId(handle, ctypes.byref(pid))
        if pid.value == process.pid:
            name = ctypes.create_unicode_buffer(128)
            if user32.GetClassNameW(handle, name, len(name)) and name.value == "MorphicPlatformWindow":
                windows.append((int(handle), thread, pid.value))
        return 1

    enumerated = bool(user32.EnumWindows(visit, 0))
    if not enumerated or len(windows) != 1 or windows[0][0] != expected:
        actions.append(dict(error="Expected one exact Platform class window for the owned process", windows=windows))
        return
    native, expected_thread, _ = windows[0]
    pid = ctypes.c_uint32()
    thread = user32.GetWindowThreadProcessId(native, ctypes.byref(pid))
    name = ctypes.create_unicode_buffer(128)
    posted = bool(process.poll() is None and thread and thread == expected_thread and pid.value == process.pid
        and user32.GetClassNameW(native, name, len(name)) and name.value == "MorphicPlatformWindow"
        and user32.PostMessageW(native, 0x0010, 0, 0))
    actions.append(dict(hwnd=native, native_thread=thread, native_pid=pid.value,
                        process_pid=process.pid, posted=posted, error=None if posted else ctypes.get_last_error()))


def surface_checks(row, queues, enabled, config, branch, extensions, purposes):
    """Reconstruct the deterministic choices from the returned driver facts."""
    absent = 0xffffffff
    families = row["families"]
    graphics = [i for i, (_, flags, _) in enumerate(families) if flags & 1]
    present = [i for i, (_, _, supported) in enumerate(families) if supported]
    compute = [i for i, (_, flags, _) in enumerate(families) if flags & 2]
    shared = [i for i in graphics if i in present]
    g, p = (shared or graphics)[0], (shared or present)[0]
    c = next(i for i in [g, p, *compute] if i in compute) if purposes & 1 else absent
    chosen = list(dict.fromkeys(i for i in (g, p, c) if i != absent))
    swapchain, queried, feature, khr, khr_dependencies, ext, ext_dependencies = row["maintenance"]
    maintenance = 1 if khr and khr_dependencies and "VK_KHR_surface_maintenance1" in extensions else (
        2 if ext and ext_dependencies and "VK_EXT_surface_maintenance1" in extensions else 0)
    fmt, colour, mode, width, height, pending = config
    features = dict(row["features"])
    preferred = next(f for f in (50, 43, 44, 37) if features.get(f, 0) & 0x80 and [f, 0] in row["formats"])
    minimum, maximum, layers = row["images"]
    images = min(minimum + 1, maximum or minimum + 1)
    transforms, current = row["transforms"]
    alpha = next(bit for bit in (1, 2, 4, 8) if row["alpha"] & bit)
    expected = row["extent"]
    if expected == [absent, absent]:
        expected = [max(lo, min(px, hi)) for lo, px, hi in zip(row["min"], row["pixels"], row["max"])]
    return dict(families=all(count > 0 and support in (0, 1) for count, _, support in families)
                and queues == [len(chosen), g, p, c] and enabled[1:] == chosen + [absent] * (3-len(chosen)),
                maintenance=swapchain == queried == feature == enabled[0] == 1 and branch == maintenance != 0,
                format=all(f != 0 for f, _ in row["formats"]) and (fmt, colour) == (preferred, 0),
                fifo=mode == 2 and mode in row["modes"],
                extent=not pending and [width, height] == expected and len(expected) == len(row["min"]) == len(row["max"]) == 2
                and all(0 < n and lo <= n <= hi for lo, n, hi in zip(row["min"], expected, row["max"])),
                configuration=minimum > 0 and (not maximum or maximum >= minimum) and layers >= 1 and bool(row["usage"] & 16)
                and current > 0 and not current & (current - 1) and bool(current & transforms)
                and row["chosen"] == [images, 1, 16, 1 if transforms & 1 else current, alpha])


def verify_surfaces(record, text, checks, pins, outcomes, surfaces, target, replacing):
    runtime = Path(record["cwd"])
    evidence = []
    record["surface_evidence"] = evidence

    def rows(pattern):
        return [list(map(int, match)) for match in re.findall(pattern, text)]

    identities = rows(r"Vulkan device fixture selection owner (\d+) capture (\d+) local (\d+) api (\d+) maintenance (\d+)")
    bindings = rows(r"Vulkan device fixture surface provider (\d+) window (\d+) surface (\d+) observation (\d+)")
    uuids = rows(r"Vulkan device fixture UUID words (\d+) (\d+) (\d+) (\d+)")
    queues = rows(r"Vulkan device fixture queues count (\d+) graphics (\d+) present (\d+) compute (\d+)")
    enabled = rows(r"Vulkan device fixture enabled maintenance feature (\d+) queue families (\d+) (\d+) (\d+)")
    config = rows(r"Vulkan device fixture configuration format (\d+) colour (\d+) mode (\d+) width (\d+) height (\d+) pending (\d+)")
    observed = re.findall(r"Vulkan device enabled extension (\S+)", text)
    requests = rows(r"Vulkan device creation request instance (\d+) device (\d+) core features zero maintenance 1 extensions 2")
    created = rows(r"Vulkan created device instance (\d+) device (\d+) owner \d+ capture \d+ local \d+ purposes (\d+) maintenance (\d+) queues (\d+)")
    checks["complete_selection_records"] = all(len(values) == len(outcomes) for values in (identities, bindings, uuids, queues, enabled, config))
    try:
        for index, pin in enumerate(pins):
            if not int(outcomes[index][7]) & 4:
                continue
            path = runtime / f"vulkan-surface-{pin[2]}.json"
            row = json.loads(path.read_text(encoding="utf-8"))
            for field in ("name", "driver", "info"):
                row[field] = bytes.fromhex(row[field]).decode("utf-8")
            evidence.append(row)
            owner, capture, local, _, branch = identities[index]
            surface = surfaces[-1] if replacing and index == len(pins)-1 else surfaces[0]
            key = f"query_{pin[2]}_"
            checks[key + "identity"] = bool(row["name"] and row["uuid"] == "".join(f"{n:08x}" for n in uuids[index])
                and [row["slot"], row["instance"], owner, row["capture"]] == list(map(int, pin.groups()[1:]))
                and (capture, local) == (row["capture"], row["local"])
                and [row[k] for k in ("instance", "surface", "provider", "window", "native")] == list(map(int, surface.groups()[:5]))
                and bindings[index] == [row[k] for k in ("provider", "window", "surface", "revision")]
                and (os.name == "nt" or (len(row["identity"]) == 4 and any(row["identity"]))))
            device = list(map(int, outcomes[index].groups()[1:3]))
            checks[key + "creation"] = (requests == [device] and created[-1] == device + [target, branch, queues[index][0]]
                and device[0] == row["instance"])
            values = surface_checks(row, queues[index], enabled[index], config[index], branch, record["enabled_extensions"], target)
            checks.update({key + name: value for name, value in values.items()})
            checks[key + "enabled"] = observed == ["VK_KHR_swapchain", "VK_" + ("KHR" if branch == 1 else "EXT") + "_swapchain_maintenance1"]
        checks["complete_queries"] = bool(evidence and len(evidence) == sum(bool(int(m[7]) & 4) for m in outcomes))
        first = evidence[:-1] if replacing else evidence
        checks["consistent_device"] = all(all(row[k] == first[0][k] for k in
            ("uuid", "name", "driver", "info", "driver_id", "driver_version")) for row in evidence)
        checks["consistent_window"] = all(row["identity"] == first[0]["identity"] for row in first)
        if replacing:
            checks["fresh_identity"] = (evidence[-1]["uuid"] == evidence[0]["uuid"] and
                evidence[-1]["capture"] > evidence[-2]["capture"] and
                (os.name == "nt" or evidence[-1]["identity"] != evidence[0]["identity"]))
    except (OSError, ValueError, TypeError, KeyError, IndexError, StopIteration) as error:
        record["surface_error"] = f"{type(error).__name__}: {error}"
        checks["complete_queries"] = False


def qualify(record, text, scenario, selection="automatic"):
    transition = scenario.endswith("-transition")
    reuse = scenario.endswith("-reuse")
    target = PURPOSES[scenario.removesuffix("-unavailable").removesuffix("-transition").removesuffix("-close").removesuffix("-reuse")]
    initial = (2 if target == 1 else 1) if reuse else target
    expected_count = 2 if transition else 1
    selected_count = 2 if reuse else expected_count + int(selection != "automatic") + int(selection == "uuid")
    closing = scenario.endswith("-close")
    replacing = closing and record["fixture_controls"]["MORPHIC_VULKAN_DEVICE_TEST"] == "presentation-close"
    selected_count += int(replacing)
    checks = {}
    created = list(re.finditer(r"Vulkan created device instance (\d+) device (\d+) owner (\d+) capture (\d+) local (\d+) purposes (\d+) maintenance (\d+) queues (\d+)", text))
    destroyed = list(re.finditer(r"Vulkan destroyed device instance (\d+) device (\d+)", text))
    creation = {m.groups()[:2]: m for m in created}
    destruction = {m.groups(): m for m in destroyed}
    checks["device_creation_retirement"] = (len(creation) == len(created) == len(destroyed) == len(destruction) == expected_count
        and creation.keys() == destruction.keys() and all(creation[key].start() < destruction[key].start() for key in creation))
    checks["minimal_purposes"] = [int(m[6]) for m in created] == ([1, target] if transition else [initial])
    instance_destroyed = re.search(r"Vulkan destroyed instance owner (\d+)", text)
    checks["children_before_instance"] = bool(instance_destroyed and destroyed and all(m.start() < instance_destroyed.start() for m in destroyed))
    grant_sets = []
    for operation in ("published grant", "consumed grant", "published return", "consumed return"):
        events = list(re.finditer(rf"Vulkan device {operation} token (\d+) instance (\d+) device (\d+) grant (\d+)", text))
        keyed = {m.groups(): m for m in events}
        checks[operation.replace(" ", "_")] = len(keyed) == len(events) == expected_count
        grant_sets.append(keyed)
    checks["exact_grant_balance"] = all(group.keys() == grant_sets[0].keys() for group in grant_sets)
    for key, consumed in grant_sets[1].items():
        device = key[1:3]
        returned = grant_sets[3].get(key)
        query = re.search(rf"Vulkan device protected dispatch instance {device[0]} device {device[1]} resolved (?:true|1) purposes (\d+)", text)
        checks["protected_call_" + "_".join(key)] = bool(device in creation and device in destruction and returned and query
            and creation[device].start() < consumed.start() < query.start() < returned.start() < destruction[device].start())
    pins = list(re.finditer(r"Vulkan selection used token (\d+) slot (\d+) instance (\d+) owner (\d+) capture (\d+)", text))
    checks["typed_selection"] = len(pins) == len({m.groups() for m in pins}) == selected_count
    diagnostics = list(re.finditer(r"Vulkan diagnostics total \d+ errors (\d+) dropped (\d+) truncated (\d+)", text))
    checks["destruction_diagnostics"] = bool(diagnostics and instance_destroyed and diagnostics[-1].start() > instance_destroyed.start()
        and all(m.groups() == ("0", "0", "0") for m in diagnostics))
    outcomes = list(re.finditer(r"Vulkan device fixture outcome (\d+) instance (\d+) device (\d+) previous (\d+) old retired (\d+) cleanup (\d+) purposes (\d+) candidates (\d+)", text))
    checks["terminal_results"] = bool(len(outcomes) == selected_count + 1 and all(m[1] == "0" and m[6] == "1" for m in outcomes)
        and outcomes[-1][3] == "0")
    if reuse:
        requested = re.search(r"Vulkan device fixture reuse request purposes (\d+) instance (\d+) device (\d+) grant (\d+)", text)
        retained = re.search(r"Vulkan device fixture reuse unchanged (?:true|1) instance (\d+) device (\d+) grant (\d+) requested (\d+)", text)
        checks["capability_reuse_immutable_access"] = bool(requested and retained and len(outcomes) == 3
            and int(requested[1]) == target == int(retained[4]) and requested.groups()[1:] == retained.groups()[:3]
            and requested.groups()[1:] in {key[1:] for key in grant_sets[0]}
            and outcomes[0][3] == outcomes[1][3] == outcomes[1][4] == retained[2]
            and outcomes[1][5] == "0" and int(outcomes[0][7]) == int(outcomes[1][7]) == initial
            and requested.start() < outcomes[1].start() < retained.start())
        checks["reuse_selection_capture_policy"] = len(pins) == 2 and (
            pins[0].groups()[3:] == pins[1].groups()[3:] if selection == "current" else
            pins[0][4] == pins[1][4] and int(pins[1][5]) > int(pins[0][5]))
    if selection != "automatic" and not reuse:
        prior_pins = pins[:-1] if replacing else pins
        prior_outcomes = outcomes[:-2] + outcomes[-1:] if replacing else outcomes
        explicit = re.search(r"Vulkan device fixture explicit selection (\d+) instance (\d+) device (\d+) owner (\d+) capture (\d+) local (\d+)", text)
        checks["explicit_selection_reuse"] = bool(explicit and len(outcomes) == selected_count + 1 and len(pins) == selected_count
            and explicit[1] == ("2" if selection == "current" else "1") and prior_outcomes[-2][3] == explicit[3] == prior_outcomes[-2][4]
            and prior_outcomes[-2][5] == "0" and explicit.start() < prior_outcomes[-2].start())
        checks["selection_capture_policy"] = bool(explicit and len(pins) == selected_count and (
            (prior_pins[-1][4] == explicit[4] and prior_pins[-1][5] == explicit[5] and prior_pins[-1][5] == prior_pins[-2][5]) if selection == "current" else
            (explicit.groups()[3:] == ("0", "0", "0") and int(prior_pins[-2][5]) > int(prior_pins[-3][5])
             and prior_pins[-1].groups()[3:] == prior_pins[-2].groups()[3:])))
        if selection == "uuid":
            followup = re.search(r"Vulkan device fixture UUID follow-up current instance (\d+) device (\d+) owner (\d+) capture (\d+) local (\d+)", text)
            identities = re.findall(r"Vulkan device fixture selection owner (\d+) capture (\d+) local (\d+) api (\d+) maintenance (\d+)", text)
            if replacing:
                identities = identities[:-2] + identities[-1:]
            checks["uuid_current_followup"] = bool(followup and len(pins) == selected_count and len(identities) + int(replacing) == len(outcomes) == selected_count + 1
                and identities[-3][:3] == identities[-2][:3] == followup.groups()[2:]
                and followup.groups()[:2] == prior_outcomes[-2].groups()[1:3]
                and prior_pins[-2][4] == followup[3] and prior_pins[-2][5] == followup[4]
                and prior_outcomes[-3].start() < followup.start() < prior_outcomes[-2].start())
    if transition:
        checks["explicit_transition"] = bool(len(outcomes) >= 2 and outcomes[1][4] == outcomes[0][3] and outcomes[1][5] == "1"
            and int(outcomes[1][3]) > int(outcomes[0][3]) and len(created) == 2
            and destruction.get(created[0].groups()[:2]) and destruction[created[0].groups()[:2]].start() < created[1].start())
    surfaces = list(re.finditer(r"Vulkan created surface instance (\d+) surface (\d+) provider (\d+) window (\d+) native (\d+) observation (\d+)", text))
    surface_retired = list(re.finditer(r"Vulkan destroyed surface instance (\d+) surface (\d+) provider (\d+) window (\d+)", text))
    if target & 4:
        verify_surfaces(record, text, checks, pins, outcomes, surfaces, target, replacing)
        checks["surface_identity_retirement"] = bool(len(surfaces) == len(surface_retired) == 1 + int(replacing)
            and instance_destroyed and all(a.groups()[:4] == b.groups() and a.start() < b.start() < instance_destroyed.start()
            for a, b in zip(surfaces, surface_retired)))
        if os.name != "nt":
            disconnects = list(re.finditer(r"Vulkan disconnected XCB client (\d+)", text))
            checks["disconnected"] = bool(instance_destroyed and len(disconnects) == len(surfaces) and
                all(a[5] == c[1] and b.start() < c.start() < instance_destroyed.start()
                    for a, b, c in zip(surfaces, surface_retired, disconnects)))
        if not closing or replacing:
            checks["surface_children_retired"] = bool(surface_retired and destroyed and destroyed[-1].start() < surface_retired[-1].start())
        if closing:
            actions = record.get("window_actions", [])
            proof = record["surface_evidence"]
            accepted = re.search(r"Vulkan window accepted close provider (\d+) window (\d+) sequence [1-9]\d* surface (\d+)", text)
            checks["ordinary_close"] = bool(len(actions) == 1 and actions[0].get("posted") and actions[0]["process_pid"] == record["pid"]
                and surfaces and actions[0].get("hwnd", actions[0].get("xid")) == int(surfaces[0][5])
                and (os.name == "nt" or (proof and actions[0]["identity"] == proof[0]["identity"]))
                and accepted and accepted.groups() == (surfaces[0][3], surfaces[0][4], surfaces[0][2]))
            held = list(re.finditer(r"Vulkan held vkGetDeviceQueue verified true replaced (false|true) instance (\d+) device (\d+) grant (\d+) window (\d+) surface (\d+)", text))
            key = next(iter(grant_sets[1]), None)
            returned = grant_sets[3].get(key)
            retired = re.search(r"Vulkan device fixture retire admitted true instance (\d+) device (\d+)", text)
            checks["held_after_close"] = bool(key and returned and retired and destroyed and accepted and surfaces and surface_retired
                and len(held) == 1 + int(replacing) and held[0][1] == "false" and held[0][5] == surfaces[0][4] and held[0][6] == "0"
                and all(m.groups()[1:4] == key[1:] for m in held) and retired.groups() == key[1:3]
                and grant_sets[1][key].start() < accepted.start() < surface_retired[0].start() < held[0].start()
                and (os.name == "nt" or (disconnects and disconnects[0].start() < held[0].start()))
                and held[-1].start() < returned.start() < destroyed[0].start() and key in grant_sets[2]
                and held[-1].start() < grant_sets[2][key].start() < retired.start() < destroyed[0].start()
                and all(int(value) > 0 for value in key) and all(pin[1] == key[0] and pin[3] == key[1] for pin in pins)
                and all(result[2] == key[1] and result[3] == key[2] for result in outcomes[:-1]))
            if replacing:
                request = re.search(r"Vulkan device fixture explicit replacement instance (\d+) device (\d+) grant (\d+)", text)
                checks["explicit_recreation"] = bool(key and request and len(held) == len(surfaces) == 2 and held[1][1] == "true"
                    and len(outcomes) == selected_count + 1 and outcomes[-2].groups()[1:5] == (*key[1:3], key[2], "0")
                    and request.groups() == key[1:] and pins and held[0].start() < request.start()
                    and request.start() < pins[-1].start() < outcomes[-2].start() < held[1].start()
                    and request.start() < surfaces[1].start() < outcomes[-2].start()
                    and held[1][5] == surfaces[1][4] != surfaces[0][4] and held[1][6] == surfaces[1][2]
                    and int(surfaces[1][2]) > int(surfaces[0][2]) and surfaces[1][3] == surfaces[0][3])
    else:
        checks["independent_headless"] = not surfaces and not surface_retired
    uuids = re.findall(r"Vulkan device fixture UUID words (\d+) (\d+) (\d+) (\d+)", text)
    requested_uuid = record.get("fixture_controls", {}).get("MORPHIC_VULKAN_DEVICE_UUID")
    if requested_uuid:
        checks["requested_uuid"] = bool(uuids and all(
            "".join(f"{int(word):08x}" for word in row) == requested_uuid.lower() for row in uuids[:-1]))
    luids = re.findall(r"Vulkan device fixture LUID words (\d+) (\d+) valid (\d+) nodes (\d+)", text)
    queues = re.findall(r"Vulkan device fixture queues count (\d+) graphics (\d+) present (\d+) compute (\d+)", text)
    checks["identity_and_queue_records"] = len(uuids) == len(luids) == len(queues) == len(outcomes) == selected_count + 1
    record["device_evidence"] = dict(scenario=scenario, selection=selection, checks=checks, devices=[m.groups() for m in created],
        uuid=["".join(f"{int(word):08x}" for word in row) for row in uuids], luid=luids, queues=queues,
        surfaces=[m.groups() for m in surfaces], results=[m.groups() for m in outcomes])
    record["passed"] &= all(checks.values())


def qualify_availability(record, text, startup, retirement):
    """Availability is the only identity source for the real Executive fixture."""
    checks = {}
    controller = re.search(r"Input availability controller ready before window connection (\d+)", text)
    acquisition = re.search(r"Input availability acquiring observer after (true|false)", text)
    discovered = re.search(r"Input availability discovered provider (\d+) window (\d+) revision (\d+) after (true|false)", text)
    desktop = re.search(r"Input availability desktop direct provider (\d+) window (\d+) connection (\d+) controller (\d+)", text)
    no_window = re.search(r"Input availability retained observer and controller after no-window provider (\d+) revision (\d+)", text)
    surface = re.search(r"Vulkan created surface instance (\d+) surface (\d+) provider (\d+) window (\d+) native (\d+) observation (\d+)", text)
    rendering = re.search(r"Rendering worker started instance (\d+) endpoint (\d+) native (\d+)", text)
    ingress = list(re.finditer(r"Input availability desktop ingress pending (\d+)", text))
    checks["settled_ingress"] = bool(len(ingress) == 1 and ingress[0][1] == "0" and desktop and discovered
        and discovered.start() < ingress[0].start() < desktop.start())
    if "isolated_focus" in record:
        focus, actions = record["isolated_focus"], record["window_actions"]
        checks["focused_fixture"] = len(focus) == len(actions) == 1 and all(
            focus[0][field] == actions[0][field] for field in ("identity", "xid", "process_pid"))
    checks["direct_input_identity"] = bool(discovered and desktop and surface and controller and no_window
        and discovered.groups()[:2] == desktop.groups()[:2] == surface.groups()[2:4]
        and controller[1] == desktop[4] and no_window[1] == discovered[1] and int(no_window[2]) > int(discovered[3]))
    checks["controller_before_window"] = bool(controller and surface and controller.start() < surface.start())
    if startup == "before":
        empty = re.search(r"Input availability no-window before Rendering provider (\d+) revision (\d+)", text)
        checks["startup_order"] = bool(empty and rendering and acquisition and empty.start() < rendering.start()
            and acquisition[1] == "false" and discovered and discovered[4] == "false")
    else:
        checks["startup_order"] = bool(surface and acquisition and surface.start() < acquisition.start()
            and acquisition[1] == "true" and discovered and discovered[4] == "true")
    closing = re.search(r"Input availability ready for close provider (\d+) window (\d+) graphics first (true|false)", text)
    retired = re.search(r"Vulkan destroyed surface instance (\d+) surface (\d+)", text)
    if retirement == "graphics-first":
        released = re.search(r"Input availability released desktop after graphics provider (\d+) window (\d+)", text)
        checks["retirement_order"] = bool(closing and retired and released and closing[3] == "true"
            and closing.start() < retired.start() < released.start() and no_window and released.start() < no_window.start())
    else:
        released = re.search(r"Input availability released desktop before graphics provider (\d+) window (\d+)", text)
        checks["retirement_order"] = bool(closing and retired and released and closing[3] == "false"
            and released.start() < closing.start() < retired.start())
    checks["retired_identity"] = bool(released and closing and discovered and released.groups() == closing.groups()[:2] == discovered.groups()[:2])
    checks["fixture_cleanup"] = "Input Host: acceptance passed" in text and "Input Host: consumer destroyed after local custody cleanup" in text
    checks["no_errors"] = not re.search(r"\[(?:assert|error|critical|fatal):", text)
    record["availability_evidence"] = dict(startup=startup, retirement=retirement, checks=checks,
        discovered=discovered.groups() if discovered else None, desktop=desktop.groups() if desktop else None,
        no_window=no_window.groups() if no_window else None)
    record["passed"] &= all(checks.values())


def qualify_overlap(record, text, requested):
    """Require the same live Platform capture to bracket input and both surface lifetimes."""
    checks = {}

    def one(pattern):
        matches = list(re.finditer(pattern, text))
        return matches[0] if len(matches) == 1 else None

    workers = one(r"Host: Background workers (\d+), dedicated conditioning workers (\d+)")
    checks["worker_configuration"] = bool(workers and tuple(map(int, workers.groups())) == (requested, requested - 1))
    checks["validation"] = bool(one(r"Vulkan created instance API \d+ validation VK_LAYER_KHRONOS_validation validate_sync 0"))
    checks["target"] = len(record["isolated_input"]) == 1 and record["isolated_input"] == record["isolated_focus"]
    desktop = record["availability_evidence"]["desktop"]
    final = record["availability_evidence"]["no_window"]
    parked = one(r"Input overlap Platform (\d+) capture 2 parked after native calls ([1-9]\d*)")
    ordered = one(r"Input overlap ordered press and release provider (\d+) window (\d+) connection (\d+) sequences (\d+) (\d+)")
    closed = one(r"Vulkan window accepted close provider (\d+) window (\d+)")
    replacement = one(r"Vulkan held vkGetDeviceQueue verified true replaced true")
    pending = one(r"Input overlap Rendering complete with refresh pending provider (\d+) revision (\d+)")
    resumed = one(r"Input overlap Platform (\d+) capture 2 resumed")
    native = one(r"Platform report instance (\d+) capture 2 native begin (\d+) end (\d+) calls (\d+)")
    published = one(r"Platform report instance (\d+) capture 2 published revision 2 bytes (\d+)")
    released = one(r"Input overlap refreshed report released")
    disposed = one(r"Platform report disposal settled instance (\d+) capture 2 declaration true")
    unloaded = one(r"Module unloaded on Host worker, mount platform")
    steps = [parked, ordered, closed, replacement, pending, resumed, native, published, released, disposed, unloaded]
    checks["overlap"] = all(steps) and all(a.start() < b.start() for a, b in zip(steps, steps[1:]))
    checks["continuity"] = bool(checks["overlap"] and desktop and final and ordered.groups()[:3] == desktop[:3]
        and closed.groups() == desktop[:2] and pending.groups() == final and 0 < int(ordered[4]) < int(ordered[5])
        and all(event[1] == desktop[0] for event in (parked, resumed, native, published, disposed)))
    report = Path(record["cwd"]) / "window-refresh.bsd"
    checks["native_report"] = bool(native and published and parked and int(native[2]) < int(native[3])
        and int(native[4]) > int(parked[2]) and report.is_file() and report.stat().st_size == int(published[2]) > 0)
    record["overlap_evidence"] = dict(requested_workers=requested, effective_workers=int(workers[1]) if workers else None,
        input_sequences=ordered.groups()[3:] if ordered else None, report=str(report), checks=checks)
    record["passed"] &= all(checks.values())
