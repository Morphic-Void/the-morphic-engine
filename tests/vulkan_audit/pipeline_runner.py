# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)
"""Controlled pipeline and compute cases and fixed pipeline preparation evidence."""

import hashlib
import re
import struct


CONTROLLED = (
    "pipeline-fixtures", "pipeline-artifact", "pipeline-native-faults", "pipeline-geometry", "compute-controlled",
    "pipeline-peer", "pipeline-peer-no-compiler", "pipeline-peer-queued", "pipeline-peer-terminals",
    "pipeline-peer-pressure", "pipeline-peer-cancel", "pipeline-peer-child-cancel", "pipeline-peer-access-cancel",
    "pipeline-peer-close-local", "pipeline-peer-close-inflight", "pipeline-peer-coexist", "pipeline-peer-capability-reuse",
    "pipeline-peer-queued-replacement", "pipeline-peer-offer-replacement", "pipeline-peer-compute-batch-replacement",
    "pipeline-peer-compute-offer-replacement", "pipeline-peer-held-owner-first", "pipeline-peer-held-prep-first",
    "pipeline-peer-worker-loss", *(f"pipeline-peer-ineligible-{i}" for i in range(1, 5)),
    *(f"pipeline-peer-wake-{i}" for i in range(5)), *(f"pipeline-peer-reject-{i}" for i in range(3)),
    *(f"pipeline-peer-baseline-{i}" for i in range(5)), "pipeline-terminal-peer",
    "compute-peer", "compute-peer-pressure", "compute-peer-cancel", "compute-peer-cancel-late-terminal",
    "compute-peer-cancel-cleanup", "compute-peer-cancel-mismatch", "compute-peer-malformed-terminal",
    "compute-peer-cleanup-parent-hold", "compute-peer-prerequisite-cancel", "compute-peer-publication-cancel",
    "compute-peer-foreign-result", "compute-peer-unconsumed", "compute-peer-duplicate-terminal",
    "compute-peer-busy-conflict", "compute-peer-graphics-reserved", "compute-peer-graphics-effect",
    "compute-peer-environment-effect", "compute-peer-environment-restart", "compute-peer-mixed-unstored",
    "compute-peer-map-retained", "compute-peer-retained-status", "compute-peer-withdraw-held", "compute-peer-limits",
    "compute-peer-replace-compute", "compute-peer-coexist", "compute-peer-worker-loss",
    *(f"compute-peer-{schedule}-{first}-first" for schedule in ("held", "worker-guards", "worker-output", "worker-late")
      for first in ("owner", "prep")),
    *(f"compute-peer-wake-{i}" for i in range(4)), *(f"compute-peer-worker-wake-{i}" for i in range(4)),
    "compute-terminal-peer",
)


# These isolated processes intentionally retain unproved native children.
RETENTION = {
    "session-terminal-peer": ("VulkanPipelineTerminalRetention",
        "Expected native-clean failure: actual Host join completed; controlled session native ledger retains "
        "device, instance and backing independently of pipeline child scope"),
    "pipeline-terminal-peer": ("VulkanPipelineTerminalRetention",
        "Expected native-clean failure: actual Host join completed; "
        "pipeline, layout, render pass, device, instance and runtime backing retained"),
    "compute-terminal-peer": ("VulkanComputeTerminalRetention",
        "Expected native-clean failure: actual Host join completed; "
        "controlled compute fence, device, instance and backing remain retained"),
    "pipeline-peer-worker-loss": ("VulkanPipelineWorkerLoss",
        "Controlled retirement notification: production worker escalated unresolved native children; parents retained"),
    "compute-peer-worker-loss": ("VulkanComputeWorkerLossRetention",
        "Controlled compute peer retirement failed: unproved fence retained native and parents"),
    "compute-peer-retained-status": ("VulkanComputeRetainedStatus",
        "Controlled unknown compute status: result backing returned, buffer/native/parents retained"),
    "compute-peer-map-retained": ("VulkanComputeRetainedMap", None),
}


def qualify_controlled(case, record, log):
    title, retained = RETENTION.get(case, ("VulkanAudit", None))
    text = log.read_text(encoding="utf-8")
    summaries = re.findall(r"^(\w+): (\d+) passed, (\d+) failed$", text, re.M)
    record["expected_exit"] = 23 if case in RETENTION else 0
    record["passed"] = (not record["timed_out"] and record["exit_code"] == record["expected_exit"]
        and len(summaries) == 1 and summaries[0][0] == title and int(summaries[0][1]) > 0 and summaries[0][2] == "0"
        and (retained is None or text.splitlines().count(retained) == 1))


def artifact_hash(data):
    # Match CPipelinePrep::prepare and derive_pipeline_runtime.
    value = 14695981039346656037
    for byte in data:
        value = ((value ^ byte) * 1099511628211) & 0xffffffffffffffff
    return value


