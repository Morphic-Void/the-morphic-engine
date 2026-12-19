# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)
"""Installed Linux validation and device evidence for the two LP09 workloads."""

import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from host_pump.run_tests import verify_worker_count


LAYER = "VK_LAYER_KHRONOS_validation"
LIBRARY = "libVkLayer_khronos_validation.so"
SYNC = "VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION"
SETTINGS = (
    f"khronos_validation.enables = {SYNC}_EXT\n"
    "khronos_validation.sync_queue_submit = true\n"
    "khronos_validation.report_flags = info,warn,error,perf\n"
    "khronos_validation.debug_action = VK_DBG_LAYER_ACTION_LOG_MSG\n"
    "khronos_validation.log_filename = validation.log\n"
)


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def version(value):
    major, minor, patch = map(int, value.split("."))
    return (major << 22) | (minor << 12) | patch


def check_defaults(settings):
    # The 1.3.275 status reports exceptions to the defaults. In particular
    # sync_queue_submit is on with sync validation unless explicitly disabled.
    required = {"validate_core", "object_lifetime", "thread_safety", "stateless_param",
                "check_object_in_use", "sync_queue_submit"}

    def visit(items):
        for item in items:
            if item["key"] in required:
                yield item["key"], item["default"]
            yield from visit(item.get("settings", []))

    values = list(visit(settings))
    require(len(values) == len(required) and set(dict(values)) == required and all(value is True for _, value in values),
            "unknown validation defaults")
    return dict(values)


def installed_library(manifest, name, environment):
    if "/" in name:
        return (manifest.parent / name).resolve(strict=True)
    # A bare soname is a dynamic loader lookup, not relative to the JSON file.
    cache = subprocess.check_output(["ldconfig", "-p"], env=environment, text=True, timeout=10)
    paths = {Path(path).resolve(strict=True) for path in re.findall(
        rf"^\s*{re.escape(name)} \(libc6,x86-64\) => (.+)$", cache, re.MULTILINE)}
    require(len(paths) == 1, f"expected one installed x86-64 {name}, found {paths}")
    return paths.pop()


def inventory(text, uuid):
    matches = []
    for section in re.split(r"^GPU\d+:$", text, flags=re.MULTILINE)[1:]:
        fields = re.findall(r"^[ \t]+(\w+)[ \t]+=[ \t]+(.+)$", section, re.MULTILINE)
        row = dict(fields)
        require(len(row) == len(fields), "duplicate vulkaninfo field")
        if row["deviceUUID"].replace("-", "").lower() == uuid:
            matches.append(row)
    require(len(matches) == 1, f"expected one independently enumerated device with UUID {uuid}")
    gpu = matches[0]
    require((gpu["vendorID"], gpu["deviceID"], gpu["deviceType"], gpu["driverID"], gpu["driverName"]) ==
            ("0x1002", "0x7480", "PHYSICAL_DEVICE_TYPE_DISCRETE_GPU", "DRIVER_ID_MESA_RADV", "radv")
            and gpu["deviceName"] == "AMD Radeon RX 7600 (RADV NAVI33)"
            and re.fullmatch(r"\d+\.\d+\.\d+", gpu["driverVersion"])
            and gpu["driverInfo"].startswith("Mesa " + gpu["driverVersion"]),
            "expected the RX 7600 on RADV")
    return gpu


