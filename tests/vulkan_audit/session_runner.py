# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)
"""Installed-driver session evidence; visual observation is a separate assertion."""

import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import ctypes


# The binary's session-native case uses controlled dispatch. The window
# schedules use a real, isolated X11 client with that controlled driver.
CONTROLLED = (
    "session-native", "session-terminal-peer", *(f"pipeline-window-{i}" for i in range(4)),
    *(f"session-window-{i}" for i in (0, 1, 2, 3, 4, 10, 11, 15, 16, 40, 43, 44, 45, 54, 76, 77)),
    # Linux CI already runs 33–37, 39 and 41 with device-controlled.
    *(f"session-window-{i}" for i in (5, 6, 7, 8, 9, 42, 58, 65, 66, 67, 68)),
    *(f"session-window-{i}" for i in (17, 18, 19, 20, 69, 71, 72, 78, 79, 80, 81, 85, 86, 87)),
    "compute-session-window", "compute-session-window-inverse", "compute-session-window-close",
)


def configure(environment, runtime, args):
    manifest = args.validation_layer.resolve()
    layer = json.loads(manifest.read_text(encoding="utf-8"))["layer"]
    assert layer["name"] == "VK_LAYER_KHRONOS_validation"
    library = (manifest.parent / layer["library_path"]).resolve()
    evidence = runtime / "installed-layer"
    evidence.mkdir()
    identities = []
    for source in (manifest, library):
        destination = evidence / source.name
        shutil.copyfile(source, destination)
        identities.append(dict(source=str(source), evidence=str(destination),
                               sha256=hashlib.sha256(destination.read_bytes()).hexdigest()))
    removed = {}
    for key in list(environment):
        if key.startswith(("VK_VALIDATION_", "VK_VVL_")) or key in (
                "VK_LAYER_SETTINGS_PATH", "VK_LAYER_ENABLES", "VK_LAYER_DISABLES", "VK_INSTANCE_LAYERS",
                "VK_LOADER_LAYERS_ENABLE", "VK_LOADER_LAYERS_DISABLE", "VK_LAYER_PATH", "VK_ADD_LAYER_PATH"):
            removed[key] = environment.pop(key)
    settings = runtime / "vk_layer_settings.txt"
    settings.write_text(
        "khronos_validation.validate_core = true\n"
        "khronos_validation.object_lifetime = true\n"
        "khronos_validation.thread_safety = true\n"
        "khronos_validation.stateless_param = true\n"
        "khronos_validation.check_object_in_use = true\n"
        "khronos_validation.validate_sync = true\n"
        "khronos_validation.debug_action = VK_DBG_LAYER_ACTION_LOG_MSG\n"
        "khronos_validation.report_flags = info,warn,error\n"
        "khronos_validation.log_filename = validation.log\n", encoding="utf-8")
    environment.update(VK_LAYER_SETTINGS_PATH=str(settings), VK_VALIDATION_VALIDATE_SYNC="1",
                       VK_LAYER_PATH=str(manifest.parent), VK_LOADER_DEBUG="layer")
    record = dict(installed=identities, api=layer["api_version"], implementation=layer["implementation_version"],
                  isolated_settings=str(settings), settings_sha256=hashlib.sha256(settings.read_bytes()).hexdigest(),
                  removed_inherited_settings=removed,
                  process_settings={k: v for k, v in environment.items() if k.startswith("VK_")})
    (runtime / "validation-configuration.json").write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8")


def qualify_validation(record, runtime):
    checks = {}
    configuration = json.loads((runtime / "validation-configuration.json").read_text(encoding="utf-8"))
    installed = configuration["installed"]
    checks["installed_layer_identity"] = len(installed) == 2 and all(
        hashlib.sha256(Path(item["source"]).read_bytes()).hexdigest() == item["sha256"] ==
        hashlib.sha256(Path(item["evidence"]).read_bytes()).hexdigest() for item in installed)
    settings = Path(configuration["isolated_settings"])
    checks["isolated_settings_identity"] = (
        hashlib.sha256(settings.read_bytes()).hexdigest() == configuration["settings_sha256"] and
        configuration["process_settings"]["VK_LAYER_SETTINGS_PATH"] == str(settings) and
        configuration["process_settings"]["VK_VALIDATION_VALIDATE_SYNC"] == "1")
    console = Path(record["console"]).read_text(encoding="utf-8", errors="replace")
    loaded = re.findall(r"Loading layer library ([^\r\n]+VkLayer_khronos_validation\.dll)", console, re.I)
    library = installed[1]["source"] if len(installed) == 2 else ""
    checks["loaded_layer_identity"] = bool(loaded and library and all(
        os.path.normcase(os.path.normpath(path)) == os.path.normcase(os.path.normpath(library))
        for path in loaded))
    layer_log = runtime / "validation.log"
    text = layer_log.read_text(encoding="utf-8", errors="replace") if layer_log.exists() else ""
    active = re.search(r"Current Validation Enabled:\s*((?:\s+- [^\n]+\n)+)", text)
    checks["effective_validation_confirmed"] = bool(active and
        {"Core Checks", "Synchronization", "Stateless Parameter", "Object lifetime", "Thread Safety"}
        <= set(re.findall(r"- ([^\n]+)", active[1])))
    checks["no_layer_errors"] = not re.search(r"Validation Error|SYNC-HAZARD|VUID-", text)
    record["validation_log"] = str(layer_log)
    record["validation_configuration"] = str(runtime / "validation-configuration.json")
    return checks


