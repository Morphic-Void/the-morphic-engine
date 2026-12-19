# Linux X11 Vulkan rendering

**[LP09](../backlog/linux_parity.md#lp09) · Linux RX 7600 qualification, 19 December 2026**

The Linux hardware checks passed with effective core and synchronisation
validation. Ritchie witnessed the triangle during [three timed runs](#timed-physical-runs).
See [scope and limits](#scope-and-limits) for controlled fault coverage
and the distinction between visible output and completion.

Investigation at `bc46870`, after [LP08](linux_x11_vulkan_surfaces.md).
The first target is native Linux x86-64 on X11, AMD Radeon RX 7600 with
RADV. Preserve Windows and headless operation. The engine already has both
workloads. The main gaps are running them with verifiable Linux evidence
and following a live session through changes of window, surface and device.
The investigation below describes the baseline. See
[implementation and qualification](#implementation-and-qualification)
for subsequent work.

## Discussion and decisions

On 18 December Ritchie agreed decisions A–F, the
[six review sections](#review-and-validation-sections) and the
[validation split](#evidence-and-regression). He authorised implementation,
review and delivery in those sections, including an early check of the
installed layer and progress checks around each live sighting.

### Implementation discretion

The decisions, required behaviour and validation coverage define LP09.
Source locations, suggested mechanisms, reporting formats and example
test sequences are guidance. Choose the simplest maintainable approach
that establishes the required outcomes. Change production code only for
a demonstrated integration gap or defect.

Reuse existing checks and evidence where they establish the same behaviour.
Combine compatible scenarios and share evidence across sections. Keep
fixture reporting proportionate to the claims it supports. Discuss
substantive architectural changes, changes to agreed behaviour or reductions
in coverage with Ritchie.

### Agreed with Ritchie

- **A. Validation, 18 December.** Require demonstrably active core and
  synchronisation checks for hardware compute and presentation. Try the
  installed layer first. Refer any machine shortfall to **Morphic Linux
  Administration**. A core-only pass leaves qualification open.
- **B. Visible output, 18 December.** Use a witnessed live observation on
  the physical X11 desktop with window identity and timing. Retain no desktop
  pixels. This trades replayable images and automated image comparison for
  a contemporaneous witness record.
- **C. Recovery, 18 December.** Exercise real resize, minimisation, restore,
  ordinary close, explicit fresh setup and resumed drawing on RADV. Also
  require a separate explicit logical-device replacement during rendering
  on the same RX 7600. Force zero extent, precise loss points and held
  completions in controlled cases. Keep destructive faults off the desktop.
- **D. Session control, 18 December.** Preserve the strict 600-present
  baseline. Add separate bounded, explicitly stopped interactive `RunTests`
  scenarios with progress checkpoints, per-generation counts and fixture-only
  reporting. A finite run alone could finish before a witness or window
  manager responds.
- **E. Worker process parity, 18 December.** Include Linux equivalents of
  **all nine** Windows Rendering worker process cases in LP09. The initial
  proposal to leave unmatched worker process schedules for LP11 was
  superseded. [LP11](../backlog/linux_parity.md#lp11) retains the broader
  lifecycle comparison, ELF image removal, fresh state and symbol isolation.
- **F. Worker fixtures, 18 December.** Share the existing C++ fixtures and
  lifecycle Executive. Keep the Windows PowerShell checker. Compare the
  Linux Python checker against the same case expectations. This preserves
  Windows coverage and requires explicit review for drift between checkers.

### Inherited constraints

Keep [LP08 C1 and G](linux_x11_vulkan_surfaces.md#discussion-and-decisions).
Confirmed surface loss retires that window session. Only a new explicit
setup after retirement can obtain a fresh ordinary window, identity,
Rendering connection and surface. Revalidate support and reuse a sufficient
healthy device. Insufficiency requires an explicit transition. Never reopen
automatically on close or shutdown. Platform still owns native events and
the backing window. Other borrows can delay its destruction.

Keep [current scope](../backlog/current_scope_backlog.md) and the
[existing worker split](rendering_vulkan.md#workers-and-ownership).
Ordinary startup, the public application workflow, the shader roadmap and
the saved capability audit remain outside LP09.

## Evidence at the baseline

| Evidence | What it establishes | Limit |
|---|---|---|
| Workstation administration record, 16 December | The separate smoke program verified 4,096 integers. A bounded `vkcube` run used RADV. | Neither executed Morphic's workloads. |
| [Earlier Rendering evidence](rendering_vulkan.md#earlier-qualification) | Windows x64 had native compute and triangle runs with validation and a process-bound visual capture. Linux had engine compute on software. | Earlier binaries and platforms. No Linux hardware readback or visible engine output follows. |
| [Windows consolidation](rendering_vulkan.md#consolidation-evidence-on-12-december-2026) at `32ed2636` | Required validation passed on x64 Release with two 256-word readbacks and 600 graphics completions and presentation releases. Controlled transition with a held present was corrected on x64 and Win32 Release. | No fresh visual capture at that checkpoint. Native Windows desktop coverage at the LP08 revision remains open. |
| [LP05 Core](rendering_vulkan.md#lp05-core-audit--18-december-2026) and [LP08 physical desktop](linux_x11_vulkan_surfaces.md#native-device-and-close-fixtures) | RX 7600, RADV NAVI33, Mesa 25.2.8. LP08 selected family 0 for graphics and presentation, EXT maintenance, FIFO, 1280 × 720, B8G8R8A8 sRGB, four requested images. Device 1 and grant 1 remained usable through ordinary close and explicit setup. | Surface selection only. No actual swapchain image count, draw, present or live recovery. Xephyr used llvmpipe. |
| [LP08 integrated and regression checks](linux_x11_vulkan_surfaces.md#integrated-qualification) | Real Host workers, input and report refresh across replacement on Xephyr. Headless GCC and Clang Debug and Release passed 43/43 CTests each. | Preserve those paths. Neither a headless pass nor controlled Vulkan establishes hardware execution. |

The saved GCC Debug `lp08-s6/radv-close` surface record and ordered log
agree with the LP08 selection, destruction and protected queue use. The
separate `lp08-s6/sync` log stops at preflight for missing
`VK_EXT_layer_settings`. These are observations from saved files. Reconfirm
the device UUID, driver and layer for the actual LP09 processes.

## What the existing fixtures cover

Apply the [runtime audit's comparison rule](../project/runtime_test_instrumentation_audit.md#reading-the-remaining-work).
Match the trigger, what is still held, and the observable result. A successful
shutdown cannot establish refusal to retire early.

| Path | Existing checks | Remaining distinction |
|---|---|---|
| [Controlled workers](../../tests/rendering_workers/controlled.cpp) and [bound coordinator](../../tests/rendering_workers/coordinator_cases.hpp) | Partial startup with zero to two children, late or rejected links, activation, pressure, drains in both orders, marker ordering, invalid messages, failed wakes and Platform acquisition. | `MorphicTests --rendering-workers` has a [watchdog runner](../../tests/rendering_workers/run_tests.py). The GCC Debug compile database includes it. [CMake](../../CMakeLists.txt) does not register that runner as a CTest. Callback tests cannot prove two real threads ran or joined. |
| [Windows lifecycle script](../../tests/module_lifecycle/run_tests.ps1) and [process assertions](../../tests/rendering_workers/process_checks.ps1) | Startup and reactivation, Platform first use and reuse, drain and pressure with eight requests each way and a busy ninth, held child result, late creation, worker and link failure, independent progress while Prep is held after compilation. | A separate [fixture](../../tests/rendering_workers/fixture.cpp) built with MSBuild uses `getenv_s` and synthetic peer work. Its independent Rendering operation shifts an integer. No Linux CMake fixture target or GPU proof. |
| [Production Host runner](../../tests/vulkan_audit/run_tests.py) | Normal peer closure markers, pair preparation before stop, zero outstanding at destruction and actual joins for both endpoints. [Device checks](../../tests/vulkan_audit/device_runner.py) add protected access, ordinary close and replacement. | Reuse these checks for real workloads. The [worker process cases](#worker-process-cases) still need to force failure, held results, late creation and independence on Linux. |
| [Controlled Vulkan dispatch](../../tests/vulkan_audit/session_native.cpp), [compute](../../tests/vulkan_audit/compute_controlled.cpp) and [peer schedules](../../tests/vulkan_audit/ownership.cpp) | Test exact native failures, delayed completions, cleanup and retained parents, cancellation, resource replacement and exclusion between workloads. | `MorphicTests --vulkan-audit session-native` drives a controlled dispatch. `run_tests.py --suite session-native --host …` drives the real engine. Label these separately. |

At the baseline, the [case dispatcher](../../tests/vulkan_audit/audit_cases.cpp)
added four to the `session-window-N` suffix for the internal pipeline
scenario. The later [cases 85–87](#controlled-recovery-and-shutdown)
add seven to skip the three mixed compute and presentation schedules.
[Linux CI](../../.github/workflows/linux-ci.yml) selects 33–37, 39 and 41
using isolated X11 with controlled Vulkan. [Windows CI](../../.github/workflows/windows-ci.yml)
selects 33, 34, 39 and 41. These cover DPI-only change, zero surface extent,
family changes and admission against fresh support including loss. Linux
also selects close with pending use and transition with a held present.
The [Python list](../../tests/vulkan_audit/device_runner.py) is a subset.
Additional C++ cases exist for resize with both proofs held (5), initial
minimisation (6), suboptimal acquisition (8), repeated out-of-date acquisition
(9), shutdown with graphics or present held (19–20), format change (42)
and coalesced resize (58). Check actual dispatch, assertions and required
[isolated XCB setup](../../tests/test_suites/PlatformWindow_test_cases.cpp)
before counting any additional case as passed.

### Worker process cases

The [lifecycle Executive](../../tests/module_lifecycle/executive_execution.hpp)
requests production `rendering.main` for startup and
`rendering.workers-fixture` for the other eight. The latter uses the
[fixture binding](../../rendering/module/binding/rendering_binding.cpp),
production coordinator and worker handlers, [controlled gates](../../tests/rendering_workers/lifecycle_gates.hpp)
and its own peer types. The Platform case also selects the
[pumped provider](../../tests/rendering_workers/platform_fixture.hpp).
These cases need a real Host and native threads. They can run headless
without a physical GPU.

| `render-workers-` suffix | Required trigger and outcome |
|---|---|
| `startup` | Load, unload and activate production Rendering again. Observe two ready pairs with new endpoints and connection tokens. |
| `drain` | Hold peer results until closure. Each side admits eight, refuses the ninth as busy and settles all eight without failure or outstanding work. [Cancelled results](../../tests/rendering_workers/peer_operations.hpp) count as settled. |
| `pressure` | Exercise the same bidirectional limit with normal publication enabled. Check actual settlement on both endpoints. |
| `child-first` | Hold one admitted result. Observe Prep locally prepared and the receiver still pending before delivery. Verify consumption, receiver preparation and full drain. |
| `late-create` | Hold admitted creation into preparation, release during preparation, then observe both children prepare and stop without a ready pair or published closure marker. |
| `failure` | Refuse required Rendering startup once. Correlate the failed endpoint and Host failure with exit 1. |
| `link-failure` | Close the required sibling link. Distinguish this failure from startup refusal and verify the matching worker and Host failure with exit 1. |
| `independent` | Compile the [probe pixel shader](../../tests/rendering_workers/shader_probe.hpp) on Prep, hold Prep, observe Rendering complete its own work before releasing Prep. |
| `platform` | Trigger first use after readiness on both endpoints of both activations. Check one provider, one dependency edge per pair and provider preparation after Rendering endpoints retire. |

For every case retain the expected exit (zero except the two failures),
PID, requested and effective workers, watchdog outcome and sequence-ordered
normal and direct logs. Check distinct threads within a connected pair,
participation and activation before readiness, exact peer tokens and
one closure marker published and consumed per endpoint on normal linked
shutdown. Require local drain before preparation and both prepared before
ordinary stop. Check zero outstanding at destruction, then join, then
endpoint retirement even for the failures. Reject unrelated diagnostics,
unexpected Platform acquisition and timeouts. Do not infer actual ELF
unmapping from a Host retirement event.

**Linux integration guidance.** The [Lifecycle Executive and WorkerPlatform](../../visual_studio/MorphicLifecycleFixture.vcxproj)
and [Rendering worker fixture](../../visual_studio/MorphicRenderingWorkersFixture.vcxproj)
projects describe the roles, private module visibility, identity, type
registry, Basis and DXC dependencies. Reusing project source extraction
is one option. The [extractor](../../tools/cmake_sources.py) currently
admits the exact shader compiler metadata only for Rendering and Tests.
If extended, keep that exception narrow and test rejection of altered metadata.

Check portability of environment reads in the [lifecycle](../../tests/module_lifecycle/fixture.cpp)
and worker selectors. The existing [instance signals](../../tests/rendering_workers/fixture_progress.hpp)
can help isolate each process. Choose watchdog limits appropriate to the
runner. The Windows process cases allow 30 seconds and the controlled
worker runner allows 20 seconds.

## Linux integration gaps

### Running the workloads

- [Runner admission](../../tests/vulkan_audit/run_tests.py) already permits
  Linux Core compute and graphics pipeline creation with
  `--allow-linux-native`. Preserve this opt-in. The runner limits the
  Linux presentation profile to bootstrap, audit and device suites.
  `session-native` requires presentation, `required`, a layer manifest,
  source bundle and an explicit watchdog. Its monitor uses Win32 `user32`.
  Enabling the argument alone would still fail.
- [Qualification](../../rendering/runtime/vulkan/vulkan_qualification.cpp)
  already uses explicit Rendering `RunTests` to ensure a device, use a
  protected queue, prepare a pipeline and collect artifacts. It excludes
  transition, close and reuse selectors when running a pipeline. The
  [device fixture flag](../../rendering/runtime/vulkan/vulkan_qualification.hpp)
  also excludes pipeline runs. The LP08 surface files with the X11 identity
  therefore cannot simply be assumed present. Keep recording identity
  independent of the device close fixture's special status wait.
- [Device qualification](../../tests/vulkan_audit/device_runner.py) checks
  requested UUID words. The pipeline and session checks lack that comparison.
  [Compute](../../tests/vulkan_audit/compute_runner.py) checks that the two
  reports agree on a UUID. Agreement alone could qualify the wrong device.
  Bind every workload to an explicit, independently identified RX 7600 UUID
  and RADV driver, with the selected capture, family, generation and grant.
  The first enumerated device, a name substring or a numeric XID is inadequate.
- [Pipeline checks](../../tests/vulkan_audit/pipeline_runner.py) expect
  a single device lifetime and a single sequence of three graphics jobs.
  The [session runner](../../tests/vulkan_audit/session_runner.py) checks
  that terminal bytes exist, then relies on logs for the counts. Neither
  establishes what happened across multiple generations. Bind the
  [terminal result](../../rendering/runtime/vulkan/session/vulkan_session.hpp)
  to the run and check the expected identities, outcome, failures, counts
  and cleanup. Reject missing or contradictory evidence.
  [`CSessionPrep::receive`](../../rendering/runtime/vulkan/session/vulkan_session_prep.cpp)
  already checks native size, version, correlated identities, cleanup,
  failure classifications and counter bounds. The runner can use fixture
  summaries of validated results without duplicating the native layout in
  Python. Keep raw structures local to their matching build.

### Proving validation

The [engine](../../rendering/runtime/vulkan/vulkan_instance.cpp) in
`required` mode enables Khronos validation and debug utilities. Its separate
`synchronisation` mode requires `VK_EXT_layer_settings` and supplies
`validate_sync` at instance creation. The Windows session harness uses
`required` with isolated layer settings. The engine's `validate_sync` log
reports its own request. Only the layer can confirm what took effect.

The installed 1.3.275 manifest names `libVkLayer_khronos_validation.so`
without a directory. [Session configuration and checks](../../tests/vulkan_audit/session_runner.py)
assume a file beside the manifest or an absolute path, a loader line ending
in a Windows DLL and a `Current Validation Enabled` list. This also affects
validated compute. The installed library contains the earlier
`Current Enables` and `Current Disables` format. Khronos documents
[synchronisation and queue checks](https://github.com/KhronosGroup/Vulkan-ValidationLayers/blob/v1.3.275/docs/synchronization_usage.md).
The matching [settings reader](https://github.com/KhronosGroup/Vulkan-ValidationLayers/blob/v1.3.275/layers/layer_options.cpp#L319-L439)
reads per-process settings and the [startup report](https://github.com/KhronosGroup/Vulkan-ValidationLayers/blob/v1.3.275/layers/vulkan/generated/chassis.cpp#L197-L246)
reports the effective flags. This makes the installed layer worth trying.
Its suitability for these runs is unproved.

**Evidence for decision A**

1. Identify the validation library actually loaded by each hardware
   process and the settings in effect. Unambiguous loader diagnostics,
   a process mapping or equivalent evidence can establish the file's
   identity. A manifest alone cannot. Try `required` with isolated settings
   on the installed layer first. Exclude conflicting inherited overrides.
   Preserve the explicit synchronisation preflight and Windows checks.
2. Match the effective status to the layer version. For 1.3.275 verify
   the intended settings file and explicit synchronisation enable. Check
   that core, parameter, lifetime, thread, object-use and queue-submit
   checks remain active. Reject a different library or missing, conflicting,
   unreadable or unrecognised status.
3. Check layer and engine output through destruction. Require zero errors,
   hazards, dropped, truncated or invalid diagnostics. Investigate warnings
   and settings errors. Distinguish an unavailable validation configuration
   from a rendering failure. Refer machine shortfalls to Administration.

## Workloads and acceptance evidence

### Shader preparation and compute

Regenerate both source bundles with the matching build's
[fixture generator](../../tests/vulkan_audit/pipeline_artifact.cpp).
Link each hardware workload to the current bundle, compiler and pipeline
it used. Verify successful preparation, use and retirement. The compiler's
rich output stays intact and [native creation](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_native.cpp)
uses the derived modules. Reuse [artifact checks](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_artifact.cpp)
and controlled cases for reflection, stage interfaces, permitted SPIR-V
changes, compiler absence, malformed artifacts and partial creation.

For [compute-u32](../../tests/vulkan_audit/fixtures/compute_u32.hlsl) run
the real engine with Core, no `DISPLAY` and no WSI or optional device
features. RenderPrep fills a fresh 1,024-byte storage range with sentinels,
flushing if noncoherent. [Rendering](../../rendering/runtime/vulkan/compute/vulkan_compute_native.cpp)
orders host writes before compute and shader writes before host reads,
dispatches four groups of 64 and polls the submission fence.
[Prep](../../rendering/runtime/vulkan/compute/vulkan_compute_buffer.cpp)
invalidates if required, copies and verifies the words, unmaps and frees.
Verify two distinct operations using the same pipeline and grant. For each,
require one submission and completion, all 256 owned words equal to
`3 * i + 7`, zero mismatches, execution quiescence, buffer return and
cleanup. Retain both reports, allocation, memory type, coherency and queue
facts. Use controlled noncoherent, cancellation, mismatch and unproved
completion cases where hardware did not take those paths.

For the [triangle](../../tests/vulkan_audit/fixtures/triangle.hlsl) use the
existing vertex and fragment recipes and one colour attachment. Keep a
creation-only result separate from execution. Successful preparation and
retirement in the full session can supply common pipeline evidence.
A separate creation case is useful only to isolate a failure or qualify
a distinct path.

### From a drawable window to retirement

The shared [owner](../../rendering/runtime/vulkan/session/vulkan_session_owner.cpp)
and [native session](../../rendering/runtime/vulkan/session/vulkan_session_native.cpp)
already implement the following sequence. Use this as a reference for
what each observation proves. Combine native results with targeted
controlled assertions. A full trace of every frame or image is unnecessary.

| Stage | What to verify |
|---|---|
| Admission | A live provider, window and surface match the prepared resource and device. Read the current presentation revision, recheck support and configuration, use only created queues. Hold the pipeline read and the exclusive workload reservation even while paused. |
| Swapchain | Establish successful creation, actual extent, configuration and enumerated image count for the generation. The shared path checks the 16-image bound and uses exclusive sharing for one family and concurrent sharing for distinct families. A generation number assigned before native creation cannot prove success. |
| Acquire | A zero-timeout acquire returning timeout or not-ready defers. Success or suboptimal transfers one image and an acquire semaphore obligation. Wait for any prior presentation proof for that image before reusing its resources. |
| Draw and submit | One graphics submission in flight. Reset commands safely, clear black, use the current viewport and scissor, draw three vertices and transition to present layout. Wait on acquisition at colour output, signal that image's render-finished semaphore and track the graphics fence. |
| Accept a present | The present queue waits on the render-finished semaphore. Only success and suboptimal advance the frame budget. An out-of-date or surface-lost present still enqueues queue work under [Vulkan's present rules](https://docs.vulkan.org/refpages/latest/refpages/source/vkQueuePresentKHR.html). |
| Prove completion | Successful graphics fence observation proves submitted work finished. A separate [maintenance fence](https://docs.vulkan.org/refpages/latest/refpages/source/VkSwapchainPresentFenceInfoKHR.html) per image proves the relevant presentation resources can be released. It may signal before display completes. Neither proves scanout or visible output. |
| Drain | If acquisition was interrupted, consume an outstanding acquire signal by a wait-only submit when needed. Prove device uses ended before [releasing an unused acquired image](https://docs.vulkan.org/refpages/latest/refpages/source/vkReleaseSwapchainImagesKHR.html). Account for pending presents independently. Keep the first failure and cleanup failure distinct. |
| Retire | After proof, destroy command resources, framebuffers before views, per-image and shared synchronisation objects and the swapchain. Release the session pin and reservation. An ordinary stop can retain the installed pipeline, device and surface. Their final retirement needs its own evidence. |

**Two different counting rules.** The existing `triangle-present` scenario
starts a session with a budget of 600. The [Prep fixture](../../rendering/runtime/vulkan/vulkan_qualification.cpp)
requires 600 accepted presents, one graphics completion per submission
and as many releases as acceptances. Keep the strict Python check that
all five counts equal 600 (acquisitions, submissions, accepted presents,
graphics completions and presentation releases). Account for any rebuilds
separately.

For a changing session, reconcile the following counts per generation
and against its terminal. Aggregate equality alone can hide a missing
release offset by an unrelated one.

- On a clean drain, successful acquisitions equal images handed to enqueued
  presents plus acquired images explicitly released. Distinguish timeouts,
  failed enqueue and loss.
- Successful submissions include draws and wait-only cleanup. Graphics
  completions must cover both. A submitted draw can be drained without a
  present.
- Accepted presents count only success and suboptimal. Presentation releases
  must cover **all** enqueued present obligations, including out-of-date
  returns. For example, one rejected out-of-date present followed by 600
  accepted presents can require 601 releases.
- Check image ownership and pending fences at each generation boundary.
  A loss outcome, ambiguous operation or failed cleanup has its own
  assertions. Never turn device loss, timeout, a diagnostic poll, a worker
  join or a retained-parent exit into a successful fence observation.

### Witness record

For decision B, match the launched process, display, client XID and all
four words of `_MORPHIC_WINDOW_ID` to the live client. The
[LP08 verification pattern](../../tests/vulkan_audit/device_runner.py)
uses a separate monitor connection. Correlate the client with the active
session and generation. Recheck process liveness, mapping, identity and
geometry around observation and before each action. A reused number,
title or focus cannot establish identity. Act only on this client.
Never read Platform's event stream.

Record the witness, run, observation time bracket, matching progress
before and after, client extent and what was visible. Look for the expected
triangle against black with opposing red and green gradients and a constant
blue component. Repeat after resize and restore and identify the fresh draw
after replacement. Mark an obscured, missed, stale or unmatched sighting
unverified. Keep text and identity evidence only. Retain no desktop pixels.

The witness establishes that the triangle was visible during the interval.
Only the session and retirement evidence can account for operations and
resources. A bounded interactive run can supply the steady sighting and
the observations after window changes. The witness need not catch the
600-present run or repeat the observations for each compiler.

## Session checks

### Control and observation

Keep interactive `RunTests` scenarios separate from the strict baseline.
Use explicit stop, a finite scenario deadline and an independent process
watchdog. Continue Host, window, cancellation and cleanup service while
waiting. Expiry fails the case and should request orderly stop where
possible. A killed process cannot pass cleanup. The existing
[session start and stop](../../rendering/runtime/vulkan/session/vulkan_session_prep.cpp)
with zero frame budget is one option for the
[qualification driver](../../rendering/runtime/vulkan/vulkan_qualification.cpp).

Use bounded fixture-only reporting on the owning worker lanes. Give the
[monitor](../../tests/vulkan_audit/run_tests.py) enough evidence to establish
progress, suspension, recreation, resumed drawing and retirement as each
case requires. Tie checkpoints and per-generation counts to the run and
session. Ordered logs and counter differences may suffice. Choose the
format and delivery mechanism to suit the fixture. Make gaps or overflow
visible. A sent request or elapsed delay alone cannot prove an effect.

Resize, minimisation, same-size restore and explicit stop can share one
interactive run if each outcome remains observable. Keep logical-device
replacement as a separate native case.

### Changes during rendering

| Trigger | Required observation | Where to prove it |
|---|---|---|
| Resize and coalesced changes | Observe the settled client dimensions and presentation revision. Drain the old generation, query the live surface, rebuild for the new configuration and draw at the final extent. Reuse a compatible pipeline, surface and device. | Real X11 manager and RADV, plus controlled holds and changes between acquire, submit and present. |
| Minimise and restore | Confirm manager-reported minimisation, even with retained nonzero geometry. Suspend new acquisition and drawing while still servicing outstanding work. On restore at unchanged size require a later revision, fresh checks and resumed progress. | RADV using the [desktop probe's state checks](../../tests/host_pump/x11_probe.hpp). Unmap alone is insufficient. |
| Zero extent | Distinguish a non-drawable client from a drawable client with zero Vulkan extent. Keep the borrow. Prove no new frames or zero-sized swapchain, no spin, continued fence service and wake on a new revision. Exercise stop while paused too. | Controlled Platform and Vulkan facts. Record real zero extent only if observed. |
| Constant-size change | Recheck families, format, colour space and configuration. Rebuild on a changed queue assignment even at fixed size. A changed recipe format needs preparation. Missing enabled support needs setup. A DPI-only change need not rebuild. | Controlled, including split-family sharing. Do not claim that the physical run exercised a different family. |
| Suboptimal or out of date | Count suboptimal presentation as accepted. Drain before recreation. Distinguish acquire without an image from present with an enqueued wait. Check the existing suppression of repeated identical suboptimal rebuilds and pause on repeated unchanged out-of-date results until a new revision. | Controlled at acquire and present. Retain natural RADV outcomes without requiring a particular resize return code. |
| Ordinary close during drawing | Match the verified client and close protocol. Stop admission, drain, retire the surface and disconnect. Verify protected use of the same healthy device and grant after close. Wait for availability, explicitly set up a fresh window and surface, prepare for the fresh binding and present again. | RADV, plus controlled delayed graphics and presentation and an independent input borrow. |
| Confirmed surface loss | Exercise [C1](linux_x11_vulkan_surfaces.md#recovery-after-surface-loss) after work was enqueued. Prove the held obligations block premature retirement, then finish cleanup, explicitly recreate and draw again. | Controlled Vulkan with XCB clients. Keep Platform connection loss and private client failure distinct from a Vulkan loss result. |
| Explicit transition | Request replacement during live drawing, targeting the same UUID. Observe commitment, session closure, old work and grant retirement, a new logical-device generation, a fresh grant, compatible preparation and another accepted and released present. | Separate RADV case. Also hold presentation across commitment in controlled dispatch and check failed preflight leaves a healthy generation usable. |
| Device loss or unresolved proof | Stop affected admission. Distinguish device loss from surface loss and from explicit replacement. Refuse healthy reuse of a lost device. Preserve affected parents when safe cleanup cannot be established. | Controlled results only. No deliberate GPU reset, driver disruption or destruction of a desktop connection. |

The [device owner](../../rendering/runtime/vulkan/device/vulkan_device_owner.cpp)
can retire a surface once dependent native session work has settled.
The [pipeline consumer](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_consumer.cpp)
keeps accepted objects alive until their last reader releases them.
Withdraw or replace a resource tied to a retired surface. Never admit
its stale binding on the fresh window, including numeric XID reuse.
Retaining a device does not make an old pipeline descriptor current.

**Missing recovery proof.** [`session-window-41`](../../tests/vulkan_audit/ownership.cpp)
tests a surface query failure before submission. Controlled native loss
and LP08 explicit setup are also covered separately. Exercise the full
sequence in a controlled case during active drawing. With presentation
release outstanding after surface loss, prove further drawing stops and
the swapchain, surface, private client and dependent parents remain live.
Once released, verify the loss result and retirement, explicitly request
fresh setup with the original healthy grant and prove another draw,
graphics completion and presentation release. Reuse existing checks for
refusal when a newly required queue lies outside the created set.

One option is to allow a successful present to complete, then return
`VK_ERROR_SURFACE_LOST_KHR` from a later present and hold its fence.
That rejected present still owes release. The
[controlled driver](../../tests/vulkan_audit/session_native.cpp) normally
returns image zero, so holding the first fence too soon can block reuse.

### Shutdown evidence

Verify resource dependencies in their own order. Do not impose a single
global ordering between independent consumers or racing log writers.

- Prove final graphics and presentation drain and session child destruction
  before retiring the swapchain's surface. Destroy the surface before
  disconnecting Rendering's XCB client. Disconnect before quiescence.
  Platform can wait longer for independent users.
- Check pipeline retirement exactly once, compute allocation return and
  outstanding batch completion before the parent grant can be returned.
  Verify consumed returns, device destruction, instance destruction,
  diagnostics and loader unload. A healthy device can outlive a surface.
- Follow both worker endpoints through closure, preparation, stop, zero
  outstanding destruction, actual join and retirement. Exercise preparation
  with unconsumed results and withheld completions in controlled cases.
  Record deliberate retention separately from fully drained exits.

## Review and validation sections

These six sections organise review. One run can supply evidence for
several sections. Review changed behaviour with focused checks before
broad regression.

| Section | Review focus | Evidence for review |
|---|---|---|
| 1. Worker process parity | Shared fixtures, Linux build and Python checker compared with PowerShell. | Controlled workers and all nine headless process cases with one and two requested Host workers. Check effective counts and any changed build rules. |
| 2. Validation and identity | Opt-in, layer loading, settings and device selection. | Prove RX 7600 UUID, RADV, loaded layer and effective checks for both hardware workloads. Preserve Windows and Core profile checks. |
| 3. Fixed pipelines and readback | Current fixtures, both shader paths, native preparation and deterministic compute. | Controlled artifact, native failure and compute checks, two validated hardware readbacks and pipeline retirement. |
| 4. Presentation baseline | Explicit Linux presentation opt-in, client identity and generation accounting. | Controlled session and pipeline cases, strict RADV 600-present run, graphics completion, presentation release and cleanup. The steady live sighting can come from section 5. |
| 5. Window changes | Interactive resize, minimisation, same-size restore and explicit stop. | Extents, revisions, pause, resumed progress and live observations on RADV. Controlled zero extent, held completions, out-of-date and suboptimal paths, family and format changes. |
| 6. Recovery and shutdown | Ordinary close and fresh setup, active surface loss, explicit transition, device loss and retained parents. | RADV close, healthy reuse and redraw, plus separate same-GPU replacement and redraw. Controlled C1 recovery with retirement blocked, failed preflight and unresolved completion. Verify shutdown separately from workload success using evidence across sections. |

### Evidence and regression

- Keep evidence sufficient to reproduce each case and trace each claim to
  its run. Share common build, fixture and environment details across runs.
  Retain the relevant process identities, commands, outcomes, ordered logs,
  validation records, summaries and witness text. Keep monitor failures,
  timeouts and incomplete observations visible.
- Use targeted negative checks for changed evidence handling. Examples
  include a missing join, wrong UUID, missing synchronisation enable or
  incomplete session result. No general log replay framework is needed.
- Run the full hardware sequence on GCC Debug. Use an authorised physical
  X11 desktop for presentation and unset `DISPLAY` for Core compute and
  headless worker cases. Use the workstation's existing private audio
  wrapper where required. Exercise both effective Host worker counts
  across the hardware scenarios.
  Confirm the two readbacks and steady presentation on Clang Release
  to sample optimised code from the other compiler. Keep interactive
  fault schedules on the focused build unless a difference needs review.
- Keep hosted checks headless or isolated. Run the new worker cases and
  affected controlled checks with GCC and Clang x86-64 Debug and Release.
  Preserve the [Windows](../project/windows_ci.md) x64 and Win32 Debug
  and Release coverage, including the existing lifecycle script. Use
  [Linux CI](../project/linux_ci.md) for portable and Xvfb checks. Report
  native Windows desktop results separately. A hosted job cannot replace
  the physical RADV run.
- Review effects on affected consumers and the final current version-1
  contracts if any change. Regenerate affected data from the final build.
  Avoid repeating a passing matrix without a relevant change or unresolved
  concern. Record actual observed coverage, omissions and reasons before
  checking any [backlog item](../backlog/linux_parity.md#lp09).

## Implementation and qualification

### Installed layer probe

On 18 December, a headless `vulkaninfo --summary` probe reported the RX 7600
(`1002:7480`, UUID `00000000-2300-0000-0000-000000000000`, RADV NAVI33,
Mesa 25.2.8) and llvmpipe. With information reporting enabled, Khronos
1.3.275 named the isolated file supplied by `VK_LAYER_SETTINGS_PATH` and
reported `Current Enables: VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION.`
and `Current Disables: None.` The dynamic loader reported initialisation
and finalisation of `/lib/x86_64-linux-gnu/libVkLayer_khronos_validation.so`.
This established that the installed layer can report its settings. Each
Morphic workload still needs its own evidence through shutdown.

### Worker process qualification

[Linux CI](../project/linux_ci.md#rendering-workers) and local CTest use
the same Lifecycle Executive, WorkerPlatform and Rendering worker fixture
sources as Windows. The [Linux launcher](../../tests/rendering_workers/run_process.py)
uses a fresh runtime per process with `DISPLAY` unset. Each directory
contains the configuration, inventory, normal and direct logs, merged
`ordered.log`, console and `process-result.json` with the command, PID,
worker counts, exit and watchdog outcome. A Host unload event establishes
the lifecycle milestone. ELF unmapping remains under LP11.

Review compared the [Python checker](../../tests/rendering_workers/process_checks.py)
with [PowerShell](../../tests/rendering_workers/process_checks.ps1) and the
[nine triggers and outcomes](#worker-process-cases). Both use incident
sequence and check destruction, join and endpoint retirement, including
the two exit-1 cases. Linux also checks cancellations in the shared
settlement log. Each endpoint settled eight cancellations in drain and
child-first, and eight successful results under pressure. The receiver
can prepare locally inside delivery before the fixture logs consumption.
The check requires pending status and Prep's child result before delivery,
then consumption before the receiver's preparation result.

GCC Debug passed 1,305 controlled checks and all nine processes with
each of one and two effective Host workers. No watchdog expired. The
worker independence case compiled a pixel shader on Prep and proved
independent CPU progress on Rendering. Hardware execution needs separate
evidence. All 11 source extraction tests passed, including rejection of
altered DXC metadata and an unapproved project.

PowerShell accepted the same 18 Linux logs. Review tightened the Linux
link-failure check when closure beats coordinator readiness. Both workers
must participate and stop with the injected token. Prep can miss its
availability callback, but any observed activation must match the peer
and token. The corrected checker rejected 39 corrupted records and
accepted two simulated partial activations. The workstation retained the
logs and replay checks under `logs/Morphic-gcc-Debug/lp09-s1` and the
individual runs under `build/Morphic-gcc-Debug/rendering-workers`.

### Validation and hardware identity

The [Linux checker](../../tests/vulkan_audit/linux_validation.py) targets
this qualification machine. It recognises the installed Khronos 1.3.275
status, glibc loader trace and RX 7600 on RADV. Other versions or status
formats need review. Windows retains its [own checks](../../tests/vulkan_audit/session_runner.py).
Keep the explicit `--allow-linux-native` opt-in and supply the UUID
independently of the engine. The checker runs `vulkaninfo --summary`
without a display, excluding inherited driver, loader and layer overrides.
It matches the physical device, driver and version to the
[pinned selection](../../rendering/runtime/vulkan/vulkan_qualification.cpp)
before Prep releases the capture. The evidence follows the selection
through device creation, queue families, grant and pipeline resource.

On 19 December, GCC Debug Core compute PID 3333690 used one effective
Host worker, family 0, instance and device generation 1, grant 1 and
resource 1. Both selections matched the [probe UUID](#installed-layer-probe).
The loader identified the manifest, library and both layer insertions.
The PID-specific dynamic linker trace verified initialisation and
finalisation of the installed validation library and the build's DXC.
The informational lookup for `vkGetDeviceProcAddr` on Mesa's implicit
instance layer and [optional provider lookups](../../host/module/bound_module.cpp)
in the trace were independent of Khronos validation.

The layer reported the exact settings file, synchronisation enabled
and no disables. The manifest defaults enabled all six checks listed
in [decision A's evidence](#proving-validation), including queue submit.
The engine logged `validate_sync 0` because the isolated file supplied
the request. There were no layer errors, hazards or engine diagnostics
through instance destruction. A separate `synchronisation` attempt
(PID 3335055) correctly failed preflight on missing `VK_EXT_layer_settings`.
The installed layer suffices for `required` with the isolated settings.

The workstation record under `logs/Morphic-gcc-Debug/lp09-s2` contains
`compute.log`, `compute/results.json`, runtime `compute/native-dc4omy37`,
the separate preflight failure and the saved evidence checks. Review
verified 1,321 ordered incidents and 19 hashes. Controlled bootstrap,
device and selection passed 533, 884 and 30 checks respectively. The
presentation identity check used synthetic records at this stage.
The checker rejected 80 altered inputs. Review added continuity checks
across both logs and limited Mesa's lookup exception to its exact
informational message. Five sequence changes and ten loader message
changes were rejected on replay.

### Fixed pipelines and compute

Use matching builds of MorphicTests, Host and the modules. The following
workstation example uses the [private audio wrapper](rendering_vulkan.md#lp05-core-audit--18-december-2026).
Start in the checkout. For Clang Release select `Morphic-clang-Release` and
two workers. Preserve the separate directories for each run.

```bash
source ~/linux-administration/dev-env.sh
b="$MORPHIC_DEV/build/Morphic-gcc-Debug"
out=$(mktemp -d "$b/lp09.XXXXXXXX")
"$b/bin/MorphicTests" --vulkan-audit pipeline-fixtures --log-tag=lp09 --output-directory="$out"
uuid=00000000230000000000000000000000
layer=/usr/share/vulkan/explicit_layer.d/VkLayer_khronos_validation.json
env -u DISPLAY PATH="$MORPHIC_DEV/tools/pulse/bin:$PATH" python3 -B tests/audio/run_headless.py \
  python3 -B tests/vulkan_audit/run_tests.py --suite compute-native --profile core \
  --allow-linux-native --host "$b/bin/MorphicEngine" --workers 1 --watchdog 120 \
  --device-selection uuid --device-uuid "$uuid" --validation required --validation-layer "$layer" \
  --pipeline-sources "$out"/stage1c1-compute.lp09.p*.bundle --output-directory "$out/compute"
```

The 19 December runs used the same pinned DXC release. Both generators
produced identical compute and triangle source bundles. The
[pipeline checker](../../tests/vulkan_audit/pipeline_runner.py) checks
the source hash against the recipe, each compilation and assembly job,
both reflections, the rich and runtime modules and the exact permitted
metadata removals. It orders events on each worker independently where
peer consumption can race publication logging. Native triangle evidence
belongs to the presentation runs.

| Build | Host PID | Effective workers | Workstation evidence under `logs/` |
|---|---:|---:|---|
| GCC Debug | 3333690 | 1 | `Morphic-gcc-Debug/lp09-s2/compute` reused after checking the same binaries, bundles and ordered events |
| Clang Release | 3466874 | 2 | `Morphic-clang-Release/lp09-s3/compute`, runtime `native-81pg3jd7` |

Both used family 0 on the verified RX 7600 without WSI or optional
device extensions. The layer reported synchronisation enabled and no
disables through both runs. Each process used resource 1 and grant 1 for
operations 1 and 2. Each operation submitted once, completed once,
verified all 256 words, returned the buffer and reported complete cleanup.
All four 1,024-byte allocations used coherent host-visible memory type 2,
heap 0, flags 6, alignment 16 and a 64-byte noncoherent atom size.
The pipeline was destroyed once and its retirement consumed before grant
return, device destruction and instance teardown.

GCC Debug passed 7,238 reflection checks and 189,804 checks in 85
[controlled processes](../project/linux_ci.md#controlled-vulkan-pipelines).
These included 2,749 artifact checks, 220 native creation fault checks
and 4,620 compute checks. Noncoherent memory, cancellation, mismatches
and unresolved completions were controlled cases. The first harness
attempt misclassified four expected retention exits. The corrected test
checked six deliberate retention exits separately from clean drains.
See `logs/Morphic-gcc-Debug/lp09-s3` for the controlled records, both
rechecked hardware results and negative evidence checks.

The two builds rejected 188 alterations to the binary reports, including
truncation after the values and contradictions in the cleanup or memory
fields. The [readback checker](../../tests/vulkan_audit/compute_runner.py)
compares the matching build's report tail with the JSON and expected
success flags. It leaves the leading native structures opaque. A further
51 preparation and compute mutations and 12 incorrect retention results
were rejected. The shared CLI requires Python assertions for compute and
session qualification.

### Strict presentation baseline

The [Linux session runner](../../tests/vulkan_audit/linux_session.py) uses
an independent connection for metadata. Check the authorised, unlocked
X11 seat and the active physical output immediately before each run.
On the workstation, check `loginctl show-session` for the active seat
owner, `xrandr --current` and `xset q`. Defer if unavailable. With the
matching [generated files and variables](#fixed-pipelines-and-compute)
and the authorised display, use the following for GCC Debug. Use two
workers for Clang Release.

```bash
DISPLAY=:0 PATH="$MORPHIC_DEV/tools/pulse/bin:$PATH" timeout 175s \
  python3 -B tests/audio/run_headless.py python3 -B tests/vulkan_audit/run_tests.py \
  --suite session-native --profile presentation --allow-linux-native --allow-linux-presentation \
  --host "$b/bin/MorphicEngine" --workers 1 --watchdog 120 --device-selection uuid \
  --device-uuid "$uuid" --validation required --validation-layer "$layer" \
  --pipeline-sources "$out"/stage1b2-triangle.lp09.p*.bundle --output-directory "$out/session"
```

On 19 December, both processes used the RX 7600, RADV 25.2.8, EXT
maintenance, FIFO, family 0 and exclusive sharing. Each created one
1280 × 720 B8G8R8A8 sRGB swapchain, requested and enumerated four images
and used the prepared vertex and fragment modules. Both had effective
core and synchronisation checks and zero validation diagnostics. Each
recorded exactly **600 acquisitions, draws, submissions, accepted presents,
graphics completions and presentation releases**. Neither rebuilt, needed
a wait-only submission or returned an unused acquired image.

| Build | Host PID | Workers | Elapsed | Deferred acquires | Runtime below `lp09-s4/session/` |
|---|---:|---:|---:|---:|---|
| GCC Debug | 3678966 | 1 | 12.85 s | 7,623 | `native-bjic_92_` |
| Clang Release | 3689126 | 2 | 10.73 s | 7,780 | `native-alyau6mb` |

Both monitored clients were viewable on `:0` at XID 44040192. Their four
identity words differed. Each run bracketed the geometry check with
property reads on the live Host after the first accepted present.
The baseline was unwitnessed. No pixels were collected.

The [native ledger](../../rendering/runtime/vulkan/session/vulkan_session_native.cpp)
records creation after success, image enumeration and separate per-generation
counts for the fixture. The drain ended with no acquired image, outstanding
signal, pending fence, ambiguous operation or loss. Children were gone at
swapchain destruction. The session released its pin and reservation, the
pipeline retired and the grant returned. Surface destruction preceded
private client disconnect and quiescence. Both workers prepared, stopped,
were destroyed with zero outstanding work, joined and retired.

Both runs reported three [worker step overruns](../../rendering/runtime/vulkan/session/vulkan_session_native.cpp).
For swapchain creation, begin pass and swapchain destruction respectively
these were 3.900, 0.054 and 11.457 ms on GCC and 5.090, 0.737 and 11.237 ms
on Clang. The first GCC check rejected the warnings. Review traced them
to the worker deadline measurement and retained them with the exact
source, severity, session and incident. The reviewed checker passed the
original evidence. No frame-time guarantee follows.

See `logs/Morphic-<compiler>-<configuration>/lp09-s4/checked.json` and
the original `session/` directories. GCC Debug also retains commands,
review scripts and the 25 controlled cases (88,738 checks), including
the retained-parent exit. Both compilers confirmed the private
`SDeviceControl` fixture flag fits in existing padding. The session
terminal remains version 1 and 184 bytes. Both builds were regenerated
after removing a duplicate assignment. The source bundles matched.

Review checked every terminal field, including the two failure pairs
and cleanup status. Each run rejected 51 evidence changes and 12
inconsistent terminal words with recomputed log hashes. Two-generation
simulations rejected compensating counter errors and reused observations.
The corresponding live baseline used a single generation.

### Window changes during presentation

Use the [physical baseline command](#strict-presentation-baseline) on GCC
Debug with two workers, a fresh output directory and the same immediate
seat and output checks. Add `--session-changes rehearsal` for a short
automated check or `--session-changes timed` for the live witness. The
timed sequence gives seven seconds each at the initial size, resized
and restored, with two seconds minimised. Use `--watchdog 75` and a
120-second outer timeout. The strict baseline remains a separate case.

The [monitor](../../tests/vulkan_audit/linux_interactive.py) rechecks
the process, mapping, identity, manager state and client extent before
acting. A mapped, manager-hidden client needs the manager's activation
request to restore. The monitor asks Prep for orderly stop at the end or
on error. It has a 38-second limit and shorter deadlines per phase.
[Prep](../../rendering/runtime/vulkan/vulkan_qualification.cpp) checks
for stop every 100 ms with its own 45-second deadline. Rendering publishes
at most four samples per second, capped at 192. Each sample carries its
own session and generation and has a matching hash in the ordered log.
Verification requires continuous progress during each visible interval,
suspension during minimisation and a new support check before resumed
drawing.

**Unwitnessed rehearsal, 19 December.** GCC Debug Host 3898441 used two
workers and the validated RX 7600. On `:0`, XID 44040192 retained identity
`792243581 3073231941 3680360731 1443106901` throughout. Times are UTC.

| Phase | Interval | Revision | Generation | Client | Accepted presents |
|---|---|---:|---:|---|---:|
| Initial | 03:04:07.906–08.906 | 1 | 1 | 1280 × 720 | 1 → 79 |
| Resized | 03:04:09.383–10.383 | 2 | 2 | 1024 × 576 | 96 → 171 |
| Minimised | 03:04:11.403–12.403 | 3 | 2 | 1024 × 576 | 176 → 176 |
| Restored | 03:04:13.409–14.409 | 4 | 2 | 1024 × 576 | 219 → 294 |

The manager reported Iconic and hidden. Acquisitions, deferred attempts,
submissions and draw commands stayed fixed through the pause. The pipeline,
grant and surface remained held. Revision 4 refreshed support at 176
accepted presents and reused the resized swapchain. Both generations had
four images. Generation 1 ended at 81 for all five counts. Generation 2
acquired, submitted and completed 222, accepted and released 221, with one
wait-only submission and one unused image release. Cleanup passed with
zero validation diagnostics. Worker step overruns at incidents 500, 544,
548 and 606 were 7.311, 12.915, 5.038 and 11.493 ms respectively.

The first attempt rejected the minimised client because it remained
mapped. The second confirmed minimisation, but mapping that client again
did not restore it. Observation expired and the engine reported five
seconds without progress. Both attempts stopped in order with 177
completed and released presents each. The third used the manager request
on the verified client. See `logs/Morphic-gcc-Debug/lp09-s5/` for all three
attempts, including `rehearsal-3/native-e6y62i46/`, `checked.json` and
`review.log`. No desktop pixels were collected.

**Controlled checks.** GCC Debug passed 56,133 checks in the 15 focused
`session-window` cases 5–9, 33, 34, 39, 41, 42, 58 and 65–68 under Xvfb.
These include held completions, zero extent, changes in support and
queues, and suboptimal and out-of-date returns at acquire and present.
Two out-of-date presents required five releases for three acceptances.
The original controlled recovery requested the current extent. Changing
it to 1600 × 900 produced the needed new revision. Zero Vulkan extent and
a changed queue family are controlled evidence only.

After the rehearsal, review corrected a possible immediate wake during
a pending observation retry. Rebuilt case 34 verified a positive delay
until retry and immediate sampling once clear. The regenerated source
bundles matched. The rehearsal and both strict baselines passed offline
checks. Fifty altered records and five invalid CLI combinations failed
as intended. A simulated timed sequence and expiry checked the controller.
Only a separate [witness record](#witness-record) can establish visibility.

### Recovery during presentation

Run the [window changes procedure](#window-changes-during-presentation)
twice on the physical desktop with a separate output directory and
preflight each time. Add `--session-recovery reopen` with one worker,
then `--session-recovery transition` with two. In each case the first
session must already be presenting when interrupted. The second session
requires a fresh pipeline, binding checks and a successful present
before the monitor requests a resize to 1024 × 576. This size change
identifies the second viewing interval even when the window stays open.
Each process ends with an explicit stop.

- **Ordinary close.** The [independent client](../../tests/vulkan_audit/device_runner.py)
  verifies the identity and protocol and sends `WM_DELETE_WINDOW`. It
  waits for the server's DestroyNotify on that client. Rendering drains
  and retires the old surface and private connection. Prep checks the held
  grant with `vkGetDeviceQueue` after retirement. Only then can the monitor
  authorise explicit setup again. The new window needs a different identity
  even if its numeric XID matches. Verify the same grant again after setup.
- **Explicit transition.** Request the same RX 7600 by UUID during active
  presentation. Verify commitment against the old grant and pipeline
  while native work remains active. The old device must drain and its
  grant must return before destruction. Require a new device generation
  and grant on the same instance and surface. The [session checker](../../tests/vulkan_audit/linux_session.py)
  matches both terminals, pipeline resources, swapchain generations and
  timed observations to their respective sessions.

**Unwitnessed rehearsals, 19 December.** Both GCC Debug runs used
`:0` on the unlocked physical X11 seat with HDMI active at 3840 × 2160,
RADV 25.2.8 and effective core and synchronisation validation. Each
recorded zero validation diagnostics and seven engine step overruns.
The application and monitor collected no desktop pixels.

| Host PID | Interruption | Session 1 accepted and released | Session 2 accepted and released before and after resize | Device and grant |
|---|---|---:|---:|---|
| 4138588 | Ordinary close | 83 | 11 + 91 | 1 and 1 throughout |
| 4139940 | Explicit transition | 94 | 9 + 93 | 1 and 1, then 2 and 2 |

The close run changed XID 44040192 to 41943040 and window and surface 1
to 2. The transition retained XID 44040192, window 1 and surface 1. Its
first generation completed 95 submissions, including one wait-only
submission, and released one unused image. All other generations had
equal acquisition, submission, acceptance, completion and release counts.
See `logs/Morphic-gcc-Debug/lp09-s6/reopen-rehearsal.j0YExiEW/` and
`transition-rehearsal.zDxuOZOl/` for the original commands, preflights,
results, per-phase artifacts and validation logs.

The largest overrun was 10.969 ms at transition incident 629, session 1,
step 29. See `summary.log` for all 14. After these rehearsals, review
covered failed transition preflight in the fixture. The original binaries
are in `as-run/`. The rebuilt Host and MorphicTests regenerated identical
shader bundles. The two rehearsals and five earlier hardware records
passed the final checks offline. The [controller](../../tests/vulkan_audit/linux_interactive.py)
also passed simulated timed runs and rejected stale replacement clients
before acting.

The evidence checks rejected 115 alterations, including early retirement,
missing joins and incorrect grant and timing details. An initial negative
test removed the optional Mesa insertion instead of the required Khronos
one. The corrected test accepts the former omission and rejects each
missing Khronos insertion. See `adverse-2.log`, `review.py` and
`review.log` under `lp09-s6/`. A synthetic replay allowed numeric XID
reuse with a fresh identity and rejected reuse of the old identity.

### Controlled recovery and shutdown

GCC Debug passed 48,312 checks in 16 isolated `session-window` cases
under Xvfb (17–20, 35, 37, 69, 71, 72, 78–81 and 85–87). See the
[ownership schedules](../../tests/vulkan_audit/ownership.cpp) and
`active-*`, `session-*` and `rejected-87/` under `lp09-s6/`.

- Case 85 returned `VK_ERROR_SURFACE_LOST_KHR` on the second present
  after one acceptance. Both graphics operations completed. With the
  second presentation release held, further drawing stopped. The
  swapchain, surface, private XCB connection, pipeline and grant stayed
  live. A geometry reply confirmed the private connection worked. Only
  the second release allowed cleanup. Platform then reported no window.
  Explicit setup checked support again on the healthy grant. Rendering
  refused the stale descriptor before any native session call. After
  re-preparation the new binding completed and released another draw.
- Case 86 lost the device at submit after one accepted present. Protected
  access and the old resource became unavailable. Case 37 refused a
  limited transition before commitment, then presented on the same
  healthy grant. A subsequent commitment with graphics complete still
  waited for presentation release. Case 87 checked that the qualification
  fixture explicitly requests stop on rejected preflight.
- Close and preparation schedules held graphics and presentation separately.
  An independent Input borrow delayed native window destruction beyond
  surface retirement. Preparation covered both worker orders, unconsumed
  results, blocked publication and withheld completion. The earlier
  [pipeline and compute](#fixed-pipelines-and-compute) and
  [session](#strict-presentation-baseline) retention cases deliberately
  kept parents alive where proof was missing. An expected retained-parent
  exit establishes refusal to destroy the parents.

The [Linux qualification checks](../../tests/vulkan_audit/linux_validation.py)
reuse the [worker checks](../../tests/rendering_workers/process_checks.py).
Across the compute and presentation logs each endpoint published and
consumed RequestsClosed and prepared locally with zero outstanding work.
The coordinator acknowledged both preparations before stop. Both workers
were destroyed with zero work, joined and retired before module unload.
The Vulkan connection retired with no exposed grant. These checks are
independent of readback values, visible output and presentation counts.

### Timed physical runs

On 19 December 2026 Ritchie confirmed readiness at the server OLED.
Each launch rechecked the authorised, unlocked local X11 session on
`:0`, the active 3840 × 2160 HDMI output and monitor state. The three
GCC Debug processes used the current build, regenerated shader bundles
and required validation on the RX 7600. The observations below use UTC.
Each visible interval falls between two samples, with accepted presents
advancing at every intervening checkpoint. The manager reported Iconic
and hidden during the pause. The visual account is separate from the
client metadata and counters. No desktop pixels were captured.

**Live witness.** Ritchie Brannan reported the following immediately
after the three runs, in response to a request covering the initial,
resized and restored window and both sides of each replacement.

> The same triangle (point down, wider than tall) appeared at all times,
> scaled to the window (as far as I could tell). The gradient to pink at
> the bottom was smooth. The background was black.

This account covers the seven visible intervals below. It makes no
visibility claim for the minimised interval or between windows.
The [shader](../../tests/vulkan_audit/fixtures/triangle.hlsl) places the
apex at positive Y in the positive-height viewport and increases red
towards it as green decreases, with blue fixed at 0.25. The observed
shape and gradient are consistent with the fixture. Exact channel
values and pixel dimensions of the triangle were not measured.

| Run and client | PID | XID | Four identity words in order | Effective workers |
|---|---:|---:|---|---:|
| 1. Window changes | 961088 | 44040192 | 1337183232 2303383409 2901762944 3096788221 | 2 |
| 2. Before close | 962979 | 44040192 | 2335359478 786490060 610473757 1115188133 | 1 |
| 2. Fresh window | 962979 | 41943040 | 1139138088 2659910459 869485621 1172374784 | 1 |
| 3. Both devices | 964237 | 44040192 | 3033648684 1242447594 3809235700 1792457753 | 2 |

| Run and phase | Interval | Client size | Session | Revision | Swapchain | Accepted presents |
|---|---|---|---:|---:|---:|---:|
| 1. Initial | 09:30:43.975–09:30:50.975 | 1280 × 720 | 1 | 1 | 1 | 1 → 439 |
| 1. Resized | 09:30:51.444–09:30:58.444 | 1024 × 576 | 1 | 2 | 2 | 457 → 893 |
| 1. Minimised | 09:30:59.465–09:31:01.465 | 1024 × 576 | 1 | 3 | 2 | 898 → 898 |
| 1. Restored | 09:31:02.451–09:31:09.451 | 1024 × 576 | 1 | 4 | 2 | 943 → 1,378 |
| 2. Before close | 09:31:15.049–09:31:22.049 | 1280 × 720 | 1 | 1 | 1 | 1 → 439 |
| 2. Fresh window | 09:31:22.985–09:31:29.985 | 1024 × 576 | 2 | 5 | 3 | 20 → 456 |
| 3. First device | 09:31:35.565–09:31:42.565 | 1280 × 720 | 1 | 1 | 1 | 1 → 439 |
| 3. Second device | 09:31:43.472–09:31:50.472 | 1024 × 576 | 2 | 2 | 3 | 21 → 456 |

**Independent completion evidence.** All 3,204 accepted presents were
released. All 3,206 submissions completed. The first run retired 445 and
937 presents across the two swapchains. The second drained 443 before
close, then 10 and 452 on the fresh binding. The two protected queue
checks passed at incidents 631 and 878 with device and grant 1. Window,
surface and pipeline resource advanced from 1 to 2.

The third run committed at incident 657 during active drawing. The old
pipeline was destroyed at 670, grant return consumed at 678 and device
destroyed at 682. Prep consumed grant 2 at 702. The old generation
submitted 456 draws, presented 455 and returned one unused image.
The first swapchain on device 2 presented nine draws and had one wait-only
submission for another unused image. The resized swapchain presented 453.
All sessions drained with no outstanding image, signal or fence. Both
workers joined and retired in all three processes.

All three passed effective core and synchronisation checks with zero
validation diagnostics through destruction. The engine recorded 10, 9
and 9 worker step overruns respectively at swapchain creation, ready,
begin pass, submit or swapchain destruction. The largest was 14.729 ms
over budget during swapchain destruction at incident 960 in run 2.
See `session_overruns` and `observation_intervals` in each `results.json`
and the corresponding `ordered.log` below `logs/Morphic-gcc-Debug/`.

| Run | Directory | Runtime |
|---|---|---|
| 1 | `lp09-s5/timed.v3fz3XqH` | `native-j4q984td` |
| 2 | `lp09-s6/reopen-timed.qVJOEjqY` | `native-2xmsczfl` |
| 3 | `lp09-s6/transition-timed.33qOgkWV` | `native-7yn2ee3e` |

### Scope and limits

The physical results apply to this RX 7600, RADV and X11 desktop. The
steady GCC Debug and Clang Release runs and the live GCC Debug runs
provide complementary evidence. A witness can establish visible output
during an interval. Neither a sighting nor a release fence establishes
scanout of every frame. The engine timing warnings remain in the records.

Zero Vulkan extent, changed queue assignment, precise loss points and
withheld completions used controlled dispatch. No physical device was
reset. The hosted Linux jobs exercise isolated X11 and headless tests.
Hosted MSVC jobs preserve x64 and Win32 coverage. Native Windows desktop
qualification for this revision remains separate. No public application
workflow or stored data format changed. The hardware checks used matching
version-1 structures and regenerated inputs.
