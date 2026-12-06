# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)
"""Qualify the stage 1A.2 bootstrap using isolated, watchdog-bounded processes."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
LIFETIME = ("retry", "native-text", "held-transition", "held-cancel", "held-prepare", "late-grant", "return-busy", "grant-lost", "return-lost",
            "held-loss", "owner-marker-first", "prep-marker-first", "terminal-peer")


def run(command, directory, log, environment, watchdog):
    started = time.monotonic()
    record = dict(command=[str(x) for x in command], cwd=str(directory), watchdog_seconds=watchdog,
                  timed_out=False, exit_code=None, console=str(log))
    with log.open("w", encoding="utf-8") as output:
        try:
            record["exit_code"] = subprocess.run(command, cwd=directory, env=environment, stdout=output,
                                                 stderr=subprocess.STDOUT, timeout=watchdog).returncode
        except subprocess.TimeoutExpired:
            record["timed_out"] = True
    record["elapsed_seconds"] = time.monotonic() - started
    return record


def native(args, output, watchdog):
    runtime = Path(tempfile.mkdtemp(prefix="native-", dir=output))
    development = runtime / "development"
    development.mkdir()
    manifest = ROOT / "development/root-manifest.json"
    shutil.copyfile(manifest, development / manifest.name)
    for entry in json.loads(manifest.read_text(encoding="utf-8"))["roots"].values():
        (development / entry["source"]).mkdir(parents=True, exist_ok=True)
    (development / "logical-roots/dev-workspace/acceptance").mkdir(parents=True, exist_ok=True)
    test_image = Path("development/logical-roots/dev-source/test_input.tga")
    shutil.copyfile(ROOT / test_image, runtime / test_image)
    shutil.copyfile(ROOT / "development/bootstrap/modules.json", runtime / "modules.json")
    config = runtime / "bootstrap.cfg"
    config.write_text(f"module-inventory=modules.json\nhost-workers={args.workers}\nlog-tag=vulkan-bootstrap\n"
                      "log-directory=development/logical-roots/test-logs\n", encoding="utf-8")
    environment = os.environ.copy()
    selector = f"{args.profile}-{args.validation}"
    environment["MORPHIC_VULKAN_BOOTSTRAP_TEST"] = selector
    record = run([args.host.resolve(), config], runtime, runtime / "console.log", environment, watchdog)
    record["selection"] = selector
    logs = sorted((development / "logical-roots/test-logs").glob("morphic_debug*.log"))
    events = []
    for log in logs:
        for line in log.read_text(encoding="utf-8", errors="replace").splitlines():
            match = re.match(r"^\[(\d+)\]", line)
            if match:
                events.append((int(match[1]), line))
    ordered = "\n".join(line for _, line in sorted(events))
    (runtime / "ordered.log").write_text(ordered + "\n", encoding="utf-8")
    record["logs"] = [str(log) for log in logs]
    checks = [r"Vulkan loader requested .+ resolved \S+", r"Vulkan API loader \d+ ceiling \d+ requested \d+",
              r"Vulkan created instance API \d+ validation (\S+) validate_sync (\d+) owner (\d+)",
              r"Vulkan published grant token (\d+) generation (\d+) grant ([1-9]\d*)",
              r"Vulkan returned protected vkEnumeratePhysicalDevices result 0",
              r"Vulkan published return token (\d+) generation (\d+) grant (\d+)",
              r"Vulkan consumed return token (\d+) generation (\d+) grant (\d+)",
              r"Vulkan destroyed instance owner (\d+)", r"Vulkan diagnostics total \d+ errors 0 dropped 0 truncated 0",
              r"Vulkan unloaded \S+ owner (\d+)", r"Rendering worker destroyed instance",
              r"Host: Module rendering service thread joined"]
    matches = [re.search(pattern, ordered) for pattern in checks]
    record["missing"] = [pattern for pattern, match in zip(checks, matches) if match is None]
    record["passed"] = False
    if not record["missing"]:
        # Peer log publication and consumption may race after a real FIFO write.
        identities = matches[3].groups() == matches[5].groups() == matches[6].groups()
        owner = matches[2][3] == matches[7][1] == matches[9][1]
        order = (matches[2].start() < matches[4].start() < matches[6].start() < matches[7].start() <
                 matches[9].start() < matches[10].start())
        validation = "off" if args.validation == "off" else "VK_LAYER_KHRONOS_validation"
        settings = matches[2][1] == validation and matches[2][2] == str(int(args.validation == "synchronisation"))
        enabled = set(re.findall(r"Vulkan enabled extension (\S+)", ordered))
        record["enabled_extensions"] = sorted(enabled)
        endpoints = re.findall(r"Rendering worker started instance (\d+) endpoint (\d+) native (\d+)", ordered)
        prepared = list(re.finditer(r"Rendering worker prepared endpoint (\d+) token \d+ aggregate \d+ status 0", ordered))
        stopped = list(re.finditer(r"Rendering worker stop endpoint (\d+) token \d+ preparation \d+", ordered))
        pair = len(endpoints) == len(prepared) == len(stopped) == 2
        if pair:
            ids = {endpoint for _, endpoint, _ in endpoints}
            pair = (len(ids) == 2 and ids == {m[1] for m in prepared} == {m[1] for m in stopped}
                    and max(m.start() for m in prepared) < min(m.start() for m in stopped))
            for instance, endpoint, native_id in endpoints:
                destroyed = re.search(rf"Rendering worker destroyed instance {instance} endpoint {endpoint} native {native_id} outstanding 0", ordered)
                joined = re.search(rf"Host: Module rendering service thread joined, endpoint {endpoint}\b", ordered)
                pair &= bool(destroyed and joined and destroyed.start() < joined.start())
                for action in ("published", "consumed"):
                    pair &= len(re.findall(rf"Rendering worker {action} RequestsClosed endpoint {endpoint} token \d+", ordered)) == 1
        record["prepared_pair_and_joined"] = pair
        profile = True
        if args.profile == "presentation":
            profile = {"VK_KHR_surface", "VK_KHR_win32_surface", "VK_KHR_get_surface_capabilities2"} <= enabled
            profile &= bool({"VK_KHR_surface_maintenance1", "VK_EXT_surface_maintenance1"} & enabled)
        record["passed"] = bool(record["exit_code"] == 0 and identities and owner and order and settings and profile and pair)
    return [record]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--suite", choices=("bootstrap-controlled", "bootstrap-lifetime", "bootstrap-native"), required=True)
    binary = parser.add_mutually_exclusive_group(required=True)
    binary.add_argument("--binary", type=Path)
    binary.add_argument("--host", type=Path)
    parser.add_argument("--profile", choices=("core", "presentation"), default="core")
    parser.add_argument("--validation", choices=("off", "required", "synchronisation"), default="off")
    parser.add_argument("--workers", type=int, choices=(1, 2), default=1)
    parser.add_argument("--watchdog", type=int)
    parser.add_argument("--output-directory", type=Path, required=True)
    args = parser.parse_args()
    real = args.suite == "bootstrap-native"
    if real != bool(args.host) or (args.watchdog is not None and args.watchdog < 1):
        parser.error("native requires --host, controlled and lifetime require --binary, and watchdog must be positive")
    output = args.output_directory.resolve()
    output.mkdir(parents=True, exist_ok=True)
    watchdog = args.watchdog or (120 if real else 30)
    if real:
        records = native(args, output, watchdog)
    else:
        records = []
        cases = LIFETIME if args.suite == "bootstrap-lifetime" else ("bootstrap", *LIFETIME)
        for case in cases:
            log = output / (case + ".log")
            record = run([args.binary.resolve(), "--vulkan-bootstrap", case,
                          f"--output-directory={output}", "--log-tag=vulkan-bootstrap"], ROOT, log, None, watchdog)
            record["passed"] = record["exit_code"] == 0 and bool(re.search(
                r"^VulkanBootstrap: [1-9]\d* passed, 0 failed$", log.read_text(encoding="utf-8", errors="replace"), re.M))
            records.append(record)
    executable = (args.host or args.binary).resolve()
    identities = {str(executable): hashlib.sha256(executable.read_bytes()).hexdigest()}
    if real:
        module = executable.with_name("MorphicRendering" + (".dll" if os.name == "nt" else ".so"))
        identities[str(module)] = hashlib.sha256(module.read_bytes()).hexdigest()
    (output / "results.json").write_text(json.dumps(dict(binaries=identities, processes=records), indent=2) + "\n", encoding="utf-8")
    for record in records:
        print(f"{'PASS' if record['passed'] else 'FAIL'} exit={record['exit_code']} timeout={record['timed_out']} {record['console']}")
    return 0 if all(record["passed"] for record in records) else 1


if __name__ == "__main__":
    sys.exit(main())