def configure(environment, runtime, args, read_json):
    manifest = args.validation_layer.resolve(strict=True)
    layer = read_json(manifest)["layer"]
    require(layer["name"] == LAYER and layer["api_version"] == "1.3.275" and layer["implementation_version"] == "1",
            "unrecognised Linux validation layer or status version")
    removed = []
    for key in list(environment):
        if key.startswith(("VK_", "VULKAN_", "VVL_", "LD_", "RADV_", "AMD_VULKAN_", "MESA_VK_")):
            removed.append(key)
            del environment[key]
    # Use the system driver inventory independently of Host selection and WSI.
    probe = environment.copy()
    for key in ("DISPLAY", "WAYLAND_DISPLAY"):
        probe.pop(key, None)
        if args.suite == "compute-native":
            environment.pop(key, None)
    library = installed_library(manifest, layer["library_path"], probe)
    require(library.name == LIBRARY, f"unexpected validation library {library}")
    command = ["vulkaninfo", "--summary"]
    summary = runtime / "vulkaninfo.txt"
    with summary.open("w") as output, (runtime / "vulkaninfo-stderr.log").open("w") as errors:
        subprocess.run(command, cwd=runtime, env=probe, stdout=output, stderr=errors, timeout=30, check=True)
    uuid = args.device_uuid.lower()
    gpu = inventory(summary.read_text(encoding="utf-8"), uuid)

    settings = runtime / "vk_layer_settings.txt"
    settings.write_text(SETTINGS, encoding="utf-8")
    controls = dict(VK_LAYER_SETTINGS_PATH=str(settings), VK_LAYER_PATH=str(manifest.parent),
                    VK_LOADER_DEBUG="layer,error,warn", LD_DEBUG="libs", LD_DEBUG_OUTPUT=str(runtime / "dynamic"))
    environment.update(controls)
    files = manifest, library, settings, summary, args.host.resolve().with_name("libdxcompiler.so")
    configuration = dict(manifest=str(manifest), library=str(library), api=layer["api_version"],
                         implementation=layer["implementation_version"], library_path=layer["library_path"],
                         defaults=check_defaults(layer["features"]["settings"]),
                         uuid=uuid, gpu=gpu, inventory_command=command, process_settings=controls,
                         removed_overrides=sorted(removed), hashes={str(path): digest(path) for path in files})
    (runtime / "validation-configuration.json").write_text(json.dumps(configuration, indent=2) + "\n", encoding="utf-8")
    return configuration


def check_status(text, settings):
    # Accept exactly the informational startup report from 1.3.275. Other
    # messages (including a second, possibly contradictory status) need review.
    report = (
        r"WARNING-CreateInstance-status-message\(INFO / SPEC\): msgNum: 601872502 - Validation Information: "
        r"\[ WARNING-CreateInstance-status-message \] Object 0: handle = (0x[0-9a-fA-F]+), "
        r"type = VK_OBJECT_TYPE_INSTANCE; \| MessageID = 0x23dfd876 \| vkCreateInstance\(\):  Khronos Validation Layer Active:\n"
        rf"    Settings File: Found at {re.escape(str(settings))} specified by environment variable \(VK_LAYER_SETTINGS_PATH\)\.\n"
        rf"    Current Enables: {SYNC}\.\n"
        r"    Current Disables: None\.\n\n"
        r"    Objects: 1\n        \[0\] \1, type: 1, name: NULL\n*"
    )
    require(re.fullmatch(report, text), "missing, conflicting or unexpected validation status or diagnostics")


def loaded_library(dynamic, pid, library):
    calls = re.findall(r"^\s*(\d+):\s+calling (init|fini): (.+?)(?: \[\d+\])?$", dynamic, re.MULTILINE)
    observed = [(int(process), action, Path(path).resolve()) for process, action, path in calls
                if library.name in Path(path).name]
    require(observed == [(pid, "init", library), (pid, "fini", library)],
            f"unexpected dynamic loader identity or lifetime for {library}: {observed}")
    require(not re.search(rf"{re.escape(library.name)}: (?:error|warning)", dynamic, re.I),
            f"dynamic loader diagnostic for {library}")


def check_loader(console, config, creations=1):
    library = config["library_path"]
    loads = re.findall(r"\b(Loading|Unloading) layer library (.*khronos_validation.*)$", console, re.MULTILINE)
    require(loads == [("Loading", library), ("Unloading", library)], "unexpected layer load or unload")
    inserted = re.findall(rf'Insert(?:ed)? (instance|device) layer "{LAYER}" \((.+)\)$', console, re.MULTILINE)
    require(inserted == [("instance", library)] + [("device", library)] * creations, "unexpected validation layer insertion")
    bindings = re.findall(rf"^LAYER: +{LAYER}\nLAYER: +Type: Explicit\nLAYER: +Manifest: +(.+)\nLAYER: +Library: +(.+)$",
                          console, re.MULTILINE)
    require(bindings == [(config["manifest"], library)] * (1 + creations) and console.count(LAYER) == 2 * (1 + creations),
            "wrong layer manifest or library in loader stack")
    devices = re.findall(r'Using "(.+)" with driver: "(.+)"$', console, re.MULTILINE)
    require(devices == [(config["gpu"]["deviceName"], "libvulkan_radeon.so")] * creations, "wrong device or driver at vkCreateDevice")
    # Mesa's implicit device-selection layer is an instance-only layer.
    console = re.sub(r'^INFO \| LAYER:      Failed to find vkGetDeviceProcAddr in layer "libVkLayer_MESA_device_select\.so"$',
                     "", console, count=creations, flags=re.MULTILINE)
    require(not re.search(r"\b(?:error|warn(?:ing)?|failed)\b|SYNC-HAZARD|VUID-|Current (?:Enables|Disables|Validation)|"
                          r"Settings File:|Validation Layer Active", console, re.I),
            "unexpected Vulkan loader or layer diagnostic")


