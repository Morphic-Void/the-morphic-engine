# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)
"""Independent X11 client metadata and actual swapchain lifetime evidence."""

import hashlib
import json
import os
import re
import struct
import subprocess
import time

from linux_validation import require
from pipeline_runner import artifact_hash, matching_event


def observe_client(process, display, checkpoint, minimised=None):
    """Bracket geometry queries with the exact four-word property on a live Host."""
    xid = checkpoint["client"]
    require(process.poll() is None and process.pid == checkpoint["pid"] and type(xid) is int and 0 < xid <= 0xffffffff
            and checkpoint["display_hex"] == os.fsencode(display).hex(), "wrong Host, display or client")

    def query(tool, *options):
        return subprocess.check_output([tool, "-display", display, *options], env=dict(os.environ, LC_ALL="C"),
                                       timeout=2, stderr=subprocess.PIPE).decode("ascii", errors="replace")

    def identity():
        value = query("xprop", "-id", hex(xid), "_MORPHIC_WINDOW_ID")
        found = re.fullmatch(r"_MORPHIC_WINDOW_ID\(CARDINAL\) = (\d+), (\d+), (\d+), (\d+)\n", value)
        words = list(map(int, found.groups())) if found else []
        require(any(words) and words == checkpoint["identity"], "X11 client identity mismatch")
        return words

    def geometry():
        stats = query("xwininfo", "-id", hex(xid), "-stats")
        fields = dict(re.findall(r"^  ([\w -]+): +(\S+)$", stats, re.M))
        return dict(client=int(re.search(r"Window id: (0x[0-9a-f]+)", stats)[1], 16),
                    visual=int(fields["Visual"], 16), mapped=fields["Map State"],
                    x=int(fields["Absolute upper-left X"]), y=int(fields["Absolute upper-left Y"]),
                    width=int(fields["Width"]), height=int(fields["Height"]))

    start = time.monotonic_ns()
    utc = time.time_ns()
    before = identity()
    first = geometry()
    root = query("xwininfo", "-root", "-stats")
    manager = {}
    if minimised is not None:
        props = query("xprop", "-id", hex(xid), "WM_STATE", "_NET_WM_STATE")
        state = re.search(r"^\s*window state: (\w+)$", props, re.M)
        manager = dict(state=state[1] if state else "", hidden="_NET_WM_STATE_HIDDEN" in props)
    second = geometry()
    after = identity()
    require(process.poll() is None, "Host exited during observation")
    result = dict(start_ns=start, end_ns=time.monotonic_ns(), display=display, pid=process.pid,
                  root=int(re.search(r"Window id: (0x[0-9a-f]+)", root)[1], 16),
                  identity_before=before, identity_after=after, before=first, after=second)
    if minimised is not None:
        result.update(manager=manager, utc_ns=utc)
    check_observation(result, process.pid, display, checkpoint, minimised)
    return result


def check_observation(observation, pid, display, checkpoint, minimised=None):
    first = observation["before"]
    if minimised is not None:
        state = observation["manager"]
        iconic = state["state"] == "Iconic" or state["hidden"]
        require(iconic == minimised and (iconic or state["state"] == "Normal"), "wrong manager state")
    mapped = first["mapped"]
    if minimised:
        # A compositing manager may keep the X11 client mapped while hiding
        # it. In that case require both ICCCM and EWMH confirmation.
        require(mapped in ("IsUnMapped", "IsUnviewable")
                or (mapped == "IsViewable" and state == dict(state="Iconic", hidden=True)),
                f"unconfirmed minimisation: {mapped}, {state}")
    else:
        require(mapped == "IsViewable", f"wrong X11 mapping: {mapped}")
    require(observation["pid"] == checkpoint["pid"] == pid and observation["display"] == display
            and checkpoint["display_hex"] == os.fsencode(display).hex() and observation["root"] == checkpoint["root"]
            and observation["identity_before"] == observation["identity_after"] == checkpoint["identity"]
            and first == observation["after"]
            and all(first[key] == checkpoint[key] for key in ("client", "width", "height", "visual"))
            and observation["start_ns"] < observation["end_ns"], "unverified live client, mapping or geometry")


