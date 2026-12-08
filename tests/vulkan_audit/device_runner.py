# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)
"""Exact native stage-1B.1 device, grant and surface evidence checks."""

import ctypes
import re

CONTROLLED = ("device", "device-peer-control", "device-peer-reuse", "device-peer-failure", "device-peer-selection-loss",
              "device-peer-busy-cancel", "device-peer-busy-late-cancel",
              "device-peer-result-loss", "device-peer-grant-loss", "device-peer-wake-loss", "device-peer-held-loss",
              "device-peer-return-busy", "device-peer-cancel-before", "device-peer-cancel-after", "device-peer-cancel-created",
              "device-peer-preflight-failure", "device-peer-stale", "device-worker-owner-first", "device-worker-prep-first",
              "selection-worker-owner-first", "selection-worker-prep-first", "device-terminal-peer", "selection",
              "platform-window", "platform-device-window", "platform-device-window-loss",
              *(f"platform-device-reuse-{i}" for i in range(4)),
              "platform-availability-input", "input-availability-admission")
PURPOSES = {"compute": 1, "graphics": 2, "presentation": 6, "compute-graphics": 3, "compute-presentation": 7}
SCENARIOS = (*PURPOSES, *(name + "-transition" for name in PURPOSES), "presentation-close",
             "compute-reuse", "graphics-reuse", "compute-graphics-reuse")


def close_monitor(runtime, actions, availability=False):
    """Post ordinary close only to this owned process's one Platform class window."""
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

    def poll(process):
        if actions:
            return
        markers = [runtime / "vulkan-device-close.ready"]
        if availability:
            markers.append(runtime / "input-availability-close.ready")
        try:
            ready = all(marker.read_bytes() == b"ready\n" for marker in markers)
        except (FileNotFoundError, PermissionError):
            return
        if not ready:
            return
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
        if not enumerated or len(windows) != 1:
            actions.append(dict(error="Expected one exact Platform class window for the owned process", windows=windows))
            return
        native, thread, _ = windows[0]
        pid = ctypes.c_uint32()
        thread = user32.GetWindowThreadProcessId(native, ctypes.byref(pid))
        posted = bool(thread and pid.value == process.pid and user32.PostMessageW(native, 0x0010, 0, 0))
        actions.append(dict(hwnd=native, native_thread=thread, native_pid=pid.value,
                            process_pid=process.pid, posted=posted, error=None if posted else ctypes.get_last_error()))
    return poll