def check_engine(ordered, config, mode, session=False, session_count=1):
    layer = f"Vulkan layer {LAYER} spec {version(config['api'])} implementation {config['implementation']}"
    require(ordered.count(f"Vulkan layer {LAYER} ") == 1 and layer + "\n" in ordered, "unexpected enumerated validation layer")
    created = re.findall(r"Vulkan created instance API \d+ validation (\S+) validate_sync (\d+) owner ([1-9]\d*)$", ordered, re.M)
    require(ordered.count("Vulkan created instance ") == len(created) == 1
            and created[0][:2] == (LAYER, str(int(mode == "synchronisation"))),
            "unexpected instance validation mode")
    owner = created[0][2]
    require(re.findall(r"\[rendering:rendering\].* Rendering worker started instance \d+ endpoint \d+ native (\d+)$",
                       ordered, re.M) == [owner], "instance was not owned by the Rendering worker")
    destroyed = f"Vulkan destroyed instance owner {owner}"
    unloaded = f"Vulkan unloaded libvulkan.so.1 owner {owner}"
    clean = "Vulkan diagnostics total 0 errors 0 dropped 0 truncated 0"
    require(ordered.count("Vulkan diagnostic") == 1 and ordered.count("Vulkan destroyed instance ") == 1
            and ordered.count("Vulkan unloaded ") == 1 and all(event + "\n" in ordered for event in (destroyed, clean, unloaded))
            and ordered.index(destroyed) < ordered.index(clean) < ordered.index(unloaded),
            "missing or unclean Vulkan diagnostics through instance destruction")
    # The controlled timing cases require SStepTiming to report calls
    # crossing a worker deadline. Retain this exact diagnostic separately
    # from layer warnings, and only inside the active session on its owner.
    overruns = []
    if session:
        admitted = list(re.finditer(r"Vulkan session admitted instance \d+ device \d+ session ([1-9]\d*) ", ordered))
        require(len(admitted) == session_count, "unexpected session admissions")
        timing = re.compile(r"^\[(\d+)\] \[rendering:rendering\] \[warning:event\] \[vulkan_session_native.cpp:\d+\] "
                            r"Vulkan session step exceeded supplied budget session ([1-9]\d*) "
                            r"step (\d+) overrun ns ([1-9]\d*)$", re.M)
        for warning in timing.finditer(ordered):
            incident, number, step, overrun = map(int, warning.groups())
            end = re.search(rf"Vulkan session finished session {number} ", ordered)
            require(end and step <= 30 and any(int(begin[1]) == number and begin.start() < warning.start() < end.start()
                                               for begin in admitted), "unmatched session timing warning")
            overruns.append(dict(incident=incident, session=number, step=step, overrun_ns=overrun))
        ordered = timing.sub("", ordered)
    # Host also runs unrelated negative filesystem tests. Scope the check to
    # Rendering and Vulkan, including diagnostics emitted after worker teardown.
    require(not re.search(r"\ufffd|SYNC-HAZARD|VUID-|Validation (?:Error|Warning)|Current (?:Enables|Disables|Validation)|"
                          r"Settings File:|Validation Layer Active|"
                          r"^(?=.*(?:\[rendering:|Vulkan)).*\[(?:warn\w*|error|assert|critical|fatal):",
                          ordered, re.MULTILINE), "unexpected Rendering or validation diagnostic")
    return overruns


