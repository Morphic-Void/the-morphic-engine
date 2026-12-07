# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)
"""Observe ordinary startup with no explicit Vulkan/baseline request."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import sys

sys.dont_write_bytecode = True
import run_tests


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", type=Path, required=True)
    parser.add_argument("--workers", type=int, choices=(1, 2), default=1)
    parser.add_argument("--output-directory", type=Path, required=True)
    args = parser.parse_args()
    output = args.output_directory.resolve()
    output.mkdir(parents=True, exist_ok=False)
    runtime = output / "runtime"
    development = runtime / "development"
    development.mkdir(parents=True)
    manifest = run_tests.ROOT / "development/root-manifest.json"
    shutil.copyfile(manifest, development / manifest.name)
    for entry in json.loads(manifest.read_text(encoding="utf-8"))["roots"].values():
        (development / entry["source"]).mkdir(parents=True, exist_ok=True)
    (development / "logical-roots/dev-workspace/acceptance").mkdir(parents=True)
    image = Path("development/logical-roots/dev-source/test_input.tga")
    shutil.copyfile(run_tests.ROOT / image, runtime / image)
    shutil.copyfile(run_tests.ROOT / "development/bootstrap/modules.json", runtime / "modules.json")
    config = runtime / "bootstrap.cfg"
    config.write_text(f"module-inventory=modules.json\nhost-workers={args.workers}\nlog-tag=baseline-dormant\n"
                      "log-directory=development/logical-roots/test-logs\n", encoding="utf-8", newline="\n")
    environment = {key: value for key, value in os.environ.items() if not key.startswith("MORPHIC_VULKAN_")}
    record = dict(binaries={}, inputs={})
    extension = ".dll" if os.name == "nt" else ".so"
    for path in (args.host.resolve(), *(args.host.resolve().with_name(name + extension) for name in
                 ("MorphicRendering", "MorphicPlatform", "MorphicExecutive", "MorphicAudio"))):
        record["binaries"][str(path)] = digest(path)
    for path in (Path(__file__).resolve(), Path(run_tests.__file__).resolve(), manifest, runtime / "modules.json", config):
        record["inputs"][str(path)] = digest(path)
    record["process"] = run_tests.run([args.host.resolve(), config], runtime, output / "console.log", environment, 120)
    events = []
    for log in (development / "logical-roots/test-logs").glob("morphic_debug*.log"):
        for line in log.read_text(encoding="utf-8", errors="replace").splitlines():
            match = re.match(r"^\[(\d+)\]", line)
            if match:
                events.append((int(match[1]), line))
    ordered = "\n".join(line for _, line in sorted(events))
    (output / "ordered.log").write_text(ordered + "\n", encoding="utf-8", newline="\n")
    record["no_baseline_io_or_vulkan_load"] = not re.search(r"Vulkan (loader requested|baseline admitted|audit begin)", ordered)
    record["state_files"] = [str(path.relative_to(runtime)) for path in
                             sorted((development / "logical-roots/state").rglob("*")) if path.is_file()]
    prepared = list(re.finditer(r"Rendering worker prepared endpoint (\d+) token \d+ aggregate \d+ status 0", ordered))
    stops = list(re.finditer(r"Rendering worker stop endpoint (\d+) token \d+ preparation \d+", ordered))
    record["prepared_pair"] = (len(prepared) == len(stops) == 2 and
                               {m[1] for m in prepared} == {m[1] for m in stops} and
                               max(m.start() for m in prepared) < min(m.start() for m in stops))
    record["actual_joins"] = len(re.findall(r"Rendering worker destroyed instance \d+ endpoint \d+ native \d+ outstanding 0", ordered)) == 2 and \
        "Host: Module rendering service thread joined" in ordered
    record["passed"] = (record["process"]["exit_code"] == 0 and not record["process"]["timed_out"] and
                        record["no_baseline_io_or_vulkan_load"] and not record["state_files"] and
                        record["prepared_pair"] and record["actual_joins"])
    (output / "results.json").write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8", newline="\n")
    print(f"{'PASS' if record['passed'] else 'FAIL'} dormant startup: {output}")
    return 0 if record["passed"] else 1


if __name__ == "__main__":
    sys.exit(main())
