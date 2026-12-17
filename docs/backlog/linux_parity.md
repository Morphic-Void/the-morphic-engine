# Linux parity working list

Baseline **16 December 2026** at `bff2e67`. The [LP03 and LP04 design record](../modules/linux_host_wait_and_x11_window.md)
collects the Foundation findings, agreed decisions and proposed validation.
LP03 is implemented. LP04 has [native X11 evidence](../modules/linux_host_wait_and_x11_window.md#native-qualification--17-december-2026).
LP06 has [production Host evidence](../modules/linux_x11_desktop_input.md#host-integration). See [current scope](current_scope_backlog.md) for the broader plan.

Target native Linux x86-64 with X11, GCC and Clang, C++17, Debug and Release.
Use Windows behaviour as the reference wherever the platforms have equivalent
capabilities. Record intentional differences and preserve Windows and headless
operation. Initial hardware qualification uses AMD RADV on a Radeon RX 7600.
Explicit SteamOS support is planned separately. Wayland and Linux 32-bit
builds are outside this initial scope.

## Tracking progress

Keep LP identifiers stable across discussions and changes. The table records
the starting point and the current stage separately. An open checkbox can
mean that existing behaviour still needs verification. When work advances,
update the stage, check the relevant items and add a dated entry to the
[progress log](#progress-log) with the decision, revision or evidence, scope
tested and remaining gaps. Link longer design and validation records here.

| Area | Priority | Baseline | Stage |
|---|---|---|---|
| [LP01 Build integration](#lp01) | High | CMake and Ninja build all production modules | Review pending |
| [LP02 Foundation](#lp02) | High | Linux implementations vary by facility | Review pending |
| [LP03 Host event waiting](#lp03) | Critical | Engine wakeups work, native events unsupported | Complete with synthetic source |
| [LP04 X11 window](#lp04) | Critical | Portable shell, unsupported native adapter | Linux matrix and X11 desktop passed locally |
| [LP05 Display reporting](#lp05) | High | Portable publication, unsupported native capture | Open |
| [LP06 Desktop input](#lp06) | High | Portable mapper and synthetic coverage | Linux matrix and Host passed locally, physical checks open |
| [LP07 Controllers](#lp07) | High | Portable processing, no native acquisition | Open |
| [LP08 Vulkan surfaces](#lp08) | Critical | Window session and surface creation unsupported | Open |
| [LP09 Rendering and presentation](#lp09) | Critical | Native Core checks passed, presentation outstanding | Open |
| [LP10 Audio](#lp10) | Medium | Isolated headless backend exercised | Qualification pending |
| [LP11 Module lifecycle](#lp11) | High | ELF loading and partial lifecycle coverage | Open |
| [LP12 Filesystem and assets](#lp12) | Medium | Host acceptance available | Review pending |
| [LP13 Threading and timing](#lp13) | High | Scheduling and suspend semantics differ | Review pending |
| [LP14 Diagnostics](#lp14) | Medium | Native capabilities need comparison | Review pending |
| [LP15 Test harnesses](#lp15) | High | Several Windows-specific acceptance paths | Headless and isolated X11 harnesses added |
| [LP16 CI and qualification](#lp16) | High | Four Linux configurations passing at baseline | Xvfb acceptance configured |
| [LP17 Deployment](#lp17) | Medium | Development builds available | Review pending |
| [LP18 Documentation](#lp18) | Ongoing | Evidence distributed across module records | In progress |

## Proposed sequence

| Phase | Areas | Milestone |
|---|---|---|
| 1 | LP01, LP02, LP13 | Establish the native capability baseline, starting with dependencies of LP03 and LP04. |
| 2 | LP03, LP04 | Host services and closes an engine-owned X11 window. |
| 3 | LP06 | Keyboard and mouse reach existing input consumers. |
| 4 | LP05 | Platform publishes a native display inventory. |
| 5 | LP08 | Rendering creates a surface and selects a presentation-capable device. |
| 6 | LP09 | Morphic renders visible output with Vulkan validation enabled. |
| 7 | LP07, LP10 | Verify physical controller input and audio playback. |
| 8 | LP11–LP14 | Close remaining native lifecycle, filesystem, timing and diagnostic gaps. |
| 9 | LP15–LP18 | Establish repeatable qualification and deployment. |

Develop tests and record evidence alongside each phase. Independent audits
and lifecycle qualification can proceed separately from the graphical work.

## Work by area

### LP01

**Build system and project integration.** Compare the [Visual Studio solution](../../MorphicEngine.sln)
with [CMake](../../CMakeLists.txt) and the [Linux build definitions](../project/linux_ci.md).

- [ ] Map projects, fixtures, dependencies, compiler definitions, optimisation and diagnostics.
- [ ] Agree how native sources enter both project systems and verify generated source manifests.
- [x] Link system `libxcb` privately in [the adapter and test consumers](../modules/linux_host_wait_and_x11_window.md#xcb-and-build-boundaries). Check fixture manifests, header policy and external builds with both compilers. Add isolated X11 acceptance to Linux CI.
- [x] Verify the reflection fatal harness from an external tree without a local CMake override (`bff2e67`).

### LP02

**Foundation native facilities.** Audit [existing implementations](../../foundation/platform)
before proposing changes. Start with the facilities used by the Host pump.

- [ ] Trace process and thread identity, naming, priority and ownership.
- [ ] Compare native paths, dynamic binding, unload behaviour and native error propagation.
- [ ] Review clocks, performance counters, debugger facilities and unsupported operations.
- [ ] Record which differences need changes and which belong in the platform contract.

### LP03

**Host native event waiting and dispatch.** The Linux [owner wait](../../foundation/platform/threading/owner_wait.cpp)
accepts a borrowed descriptor. The [Host pump](../modules/host_pump_foundation.md)
validates each loan and delivers faults through the owning execution.
See [LP03 validation](../modules/host_timed_wait.md#lp03-validation--16-december-2026)
for the synthetic workload and its limits. XCB integration belongs to LP04.

- [x] Agree ownership of the native event source and the boundaries between Foundation, Host and Platform.
- [x] Combine one persistent `eventfd` per Linux owner wait with `ppoll` on the borrowed source. Preserve general futex waits.
- [x] Withdraw the borrow before owner re-entry. Route failures only to the matching execution and source generation.
- [x] Verify wake ordering, simultaneous readiness and descriptor reuse with a synthetic source independently of X11.
- [x] Preserve deadlines, interruption, maintenance and shutdown under simultaneous activity, subject to [cooperative native dispatch](../modules/linux_host_wait_and_x11_window.md#unresponsive-x-server).
- [x] Bound dispatch work and verify fairness under sustained engine and native traffic.

### LP04

**First native X11 window.** Preserve the on-demand, Host-pumped
[Platform service](../modules/platform_first_window.md). Linux uses the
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

**Platform hardware and display reporting.** Compare the [report validation record](../modules/platform_report_validation.md)
with the [unsupported capture adapter](../../platform/native/unsupported/report_unsupported.cpp).

- [ ] Investigate RandR and Linux device information for adapters, sources, monitors, paths and active topology. Use a [separate reporting connection](../modules/linux_host_wait_and_x11_window.md#x11-connection-ownership) and isolate capture failures.
- [ ] Establish reliable mode, refresh rate, scaling, physical dimension, identity and connection facts.
- [ ] Assess correlation with Vulkan physical devices and document uncertain or unavailable matches.
- [ ] Handle topology changes, recapture, partial results and query failures.
- [ ] Publish through the Platform report schema and independently inspect native captures.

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

**Controller input.** Review the [controller contract](../modules/controller_input.md)
and [current adapter](../../platform/native/unsupported/controllers_unsupported.cpp).

- [ ] Evaluate evdev, udev-assisted discovery and controller libraries independently of X11.
- [ ] Cover discovery, identity, hotplug, replacement, multiple devices, no devices and permission failures.
- [ ] Map buttons, axes, triggers, sticks and directional controls with timestamps and initial state recovery.
- [ ] Qualify physical controllers through the existing input pipeline.

### LP08

**Vulkan window-system integration.** Review the [window session](../../rendering/runtime/vulkan/device/vulkan_window.cpp)
alongside LP04.

- [ ] Enable the required instance extensions including `VK_KHR_xcb_surface`.
- [ ] Revalidate the [borrowed descriptor](../modules/linux_host_wait_and_x11_window.md#borrowed-native-descriptor) on Rendering's own connection before surface creation. Keep both through dependent work and surface destruction. Disconnect before acknowledging quiescence.
- [ ] Discover presentation support, queue families, capabilities, formats and present modes.
- [ ] Exercise surface loss, recreation and destruction before releasing native borrows.
- [ ] Update capability reporting and qualification while preserving headless Core operation.

### LP09

**Vulkan rendering and presentation.** Use the [rendering qualification record](../modules/rendering_vulkan.md)
and [audit runner](../../tests/vulkan_audit/run_tests.py) as references.

- [ ] Extend Linux native qualification beyond Core and verify engine compute readback on hardware.
- [ ] Exercise swapchain creation, acquisition, submission, synchronisation and presentation completion.
- [ ] Cover resize, minimisation, zero extent, recreation, surface loss and device transitions.
- [ ] Qualify shaders, pipelines and visible triangle output with required validation.
- [ ] Verify accepted presents, resource retirement and shutdown separately from visual evidence.

### LP10

**Audio.** Extend [audio validation](../modules/audio_module_validation.md) beyond isolated headless startup.

- [ ] Exercise the desktop audio session and verify audible tone playback on physical output.
- [ ] Test device startup, unavailability, supported recovery, callback timing and shutdown.
- [ ] Verify unload after playback while retaining isolated headless CI coverage.

### LP11

**Module lifecycle and dynamic loading.** Map the [Windows lifecycle fixtures](../../tests/module_lifecycle)
to ELF shared modules and distinguish their coverage from existing retention tests.

- [ ] Verify activation, dependency failure, service replacement and interruption.
- [ ] Verify outstanding borrows, retained resources and worker termination before unloading.
- [ ] Demonstrate actual unload, fresh module-local state and symbol isolation over repeated cycles with GCC and Clang.

### LP12

**Filesystem and asset services.** Compare [native filesystem operations](../../foundation/platform/filesystem)
and [fault coverage](../../tests/host_file) against the development filesystem contract.

- [ ] Review case sensitivity, Unicode paths, symbolic links, root containment and permissions.
- [ ] Compare replacement, rename, open-file deletion, sharing and locking semantics.
- [ ] Exercise large files, short reads, interrupted operations and native failure handling.
- [ ] Verify concurrent asset access and asset and bundle persistence across restarts.

### LP13

**Threading, timing and scheduling.** Review [native threading](../../foundation/platform/threading)
and [timed waits](../modules/host_timed_wait.md) alongside LP03.

- [ ] Map process and thread priority requests, restricted permissions and processor-count assumptions.
- [ ] Exercise wait words, wakeups, contention, interruptions, timeouts, shutdown and joining.
- [ ] Compare monotonic, performance and awake clocks. Resolve how to handle suspend when both observed clocks exclude it.
- [ ] Measure scheduling and wakeup behaviour under load and during native dispatch.

### LP14

**Diagnostics and debugging.**

- [ ] Compare debugger detection, break behaviour, native errors and fatal termination.
- [ ] Verify signal and abnormal-exit evidence, thread visibility, symbols and shared-module debugging.
- [ ] Document core-dump investigation and compare Debug and Release diagnostics.
- [ ] Evaluate useful sanitiser configurations. Refer machine setup to Linux Administration.

### LP15

**Native test harnesses and fixtures.** Prefer shared runners where the observable behaviour maps.

- [ ] Compare lifecycle and [rendering worker](../../tests/rendering_workers) fixture targets and process checks.
- [x] Extend [Host pump](../../tests/host_pump/run_tests.py) and [input observation](../../tests/input_host/run_tests.py) to native X11.
- [ ] Add native report capture and replay and extend the Vulkan audit beyond Core.
- [ ] Compare filesystem fault cases and verify fatal-process exit semantics and working-directory independence.

### LP16

**CI and qualification.** Compare [Windows CI](../../.github/workflows/windows-ci.yml)
and [Linux CI](../../.github/workflows/linux-ci.yml) by behaviour covered.

- [ ] Preserve portable GCC and Clang Debug and Release coverage as changes land.
- [ ] Identify headless coverage for ELF lifecycle, filesystem, threading, audio and rendering.
- [x] Exercise creation, dispatch and shutdown on an isolated X server.
- [x] Run desktop input acceptance on an isolated X server with the production Platform module.
- [ ] Record hardware runs for RADV presentation, physical displays, audio and controllers.
- [ ] Record manual interactive behaviour, visible output and device changes separately.

### LP17

**Deployment and runtime dependencies.**

- [ ] Verify executable, shared-module and runtime library discovery outside the checkout and from arbitrary working directories.
- [ ] Inventory Vulkan loader and driver, DXC, shader compiler, audio and X11 dependencies.
- [ ] Verify writable runtime locations and distribution of third-party licences.

### LP18

**Documentation and platform support contracts.**

- [ ] Keep the capability table, design decisions and Windows-to-Linux mappings current.
- [ ] Record intentional differences, unsupported operations and qualification limits.
- [ ] Maintain build, test and hardware acceptance instructions and evidence.
- [ ] Separate runtime requirements from workstation setup and installation.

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