def qualify(record, text, scenario, selection="automatic"):
    transition = scenario.endswith("-transition")
    reuse = scenario.endswith("-reuse")
    target = PURPOSES[scenario.removesuffix("-transition").removesuffix("-close").removesuffix("-reuse")]
    initial = (2 if target == 1 else 1) if reuse else target
    expected_count = 2 if transition else 1
    selected_count = 2 if reuse else expected_count + int(selection != "automatic") + int(selection == "uuid")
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
    selections = []
    for operation in ("published grant", "published return", "settled"):
        events = list(re.finditer(rf"Vulkan selection {operation} token (\d+) slot (\d+) instance (\d+) owner (\d+) capture (\d+)", text))
        selections.append({m.groups(): m for m in events})
        checks["selection_" + operation.replace(" ", "_")] = len(events) == len(selections[-1]) == selected_count
    checks["exact_selection_balance"] = all(group.keys() == selections[0].keys() for group in selections)
    diagnostics = list(re.finditer(r"Vulkan diagnostics total \d+ errors (\d+) dropped (\d+) truncated (\d+)", text))
    checks["destruction_diagnostics"] = bool(diagnostics and instance_destroyed and diagnostics[-1].start() > instance_destroyed.start()
        and all(m.groups() == ("0", "0", "0") for m in diagnostics))
    outcomes = list(re.finditer(r"Vulkan device fixture outcome (\d+) instance (\d+) device (\d+) previous (\d+) old retired (\d+) cleanup (\d+) purposes (\d+) candidates (\d+)", text))
    checks["terminal_results"] = bool(len(outcomes) == selected_count + 1 and all(m[1] == "0" and m[6] == "1" for m in outcomes)
        and outcomes[-1][3] == "0")
    if reuse:
        requested = re.search(r"Vulkan device fixture reuse request purposes (\d+) instance (\d+) device (\d+) grant (\d+)", text)
        retained = re.search(r"Vulkan device fixture reuse unchanged (?:true|1) instance (\d+) device (\d+) grant (\d+) requested (\d+)", text)
        pins = list(selections[0].values())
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
        explicit = re.search(r"Vulkan device fixture explicit selection (\d+) instance (\d+) device (\d+) owner (\d+) capture (\d+) local (\d+)", text)
        pins = list(selections[0].values())
        checks["explicit_selection_reuse"] = bool(explicit and len(outcomes) == selected_count + 1 and len(pins) == selected_count
            and explicit[1] == ("2" if selection == "current" else "1") and outcomes[-2][3] == explicit[3] == outcomes[-2][4]
            and outcomes[-2][5] == "0" and explicit.start() < outcomes[-2].start())
        checks["selection_capture_policy"] = bool(explicit and len(pins) == selected_count and (
            (pins[-1][4] == explicit[4] and pins[-1][5] == explicit[5] and pins[-1][5] == pins[-2][5]) if selection == "current" else
            (explicit.groups()[3:] == ("0", "0", "0") and int(pins[-2][5]) > int(pins[-3][5])
             and pins[-1].groups()[3:] == pins[-2].groups()[3:])))
        if selection == "uuid":
            followup = re.search(r"Vulkan device fixture UUID follow-up current instance (\d+) device (\d+) owner (\d+) capture (\d+) local (\d+)", text)
            identities = re.findall(r"Vulkan device fixture selection owner (\d+) capture (\d+) local (\d+) api (\d+) maintenance (\d+)", text)
            checks["uuid_current_followup"] = bool(followup and len(identities) == len(outcomes) == selected_count + 1
                and identities[-3][:3] == identities[-2][:3] == followup.groups()[2:]
                and followup.groups()[:2] == outcomes[-2].groups()[1:3]
                and pins[-2][4] == followup[3] and pins[-2][5] == followup[4]
                and outcomes[-3].start() < followup.start() < outcomes[-2].start())
    if transition:
        checks["explicit_transition"] = bool(len(outcomes) >= 2 and outcomes[1][4] == outcomes[0][3] and outcomes[1][5] == "1"
            and int(outcomes[1][3]) > int(outcomes[0][3]) and len(created) == 2
            and destruction.get(created[0].groups()[:2]) and destruction[created[0].groups()[:2]].start() < created[1].start())
    surfaces = list(re.finditer(r"Vulkan created surface instance (\d+) surface (\d+) provider (\d+) window (\d+) native (\d+) observation (\d+)", text))
    surface_retired = list(re.finditer(r"Vulkan destroyed surface instance (\d+) surface (\d+) provider (\d+) window (\d+)", text))
    if target & 4:
        checks["surface_identity_retirement"] = bool(len(surfaces) == len(surface_retired) == 1 and surfaces[0].groups()[:4] == surface_retired[0].groups()
            and instance_destroyed and surfaces[0].start() < surface_retired[0].start() < instance_destroyed.start())
        checks["surface_children_retired"] = bool(surface_retired and destroyed and destroyed[-1].start() < surface_retired[0].start())
        if scenario.endswith("-close"):
            actions = record.get("window_actions", [])
            checks["ordinary_close"] = bool(len(actions) == 1 and actions[0].get("posted")
                and len(surfaces) == 1 and actions[0]["hwnd"] == int(surfaces[0][5])
                and re.search(r"Vulkan window accepted close provider", text))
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
    retired = re.search(r"Vulkan destroyed device instance (\d+) device (\d+)", text)
    if retirement == "graphics-first":
        released = re.search(r"Input availability released desktop after graphics provider (\d+) window (\d+)", text)
        checks["retirement_order"] = bool(closing and retired and released and closing[3] == "true"
            and closing.start() < retired.start() < released.start() and no_window and released.start() < no_window.start())
    else:
        checks["retirement_order"] = bool(closing and retired and closing[3] == "false" and closing.start() < retired.start())
    checks["fixture_cleanup"] = "Input Host: acceptance passed" in text and "Input Host: consumer destroyed after local custody cleanup" in text
    checks["no_errors"] = not re.search(r"\[(?:assert|error|critical|fatal):", text)
    record["availability_evidence"] = dict(startup=startup, retirement=retirement, checks=checks,
        discovered=discovered.groups() if discovered else None, desktop=desktop.groups() if desktop else None,
        no_window=no_window.groups() if no_window else None)
    record["passed"] &= all(checks.values())
