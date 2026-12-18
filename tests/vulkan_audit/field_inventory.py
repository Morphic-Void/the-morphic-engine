# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)
"""Independently compare the fixed mappings/schema to the pinned native member declarations."""

from pathlib import Path
import hashlib
import json
import re
import sys

ROOT = Path(__file__).resolve().parents[2]
NATIVE = ROOT / "build/dependencies/vulkan-headers/include/vulkan/vulkan_core.h"
STRUCTS = (
    "VkExtent3D", "VkPhysicalDeviceLimits", "VkPhysicalDeviceSparseProperties", "VkPhysicalDeviceProperties",
    "VkPhysicalDeviceFeatures", "VkQueueFamilyProperties", "VkMemoryHeap", "VkMemoryType", "VkConformanceVersion",
    "VkPhysicalDeviceIDProperties", "VkPhysicalDeviceDrmPropertiesEXT", "VkPhysicalDevicePCIBusInfoPropertiesEXT",
    "VkPhysicalDeviceDriverProperties", "VkFormatProperties",
)
TYPE_MAP = {
    "uint8_t": "u8", "uint32_t": "u32", "int32_t": "i32", "int64_t": "i64", "float": "f32", "size_t": "u64",
    "VkDeviceSize": "u64", "VkBool32": "b8", "VkSampleCountFlags": "u32", "VkQueueFlags": "u32",
    "VkMemoryHeapFlags": "u32", "VkMemoryPropertyFlags": "u32", "VkFormatFeatureFlags": "u32",
    "VkPhysicalDeviceType": "u32", "VkDriverId": "u32",
}


def expected():
    header = NATIVE.read_text(encoding="utf-8")
    constants = {name: int(value) for name, value in re.findall(r"#define\s+(VK_\w+)\s+(\d+)U?\b", header)}
    inventory = {}
    for name in STRUCTS:
        body = re.search(r"typedef struct " + name + r"\s*\{(.*?)\}\s*" + name + r";", header, re.S)[1]
        members = []
        for declaration in body.split(";")[:-1]:
            match = re.fullmatch(r"\s*(\w+)\s+(\w+)\s*(?:\[(\w+)\])?\s*", declaration)
            if match is None:
                assert "pNext" in declaration, declaration
                continue
            typ, member, count = match.groups()
            if member == "sType":
                continue
            result = TYPE_MAP.get(typ, "VulkanAudit" + typ[2:])
            if typ == "char":
                assert count
                result = dict(kind="text")
            elif count:
                result = dict(element=result, count=int(count) if count.isdigit() else constants[count])
            members.append({member: dict(type=result)})
        inventory["VulkanAudit" + name[2:]] = members
    return inventory


def verify_schema(schema, inventory):
    definitions = schema["types"]["structures"]
    for name, members in inventory.items():
        if definitions.get(name, {}).get("members") != members:
            raise ValueError(f"Pinned member name/type/width/order mismatch: {name}")
    normalized = {next(iter(member)): next(iter(member.values()))["type"]
                  for member in definitions["VulkanAuditDevice"]["members"]}
    for member, element in (("memory_heaps", "VulkanAuditMemoryHeap"), ("memory_types", "VulkanAuditMemoryType")):
        if normalized.get(member) != dict(kind="span", element=element):
            raise ValueError("Missing or changed normalized memory count/rows: " + member)


def memory_inventory():
    header = NATIVE.read_text(encoding="utf-8")
    body = re.search(r"typedef struct VkPhysicalDeviceMemoryProperties\s*\{(.*?)\}\s*VkPhysicalDeviceMemoryProperties;", header, re.S)[1]
    actual = [re.sub(r"\s+", " ", declaration.strip()) for declaration in body.split(";")[:-1]]
    expected_members = ["uint32_t memoryTypeCount", "VkMemoryType memoryTypes[VK_MAX_MEMORY_TYPES]",
                        "uint32_t memoryHeapCount", "VkMemoryHeap memoryHeaps[VK_MAX_MEMORY_HEAPS]"]
    if actual != expected_members:
        raise ValueError("Pinned memory-property inventory changed")
    return dict(native_members=actual, memoryTypeCount="memory_types.count", memoryTypes="memory_types rows",
                memoryHeapCount="memory_heaps.count", memoryHeaps="memory_heaps rows")


