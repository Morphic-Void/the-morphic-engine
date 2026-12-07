# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)

"""Compile a private copy of the current file algorithm with explicit native faults.

This is controlled evidence, not a claim that every native fault was reproduced.
Production code and binaries have no injected callbacks or diagnostic switches.
"""

import argparse
import hashlib
import json
import os
import re
from collections import Counter
from pathlib import Path
import subprocess
import time


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--core", type=Path, required=True)
    parser.add_argument("--utf", type=Path, required=True)
    parser.add_argument("--compiler", default="g++")
    parser.add_argument("--configuration", choices=("Debug", "Release"), default="Debug")
    parser.add_argument("--arch", choices=("x64", "x86"), default="x64")
    parser.add_argument("--devcmd", type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[2]
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    source = root / "foundation/platform/filesystem/file.cpp"
    worker = root / "host/runtime/workers/host_worker_thread.cpp"
    harness = Path(__file__).with_name("native_faults.cpp")
    replacements = {
        "bool queryFileSize(const char*": "bool controlledQueryFileSize(const char*",
        "bool loadFileInto(": "bool controlledLoadFileInto(",
        "CByteBuffer loadFile(": "CByteBuffer controlledLoadFile(",
        "loadFileDetailed(": "controlledLoadFileDetailed(",
        "bool saveFile(": "bool controlledSaveFile(",
        "openFile(": "file_faults::open(",
        "queryFileSizeWide(": "file_faults::size(",
        "std::fread(": "file_faults::read(",
        "std::fgetc(": "file_faults::end(",
        "std::ferror(": "file_faults::error(",
        "std::fclose(": "file_faults::close(",
        "std::fwrite(": "file_faults::write(",
        "std::fflush(": "file_faults::flush(",
        "renameFile(": "file_faults::replace(",
        "removeFile(": "file_faults::remove(",
    }
    algorithm = source.read_text(encoding="utf-8")
    for before, after in replacements.items():
        if before not in algorithm:
            raise RuntimeError(f"Production seam changed: {before}")
        algorithm = algorithm.replace(before, after)
    generated = output / "controlled.cpp"
    worker_text = worker.read_text(encoding="utf-8")
    save_case = worker_text.index("case k_type_id_v<FileSaveRequest>.raw_value():")
    report_start = worker_text.index("                    if (!result.success)", save_case)
    report_end = worker_text.index("                    const auto outbound_msg", report_start)
    reporting = worker_text[report_start:report_end]
    generated.write_text('#include "tests/support/test_allocator.cpp"\n' + harness.read_text(encoding="utf-8")
                         .replace("// MORPHIC_FILE_UNDER_TEST", algorithm)
                         .replace("// MORPHIC_SAVE_REPORT_UNDER_TEST", reporting),
                         encoding="utf-8", newline="\n")
    debug = args.configuration == "Debug"
    definitions = (["_DEBUG", "MV_DEVELOPMENT_BUILD=1", "MV_DEBUG_DEVELOPMENT_BUILD=1", "MV_COMPILED_INFORMATION_LEVEL=3"]
                   if debug else ["NDEBUG", "MV_DEVELOPMENT_BUILD=0", "MV_DEBUG_DEVELOPMENT_BUILD=0", "MV_COMPILED_INFORMATION_LEVEL=1"])
    binary = output / ("native_faults.exe" if os.name == "nt" else "native_faults")
    core, utf = args.core.resolve(), args.utf.resolve()
    if os.name == "nt":
        if args.devcmd is None:
            raise RuntimeError("Windows requires the existing Visual Studio developer environment")
        compile_command = ["cl", "/nologo", "/std:c++17", "/utf-8", "/EHs-c-", "/D_HAS_EXCEPTIONS=0",
                           "/MDd" if debug else "/MD", f"/I{root}", f"/I{root / 'foundation'}",
                           *[f"/D{value}" for value in definitions], str(generated), str(core), str(utf),
                           f"/Fe:{binary}", f"/Fo:{output / 'controlled.obj'}", "/link", "User32.lib", "Synchronization.lib"]
        build_script = output / "build.cmd"
        build_script.write_bytes((f'@echo off\r\ncall "{args.devcmd}" -no_logo -host_arch=x64 -arch={args.arch} >nul\r\n'
                                  'if errorlevel 1 exit /b %errorlevel%\r\n' + subprocess.list2cmdline(compile_command) +
                                  '\r\nexit /b %errorlevel%\r\n').encode("utf-8"))
        command = ["cmd", "/d", "/c", str(build_script)]
    else:
        command = [args.compiler, "-std=c++17", "-fno-exceptions", "-pthread", "-I", str(root), "-I", str(root / "foundation"),
                   *[f"-D{value}" for value in definitions], str(generated), str(core), str(utf), "-ldl", "-o", str(binary)]
    record = {"classification": "controlled compiled-source faults", "source_sha256": digest(source),
              "harness_sha256": digest(harness), "generated_sha256": digest(generated),
              "worker_sha256": digest(worker), "worker_reporting_sha256": hashlib.sha256(reporting.encode("utf-8")).hexdigest(),
              "core_sha256": digest(core), "utf_sha256": digest(utf), "substitutions": replacements,
              "build_command": command, "configuration": args.configuration, "arch": args.arch}
    with (output / "build.log").open("wb") as log:
        completed = subprocess.run(command, cwd=root, stdout=log, stderr=subprocess.STDOUT, timeout=120, check=False)
    record["build_exit"] = completed.returncode
    if completed.returncode == 0:
        record["binary_sha256"] = digest(binary)
        run = [str(binary), str(output / "isolated-target.bin")]
        record["run_command"] = run
        started = time.monotonic()
        with (output / "console.log").open("wb") as log:
            try:
                result = subprocess.run(run, cwd=root, stdout=log, stderr=subprocess.STDOUT, timeout=30, check=False)
                record["run_exit"] = result.returncode
            except subprocess.TimeoutExpired:
                record["run_exit"] = None
                record["failure"] = "30-second watchdog; no quiescence inferred"
        record["elapsed_seconds"] = time.monotonic() - started
        if record["run_exit"] == 0:
            event_log = output / "isolated-target.bin.events.log"
            direct_log = output / "isolated-target.bin.direct.log"
            emitted = event_log.read_text(encoding="utf-8") + direct_log.read_text(encoding="utf-8")
            # EFileSaveOperation write=3, flush=4, close=5; errno domain=1.
            # ENOSPC/EIO/EACCES have these values on the qualified Windows/Linux targets.
            expected = Counter({
                "File save secondary: primary 3/1/28; secondary 5/1/5; remove 1/13": 1,
                "File save secondary: primary 3/1/28; secondary 4/1/5; remove 0/0": 1,
                "File save secondary: primary 3/1/28; secondary 4/1/5; remove 1/13": 1,
            })
            actual = Counter(re.findall(r"File save secondary:[^\r\n]*", emitted))
            primary_count = emitted.count("File save failed:")
            record["logging"] = {"expected_secondary": dict(expected), "actual_secondary": dict(actual),
                                 "expected_primary_count": 7, "actual_primary_count": primary_count,
                                 "event_sha256": digest(event_log), "direct_sha256": digest(direct_log),
                                 "passed": actual == expected and primary_count == 7}
    (output / "result.json").write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(record, indent=2), flush=True)
    return 0 if record.get("run_exit", 1) == 0 and record.get("logging", {}).get("passed", False) else 1


if __name__ == "__main__":
    raise SystemExit(main())
