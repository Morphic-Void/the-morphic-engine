# Linux parity working list

Reviewed **19 December 2026** through `bad292e`. The original baseline was
`bff2e67`. Host waiting, X11 windows, desktop input, RandR display capture
and Vulkan XCB surface setup now work together. Visible rendering and
compute passed on the RX 7600. The Linux Host delivered Xbox Series
and DualSense input over USB. Ritchie confirmed native HDMI tone playback.
See [current scope](current_scope_backlog.md) before starting work.

Target native Linux x86-64 with X11, GCC and Clang, C++17, Debug and Release.
Use Windows behaviour as the reference wherever the platforms have equivalent
capabilities. Record intentional differences and preserve Windows and headless
operation. Initial hardware qualification uses AMD RADV on a Radeon RX 7600.
Explicit SteamOS support is planned separately. Wayland and Linux 32-bit
builds are outside this initial scope.

## Active programme

Proposed review order after LP07. Start with evidence that can be collected
without additional hardware. The [runtime testing audit](../project/runtime_test_instrumentation_audit.md#suggested-next-reviews)
owns shared Host guarantees. Use one comparison for overlapping cases.

| Order | Area | Completion evidence |
|---|---|---|
| 1 | [LP11 Module lifecycle](#lp11) | Map the remaining Windows cases to Linux. Distinguish Host retirement, ELF unload and fresh state. Identify a test for refusal to destroy a provider with a live borrow. |
| 2 | [LP12 Filesystem and assets](#lp12) | Compare native filesystem guarantees, fault handling and restart persistence with the existing runners. Identify missing Linux checks. |
| 3 | [LP13 Threading and timing](#lp13) | Agree priority and suspend behaviour. Investigate the recorded rendering overruns under measured load. |
| 4 | [LP14 Diagnostics](#lp14) | Compare fatal exits, debugger detection and symbol visibility across configurations. |

Keep [LP01](#lp01) build differences with the relevant review. Physical
keyboard and pointer checks under [LP06](#lp06) can run independently.
Resume [LP05](#lp05) multi-display checks and [LP07](#lp07) Xbox One and
three-pad checks when suitable hardware is available. Further [LP10](#lp10)
work awaits the Audio changes. [LP17](#lp17) stays with packaging.

## Tracking progress

Keep LP identifiers stable. Check an item when its stated evidence exists.
For reviews, first compare existing behaviour with the requirement. Record
an intentional difference or a concrete gap before scheduling new code.
Append dated evidence and limits to the [progress log](#progress-log).
Earlier entries describe their own checkpoints.

| Area | Disposition | Remaining responsibility |
|---|---|---|
| [LP01 Build integration](#lp01) | Established | Reconcile residual project settings and fixture targets. |
| [LP02 Foundation](#lp02) | Existing facilities | Specialist reviews below own the remaining comparisons. |
| [LP03 Host event waiting](#lp03) | Complete | Exercised by LP04 and LP06. |
| [LP04 X11 window](#lp04) | Linux complete | Windows interactive checks remain separate. |
| [LP05 Display reporting](#lp05) | Implemented | Physical multi-display and hotplug observations remain separate. |
| [LP06 Desktop input](#lp06) | Implemented | Physical keyboard and pointer qualification. |
| [LP07 Controllers](#lp07) | Partly qualified | Xbox One and three-pad observations remain open. |
| [LP08 Vulkan surfaces](#lp08) | Linux complete | Native Windows desktop verification remains separate. |
| [LP09 Rendering](#lp09) | Linux complete | RX 7600 with RADV on X11. Native Windows desktop verification remains separate. |
| [LP10 Audio](#lp10) | Further work deferred | Native HDMI playback confirmed. Revisit recovery, timing and unload after Audio changes. |
| [LP11 Module lifecycle](#lp11) | Coverage review | Identify uncovered ELF lifecycle cases. |
| [LP12 Filesystem and assets](#lp12) | Semantic review | Compare native filesystem guarantees and evidence. |
| [LP13 Threading and timing](#lp13) | Policy review | Scheduling, permissions, suspend and load. |
| [LP14 Diagnostics](#lp14) | Capability review | Debugger, failure reporting and symbols. |
| [LP15 Test harnesses](#lp15) | Distributed | Each feature owns its tests. |
| [LP16 CI and qualification](#lp16) | Standing requirement | Record the environment and effective coverage. |
| [LP17 Deployment](#lp17) | Separate, deferred | Distribution outside the development tree. |
| [LP18 Documentation](#lp18) | Standing requirement | Update evidence with each delivery. |

## Work by area

### LP01

**Build system and project integration.** Compare the [Visual Studio solution](../../MorphicEngine.sln)
with [CMake](../../CMakeLists.txt) and the [Linux build definitions](../project/linux_ci.md).

- [x] Establish guarded native sources in Visual Studio projects and filters, CMake source extraction and fixture manifest checks through LP04 and LP06.
- [x] Build the shared Rendering worker fixtures and run all nine process cases through [LP09](../modules/linux_x11_vulkan_rendering.md#worker-process-qualification).
- [ ] Compare remaining project dependencies, compiler definitions, optimisation and diagnostics. Review outstanding lifecycle fixture roles with [LP11](#lp11).
- [x] Link system `libxcb` privately in [the adapter and test consumers](../modules/linux_host_wait_and_x11_window.md#xcb-and-build-boundaries). Check fixture manifests, header policy and external builds with both compilers. Add isolated X11 acceptance to Linux CI.
- [x] Verify the reflection fatal harness from an external tree without a local CMake override (`bff2e67`).

### LP02

**Foundation native facilities.** Linux already supplies [process identity](../../foundation/platform/system),
[thread identity, naming, lifetime and synchronisation](../../foundation/platform/threading),
[native paths](../../foundation/platform/path) and [module binding](../../foundation/platform/module).
Retire the duplicate general audit. Track binding and unload under [LP11](#lp11),
paths under [LP12](#lp12), clocks and priorities under [LP13](#lp13), and
native errors and debugging under [LP14](#lp14).

### LP03

**Host native event waiting and dispatch.** The Linux [owner wait](../../foundation/platform/threading/owner_wait.cpp)
accepts a borrowed descriptor. The [Host pump](../modules/host_pump_foundation.md)
validates each loan and delivers faults through the owning execution.
See [LP03 validation](../modules/host_timed_wait.md#lp03-validation--16-december-2026)
for deterministic and synthetic coverage. [LP04](#lp04) and [LP06](#lp06)
subsequently exercised the same wait with a real XCB connection.

- [x] Agree ownership of the native event source and the boundaries between Foundation, Host and Platform.
- [x] Combine one persistent `eventfd` per Linux owner wait with `ppoll` on the borrowed source. Preserve general futex waits.
- [x] Withdraw the borrow before owner re-entry. Route failures only to the matching execution and source generation.
- [x] Verify wake ordering, simultaneous readiness and descriptor reuse with a synthetic source independently of X11.
- [x] Preserve deadlines, interruption, maintenance and shutdown under simultaneous activity, subject to [cooperative native dispatch](../modules/linux_host_wait_and_x11_window.md#unresponsive-x-server).
- [x] Bound dispatch work and verify fairness under sustained engine and native traffic.

### LP04

**First native X11 window.** The on-demand, Host-pumped
[Platform service](../modules/platform_first_window.md) uses the
[XCB adapter](../../platform/native/x11/window_x11.cpp).
See the [window decisions](../modules/linux_host_wait_and_x11_window.md#lp04-agreed-design)
and [implementation scope](../modules/linux_host_wait_and_x11_window.md#scope-for-implementation).

- [x] Compare XCB and Xlib against LP03, input, display reporting and Vulkan lifetime requirements. Agree the client interface.
- [x] Service one Platform XCB connection per window lifetime on the Host thread. Advance preparation and established use through the same dispatch operation, including buffered work without socket readiness.
- [x] Establish title, geometry, mapping and visibility. Implement [ordinary and full-screen windowed creation](../modules/linux_host_wait_and_x11_window.md#initial-window-mode) and explicit ordinary fallback on Windows and X11. Verify both modes and fallback on X11.
- [ ] Run the [visible Windows acceptance](../../tests/platform/run_native.py) for both initial modes and the interactive Host modal checks on a Windows desktop.
- [x] Track client size, movement, focus, minimise, maximise and restore where supported by the window manager.
- [x] Keep confirmed geometry independent of drawability. Report initial Linux DPI as 96 with source `default_scale`.
- [x] Update shared consumers including Rendering for [both 64-bit revisions and notification interests](../modules/linux_host_wait_and_x11_window.md#publication-and-notification-interests). Verify Win32 publication and restore at unchanged size.
- [x] Prevent offers before establishment. Exercise creator cancellation before and after descriptor exposure, including retirement before readiness.
- [x] Verify recoverable preparation failure, controlled shutdown on unexpected established loss, ordinary close and ordered replacement.
- [x] Use a second XCB client to verify the borrowed display name, native fields and fresh 128-bit window identity independently of Vulkan.
- [x] Exercise interactive create, resize and close with one and two requested workers. Verify headless loading and failed acquisition without a display.

### LP05

**Platform hardware and display reporting.** The [agreed design and review sections](../modules/linux_x11_display_reporting.md)
cover the selected desktop session and reliably associated hardware. The
[report validation record](../modules/platform_report_validation.md#lp05-native-topology--18-december-2026)
describes the production worker and [RandR adapter](../../platform/native/x11/report_randr.cpp).

- [x] Investigate RandR, Linux device information and Vulkan correlation. Agree the discovery scope and portable coverage and identity semantics.
- [x] Agree the six simplifications and decisions H–J. Authorise implementation and independent review in seven sections.
- [x] Extend the report contract and remove native discovery assumptions from Rendering's baseline comparison.
- [x] Capture providers, sources, displays, logical monitors and active paths on a [separate reporting connection](../modules/linux_host_wait_and_x11_window.md#x11-connection-ownership). Isolate capture failures.
- [x] Establish reliable mode, refresh rate, scaling, physical dimension, identity and connection facts.
- [x] Correlate Vulkan devices in the Core audit and preserve ambiguous and unavailable matches through validation and replay.
- [x] Handle topology changes, recapture, partial results and query failures.
- [x] Reuse the existing publication and replay paths. Independently inspect native reports and compare replay with captured facts.

The [integrated checks](../modules/platform_report_validation.md#lp05-integrated-qualification--18-december-2026)
cover the RX 7600 desktop, authenticated isolated servers, headless operation
and a [saved Core audit](../modules/rendering_vulkan.md#lp05-core-audit--18-december-2026).
Physical hotplug and multiple physical displays remain unqualified. Windows
hosted checks cover the available runner session. The earlier three-monitor
Windows observations predate the current layout. See [LP08](#lp08) for
surface support and [LP09](#lp09) for visible rendering.

### LP06

**Desktop keyboard and mouse.** The [LP06 design record](../modules/linux_x11_desktop_input.md)
describes the extension of [desktop acquisition](../modules/desktop_input.md)
through the [portable mapper](../modules/input_mapping.md). Require XI2.1 and
XKB for one logical desktop per window. Preserve window-only operation when
either server capability is unavailable.

- [x] Compare core X11 input, XInput2, XKB and text input facilities against the desktop contract.
- [x] Review the design with the user and incorporate the agreed simplifications.
- [x] Confirm the design and authorise implementation with coordinator review for each section.
- [x] Negotiate XI2.1 and XKB, check both event selections and retain the window after preparation failure.
- [x] Preserve Host-thread ownership and ordering of Platform's event stream.
- [x] Map physical keys, layouts, modifiers, locks, repeat and Unicode text.
- [x] Cover signed movement, five buttons, both scroll axes and source changes.
- [x] Confirm capture and release against an independent client.
- [x] Check captured motion outside the client. Raw relative mode remains deferred.
- [x] Verify initial held controls, focus recovery, movement and resizing, event ordering, timestamps and overflow.
- [x] Test source replacement and shutdown through [real Host consumers](../modules/input_host_integration.md).
- [ ] Qualify [physical keyboards and pointing devices](../project/building_and_testing.md#linux-x11-input-acceptance) including dead keys, AltGr and fractional scrolling on both axes.

### LP07

**Controller input.** Linux now implements the
[controller contract](../modules/controller_input.md) with a
[native adapter](../../platform/native/evdev/controllers_evdev.cpp).
Ritchie selected [direct evdev and separate mapping](../modules/linux_controller_input.md#discussion-and-decisions)
and accepted the Linux [first-press tradeoff](../modules/linux_controller_input.md#preserving-the-first-press).
The [independent review](../modules/linux_controller_input.md#independent-review)
added requirements for baseline invalidation, recovery tests and discovery errors.

- [x] Evaluate [evdev, udev-assisted discovery and controller libraries](../modules/linux_controller_input.md#acquisition-options) independently of X11.
- [x] Agree the design and [four review sections](../modules/linux_controller_input.md#review-and-validation) with Ritchie.
- [x] Cover [discovery, identity, hotplug, replacement, multiple devices, no devices and permission failures](../modules/linux_controller_input.md#section-1--native-boundary-and-discovery) with controlled calls.
- [x] Map [buttons, axes, triggers, sticks and directional controls](../modules/linux_controller_input.md#section-2--reports-and-mapping) with timestamps and [initial state recovery](../modules/linux_controller_input.md#section-3--recovery-and-scheduling).
- [x] Check [windowless startup, four-pipe delivery, replacement and unload](../modules/linux_controller_input.md#section-4--host-integration) through the Host.
- [x] Observe [Xbox Series and DualSense controls](../modules/linux_controller_input.md#witnessed-usb-observations) and [retest DualSense analogue movement](../modules/linux_controller_input.md#dualsense-retest) through the Host.
- [x] Check [focus](../modules/linux_controller_input.md#held-controls-and-focus), [context and assignment](../modules/linux_controller_input.md#context-and-assignment), [two-pad isolation](../modules/linux_controller_input.md#two-pad-overlap-and-hotplug), [reconnection](../modules/linux_controller_input.md#held-unplug-and-reconnection) and [shutdown with input active](../modules/linux_controller_input.md#closing-with-input-active). Record the release seen before disconnect.
- [ ] Qualify the [Xbox One over USB](../modules/linux_controller_input.md#deferred-hardware), including held startup and first deliberate press.
- [ ] Repeat [individual and brief overlap checks](../modules/linux_controller_input.md#physical-qualification) with all three pads connected.

### LP08

**Vulkan window-system integration.** The [LP08 decisions](../modules/linux_x11_vulkan_surfaces.md#discussion-and-decisions)
cover audit scope, verification waits and explicit recreation. The
[seven review sections](../modules/linux_x11_vulkan_surfaces.md#review-and-validation-sections)
reuse the [window session](../../rendering/runtime/vulkan/device/vulkan_window.cpp)
and [LP04](#lp04) lifetime. The [native device checks](../modules/linux_x11_vulkan_surfaces.md#native-device-and-close-fixtures)
cover the RX 7600. The [integrated checks](../modules/linux_x11_vulkan_surfaces.md#integrated-qualification)
cover refresh, ordered input and explicit recreation on Xephyr.

- [x] Enable the required instance extensions including `VK_KHR_xcb_surface`.
- [x] Revalidate the [borrowed descriptor](../modules/linux_host_wait_and_x11_window.md#borrowed-native-descriptor) on Rendering's own connection before surface creation. Keep both through dependent work and surface destruction. Disconnect before acknowledging quiescence.
- [x] Discover presentation support, queue families, capabilities, formats and present modes.
- [x] Exercise [C1](../modules/linux_x11_vulkan_surfaces.md#recovery-after-surface-loss) on confirmed surface loss. Retire the old session before explicit setup with a fresh window, identity, connection and surface. Verify reuse of a sufficient healthy device.
- [x] Verify presentation extension records and cross-platform replay. Keep live support evidence in device qualification and preserve headless Core operation.

### LP09

**Vulkan rendering and presentation.** The [LP09 design](../modules/linux_x11_vulkan_rendering.md)
compares the [rendering qualification record](../modules/rendering_vulkan.md)
with the [audit runner](../../tests/vulkan_audit/run_tests.py) and shared implementation.
The [six review sections](../modules/linux_x11_vulkan_rendering.md#review-and-validation-sections)
and [validation split](../modules/linux_x11_vulkan_rendering.md#evidence-and-regression)
are agreed. See [implementation and qualification](../modules/linux_x11_vulkan_rendering.md#implementation-and-qualification)
for evidence and limits.

The [hardware readbacks](../modules/linux_x11_vulkan_rendering.md#fixed-pipelines-and-compute)
passed with active core and synchronisation validation on both GCC Debug
and Clang Release. The [strict presentation runs](../modules/linux_x11_vulkan_rendering.md#strict-presentation-baseline)
also passed on those builds. GCC Debug exercised [resize, minimisation
and restore](../modules/linux_x11_vulkan_rendering.md#window-changes-during-presentation).
GCC Debug also passed the separate [close and transition cases](../modules/linux_x11_vulkan_rendering.md#recovery-during-presentation).
Surface loss and deliberate device faults used controlled dispatch.

- [x] Qualify Linux equivalents of the [nine worker process cases](../modules/linux_x11_vulkan_rendering.md#worker-process-qualification) using shared C++ fixtures and the Windows case expectations.
- [x] Qualify engine compute readback on the RX 7600 with [effective core and synchronisation checks](../modules/linux_x11_vulkan_rendering.md#proving-validation).
- [x] Exercise swapchain creation, acquisition, submission, synchronisation and presentation completion with effective core and synchronisation checks.
- [x] Cover resize, minimisation, zero extent, swapchain recreation, surface loss, healthy device reuse and a separate explicit logical-device replacement on the same RX 7600 during rendering.
- [x] Qualify shaders, pipelines and visible triangle output with a [timed live witness record](../modules/linux_x11_vulkan_rendering.md#timed-physical-runs) and no retained desktop pixels.
- [x] Verify accepted presents, resource retirement and [shutdown](../modules/linux_x11_vulkan_rendering.md#controlled-recovery-and-shutdown) separately from visual evidence.

### LP10

**Audio.** Ritchie confirmed clean playback on the native Linux desktop.
Defer further qualification pending the planned Audio module changes.

- [x] Verify [audible tone playback over HDMI](../modules/audio_module_validation.md#native-linux-hdmi-listening-test) through the desktop audio session.
- [ ] Test device startup, unavailability, supported recovery, callback timing and shutdown.
- [ ] Verify unload after playback while retaining isolated headless CI coverage.

### LP11

**Module lifecycle and dynamic loading.** Start with the
[Windows case list](../../tests/module_lifecycle/run_tests.ps1) and the
[Linux targets](../../CMakeLists.txt). For each remaining case record the
trigger, outstanding ownership, observable outcome and equivalent test or gap.

- [x] Establish activation failure, ordered unload, shutdown, replacement and borrow and notification retirement in the [Host pump runner](../../tests/host_pump/run_tests.py). [LP07](../modules/linux_controller_input.md#closing-with-input-active) adds production shutdown with a held control.
- [x] Exercise the nine `render-workers-*` cases on Linux, including reactivation, late creation, startup and link failure, pressure, drain and actual worker joins. Reuse the [shared fixture comparison](../modules/linux_x11_vulkan_rendering.md#worker-process-qualification).
- [ ] Compare missing identity or execution, dependency and replacement failure, service interruption, routing, acquisition abandonment and disposal with existing Linux evidence. Route bundle persistence to LP12 and deferred audio cases to LP10.
- [ ] Verify image removal, fresh module-local state and symbol isolation on repeated unload and reload with GCC and Clang. Distinguish ordinary `RTLD_LOCAL` loads from deliberately [resident lookups](../../foundation/platform/module/binding.cpp) using `RTLD_NODELETE`. A Host retirement event alone cannot prove unmapping.
- [ ] Share the [provider-borrow destruction check](../project/runtime_test_instrumentation_audit.md#host-failure-and-shutdown) with the runtime audit. Separate common Host behaviour from Linux loader guarantees.

### LP12

**Filesystem and asset services.** Compare [native filesystem operations](../../foundation/platform/filesystem)
and [fault coverage](../../tests/host_file) against the development filesystem contract.

- [ ] Review case sensitivity, Unicode paths, symbolic links, root containment and permissions.
- [ ] Compare replacement, rename, open-file deletion, sharing and locking semantics.
- [ ] Reconcile the [sparse-file and permission cases](../../tests/host_file/native_cases.hpp) and [controlled faults](../../tests/host_file/run_faults.py) with native Linux evidence. Check short reads and interruptions separately. Preserve the [ReFS and WSL evidence limits](../assets/asynchronous_asset_services.md).
- [x] Verify 12 queued refresh, concurrent access and cache operations plus bundle bake, reference, save, close and reload in a single process. The [Host runner](../../tests/texture/run_tests.py) checked these in the two-worker GCC Debug [tone run](../modules/audio_module_validation.md#native-linux-hdmi-listening-test).
- [ ] Identify which [bundle guarantees](../modules/texture_codec.md) require a fresh process or competing writers. Compare the standalone [native and Host file cases](../../tests/host_file/run_tests.py) with ordinary suite coverage. The top-level CTest list does not invoke that runner directly.

### LP13

**Threading, timing and scheduling.** [LP03](#lp03) covers Linux owner wakeups,
interruption and timeout races. Use [existing package and wait coverage](../project/runtime_test_coverage.md)
for lifetime and joining. The runtime audit retains native join refusal and
unproved interleavings.

- [ ] Decide which [process priorities](../../foundation/platform/system/process_priority.cpp) and [thread priorities](../../foundation/platform/threading/thread_priority.cpp) Linux should honour. Process priority currently returns failure. Normal and realtime thread mappings exist. Review restricted privileges and processor-count assumptions.
- [ ] Resolve suspend handling where both [input timing clocks](../modules/input_host_integration.md) exclude suspend.
- [ ] Assess contention and wakeup cost under sustained load. Use the 28 worker step overruns in [LP09's timed runs](../modules/linux_x11_vulkan_rendering.md#timed-physical-runs) as a starting point. Separate native call cost from scheduling delay. [LP07's mapping correction](../modules/linux_controller_input.md#continuation-after-time-sliced-mapping) already addresses the reproduced 250 Hz delivery gap.

### LP14

**Diagnostics and debugging.** The [Linux paths](../../foundation/platform/system/debugger.cpp)
return false for debugger attachment, write to standard error, trap on a
debug break and abort on fail-fast termination.

- [ ] Decide whether attachment detection, break behaviour and native error reporting meet the Linux debugging requirements.
- [ ] Compare [reflection fatal evidence](../../tools/tests/test_reflection_arena_fatal.py) and [endpoint exit checks](../../tools/tests/test_endpoint_fixture_fatal.py) with remaining signal, diagnostic and working-directory cases.
- [ ] Verify thread names, symbols and shared-module debugging in Debug and Release. Document core-dump investigation and assess sanitiser use. Refer machine setup to Linux Administration.

### LP15

**Native test harnesses.** Retire the separate harness backlog. The
[Host window](../../tests/host_pump/run_x11.py) and [input](../../tests/input_host/run_tests.py)
runners now support X11. Keep capture and replay with [LP05](#lp05), Vulkan
audit and worker fixtures with [LP08](#lp08) and [LP09](#lp09), lifecycle
with [LP11](#lp11), file faults with [LP12](#lp12) and fatal exits with [LP14](#lp14).

### LP16

**CI and qualification.** Maintain [Linux CI](../project/linux_ci.md) and
[Windows CI](../../.github/workflows/windows-ci.yml) alongside feature work.
The four Linux configurations run headless CTest plus isolated Xvfb window
and production input scenarios. Record effective worker counts, especially
when CI caps a two-worker request at one.

Keep automated and physical results distinct. At `dabceba` each Linux job
passed 53 CTests, including the six [controlled evdev cases](../project/linux_ci.md#linux-controllers).
The [RADV observations](#lp09) and [HDMI listening result](#lp10) are local
hardware evidence. Native Windows desktop checks remain separate.

### LP17

**Deployment and runtime dependencies.** Defer these distribution checks to packaging work. External development builds alone do not establish a deployable installation.

- [ ] Verify executable, shared-module and runtime library discovery outside the checkout and from arbitrary working directories.
- [ ] Inventory Vulkan loader and driver, DXC, shader compiler, audio and X11 dependencies.
- [ ] Verify writable runtime locations and distribution of third-party licences.

### LP18

**Documentation and platform support contracts.** With each delivery update
the affected decisions, platform differences, unsupported operations and
qualification limits. Keep reproduction instructions and evidence with the
feature. Separate runtime dependencies from workstation administration.

## Progress log

| Date | Areas | Evidence and limits |
|---|---|---|
| 16 Dec 2026 | LP01, LP15 | `bff2e67` sets the [reflection child working directory](../../tools/tests/test_reflection_arena_fatal.py). All five cases passed directly and through CTest in an external GCC Debug tree without a CMake override. |
| 16 Dec 2026 | LP09, LP10, LP16 | Workstation baseline recorded 42/42 CTests per configuration after targeted Debug retries. GCC Debug passed native Core bootstrap and audit with validation. Headless audio and Core results leave audible playback and engine window presentation open. |
| 16 Dec 2026 | LP03, LP04 | Investigation requested, including supporting Foundation facilities. X11 selected. Client interface, event waiting and native handle lifetime remain open for discussion. |
| 16 Dec 2026 | LP03, LP04 | [Design discussion](../modules/linux_host_wait_and_x11_window.md#decision-register) settled XCB, direct linking, eventfd and ppoll, source borrowing, asynchronous preparation, snapshot semantics and initial 96 DPI on Linux. Placement, handle lifetime and failure policy remain open. Documentation only, with no build or test run. |
| 16 Dec 2026 | LP04, LP05 | [Initial sizing](../modules/linux_host_wait_and_x11_window.md#initial-sizing-and-placement) will use decoration estimates where available. Accepted the initial multi-monitor limitation and deferred RandR to LP05. Full-screen windowed scope remains open. Design only. |
| 16 Dec 2026 | LP04 | [Initial mode decision](../modules/linux_host_wait_and_x11_window.md#initial-window-mode) includes full-screen windowed creation on both Windows and X11. Interactive mode switching and exclusive presentation are deferred. Fallback policy remains open. Design only. |
| 16 Dec 2026 | LP04 | [Windowed fallback](../modules/linux_host_wait_and_x11_window.md#initial-window-mode) agreed. If full-screen windowed creation cannot be confirmed, accept an established ordinary window and explicitly report fallback to the controller. Design only. |
| 16 Dec 2026 | LP04 | [Snapshot decisions](../modules/linux_host_wait_and_x11_window.md#portable-geometry-and-drawability) agreed. Keep the creation outcome in the descriptor, use individual three-state observations for focus and each maximisation axis, and extend the publication sequence to 64 bits subject to Win32 verification. Design only. |
| 16 Dec 2026 | LP04, LP05, LP08 | [Connection ownership](../modules/linux_host_wait_and_x11_window.md#x11-connection-ownership) agreed. Platform owns one XCB event connection per window lifetime. Display reporting and Rendering each use a separate connection when needed. Descriptor details and server identification remain open. Design only. |
| 16 Dec 2026 | LP04, LP08 | [Native descriptor](../modules/linux_host_wait_and_x11_window.md#borrowed-native-descriptor) agreed. Use a retained display name, tagged native identifiers and a fresh 128-bit X11 window property. Validate through a separate connection in LP04 before Vulkan integration in LP08. Design only. |
| 16 Dec 2026 | LP03, LP04 | [Failure policy](../modules/linux_host_wait_and_x11_window.md#failure-cancellation-and-recovery) agreed. Keep acquisition failure recoverable and retain outstanding borrows through cleanup. Unexpected loss of an established window or its Platform connection starts controlled engine shutdown. Defer window-local recovery. Design only. |
| 16 Dec 2026 | LP03, LP04 | [Cooperative Host dispatch](../modules/linux_host_wait_and_x11_window.md#unresponsive-x-server) agreed. A blocked XCB call can stall Host and shutdown indefinitely. Decisions 1–9 recorded and reviewed. [Validation](../modules/linux_host_wait_and_x11_window.md#proposed-validation) and implementation remain unauthorised. |
| 16 Dec 2026 | LP03 | [Foundation wait](../modules/host_timed_wait.md#native-integration-and-portability) implemented. GCC Debug rebuilt all targets and passed 42/42 CTests. All seven owner-wait cases passed again after tightening the timeout and failed-notification checks. [Linux boundary tests](../project/runtime_test_coverage.md#owner-wait) cover coalescing, late signals, expiry, interruption, fd 0 and source failure. Host still selects only the Windows queue. |
| 16 Dec 2026 | LP03 | Both Clang jobs in [Linux CI for `fc279e8`](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/49911576236) failed to link `__atomic_compare_exchange`. Aligned the eight-byte owner wait diagnostic to eight bytes. Clang 18 Debug and Release probes now link without libatomic. The combined checkout with the pending Host changes passed 42/42 CTests in each GCC and Clang Debug and Release build. |
| 16 Dec 2026 | LP03 | `6917551` passed all four [Linux](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/49917124838) and four [Windows](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/49917124598) jobs after the alignment fix. |
| 16 Dec 2026 | LP03 | Completed the [version-1 Host and module contract](../modules/host_pump_foundation.md#execution-boundary). Review covered renewal after failed calls, excluding deadlines after retirement and atomic fd 0 replacement. [One- and two-worker tests](../modules/host_timed_wait.md#lp03-validation--16-december-2026) verified idle parking, one hangup, replacement, simultaneous progress and shutdown while readable in all four local Linux builds. Interactive Windows tests and X11 remain separate. |
| 17 Dec 2026 | LP04, LP09 | [Window contract](../modules/platform_first_window.md#command-and-descriptor-interface) updated at version 1. Windows supports both initial modes. Rendering uses drawability and the presentation revision. GCC Debug passed 42/42 CTests before review corrections. The rebuilt code passed 12,172 window checks, 458 controlled Vulkan device checks and two Input Host cases. Windows interactive behaviour and X11 remain to be qualified. |
| 17 Dec 2026 | LP04 | [Delayed establishment and retirement](../modules/linux_host_wait_and_x11_window.md#portable-validation--17-december-2026) passed 13,851 window checks on GCC Debug. Focused Host services, preamble, input, availability, shutdown and shell tests passed, including four Input Host CTests and one- and two-worker shell and preparation runs. The delayed adapter exercises native loss without an X server. |
| 17 Dec 2026 | LP04, LP09, LP16 | `f544cac` passed all four [Linux](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/49941171824) and four [Windows](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/49941171837) jobs. The Windows matrix includes controlled DPI, zero surface extent and constant-size capability regressions. |
| 17 Dec 2026 | LP04, LP15 | [Native qualification](../modules/linux_host_wait_and_x11_window.md#native-qualification--17-december-2026) covered 18 isolated Xephyr scenarios and scripted desktop runs. Both one and two effective workers exercised ordinary and 3840 × 2160 full-screen windowed creation, identity checks, close and replacement. Windows desktop and Linux Vulkan presentation remain untested here. |
| 17 Dec 2026 | LP01, LP04, LP16 | All four external Linux builds passed 43/43 CTests with `DISPLAY` unset. Policy reported zero errors and warnings. Compiled source lists and binary dependencies matched the [private XCB boundary](../modules/linux_host_wait_and_x11_window.md#xcb-and-build-boundaries). Local isolated tests used Xephyr. Xvfb is configured for GitHub CI. |
| 17 Dec 2026 | LP06 | [Design for review](../modules/linux_x11_desktop_input.md#decision-register) at `0596cd7`. Agreed XI2.1 and XKB with window-only fallback and one logical desktop. Workstation dependencies verified by Linux System Administrator. Design only at this stage. |
| 17 Dec 2026 | LP06 | [Revised design](../modules/linux_x11_desktop_input.md#decision-register) incorporates the six agreed simplifications to keyboard refresh, Compose fallback, cutover, capture, epoch reuse and validation. The user confirmed the design and authorised implementation, review and delivery in sections. |
| 17 Dec 2026 | LP01, LP06 | [Preparation](../modules/linux_x11_desktop_input.md#desktop-preparation) passed focused GCC Debug and isolated Xephyr checks. Review added deadline propagation, prompt multi-page cleanup and XI1-only fallback. Native delivery remains gated. |
| 17 Dec 2026 | LP04, LP06 | [Ordered recovery](../modules/linux_x11_desktop_input.md#ordering-and-recovery) passed GCC Debug and Xephyr checks. Text retargeting under continuous motion preserved the drag and grant in the mapper fixture. Native keyboard and mouse delivery are still pending. |
| 17 Dec 2026 | LP06 | [Keyboard and text](../modules/linux_x11_desktop_input.md#keyboard-and-text-implementation) passed focused GCC Debug and Xephyr checks. Review consolidated XKB state, rejected unmatched repeats before composition and checked held modifier reinterpretation with an active drag. |
| 17 Dec 2026 | LP06 | [Pointer and device changes](../modules/linux_x11_desktop_input.md#pointer-and-device-changes) passed deterministic and isolated checks. Review protected post-selection events and reset history across uncaptured crossings. Real device detach in Xephyr disclosed a zero source ID. |
| 17 Dec 2026 | LP06 | [Capture and retirement](../modules/linux_x11_desktop_input.md#native-capture-and-delivery) enabled X11 desktop acquisition. GCC Debug and authenticated Xephyr passed, including competing-client ownership, delayed replies and a text barrier during acquisition. |
| 17 Dec 2026 | LP06, LP15, LP16 | [Host integration](../modules/linux_x11_desktop_input.md#host-integration) passed on authenticated Xephyr and the passive workstation desktop with one and two effective workers. Review preserved early quiescence and checked queued text before retargeting. Added Xvfb input runs to Linux CI. Physical input remains open. |
| 17 Dec 2026 | LP06, LP16 | GCC and Clang Debug and Release each passed 43/43 CTests headlessly, then [isolated input acceptance](../project/building_and_testing.md#linux-x11-input-acceptance) with one and two effective workers. Private library checks passed. |
| 17 Dec 2026 | LP06, LP16 | Final timestamp assertions passed in all four focused input builds and through the isolated reader with one and two workers. The [Linux](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50070729480) and [Windows](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50070728720) matrices passed the initial attachment commit `4b6dad0`. |
| 17 Dec 2026 | LP03, LP04, LP06, LP16 | Final [LP03](https://github.com/Morphic-Void/the-morphic-engine/commit/6f440f3), [LP04](https://github.com/Morphic-Void/the-morphic-engine/commit/7ea8e94) and [LP06](https://github.com/Morphic-Void/the-morphic-engine/commit/a237ba2) revisions passed both CI matrices. Final LP06 [Linux](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50111284323) and [Windows](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50111284448) ran four jobs each. Xvfb input runs used one effective worker. Local Xephyr covered one and two. |
| 17 Dec 2026 | LP05 | [Design and review plan](../modules/linux_x11_display_reporting.md) at `03cbbbe`. Agreed desktop scope, portable coverage and identity, Rendering abstraction and Vulkan Core audit correlation. [Simplifications](../modules/linux_x11_display_reporting.md#recommendations-after-review) and seven sections proposed for review. Documentation only. |
| 18 Dec 2026 | LP05 | Ritchie approved [H–J](../modules/linux_x11_display_reporting.md#decision-register) on mixed mode timing, baseline adoption and reply deadlines. Implementation, review and delivery authorised in seven sections. |
| 18 Dec 2026 | LP05 | [Portable contract](../modules/platform_report_validation.md#lp05-portable-contract--18-december-2026) passed 510 GCC Debug checks, injected Host capture and focused Vulkan regressions. Independent review verified rejection of the prior version-1 layout. Native Linux capture and Rendering policy follow separately. |
| 18 Dec 2026 | LP05, LP16 | [Windows CI for `581851c`](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50195882445) hit MSVC C2026 in all four builds. Split the Platform declaration into four adjacent literals. Independent comparison confirmed all 18,906 schema bytes unchanged. The layout and baseline inventory checks passed. |
| 18 Dec 2026 | LP05 | [Rendering baseline policy](../modules/rendering_vulkan.md#baseline-adoption) passed focused GCC Debug checks across 42 audit cases including 303 assertions in 18 synthetic RandR scenarios. Review separated lost properties and transforms from known changes in geometry and monitor membership. Windows limitations and historical loading were exercised on Linux. |
| 18 Dec 2026 | LP01, LP05 | [Private reporting session](../modules/platform_report_validation.md#lp05-private-session--18-december-2026) passed controlled reply, deadline and retirement checks and a read-only capability probe. Production cutover follows topology validation. |
| 18 Dec 2026 | LP05 | [Native publication and replay](../modules/platform_report_validation.md#lp05-native-topology--18-december-2026) matched 53 independent desktop mode observations. Historical bytes survived reload on the workstation and Xephyr. Simulated clone and change cases leave physical hotplug and multiple displays untested. |
| 18 Dec 2026 | LP05 | [Provider hardware evidence](../modules/platform_report_validation.md#lp05-hardware-identity--18-december-2026) matched the workstation DRM nodes, PCI function and HDMI connector ID 106. Xephyr supplied no hardware association. Conflicting relationships were exercised in replay. |
| 18 Dec 2026 | LP05 | [Core audit and replay](../modules/rendering_vulkan.md#lp05-core-audit--18-december-2026) matched RADV to the RX 7600 provider and left llvmpipe unavailable. Desktop and standalone headless runs passed required validation. Review corrected competing claims and partial inventories. Earlier version-1 audits failed revised admission. |
| 18 Dec 2026 | LP05–06 | [Corrected the idle measurement](../modules/linux_x11_desktop_input.md#lp05-display-refresh--18-december-2026) in `e64284b` after both Linux Debug jobs sampled cold publication work. The fixture now also checks ordered input and resize during refresh. |
| 18 Dec 2026 | LP05 | The full audit suite caught a Windows saved-equivalence regression before the Core audit changes reached main. Restored positive empty enumeration evidence in `cbddd30`. The three original ownership checks and new cases for both profiles passed. |
| 18 Dec 2026 | LP03–06 | [Integrated qualification](../modules/platform_report_validation.md#lp05-integrated-qualification--18-december-2026) passed failure, recovery, historical reads and concurrent window and input checks with one and two effective workers on Xephyr and Xvfb. All four Linux builds passed 43 CTests each. Historical Vulkan bytes reloaded before loader access. |
| 18 Dec 2026 | LP05, LP16 | [Cross-platform replay](../modules/platform_report_validation.md#cross-platform-replay-and-windows-input-follow-up) on `f70bc84` matched both controlled audit blocks in eight jobs. Linux also admitted ten native Win32 reports. Win32 Debug then recorded synthetic controller history expiry in `load-smoke`. |
| 18 Dec 2026 | LP04–06 | Windows passed both input runs with [expiry diagnostics](../modules/platform_report_validation.md#cross-platform-replay-and-windows-input-follow-up). Linux server loss exposed a [report shutdown race](../modules/platform_report_validation.md#shutdown-during-x11-server-loss). A controlled worker test reproduced it. Accepted refreshes can still settle after ordinary admission closes. |
| 18 Dec 2026 | LP08 | [Investigation at `6200e24`](../modules/linux_x11_vulkan_surfaces.md#findings-at-the-baseline) identified Win32 assumptions, a surface query ordering gap and a close fixture that expects device retirement. Saved RADV Core evidence shows EXT maintenance support. Design discussion only. |
| 18 Dec 2026 | LP08 | Ritchie agreed to reuse the audit extension records and poll verification replies on Rendering's worker. He asked about window survival, causes of loss and the cost of replacement. |
| 18 Dec 2026 | LP08 | Ritchie chose [C1](../modules/linux_x11_vulkan_surfaces.md#recovery-after-surface-loss) for confirmed surface loss. Explicit setup uses a fresh window after retirement. Same-window retry is outside LP08. Documentation review only. |
| 18 Dec 2026 | LP08 | Proposed [seven implementation and review sections](../modules/linux_x11_vulkan_surfaces.md#review-and-validation-sections) with focused validation and [completion evidence](../modules/linux_x11_vulkan_surfaces.md#completion-evidence). Planning only. |
| 18 Dec 2026 | LP08 | Ritchie agreed [D–G](../modules/linux_x11_vulkan_surfaces.md#discussion-and-decisions) on scheduling, resource lifetime, failure evidence and device retention. He authorised implementation, independent review, documentation, staged delivery and CI monitoring. |
| 18 Dec 2026 | LP08 | [Presentation bootstrap](../modules/linux_x11_vulkan_surfaces.md#presentation-bootstrap) passed controlled Win32 and XCB cases on headless GCC Debug. Linux window acquisition remains disabled. |
| 18 Dec 2026 | LP08 | [Windowless capture and replay](../modules/linux_x11_vulkan_surfaces.md#windowless-audit-and-replay) passed on GCC Debug with required validation. The Core follow-up reused a presentation instance. Restart read the saved block before loading Vulkan. |
| 18 Dec 2026 | LP08 | [Surface query and selection](../modules/linux_x11_vulkan_surfaces.md#actual-surface-queries) passed controlled GCC Debug checks. Review distinguished contradictory surface bounds from GPU limits and verified early failure and retry handling. |
| 18 Dec 2026 | LP08 | [Private verification](../modules/linux_x11_vulkan_surfaces.md#private-xcb-verification) passed 476 checks on disposable Xephyr. GCC Debug also passed headless Core and presentation audits after private XCB linkage. |
| 18 Dec 2026 | LP08 | [Linux window setup](../modules/linux_x11_vulkan_surfaces.md#surface-lifetime-and-recreation) enabled. Controlled Vulkan with real Xephyr clients exercised C1, late results, private disconnect, explicit transition and retained healthy grants. Review separated stale bindings from confirmed loss. |
| 18 Dec 2026 | LP08 | [Native surface qualification](../modules/linux_x11_vulkan_surfaces.md#native-device-and-close-fixtures) on RADV selected family 0 and reused device 1 and grant 1 after ordinary close. Required validation passed through destruction. Synchronisation validation was unavailable. Xephyr used llvmpipe. |
| 18 Dec 2026 | LP08 | [Integrated Host checks](../modules/linux_x11_vulkan_surfaces.md#integrated-qualification) passed with one and two effective workers on Xephyr and llvmpipe. Ordered input, close and explicit setup with a reused XID completed during a native RandR refresh. Server loss was a separate Host check. Live presentation remains under LP09. |
| 18 Dec 2026 | LP08 | [External regression](../modules/linux_x11_vulkan_surfaces.md#regression-coverage) passed 43/43 headless CTests per build on GCC and Clang Debug and Release. The hosted profile replay checkpoint used one effective Host pump worker on Linux and Windows. Native Windows desktop checks remain separate. |
| 18 Dec 2026 | LP09 | [Investigation at `bc46870`](../modules/linux_x11_vulkan_rendering.md#evidence-at-the-baseline) identified gaps in Linux worker process coverage, layer verification, session admission, window identity and accounting across swapchain generations. Design only. |
| 18 Dec 2026 | LP09 | Ritchie agreed [A–F](../modules/linux_x11_vulkan_rendering.md#discussion-and-decisions) on validation, live observation, recovery, bounded scenarios and all nine worker process cases. |
| 18 Dec 2026 | LP09 | Ritchie approved the [six review sections and validation split](../modules/linux_x11_vulkan_rendering.md#review-and-validation-sections). The design clarifies [implementation discretion](../modules/linux_x11_vulkan_rendering.md#implementation-discretion), including reuse of checks and evidence across compatible scenarios. Design only. |
| 18 Dec 2026 | LP09 | [Worker qualification](../modules/linux_x11_vulkan_rendering.md#worker-process-qualification) passed on GCC Debug with one and two effective Host workers. A [headless probe](../modules/linux_x11_vulkan_rendering.md#installed-layer-probe) confirmed that Khronos 1.3.275 can report the effective settings. |
| 19 Dec 2026 | LP09 | Worker parity at `8024990` passed all four [Linux](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50412870059) and four [Windows](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50412870090) jobs. [Validation and device identity](../modules/linux_x11_vulkan_rendering.md#validation-and-hardware-identity) passed for GCC Debug compute on the RX 7600 with the installed layer. |
| 19 Dec 2026 | LP09 | `76223af` passed all four [Linux](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50420064071) and four [Windows](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50420064147) jobs. [Fixed compute](../modules/linux_x11_vulkan_rendering.md#fixed-pipelines-and-compute) passed two validated readbacks each on GCC Debug and Clang Release. GCC Debug passed 85 controlled pipeline and compute cases. |
| 19 Dec 2026 | LP09 | `5033193` passed all four [Linux](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50427246668) and four [Windows](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50427246740) jobs. The [physical RADV baselines](../modules/linux_x11_vulkan_rendering.md#strict-presentation-baseline) verified 600 accepted presents and releases each on GCC Debug and Clang Release. Both were unwitnessed. |
| 19 Dec 2026 | LP09 | `d694e4f` passed all four [Linux](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50434207755) and four [Windows](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50434207695) jobs. The [GCC Debug rehearsal](../modules/linux_x11_vulkan_rendering.md#window-changes-during-presentation) verified suspension, recreation and resumed presentation on RADV. Fifteen controlled cases passed. Live observation remains open. |
| 19 Dec 2026 | LP09 | `be16c13` passed all four [Linux](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50440996198) and four [Windows](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50440996047) jobs. Both [RADV recovery rehearsals](../modules/linux_x11_vulkan_rendering.md#recovery-during-presentation) passed. [Sixteen controlled cases](../modules/linux_x11_vulkan_rendering.md#controlled-recovery-and-shutdown) covered shutdown, active surface loss and device transitions. |
| 19 Dec 2026 | LP09 | Ritchie witnessed the triangle during [three timed physical runs](../modules/linux_x11_vulkan_rendering.md#timed-physical-runs) covering resize, restore, a fresh window and same-GPU device replacement. All 3,206 submissions completed and all 3,204 accepted presents were released. Engine timing warnings are recorded separately. No desktop pixels were collected. |
| 19 Dec 2026 | LP07 | [Investigation at `badf30e`](../modules/linux_controller_input.md#evidence-at-the-baseline) traced controller delivery, identified differing Xbox and PlayStation button codes and reviewed the Linux fixture gaps. Design discussion only. |
| 19 Dec 2026 | LP07 | Ritchie chose [direct evdev without udev](../modules/linux_controller_input.md#steamos-and-accessibility) and separate mapping. He confirmed [three available USB pads](../modules/linux_controller_input.md#available-hardware) and asked how to preserve the first deliberate press. |
| 19 Dec 2026 | LP07 | Ritchie agreed to [accept the first eligible press](../modules/linux_controller_input.md#preserving-the-first-press) despite the risk of a late held report. He agreed the access policy, Host cadence, periodic scans, four review sections and brief physical overlaps. Design only. |
| 19 Dec 2026 | LP07 | After [independent review](../modules/linux_controller_input.md#independent-review), Ritchie authorised implementation with all three safeguards and separate witnessed USB qualification. |
| 19 Dec 2026 | LP07 | [Discovery review](../modules/linux_controller_input.md#section-1--native-boundary-and-discovery) distinguished denied opens from failed verification after open. GCC Debug passed 47,476 focused checks. Production devices remain ineligible at this checkpoint. |
| 19 Dec 2026 | LP07 | `5f704e2` passed all four [Linux](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50479887471) and four [Windows](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50479887402) jobs. |
| 19 Dec 2026 | LP07 | [Reports and mapping](../modules/linux_controller_input.md#section-2--reports-and-mapping) enabled the USB layouts and removed the fixture claim override. GCC Debug passed 60,705 focused checks, including equal-time edges and epoch changes. |
| 19 Dec 2026 | LP07 | `fbd7c94` passed all four [Linux](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50485094093) and four [Windows](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50485094180) jobs. |
| 19 Dec 2026 | LP07 | [Recovery and scheduling](../modules/linux_controller_input.md#section-3--recovery-and-scheduling) passed 100,754 focused GCC Debug checks. Review preserved claims through sampling stalls and bounded successive reads and queries. Controlled hotplug, pressure and zero-budget stops passed. |
| 19 Dec 2026 | LP07 | `1a19674` passed all four [Windows](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50490581297) jobs and three of four [Linux](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50490581398) jobs. [Clang Release](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50490581398/job/155792108371) passed 47 CTests, then isolated `x11-loss` failed its worker record check. The console and Host logs were empty and the harness had not saved the exit code. Cause unresolved. |
| 19 Dec 2026 | LP07 | [Host integration](../modules/linux_controller_input.md#section-4--host-integration) passed six controlled GCC Debug cases with one and two effective workers. Review verified Escape during recovery and cleanup after panel failure. Ordinary windowless discovery saw two devices. Witnessed input remains open. |
| 19 Dec 2026 | LP07 | `69dfb47` passed all four [Linux](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50497532383) and four [Windows](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50497532425) jobs. |
| 19 Dec 2026 | LP07 | On `69dfb47` all four Linux jobs passed 53 CTests and the isolated X11 loss case. The failure on `1a19674` did not recur. Its original cause remains unknown. |
| 19 Dec 2026 | LP07 | [Witnessed input](../modules/linux_controller_input.md#witnessed-usb-observations) confirmed Series controls and the DualSense face buttons. The full DualSense pass reported 89 ingress losses. [Time-sliced mapping](../modules/linux_controller_input.md#continuation-after-time-sliced-mapping) reproduced the failure at 250 Hz. The reviewed follow-up delivered all 250 updates. |
| 19 Dec 2026 | LP06, LP07 | Two retries failed during desktop acquisition. Review fixed a separate acknowledgement race and identified [Xorg query padding](../modules/linux_x11_desktop_input.md#xorg-pointer-query-padding) on the second retry. Ritchie approved the narrow exception. GCC Debug passed 112,132 PlatformInput, 34 fixture and 260 borrow checks. Physical retest pending. |
| 19 Dec 2026 | LP07 | `90be974` passed all four [Linux](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50504687748) and four [Windows](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50504687824) jobs. |
| 19 Dec 2026 | LP07 | The [DualSense retest](../modules/linux_controller_input.md#dualsense-retest) on `90be974` delivered 5,242 actions without loss. Ritchie reported smooth analogue motion. Keyboard A worked during movement and focused Escape closed the session. |
| 19 Dec 2026 | LP07 | [Held startup and focus](../modules/linux_controller_input.md#held-controls-and-focus), [assignment](../modules/linux_controller_input.md#context-and-assignment), [two-pad overlap and isolation](../modules/linux_controller_input.md#two-pad-overlap-and-hotplug), late attachment, reconnection and active shutdown were observed. Ritchie [deferred the Xbox One and three-pad sessions](../modules/linux_controller_input.md#deferred-hardware) after a suspected cable problem. |
| 19 Dec 2026 | LP07 | Series A was held during unplug. The reader saw south up about 17 ms before disconnect. Ritchie accepted the [native release limitation](../modules/linux_controller_input.md#release-before-detected-removal). GCC Debug passed 120,702 PlatformInput checks, including both event orders and cancellation without a release pulse. |
| 19 Dec 2026 | LP10 | GCC Debug Host acceptance passed with two workers. Ritchie heard a clean, clear [middle-C tone over HDMI](../modules/audio_module_validation.md#native-linux-hdmi-listening-test) using the PulseAudio backend at 48 kHz. Further audio work deferred. |
| 19 Dec 2026 | LP07, LP16 | `dabceba` passed all four [Linux](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50510745787) and four [Windows](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50510745831) jobs. The earlier [Clang Release failure](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50490581398/job/155792108371) in isolated X11 loss remains unexplained. All twelve subsequent Linux jobs passed that case. |