def verify_mapper(mapping, inventory):
    found = {}
    for line in mapping.splitlines():
        match = re.fullmatch(r"AUDIT_(\w+)\((.*)\)", line)
        if match is None:
            continue
        kind, arguments = match.groups()
        args = arguments.split(", ")
        if kind == "BEGIN":
            native, current = args
            assert current == "VulkanAudit" + native[2:]
            found[current] = []
        elif kind != "END":
            scalar = {"U8": "u8", "U32": "u32", "I32": "i32", "I64": "i64", "U64": "u64", "SIZE": "u64", "BOOL": "b8", "F32": "f32"}
            if kind == "STRUCT":
                typ = args[1]
            elif kind == "TEXT":
                typ = dict(kind="text")
            elif kind == "ARRAY":
                count = {"VK_UUID_SIZE": 16, "VK_LUID_SIZE": 8}.get(args[2])
                typ = dict(element=scalar[args[1]], count=count or int(args[2]))
            else:
                typ = scalar[kind]
            found[current].append({args[0]: dict(type=typ)})
    if found != inventory:
        raise ValueError("Native mapper differs from independently pinned field inventory")


def main():
    inventory = expected()
    memory = memory_inventory()
    text = (ROOT / "rendering/runtime/vulkan/audit/vulkan_audit_types.inl").read_text(encoding="utf-8")
    schema = json.loads("".join(re.findall(r'R"schema\((.*?)\)schema"', text, re.S)))
    mapping = (ROOT / "rendering/runtime/vulkan/audit/vulkan_audit_members.def").read_text(encoding="utf-8")
    verify_schema(schema, inventory)
    verify_mapper(mapping, inventory)
    negatives = 0
    for tampered in (mapping.replace("AUDIT_I64(primaryMajor)", "AUDIT_U64(primaryMajor)"),
                     mapping.replace("AUDIT_U32(pciDomain)\n", ""),
                     mapping.replace("AUDIT_U32(maxImageDimension1D)\n", ""),
                     mapping.replace("AUDIT_U32(maxImageDimension1D)", "AUDIT_I32(maxImageDimension1D)")):
        try:
            verify_mapper(tampered, inventory)
        except ValueError:
            negatives += 1
    for change in ("omit", "width"):
        tampered = json.loads(json.dumps(schema))
        members = tampered["types"]["structures"]["VulkanAuditPhysicalDeviceLimits"]["members"]
        if change == "omit":
            del members[0]
        else:
            members[0]["maxImageDimension1D"]["type"] = "u64"
        try:
            verify_schema(tampered, inventory)
        except ValueError:
            negatives += 1
    for change in ("omit_memory", "change_memory_element"):
        tampered = json.loads(json.dumps(schema))
        members = tampered["types"]["structures"]["VulkanAuditDevice"]["members"]
        if change == "omit_memory":
            members[:] = [member for member in members if "memory_types" not in member]
        else:
            next(member for member in members if "memory_types" in member)["memory_types"]["type"]["element"] = "VulkanAuditMemoryHeap"
        try:
            verify_schema(tampered, inventory)
        except ValueError:
            negatives += 1
    assert negatives == 8
    result = dict(native_header_sha256=hashlib.sha256(NATIVE.read_bytes()).hexdigest(), structures=inventory,
                  normalized_memory=memory, checked_members=sum(map(len, inventory.values())) + 4,
                  deliberate_mismatch_rejections=negatives)
    if len(sys.argv) == 2:
        Path(sys.argv[1]).write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8", newline="\n")
    print(f"VulkanAudit field inventory: {result['checked_members']} pinned members, {negatives} deliberate mismatches rejected")
    return 0


if __name__ == "__main__":
    sys.exit(main())
