# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)

"""Exercise Rendering's XCB verifier on an authenticated disposable display."""

import argparse
import os
from pathlib import Path
import re
import select
import signal
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests/host_pump"))
from run_x11 import isolated


def run(binary, output, server_name):
    output.mkdir(parents=True, exist_ok=True)
    env = os.environ.copy()
    with isolated(server_name, env, output) as server, (output / "console.log").open("wb") as log:
        env["MORPHIC_TEST_XCB_DISPLAY"] = env["DISPLAY"]
        command = [binary, "--vulkan-audit", "xcb-client", f"--output-directory={output}", "--log-tag=xcb-client"]
        with subprocess.Popen(command, cwd=ROOT, env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, bufsize=0) as process:
            deadline = time.monotonic() + 30
            steps = [b"pause", b"resume"] * 2 + [b"disconnect"]
            passed = False
            try:
                while select.select([process.stdout], [], [], max(0, deadline - time.monotonic()))[0]:
                    line = process.stdout.readline()
                    if not line:
                        break
                    log.write(line)
                    print(line.decode(errors="replace").rstrip(), flush=True)
                    if line.strip() in (b"pause", b"resume", b"disconnect"):
                        if not steps or steps.pop(0) != line.strip():
                            raise RuntimeError("unexpected verification handshake")
                        if line.strip() == b"pause":
                            server.send_signal(signal.SIGSTOP)
                            if not os.WIFSTOPPED(os.waitpid(server.pid, os.WUNTRACED)[1]):
                                raise RuntimeError("isolated server did not pause")
                        elif line.strip() == b"resume":
                            server.send_signal(signal.SIGCONT)
                        else:
                            server.terminate()
                            server.wait(timeout=3)
                        process.stdin.write(b"!")
                    passed |= bool(re.fullmatch(rb"VulkanAudit: [1-9]\d* passed, 0 failed", line.strip()))
                if process.wait(timeout=2) or steps or not passed:
                    raise RuntimeError("XCB verification failed")
            finally:
                if process.poll() is None:
                    process.kill()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, required=True)
    parser.add_argument("--output-directory", type=Path, required=True)
    parser.add_argument("--server", choices=("Xephyr", "Xvfb"), default="Xvfb")
    args = parser.parse_args()
    run(args.binary.resolve(), args.output_directory.resolve(), args.server)
