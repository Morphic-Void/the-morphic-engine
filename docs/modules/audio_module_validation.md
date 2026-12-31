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
the device closed. An `SAudioGenerator` installation on the Executive/Audio direct connection
opens the selected output and
plays middle C as float stereo: two seconds fading up, one second at peak 0.1,
two seconds fading down, then 250 ms of silence before stopping. The serviced
Audio thread generates the samples. It also owns device creation, start, stop,
cleanup, logging and completion.

### Stage 5 Executive generation

Executive now selects and owns [one generator class](../../executive/runtime/audio_generator.hpp).
The ordinary Executive requests the same finite middle C and silent tail.
Audio has no local oscillator. The generator is inline in Executive's typed
execution allocation, separate from requests and assets cleared on stop.
Audio owns the native stream, service deadlines and single committed PCM
block. No Host execution, device selection or buffering policy changed.

The [version 1 direct request](../../framework/communications/audio_generator.hpp)
fits a registered POD slot. It carries process-local code and state for a
trusted Executive only. Size and version are checked together. One
synchronous operation fills a bounded interleaved stereo float span with
the negotiated rate, generator-relative starting frame and latest scalar
parameter. The function is nonthrowing and uses no ambient Executive
context, communication, allocation or waits. Neither side retains a borrowed
sample pointer. A false return fails the run before committing that block.

- Installations use fresh increasing slots on one direct connection. Busy
  publication transfers nothing. Publication with a failed wake still lends
  the state. An unread request can be cancelled at closure. The sender keeps
  the state and code resident until positive last use.
- An update targets its installation slot and cannot affect an older
  committed suffix. Audio invokes the generator only on new demand. A
  continuous replacement needs a new slot, the exact current predecessor
  and distinct state. The new generator starts at its own frame zero.
  The stream clock continues. Audio keeps already committed or submitted
  samples, so a retired generator may still have sound in the queue.
- Audio drops the old binding before queuing its cancelled result. A blocked
  reply is retained. Duplicate install slots cannot manufacture retirement
  replies. A connection close cancels the run and discards pending replies
  before Audio reports local quiescence. Stop, a closed query and local
  quiescence alone cannot release Executive code or data.
- Ordinary Executive conservatively keeps its loan through matching
  `connection_retired`, including failure or stop before receipt. Destroy
  refuses a live loan. Host already requires both endpoints quiescent and
  admitted operations drained before retirement. The preamble requires
  empty connection slots and the execution seal before destruction.

#### Qualification procedure

The Stage 4 observations below predate the move to Executive. The current
timed exercise uses the Executive operation through the same production
Audio handler for install, parameter changes and replacement. The test
publisher and in-process message fixture exclude real Host routing. The
first update at or after 40 seconds each minute replaces the generator.
The old slot must receive its terminal reply before that object can be
reused. Busy traffic uses other distinct slots. The owner continues to
service the device during publication pauses. Long runs keep one stream
and preallocate the schedule and timing history outside measured storage.

Keep the 60-second developer commands below. Append `--audio-minutes=5`
for acceptance on each backend or `--audio-minutes=30` for platform
stability, including after the executable path in the Linux wrapper.
Run one at a time on each reference machine. No paced test is a CI gate.
Each minute repeats the phase sequence with 250 ms, 100 ms and irregular
137/83/191/89 ms spacing in rotation. Only the first minute starts with
a cheap tone. Later minutes initially hold the last setting. The one-second
producer pause remains at seconds 56–57. An uninterrupted five-minute run
schedules 1,764 updates and a thirty-minute run schedules 10,780.
The response interval starts at the scheduled time. Timing includes
producer and owner delay until acceptance of the first newly generated
frame. Individual rows permit separate analysis by cadence and phase.

| Reference Release criterion | Limit |
| --- | --- |
| Submission median / p95 / maximum | 15 / 25 / 50 ms |
| Missed, superseded or pending at qualified rate | 0 |
| Unintended interruptions | 0 |
| Maximum processing per service turn | 5 ms |
| Variable idle / competing owner CPU | 5% / 10% of one logical processor |
| Stop publication through quiescent cancellation | 50 ms |
| Continuous Morphic allocation attempts / retained allocations | 0 / 0 |
| Requested buffering target | 80 ms unless explicitly excepted |

Exclude deliberate saturated traffic from the CPU limits. Report actual
negotiation separately. The provisional audible response objectives are
50 ms preferred and 100 ms upper. Neither submission timing nor zero
substitution measures audible response.

#### Lifetime checks