def check_stage(runtime, stage, entry, read_json, files):
    original, derived, reflection, runtime_reflection = (
        runtime / f"pipeline-{stage}-{suffix}" for suffix in
        ("original.spv", "runtime.spv", "reflection.json", "runtime-reflection.json"))
    for path in (original, derived, reflection, runtime_reflection):
        data = path.read_bytes()
        files.append(dict(path=str(path), bytes=len(data), sha256=hashlib.sha256(data).hexdigest()))
    # Production checks the full physical interfaces before creation. Bind both
    # saved reflections to the fixed stage and entry point of this workload.
    for path in (reflection, runtime_reflection):
        details = read_json(path)["types"]["interfaces"]["component"]["decorations"]
        if (details["rendering.shader.stage"], details["rendering.shader.entry_point"],
                details["rendering.shader.target"]) != (stage, entry, "vulkan_1_1"):
            raise ValueError(f"wrong reflection in {path}")
        if stage == "compute" and [details[f"rendering.spirv.execution.LocalSize.{axis}"]
                                   for axis in "xyz"] != ["64", "1", "1"]:
            raise ValueError(f"wrong compute workgroup in {path}")

    source, module = original.read_bytes(), derived.read_bytes()
    words = struct.unpack(f"<{len(source) // 4}I", source)
    if len(words) < 5 or words[0] != 0x07230203:
        raise ValueError(f"invalid {stage} SPIR-V header")
    retained = list(words[:5])
    position = 5
    annotations = extensions = 0
    while position < len(words):
        count, opcode = words[position] >> 16, words[position] & 0xffff
        if not count or position + count > len(words):
            raise ValueError(f"invalid {stage} SPIR-V instruction at {position}")
        if opcode in (5632, 5633):  # OpDecorateStringGOOGLE, OpMemberDecorateStringGOOGLE
            index = 2 if opcode == 5632 else 3
            if count <= index + 1 or words[position + index] not in (5635, 5636):
                raise ValueError(f"unexpected {stage} string decoration")
            annotations += 1
        elif opcode == 10:  # OpExtension
            name = source[(position + 1) * 4:(position + count) * 4].rstrip(b"\0")
            if name not in (b"SPV_GOOGLE_hlsl_functionality1", b"SPV_GOOGLE_user_type", b"SPV_GOOGLE_decorate_string"):
                raise ValueError(f"unexpected {stage} extension {name!r}")
            extensions += 1
        else:
            retained.extend(words[position:position + count])
        position += count
    if not annotations or not extensions or struct.pack(f"<{len(retained)}I", *retained) != module:
        raise ValueError(f"unexpected {stage} SPIR-V changes")
    return (f"original {artifact_hash(source)} runtime {artifact_hash(module)} "
            f"words {len(words)} {len(retained)} removed {annotations} {extensions}")


