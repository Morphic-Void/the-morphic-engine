# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)
"""Qualify the production workers' fixed headless compute and readback fixture."""

import hashlib
import re

import session_runner


def qualify(record, ordered, runtime, args, read_json):
    checks = {}
    reports = []
    for ordinal in (1, 2):
        path = runtime / f"compute-result-{ordinal}.json"
        binary = runtime / f"compute-result-{ordinal}.bin"
        try:
            report = read_json(path)
            assert binary.is_file() and binary.stat().st_size > 1024
            assert report["operation"] == ordinal
            assert report["outcome"] == report["execution_outcome"] == 0
            assert report["submissions"] == report["completions"] == 1
            assert report["buffer_use_quiescent"] == report["execution_cleanup_complete"] == 1
            assert report["allocation_bytes"] >= 1024 and report["alignment"] > 0
            assert report["memory_type"] < 32 and report["memory_heap"] < 16
            assert report["memory_flags"] & 2
            assert report["atom_bytes"] > 0
            assert report["values_valid"] == 1 and report["checked"] == 256
            assert report["mismatches"] == 0 and report["first_mismatch"] == 0xffffffff
            assert report["readback_attempted"] == report["verification_passed"] == 1
            assert report["buffer_returned"] == report["cleanup_complete"] == 1
            assert report["values"] == [(3 * i) + 7 for i in range(256)]
            metadata = {
                "json": str(path), "json_sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
                "binary": str(binary), "binary_sha256": hashlib.sha256(binary.read_bytes()).hexdigest(),
                "operation": ordinal, "family": report["family"], "coherent": report["coherent"],
                "uuid": report["uuid"], "device_grant": report["device_grant"], "resource": report["resource"]}
            reports.append(metadata)
        except (OSError, KeyError, TypeError, AssertionError, ValueError) as error:
            record.setdefault("compute_errors", []).append(f"{path}: {type(error).__name__}: {error}")
    record["compute_reports"] = reports
    checks["two_exact_reports"] = len(reports) == 2
    if len(reports) == 2:
        checks["fresh_buffer_reused_pipeline"] = (
            reports[0]["resource"] == reports[1]["resource"] and
            reports[0]["device_grant"] == reports[1]["device_grant"] and
            reports[0]["family"] == reports[1]["family"] and
            reports[0]["uuid"] == reports[1]["uuid"] and
            reports[0]["operation"] != reports[1]["operation"])
    starts = re.findall(r"Vulkan compute fixture start ordinal (\d+) resource (\d+) outcome (\d+)", ordered)
    terminals = re.findall(r"Vulkan compute fixture terminal ordinal (\d+) operation (\d+) resource (\d+) outcome (\d+) execution (\d+)", ordered)
    evidence = re.findall(r"Vulkan compute fixture evidence family (\d+) submissions (\d+) completions (\d+) cleanup (\d+) returned (\d+) checked (\d+) mismatches (\d+)", ordered)
    checks["worker_events"] = (len(starts) == len(terminals) == len(evidence) == len(reports) == 2 and
        all(start[0] == terminal[0] == terminal[1] == str(report["operation"]) and
            start[1] == terminal[2] == str(report["resource"]) and proof[0] == str(report["family"]) and
            start[2] == terminal[3] == terminal[4] == "0" and proof[1:5] == ("1", "1", "1", "1") and
            proof[5:] == ("256", "0") for start, terminal, proof, report in zip(starts, terminals, evidence, reports)))
    bundles = runtime / "stage1c1-compute.bundle"
    checks["exact_source_copy"] = bundles.read_bytes() == args.pipeline_sources.read_bytes()
    record["compute_input"] = {"path": str(bundles), "sha256": hashlib.sha256(bundles.read_bytes()).hexdigest(),
                               "producer": str(args.pipeline_sources.resolve())}
    artifacts = []
    for suffix in ("original.spv", "runtime.spv", "reflection.json", "runtime-reflection.json"):
        path = runtime / f"pipeline-compute-{suffix}"
        if not path.is_file():
            checks["pipeline_artifacts"] = False
            break
        artifacts.append({"path": str(path), "sha256": hashlib.sha256(path.read_bytes()).hexdigest()})
    else:
        checks["pipeline_artifacts"] = True
    record["compute_artifacts"] = artifacts
    checks["full_scope_clean"] = bool(re.search(r"Vulkan pipeline consumed resource kind 4 ", ordered)
        and re.search(r"Vulkan pipeline destroyed resource", ordered)
        and re.search(r"Vulkan destroyed device instance", ordered)
        and re.search(r"Vulkan destroyed instance owner", ordered))
    if args.device_uuid:
        checks["requested_uuid"] = len(reports) == 2 and all(report["uuid"] == args.device_uuid.lower() for report in reports)
    if args.validation != "off" and "linux_validation" not in record:
        checks.update(session_runner.qualify_validation(record, runtime))
    record["compute_checks"] = checks
    record["passed"] &= all(checks.values())