The module preamble suite loads and unloads the real Executive library twice.
The first exercise submits the binding with a simulated failed wake. An
independent thread uses that operation through Audio's production run and
a simulated output. The fixture pauses between fills while Executive stops,
reports local quiescence and refuses premature destruction. Audio then
finishes using the same code and state. The second residence leaves the
accepted request unread and injects a stale result. Both cases require
matching connection retirement before successful destruction, empty
attribution and library unload. These checks interleave a live loan with
stop, without interrupting an instruction inside the generator. The fixture
drives the lifecycle notifications directly.

Hardware-free Audio tests replace a generator after 17 of 2,048 committed
frames have been written, block its retirement reply, reset the old object
on receipt and compare both the suffix and successor samples. They cover
wrong predecessor, stale update, duplicate installation, generation failure,
failed wake after publication of the retirement result, stop and a fresh
connection reusing a slot.

On 31 December 2026 the Windows x64 Release candidate rebuilt Host and
its modules and passed 9,347 Audio, 467 LifecycleExecutive and 36,672
ModulePreamble assertions. The test executable SHA-256 was
`3fbb3bbf3d7a62f7b5a59967d2f2c357e47b0c5fbc724a594417936e5fd3cea4`.
The focused logs are in `build/audio-5/c1-*.log`. These device-free checks
establish functional behaviour. The measured Stage 4 figures below apply
to the earlier binaries only.

Ubuntu GCC Release `MorphicTests` SHA-256 was
`44bf2adaf676a24cce3e954067067490e107d16cc261377fce2c4c687ab71b24`.
MorphicOrdinary reported 9,318 Audio assertions and 176,769 in the HostPump
aggregate including the preamble and Executive library cases, all passing.
The private Pulse and ALSA playback CTests passed. Separately, the real
two-worker Host exercised Executive and Audio in distinct module images
through a private 44.1 kHz Pulse sink. Audio reported one pass, zero
failures and zero skips, and the service joined.

#### Stage 5 reference measurements on 31 December 2026

All three five-minute physical runs met the reference criteria. Each
accepted 1,764 updates in order and retired five replacements. The
30-minute Windows simulation and Ubuntu private Pulse stability run each
met the same criteria, accepted 10,780 updates in order and retired 30
replacements. All five runs had zero missed, superseded or pending
changes, zero reported interruptions, no steady Morphic allocation
attempts and zero retained bytes. Each cancellation reached quiescence.

Times are milliseconds. Submission measures acceptance at changed-frame
positions. Each physical run substituted zeros at the write boundary.
These observations cannot establish the provisional acoustic objectives.

| Release route | Minutes | Median | p95 | Max | Max service | Idle CPU | Load CPU | Cancel |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Windows default WASAPI | 5 | 3.814 | 11.089 | 12.145 | 2.940 | 0.313% | 0.354% | 15.761 |
| Ubuntu PipeWire-Pulse | 5 | 11.285 | 20.860 | 22.931 | 2.001 | 3.950% | 3.893% | 0.333 |
| Ubuntu direct ALSA | 5 | 0.299 | 0.966 | 1.682 | 2.003 | 3.449% | 3.729% | 0.291 |
| Windows scripted WASAPI | 30 | 9.015 | 11.133 | 12.443 | 2.931 | 0.302% | 0.250% | 0.008 |
| Ubuntu private Pulse | 30 | 12.412 | 23.090 | 25.363 | 2.403 | 3.627% | 3.613% | 0.316 |
| Upper limit | | 15 | 25 | 50 | 5 | 5% | 10% | 50 |

Each CPU percentage divides total owner CPU time by total wall time in
the corresponding variable idle or competing-load phases. The deliberate
busy loop is excluded. **The 5% limit covers ordinary variable work.**
Sustaining 16 extra harmonics cost more. The worst ten-second holds used
7.881% on Pulse and 7.353% on ALSA. The worst roughly one-second producer
pauses reached 8.013% and 7.451% respectively. The private Pulse stability
run reached 7.336% during a hold and 7.468% during a pause. A customer
sustaining that workload should account for the higher cost.

The physical routes ran at 48 kHz. WASAPI primed 1,056 frames (22 ms),
Pulse 2,880 (60 ms) and ALSA 1,920 (40 ms). The process-specific Pulse
selection was verified on front analogue sink 51. ALSA opened
`hw:CARD=PCH,DEV=0` directly in stereo S16_LE. HDMI remained the desktop
default. Pulse first reported consumption 229.987 ms after the start
request returned. Its 240.189 ms startup write gap preceded the first
scheduled update. The largest write gap after the initial cheap phase
was 22.869 ms. These are separate from submission response. The Ubuntu
stability run used a private 44.1 kHz null sink. Its target and prime
were both 2,802 frames, with an 882-frame minimum request.

