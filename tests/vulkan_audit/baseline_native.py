# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)
"""Native Vulkan baseline first-use and real restart in an isolated Host state root."""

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
    parser.add_argument("--allow-linux-native", action="store_true", help="Opt in to Linux Core first-use and restart")
    parser.add_argument("--host", type=Path, required=True)
    parser.add_argument("--workers", type=int, choices=(1, 2), default=1)
    parser.add_argument("--validation", choices=("off", "required", "synchronisation"), default="required")
    parser.add_argument("--profile", choices=("core", "presentation"), default="core")
    parser.add_argument("--watchdog", type=int, default=120)
    parser.add_argument("--save-preparation", action="store_true", help="Retain an admitted save terminal until ordinary worker preparation")
    parser.add_argument("--output-directory", type=Path, required=True)
    args = parser.parse_args()
    linux = sys.platform == "linux" and args.allow_linux_native and args.profile == "core" and not args.save_preparation
    if (os.name != "nt" and not linux) or args.watchdog < 1:
        parser.error("Requires Windows or explicit Linux Core restart and a positive watchdog")
    suffix = ".so" if linux else ".dll"
    output = args.output_directory.resolve()
    output.mkdir(parents=True, exist_ok=False)
    runtime = output / "runtime"
    target = runtime / "development/logical-roots/state/baseline-integration.bsd"
    normal = run_tests.ROOT / "development/logical-roots/state/rendering_device_display_audit.bsd"
    normal_before = digest(normal) if normal.is_file() else None
    args.suite = "audit-native"
    args.shutdown = "none"
    results = dict(processes=[], binaries={}, inputs={}, normal_baseline_before=normal_before,
                   qualification="Native discovery and Host file replacement; isolated single writer, no universal durability claim.")
    for path in (args.host.resolve(), *(args.host.resolve().with_name(name + suffix) for name in
                 ("MorphicRendering", "MorphicPlatform", "MorphicExecutive", "MorphicAudio"))):
        results["binaries"][str(path)] = digest(path)
    for path in (Path(__file__).resolve(), Path(run_tests.__file__).resolve(),
                 run_tests.ROOT / "development/root-manifest.json", run_tests.ROOT / "development/bootstrap/modules.json"):
        results["inputs"][str(path)] = digest(path)
    saved = None
    labels = ("first-use",) if args.save_preparation else ("first-use", "restart")
    for label in labels:
        args.audit_selector = "baseline-stop" if args.save_preparation else ("baseline" if label == "first-use" else "baseline-refresh")
        args.audit_modes = ("current",) if label == "first-use" else ("refresh",)
        records = run_tests.native(args, output, args.watchdog, runtime, label)
        record = records[0]
        results["processes"].append(record)
        try:
            ordered = Path(record["ordered_log"]).read_text(encoding="utf-8")
            load = re.search(r"Vulkan baseline initial load (\d+) ready (false|true) generation 0 historical owner (\d+) capture (\d+)", ordered)
            loader = re.search(r"Vulkan loader requested", ordered)
            assert load and loader and load.start() < loader.start(), "first load/CPU inspection did not precede Vulkan load"
            assert load.groups()[:2] == (("2", "false") if label == "first-use" else ("1", "true")), "unexpected load disposition"
            assert re.search(r"Vulkan baseline admitted 13 correlation \d+ slot \d+ revision [1-9]\d*", ordered), "no actual save admission"
            outcome = 2 if args.save_preparation else 0
            terminal = re.search(rf"Vulkan baseline terminal correlation \d+ outcome {outcome} .* save 1 cleanup true", ordered)
            assert terminal, "no actual successful save settlement"
            if args.save_preparation:
                held = re.search(r"Vulkan baseline preparation fixture admitted correlation (\d+) revision (\d+) pending true", ordered)
                delayed = re.search(r"Vulkan baseline delayed save terminal consumed after close correlation (\d+)", ordered)
                prepared = list(re.finditer(r"Rendering worker prepared endpoint \d+ token \d+ aggregate \d+ status 0", ordered))
                assert held and delayed and held[1] == delayed[1] and held.start() < delayed.start() < terminal.start()
                assert len(prepared) == 2 and all(terminal.start() < event.start() for event in prepared)
                record.update(native_operations_controlled_scheduling=True, admitted_save_through_preparation=True)
            assert target.is_file() and not target.with_name(target.name + ".tmp").exists(), "target missing or sibling temporary retained"
            if label == "restart":
                restored = runtime / "baseline-loaded.bsd"
                assert restored.read_bytes() == saved, "CPU reload differs from exact prior process disk bytes"
                assert run_tests.read_json(runtime / "baseline-loaded.json") == run_tests.read_json(output / "first-use/saved.json"), "reloaded facts differ"
            folder = output / label
            folder.mkdir()
            for path in (*runtime.glob("*.bsd"), *runtime.glob("*.json")):
                shutil.copyfile(path, folder / path.name)
            shutil.copyfile(target, folder / "saved.bsd")
            current, refresh = runtime / "vulkan-audit-current.bsd", runtime / "vulkan-audit-refresh.bsd"
            saved = target.read_bytes()
            # A known-equal refresh can leave the current observation on disk.
            matched = current if current.is_file() and current.read_bytes() == saved else refresh
            assert matched.read_bytes() == saved, "disk bytes are not an exact adopted observation"
            shutil.copyfile(matched.with_suffix(".json"), folder / "saved.json")
            record.update(saved_sha256=digest(target), saved_observation=matched.name,
                          load_before_vulkan=True, exact_restart=(label == "restart"))
            record["artifacts"] = {str(path.relative_to(output)): digest(path) for path in sorted(folder.iterdir()) if path.is_file()}
        except (AssertionError, OSError, KeyError, ValueError) as error:
            record["passed"] = False
            record["baseline_failure"] = str(error)
        if not record["passed"]:
            break
    results["normal_baseline_after"] = digest(normal) if normal.is_file() else None
    results["normal_baseline_unchanged"] = results["normal_baseline_after"] == normal_before
    results["passed"] = len(results["processes"]) == len(labels) and results["normal_baseline_unchanged"] and all(row["passed"] for row in results["processes"])
    (output / "results.json").write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8", newline="\n")
    for record in results["processes"]:
        print(f"{'PASS' if record['passed'] else 'FAIL'} {record['console']} {record.get('baseline_failure', '')}")
    return 0 if results["passed"] else 1


if __name__ == "__main__":
    sys.exit(main())
