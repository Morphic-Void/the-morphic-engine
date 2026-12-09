# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)
"""Creation-only production-worker pipeline evidence; no GPU execution claim."""

import hashlib
import re
import struct


def qualify(record, ordered, runtime, args):
    patterns = {
        "opened": r"Vulkan pipeline consumed child kind 1 instance (\d+) device (\d+) grant (\d+) status 0",
        "modules": r"Vulkan pipeline modules released resource (\d+) native 1 calls 5",
        "accepted": r"Vulkan pipeline replied resource kind 3 instance (\d+) device (\d+) resource (\d+)",
        "terminal": r"Vulkan pipeline terminal correlation 1 resource (\d+) epoch 1 outcome 0 created (?:true|1) accepted (?:true|1) native 1 calls 5",
        "closed": r"Vulkan pipeline consumed resource kind 6 instance (\d+) device (\d+) resource (\d+)",
        "returned": r"Vulkan pipeline consumed resource kind 7 instance (\d+) device (\d+) resource (\d+)",
        "destroyed": r"Vulkan pipeline destroyed resource (\d+) instance (\d+) device (\d+)",
        "retired": r"Vulkan pipeline published resource kind 8 instance (\d+) device (\d+) resource (\d+) epoch 1",
        "cleaned": r"Vulkan pipeline consumed child kind 10 instance (\d+) device (\d+) grant (\d+) status 0",
        "settled": r"Vulkan pipeline fixture settled instance (\d+) device (\d+)",
    }
    events = {name: re.search(pattern, ordered) for name, pattern in patterns.items()}
    record["pipeline_missing"] = [name for name, match in events.items() if not match]
    checks = {"events": not record["pipeline_missing"]}
    if checks["events"]:
        e = events
        instance, device, grant = e["opened"].groups()
        resource = e["terminal"][1]
        checks["identities"] = (e["cleaned"].groups() == (instance, device, grant)
            and all(e[name].groups() == (instance, device, resource) for name in ("accepted", "closed", "returned", "retired"))
            and e["destroyed"].groups() == (resource, instance, device)
            and e["modules"][1] == resource and e["settled"].groups() == (instance, device))
        # Writes can be consumed before the publishing peer emits its log.
        checks["ordering"] = (e["opened"].start() < e["modules"].start() < e["terminal"].start()
            < e["closed"].start() < e["returned"].start() < e["destroyed"].start() < e["retired"].start()
            < e["cleaned"].start() < e["settled"].start())
        parent_return = re.search(rf"Vulkan device published return token \d+ instance {instance} device {device} grant {grant}", ordered)
        checks["child_before_parent_return"] = bool(parent_return and e["cleaned"].start() < parent_return.start())
    batches = re.findall(r"Vulkan pipeline batch resource (\d+) phase (\d+) stage (\d+) submission (\d+)", ordered)
    completions = re.findall(r"Vulkan pipeline completion resource (\d+) phase (\d+) stage (\d+) outcome (\d+)", ordered)
    checks["three_sequential_jobs"] = (len(batches) == len(completions) == 3
        and [(b[1], b[2]) for b in batches] == [("7", "0"), ("7", "1"), ("8", "2")]
        and all(b[3] in ("0", "1") for b in batches) and all(c[3] == "0" for c in completions))
    record["pipeline_batches"] = batches
    record["pipeline_artifacts"] = []
    checks["artifacts"] = True
    for stage in ("vertex", "fragment"):
        try:
            original = (runtime / f"pipeline-{stage}-original.spv").read_bytes()
            derived = (runtime / f"pipeline-{stage}-runtime.spv").read_bytes()
            source_words = struct.unpack(f"<{len(original) // 4}I", original)
            retained = list(source_words[:5])
            position = 5
            removed_annotations = removed_extensions = 0
            while position < len(source_words):
                count, opcode = source_words[position] >> 16, source_words[position] & 0xffff
                assert count and position + count <= len(source_words)
                if opcode in (5632, 5633):
                    removed_annotations += 1
                elif opcode == 10:
                    removed_extensions += 1
                else:
                    retained.extend(source_words[position:position + count])
                position += count
            assert struct.pack(f"<{len(retained)}I", *retained) == derived
            assert removed_annotations > 0 and removed_extensions > 0
            for suffix in ("original.spv", "runtime.spv", "reflection.json", "runtime-reflection.json"):
                path = runtime / f"pipeline-{stage}-{suffix}"
                data = path.read_bytes()
                record["pipeline_artifacts"].append(dict(path=str(path), bytes=len(data), sha256=hashlib.sha256(data).hexdigest()))
        except (OSError, AssertionError, struct.error) as error:
            checks["artifacts"] = False
            record.setdefault("pipeline_artifact_errors", []).append(str(error))
    checks["no_google_device_enablement"] = not re.search(r"Vulkan device enabled extension .*GOOGLE", ordered)
    created = re.findall(r"Vulkan created device instance (\d+) device (\d+) owner \d+ capture \d+ local \d+ purposes (\d+) maintenance (\d+) queues (\d+)", ordered)
    destroyed = re.findall(r"Vulkan destroyed device instance (\d+) device (\d+)", ordered)
    requests = re.findall(r"Vulkan device creation request instance (\d+) device (\d+) core features zero maintenance (\d+) extensions (\d+)", ordered)
    enabled = re.findall(r"Vulkan device enabled extension (\S+)", ordered)
    record["pipeline_device"] = dict(created=created, destroyed=destroyed, requests=requests, enabled_extensions=enabled)
    checks["one_device_lifetime"] = (len(created) == len(destroyed) == len(requests) == 1
        and created[0][:2] == destroyed[0] == requests[0][:2])
    if args.profile == "core":
        checks["minimal_device"] = (len(requests) == 1 and requests[0][2:] == ("0", "0") and not enabled)
    else:
        checks["presentation_device"] = (len(requests) == 1 and requests[0][2:] == ("1", "2") and len(enabled) == 2
            and "VK_KHR_swapchain" in enabled
            and bool({"VK_KHR_swapchain_maintenance1", "VK_EXT_swapchain_maintenance1"} & set(enabled)))
    bundle = runtime / "stage1b2-triangle.bundle"
    record["pipeline_input"] = dict(path=str(bundle), producer=str(args.pipeline_sources.resolve()),
        sha256=hashlib.sha256(bundle.read_bytes()).hexdigest())
    checks["exact_source_copy"] = bundle.read_bytes() == args.pipeline_sources.read_bytes()
    if args.profile == "core":
        checks["headless_no_wsi"] = not re.search(r"Vulkan (?:device )?enabled extension .*surface|Vulkan window created", ordered)
    record["pipeline_checks"] = checks
    record["passed"] &= all(checks.values())