The measured execution and session peaked at 16,768 bytes for WASAPI
and Pulse and 25,192 for ALSA. The selected output object occupied a
separate 120, 136 and 304 bytes respectively. The two alternating generator
objects occupied another 80 bytes. That pair excludes the fixture's third
generator used for rejected busy requests. Native allocations, test history
and the surrounding Host and Executive allocations are outside this peak.

The local evidence under `build/audio-5` includes `wasapi-silent.log`,
`supervised-pulse.log`, `supervised-alsa.log`, `wasapi-script.log`,
`stability-pulse.log`, `route-pulse.log` and `route-alsa.log`.

### Stage 3A Windows shared output

Windows uses [WASAPI](../../audio/runtime/wasapi_output.cpp) directly.
Linux uses libpulse by default or an explicitly named ALSA PCM. Both platforms use
the same Audio delivery operation. The Windows implementation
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
It never opens an audio endpoint.

On 30 December 2026, focused local Debug x64 and Release Win32 builds
passed the Audio suite with 5,305 assertions each. The pinned vendor check
and Linux source extraction passed locally. This verification did not run
Linux binaries or play sound.

After both CI workflows passed at `c1e8d172`, a supervised Debug x64
`audio-lifecycle` run with two requested Host workers opened 48 kHz shared
output with 1,056 frames of capacity. The log
`morphic_debug.lifecycle-5d3afb34-audio-lifecycle.p14016.log` records two
252,000/252,000-frame completions and cancellation during unload at 2,016
submitted and 960 consumed on the third request. There were no observed
pre-tail depletions. Service joined before unload. Ritchie reported
“Smooth, two tones, the second tone starting to fade in at almost the
instant that the first faded out. Then silence.” This covers early
cancellation. Full-level interruption and endpoint removal remain untested.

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

### Stage 3B Linux PulseAudio output