def check_workers(ordered, token):
    """Check the two real worker lanes, independent of successful Vulkan results."""
    from rendering_workers import process_checks as workers
    pair = workers.one(ordered, workers.COORDINATOR, rf"Rendering workers connected instance ([1-9]\d*) "
                       rf"coordinator [1-9]\d* RenderPrep (\d+) Rendering (\d+) token {token}")
    prep = workers.Worker(ordered, workers.PREP, pair[1])
    renderer = workers.Worker(ordered, workers.RENDER, pair[1])
    require((prep.endpoint, renderer.endpoint) == pair.groups()[1:] and prep.endpoint != renderer.endpoint
            and prep.native != renderer.native, "wrong worker pair")
    for label in ("Rendering worker started instance ", "Rendering worker participation ", "Rendering worker stop endpoint ",
                  "Rendering worker destroyed instance ", "Host: Module rendering service thread joined,",
                  "Host: Module rendering endpoint retired,", "Rendering worker locally prepared endpoint ",
                  "Rendering worker prepared endpoint ", "Rendering worker published RequestsClosed ",
                  "Rendering worker consumed RequestsClosed ", " POD admission 1"):
        workers.count(ordered, label, 2)
    workers.count(ordered, "Rendering workers connected instance ", 1)
    workers.count(ordered, "Vulkan connection retired ", 1)
    retired = workers.one(ordered, workers.RENDER, f"Vulkan connection retired token {token} owner {renderer.endpoint} "
                          f"peer {prep.endpoint} generation 0 exposed grant 0")
    unloaded = list(re.finditer(r"Module unloaded on Host worker, mount rendering$", ordered, re.M))
    require(len(unloaded) == 1, "missing or repeated Rendering unload")
    for worker, peer in ((prep, renderer), (renderer, prep)):
        worker.check_link(ordered, peer, str(token), True)
        worker.drain(ordered, "workload")
        workers.ordered(worker.active, pair, worker.local, worker.prepared, peer.stop)
        workers.ordered(worker.retired, unloaded[0])
    workers.ordered(renderer.stop, retired, renderer.destroyed)
    require(prep.prepared[1] == renderer.prepared[1] and
            ordered.index("Vulkan unloaded libvulkan.so.1 owner ") < renderer.local.start(), "wrong worker preparation")
    return dict(instance=pair[1], token=token, prep=prep.endpoint, rendering=renderer.endpoint, preparation=prep.prepared[1])