def observe_window(runtime, display, read_json, observations):
    def poll(process):
        for path in sorted(runtime.glob("session-window-*.json")):
            if path.name in observations:
                continue
            checkpoint = read_json(path)
            require(len(observations) < 64 and 1 <= checkpoint["generation"] <= 64
                    and path.name == f"session-window-{checkpoint['session']}-{checkpoint['generation']}.json",
                    "invalid or excessive session window publication")
            observations[path.name] = observe_client(process, display, checkpoint)
            (runtime / "native-windows.json").write_text(json.dumps(observations, indent=2) + "\n", encoding="utf-8")
    return poll


def verify_session(record, ordered, runtime, read_json):
    require(not record.get("monitor_error") and not record["timed_out"] and record["exit_code"] == 0,
            "incomplete monitored process")
    require("workload_device" in record, "unverified validation or device evidence")
    recovery = record.get("session_recovery")
    changes = record.get("session_changes")
    require(not recovery or (changes and recovery in ("reopen", "transition")), "invalid session recovery mode")
    selector = "triangle-" + (recovery or ("changes" if changes else "present"))
    require(record["fixture_controls"]["MORPHIC_VULKAN_PIPELINE_TEST"] == selector, "wrong session scenario")
    for name, expected in (("session-stop", bool(changes)), ("session-transition", recovery == "transition"),
                           ("session-reopen", recovery == "reopen"), ("vulkan-device-close.retired", recovery == "reopen")):
        path = runtime / name
        content = b"ready\n" if name == "vulkan-device-close.retired" else b""
        require((path.is_file() and path.read_bytes() == content) if expected else not path.exists(),
                f"missing or stale marker {name}")
    for prefix, expected in (("transition", 2 if recovery == "transition" else 0),
                             ("held vkGetDeviceQueue", 2 if recovery == "reopen" else 0),
                             ("fresh setup admitted", int(recovery == "reopen")),
                             ("device fixture explicit replacement", int(recovery == "reopen")),
                             ("window accepted close", int(recovery == "reopen"))):
        require(ordered.count(f"Vulkan {prefix} ") == expected, f"unexpected {prefix} evidence")
    events = set()
    segments = record["sessions"] = []
    record["observation_intervals"] = []
    windows = record["session_windows"]
    require(windows == read_json(runtime / "native-windows.json"), "modified live observation")
    count = 2 if recovery else 1
    if recovery:
        require(len(record["workload_devices"]) == len(record["pipeline_bindings"]) == 2
                and record["workload_devices"][0] == record["workload_device"]
                and record["pipeline_bindings"][0] == record["pipeline_binding"],
                "missing recovery device or pipeline")
    for index in range(count):
        part = verify_lifetime(record, ordered, runtime, read_json, index, events)
        segments.append(part)
    require(ordered.count("Vulkan session ") == len(events) + len(record["session_overruns"]), "unexpected extra session events")
    checkpoints = {name for part in segments for name in part["checkpoints"]}
    require(checkpoints == set(windows) == {path.name for path in runtime.glob("session-window-*.json")}
            and not (runtime / "session-window.tmp").exists(), "incomplete or extra window evidence")
    if changes:
        require(sum(part["samples"] for part in segments) == len(list(runtime.glob("session-*-sample-*.json"))),
                "extra sample files")
    if recovery:
        a, b = segments
        require(a["session"] < b["session"] and a["slot"] != b["slot"] and a["provider"] == b["provider"]
                and a["resource"] < b["resource"] and a["end_ns"] < b["begin_ns"], "stale session or preparation")
        if recovery == "reopen":
            require(a["window"] != b["window"] and a["surface"] < b["surface"] and a["identity"] != b["identity"]
                    and (a["device"], a["grant"]) == (b["device"], b["grant"]), "stale client or lost healthy grant")
        else:
            require(all(a[k] == b[k] for k in ("window", "surface", "xid", "identity"))
                    and a["device"] < b["device"] and a["grant"] < b["grant"], "wrong transition target")
        require(b["stop_ns"] - a["begin_ns"] < 45_000_000_000, "recovery outside fixture deadline")
    else:
        record["session_generations"] = segments[0]["generations"]
        record["session_result"] = segments[0]["result"]