def fixed_pipeline(record, ordered, runtime, args, read_json):
    compute = args.suite == "compute-native"
    stages = (("compute", "compute_u32"),) if compute else (("vertex", "triangle_vs"), ("fragment", "triangle_ps"))
    calls = 4 if compute else 5
    bundle = runtime / ("stage1c1-compute.bundle" if compute else "stage1b2-triangle.bundle")
    data = bundle.read_bytes()
    key = "compute" if compute else "pipeline"
    record[key + "_input"] = dict(path=str(bundle), producer=str(args.pipeline_sources.resolve()),
                                    sha256=hashlib.sha256(data).hexdigest())
    if not data or data != args.pipeline_sources.read_bytes():
        raise ValueError("fixed shader bundle differs from producer")

    pipeline_events = set()

    def one(prefix, pattern):
        matches = list(re.finditer(rf"Vulkan {prefix} {pattern}$", ordered, re.M))
        if len(matches) != 1 or ordered.count(f"Vulkan {prefix} ") != 1:
            raise ValueError(f"missing or inconsistent {prefix}")
        if prefix.startswith("pipeline "):
            pipeline_events.add(matches[0].start())
        return matches[0]

    opened = one("device consumed grant", r"token ([1-9]\d*) instance ([1-9]\d*) device ([1-9]\d*) grant ([1-9]\d*)")
    token, instance, device, grant = opened.groups()
    identity = f"instance {instance} device {device}"
    returned = one("device published return", f"token {token} {identity} grant {grant}")
    consumed = one("device consumed return", f"token {token} {identity} grant {grant}")
    destroyed = one("destroyed device", identity)
    released = one("destroyed instance", r"owner [1-9]\d*")
    recipe = one("pipeline recipe", rf"resource ([1-9]\d*) version {int(not compute)} format (\d+) "
                 rf"presentation {int(not compute and args.profile == 'presentation')} source {artifact_hash(data)} "
                 r"owner [1-9]\d* capture [1-9]\d* local [1-9]\d*")
    resource = recipe[1]
    if recipe[2] not in (("0",) if compute else ("50", "43", "44", "37")):
        raise ValueError("unexpected pipeline colour format")
    record["pipeline_binding"] = dict(instance=int(instance), device=int(device), grant=int(grant), resource=int(resource))

    # Prep logs each submission before collecting its completion. Rendering's
    # reply log can race the consumer after a successful FIFO write.
    prep = [opened, one("pipeline fixture input", r"loaded (?:true|1) preparation 0"), recipe]
    batches = record["pipeline_batches"] = []
    for index in range(len(stages) + 1):
        phase = 6 if index < len(stages) else 7
        job = f"resource {resource} phase {phase} stage {index}"
        submitted = one(f"pipeline batch {job}", r"submission ([01])")
        batches.append((resource, str(phase), str(index), submitted[1]))
        prep.extend((submitted, one(f"pipeline completion {job}", "outcome 0")))
    item = f"{identity} resource {resource}"
    modules = one("pipeline modules released", f"resource {resource} native 1 calls {calls}")
    terminal = one("pipeline terminal", rf"correlation 1 resource {resource} outcome 0 created (?:true|1) "
                   rf"accepted (?:true|1) native 1 calls {calls}")
    prep.extend((modules, one("pipeline published resource kind 0", item),
                 one("pipeline consumed resource kind 1", item), terminal))
    files = record[key + "_artifacts"] = []
    for index, (stage, entry) in enumerate(stages):
        derivation = check_stage(runtime, stage, entry, read_json, files)
        prep.append(one(f"pipeline artifact stage {index}", derivation))
    ready = prep[-1]
    withdraw = one("pipeline published resource kind 3", item)
    retired = one("pipeline consumed resource kind 4", item)
    prep.extend((withdraw, retired, one("pipeline fixture settled", identity), returned))
    destruction = one("pipeline destroyed", f"resource {resource} {identity}")
    owner = (modules, one("pipeline replied resource kind 1", item), destruction,
             one("pipeline replied resource kind 4", item), consumed, destroyed, released)
    for sequence in (prep, owner):
        if any(before.start() >= after.start() for before, after in zip(sequence, sequence[1:])):
            raise ValueError("pipeline preparation or retirement out of order")
    if not ready.start() < destruction.start() < retired.start() < consumed.start():
        raise ValueError("pipeline destruction outside accepted lifetime")
    if ordered.count("Vulkan pipeline ") != len(pipeline_events):
        raise ValueError("unexpected extra pipeline events")
    if compute:
        # Both operations must fit inside the accepted pipeline's lifetime.
        use = ordered[ready.end():min(withdraw.start(), destruction.start())]
        if use.count("Vulkan compute fixture ") != 6 or ordered.count("Vulkan compute fixture ") != 6:
            raise ValueError("compute events outside the pipeline lifetime")


def qualify(record, ordered, runtime, args, read_json):
    checks = {}
    try:
        fixed_pipeline(record, ordered, runtime, args, read_json)
        checks["fixed_pipeline"] = True
    except (OSError, KeyError, TypeError, ValueError, struct.error) as error:
        record["pipeline_error"] = str(error)
        checks["fixed_pipeline"] = False
    checks["no_google_device_enablement"] = not re.search(r"Vulkan device enabled extension .*GOOGLE", ordered)
    created = re.findall(r"Vulkan created device instance (\d+) device (\d+) owner \d+ capture \d+ local \d+ purposes (\d+) maintenance (\d+) queues (\d+)", ordered)
    destroyed = re.findall(r"Vulkan destroyed device instance (\d+) device (\d+)", ordered)
    requests = re.findall(r"Vulkan device creation request instance (\d+) device (\d+) core features zero maintenance (\d+) extensions (\d+)", ordered)
    enabled = re.findall(r"Vulkan device enabled extension (\S+)", ordered)
    record["pipeline_device"] = dict(created=created, destroyed=destroyed, requests=requests, enabled_extensions=enabled)
    checks["one_device_lifetime"] = (len(created) == len(destroyed) == len(requests) == 1
        and created[0][:2] == destroyed[0] == requests[0][:2])
    if args.profile == "core" or args.suite == "compute-native":
        checks["minimal_device"] = (len(requests) == 1 and requests[0][2:] == ("0", "0") and not enabled)
    else:
        checks["presentation_device"] = (len(requests) == 1 and requests[0][2:] == ("1", "2") and len(enabled) == 2
            and "VK_KHR_swapchain" in enabled
            and bool({"VK_KHR_swapchain_maintenance1", "VK_EXT_swapchain_maintenance1"} & set(enabled)))
    if args.profile == "core":
        checks["headless_no_wsi"] = not re.search(r"Vulkan (?:device )?enabled extension .*surface|Vulkan window created", ordered)
    record["pipeline_checks"] = checks
    record["passed"] &= all(checks.values())