def check_device(ordered, config, compute, recovery=None):
    """Correlate each setup and preparation with a live protected device."""
    def rows(prefix, pattern, count=1):
        matches = re.findall(rf"Vulkan {prefix} {pattern}$", ordered, re.M)
        require(len(matches) == count == ordered.count(f"Vulkan {prefix} "), f"unexpected {prefix} records")
        return matches

    def position(event):
        return ordered.index("Vulkan " + event + "\n")

    setups = 2 if recovery else 1
    devices = 2 if recovery == "transition" else 1
    purposes = "1" if compute else "6"
    created = rows("created device", r"instance ([1-9]\d*) device ([1-9]\d*) owner ([1-9]\d*) capture ([1-9]\d*) "
                   r"local ([1-9]\d*) purposes (\d+) maintenance (\d+) queues (\d+)", devices)
    instance = created[0][0]
    grants = rows("device consumed grant", rf"token ([1-9]\d*) instance {instance} device (\d+) grant ([1-9]\d*)", devices)
    token = grants[0][0]
    instance_grant = rows("published grant", rf"token {token} generation {instance} grant ([1-9]\d*)")[0]
    parent = f"token {token} generation {instance} grant {instance_grant}"
    for action in ("published return", "consumed return"):
        rows(action, parent)
    lifetime = position("published grant " + parent)
    require(position("consumed return " + parent) < ordered.index("Vulkan destroyed instance owner "), "early instance destruction")
    for action in ("published grant", "published return", "consumed return"):
        require(rows(f"device {action}", rf"token (\d+) instance {instance} device (\d+) grant (\d+)", devices) == grants,
                "unmatched device grant")
    require(rows("destroyed device", rf"instance {instance} device (\d+)", devices) == [c[1] for c in created],
            "unmatched device destruction")
    dispatch = rows("device protected dispatch", rf"instance {instance} device (\d+) resolved (?:true|1) purposes {purposes}",
                    3 if recovery == "reopen" else devices)
    require(dispatch == ([created[0][1]] * 3 if recovery == "reopen" else [c[1] for c in created]), "wrong protected dispatch")
    extensions = []
    previous = grant = "0"
    for (actual_instance, device, _, _, _, actual, branch, _), (link, generation, new_grant) in zip(created, grants):
        require(actual_instance == instance and (link, generation) == (token, device)
                and int(device) > int(previous) and int(new_grant) > int(grant), "stale device or grant")
        require(actual == purposes and (branch == "0" if compute else branch in ("1", "2")), "wrong device profile")
        identity = f"instance {instance} device {device}"
        request = f"device creation request {identity} core features zero maintenance {int(not compute)} extensions {0 if compute else 2}"
        access = f"token {token} {identity} grant {new_grant}"
        birth = ordered.index(f"Vulkan created device {identity} ")
        require(lifetime < position(request) < birth < position("device published grant " + access)
                < position("device consumed return " + access) < position("destroyed device " + identity)
                < position("consumed return " + parent), "device outside its parent lifetime")
        require(birth < position("device consumed grant " + access) < position("device published return " + access)
                < position("published return " + parent), "wrong protected grant lifetime")
        if not compute:
            extensions += ["VK_KHR_swapchain", "VK_" + ("KHR" if branch == "1" else "EXT") + "_swapchain_maintenance1"]
        previous, grant, lifetime = device, new_grant, position("destroyed device " + identity)
    require(ordered.count("Vulkan device creation request ") == devices
            and rows("device enabled extension", r"(\S+)", len(extensions)) == extensions, "wrong maintenance branch or features")
    require(not compute or "Vulkan window created" not in ordered, "unexpected WSI for Core compute")

    # The final fixture result describes retirement and has no live selection.
    outcomes = rows("device fixture outcome", rf"0 instance {instance} device (\d+) previous (\d+) old retired (\d+) "
                    r"cleanup 1 purposes (\d+) candidates (\d+)", setups + 1)
    selected = rows("device fixture selection", r"owner (\d+) capture (\d+) local (\d+) api (\d+) maintenance (\d+)", setups + 1)
    queues = rows("device fixture queues", r"count (\d+) graphics (\d+) present (\d+) compute (\d+)", setups + 1)
    enabled = rows("device fixture enabled", r"maintenance feature (\d+) queue families (\d+) (\d+) (\d+)", setups + 1)
    missing = str(0xffffffff)
    require(outcomes[-1] == ("0", previous, "1", "0", "0") and selected[-1] == ("0",) * 5
            and queues[-1] == enabled[-1] == ("0", missing, missing, missing), "mismatched retirement")

    gpu = config["gpu"]
    vendor, product = int(gpu["vendorID"], 16), int(gpu["deviceID"], 16)
    driver = version(gpu["driverVersion"])
    used = rows("selection used", rf"token {token} slot (\d+) instance {instance} owner (\d+) capture (\d+)", 2 * setups)
    terminals = rows("device terminal", rf"token {token} slot (\d+) outcome 0 instance {instance} device (\d+) "
                     r"previous (\d+) old retired (\d+) cleanup 1", 2 * setups + 1 + int(recovery == "reopen"))
    require(len({t[0] for t in terminals}) == len(terminals) and terminals[-1][1:] == ("0", previous, "1"),
            "duplicate slot or wrong device terminal")
    if recovery == "reopen":
        require(terminals.pop(2)[1:] == (previous, previous, "0"), "wrong post-close status")
    live = rows("workload selection", rf"slot (\d+) device (\d+) local ([1-9]\d*) vendor {vendor} product {product} "
                rf"driver 3 version {driver} requested UUID true", 2 * setups)
    recipes = rows("pipeline recipe", r"resource ([1-9]\d*) version \d+ format \d+ presentation (\d+) source \d+ "
                   r"owner (\d+) capture (\d+) local (\d+)", setups)
    results = []
    for i in range(setups):
        index = i if devices == 2 else 0
        _, device, owner, capture, local, _, branch, count = created[index]
        old = "0" if not i else created[0][1]
        require(outcomes[i][:4] == (device, old, str(index), purposes) and int(outcomes[i][4]) > 0
                and selected[i][-1] == branch, "mismatched setup")
        graphics, present, family = queues[i][1:]
        required = {family} if compute else {graphics, present}
        require(all(int(q) < 0xffffffff for q in required) and len(required) == int(count) and queues[i][0] == count
                and (graphics == present == missing if compute else family == missing)
                and enabled[i][0] == str(int(not compute)) and set(enabled[i][1:1 + int(count)]) == required
                and enabled[i][1 + int(count):] == (missing,) * (3 - int(count)), "inconsistent enabled queues")
        captures = []
        for j in (2 * i, 2 * i + 1):
            slot, source, number = used[j]
            actual_slot, generation, ordinal = live[j]
            require((slot, device) == (actual_slot, generation) and source == owner and int(number) > 0
                    and (number != capture or ordinal == local), "mismatched live selection")
            expected = (device, old, str(index)) if j == 2 * i else (device, device, "0")
            require(terminals[j] == (slot, *expected), "contradictory device terminal")
            captures.append((source, number, ordinal))
        recipe = recipes[i]
        require(captures[0] == selected[i][:3] and ((i == 1 and recovery == "reopen") or captures[0] == (owner, capture, local))
                and recipe[2:] == captures[1] and recipe[1] == str(int(not compute)), "wrong pipeline selection or profile")
        if recovery:
            # Each explicit UUID setup rediscovers the device. The immediately
            # following compatible preparation uses that current selection.
            require(captures[0] == captures[1] and (not i or int(captures[0][1]) > int(selected[i - 1][1])),
                    "stale replacement discovery or preparation")
        results.append(dict(instance=int(instance), instance_grant=int(instance_grant), device=int(device), grant=int(grants[index][2]),
                            token=int(token), resource=int(recipe[0]), captures=captures, families=sorted(map(int, required)),
                            graphics=int(graphics), present=int(present), compute=int(family), maintenance=int(branch)))
    return results