def qualify(record, ordered, runtime, args):
    terminals = list(re.finditer(r"Vulkan session terminal instance (\d+) device (\d+) session (\d+) resource (\d+) outcome (\d+) cleanup (\d+)", ordered))
    recovery = record.get("session_recovery")
    terminal = terminals[-1] if terminals else None
    counts = re.findall(r"Vulkan session counts acquired (\d+) submitted (\d+) accepted presents (\d+) graphics completed (\d+) "
                        r"presentation released (\d+) rebuilds (\d+)", ordered)
    checks = dict(terminal=bool(terminal and terminal.groups()[4:] == ("0", "1")),
                  no_native_failure="Vulkan session native failure" not in ordered,
                  pipeline_pinned_until_terminal=False)
    if recovery:
        checks["interrupted_and_recovered"] = len(terminals) == 2 and terminals[0].groups()[4:] == ("3", "1")
    if record.get("session_changes"):
        checks["explicit_stop"] = (len(counts) == (2 if recovery else 1) and all(int(row[2]) > 0 for row in counts)
                                   and ordered.count("Vulkan session stopping ") == 1)
    else:
        checks["finite_budget"] = len(counts) == 1 and counts[0][:5] == ("600",) * 5
    if terminal:
        returned = re.search(rf"Vulkan pipeline consumed resource kind 4 instance {terminal[1]} device {terminal[2]} resource {terminal[4]}", ordered)
        checks["pipeline_pinned_until_terminal"] = bool(returned and terminal.start() < returned.start())
    if "linux_validation" not in record:
        checks.update(qualify_validation(record, runtime))
    result = runtime / "session-result.bin"
    checks["retained_terminal_bytes"] = result.is_file() and (not recovery or (runtime / "next-session-result.bin").is_file())
    record["session_checks"] = checks
    if recovery:
        record["session_counts"] = {terminal[3]: row for terminal, row in zip(terminals, counts)}
    else:
        record["session_counts"] = counts[0] if counts else None
    record["visual_evidence"] = ("Unwitnessed. Client metadata only." if "linux_validation" in record else
                                 "Requires separately retained and inspected PID/window-bound capture.")
    record["passed"] &= all(checks.values())


def observe_window(runtime):
    """Read identity only; UI capture is performed by the Computer Use tool."""
    user32 = ctypes.WinDLL("user32", use_last_error=True)
    callback_type = ctypes.WINFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.c_ssize_t)
    user32.EnumWindows.argtypes = (callback_type, ctypes.c_ssize_t)
    user32.GetWindowThreadProcessId.argtypes = (ctypes.c_void_p, ctypes.POINTER(ctypes.c_uint32))
    user32.GetClassNameW.argtypes = (ctypes.c_void_p, ctypes.c_wchar_p, ctypes.c_int)
    windows = {}

    def poll(process):
        @callback_type
        def visit(handle, _):
            pid = ctypes.c_uint32()
            thread = user32.GetWindowThreadProcessId(handle, ctypes.byref(pid))
            if pid.value == process.pid:
                name = ctypes.create_unicode_buffer(128)
                if user32.GetClassNameW(handle, name, len(name)) and name.value == "MorphicPlatformWindow":
                    windows[int(handle)] = dict(hwnd=int(handle), pid=pid.value, thread=thread, window_class=name.value)
            return 1
        assert user32.EnumWindows(visit, 0)
        (runtime / "native-windows.json").write_text(json.dumps(list(windows.values()), indent=2) + "\n", encoding="utf-8")
    return poll
