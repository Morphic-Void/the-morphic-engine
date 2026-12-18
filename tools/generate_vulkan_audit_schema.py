# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)
"""Regenerate the fixed version-1 audit schema from its explicit reviewed mappings."""

from pathlib import Path
import json
import re

ROOT = Path(__file__).resolve().parents[1]
SCALARS = dict(U8="u8", U32="u32", I32="i32", I64="i64", U64="u64", SIZE="u64", BOOL="b8", F32="f32")
COUNTS = dict(VK_UUID_SIZE=16, VK_LUID_SIZE=8)


def generate():
    structures = {}
    for line in (ROOT / "rendering/runtime/vulkan/audit/vulkan_audit_members.def").read_text().splitlines():
        match = re.fullmatch(r"AUDIT_(\w+)\((.*)\)", line)
        if not match:
            continue
        kind, args = match.groups()
        args = args.split(", ")
        if kind == "BEGIN":
            members = []
            structures[args[1]] = dict(members=members)
        elif kind == "END":
            continue
        else:
            if kind == "ARRAY":
                typ = dict(element=SCALARS[args[1]], count=COUNTS.get(args[2], int(args[2]) if args[2].isdigit() else None))
                assert typ["count"]
            elif kind == "STRUCT":
                typ = args[1]
            elif kind == "TEXT":
                typ = dict(kind="text")
            else:
                typ = SCALARS[kind]
            members.append({args[0]: dict(type=typ)})

    def record(name, fields):
        structures[name] = dict(members=[{key: dict(type=value)} for key, value in fields])

    def span(name):
        return dict(kind="span", element=name)

    text = dict(kind="text")
    record("VulkanAuditBounds", [(key, "u32") for key in
           ("attempts", "devices", "queues", "layers", "extensions", "aggregate_extensions", "calls")])
    record("VulkanAuditDiagnostic", [("severity", "u32"), ("type", "u32"), ("id", "i32"), ("name", text), ("text", text)])
    record("VulkanAuditLayer", [("name", text), ("description", text), ("spec_version", "u32"),
                               ("implementation_version", "u32"), ("enabled", "b8")])
    record("VulkanAuditExtension", [("device", "u32"), ("source", "u32"), ("name", text),
                                   ("spec_version", "u32"), ("enabled_instance", "b8")])
    record("VulkanAuditFormat", [("format", "u32"), ("properties", "VulkanAuditFormatProperties")])
    record("VulkanAuditQuery", [("subject", "u32"), ("kind", "VulkanAuditQueryKind"),
                               ("status", "VulkanAuditQueryStatus"), ("path", "VulkanAuditQueryPath"),
                               ("has_vk_result", "b8"), ("vk_result", "i32"), ("limit", "u32"),
                               ("requested", "u64"), ("allowed", "u64"), ("diagnostic", text)])
    record("VulkanAuditAssociation", [("device", "u32"), ("platform_adapter", "u32"), ("match", "u32"),
                                     ("luid", dict(element="u8", count=8)), ("node_mask", "u32")])
    record("VulkanAuditDevice", [
        ("id", "u32"), ("effective_api", "u32"), ("baseline", "b8"),
        ("properties", span("VulkanAuditPhysicalDeviceProperties")),
        ("features", span("VulkanAuditPhysicalDeviceFeatures")),
        ("identity_queried", "b8"), ("identity", "VulkanAuditPhysicalDeviceIDProperties"),
        ("drm_queried", "b8"), ("drm", "VulkanAuditPhysicalDeviceDrmPropertiesEXT"),
        ("pci_queried", "b8"), ("pci", "VulkanAuditPhysicalDevicePCIBusInfoPropertiesEXT"),
        ("driver_queried", "b8"), ("driver", "VulkanAuditPhysicalDeviceDriverProperties"),
        *[(key, "b8") for key in ("maintenance_queried", "maintenance", "khr_maintenance", "ext_maintenance", "swapchain", "khr_dependencies", "ext_dependencies",
                                  "google_hlsl", "google_user_type", "non_semantic", "spirv14", "float_controls")],
        ("queues", span("VulkanAuditQueueFamilyProperties")), ("memory_heaps", span("VulkanAuditMemoryHeap")),
        ("memory_types", span("VulkanAuditMemoryType")), ("extensions", span("VulkanAuditExtension")),
        ("formats", span("VulkanAuditFormat"))])
    record("RenderingAuditHeader", [
        ("version", "u32"), ("profile", "RenderingAuditProfile"), ("owner", "u64"), ("capture", "u64"),
        ("begin_ns", "u64"), ("end_ns", "u64"), ("clock", "RenderingAuditClock"),
        ("inventory_complete", "b8"), ("platform_status", "VulkanAuditQueryStatus"),
        ("platform_provider", "u64"), ("platform_capture", "u64"), ("platform_revision", "u64"),
        *[(key, "u32") for key in ("platform_service_status", "platform_last_update", "platform_failure_stage",
                                   "platform_failure_reason", "platform_error_domain", "platform_native_error")],
        ("platform_in_progress", "b8"), ("platform_completed_capture", "u64"),
        ("loader_api", "u32"), ("instance_api", "u32"), ("application_ceiling", "u32"),
        ("instance_profile", "u32"), ("validation_mode", "u32"), ("enabled_khr", "b8"), ("enabled_ext", "b8"),
        ("native_calls", "u32"), ("bounds", "VulkanAuditBounds"), ("library_name", text), ("library_path", text),
        *[(key, "u32") for key in ("bootstrap_calls", "layer_attempts", "global_attempts", "validation_attempts")],
        *[(key, "u64") for key in ("diagnostic_total", "diagnostic_errors", "diagnostic_truncated", "diagnostic_dropped", "diagnostic_invalid_text", "diagnostic_pending")],
        ("diagnostics", span("VulkanAuditDiagnostic")),
        ("devices", span("VulkanAuditDevice")), ("layers", span("VulkanAuditLayer")),
        ("extensions", span("VulkanAuditExtension")), ("queries", span("VulkanAuditQuery")),
        ("associations", span("VulkanAuditAssociation"))])
    enums = {}
    for name, values, start in [
        ("RenderingAuditProfile", ["vulkan_device_audit_v1"], 1),
        ("RenderingAuditClock", ["system_awake_ns"], 1),
        ("VulkanAuditQueryStatus", ["success", "unsupported", "unavailable", "not_requested", "failed", "limited"], 1),
        ("VulkanAuditQueryKind", ["bootstrap", "devices", "properties", "features", "identity", "driver", "maintenance",
                                  "queues", "memory", "extensions", "formats", "shaders", "surface", "image", "budget"], 1),
        ("VulkanAuditQueryPath", ["none", "legacy", "core11", "core12", "core13", "khr", "ext", "observation"], 0)]:
        enums[name] = dict(storage="u32", values={key: i for i, key in enumerate(values, start)})
    value = dict(types=dict(enumerations=enums, structures=structures))
    output = '// Fixed version-1 Rendering audit declarations. Regenerate with tools/generate_vulkan_audit_schema.py.\n'
    payload = json.dumps(value, indent=2) + '\n'
    # MSVC limits the length of one literal, independently of the final array.
    output += '\n'.join('R"schema(' + payload[i:i + 8000] + ')schema"' for i in range(0, len(payload), 8000)) + '\n'
    (ROOT / "rendering/runtime/vulkan/audit/vulkan_audit_types.inl").write_text(output, encoding="utf-8", newline="\n")


if __name__ == "__main__":
    generate()
