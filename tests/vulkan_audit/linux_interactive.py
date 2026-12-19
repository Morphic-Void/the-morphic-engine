# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)
"""Bounded X11 changes on the verified session client. No visual or input capture."""

from datetime import datetime, timezone
import json
import time

from device_runner import act_xcb
from linux_session import observe_client, check_observation
from linux_validation import require
from pipeline_runner import artifact_hash

PHASES = (("steady", "resize"), ("resized", "minimise"), ("minimised", "restore"), ("restored", "stop"))
RESIZED = (1024, 576)
SECOND = 1_000_000_000
COUNTERS = ("acquired", "submitted", "accepted", "completed", "released")


def duration(mode, phase):
    return SECOND if mode == "rehearsal" else (2 if phase == "minimised" else 7) * SECOND


def utc(ns):
    return datetime.fromtimestamp(ns / SECOND, timezone.utc).isoformat(timespec="milliseconds")


def ready(sample, phase, previous):
    if sample["revision"] <= previous or not sample["held"]:
        return False
    extent = sample["width"], sample["height"]
    if (extent == RESIZED) != (phase != "steady"):
        return False
    if phase == "minimised":
        return sample["visibility"] == 3 and not sample["drawable"]
    return (sample["visibility"] == 2 and sample["drawable"] and sample["native"]
            and sample["checked"] == sample["revision"] and sample["accepted"] > sample["checked_at"])