def verify_lifetime(record, ordered, runtime, read_json, index, events):
    recovery = record.get("session_recovery")
    changes = record.get("session_changes")
    interrupted = recovery and index == 0
    device = record["workload_devices"][index] if recovery else record["workload_device"]
    required = record["pipeline_bindings"][index] if recovery else record["pipeline_binding"]
    require(all(device[key] == value for key, value in required.items()), "session pipeline and grant mismatch")
    instance, gpu, resource = device["instance"], device["device"], device["resource"]
    identity = f"instance {instance} device {gpu}"
    lifetimes = 2 if recovery else 1

    def one(prefix, pattern, ordinal=0, count=1):
        match = matching_event(ordered, prefix, pattern, ordinal, count)
        if prefix.startswith("session "):
            events.add(match.start())
        return match

    def repeated(prefix, pattern):
        return one(prefix, pattern, index, lifetimes)

    def window_event(prefix, pattern):
        return repeated(prefix, pattern) if recovery == "reopen" else one(prefix, pattern)

    def sequence(*matches):
        for a, b in zip(matches, matches[1:]):
            require(a.start() < b.start(), f"out of order {a[0]} and {b[0]}")

    surface = window_event("created surface", rf"instance {instance} surface ([1-9]\d*) provider ([1-9]\d*) window ([1-9]\d*) "
                  r"native ([1-9]\d*) observation ([1-9]\d*)")
    number, provider, window, xid, initial = map(int, surface.groups())
    binding = f"provider {provider} window {window} surface {number}"
    surfaces = re.findall(r"Vulkan device fixture surface provider (\d+) window (\d+) surface (\d+) observation (\d+)$", ordered, re.M)
    require(len(surfaces) == ordered.count("Vulkan device fixture surface ") == lifetimes + 1
            and tuple(map(int, surfaces[index][:3])) == (provider, window, number)
            and initial <= int(surfaces[index][3]), "contradictory device binding")
    retired_revision = int(surfaces[index + 1][3])
    if not (interrupted and recovery == "reopen"):
        require(tuple(map(int, surfaces[index + 1][:3])) == (provider, window, number)
                and int(surfaces[index][3]) <= retired_revision, "wrong surface at retirement")
    else:
        retired_revision = int(surfaces[index][3])
    recipe = repeated("pipeline recipe", rf"resource {resource} version 1 format (\d+) presentation 1 source \d+ "
                      r"owner (\d+) capture (\d+) local (\d+)")
    configurations = re.findall(r"Vulkan device fixture configuration format (\d+) colour 0 mode 2 width (\d+) height (\d+) pending 0$",
                                ordered, re.M)
    require(len(configurations) == ordered.count("Vulkan device fixture configuration ") == lifetimes + 1
            and configurations[index][0] == recipe[1] and configurations[-1] == ("0", "0", "0"), "wrong device configuration")
    ready = repeated("pipeline artifact stage 1", r".+")
    budget = 0 if changes else 600
    admitted = repeated("session admitted", rf"{identity} session ([1-9]\d*) resource {resource} grant {device['grant']} slot (\d+) budget {budget}")
    session, slot = map(int, admitted.groups())
    who = f"session {session}"
    selection = repeated("session selection", rf"{who} owner {recipe[2]} capture {recipe[3]} local {recipe[4]} {binding} revision (\d+)")
    revision = int(selection[1])
    require(int(surfaces[index][3]) <= revision, "stale session surface")
    sequence(surface, recipe, ready, admitted, selection)
    if recovery:
        # Correlate discovery with its own surface and subsequent recipe on
        # Prep. The device terminal on Rendering may race its consumer.
        capture = rf"token {device['token']} slot \d+ instance {instance} owner {recipe[2]} capture {recipe[3]}"
        checks = 3 if recovery == "reopen" else 2
        dispatch = one("device protected dispatch", f"{identity} resolved true purposes 6", checks - 1 if index else 0, checks)
        sequence(surface, one("selection used", capture, 2 * index, 4), dispatch,
                 repeated("pipeline fixture input", r".+"), one("selection used", capture, 2 * index + 1, 4), recipe)
    outcome = 3 if interrupted else 0
    terminal = repeated("session terminal", f"{identity} {who} resource {resource} outcome {outcome} cleanup 1")
    counts = repeated("session counts", r"acquired (\d+) submitted (\d+) accepted presents (\d+) graphics completed (\d+) "
                 r"presentation released (\d+) rebuilds (\d+)")
    expected_counts = list(map(int, counts.groups()[:5]))
    require(changes or expected_counts == [600] * 5, "incomplete 600-present terminal")
    first = record["sessions"][0]["generations"][-1]["generation"] + 1 if index else 1
    generations = first + int(counts[6])
    require(generations <= 64, "generation reporting overflow")

    graphics, present = device["graphics"], device["present"]
    sharing = int(graphics != present)
    totals = [0] * 5
    rows = []
    observed = record["session_windows"]
    checkpoints = set()
    client_identity = None
    observed_until = 0
    previous = selection
    for generation in range(first, generations + 1):
        key = f"{who} generation {generation}"

        def event(name, fields):
            return one(f"session {name} {key}", fields)

        created = event("created", rf"{binding} revision (\d+) width ([1-9]\d*) height ([1-9]\d*)")
        current, width, height = map(int, created.groups())
        require(revision <= current <= retired_revision, "stale swapchain revision")
        if current == int(surfaces[index][3]):
            require(configurations[index][1:] == (str(width), str(height)), "inconsistent device extent")
        revision = current
        config = event("configuration", rf"minimum (\d+) format {recipe[1]} colour (\d+) mode 2 transform (\d+) alpha (\d+)")
        minimum, colour, transform, alpha = map(int, config.groups())
        queues = event("queues", f"graphics {graphics} present {present} sharing {sharing} families {2 * sharing} layers 1 usage 16")
        images = event("images", r"count (\d+)")
        require(1 <= minimum <= int(images[1]) <= 16 and colour == 0 and transform in {1 << i for i in range(9)}
                and alpha in (1, 2, 4, 8), "invalid swapchain configuration or image count")
        drain = event("drain", r"acquired (\d+) submitted (\d+) accepted (\d+) graphics (\d+) released (\d+)")
        work = event("work", r"deferred (\d+) outdated (\d+) draws (\d+) waits (\d+) enqueued (\d+) unused (\d+)")
        pending = event("pending", "image false signal false fences false ambiguous false lost false")
        destroyed = event("destroyed", "children false")
        sequence(previous, created, config, queues, images, drain, work, pending, destroyed)
        previous = destroyed
        acquired, submitted, accepted, completed, released = delta = list(map(int, drain.groups()))
        deferred, outdated, draws, waits, enqueued, unused = map(int, work.groups())
        require(acquired == enqueued + unused and submitted == draws + waits == completed
                and accepted <= enqueued <= draws <= acquired and released == enqueued
                and waits <= unused and outdated <= int(generation < generations), f"unbalanced session generation {generation}")
        details = {}
        if changes:
            outcomes = event("changes", r"commands (\d+) acquire suboptimal (\d+) present suboptimal (\d+) outdated (\d+)")
            sequence(work, outcomes, pending)
            commands, acquired_suboptimal, present_suboptimal, rejected = map(int, outcomes.groups())
            require(draws <= commands <= acquired and acquired_suboptimal <= acquired and present_suboptimal <= accepted
                    and enqueued == accepted + rejected and outdated + rejected <= 1 and acquired == submitted,
                    "inconsistent draw, acquire or present outcomes")
            details = dict(commands=commands, acquired_suboptimal=acquired_suboptimal, present_suboptimal=present_suboptimal,
                           rejected=rejected)
        if accepted:
            accepted_at = totals[2] + 1
            client = event("client", rf"pid {record['pid']} xid {xid} identity (\d+) (\d+) (\d+) (\d+)")
            checkpoint = event("checkpoint", f"accepted {accepted_at}")
            sequence(images, client, checkpoint, drain)
            words = list(map(int, client.groups()))
            require(any(words) and all(word <= 0xffffffff for word in words) and client_identity in (None, words),
                    "unexpected client identity change")
            client_identity = words
            name = f"session-window-{session}-{generation}.json"
            checkpoints.add(name)
            published = read_json(runtime / name)
            expected = dict(session=session, generation=generation, accepted=accepted_at, provider=provider, window=window,
                            surface=number, revision=revision, client=xid, width=width, height=height, identity=words)
            require(all(published[k] == v for k, v in expected.items()), "unmatched session window checkpoint")
            check_observation(observed[name], record["pid"], record["display"], published)
            require(observed_until < observed[name]["start_ns"], "reused or out-of-order live observation")
            observed_until = observed[name]["end_ns"]
        totals = [a + b for a, b in zip(totals, delta)]
        rows.append(dict(generation=generation, revision=revision, width=width, height=height, minimum=minimum,
                         images=int(images[1]), format=int(recipe[1]), colour=colour, transform=transform, alpha=alpha,
                         acquired=acquired, submitted=submitted, accepted=accepted, completed=completed, released=released,
                         deferred=deferred, outdated=outdated, draws=draws, waits=waits, enqueued=enqueued, unused=unused,
                         **details))
    require(totals == expected_counts and totals[2] > 0, "missing progress or generation counts differ from terminal")
    finished = repeated("session finished", f"{who} resource {resource} native false pinned false reserved false")
    returned = repeated("session returned", f"{identity} {who} slot {slot}")
    last = repeated("session binding", f"{who} generation {generations} {binding} revision {revision}")
    profile = repeated("session profile", f"{who} graphics {graphics} present {present} maintenance {device['maintenance']} "
                  f"format {recipe[1]} colour {colour} width {width} height {height}")
    failure = repeated("session failures", f"{who} first 0 native 0 cleanup 0 native 0")
    path = runtime / ("next-session-result.bin" if index else "session-result.bin")
    raw = path.read_bytes()
    binary = dict(path=str(path), sha256=hashlib.sha256(raw).hexdigest())
    # Matching-build SSessionResult. Only an expected interruption may
    # report closing. Both operation/result pairs must still be clear.
    require(len(raw) == 184 and struct.unpack_from("=II8Q", raw) == (
                184, 1, instance, gpu, session, resource, provider, window, number, revision)
            and struct.unpack_from("=12I", raw, 72) == (
                outcome, 0, 0, 0, 0, graphics, present, device["maintenance"], int(recipe[1]), colour, width, height)
            and struct.unpack_from("=2I7Q", raw, -64) == (1, 0, *totals, generations - first, generations),
            "invalid matching-build session result")
    result = repeated("session result", f"{who} size 184 version 1 hash {artifact_hash(raw)}")
    sequence(previous, finished, terminal, counts, last, profile, failure, result)
    destruction = repeated("pipeline destroyed", f"resource {resource} {identity}")
    sequence(finished, destruction)
    sequence(finished, returned)
    if not (interrupted and recovery == "transition"):
        withdrawals = ordered.count("Vulkan pipeline published resource kind 3 ")
        withdraw = one("pipeline published resource kind 3", f"{identity} resource {resource}",
                       index if withdrawals == 2 else 0, withdrawals)
        sequence(result, withdraw)
        sequence(returned, destruction)
    surface_end = window_event("destroyed surface", f"instance {instance} surface {number} provider {provider} window {window}")
    quiescent = window_event("window quiescent", f"provider {provider} window {window}")
    sequence(finished, surface_end, window_event("disconnected XCB client", str(xid)), quiescent,
             one("destroyed instance", r"owner [1-9]\d*"))
    part = dict(session=session, slot=slot, device=gpu, grant=device["grant"], resource=resource, provider=provider,
                window=window, surface=number, xid=xid, identity=client_identity, generations=rows,
                checkpoints=sorted(checkpoints), result=binary, counts=totals)
    if changes:
        import linux_interactive
        if interrupted:
            schedule = record["window_actions"]
            require(len(schedule) == 2 and all("failed" not in entry for entry in schedule), "incomplete recovery")
            next_admission = one("session admitted", r".+", 1, 2)
            sequence(result, next_admission)
            sequence(returned, next_admission)
            sequence(destruction, next_admission)
            grant = device["grant"]
            if recovery == "reopen":
                stopping = one("window accepted close", rf"provider {provider} window {window} sequence [1-9]\d* surface {number}")
                access = f"{identity} grant {grant}"
                held = one("held vkGetDeviceQueue verified true replaced false", f"{access} window {window} surface 0")
                setup = one("fresh setup admitted", rf"{access} awake (\d+)")
                explicit = one("device fixture explicit replacement", access)
                second = one("created surface", r".+", 1, 2)
                protected = f"{identity} resolved true purposes 6"
                checked = one("device protected dispatch", protected, 1, 3)
                renewed = one("device protected dispatch", protected, 2, 3)
                second_window, second_surface = map(int, surfaces[1][1:3])
                fresh = one("held vkGetDeviceQueue verified true replaced true", rf"{access} window {second_window} surface {second_surface}")
                sequence(destruction, one("pipeline fixture settled", identity, 0, 2), checked)
                sequence(quiescent, checked, held, explicit, setup, second, renewed, fresh,
                         one("pipeline fixture input", r".+", 1, 2), next_admission)
                stop_ns = int(setup[1])
            else:
                request = one("transition requested", rf"true {identity} resource {resource} grant {grant} awake (\d+)")
                committed = one("transition committed", rf"{identity} slot (\d+) grant {grant} resource {resource} active true")
                target = record["workload_devices"][1]
                selected = one("selection used", rf"token {device['token']} slot {committed[1]} instance {instance} owner \d+ capture \d+", 2, 4)
                observed = one(f"session sample {who} generation {schedule[0]['generation']} number {schedule[0]['last']}",
                               r"hash \d+")
                sequence(selection, observed, request, committed, drain)
                if ordered.count("Vulkan pipeline published resource kind 3 ") == 2:
                    sequence(committed, one("pipeline published resource kind 3", f"{identity} resource {resource}", 0, 2))
                sequence(destruction, one("destroyed device", identity, 0, 2), selected, next_admission)
                require(target["instance"] == instance, "wrong transition")
                stopping = committed
                stop_ns = int(request[1])
            sequence(selection, stopping, drain)
        else:
            stop = one("session stop", rf"resource {resource} requested true expired false awake (\d+)")
            stopping = one("session stopping", rf"{who} slot {slot} cancelled false accepted {totals[2]}")
            sequence(selection, stop, stopping, finished)
            stop_ns = int(stop[1])
        linux_interactive.verify(record, runtime, read_json, part, one, sequence, selection, stopping,
                                 stop_ns, retired_revision)
    return part
