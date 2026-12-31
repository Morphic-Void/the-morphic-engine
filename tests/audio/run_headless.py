# Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
# License: MIT (see LICENSE file in repository root)
#
# Default to a private server with no sinks. Only the explicit verification
# mode also runs a stream on an isolated virtual sink and a failed connection.

import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time


def run(command, case=None, qualification=None, minutes=1):
    with tempfile.TemporaryDirectory(prefix="morphic-audio-") as temporary:
        directory = Path(temporary)
        socket = directory / "native"
        environment = dict(os.environ, PULSE_RUNTIME_PATH=temporary, PULSE_STATE_PATH=temporary,
                           PULSE_SERVER=f"unix:{socket}")
        environment.pop("PULSE_SINK", None)
        environment.pop("PULSE_SOURCE", None)
        environment.pop("MORPHIC_AUDIO_ALSA_PCM", None)
        if case:
            environment["MORPHIC_PRIVATE_PULSE"] = case
        if case == "absent":
            return subprocess.run(command, env=environment, timeout=20).returncode
        modules = []
        if case == "playback":
            # Pulse 16.1's idle null sink defaults to two-second blocks.
            # Keep virtual startup away from the production watchdog (50 ms blocks).
            modules.append("--load=module-null-sink sink_name=morphic_private rate=44100 channels=2 norewinds=1")
            environment["PULSE_SINK"] = "morphic_private"
            if qualification == "alsa":
                # No system configuration, default PCM or fallback. Use only
                # this server and sink even if the user has a desktop session.
                config = directory / "alsa.conf"
                config.write_text(
                    f'pcm.morphic_private {{ type pulse server "unix:{socket}" device "morphic_private" }}\n',
                    encoding="utf-8")
                environment["ALSA_CONFIG_PATH"] = str(config)
        # The private server needs only its native socket. Do not compete for
        # the user's session D-Bus name (or another concurrently running test).
        server_environment = dict(environment, DBUS_SESSION_BUS_ADDRESS=f"unix:path={directory / 'no-session-bus'}")
        with (directory / "server.log").open("w", encoding="utf-8") as log:
            server = subprocess.Popen([
                "pulseaudio", "-n", "--daemonize=no", "--use-pid-file=no",
                "--exit-idle-time=-1", "--disable-shm=yes",
                *modules,
                f"--load=module-native-protocol-unix socket={socket} auth-anonymous=1",
            ], env=server_environment, stdout=log, stderr=subprocess.STDOUT)
            try:
                for _ in range(100):
                    if socket.exists():
                        break
                    if server.poll() is not None:
                        raise RuntimeError((directory / "server.log").read_text(encoding="utf-8"))
                    time.sleep(0.05)
                else:
                    raise RuntimeError("Private PulseAudio socket did not appear")
                timeout = (minutes * 60 + 30) if qualification else 30
                result = subprocess.run(command, env=environment, timeout=timeout if case else None)
                if result.returncode:
                    print((directory / "server.log").read_text(encoding="utf-8"), file=sys.stderr)
            finally:
                server.terminate()
                server.wait(timeout=10)
        return result.returncode


def main():
    if len(sys.argv) < 2:
        raise SystemExit("Usage: run_headless.py COMMAND [ARGUMENTS...] | --verify-pulse MORPHIC_TESTS")
    if sys.argv[1] == "--qualify":
        if len(sys.argv) not in (4, 5) or sys.argv[2] not in ("pulse", "alsa"):
            raise SystemExit("Usage: run_headless.py --qualify {pulse,alsa} MORPHIC_TESTS [--audio-minutes=5|30]")
        route = sys.argv[2]
        durations = {"--audio-minutes=5": 5, "--audio-minutes=30": 30}
        if len(sys.argv) == 5 and sys.argv[4] not in durations:
            raise SystemExit("Expected --audio-minutes=5 or --audio-minutes=30")
        return run([sys.argv[3], f"--audio-qualify=private-{route}", f"--log-tag=qualify-{route}", *sys.argv[4:]],
                   "playback", route, durations.get(sys.argv[-1], 1))
    if sys.argv[1] != "--verify-pulse":
        return run(sys.argv[1:])
    if len(sys.argv) != 3:
        raise SystemExit("Expected the path to MorphicTests")
    for case in ("absent", "empty", "playback"):
        print(f"Private PulseAudio {case}", flush=True)
        result = run([sys.argv[2], "--audio-private-pulse", f"--log-tag=pulse-{case}"], case)
        if result:
            return result
    return 0


if __name__ == "__main__":
    sys.exit(main())