def monitor(runtime, display, read_json, observations, actions, mode, observe):
    """React to sampled progress, never to the completion of a request alone."""
    deadline = time.monotonic() + 38
    due = time.monotonic() + 12
    number = 0
    interval = None
    target = None
    stopped = False

    def stop():
        nonlocal stopped
        stopped = True
        (runtime / "session-stop").touch(exist_ok=False)

    def advance(process):
        nonlocal number, interval, target, due
        require(time.monotonic() < min(deadline, due), "session observation deadline expired")
        observe(process)
        if not observations:
            return
        if target is None:
            target = read_json(runtime / next(iter(observations)))
            require(target["identity"] == next(iter(observations.values()))["identity_before"], "initial identity mismatch")
        path = runtime / f"session-{target['session']}-sample-{number + 1:03d}.json"
        if not path.exists():
            return
        sample = read_json(path)
        require(0 <= time.monotonic_ns() - sample["awake_ns"] < SECOND, "stale live session sample")
        number += 1
        require(number == sample["number"] <= 192 and target["session"] == sample["session"], "sample mismatch")
        phase, action = PHASES[len(actions)]
        previous = actions[-1]["revision"] if actions else 0
        if not ready(sample, phase, previous):
            require(interval is None, f"unexpected state change during {phase}")
            return
        paused = phase == "minimised"
        client = dict(target, width=sample["width"], height=sample["height"])
        if interval is None:
            # Allow the manager to complete its iconify/remap transaction
            # before opening the measured interval.
            if phase in ("minimised", "restored") and sample["awake_ns"] - actions[-1]["request_ns"] < SECOND // 2:
                return
            before = observe_client(process, display, client, paused)
            due = time.monotonic() + 2 + duration(mode, phase) / SECOND
            interval = dict(phase=phase, first=number, revision=sample["revision"], generation=sample["generation"],
                            before=before, seconds=duration(mode, phase) // SECOND)
            print(f"{utc(before['utc_ns'])} {phase} {client['width']}x{client['height']} "
                  f"PID {process.pid} XID {client['client']} accepted {sample['accepted']} "
                  f"{before['before']['mapped']} {before['manager']}", flush=True)
            return
        if sample["awake_ns"] < interval["before"]["end_ns"] + duration(mode, phase):
            return
        # Recheck both the manager and the client immediately before each
        # request. act_xcb also verifies the four words on its own connection.
        after = observe_client(process, display, client, paused)
        interval.update(last=number, after=after, request_ns=time.monotonic_ns())
        if action == "stop":
            stop()
            interval["request"] = dict(action=action, xid=client["client"], identity=client["identity"], pid=process.pid)
        else:
            verified = dict(client, native=client["client"], mapped=after["after"]["mapped"])
            interval["request"] = act_xcb(process, verified, session_action=action)
        actions.append(interval)
        interval = None
        due = time.monotonic() + 3
        (runtime / "session-intervals.json").write_text(json.dumps(actions, indent=2) + "\n", encoding="utf-8")
        print(f"{utc(after['utc_ns'])} {phase} accepted {sample['accepted']}, requested {action}", flush=True)

    def poll(process):
        if stopped:
            return
        try:
            advance(process)
        except Exception as error:
            message = f"{type(error).__name__}: {error}"
            actions.append(dict(failed=message))
            print(f"Interactive observation failed, requesting stop. {message}", flush=True)
            if not stopped:
                stop()
    return poll


def verify(record, runtime, read_json, session, one, sequence, admitted, stopping, stop_ns, retired_revision):
    mode = record["session_changes"]
    require(mode in ("rehearsal", "timed") and (runtime / "session-stop").is_file(), "missing explicit stop")
    actions = record["window_actions"]
    require(len(actions) == len(PHASES) and not any("failed" in action for action in actions)
            and read_json(runtime / "session-intervals.json") == actions, "missed or failed observation")
    device = record["workload_device"]
    rows = record["session_generations"]
    samples = []
    files = sorted(runtime.glob("session-*-sample-*.json"))
    require(1 <= len(files) <= 192 and not (runtime / "session-sample.tmp").exists(), "invalid sample set")
    previous = admitted
    for number, path in enumerate(files, 1):
        sample = read_json(path)
        gen = sample["generation"]
        require(path.name == f"session-{session}-sample-{number:03d}.json" and sample["number"] == number
                and sample["session"] == session and 1 <= gen <= len(rows) and sample["held"] == 1
                and sample["resource"] == device["resource"] and sample["grant"] == device["grant"],
                "wrong sample, session, pipeline pin or grant")
        event = one(f"session sample session {session} generation {gen} number {number}", f"hash {artifact_hash(path.read_bytes())}")
        sequence(previous, event, stopping)
        previous = event
        row = rows[gen - 1]
        base = {key: sum(r[key] for r in rows[:gen - 1]) for key in COUNTERS}
        require(all(base[key] <= sample[key] <= base[key] + row[key] for key in COUNTERS)
                and 0 <= sample["deferred"] <= row["deferred"] and 0 <= sample["commands"] <= row["commands"]
                and sample["accepted"] <= sample["submitted"] <= sample["acquired"]
                and sample["completed"] <= sample["submitted"] and sample["released"] <= sample["submitted"]
                and row["revision"] <= sample["checked"] <= sample["revision"] <= retired_revision
                and base["accepted"] <= sample["checked_at"] <= sample["accepted"], "inconsistent generation sample")
        if samples:
            prior = samples[-1]
            if prior["generation"] == gen:
                require(prior["deferred"] <= sample["deferred"] and prior["commands"] <= sample["commands"],
                        "decreasing generation counters")
            if prior["generation"] == gen and prior["checked"] == sample["checked"]:
                require(prior["checked_at"] == sample["checked_at"], "changed progress for the same support check")
            else:
                require(prior["accepted"] <= sample["checked_at"], "stale progress at support check")
            require(SECOND // 4 <= sample["awake_ns"] - prior["awake_ns"] < SECOND and prior["generation"] <= gen
                    and all(prior[key] <= sample[key] for key in (*COUNTERS, "revision", "checked", "checked_at")),
                    "out of order or missing progress")
        samples.append(sample)

    client = read_json(runtime / next(iter(record["session_windows"])))
    intervals = record["observation_intervals"] = []
    revision = last = request_ns = 0
    origin = actions[0]["before"]["utc_ns"] - actions[0]["before"]["start_ns"]
    for (phase, action), entry in zip(PHASES, actions):
        first, end = entry["first"], entry["last"]
        require(last < first < end <= len(samples) and entry["phase"] == phase, "missing observation interval")
        span = samples[first - 1:end]
        start, finish = span[0], span[-1]
        gen = entry["generation"]
        require(all(ready(s, phase, revision) and s["generation"] == gen and s["revision"] == entry["revision"]
                    and (s["width"], s["height"]) == (start["width"], start["height"]) for s in span),
                f"unstable {phase} interval")
        row = rows[gen - 1]
        paused = phase == "minimised"
        if paused:
            require(all(start[key] == finish[key] for key in ("acquired", "submitted", "accepted", "deferred", "commands"))
                    and start["checked"] < start["revision"], "acquired or drew while minimised")
        else:
            require((start["width"], start["height"]) == (row["width"], row["height"])
                    and all(a["accepted"] < b["accepted"] for a, b in zip(span, span[1:])),
                    "missing accepted progress or mismatched swapchain")
        if phase == "resized":
            require(gen > actions[0]["generation"], "no new swapchain after resize")
        if phase == "restored":
            require(start["checked_at"] >= samples[last - 1]["accepted"], "no fresh query and draw after restore")
        target = dict(client, width=start["width"], height=start["height"])
        before, after = entry["before"], entry["after"]
        for observation in (before, after):
            check_observation(observation, record["pid"], record["display"], target, paused)
            require(observation["end_ns"] - observation["start_ns"] < SECOND, "slow observation")
            require(abs(observation["utc_ns"] - observation["start_ns"] - origin) < 10_000_000,
                    "inconsistent UTC timestamps")
        expected = duration(mode, phase)
        require(entry["seconds"] * SECOND == expected and request_ns < start["awake_ns"] <= before["start_ns"]
                and before["end_ns"] + expected <= finish["awake_ns"] <= after["start_ns"]
                and after["end_ns"] <= entry["request_ns"] <= stop_ns and entry["request_ns"] - after["end_ns"] < SECOND
                and before["start_ns"] - start["awake_ns"] < SECOND and after["start_ns"] - finish["awake_ns"] < SECOND
                and after["start_ns"] - before["start_ns"] < expected + SECOND, "invalid or stale time bracket")
        require(entry["request"] == dict(action=action, xid=client["client"], identity=client["identity"], pid=record["pid"]),
                "wrong request target or order")
        # These are viewing opportunities strictly inside the two measured
        # progress samples. Only a separate human report can verify visibility.
        begin = origin + before["end_ns"]
        intervals.append(dict(phase=phase, generation=gen, revision=start["revision"], checked=start["checked"],
                              width=start["width"], height=start["height"], first_utc=utc(begin),
                              last_utc=utc(begin + expected), accepted=[start["accepted"], finish["accepted"]]))
        revision, last, request_ns = start["revision"], end, entry["request_ns"]
    require(samples[-1]["awake_ns"] <= stop_ns + SECOND and stop_ns - samples[0]["awake_ns"] < 45 * SECOND,
            "session stop outside fixture deadline")
    record["visual_evidence"] = "Unverified. Separate human testimony required for the viewing intervals."
