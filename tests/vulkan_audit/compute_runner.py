# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)
"""Qualify the production workers' fixed headless compute and readback fixture."""

import hashlib
import re
import struct

import session_runner


def check_report_tail(raw, report):
    # Match the contiguous tail of this build's SComputeReport. The preceding
    # execution and selection structures remain opaque. Fields omitted from
    # JSON must describe successful readback and verification without cancel
    # or cleanup failure.
    tail = struct.pack(
        "<6Q7I2i256I16I",
        report["operation"], report["resource"], report["device_grant"],
        report["allocation_bytes"], report["alignment"], report["atom_bytes"],
        report["type_bits"], report["memory_type"], report["memory_flags"], report["memory_heap"],
        report["outcome"], report["first_call"], 0, report["first_native"], 0,
        *report["values"],
        report["values_valid"], report["checked"], report["mismatches"], report["first_mismatch"],
        report["first_expected"], report["first_actual"], report["readback_attempted"], 1,
        1, report["verification_passed"], 0, report["buffer_returned"], report["cleanup_complete"],
        report["coherent"], report["dedicated_required"], report["dedicated_preferred"])
    # The supported native builds align the initial uint64_t and the report
    # boundary to eight bytes. Never require a particular padding byte value.
    padding = (-len(tail)) & 7
    end = len(raw) - padding
    if (len(raw) & 7) or end <= len(tail) or raw[end - len(tail):end] != tail:
        raise ValueError("binary SComputeReport tail contradicts the successful JSON report")


def qualify(record, ordered, runtime, args, read_json):
    checks = {}
    reports = []
    expected = []
    binding = record.get("pipeline_binding", {})
    for ordinal in (1, 2):
        path = runtime / f"compute-result-{ordinal}.json"
        binary = runtime / f"compute-result-{ordinal}.bin"
        try:
            report = read_json(path)
            assert isinstance(report, dict)
            assert all(type(value) is int for key, value in report.items() if key not in ("uuid", "values"))
            assert report["operation"] == ordinal
            assert report["resource"] == binding["resource"] and report["device_grant"] == binding["grant"]
            assert report["outcome"] == report["execution_outcome"] == 0
            assert report["first_call"] == report["first_native"] == 0
            assert report["submissions"] == report["completions"] == 1
            assert report["buffer_use_quiescent"] == report["execution_cleanup_complete"] == 1
            assert report["allocation_bytes"] >= 1024 and report["alignment"] > 0
            assert 0 <= report["memory_type"] < 32 and 0 <= report["memory_heap"] < 16
            assert 0 < report["type_bits"] <= 0xffffffff and report["type_bits"] & (1 << report["memory_type"])
            assert 0 < report["memory_flags"] <= 0xffffffff and report["memory_flags"] & 2
            assert report["coherent"] == int(bool(report["memory_flags"] & 4))
            assert report["dedicated_required"] in (0, 1) and report["dedicated_preferred"] in (0, 1)
            assert report["atom_bytes"] > 0
            assert report["values_valid"] == 1 and report["checked"] == 256
            assert report["mismatches"] == 0 and report["first_mismatch"] == 0xffffffff
            assert report["first_expected"] == report["first_actual"] == 0
            assert report["readback_attempted"] == report["verification_passed"] == 1
            assert report["buffer_returned"] == report["cleanup_complete"] == 1
            values = report["values"]
            assert all(type(value) is int for value in values) and values == [(3 * i) + 7 for i in range(256)]
            raw = binary.read_bytes()
            check_report_tail(raw, report)
            metadata = {
                "json": str(path), "json_sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
                "binary": str(binary), "binary_bytes": len(raw), "binary_sha256": hashlib.sha256(raw).hexdigest(),
                "operation": ordinal, "family": report["family"], "coherent": report["coherent"],
                "uuid": report["uuid"], "device_grant": report["device_grant"], "resource": report["resource"]}
            reports.append(metadata)
            expected.extend((
                f"start ordinal {ordinal} resource {report['resource']} outcome 0",
                f"terminal ordinal {ordinal} operation {ordinal} resource {report['resource']} outcome 0 execution 0",
                f"evidence family {report['family']} submissions 1 completions 1 cleanup 1 returned 1 checked 256 mismatches 0"))
        except (OSError, KeyError, TypeError, AssertionError, ValueError, struct.error) as error:
            record.setdefault("compute_errors", []).append(f"{path}: {type(error).__name__}: {error}")
    record["compute_reports"] = reports
    checks["two_exact_reports"] = len(reports) == 2
    if len(reports) == 2:
        checks["fresh_buffer_reused_pipeline"] = (
            reports[0]["resource"] == reports[1]["resource"] and
            reports[0]["device_grant"] == reports[1]["device_grant"] and
            reports[0]["family"] == reports[1]["family"] and
            reports[0]["uuid"] == reports[1]["uuid"] and
            reports[0]["operation"] != reports[1]["operation"] and
            reports[0]["binary_bytes"] == reports[1]["binary_bytes"] and
            reports[0]["binary_sha256"] != reports[1]["binary_sha256"])
    checks["worker_events"] = len(reports) == 2 and re.findall(r"Vulkan compute fixture (.+)$", ordered, re.M) == expected
    if args.device_uuid:
        checks["requested_uuid"] = len(reports) == 2 and all(report["uuid"] == args.device_uuid.lower() for report in reports)
    if args.validation != "off" and "linux_validation" not in record:
        checks.update(session_runner.qualify_validation(record, runtime))
    record["compute_checks"] = checks
    record["passed"] &= all(checks.values())
