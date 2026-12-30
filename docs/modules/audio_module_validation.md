Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

File:    audio_module_validation.md
Authors: Ritchie Brannan / OpenAI Codex
Date:    31 Oct 2026

# Audio implementation and validation

This record accompanies the initial implementation of the
[agreed Audio design](audio_module_design.md). The validation below was performed
in the shared checkout before the implementation commit. Hosted CI has not
validated this implementation at that checkpoint. The current execution model
and later real-DLL/playback evidence are in the
[preamble qualification ledger](module_preamble_validation.md); the dated results
below are not claims about every subsequent binary.

## Implemented boundary

`MorphicAudio` exports bootstrap v1 and `morphic_module_execution_v1`. The Host
standard coordinator requests its serviced context; a module-owned execution
class handles domain messages through the bound facade. Host owns the native
driver and direct-connection mechanics. Loading Audio leaves
the device closed. A `RunTestsRequest` on the Executive/Audio direct connection
opens the default real output and
plays middle C as float stereo: two seconds fading up, one second at peak 0.1,
two seconds fading down, then 250 ms of silence before stopping. The serviced
Audio thread generates the samples. It also owns device creation, start, stop,
cleanup, logging and completion.

### Stage 3A Windows shared output

Windows uses [WASAPI](../../audio/runtime/wasapi_output.cpp) directly.
Linux retains the buffered miniaudio adapter described below. Both use
the Stage 2A generation and delivery operation. The Windows implementation
adapts the pinned miniaudio WASAPI sequence credited in the source and
[distribution notice](../../THIRD_PARTY_LICENSES.md#audio-device-runtime).

The serviced child receives a borrowed engine wake and owns the stream
inline in its typed execution instance. Its existing 2,048-frame block is
the only Audio PCM workspace. There is no Windows callback ring, conversion
workspace or Audio-created device thread. COM initialization, endpoint
selection, rendering, stop and release all run on that child. An existing
compatible COM apartment also requires a matching uninitialization.

Audio selects the default console render endpoint. Only `E_NOTFOUND` from
that lookup means unavailable. A failed enumerator, incompatible COM
apartment, unsupported stream, service failure or invalidated device fails
the run. The next request opens the then-current default and starts the
generator anew. There is no automatic rerouting or replay of submitted PCM.

The generator uses the endpoint mix rate. Audio asks shared-mode
[`IAudioClient::Initialize`](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudioclient-initialize)
for 32-bit stereo float with Windows PCM conversion enabled. Both
event-driven timing arguments are zero. The returned buffer
capacity limits priming and all later writes. Audio frees the native mix
format, releases the temporary enumerator and endpoint, and retains the
render service, client and auto-reset event through use. Teardown attempts
stop for a started stream, releases the service then client, closes the
event and balances COM even on failure.

The [serviced idle wait](host_timed_wait.md#serviced-child-idle-waits)
declines while closed. While running it waits once for the engine or device
within the remaining absolute awake-time limit. A wake grants no frames.
Controls can cancel before the next service call. Each service pass, including
a busy pass without any wake, reads current padding. Scheduling reads cached
progress only. The engine alone acknowledges its wake.

Audio submits at most the current free capacity. Each successful nonempty
buffer acquisition is paired on the owner thread. Only successful release
advances acceptance. A transient buffer-size or buffer error during playback
permits one delayed retry after 5 ms with fresh padding and the same committed
samples. A repeat fails. Normal Windows refills use events and the existing
watchdogs, with no periodic 5 ms poll.

Observed consumption is submitted frames less [current padding](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudioclient-getcurrentpadding).
Completion requires the full quarter-second tail to drain. A transition to
empty before final submission counts as a depletion. Audio resumes at the
next content frame and logs the count. Padding alone cannot establish an
audible gap or an exact missing-frame count, so this observation alone does
not fail acceptance. Neither padding nor submission proves physical playback.

#### Windows verification

`MorphicTests --audio` uses scripted SDK interfaces, real Win32 events and
the production output and run. It checks partial acquisition, COM balancing,
format and capacity, buffer pairing, sample order, depletion and recovery,
bounded retry, watchdogs, a withheld final frame, simultaneous readiness,
aggregate failure, cancellation before further service, cleanup and reopening.
It never opens an audio endpoint. The Linux suite retains the pinned adapter
allocation and teardown cases.

On 30 December 2026, focused local Debug x64 and Release Win32 builds
passed the Audio suite with 5,305 assertions each. The pinned vendor check
and Linux source extraction passed locally. This verification did not run
Linux binaries or play sound. The listening records below predate Stage 3A.

Keep listening separate from automated evidence. With the listener ready
on the intended Windows desktop and a current Debug x64 build, run
`tests/module_lifecycle/run_tests.ps1 -Cases audio-lifecycle -SkipSolutionBuild`.
Listen for two clean five-second fades and no stray audio after unload.
Check the two successful cleanup reports, negotiated rate and capacity,
submitted and consumed totals, depletion counts, service join and unload.
The third request races closure and can be cancelled before it sounds.
An unavailable result exercises absence only. The existing fixture cannot
guarantee an audible interruption. A separately supervised mid-tone check
would need to delay the third unload until the steady part of the tone,
then confirm prompt silence, cleanup before unload and no later use of the
stream. Terminating the process cannot verify that ordering.

### Stage 1 buffered delivery (retained on Linux)

The output state includes a single-producer/single-consumer ring of interleaved
stereo floats. Audio primes up to 8,192 frames before starting the device,
which can request samples before start returns. Each subsequent service pass
produces up to 2,048 frames towards a target of 4,096 queued frames. An
outstanding deficit requests another immediate turn. Otherwise the next
check is due within 5 ms. These provisional settings assume the requested
48 kHz rate. They establish no latency guarantee.

The callback copies published frames and fills shortages with silence.
Missing frames count separately and leave the generator position unchanged.
Generation continues after a shortage, but the finite acceptance exercise
reports failure if any content was delayed by starvation. Completion requires
callback consumption of the final padding frame. Further silence is expected.
The adapter and device can still hold samples after callback consumption.

The service waits indefinitely while idle. The finite run retains a 15-second
overall budget and a two-second no-progress budget in awake time. Only
advancing content consumption renews the latter. Early invocations retain
the existing check deadline. Clock and wait errors fail the run. Cancellation
requires no further callback. Device teardown quiesces vendor execution before
releasing the ring or reporting completion.

The device-free `MorphicTests --audio` fixture also exercises a continuous
tone through the same servicing path beyond 15 simulated seconds, then closes
the connection. It retains the no-progress guard. The real Executive request
continues to select only the finite exercise. Earlier listening and timing
records below predate buffered delivery.

### Stage 2A delivery

`CAudioRun` now owns the tone and one inline block of up to 2,048 stereo
float frames (16 KiB retained for the execution lifetime). Generation commits
frames into that block at the rate supplied by the output. The output borrows
the samples only during a write. Its return value advances acceptance by the
written prefix. The next write offers the retained suffix first, even if the
generator parameters or writable capacity have changed. Cancellation discards
any pending suffix. A new run resets the generator and counters.

Priming allows up to four writes before start. A service check offers at most
one block. Zero capacity causes no generation or write. Short or zero writes
defer retry until the existing check deadline. Only consumption advances the
progress watchdog. The miniaudio adapter accepts frames into its callback
queue and reports consumption separately. Completion still requires the
entire finite tail to be consumed. Physical presentation remains unmeasured.

The hardware-free Audio suite drives this operation through a scripted output
without a queue. It compares the complete recording against uninterrupted
generation, changes the harmonic workload while a suffix is pending, delays
the last frame and exercises cancellation, failed writes and reopening.
A separate callback queue exercise injects starvation, resumes at the next
content frame and varies the workload with ambient Morphic allocations
refused. The optional workload uses up to 16 additional harmonics with
continuous oscillator phase. Ordinary playback keeps the single tone.

Current [direct POD connections](direct_pod_connections.md) carry test
requests/results through Host-owned fixed 1,024-message rings. Host handles connection
controls, not test payloads. Normal runs consume their result before closing;
unload and shutdown cancel unfinished work and wait for device cleanup before
endpoint quiescence. The initial validation record below predates this migration.

Executive runs Rendering, then Audio, then the existing acceptance flow. Its
generic module-test watchdog remains a stall detector; the
[execution design](module_preamble_design.md) records bounded timing retries and
the separate sustained timing-unavailability failure policy. Audio success
requires exactly `success` with `1/0/0`. A missing default WASAPI endpoint,
zero enumerated Linux outputs or `MA_NO_DEVICE` can produce `unavailable`
with `0/0/1`. Allocation,
backend initialization, device-start, runtime, timing and cleanup failures do
not become skips. Generic device-open errors remain failures because they do
not establish absence of an output.

The module adds no public playback controls, codecs, capture, mixing, device UI,
Host special case or background playback. Native blocking calls remain outside
the service's ability to interrupt; process-level harness timeouts are still
required.

The Host's `k_expected_service_threads = 2` remains a scheduling estimate, not a
service count or capacity. Audio's control thread normally sleeps, and this
Executive finishes the tone before asset/batch acceptance starts. Reserving an
additional full CPU slot for that idle thread would reduce batch capacity without
representing the current workload. The existing heuristic is deliberately
retained and should be revisited if sustained concurrent Audio work is added;
there is no Audio-specific Host scheduling path.

## Stage 1A ownership and pinned adapter (retained on Linux)

| Lifetime | Owner and last use |
| --- | --- |
| Serviced execution | `TExecutionInstance<CNativeAudioExecution>` takes the service memory context at creation. The run owns the generator and pending PCM and borrows the output. Destruction requires stop, no active run and no pending replies. |
| One open attempt | The output constructs `TInstance<SState>` in that same context. The callback queue, cursors, flags, log, context and device live inline. No second open can replace them while miniaudio holds their addresses. |
| Callback use | The device borrows the state. Its data callback copies or silences and the notification callback records status. Neither allocates. The stop flag requests silence. Device uninitialization joins the synchronous worker or relies on asynchronous backend shutdown to end callback access. |
| Final release | Audio tears down the backend, context resources and log, checks failure flags, then resets the owner. A failed open goes through the same close path. The destructor also closes an outstanding attempt. |

The vendor remains miniaudio 0.11.25 at
`9634bedb5b5a2ca38c1ee7108a9358a4e233f14d`, with its source unchanged. Decoder,
encoder, resource manager, node graph, high-level engine, vendor waveform
generation and null backend are disabled. The private bridge retains a
maximally aligned size header because vendor free lacks the byte count required
by Morphic. Reallocation allocates, copies and frees only after success.
Callbacks borrow the explicit memory context even on threads without engine
thread-local state. An observed allocation failure overrides unavailability.

For this playback path the external log's formatting spill, enumeration list,
converter heap, optional input cache, intermediary buffer and thread proxy
allocations use the supplied callbacks. A worker frees its proxy on entry.
The reviewed desktop path uses neither the implicit context nor miniaudio's
standalone conversion helper with default allocation. This does not guarantee
that backend code or native libraries are allocation-free during playback.

PulseAudio owns its mainloop, context, streams and mapped writes.
ALSA hint strings and channel maps require native free even though miniaudio's
parameter and poll storage uses the callbacks. Native stacks, loaders and
drivers remain outside Morphic accounting. Backend-internal error paths still
need review during backend adoption.

Review found two ownership gaps in the pinned context initializer: it clears
native handles after exhausting backends, and it does not safely distinguish
partial mutex acquisition after a backend succeeds. The user approved a private
initializer, replacing the earlier proposed production cleanup guard.
`audio/runtime/miniaudio_context.inl` preserves the pinned native API setup and
backend preference/dispatch, requires Audio's owned external log, tracks each
acquired resource and stops at the first failed mutex. Cleanup releases only
acquired resources, once, and reports native teardown errors.

The adapter also observes the backend device initializer during playback
setup. On backend rejection, 0.11.25 leaves the stop event for Audio to
release. After backend success, converter, intermediary buffer or worker
setup can fail while the device still reports uninitialized. In this case
upstream device uninitialization returns immediately. Audio releases the
backend, events, lock, successfully constructed converter and any buffers
without joining a nonexistent worker. Fully initialized devices continue to
use normal miniaudio teardown. This correction assumes playback only.

The private initializer records its upstream revision and function hash. A
compile-time version assertion and `tests/audio/check_vendor.py` require review
when the pinned header changes. The script also compares backend dispatch
against the pinned source. MIT No Attribution provenance is recorded in the
private source and [third-party notices](../../THIRD_PARTY_LICENSES.md); both build
systems stage `miniaudio-LICENSE.txt` beside the module.

The device-free suite uses a private custom backend. It exercises real API
and mutex setup, enumeration, conversion from 48 to 44.1 kHz and buffering.
It rejects either mutex, backend device acquisition and each allocation up
to the worker proxy in separate cases. Repeated opens check identity, fresh
state, a data callback at start and silent delivery during stop with further
allocations refused. Tests check release counts, double close, destructor
cleanup and empty attribution. The probe cannot be selected by an Executive
request. Native playback and cancellation require the separate
`audio-lifecycle` fixture.

## Automated coverage

The ordinary Audio suite covers sample continuity across callback partitions,
stereo equality, frequency, envelope endpoints and padding at 44.1/48/96 kHz;
allocation failure, overflow, realloc preservation and cross-thread freeing;
clock errors, overall/no-progress budgets, completion races and message storms;
and the actual service thread's idle behavior, invalid/busy requests, completion,
repeated cancellation and failed result delivery. Fake devices exercise failed
open/start/close and stalled/interrupted callbacks without depending on hardware.

The same private watchdog operations used by Executive are tested with a
controlled clock: a fresh 30-second budget per module, 5,000 checks without
renewal, the last nanosecond before expiry, exact expiry, and explicit
construction/query errors. Executive retains its check before message reads.
Executive tests cover ordering, module-load failure, correlation, exact Audio
counts and rejected failed/cancelled/busy results. The native DLL lifecycle case
loads Audio, runs it twice, requests unload after submitting a third test, and checks
completion precedes unload and service join. Host harnesses require the
Rendering-to-Audio-to-assets sequence and distinguish success from explicit skip.

The final local matrix passed on 31 October 2026 against the uncommitted working
tree based on `9a3fa8b`, including the private initializer, watchdog tests,
cleanup-log ordering fix and generic startup diagnostics:

| Platform/configuration | Final result |
| --- | --- |
| Windows x64 Debug | Ordinary suites, six Host-worker scenarios, all 46 lifecycle cases with one and two requested workers passed. |
| Windows Win32 Debug | Ordinary suites, six Host-worker scenarios, all 46 lifecycle cases with one and two requested workers passed. |
| Windows x64 Release | Ordinary suites, six Host-worker scenarios, all 46 lifecycle cases with one and two requested workers passed. |
| Windows Win32 Release | Ordinary suites, six Host-worker scenarios, all 46 lifecycle cases with one and two requested workers passed. |
| Linux GCC Debug | All five CTests passed (43.71 seconds). |
| Linux GCC Release | All five CTests passed (10.65 seconds). |
| Linux Clang Debug | All five CTests passed (48.09 seconds). |
| Linux Clang Release | All five CTests passed (9.92 seconds). |

Each ordinary suite reported Audio `126 passed, 0 failed` and ErasedOwner
`1115 passed, 0 failed` (including the controlled Executive watchdog checks).
The Linux CTests are policy includes, ordinary suites, reflection-arena fatal
child-process checks, and Host acceptance with one and two requested workers.
Linux Host acceptance used the real backend's explicit no-device path described
below. Windows Host and Audio lifecycle checks used native playback.

Final logs are retained under `build/audio/` as
`windows-<Debug|Release>-<x64|Win32>-review-final-{build,tests,host,lifecycle-1,lifecycle-2}.log`
and `linux-<gcc|clang>-<debug|release>-review-final-{build,tests}.log`.
`windows-review-final-progress.log` and `linux-review-final-progress.log` record
driver completion. Full configuration builds and lifecycle fixture builds
preceded review; the final runs incrementally rebuilt the affected Audio,
Executive and test objects and reused unchanged fixtures. Earlier
`*-context-fix-*` results are intermediate evidence, not substitutes for these
final results. Generated build directories are not source files.

Supporting checks passed: seven source-extraction tests, the pinned-initializer
and backend-dispatch check, repository line-ending and diff checks, and matching
upstream licence hashes in all eight build outputs. Two concurrent private
PulseAudio servers also passed after their session D-Bus connections were
isolated; the tested command retains its original session bus environment.
No hosted CI run is claimed for this uncommitted tree.

## Listening and environment evidence

Native Windows WASAPI selected `Speakers (Realtek USB Audio)` at a 48-kHz callback
rate. The user confirmed audible tone and fades, and explicitly confirmed an
isolated replay was clean. Its retained Host output is under
`build/audio/native-isolated/host-1-d04fcplh`.

During final native Windows validation after the coordinator fixes, the user
reported hearing at least 18 tones, all clear, followed by another 54 clear
tones. This confirms at least 72 clear tones during repeated native playback,
beyond the earlier isolated replay.

WSLg PulseAudio selected `RDP Sink` and completed the automated playback flow,
but the user reported interference and crackle on the second fading tone. The
isolated native Windows replay was clean. The cause of the WSLg artifact has
not been established; this is not evidence of clean physical Linux playback.
Generated-frame completion alone does not establish audible quality.

Remaining Linux automated acceptance uses
`tests/audio/run_headless.py`, which starts a private PulseAudio server with no
sinks or sources and sets `PULSE_SERVER` only for its child command. It does not
alter the user's WSLg server, create a null output, or claim playback success.
The real backend enumerates zero outputs and produces the explicit unavailable
result while the rest of Host acceptance continues. Missing native runtime
libraries previously produced an initialization failure; an ALSA default-open
error likewise remained a failure rather than being hidden as a skip.

### Native Linux HDMI listening test

On 19 December 2026, the GCC Debug Host acceptance run passed with two
workers using the desktop audio session. MorphicAudio opened
`Navi 31 HDMI/DP Audio Digital Stereo (HDMI)` through miniaudio's PulseAudio
backend at a 48 kHz callback rate. Ritchie heard the five-second middle-C
tone and described it as “clean and clear”. The log records successful
cleanup (status 0) and Audio exit.

The saved run is under `build/Morphic-gcc-Debug/host-acceptance/host-2-2x862l_e`
in the workstation development tree. See incidents 430–431 and 1349 in
`development/logical-roots/test-logs/morphic_debug.host-acceptance.p2535792.log`.

This single playback did not reproduce the earlier WSLg crackle. Its cause
remains unresolved. Other outputs and suspend/resume during playback remain
untested. Further [LP10 work](../backlog/linux_parity.md#lp10) is deferred
pending the planned Audio module changes.