[`CPulseOutput`](../../audio/runtime/pulse_output.cpp) lives inline in
the serviced execution. It owns one non-threaded
[mainloop](https://www.freedesktop.org/software/pulseaudio/doxygen/mainloop_8h.html),
context, playback stream and at most one explicit operation. Libpulse owns
its protocol objects, timing updates, socket and internal buffers. Audio
holds the typed handles and stable callback state. No worker, vendor allocator,
callback queue or conversion workspace is added to Morphic.

Opening progresses on service turns under the original 15-second deadline.
Audio connects without autospawn and enumerates sinks. Only successful empty
enumeration is unavailable. A missing service, rejected default stream,
disconnect or failed operation fails that request. Pulse failures never
redirect playback to a different route.
The open starts corked with stereo native-endian float at a requested 48 kHz
and a provisional 80 ms buffer target. The server may fix the rate and
adjust the buffer. Audio validates the returned format and buffer, generates
at the returned rate, primes within available credit and requests uncork.

Busy service performs a nonblocking protocol step even with zero demand.
On idle, the same loop watches the borrowed engine eventfd via `io_new`.
The poll hook passes Pulse's descriptors directly to `ppoll`, capping its
millisecond timeout against the remaining absolute awake deadline. Deferred
work may skip polling. Each turn returns to the owner, including on interruption.
Only the preamble clears the wake. A clock or poll failure or bad engine
event mask stops dispatch, logs the first aggregate diagnostic and retains
it across close for the idle hook. Stream faults stay local to the request.

[`pa_stream_write`](https://www.freedesktop.org/software/pulseaudio/doxygen/stream_8h.html)
copies from the prepared block. Writable bytes are credit. Uncorrupted
server read indices advance the two-second watchdog up to submitted content,
reserving the last frame for successful asynchronous drain. Pre-tail
underflow notifications fail acceptance even after recovery. When the
server omits the underflow index, classification uses submitted position
at notification and can miss a delayed report. Drain confirms server
completion only. Cancellation drops pending PCM, cancels the operation,
detaches callbacks and disconnects only a ready stream on a ready context.
Context teardown covers incomplete creation. The owner releases all handles
and the wake registration before freeing the loop. Reopening starts afresh.

#### Linux verification

`MorphicTests --audio` covers pending setup, cancellation, retained deadlines,
real deferred dispatch with the engine wake pending, wake ownership and a
combined readable/hangup fault with stale `EINTR` on busy and idle turns.
It never connects to a server. Run the separate `MorphicPulsePlayback`
CTest with the [headless fixture](../project/building_and_testing.md#audio-acceptance-and-headless-linux)
to check failed connection, zero sinks and an isolated 44.1 kHz virtual
sink. The test cancels during connection, enumeration, stream creation and
playback, exercises fresh credit and consumption without the idle hook,
then reopens and requires all 231,525 frames and a successful drain.
PulseAudio 16.1's [null sink](https://raw.githubusercontent.com/pulseaudio/pulseaudio/v16.1/src/modules/module-null-sink.c)
defaults to two-second blocks. This exceeded the busy test's nominal
1.5-second window on Ubuntu. Only the private fixture sets `norewinds=1`
for 50 ms blocks. The production progress deadline stays at two seconds.

On 30 December 2026 the focused Debug Audio suite passed on Windows x64
(5,309 assertions) and GCC on WSL and native Ubuntu (5,361 each).
The isolated CTest passed on WSL (5.67 s) and Ubuntu (5.89 s), with
2 failed-connection, 2 empty-server and 13 playback checks. The Ubuntu
coordinator verified matching implementation, build and test files by hash.
The actual Ubuntu Host reported unavailable (status 3) and exited cleanly
on the empty server. It drained 252,000/252,000 frames on private
PipeWire-Pulse at 48 kHz. An earlier Ubuntu Host snapshot before the poll
error correction also drained 231,525/231,525 frames on private PulseAudio
16.1 at 44.1 kHz. Neither reported pre-tail underflows. These were virtual sinks.

#### Supervised Ubuntu listening at `39cc9287`

On 30 December 2026 the two-worker GCC Debug Host played through
PipeWire-Pulse to the default HDMI output at 19:58 and 19:59 UTC. Ritchie
heard a slight wobble and requested the repeat. He reported “The wobble
was present throughout. it seemed like it was holding and then advancing
and then holding again, but the overall sound was still smooth with no
crackle.” The targeted PipeWire journal windows had no matching timing
faults. Logs `morphic_debug.host-acceptance.p11549.log` and
`morphic_debug.host-acceptance.p11773.log` identify the two runs.

With the rear Line Out connections checked and the stream observed on the
analog stereo sink at 40%, Ritchie reported “That was smooth with no wobble.”
The default HDMI route was unchanged before and after. See
`morphic_debug.host-acceptance.p12611.log` and `headphones-1/route.txt`.
All three runs consumed 252,000/252,000 stereo frames at 48 kHz, drained
with zero reported pre-tail underflows, returned status 0 and joined the
service before unload.

In a separate private PipeWire monitor capture, each channel's first
240,000 frames matched an independent sine and envelope reference within
7.4505806e-09 full scale. The channels matched exactly and all 12,000 tail
frames were zero (`virtual-tone-1/tone-check.txt`). That measurement covers
the virtual path only. Analog listening passed for this run. HDMI listening
remains open and the cause of the wobble is unknown.

### Stage 3C Linux named ALSA output

The agreed policy selects ALSA only by explicit request. [`CAlsaOutput`](../../audio/runtime/alsa_output.cpp)
captures `MORPHIC_AUDIO_ALSA_PCM` when the serviced execution is created.
With the selector unset, Pulse retains its normal service and idle paths.
With it set, only the named PCM is attempted. Neither route falls back
to the other. Invalid names, failed opens, unsupported modes
and device loss fail the request. See the [selection and test instructions](../project/building_and_testing.md#audio-acceptance-and-headless-linux).

The owner opens playback with `SND_PCM_NONBLOCK`, interleaved stereo,
native float or signed 16-bit, and a requested 48 kHz rate. The period
target is 10 ms with four periods buffered. The generator uses the returned
rate. The installed buffer must hold at least two periods. Audio sets the
start threshold to the boundary and explicitly starts after priming two
periods or the entire remaining short tail. It requests wakeups at one
period of available space. All thresholds use the actual negotiated sizes.
Libasound owns the handle and temporary hardware and software parameters.
A single Audio-attributed `TInstance` per open holds session state, up to
16 PCM descriptors plus the engine wake and a 2,048-frame S16 array.
Conversion silences nonfinite input and clips finite values before scaling.

Busy service polls without blocking. Idle `ppoll` uses the earlier of the
engine limit and any retry deadline. Only the owner interprets the saved
descriptor slice via `snd_pcm_poll_descriptors_revents` after checking
controls. Order and masks are preserved. A PCM fault ends the request.
Engine wake, aggregate poll and clock failures retain their native diagnostic.
Short writes preserve the pending suffix. Timed retries exclude the level-ready
PCM from idle waits. Suspension attempts one resume per due turn. Unsupported
resume fails the request to avoid losing queued content. One pre-tail XRUN
can prepare, refill and restart. Even a successful restart fails finite
acceptance. A second XRUN or one at the tail fails immediately.

Before the tail, submitted frames less observed delay advance the progress
watchdog. Final submission prompts nonblocking `snd_pcm_drain`. After
`-EAGAIN`, a return to `SETUP` can establish completion even when polling
would show an error on the stopped PCM. Cancellation drops the stream without
draining, closes it and releases the session. Mixing, format conversion or
redirection internal to a named libasound plugin is outside Audio's control.
Nonblocking mode cannot guarantee the latency of arbitrary plugin calls.

#### ALSA verification

The isolated [ALSA CTest](../../tests/test_suites/Alsa_test_cases.cpp)
negotiates with a real libasound null PCM. Test-only linker wrappers
exercise two different descriptor masks, simultaneous engine readiness,
short writes, restart, suspension, device loss, delayed drain, cancellation
and reopening. They compare every accepted sample in float and S16 runs
with uninterrupted generation. Special S16 inputs cover both endpoints,
clipping and nonfinite values. Separate pipe faults distinguish loss of
the engine wake from a PCM fault and retain the full wake mask after close.

On 30 December 2026 the Debug Audio suite passed on Windows x64 (5,309
assertions), WSL GCC and Ubuntu GCC (5,361 each). All 17 private Pulse
checks passed on WSL and Ubuntu. The expanded private ALSA fixture passed
67 assertions on WSL. With the production ALSA selection and
an isolated file PCM backed by a null slave, the native Ubuntu two-worker
GCC Debug Host negotiated 48 kHz float, period 480, capacity 1,920 and one
descriptor. All 252,000 frames drained without a reported underrun.
The channels matched, the final 12,000 frames were silent and the maximum
error against the reference was 7.45e-9 full scale.

#### Supervised Ubuntu ALSA evidence at `27ae3e37`

On 30 December 2026 the hash-verified two-worker GCC Debug Host opened
`hw:CARD=PCH,DEV=0` on the ALC221 front headphones. The kernel reported
interleaved S16_LE stereo at 48 kHz, period 480 and capacity 1,920.
Audio observed one descriptor, submitted and consumed all 252,000 frames,
reported no underrun, drained and returned status 0. Service joined before
unload. Ritchie reported “That was smooth with no issues, though quite quiet.”
Mixer and default settings were unchanged. HDMI remained the desktop default.
The Ubuntu log is `front-1/host-2-dyps13_2/development/logical-roots/test-logs/morphic_debug.host-acceptance.p22214.log`
under `/ext/ssd/icabod66/development/build/Morphic-audio-3c-39cc9287/`.

A separate authorised silent probe used the same production
`CAlsaOutput` object code and a test allocator. With a 40 ms buffer on
the same device, withholding zero-valued samples for 130 ms forced
`RUNNING → XRUN → PREPARED → RUNNING → DRAINING → SETUP → closed`.
It submitted and consumed 3,841 silent frames. Despite successful restart
and drain, the terminal refresh correctly failed the interrupted run.
Memory attribution was empty after cleanup. See `silent-recovery.log` in
the same directory. Physical suspension and removal remain untested.
The separate PulseAudio HDMI observation remains unresolved.

### Stage 3D native ownership and retirement

At Stage 3D the serviced execution owned the generator, committed PCM and
selected output through `TExecutionInstance<CNativeAudioExecution>`.
Stage 5 moved generator ownership to Executive. The Audio service
memory context accounts for the execution and any ALSA session storage.
Stop, completion of active work and settlement of replies precede
destruction. The native boundaries above retain their own API resources.

Production and ordinary tests now build without the miniaudio checkout,
private initializer, allocator bridge, device worker or callback ring.
The native implementations retain David Reid's credit and the exact
upstream revision. Both build systems stage the
[retained licence](../../external/miniaudio-LICENSE.txt) as
`miniaudio-LICENSE.txt` beside the module. A target without a native
Audio implementation is rejected at build time.

Idle service waits for native readiness or the earliest applicable
deadline. The finite run retains a 15-second overall budget and a
two-second no-progress budget in awake time. Only advancing consumption
renews the latter. Continuous generation remains private to tests.
An ordinary early wake never renews a pending short-write retry.
The native backends report depletion, underflow or XRUN using their
respective evidence. No callback inserts or counts missing frames.

With the submodule absent on 30 December 2026, focused Debug builds
of Audio and its tests passed `MorphicTests --audio` on Windows x64
(9,290 assertions) and WSL GCC (9,261). The isolated PulseAudio and
ALSA CTests passed 17 and 67 checks respectively. The generated Linux
build and both Linux binaries were checked for removed adapter and
vendor dependencies. Both staged licences matched the standalone file.
These checks involved no physical playback.

### Stage 4 service, buffering and response observations

The hardware-free `MorphicTests --audio` regressions include a 48 kHz scripted
device taking 480 frames every 10 ms. An update at 5 ms crosses the submission
boundary at 10 ms in each case. The preceding frames still in the device vary
with the lead. In a separate forced interruption the owner misses 50 ms of
service immediately after refilling. The device consumes only available frames
and the next two bounded service turns restore the queue.

| Initial lead | Frames ahead of the change at submission | Frames missing during interruption | Frames left before recovery |
| --- | ---: | ---: | ---: |
| 20 ms | 480 | 1,440 | 0 |
| 40 ms | 1,440 | 480 | 0 |
| 80 ms | 3,360 | 0 | 1,440 |

The [opt-in timed exercise](../../tests/test_suites/Audio_qualification.cpp)
uses the production execution handler, continuous tone, demand, delivery,
wait and close paths. The test thread acts as the serviced owner. A small
communication fixture accepts controls and busy replies. These observations
exclude Host transport, scheduling of the Host preamble and Executive code.
There is no wall-clock CI criterion or change to production buffer policy.

Run one route at a time and save standard output. The Windows script uses
the real WASAPI adapter against SDK test doubles, with 1,920 frames of
padding capacity at 48 kHz. A deadline models 10 ms device ticks. Linux
uses separate private PulseAudio servers with a 44.1 kHz null sink. The
ALSA exercise needs the Pulse PCM plugin (Ubuntu `libasound2-plugins`).
Its temporary ALSA configuration explicitly names the server socket and
sink. The plugin adds its own buffering and conversion.

```text
MorphicTests.exe --audio-qualify=wasapi-script
python3 tests/audio/run_headless.py --qualify pulse /path/to/MorphicTests
python3 tests/audio/run_headless.py --qualify alsa /path/to/MorphicTests
```

Only for separately supervised native endpoint checks, the selectors
`--audio-qualify=wasapi-silent`, `--audio-qualify=pulse-silent` and
`--audio-qualify=alsa-silent` open the real routes. Leave `MORPHIC_AUDIO_ALSA_PCM`
unset for Pulse or set it to the exact requested PCM for ALSA. These tests
generate the workload then substitute zeros at every write, including the
prime. They measure acceptance of zeros at changed-frame positions. They
cannot qualify audible latency, fidelity or physical channel routing.

#### Reading the timed results

- From the return of the start request, the first 10 seconds use the cheap
  tone. A producer publishes changes every 250 ms, cycling 4, 16 and 0 extra
  harmonics without resetting oscillator phase. From 25 to 40 seconds the
  owner handles one additional direct request per service pass without
  idling. From 40 to 55 seconds the producer spins between updates, creating
  concurrent CPU work with no guarantee of same-core contention. From 56 to
  57 seconds it omits four publications. Audio continues to run. The final
  publication requests cancellation at 60 seconds. Phase boundaries fall on
  the next observed turn. Fixed update spacing can align with a device period.
- The owner saves the committed frame count at each change. Submission is
  timed from the scheduled update through the first successful write that
  passes this position. An older suffix cannot count. The report preserves
  individual samples, nearest-rank median, p95 and maximum, changes taking
  at least one update interval, superseded or unseen publications and
  changes still pending at cancellation. Publication and owner application
  delays are included. Physical buffering follows submission.
- Each phase reports owner thread CPU time, turn and wait counts, maximum
  service-start gap, maximum processing time including generation and
  submission, longest gap between accepted writes, peak writable demand,
  frames written and minimum lead before refill. Gaps spanning phases count
  in the receiving phase. Preparation includes the initial prime and start
  request. The first consumption report can arrive later. Cancellation spans
  the producer's stop publication through the connection-closing handler
  and quiescent reply, including native close. Stop and destruction follow.
- Lead uses submitted frames minus observed consumption. WASAPI reads padding,
  ALSA uses reported delay, and Pulse uses a potentially stale read index.
  Pulse can substantially overstate lead. Events count observed WASAPI
  depletions, Pulse pre-tail underflow callbacks or ALSA prepare attempts
  after initial setup (the recovery path). None counts lost physical samples.
- The fixture measures conditioned allocation requests for the typed Audio
  execution, including its 16 KiB PCM block, and any ALSA session. Live bytes
  at start are a lower bound on peak. Cumulative requested bytes through
  destruction bound it above. Equal values establish the peak. The selected
  output object is measured separately by size. This excludes test state,
  native library allocations, operating system buffers and the production
  enclosing object that stores the output options inline.

#### Release observations on 30 December 2026

One 60-second run per route used Windows x64 Release or Ubuntu GCC
Release. The three supervised physical runs used zero substitution.
WASAPI used the default output. PipeWire-Pulse 1.0.5
used the verified front analogue route (process-selected sink 51) and
direct ALSA used `hw:CARD=PCH,DEV=0` with S16_LE. HDMI remained the Ubuntu
desktop default. No settings changed. The script and private servers below
are independent controls.

Each run accepted all 196 updates, with none superseded, unseen or pending.
No depletion, underflow or restart event was observed on these runs. All
cancelled quiescently with zero steady allocation attempts and zero retained
bytes. Live and cumulative bytes agreed. Response and service times are
in milliseconds. The initial writable credit, prime and capacity (Pulse
target) agreed in each case.
Pulse lead is only a read-index estimate. The fixed phase of these runs
can favour particular routes, so the figures establish neither a ranking
nor timing acceptance criteria.

| Route | Hz | Prime frames | Min lead frames | Submit median | p95 | Max | Peak bytes | Output bytes |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| WASAPI | 48,000 | 1,056 | 576 | 3.459 | 4.379 | 4.779 | 16,736 | 120 |
| PipeWire-Pulse | 48,000 | 2,880 | 2,368 | 11.035 | 20.956 | 21.797 | 16,736 | 136 |
| Direct ALSA | 48,000 | 1,920 | 1,000 | 0.330 | 1.268 | 1.446 | 25,160 | 304 |
| WASAPI script | 48,000 | 1,920 | 1,440 | 2.219 | 11.351 | 11.884 | 16,736 | 120 |
| Private Pulse | 44,100 | 2,802 | 2,768 | 12.574 | 22.897 | 24.386 | 16,736 | 136 |
| Private ALSA via Pulse | 48,000 | 1,920 | 1,874 | 5.212 | 10.077 | 10.885 | 25,160 | 304 |

| Route | Prepare | First consumption report | Max turn gap | Max processing | Max write gap | Cancel | Of which close |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| WASAPI | 262.791 | 0.001 | 14.685 | 0.195 | 14.687 | 14.497 | 14.489 |
| PipeWire-Pulse | 31.542 | 229.576 | 80.277 | 1.364 | 239.501 | 0.370 | 0.258 |
| Direct ALSA | 225.903 | 0.033 | 20.071 | 1.270 | 20.682 | 0.318 | 0.213 |
| WASAPI script | 0.047 | 10.890 | 11.922 | 0.280 | 11.985 | 0.014 | 0.003 |
| Private Pulse | 2.644 | 25.306 | 23.591 | 1.355 | 25.213 | 0.355 | 0.249 |
| Private ALSA via Pulse | 10.986 | 0.223 | 88.088 | 1.133 | 88.279 | 2.190 | 2.086 |

PipeWire-Pulse's 239.501 ms gap occurred during startup. The largest write
gap after the cheap phase was 22.278 ms. Its negotiated minimum request was
960 frames versus 882 on private Pulse. Both ALSA routes negotiated
480-frame periods. The private ALSA startup write gap was 88.279 ms and
the largest gap after the first ten seconds was 10.726 ms.
Each physical output accepted frames during the producer pause
(48,000 WASAPI, 48,128 Pulse and 48,000 ALSA).

Busy service deliberately saturates one thread with replies. Windows thread
CPU accounting was coarse enough to show zero in the cheap phase.

| Owner CPU ms per 15-second phase | Variable idle | Busy | Competing load |
| --- | ---: | ---: | ---: |
| WASAPI | 93.750 | 14,890.625 | 78.125 |
| PipeWire-Pulse | 528.095 | 14,998.717 | 523.977 |
| Direct ALSA | 457.831 | 14,998.872 | 464.193 |

Local reports are under `build/audio-4` (ignored). The Windows script and
supervised logs are `release-script.log` and `parent-wasapi-silent.log`.
Ubuntu reports are under `/ext/ssd/icabod66/development/build/Morphic-audio-4-91b5c418`
in `supervised-{pulse,alsa}.log` and `measured-{pulse,alsa}.log`.
The verified Release `MorphicTests` SHA-256 values were
`74202f7f97f30146e7f380b5368341bb2f7803c99a5e639347f890acb57b5b79`
on Windows and
`b43920e01994c636ea07eaac449c33ee74272b239572c2845cda08307068447b`
on Ubuntu.

#### Separate local verification

Windows Release passed 9,311 hardware-free assertions. WSL GCC Debug and
Ubuntu GCC Release each passed 9,282 hardware-free assertions, 17 private
Pulse and 67 private ALSA checks. Both private timing selectors refused to
start outside their fixture on WSL. The ordinary suite opens no endpoint.

A preliminary WSL GCC Debug private Pulse run reported one busy-phase
underflow, with 95.563 ms between writes despite at most 6.738 ms between
service starts in that phase. It accepted all 196 changes. The revised
harness on a fresh private server also accepted all 196, with no reported
underflow and at most 24.204 ms between busy writes. The first event remains
unexplained. WSL thread CPU exceeded wall time in both busy phases, so
those CPU readings are unsuitable for estimating utilisation. The local
reports are `pulse.log` and `wsl-pulse-revised.log` under `build/audio-4`.

### Stage 2A delivery

At Stage 2A `CAudioRun` owned the tone. It still owns one inline block of
up to 2,048 stereo float frames (16 KiB retained for the execution lifetime).
Generation commits frames into that block at the rate supplied by the
output. The output borrows
the samples only during a write. Its return value advances acceptance by the
written prefix. The next write offers the retained suffix first, even if the
generator parameters or writable capacity have changed. Cancellation discards
any pending suffix. A new run resets the generator and counters.

Priming allows up to four writes before start. A service check offers at most
one block. Zero capacity causes no generation or write. Short or zero writes
defer retry by 5 ms. Completion requires consumption of the entire finite
tail. Physical presentation remains a separate listening check.

The hardware-free Audio suite drives this operation through a scripted output
without a queue. It compares the complete recording against uninterrupted
generation, changes the harmonic workload while a suffix is pending, delays
the last frame and exercises cancellation, failed writes and reopening.
A separate refill exercise consumes the entire primed buffer, verifies
immediate bounded refills and varies the harmonic workload while ambient
Morphic allocations are refused. The optional workload uses up to 16
additional harmonics with continuous oscillator phase. Ordinary playback
keeps the single tone. The sustained test drives actual Audio execution
for 15.5 simulated seconds (744,000 frames at 48 kHz) with additional busy
invocations, compares each refill with uninterrupted generation and closes
the connection while playback is active.

Current [direct POD connections](direct_pod_connections.md) carry test
requests/results through Host-owned fixed 1,024-message rings. Host handles connection
controls, not test payloads. Normal runs consume their result before closing;
unload and shutdown cancel unfinished work and wait for device cleanup before
endpoint quiescence. The initial validation record below predates this migration.

Executive runs Rendering, then Audio, then the existing acceptance flow. Its
generic module-test watchdog remains a stall detector; the
[execution design](module_preamble_design.md) records bounded timing retries and
the separate sustained timing-unavailability failure policy. Audio success
requires exactly `success` with `1/0/0`. A missing default WASAPI endpoint
or successful enumeration of zero PulseAudio sinks can produce `unavailable`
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

## Historical Stage 1 and 1A failure evidence

The retired adapter and its device-free fixtures can be inspected at
`27ae3e37`. Its single-producer/single-consumer ring handled variable
callback demand, concurrent publication, wrap, startup bursts, silence
on starvation and recovery without advancing the generator for inserted
silence. Those checks applied to the removed callback mechanism.

The private initializer corrected two miniaudio 0.11.25 failure paths.
Exhausting the backend list could clear acquired native handles, and
a partial mutex acquisition after backend success needed individual
release tracking. A separate device setup correction released a stop
event after backend rejection. After successful backend setup, a later
converter, buffer or worker failure could leave the device marked
uninitialized, so ordinary uninitialization would return without cleanup.
The adapter released only acquired resources and never joined a worker
that failed to start.

The historical tests injected both mutex failures, backend rejection
and allocation failures through worker preparation. They checked
reallocation preservation, cross-thread release, repeated opens, callback
quiescence, double close, destructor cleanup and empty attribution.
An observed allocation failure took precedence over device absence.
These failure cases explain the old private corrections. The current
suite exercises the corresponding native ownership boundaries directly.

## Automated coverage

The ordinary Audio suite covers sample continuity across generation
partitions, stereo equality, frequency, envelope endpoints and padding
at 44.1/48/96 kHz. It exercises asynchronous preparation, clock errors,
overall and no-progress deadlines, completion races, busy and invalid
requests, result backpressure and cancellation. Fake outputs exercise
failed open, start, refresh and close, including cleanup and reopening.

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

Linux automated acceptance at that checkpoint used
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
