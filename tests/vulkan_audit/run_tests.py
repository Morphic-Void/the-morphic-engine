# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)
"""Qualify bootstrap and live audit with separate controlled and native evidence."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time
sys.dont_write_bytecode = True
import field_inventory
import device_runner
import pipeline_runner
import compute_runner
import session_runner

ROOT = Path(__file__).resolve().parents[2]
LIFETIME = ("retry", "native-text", "held-transition", "held-cancel", "held-prepare", "late-grant", "return-busy", "grant-lost", "return-lost",
            "held-loss", "owner-marker-first", "prep-marker-first", "terminal-peer")


def strict_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"Duplicate JSON key: {key}")
        result[key] = value
    return result


def read_json(path):
    def invalid_constant(value):
        raise ValueError(f"Non-JSON number: {value}")
    return json.loads(path.read_text(encoding="utf-8"), object_pairs_hook=strict_object, parse_constant=invalid_constant)


def platform_equivalence(before, combined):
    original = read_json(before)
    for category, declarations in original["types"].items():
        for name, declaration in declarations.items():
            assert combined["types"][category][name] == declaration, name
    for category in ("instances", "data"):
        original_values = original.get(category, {})
        copied_values = {name: values for name, values in combined.get(category, {}).items() if name.startswith("Platform")}
        assert copied_values == original_values, category


def native_profile(profile, validation, advertised, enabled):
    expected = set()
    if validation != "off":
        expected.add("VK_EXT_debug_utils")
    if validation == "synchronisation":
        expected.add("VK_EXT_layer_settings")
    if profile == "presentation":
        branches = advertised & {"VK_KHR_surface_maintenance1", "VK_EXT_surface_maintenance1"}
        if not branches:
            return False
        backend = "VK_KHR_win32_surface" if os.name == "nt" else "VK_KHR_xcb_surface"
        expected.update({"VK_KHR_surface", backend, "VK_KHR_get_surface_capabilities2"}, branches)
    return enabled == expected and expected <= advertised


def workload_uuid(ordered, uuid, recovery=None):
    # Both the initial selection and final retirement are recorded. The latter
    # has no selected device. Compare the first to the actual request.
    words = re.findall(r"Vulkan device fixture UUID words (\d+) (\d+) (\d+) (\d+)$", ordered, re.MULTILINE)
    expected = tuple(str(int(uuid[i:i+8], 16)) for i in range(0, 32, 8))
    live = 2 if recovery else 1
    return ordered.count("Vulkan device fixture UUID words ") == live + 1 and words == [expected] * live + [("0",) * 4]


def audit_sample(path, args, enabled):
    report = read_json(path)
    header = report["instances"]["RenderingAuditHeader"]["rendering_audit"]["declaration"]
    assert header["version"] == 1 and header["profile"] == "vulkan_device_audit_v1"
    assert header["inventory_complete"] and header["begin_ns"] <= header["end_ns"]
    assert header["native_calls"] <= header["bounds"]["calls"] == 8192
    assert header["diagnostic_errors"] == header["diagnostic_invalid_text"] == 0
    data = report["data"]
    def rows(typ, name):
        return data.get(typ, {}).get(name, {}).get("data", [])
    devices = rows("VulkanAuditDevice", "vulkan_devices")
    properties = rows("VulkanAuditPhysicalDeviceProperties", "vulkan_properties")
    features = rows("VulkanAuditPhysicalDeviceFeatures", "vulkan_features")
    formats = rows("VulkanAuditFormat", "vulkan_formats")
    queries = rows("VulkanAuditQuery", "vulkan_queries")
    extensions = rows("VulkanAuditExtension", "vulkan_extensions")
    assert header["instance_profile"] == int(args.profile == "presentation")
    assert header["validation_mode"] == ("off", "required", "synchronisation").index(args.validation)
    assert header["enabled_khr"] == ("VK_KHR_surface_maintenance1" in enabled)
    assert header["enabled_ext"] == ("VK_EXT_surface_maintenance1" in enabled)
    instance_names = {row["name"] for row in extensions if not row["device"]}
    assert native_profile(args.profile, args.validation, instance_names, enabled)
    assert all(row["enabled_instance"] == (not row["device"] and row["name"] in enabled) for row in extensions)
    expected = field_inventory.expected()
    for i, device in enumerate(devices):
        assert device["id"] == i + 1
        advertised = {row["name"] for row in extensions if row["device"] == i + 1}
        for key, name in (("drm", "VK_EXT_physical_device_drm"), ("pci", "VK_EXT_pci_bus_info")):
            assert device[key + "_queried"] == (device["baseline"] and name in advertised)
            if not device[key + "_queried"]:
                assert not any(device[key].values())
        for node in ("primary", "render"):
            if not device["drm"]["has" + node.title()]:
                assert not device["drm"][node + "Major"] and not device["drm"][node + "Minor"]
        assert set(properties[i]) == {next(iter(field)) for field in expected["VulkanAuditPhysicalDeviceProperties"]}
        assert set(properties[i]["limits"]) == {next(iter(field)) for field in expected["VulkanAuditPhysicalDeviceLimits"]}
        assert set(properties[i]["sparseProperties"]) == {next(iter(field)) for field in expected["VulkanAuditPhysicalDeviceSparseProperties"]}
        assert set(features[i]) == {next(iter(field)) for field in expected["VulkanAuditPhysicalDeviceFeatures"]}
        assert properties[i]["deviceName"] and properties[i]["apiVersion"] > 0
        assert [row["format"] for row in formats[i * 11:(i + 1) * 11]] == [37, 43, 44, 50, 124, 125, 126, 127, 128, 129, 130]
        groups = {row["kind"]: row for row in queries if row["subject"] == i + 1}
        assert set(groups) == {"properties", "features", "identity", "driver", "maintenance", "queues", "memory",
                               "extensions", "formats", "shaders", "surface", "image", "budget"}
        assert all(groups[name]["status"] == "not_requested" for name in ("surface", "image", "budget"))
        assert all(not groups[name]["has_vk_result"] for name in ("properties", "features", "queues", "memory", "formats"))
    assert len(properties) == len(features) == len(devices)
    mode = path.stem.removeprefix("vulkan-audit-")
    associations = rows("VulkanAuditAssociation", "vulkan_associations")
    assert len(associations) == len(devices)
    if mode == "none":
        assert header["platform_status"] == "not_requested" and not header["platform_revision"]
        assert "PlatformReportHeader" not in report["instances"]
        assert all(row["match"] == 1 and not row["platform_adapter"] for row in associations)
    else:
        platform = report["instances"]["PlatformReportHeader"]["report"]["declaration"]
        assert header["platform_status"] == "success" and header["platform_revision"] > 0
        assert platform["platform_instance"] == header["platform_provider"]
        assert platform["capture_id"] == header["platform_capture"]
        assert platform["discovery"] == "captured"
        assert platform["platform"] == ("windows" if os.name == "nt" else "linux_x11")
        assert header["platform_completed_capture"] == header["platform_capture"] and not header["platform_in_progress"]
        assert header["platform_last_update"] == 1
        platform_equivalence(path.with_name(f"platform-before-{mode}.json"), report)
        adapters = {row["id"]: row for row in rows("PlatformAdapter", "adapters")}
        identities = rows("PlatformNativeIdentity", "native_identities")
        payload = rows("PlatformByte", "identity_bytes")
        matched = set()
        for device, association in zip(devices, associations):
            assert association["device"] == device["id"] and association["match"] in (1, 2, 3, 4)
            adapter = association["platform_adapter"]
            if association["match"] != 2:
                assert not adapter
                continue
            assert adapter in adapters and adapter not in matched
            matched.add(adapter)
            span = adapters[adapter]["identities"]
            evidence = {}
            for row in identities[span["first"]:span["first"] + span["count"]]:
                if row["scope"] != "system" or not row["permitted_uses"]["correlation"]:
                    continue
                address = row["address"]
                kind = row["kind"]
                if kind == "windows_adapter_luid":
                    start = row["bytes"]["first"]
                    evidence[kind] = [byte["value"] for byte in payload[start:start + 8]]
                elif kind in ("drm_primary", "drm_render"):
                    evidence[kind] = (address["major_number"], address["minor_number"])
                elif kind == "pci_address":
                    evidence[kind] = tuple(address[key] for key in ("domain", "bus", "device", "function_number"))
            observed = {}
            if device["identity"]["deviceLUIDValid"]:
                observed["windows_adapter_luid"] = device["identity"]["deviceLUID"]
            for node in ("primary", "render"):
                if device["drm"]["has" + node.title()]:
                    observed["drm_" + node] = (device["drm"][node + "Major"], device["drm"][node + "Minor"])
            if device["pci_queried"]:
                observed["pci_address"] = tuple(device["pci"][key] for key in ("pciDomain", "pciBus", "pciDevice", "pciFunction"))
            common = observed.keys() & evidence.keys()
            assert common and all(observed[kind] == evidence[kind] for kind in common)
    return header, [dict(name=prop["deviceName"], api=prop["apiVersion"], driver_version=prop["driverVersion"],
                         device_uuid=device["identity"]["deviceUUID"], driver=device["driver"],
                         drm=device["drm"], pci=device["pci"], association=association)
                    for prop, device, association in zip(properties, devices, associations)]


def run(command, directory, log, environment, watchdog, on_poll=None):
    started = time.monotonic()
    record = dict(command=[str(x) for x in command], cwd=str(directory), watchdog_seconds=watchdog,
                  timed_out=False, exit_code=None, console=str(log))
    with log.open("w", encoding="utf-8") as output:
        try:
            if on_poll is None:
                with subprocess.Popen(command, cwd=directory, env=environment, stdout=output, stderr=subprocess.STDOUT) as process:
                    record["pid"] = process.pid
                    log.with_suffix(".started.json").write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8")
                    try:
                        record["exit_code"] = process.wait(timeout=watchdog)
                    except subprocess.TimeoutExpired:
                        record["timed_out"] = True
                        process.kill()
                        record["exit_code"] = process.wait()
            else:
                with subprocess.Popen(command, cwd=directory, env=environment, stdout=output, stderr=subprocess.STDOUT) as process:
                    record["pid"] = process.pid
                    log.with_suffix(".started.json").write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8")
                    while process.poll() is None:
                        if time.monotonic() - started >= watchdog:
                            record["timed_out"] = True
                            process.kill()
                            break
                        try:
                            on_poll(process)
                        except Exception as error:
                            record["monitor_error"] = f"{type(error).__name__}: {error}"
                            process.kill()
                            break
                        time.sleep(0.05)
                    record["exit_code"] = process.wait()
        except subprocess.TimeoutExpired:
            record["timed_out"] = True
    record["elapsed_seconds"] = time.monotonic() - started
    # Preserve the observed process outcome before any evidence assertion runs.
    log.with_suffix(".process.json").write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8")
    return record


def native(args, output, watchdog, runtime=None, label=None, availability_server=None):
    changes = getattr(args, "session_changes", None)
    recovery = getattr(args, "session_recovery", None)
    runtime = runtime or Path(tempfile.mkdtemp(prefix="native-", dir=output))
    runtime.mkdir(parents=True, exist_ok=True)
    development = runtime / "development"
    development.mkdir(exist_ok=True)
    manifest = ROOT / "development/root-manifest.json"
    shutil.copyfile(manifest, development / manifest.name)
    for entry in json.loads(manifest.read_text(encoding="utf-8"))["roots"].values():
        (development / entry["source"]).mkdir(parents=True, exist_ok=True)
    (development / "logical-roots/dev-workspace/acceptance").mkdir(parents=True, exist_ok=True)
    test_image = Path("development/logical-roots/dev-source/test_input.tga")
    shutil.copyfile(ROOT / test_image, runtime / test_image)
    shutil.copyfile(ROOT / "development/bootstrap/modules.json", runtime / "modules.json")
    if args.suite == "device-native" and args.availability_order:
        inventory = read_json(runtime / "modules.json")
        executive = next(module for module in inventory["modules"] if module["role"] == "executive")
        executive.update(id="executive.input-fixture", file="package:/bin/MorphicInputExecutive.${module_extension}")
        inventory["defaults"]["executive"] = executive["id"]
        if args.refresh_overlap:
            platform = next(module for module in inventory["modules"] if module["role"] == "platform")
            platform.update(id="platform.input-fixture", file="package:/bin/MorphicInputPlatform.${module_extension}")
            inventory["defaults"]["platform"] = platform["id"]
        (runtime / "modules.json").write_text(json.dumps(inventory, indent=2) + "\n", encoding="utf-8")
    config = runtime / "bootstrap.cfg"
    config.write_text(f"module-inventory=modules.json\nhost-workers={args.workers}\nlog-tag=vulkan-bootstrap\n"
                      "log-directory=development/logical-roots/test-logs\n", encoding="utf-8")
    environment = os.environ.copy()
    for name in ("MORPHIC_VULKAN_BOOTSTRAP_TEST", "MORPHIC_VULKAN_AUDIT_TEST", "MORPHIC_VULKAN_DEVICE_TEST", "MORPHIC_VULKAN_DEVICE_SELECTION",
                 "MORPHIC_VULKAN_DEVICE_UUID", "MORPHIC_VULKAN_PIPELINE_TEST", "MORPHIC_VULKAN_COMPUTE_TEST"):
        environment.pop(name, None)
    selector = f"{args.profile}-{args.validation}"
    environment["MORPHIC_VULKAN_BOOTSTRAP_TEST"] = selector
    if args.suite in ("pipeline-native", "session-native"):
        environment["MORPHIC_VULKAN_DEVICE_TEST"] = "presentation" if args.profile == "presentation" else "graphics"
        environment["MORPHIC_VULKAN_DEVICE_SELECTION"] = args.device_selection or "automatic"
        if args.device_uuid:
            environment["MORPHIC_VULKAN_DEVICE_UUID"] = args.device_uuid
        environment["MORPHIC_VULKAN_PIPELINE_TEST"] = "triangle-present" if args.suite == "session-native" else "triangle"
        if changes:
            environment["MORPHIC_VULKAN_PIPELINE_TEST"] = "triangle-" + (recovery or "changes")
        shutil.copyfile(args.pipeline_sources, runtime / "stage1b2-triangle.bundle")
    if args.suite == "compute-native":
        environment["MORPHIC_VULKAN_DEVICE_TEST"] = "compute"
        environment["MORPHIC_VULKAN_COMPUTE_TEST"] = "compute-u32"
        environment["MORPHIC_VULKAN_DEVICE_SELECTION"] = args.device_selection or "automatic"
        if args.device_uuid:
            environment["MORPHIC_VULKAN_DEVICE_UUID"] = args.device_uuid
        shutil.copyfile(args.pipeline_sources, runtime / "stage1c1-compute.bundle")
    configuration = None
    if args.suite in ("session-native", "compute-native") and args.validation != "off":
        if sys.platform == "linux":
            import linux_validation
            try:
                configuration = linux_validation.configure(environment, runtime, args, read_json)
            except (OSError, ValueError, TypeError, KeyError, subprocess.SubprocessError) as error:
                message = f"Linux validation or device preflight failed: {error}"
                console = runtime / "preflight.log"
                console.write_text(message + "\n", encoding="utf-8")
                print(message)
                return [dict(passed=False, exit_code=None, timed_out=isinstance(error, subprocess.TimeoutExpired),
                             console=str(console), preflight_error=message, cwd=str(runtime))]
        else:
            session_runner.configure(environment, runtime, args)
    if args.suite == "audit-native":
        environment["MORPHIC_VULKAN_AUDIT_TEST"] = getattr(args, "audit_selector", None) or ("stop-cancel" if args.shutdown == "cancelled-refresh" else
            ("capture" if args.shutdown == "none" else "stop-" + args.shutdown))
    if args.suite == "device-native":
        environment["MORPHIC_VULKAN_DEVICE_TEST"] = args.device_scenario + ("-observed" if args.availability_order and not args.refresh_overlap else "")
        environment["MORPHIC_VULKAN_DEVICE_SELECTION"] = args.device_selection or "automatic"
        if args.device_uuid:
            environment["MORPHIC_VULKAN_DEVICE_UUID"] = args.device_uuid
        if args.availability_order:
            environment.update(MORPHIC_INPUT_CASE="availability-" + ("overlap" if args.refresh_overlap else args.availability_order), MORPHIC_INPUT_SOURCE="ordinary",
                               MORPHIC_INPUT_RETIRE_ORDER=args.retire_order)
    before_logs = set((development / "logical-roots/test-logs").glob("morphic_debug*.log"))
    actions = []
    focus = []
    inputs = [] if args.suite == "device-native" and args.refresh_overlap else None
    on_poll = device_runner.close_monitor(runtime, actions, bool(args.availability_order), availability_server, focus, inputs) if (
        args.suite == "device-native" and args.device_scenario.endswith("-close")) else None
    if args.suite == "session-native":
        if sys.platform == "linux":
            import linux_session
            observations = {}
            on_poll = linux_session.observe_window(runtime, environment["DISPLAY"], read_json, observations)
            if changes:
                import linux_interactive
                on_poll = linux_interactive.monitor(runtime, environment["DISPLAY"], read_json, observations,
                                                    actions, changes, on_poll, recovery)
        else:
            on_poll = session_runner.observe_window(runtime)
    record = run([args.host.resolve(), config], runtime, runtime / ((label + "-console.log") if label else "console.log"), environment, watchdog, on_poll)
    if on_poll:
        record["window_actions"] = actions
        if sys.platform == "linux" and args.suite == "session-native":
            record["display"] = environment["DISPLAY"]
            record["session_windows"] = observations
            if changes:
                record["session_changes"] = changes
                if recovery:
                    record["session_recovery"] = recovery
        if availability_server is not None:
            record["isolated_focus"] = focus
        if inputs is not None:
            record["isolated_input"] = inputs
    record["selection"] = selector
    record["fixture_controls"] = {key: value for key, value in environment.items() if key.startswith("MORPHIC_VULKAN_")}
    logs = sorted(set((development / "logical-roots/test-logs").glob("morphic_debug*.log")) - before_logs)
    events = []
    for log in logs:
        for line in log.read_text(encoding="utf-8", errors="replace").splitlines():
            match = re.match(r"^\[(\d+)\]", line)
            if match:
                events.append((int(match[1]), line))
            elif configuration is not None:
                record["malformed_log"] = str(log)
    events.sort()
    if configuration is not None:
        # Normal and direct logs share one incident sequence starting at 1.
        for expected, (actual, _) in enumerate(events, 1):
            if actual != expected:
                record["incident_error"] = f"expected Host incident {expected}, found {actual}"
                break
    ordered = "\n".join(line for _, line in events)
    ordered_path = runtime / ((label + "-ordered.log") if label else "ordered.log")
    ordered_path.write_text(ordered + "\n", encoding="utf-8")
    record["ordered_log"] = str(ordered_path)
    record["logs"] = [str(log) for log in logs]
    checks = [r"Vulkan loader requested .+ resolved \S+", r"Vulkan API loader \d+ ceiling \d+ requested \d+",
              r"Vulkan created instance API \d+ validation (\S+) validate_sync (\d+) owner (\d+)",
              r"Vulkan published grant token (\d+) generation (\d+) grant ([1-9]\d*)",
              r"Vulkan returned protected vkEnumeratePhysicalDevices result 0",
              r"Vulkan published return token (\d+) generation (\d+) grant (\d+)",
              r"Vulkan consumed return token (\d+) generation (\d+) grant (\d+)",
              r"Vulkan destroyed instance owner (\d+)", r"Vulkan diagnostics total \d+ errors 0 dropped 0 truncated 0",
              r"Vulkan unloaded \S+ owner (\d+)", r"Rendering worker destroyed instance",
              r"Host: Module rendering service thread joined"]
    matches = [re.search(pattern, ordered) for pattern in checks]
    if args.suite == "audit-native":
        checks[4] = r"Vulkan audit returned vkGetPhysicalDeviceProperties2"
        matches[4] = re.search(checks[4], ordered)
    if args.suite in ("device-native", "pipeline-native", "session-native", "compute-native"):
        checks[4] = r"Vulkan device protected dispatch instance \d+ device \d+ resolved (true|1) purposes \d+"
        matches[4] = re.search(checks[4], ordered)
    if args.suite == "device-native" and args.device_scenario == "presentation-unavailable":
        checks[4] = r"Vulkan device fixture unavailable verified (?:true|1) Platform status 2 native 0"
        matches[4] = re.search(checks[4], ordered)
    record["missing"] = [pattern for pattern, match in zip(checks, matches) if match is None]
    record["passed"] = False
    if not record["missing"]:
        # Peer log publication and consumption may race after a real FIFO write.
        identities = matches[3].groups() == matches[5].groups() == matches[6].groups()
        owner = matches[2][3] == matches[7][1] == matches[9][1]
        order = (matches[2].start() < matches[4].start() < matches[6].start() < matches[7].start() <
                 matches[9].start() < matches[10].start())
        validation = "off" if args.validation == "off" else "VK_LAYER_KHRONOS_validation"
        settings = matches[2][1] == validation and matches[2][2] == str(int(args.validation == "synchronisation"))
        enabled = set(re.findall(r"Vulkan enabled extension (\S+)", ordered))
        record["enabled_extensions"] = sorted(enabled)
        endpoints = re.findall(r"Rendering worker started instance (\d+) endpoint (\d+) native (\d+)", ordered)
        prepared = list(re.finditer(r"Rendering worker prepared endpoint (\d+) token \d+ aggregate \d+ status 0", ordered))
        stopped = list(re.finditer(r"Rendering worker stop endpoint (\d+) token \d+ preparation \d+", ordered))
        pair = len(endpoints) == len(prepared) == len(stopped) == 2
        if pair:
            ids = {endpoint for _, endpoint, _ in endpoints}
            pair = (len(ids) == 2 and ids == {m[1] for m in prepared} == {m[1] for m in stopped}
                    and max(m.start() for m in prepared) < min(m.start() for m in stopped))
            for instance, endpoint, native_id in endpoints:
                destroyed = re.search(rf"Rendering worker destroyed instance {instance} endpoint {endpoint} native {native_id} outstanding 0", ordered)
                joined = re.search(rf"Host: Module rendering service thread joined, endpoint {endpoint}\b", ordered)
                pair &= bool(destroyed and joined and destroyed.start() < joined.start())
                for action in ("published", "consumed"):
                    pair &= len(re.findall(rf"Rendering worker {action} RequestsClosed endpoint {endpoint} token \d+", ordered)) == 1
        record["prepared_pair_and_joined"] = pair
        advertised = set(re.findall(r"Vulkan extension source \S+ name (\S+) revision", ordered))
        profile = native_profile(args.profile, args.validation, advertised, enabled)
        record["profile_verified"] = profile
        record["passed"] = bool(record["exit_code"] == 0 and identities and owner and order and settings and profile and pair)
    if args.suite == "audit-native" and args.shutdown != "none":
        stage = {"query": 1, "platform": 2, "schema": 3, "cancelled-refresh": 4}[args.shutdown]
        held = re.search(rf"Vulkan audit shutdown fixture stage {stage} pending phase (\d+) capture (\d+)", ordered)
        settled = re.search(rf"Vulkan audit terminal capture {held[2]} outcome 2 published 0 cleanup 1", ordered) if held else None
        record["shutdown_stage"] = args.shutdown
        record["native_operations_controlled_scheduling"] = True
        record["passed"] &= bool(held and settled and held.start() < settled.start())
        if held and settled:
            record["passed"] &= all(settled.start() < event.start() for event in prepared)
        if args.shutdown == "platform":
            baseline = re.search(r"Vulkan audit shutdown baseline capture (\d+) provider (\d+) capture (\d+) revision (\d+)", ordered)
            grant = re.search(rf"Vulkan audit Platform grant capture {held[2]} acquisition (\d+) provider (\d+) capture (\d+) revision (\d+)", ordered) if held else None
            record["refresh_after_current"] = bool(baseline and grant and held and baseline.start() < held.start() and
                baseline[2] == grant[2] and int(grant[3]) > int(baseline[3]) and int(grant[4]) > int(baseline[4]))
            released = re.search(rf"Vulkan audit released acquisition {grant[1]} capture {held[2]} source 1", ordered) if grant else None
            record["passed"] &= record["refresh_after_current"] and bool(released and settled and released.start() < settled.start())
        if args.shutdown == "cancelled-refresh":
            baseline = re.search(r"Vulkan audit shutdown baseline capture (\d+) provider (\d+) capture (\d+) revision (\d+)", ordered)
            cancel = re.search(r"Vulkan audit cancelled-refresh fixture capture (\d+) awake ns (\d+)", ordered)
            terminal = re.search(rf"Vulkan audit refresh terminal capture {held[2]} route (\d+) request (\d+) status 10", ordered) if held else None
            busy = list(re.finditer(rf"Vulkan audit close capture {held[2]} route (\d+) request (\d+) status busy", ordered)) if held else []
            closed = re.search(rf"Vulkan audit close capture {held[2]} route (\d+) request (\d+) status (0|8)\b", ordered) if held else None
            native = re.search(rf"Platform report instance {baseline[2]} capture {int(baseline[3]) + 1} native begin (\d+) end (\d+) calls (\d+)", ordered) if baseline else None
            master = list(re.finditer(rf"Platform report instance {baseline[2]} capture {int(baseline[3]) + 1} (schema status|published revision|failed at stage)\b", ordered)) if baseline else []
            hit = bool(baseline and cancel and terminal and busy and closed and native and master and settled)
            if hit:
                requests = [int(event[2]) for event in busy] + [int(closed[2])]
                hit &= (baseline.start() < cancel.start() < terminal.start() < busy[0].start() < closed.start() < settled.start()
                        and cancel[1] == held[2] and int(native[1]) > 0 and int(native[1]) <= int(cancel[2])
                        and int(native[3]) > 0 and any(event.start() > busy[0].start() for event in master)
                        and all(event[1] == terminal[1] for event in [*busy, closed])
                        and requests == sorted(set(requests)) and requests[0] > int(terminal[2]))
            record["cancelled_refresh_provider_drain"] = bool(hit)
            record["semantic_busy_closes"] = len(busy)
            record["passed"] &= bool(hit)
    elif args.suite == "audit-native":
        samples = []
        headers = []
        modes = getattr(args, "audit_modes", ("current", "refresh", "none"))
        for mode in modes:
            path = runtime / f"vulkan-audit-{mode}.json"
            if not path.is_file():
                record["passed"] = False
                continue
            try:
                header, devices = audit_sample(path, args, set(record.get("enabled_extensions", [])))
                headers.append(header)
                report = path.with_suffix(".bsd")
                samples.append(dict(path=str(path), sha256=hashlib.sha256(path.read_bytes()).hexdigest(), devices=devices,
                                    report_path=str(report), report_sha256=hashlib.sha256(report.read_bytes()).hexdigest()))
            except (KeyError, AssertionError, ValueError, OSError) as error:
                record["passed"] = False
                record.setdefault("sample_failures", []).append(f"{path}: {type(error).__name__}: {error}")
        record["samples"] = samples
        if len(headers) != len(modes):
            record["passed"] = False
        elif len(headers) == 3:
            follow = re.search(r"Vulkan audit Core follow-up generation ([1-9]\d*)", ordered)
            grants = re.findall(r"Vulkan published grant token \d+ generation (\d+) grant", ordered)
            record["core_reused_instance"] = bool(follow and set(grants) == {follow[1]} and
                                                  ordered.count("Vulkan created instance API ") == 1)
            record["passed"] &= record["core_reused_instance"]
            record["passed"] &= headers[2]["capture"] > headers[1]["capture"] > headers[0]["capture"]
            record["passed"] &= headers[1]["platform_revision"] > headers[0]["platform_revision"]
            record["passed"] &= headers[1]["platform_capture"] > headers[0]["platform_capture"]
    if args.suite == "audit-native":
        # Match every received obligation by capture and acquisition, including
        # successful results that arrive after the fixture holds pending work.
        sources = list(re.finditer(r"Vulkan audit Platform grant capture (\d+) acquisition (\d+) provider \d+ capture \d+ revision \d+", ordered))
        schema_grants = list(re.finditer(r"Vulkan audit schema grant capture (\d+) acquisition (\d+) temporary (\d+)", ordered))
        releases = list(re.finditer(r"Vulkan audit released acquisition (\d+) capture (\d+) source ([01])", ordered))
        disposals = list(re.finditer(r"Vulkan audit disposed temporary (\d+) capture (\d+)", ordered))
        expected = {(m[1], m[2], "1"): m.start() for m in sources}
        expected.update({(m[1], m[2], "0"): m.start() for m in schema_grants})
        actual = {(m[2], m[1], m[3]): m.start() for m in releases}
        disposal_events = {(m[2], m[1]): m.start() for m in disposals}
        balanced = (len(expected) == len(sources) + len(schema_grants) == len(releases) == len(actual)
                    and expected.keys() == actual.keys()
                    and all(expected[key] < actual[key] for key in expected)
                    and len(disposals) == len(schema_grants))
        for grant in schema_grants:
            released = actual.get((grant[1], grant[2], "0"))
            disposed = disposal_events.get((grant[1], grant[3]))
            balanced &= released is not None and disposed is not None and released < disposed
        if getattr(args, "standalone_only", False):
            balanced &= not sources and len(schema_grants) == 1
        record["balanced_acquisitions"] = bool(balanced)
        record["platform_acquisitions"] = len(sources)
        record["schema_acquisitions"] = len(schema_grants)
        record["passed"] &= bool(balanced)
    if args.suite == "device-native":
        if args.device_scenario == "presentation-unavailable":
            device_runner.unavailable(record, ordered)
        else:
            device_runner.qualify(record, ordered, args.device_scenario, args.device_selection or "automatic")
        if args.availability_order:
            device_runner.qualify_availability(record, ordered, args.availability_order, args.retire_order)
            if args.refresh_overlap:
                device_runner.qualify_overlap(record, ordered, args.workers)
    if configuration is not None:
        record["linux_validation"] = configuration
    if args.suite in ("pipeline-native", "session-native", "compute-native"):
        pipeline_runner.qualify(record, ordered, runtime, args, read_json)
        if args.suite == "session-native":
            session_runner.qualify(record, ordered, runtime, args)
        if args.suite == "compute-native":
            compute_runner.qualify(record, ordered, runtime, args, read_json)
        if args.device_uuid:
            record["requested_uuid_verified"] = workload_uuid(ordered, args.device_uuid, recovery)
            record["passed"] &= record["requested_uuid_verified"]
    if configuration is not None:
        linux_validation.qualify(record, ordered, runtime, args)
        if args.suite == "session-native":
            try:
                linux_session.verify_session(record, ordered, runtime, read_json)
                record["session_checks"]["verified_session"] = True
            except (OSError, ValueError, TypeError, KeyError) as error:
                record["session_checks"]["verified_session"] = False
                record["session_error"] = str(error)
                print(f"Linux session failed: {error}")
                record["passed"] = False
    return [record]


def export_budget(args, output, watchdog):
    source = args.input_report.resolve()
    reference = args.reference_json.resolve()
    original = source.read_bytes()
    expected = reference.read_bytes()
    source_hash = hashlib.sha256(original).hexdigest()
    reference_hash = hashlib.sha256(expected).hexdigest()
    binary_hash = hashlib.sha256(args.binary.read_bytes()).hexdigest()
    maximum = 4194304
    records, observed = [], {}
    details = dict(input=str(source), input_sha256=source_hash, input_bytes=len(original),
                   reference=str(reference), reference_sha256=reference_hash, default_ceiling=maximum,
                   provenance=read_json(reference)["instances"]["RenderingAuditHeader"]["rendering_audit"]["declaration"],
                   boundary_convention="Minimum successful complete-operation ceiling; not an internal consumed/remaining counter.")
    directory = Path(tempfile.mkdtemp(prefix="budget-", dir=output))
    limits = None

    def trial(ceiling):
        nonlocal limits
        assert source.read_bytes() == original and reference.read_bytes() == expected, "input changed before trial"
        assert hashlib.sha256(args.binary.read_bytes()).hexdigest() == binary_hash, "fixture binary changed"
        stem = f"trial-{len(records):02}-{ceiling}"
        inspection = directory / (stem + ".json")
        log = directory / (stem + ".log")
        record = run([args.binary.resolve(), "audit-export-budget", source, str(ceiling), inspection], ROOT, log, None, watchdog)
        record.update(ceiling=ceiling, passed=False, input_sha256=source_hash)
        records.append(record)
        text = log.read_text(encoding="utf-8", errors="strict")
        bound = re.search(r"^AuditExportLimits (\d+) (\d+) (\d+) (\d+) (\d+) (\d+)$", text, re.M)
        result = re.search(r"^AuditExportBudget ceiling (\d+) success ([01]) work_limit ([01]) reason (\d+) limit (\d+) "
                           r"requested (\d+) allowed (\d+) published_bytes (\d+) unpublished ([01])$", text, re.M)
        assert not record["timed_out"] and record["exit_code"] in (0, 2) and bound and result, "invalid or incomplete trial"
        current_limits = tuple(map(int, bound.groups()))
        if limits is None:
            limits = current_limits
            details["other_limits"] = dict(zip(("inspected_source_bytes", "owned_bytes", "result_bytes",
                                               "document_nodes", "records", "depth"), limits))
        assert current_limits == limits == (67108864, 67108864, 16777216, 262144, 262144, 256), "limits changed"
        values = list(map(int, result.groups()))
        assert values[0] == ceiling and "AuditExportCleanup current 0 live 0" in text, "identity or cleanup failure"
        succeeded = bool(values[1])
        record.update(export_succeeded=succeeded, work_limit=bool(values[2]), reason=values[3], limit=values[4],
                      requested=values[5], allowed=values[6], published_bytes=values[7], unpublished=bool(values[8]), cleanup=True)
        assert succeeded == (record["exit_code"] == 0), "exit/result mismatch"
        if succeeded:
            actual = inspection.read_bytes()
            assert actual == expected and values[7] > 0 and not values[8], "complete production output differs"
            record.update(output=str(inspection), output_sha256=hashlib.sha256(actual).hexdigest())
        else:
            assert values[2] and values[5] > ceiling == values[6] and values[7] == 0 and values[8], "not clean work-limit rejection"
            assert not inspection.exists(), "failed trial published output"
        assert source.read_bytes() == original and reference.read_bytes() == expected, "input changed after trial"
        record["post_input_sha256"] = hashlib.sha256(source.read_bytes()).hexdigest()
        for previous, accepted in observed.items():
            assert not ((succeeded and not accepted and previous >= ceiling) or
                        (not succeeded and accepted and previous <= ceiling)), "nonmonotonic budget outcomes"
        observed[ceiling] = succeeded
        record["passed"] = True
        return succeeded

    try:
        assert trial(maximum), "normal default-budget export failed"
        assert not trial(0), "zero-budget operation unexpectedly succeeded"
        for ceiling in (maximum >> 3, maximum >> 2, maximum >> 1, (maximum >> 2) * 3, (maximum >> 3) * 7):
            trial(ceiling)
        lower = max(n for n, success in observed.items() if not success)
        upper = min(n for n, success in observed.items() if success)
        while upper - lower > 1:
            middle = lower + ((upper - lower) >> 1)
            if trial(middle):
                upper = middle
            else:
                lower = middle
        # Repeat the boundary in fresh processes, including reverse outcome order.
        assert trial(upper) and not trial(lower)
        if upper < maximum:
            assert trial(upper + 1)
        details.update(minimum_successful_ceiling=upper, adjacent_failed_ceiling=lower,
                       empirical_budget_margin=maximum - upper, observed_monotonic=True)
    except (AssertionError, ValueError, OSError) as error:
        details["failure"] = str(error)
        if records:
            records[-1]["passed"] = False
        else:
            records.append(dict(command=[], console=str(directory), exit_code=None, timed_out=False, passed=False))
    return records, details


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--suite", choices=("bootstrap-controlled", "bootstrap-lifetime", "bootstrap-native", "audit-controlled", "audit-native", "audit-budget",
                                           "device-controlled", "device-native", "pipeline-controlled", "pipeline-native",
                                           "session-controlled", "session-native", "compute-native"), required=True)
    binary = parser.add_mutually_exclusive_group(required=True)
    binary.add_argument("--binary", type=Path)
    binary.add_argument("--host", type=Path)
    parser.add_argument("--profile", choices=("core", "presentation"), default="core")
    parser.add_argument("--validation", choices=("off", "required", "synchronisation"), default="off")
    parser.add_argument("--workers", type=int, choices=(1, 2), default=1)
    parser.add_argument("--standalone-only", action="store_true", help="Run audit-native without requesting Platform data")
    parser.add_argument("--shutdown", choices=("none", "query", "platform", "schema", "cancelled-refresh"), default="none")
    parser.add_argument("--controlled-server", choices=("Xephyr", "Xvfb"), default="Xvfb")
    parser.add_argument("--case", help="Run one named controlled case")
    parser.add_argument("--device-scenario", choices=device_runner.SCENARIOS)
    parser.add_argument("--validation-layer", type=Path, help="Exact installed validation-layer manifest for session or compute qualification")
    parser.add_argument("--pipeline-sources", type=Path, help="Current regenerated fixed pipeline source bundle")
    parser.add_argument("--device-selection", choices=("automatic", "current", "uuid"),
                        help="After automatic setup, optionally verify explicit current/UUID reuse of the discovered GPU")
    parser.add_argument("--device-uuid", help="32 hex digits for explicit UUID selection from the first setup; requires --device-selection uuid")
    parser.add_argument("--refresh-overlap", action="store_true", help="Exercise ordered input and Vulkan recreation during a live Platform refresh")
    parser.add_argument("--availability-server", choices=("Xephyr", "Xvfb"), help="Run availability on a new authenticated disposable server and focus only its verified fixture")
    parser.add_argument("--availability-order", choices=("before", "after"))
    parser.add_argument("--retire-order", choices=("input-first", "graphics-first"), default="input-first")
    parser.add_argument("--baseline-previous", type=Path, help="Exact valid 1,025-mode previous report for a bounds replay")
    parser.add_argument("--baseline-current", type=Path, help="Exact valid 1,025-mode current report for a bounds replay")
    parser.add_argument("--allow-linux-native", action="store_true", help="Explicitly opt in to Linux native qualification")
    parser.add_argument("--allow-linux-presentation", action="store_true", help="Allow session-native to present on DISPLAY")
    parser.add_argument("--session-changes", choices=("rehearsal", "timed"),
                        help="Linux interactive presentation with short or seven-second viewing intervals")
    parser.add_argument("--session-recovery", choices=("reopen", "transition"),
                        help="Use WM close and fresh setup or explicit device transition during interactive drawing")
    parser.add_argument("--watchdog", type=int)
    parser.add_argument("--input-report", type=Path, help="Immutable native audit test artifact for audit-budget")
    parser.add_argument("--reference-json", type=Path, help="Corresponding normal production inspection for audit-budget")
    parser.add_argument("--output-directory", type=Path, required=True)
    args = parser.parse_args()
    if args.standalone_only:
        if args.suite != "audit-native" or args.shutdown != "none":
            parser.error("--standalone-only requires audit-native without a shutdown scenario")
        args.audit_selector = "standalone"
        args.audit_modes = ("none",)
    if args.suite in ("compute-native", "session-native") and not __debug__:
        parser.error("Run workload qualification with Python assertions enabled")
    if args.suite == "session-native" and (args.profile != "presentation" or args.validation != "required" or not args.validation_layer):
        parser.error("session-native requires presentation, required validation and an exact --validation-layer manifest")
    if args.suite == "compute-native" and args.validation != "off" and not args.validation_layer:
        parser.error("validated compute-native requires an exact --validation-layer manifest")
    replay = bool(args.case and args.case.startswith("baseline-bounds-loaded-"))
    if replay != bool(args.baseline_previous and args.baseline_current) or (not replay and (args.baseline_previous or args.baseline_current)):
        parser.error("bounds replay requires both --baseline-previous and --baseline-current; these apply only to a loaded bounds case")
    real = args.suite in ("bootstrap-native", "audit-native", "device-native", "pipeline-native", "session-native", "compute-native")
    if (args.suite in ("pipeline-native", "session-native", "compute-native")) != bool(args.pipeline_sources):
        parser.error("--pipeline-sources is required for pipeline-native, session-native and compute-native only")
    if args.suite in ("pipeline-native", "session-native", "compute-native") and args.watchdog is None:
        parser.error("pipeline-native, session-native and compute-native require an explicit --watchdog runner budget")
    if (args.suite == "device-native") != bool(args.device_scenario):
        parser.error("--device-scenario is required only for device-native")
    if args.suite == "device-native" and args.watchdog is None:
        parser.error("device-native requires an explicit --watchdog runner budget")
    if args.device_selection and args.suite not in ("device-native", "pipeline-native", "session-native", "compute-native"):
        parser.error("--device-selection applies only to device-native or pipeline-native")
    if args.device_uuid and (args.suite not in ("device-native", "pipeline-native", "session-native", "compute-native") or args.device_selection != "uuid" or
                            not re.fullmatch(r"[0-9a-fA-F]{32}", args.device_uuid) or not int(args.device_uuid, 16)):
        parser.error("--device-uuid requires a device/pipeline native suite, --device-selection uuid, and a nonzero 32-digit hex UUID")
    if args.device_scenario == "presentation-unavailable" and (sys.platform != "linux" or
            os.environ.get("DISPLAY", "") not in ("", "invalid-display") or args.device_selection or args.device_uuid):
        parser.error("presentation-unavailable requires Linux, automatic selection and unset DISPLAY or DISPLAY=invalid-display")
    if args.refresh_overlap and (args.validation != "required" or not args.availability_server or args.availability_order != "before" or args.retire_order != "input-first"):
        parser.error("--refresh-overlap requires --validation required, --availability-server, --availability-order before and --retire-order input-first")
    if args.availability_server and (sys.platform != "linux" or not args.availability_order):
        parser.error("--availability-server requires Linux and --availability-order")
    if args.availability_order and (args.suite != "device-native" or args.device_scenario != "presentation-close"):
        parser.error("--availability-order requires device-native presentation-close")
    if args.suite == "device-native" and "presentation" in args.device_scenario and args.profile != "presentation":
        parser.error("presentation device qualification requires --profile presentation")
    if args.suite == "device-controlled" and args.watchdog not in (None, 30):
        parser.error("device-controlled uses the existing 30-second watchdog")
    budget = args.suite == "audit-budget"
    if budget != bool(args.input_report and args.reference_json) or (not budget and (args.input_report or args.reference_json)):
        parser.error("audit-budget requires both --input-report and --reference-json; these options apply only to that suite")
    if budget and args.case:
        parser.error("--case does not apply to audit-budget")
    if real and args.case:
        parser.error("--case applies only to controlled suites")
    if args.session_recovery and not args.session_changes:
        parser.error("--session-recovery requires --session-changes")
    if args.session_changes and (not args.allow_linux_presentation or not args.watchdog or args.watchdog < 60):
        parser.error("--session-changes requires --allow-linux-presentation and a watchdog of at least 60 seconds")
    if args.allow_linux_presentation and (sys.platform != "linux" or args.suite != "session-native"):
        parser.error("--allow-linux-presentation applies only to Linux session-native")
    if real and os.name != "nt":
        if sys.platform != "linux" or not args.allow_linux_native:
            parser.error("Linux native qualification requires --allow-linux-native")
        if args.suite == "session-native":
            if not args.allow_linux_presentation or not os.environ.get("DISPLAY"):
                parser.error("Linux session-native requires --allow-linux-presentation and DISPLAY")
            if not all(shutil.which(tool) for tool in ("xprop", "xwininfo")):
                parser.error("Linux session-native requires xprop and xwininfo to observe the client")
        elif args.profile == "presentation" and args.suite not in ("bootstrap-native", "audit-native", "device-native"):
            parser.error("Linux presentation qualification supports bootstrap, audit, device and session qualification only")
        if args.suite in ("compute-native", "session-native") and args.validation != "off" and not args.device_uuid:
            parser.error("Validated Linux workloads require --device-selection uuid and --device-uuid")
    if real != bool(args.host) or (args.watchdog is not None and args.watchdog < 1):
        parser.error("native requires --host, controlled and lifetime require --binary, and watchdog must be positive")
    output = args.output_directory.resolve()
    output.mkdir(parents=True, exist_ok=True)
    watchdog = args.watchdog or (120 if real else 30)
    extra = {}
    controlled_environment = None
    if replay:
        controlled_environment = os.environ.copy()
        inputs = output / "replay-inputs"
        inputs.mkdir(exist_ok=False)
        extra["fixture_inputs"] = []
        for role, original in (("previous", args.baseline_previous), ("current", args.baseline_current)):
            original = original.resolve()
            copied = inputs / (role + ".bsd")
            shutil.copyfile(original, copied)
            value = hashlib.sha256(original.read_bytes()).hexdigest()
            assert hashlib.sha256(copied.read_bytes()).hexdigest() == value
            extra["fixture_inputs"].append(dict(role=role, producer_artifact=str(original), owned_input=str(copied), sha256_before=value))
            controlled_environment["MORPHIC_BASELINE_" + role.upper() + "_INPUT"] = str(copied)
    if args.availability_server:
        from run_xcb import isolated
        from unittest.mock import patch
        env = os.environ.copy()
        with isolated(args.availability_server, env, output) as server:
            if env["DISPLAY"] in (":0", os.environ.get("DISPLAY")):
                raise RuntimeError("refusing a desktop display for availability focus")
            with patch.dict(os.environ, DISPLAY=env["DISPLAY"], XAUTHORITY=env["XAUTHORITY"]):
                records = native(args, output, watchdog, availability_server=server)
    elif real:
        records = native(args, output, watchdog)
    elif budget:
        records, extra["budget"] = export_budget(args, output, watchdog)
    else:
        records = []
        audit = args.suite == "audit-controlled"
        if audit:
            log = output / "field-inventory.log"
            inventory = run([sys.executable, "-B", ROOT / "tests/vulkan_audit/field_inventory.py", output / "field-inventory.json"],
                            ROOT, log, None, watchdog)
            inventory["passed"] = inventory["exit_code"] == 0 and "216 pinned members, 8 deliberate mismatches rejected" in log.read_text(encoding="utf-8")
            records.append(inventory)
            if not args.case or args.case.startswith(("baseline-", "association-")):
                log = output / "baseline-field-inventory.log"
                inventory = run([sys.executable, "-B", ROOT / "tests/vulkan_audit/baseline_inventory.py", output / "baseline-field-inventory.json"],
                                ROOT, log, None, watchdog)
                inventory["passed"] = inventory["exit_code"] == 0 and "575 classified fields, 10 deliberate mismatches rejected" in log.read_text(encoding="utf-8")
                records.append(inventory)
        cases = ("query", "authoring", "ownership", "status", "selection", "section", "modes", "composition", "admission", "close", "baseline-cpu", "baseline-owner", "baseline-load", "baseline-reload", "baseline-alloc-load", "baseline-alloc-compare", "baseline-counters", "baseline-state", "baseline-files", "baseline-devices", *(f"baseline-disposal-{i}" for i in range(9)), *(f"baseline-required-{i}" for i in range(10)), *(f"baseline-mask-{i}" for i in range(4)), *(f"baseline-provenance-{i}" for i in range(6)), *(f"baseline-retained-{i}" for i in range(7)), *(f"baseline-global-{i}" for i in range(6)), *(f"baseline-usability-{i}" for i in range(2)), *(f"baseline-gpu-{i}" for i in range(3)), *(f"baseline-bounds-{i}" for i in range(7)), *(f"baseline-bounds-loaded-{i}" for i in range(7)), *(f"baseline-owner-case-{i}" for i in range(9)), *(f"association-{i}" for i in range(9)), *(f"baseline-randr-{i}" for i in range(6)), *(f"baseline-platform-{i}" for i in range(4)), *(f"baseline-changes-{i}" for i in range(5)), *(f"baseline-invalid-{i}" for i in range(4)), *(f"baseline-boundary-{i}" for i in range(16)), *(f"prepare-{i}" for i in range(24))) if audit else (LIFETIME if args.suite == "bootstrap-lifetime" else ("bootstrap", *LIFETIME))
        if audit and args.case == "profiles":
            cases = ("profiles",)
        if not replay:
            cases = tuple(case for case in cases if not case.startswith("baseline-bounds-loaded-"))
        if args.suite == "device-controlled":
            cases = device_runner.CONTROLLED
        pipeline = args.suite == "pipeline-controlled"
        if pipeline:
            cases = pipeline_runner.CONTROLLED
        session = args.suite == "session-controlled"
        if session:
            cases = session_runner.CONTROLLED
        if args.case:
            if args.case not in cases:
                parser.error("unknown controlled case: " + args.case)
            cases = (args.case,)
        fixture_profiles = {"association-1": "randr", "association-4": "windows"}
        for case in cases:
            log = output / (case + ".log")
            device = args.suite == "device-controlled"
            platform = device and case.startswith(("platform-", "input-"))
            options = ["--" + case] if platform else ["--vulkan-audit" if (audit or device or pipeline or session) else "--vulkan-bootstrap", case]
            options.extend([f"--output-directory={output}", "--log-tag=vulkan-bootstrap"])
            if case == "pipeline-peer-no-compiler":
                # Keep the normal working directory but omit the executable-adjacent DXC deployment.
                with tempfile.TemporaryDirectory(dir=output) as directory:
                    isolated = shutil.copy2(args.binary.resolve(), directory)
                    record = run([isolated, *options], ROOT, log, controlled_environment, watchdog)
            elif sys.platform == "linux" and (device or session) and case.startswith(
                    ("platform-window", "platform-device-", "session-window-", "pipeline-window-", "compute-session-window")):
                from run_xcb import isolated
                environment = os.environ.copy()
                with isolated(args.controlled_server, environment, output):
                    environment["MORPHIC_TEST_XCB_DISPLAY"] = environment["DISPLAY"]
                    record = run([args.binary.resolve(), *options], ROOT, log, environment, watchdog)
            else:
                record = run([args.binary.resolve(), *options], ROOT, log, controlled_environment, watchdog)
            if pipeline or session:
                pipeline_runner.qualify_controlled(case, record, log)
                records.append(record)
                continue
            title = {"platform-window": "PlatformWindow", "platform-device-window": "PlatformDeviceWindow",
                     "platform-device-window-loss": "PlatformDeviceWindow", "platform-availability-input": "PlatformAvailabilityInput",
                     "input-availability-admission": "InputAvailabilityAdmission"}.get(case,
                "PlatformDeviceWindow" if case.startswith("platform-device-reuse-") else ("VulkanAudit" if (audit or device) else "VulkanBootstrap"))
            record["passed"] = record["exit_code"] == 0 and bool(re.search(
                rf"^{title}: [1-9]\d* passed, 0 failed$", log.read_text(encoding="utf-8", errors="replace"), re.M))
            if audit and case in fixture_profiles:
                profile = fixture_profiles[case]
                fixture = output / f"association-{profile}.vulkan-bootstrap.p{record['pid']}.bsd"
                if not fixture.is_file() or not fixture.stat().st_size:
                    record["passed"] = False
                    record["missing_fixture"] = str(fixture)
                    print(f"Missing combined audit fixture {fixture}")
                else:
                    digest = hashlib.sha256(fixture.read_bytes()).hexdigest()
                    record["combined_fixture"] = dict(profile=profile, path=str(fixture), sha256=digest)
                    print(f"Combined audit {profile} SHA-256 {digest} {fixture.name}")
            records.append(record)
    if replay:
        for item in extra["fixture_inputs"]:
            item["sha256_after"] = hashlib.sha256(Path(item["owned_input"]).read_bytes()).hexdigest()
            item["producer_sha256_after"] = hashlib.sha256(Path(item["producer_artifact"]).read_bytes()).hexdigest()
            item["unchanged"] = item["sha256_before"] == item["sha256_after"] == item["producer_sha256_after"]
            if not item["unchanged"]:
                records[-1]["passed"] = False
    produced = {str(path): hashlib.sha256(path.read_bytes()).hexdigest() for path in sorted(output.rglob("baseline-bounds-*.bsd"))}
    if produced:
        extra["fixture_outputs"] = produced
    executable = (args.host or args.binary).resolve()
    identities = {str(executable): hashlib.sha256(executable.read_bytes()).hexdigest()}
    if real:
        for name in ("MorphicRendering", "MorphicPlatform", "MorphicExecutive", "MorphicAudio"):
            module = executable.with_name(name + (".dll" if os.name == "nt" else ".so"))
            identities[str(module)] = hashlib.sha256(module.read_bytes()).hexdigest()
        if args.availability_order:
            module = executable.with_name("MorphicInputExecutive" + (".dll" if os.name == "nt" else ".so"))
            identities[str(module)] = hashlib.sha256(module.read_bytes()).hexdigest()
        if args.refresh_overlap:
            module = executable.with_name("MorphicInputPlatform.so")
            identities[str(module)] = hashlib.sha256(module.read_bytes()).hexdigest()
    (output / "results.json").write_text(json.dumps(dict(binaries=identities, processes=records, **extra), indent=2) + "\n", encoding="utf-8")
    for record in records:
        print(f"{'PASS' if record['passed'] else 'FAIL'} exit={record['exit_code']} timeout={record['timed_out']} {record['console']}")
    return 0 if all(record["passed"] for record in records) else 1


if __name__ == "__main__":
    sys.exit(main())
