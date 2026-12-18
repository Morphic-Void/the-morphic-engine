# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)
"""Check deliberate baseline field classifications against both current schemas."""

from copy import deepcopy
import hashlib
import json
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[2]
SCHEMAS = (ROOT / "rendering/runtime/vulkan/audit/vulkan_audit_types.inl", ROOT / "framework/platform/report_types.inl")
TABLE = ROOT / "rendering/runtime/vulkan/baseline/vulkan_baseline_fields.def"


def definitions():
    result = {}
    for path in SCHEMAS:
        types = json.loads("".join(re.findall(r'R"schema\((.*?)\)schema"', path.read_text(encoding="utf-8"), re.S)))["types"]
        for category in ("structures", "bit_structures"):
            for name, declaration in types.get(category, {}).items():
                assert name not in result
                result[name] = [next(iter(member)) for member in declaration["members"]]
    return result


def classifications(text):
    result = {}
    current = None
    for line in text.splitlines():
        line = line.strip()
        if not line or line.startswith("//"):
            continue
        begin = re.fullmatch(r"BASELINE_TYPE\((\w+)\)", line)
        member = re.fullmatch(r"BASELINE_FIELD\((\w+), (\w+), (value|identity|observation|collection)\)", line)
        if begin:
            if current or begin[1] in result:
                raise ValueError("Duplicate or nested classification")
            current = begin[1]
            result[current] = []
        elif member:
            if member[1] != current:
                raise ValueError("Field outside its type")
            result[current].append((member[2], member[3]))
        elif line == "BASELINE_END()" and current:
            current = None
        else:
            raise ValueError("Unrecognized classification: " + line)
    if current:
        raise ValueError("Unclosed classification")
    return result


def verify(schema, text):
    roles = classifications(text)
    if {name: [member for member, _ in fields] for name, fields in roles.items()} != schema:
        raise ValueError("Unclassified, missing, reordered or duplicate baseline field")
    return roles


def main():
    schema = definitions()
    text = TABLE.read_text(encoding="utf-8")
    roles = verify(schema, text)
    tests = []
    for type_name in ("VulkanAuditPhysicalDeviceLimits", "PlatformDisplayModeValue", "PlatformModeFields",
                      "VulkanAuditPhysicalDeviceDrmPropertiesEXT", "VulkanAuditPhysicalDevicePCIBusInfoPropertiesEXT"):
        changed = deepcopy(schema)
        changed[type_name].append("unclassified_new_fact")
        tests.append((changed, text))
    line = "BASELINE_FIELD(VulkanAuditExtent3D, width, value)"
    tests.extend((schema, changed) for changed in (
        text.replace(line, ""), text.replace(line, line + "\n" + line),
        text.replace(line, line.replace("value)", "unclassified)")),
        text.replace(line, line.replace("width,", "unknown_member,")),
        text.replace("BASELINE_TYPE(VulkanAuditExtent3D)", "BASELINE_TYPE(UnclassifiedType)")))
    rejected = 0
    for changed, table in tests:
        try:
            verify(changed, table)
        except ValueError:
            rejected += 1
    assert rejected == len(tests)
    result = dict(fields=sum(map(len, roles.values())), classifications=roles, rejected_mutations=rejected,
                  inputs={str(path.relative_to(ROOT)): hashlib.sha256(path.read_bytes()).hexdigest() for path in (*SCHEMAS, TABLE)})
    if len(sys.argv) == 2:
        Path(sys.argv[1]).write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8", newline="\n")
    print(f"Baseline field inventory: {result['fields']} classified fields, {rejected} deliberate mismatches rejected")
    return 0


if __name__ == "__main__":
    sys.exit(main())