def qualify(record, ordered, runtime, args):
    config = record["linux_validation"]
    status = runtime / "validation.log"
    settings = runtime / "vk_layer_settings.txt"
    trace = runtime / f"dynamic.{record['pid']}"
    record.update(validation_log=str(status), dynamic_loader_log=str(trace),
                  validation_configuration=str(runtime / "validation-configuration.json"))
    checks = record["validation_checks"] = {}
    record["requested_workers"] = args.workers
    try:
        record["effective_workers"] = verify_worker_count(args.suite, runtime, ordered, args.workers)
        if "incident_error" in record:
            raise ValueError(record["incident_error"])
        require(not record["timed_out"] and "monitor_error" not in record and "malformed_log" not in record,
                "incomplete process evidence")
        require(len(record["logs"]) == 2 and {Path(log).name for log in record["logs"]} == {
            f"morphic_debug{suffix}.vulkan-bootstrap.p{record['pid']}.log" for suffix in ("", "_direct")},
            "missing or foreign Host logs")
        require(all(digest(Path(path)) == expected for path, expected in config["hashes"].items()),
                "installed files, settings or inventory changed")
        require(settings.read_text(encoding="utf-8") == SETTINGS and
                config["process_settings"]["VK_LAYER_SETTINGS_PATH"] == str(settings), "wrong validation settings")
        checks["isolated_settings_identity"] = True
        preflight = re.findall(r"Vulkan preflight failed .+$", ordered, re.M)
        if preflight:
            record["preflight_error"] = preflight
            raise ValueError(", ".join(preflight))
        dynamic = trace.read_text(encoding="utf-8")
        loaded_library(dynamic, record["pid"], Path(config["library"]))
        loaded_library(dynamic, record["pid"], args.host.resolve().with_name("libdxcompiler.so"))
        recovery = record.get("session_recovery")
        check_loader(Path(record["console"]).read_text(encoding="utf-8"), config, 2 if recovery == "transition" else 1)
        checks["loaded_layer_identity"] = True
        check_status(status.read_text(encoding="utf-8"), settings)
        checks["effective_validation_confirmed"] = True
        session = args.suite == "session-native"
        overruns = check_engine(ordered, config, args.validation, session, 2 if recovery else 1)
        if session:
            record["session_overruns"] = overruns
            for warning in overruns:
                print(f"Session {warning['session']} step {warning['step']} exceeded its worker budget by "
                      f"{warning['overrun_ns']} ns at incident {warning['incident']}")
        checks["clean_through_destruction"] = True
        controls = record["fixture_controls"]
        require(record["requested_uuid_verified"] and config["uuid"] == args.device_uuid.lower()
                and controls["MORPHIC_VULKAN_DEVICE_SELECTION"] == "uuid"
                and controls["MORPHIC_VULKAN_DEVICE_UUID"] == args.device_uuid,
                "live selection differs from the requested UUID")
        compute = args.suite == "compute-native"
        devices = check_device(ordered, config, compute, recovery)
        device = record["workload_device"] = devices[0]
        record["workload_devices"] = devices
        record["workers"] = check_workers(ordered, device["token"])
        checks["worker_shutdown"] = True
        if compute:
            require(len(record["compute_reports"]) == 2, "missing compute reports")
            for report in record["compute_reports"]:
                require((report["uuid"], report["device_grant"], report["family"], report["resource"]) ==
                        (config["uuid"], device["grant"], device["compute"], device["resource"]),
                        "compute report does not match the live grant, device, family or resource")
        checks["requested_device_and_driver"] = True
    except (OSError, ValueError, TypeError, KeyError, RuntimeError) as error:
        record["validation_failure"] = str(error)
        record["passed"] = False
        print(f"Linux qualification failed: {error}")
