# Platform report implementation and validation

## LP05 portable contract · 18 December 2026

The [approved plan](linux_x11_display_reporting.md#review-and-validation-sections)
starts from `03cbbbe`. The adapter identifies the discovery profile. A reader
checks the profile's declaration, masks, query evidence and identity permissions
on either OS. Production Linux still uses the unsupported adapter at this stage.

GCC Debug rebuilt the engine and affected consumers. The focused Platform
suite passed 510 checks. The two profiles cover absent and empty collections,
partial provider enumeration, identity permissions, invalid PCI evidence,
shared lists and mixed timing. Review exposed interchangeable active modes
with equal extents and unknown rates. The signal now records timing even
when catalogue acquisition fails. Negative cases also check duplicate
primary monitors, false completeness and density against the signal axes.

The one-worker injected Host case and eight controlled Vulkan cases passed
(admission, composition, modes, section, required fields 5 and 9, usability
0 and 1). The baseline inventory classified 561 fields and rejected eight
deliberate mismatches. Regenerating `platform-layout` reproduced the tracked
layout byte for byte. Its SHA-256 is
`7469d564c918f3dc5cc0efdfd4c0f6c47a094513571053ed82d04ad750c79b7c`.

For an independent version check, compose the controlled Windows topology
with the author and declarations at `03cbbbe` and again with the revised
ones. Both blocks bound to a generic schema view. The original reader
accepted its own version-1 block. The revised Framework validator returned
`validation/invalid_data` for that block and accepted its replacement using
the same installation 7 and capture 9. No baked snapshot is tracked.

## LP05 private session · 18 December 2026

The [worker](../../platform/runtime/report_capture.cpp) and
[XCB replay fixture](../../tests/test_suites/PlatformReportX11_test_cases.cpp)
cover buffered replies, a pending reply under repeated service traffic,
display-name retention across retry, disconnect, shutdown preparation and
direct stop. The GCC Debug headless suite passed 630 checks. Four focused
CTests and five one-worker Host cases passed, including cancellation,
departure and shutdown. Production still followed the unsupported path
at this checkpoint. The live capability probe on `:0` passed 612 checks
before the final stop fixture was added.

The three private consumers resolved the installed XCB RandR and DRI3
runtime libraries. Local compilation used the Ubuntu 1.15 development
packages unpacked in an ignored build directory. The project and filter
checks covered all 54 common Platform runtime entries. Policy reported
zero errors and warnings.

## LP05 native topology · 18 December 2026

Production Linux now uses the private RandR adapter. For a read-only native
run with the headless audio harness configured, use the commands below
from the checkout with `bin` set to the absolute executable directory and
`out` to a fresh absolute output directory. Use an authorised `DISPLAY`.

```sh
mkdir -p "$out"
python3 -B tests/audio/run_headless.py python3 -B tests/host_pump/run_tests.py \
  --engine "$bin/MorphicEngine" --output-directory "$out" --host-workers 1 \
  --cases platform-report --x11-report
MORPHIC_TEST_X11_REPORT=1 MORPHIC_TEST_X11_REPLAY="$out/replay.bsd" \
  "$bin/MorphicTests" --platform-report
"$bin/MorphicSchemaFixture" inspect-platform "$out"/platform-report-1-*/cold.bsd "$out/cold.json"
```

Omit `--x11-report` for the missing-display case. The runner clears
`DISPLAY` in that child. Use the test-only replay on a stable desktop.
The test captures replies in memory, substitutes them at the adapter
boundary, validates both baked blocks and compares them after normalising
timestamps. Inspection alone checks generic storage.

On the RX 7600 workstation a separate Framework reader admitted the real
Host cold, refresh, reload and fixture replay blocks. After resolving local
links, all four agreed with separate Xlib RandR reads before and after
capture. All 53 modes matched the integer clock and totals, including 21
fractional rates. The active and preferred mode was 3840 × 2160 at 60/1 Hz
on HDMI-A-0. The logical monitor and output were both primary. The output
reported 1600 × 900 mm, giving 60,960 milli-DPI on each axis. The provider
owned the output and CRTC. These observations predate device correlation.

Each desktop capture used 39 native calls in one attempt. The cold and
refresh SHA-256 values below also matched the copies acquired after reload.

- Cold `bde685b1840cdaf5edc94fe519832f78b5f1089cacdd898b7cdbb51896896399`
- Refresh `68ea7b050f791519e7f31a41affbc273fe335822306dc2131618519e65371839`

Authenticated Xephyr exercised two attempts and 33 cumulative calls at
startup, followed by 23 each for refresh and reload. GCC Debug passed 723
focused checks with live replay, six RandR baseline groups, four focused
CTests and five headless Host cases. Controlled replies supplied clones,
rotation, grouped monitors, ambiguous ownership and changing topology.
Review added measured query times, retained protocol errors, a second
transform observation and independent version, rotation and scan checks.

## LP05 hardware identity · 18 December 2026

With hardware discovery enabled, the same independent reader admitted the
workstation's cold, refresh, reload and replay blocks. Each reported 44
native calls in one attempt. The replay and three publications agreed on
all facts after removing run IDs and timings. The 53 modes still matched
the Xlib sample. The held cold and refresh copies matched byte for byte
after reload.

| Observation | Independent check |
|---|---|
| RandR provider 86, output 84, CRTC 78 | Xlib resource IDs and ownership |
| DRM primary 226:1, render 226:128 | Character device numbers and the two sysfs `dev` attributes |
| PCI 0000:23:00.0 | Both sysfs device links resolved to this amdgpu function, vendor 1002, device 7480 |
| HDMI connector 106 on primary 226:1 | RandR `CONNECTOR_ID` on `HDMI-A-0` and `connector_id` on `card1-HDMI-A-1` |

The descriptor trace recorded three successful render-node closes. These
identities permit inspection and correlation in context. None authorises
historical comparison. Authenticated Xephyr reported only CRTC and output
XIDs. These results cover one physical GPU and display. The two-provider,
denied-access, malformed descriptor, duplicate connector and conflicting
type cases used controlled fixtures. GCC Debug passed 833 PlatformReport
checks including live replay, four focused CTests and five headless Host
cases. All three Visual Studio source/filter pairs included the guarded
source and the 56-entry input fixture manifest passed.

## LP05 integrated qualification · 18 December 2026

The [real Host consumer](../../tests/host_pump/report_execution.hpp) ran
headlessly and on private authenticated Xephyr and Xvfb servers. Both one
and two requested workers were effective on the 20-thread workstation. The
headless case kept Platform available without a publication. On each isolated
server the runner withheld only the Host child's private authority copy.
The next reporting connection failed while the server stayed available.

| Read or attempt | Result |
|---|---|
| Cold and explicit refresh | Instance 2, captures 1 and 2, revisions 1 and 2 |
| Failed refresh | XCB failure on capture 3, current status failed, revision 2 and its bytes retained under a new acquisition |
| Recovery | Restored authority, capture 4, revision 3 |
| Unload and reload | Instance 3, capture 1. Both held acquisitions still matched their original bytes. |

The separate [input consumer](../../tests/input_host/execution_scenarios.cpp)
kept a live window through a report refresh. The driver supplied a resize
and ordered key, wheel and button input only on its own private server.
Independent Framework validation accepted eight saved blocks per run,
including the live refresh. Its acquisition interval contained the logged
consumer observation in all four runs. Times are observations on this host.

| Server | Effective workers | Input read after capture began | Capture interval | Host CPU in 350 ms idle |
|---|---:|---:|---:|---:|
| Xephyr | 1 | 17.79 ms | 31.41 ms | 40 ms |
| Xephyr | 2 | 20.37 ms | 32.51 ms | 50 ms |
| Xvfb | 1 | 12.44 ms | 26.11 ms | 50 ms |
| Xvfb | 2 | 12.14 ms | 25.81 ms | 50 ms |

The initial idle sample overlapped cold publication. The fixture now begins
the sample after acquiring cold data, with the same CPU limit. See the
[report commands](../project/building_and_testing.md#x11-display-report-acceptance)
and [input commands](../project/building_and_testing.md#linux-x11-input-acceptance).
Physical hotplug, multiple physical displays and manual keyboard or pointer
operation were outside these runs. The [general runtime audit](../project/runtime_test_instrumentation_audit.md#platform-boundaries-still-open)
retains its separate coverage questions.

### Final layouts and builds

Platform and the combined audit use their final version-1 declarations.
The Platform service remains contract number 3, version 1. Regenerating
the audit schema and both layouts reproduced the tracked files. The audit
layout SHA-256 was `33a0a9487380d82ef5ab8a9c7f0fe11d6266b7e0f531a8de7032dfc179ca1f27`.
The [Platform layout](#lp05-portable-contract--18-december-2026) was unchanged
after the portable contract review. Both readers rejected their respective
earlier version-1 layouts. The obsolete generated desktop audit pair and
exports in the build tree were retired after admission of their replacements.

GCC and Clang x86-64 Debug and Release each passed all 43 CTests.
The separate [controlled audit suite](rendering_vulkan.md#lp05-core-audit--18-december-2026)
then exposed the empty-inventory regression. All four configurations rebuilt
the affected targets and passed the corrected ownership and association
checks. No system package installation was required for these runs. The
workstation used extracted Ubuntu development packages for the two new
XCB dependencies and an extracted Xvfb executable. Permanent provisioning
remains with Morphic Linux Administration.

### Deliveries before integrated qualification

Each workflow ran four configurations. Both workflows finished for each
commit before the next push.

| Change | Commit | Linux | Windows |
|---|---|---|---|
| Portable contract | `581851c` | [Passed](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50195882519) | [MSVC C2026](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50195882445) |
| Schema literal split | `0fb3d53` | [Passed](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50197119356) | [Passed](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50197119385) |
| Rendering coverage and comparison | `81f9cb9` | [Passed](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50203082770) | [Passed](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50203082597) |
| Private XCB capture | `0516d9b` | [Passed](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50210147451) | [Passed](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50210147267) |
| RandR publication | `38a4560` | [Passed](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50215477001) | [Passed](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50215477119) |
| DRI3 and sysfs identity | `0a166b2` | [Debug idle checks failed](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50220615732) | [Win32 Debug timed out](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50220615700) |
| Idle and ordered input checks | `e64284b` | [Passed](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50228318757) | [Passed](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50228318823) |
| Vulkan Core audit | `cbddd30` | [Passed](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50233908257) | [Win32 Debug timed out](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50233908188) |

Splitting the Platform declaration retained all 18,906 schema bytes.
The [idle measurement](linux_x11_desktop_input.md#lp05-display-refresh--18-december-2026)
correction kept the test threshold intact. Win32 Debug finished in 42 minutes
on the next commit, then hit the 60-minute limit during the second input
pass on `cbddd30`. The [qualification workflow](../project/windows_ci.md)
allows 75 minutes for that job, including report inspection.

### Cross-platform replay and Windows input follow-up

At `f70bc84`, [Linux](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50241941423)
passed all four jobs. Each passed 43 CTests and the Xvfb report and input
cases. All four [Windows jobs](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50241941361)
completed report inspection. For both worker requests on each platform,
the hosted report case had one effective worker. The workstation supplied
the two-worker coverage.

The Windows readers checked 40 reports, including the historical copies.
Release read x64 files with Win32 and Win32 files with x64. The hosted
session had a single 1024 × 768 primary display. GDI reported 64/1 Hz and
CCD reported the same extent and identity rotation. Both [combined audit
digests](rendering_vulkan.md#lp05-core-audit--18-december-2026) agreed across
all eight jobs.

An independent Linux x86-64 reader admitted all ten Platform files from
the Win32 Debug diagnostic archive. The decoded data matched the Windows
exports and historical files matched the originals byte for byte. The
Linux audit reader also admitted both combined blocks from that archive
and their bytes matched the GCC Release fixtures.

The [Win32 Debug job](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50241941361/job/154956383454)
then failed the separate one-worker synthetic input `load-smoke` check.
The cold publication preceded input setup. No refresh ran in this case.
The oldest queued observation reached 100.0305 ms against the 100 ms
limit, with 12 readings queued. Platform completed 57 pumps in that window.
The fixture recorded four history losses and zero feed losses. The trace
does not establish why those readings waited.

The [acceptance fixture](../../tests/input_host/platform_fixture.cpp)
now records feed progress, per-device queue state, mapper work, baselines
and action occupancy at the first load expiry. The [runner](../../tests/input_host/run_tests.py)
prints these observations alongside report events on failure. A temporary
local fault that withheld reads elicited all four controller diagnostics
and failed the test. After removing the fault and rebuilding, GCC Debug
passed `load-smoke` with no losses and `history-freshness` with its expected
expiry. The one-worker checks retained four controllers, 120 Hz, tracing
and the 100 ms limit. The diagnostic changes no production code.

### Shutdown during X11 server loss

On `1e8cbbc` all [Windows jobs](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50252264446)
passed, including both input passes. The original controller expiry did
not recur. [Linux GCC Debug](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50252264364/job/154990246288)
passed 43 CTests and then failed the Xvfb `preloss` case. The test stops
its server during window creation. The window request retired as expected.
The private reporting connection lost the server during cold capture.
The worker reported a fatal endpoint failure at shutdown.

The [worker probe](../../tests/test_suites/PlatformReport_test_cases.cpp)
reproduced a failure when Host closed ordinary admission between a native
failure and its status update. The [report worker](../../platform/runtime/report_capture.cpp)
now observes closure before preparation. It stops issuing ordinary
requests and still settles accepted work, including a publication tied to
an admitted refresh. A bootstrap schema request rejected as busy at
admission after known closure can retire cleanly. Ordinary busy, rejection
after acceptance and transport or withdrawal failures remain errors.

The deterministic test failed before the fix. Injected Host capture,
preparation with completion and cancellation, and Xvfb server loss passed
afterwards. Local server-loss runs covered one and two effective workers.
The controlled probe determines the exact order of callbacks. After the
bootstrap review, GCC and Clang Debug and Release each passed 974 focused
Platform report checks.

## Earlier delivery

**Status on 3 December 2026**. Scope A is committed in `d46d496b`
and scope B in `83e40985`. The worker/facility/payload, validation, consumer
completion and metadata contracts are implemented. The scope B evidence below is
[independently cleared](platform_report_review.md#scope-b-independent-implementation-review-2-december-2026),
with no blocking or actionable findings, within its stated qualification boundaries.
This status update runs no new validation. The November checkpoint evidence is
retained separately; its five-second deadline and placement gate are historical.
Partial mode-list factoring and identity-byte interning remain optional, deferred
optimisations, as confirmed by the user on 3 December.

## Revised pipeline acceptance checklist, 2 December 2026

This is the acceptance plan used for the delivered scopes in the
[implementation handoff](platform_report.md#implementation-handoff-and-order-2-december-2026),
not a claim that every theoretical failure was injected. The user accepted the
R1/R2 declaration-mode and cancellation clarifications before implementation.
Actual checks, results and unexercised boundaries are recorded in the
[scope B evidence](#scope-b-implementation-evidence-2-december-2026) and the
[scope A evidence](host_facilities_validation.md).
Use public Framework/module interfaces and bounded subprocess fixtures; preserve
the repository prohibition on private Host test instrumentation. Record exact
commands, changed revision, configurations, counts, artifact paths and limitations.

### Increment A: generic Host facilities

| Area | Required evidence |
| --- | --- |
| Reuse and activation | An authenticated non-Platform provider registers on a serviced worker, with a pumped/service consumer as appropriate. Declaration/authentication checks, pending readiness, activation, duplicate key and absence are observed without report-specific Host code. |
| R1 dispatch distinction | A single module declares both coordinator-handled and registered-facility contracts. Check startup declaration access, opens before registration/readiness, active opens, withdrawal and replacement. Coordinator services remain supported and an absent/withdrawn facility never falls back. Update/rebuild affected version-1 declarations and reject unsupported layouts. |
| Identity and authority | Wrong version/declaration, foreign endpoint/token/acquisition, stale registration, replacement and late completion/publication are rejected without changing current state. Active exact identity controls validity; zero is reserved, with no exhaustion state or lifetime-wide non-reuse requirement. |
| Admission and closure | Exercise 64 Host/16 module registrations, single-key/current/mutation rules, 256 snapshot acquisitions and existing route/operation capacities. Retiring records/readers count as specified. Reserved withdrawal works under mutation/output pressure. Busy/allocation failures preserve prior state. |
| Immutable current retention | Publish an acquired immutable Host asset, read it without waking provider, replace it and dispose producer handles. Current remains readable; older descriptors/bytes remain unchanged until their acquisitions release, including provider/module unload. Wrong/mutable representations fail. |
| Exact refresh completion | Generic snapshot-on-success operation reserves recipient resources before dispatch. Publication secures current and matching result together. Delay delivery, replace current, then prove old completion still identifies its original revision/bytes. Rejection grants no acquisition and preserves old current. |
| Abandonment and pressure | Exercise requester loss before/after admission and commit, blocked output, definite non-delivery and supported uncertain-exposure paths. Master publication is independent of delivery; retained operation/acquisition/code lifetimes settle through actual quiescence. Label unexercised native failure paths honestly. |
| R2 explicit cancellation | Live consumer cancels before provider admission, after master admission, and after publication/result commitment under blocked output. Verify exactly one consumer terminal outcome; cancellation-before-commit abandons the result, commit-before-cancel preserves success. A cancelled retained snapshot operation can still support independent master publication, without changing the ordinary resource-commit path or revoking exposed acquisitions. |
| Read/status ABI | Status-only and current-data observations preserve copied opaque status. Acquisition protects descriptor and full aligned bytes. Assert message/descriptor layouts and POD limits in supported 32/64-bit builds; reject unsupported layouts even with a reused version-1 marker. |
| Retirement and regression | Withdrawal closes discovery/reads/requests and rejects stale publication without waiting for independent readers. Existing routes/services and schema processing remain covered; no Input/HID migration or coordinator fallback is introduced. |

### Increment B: Platform report integration

| Area | Required evidence |
| --- | --- |
| Startup/parking | Required worker creation, declaration setup and registration precede readiness; failures unwind safely. Activation starts initial capture. Idle/waiting worker parks without a polling loop. Startup stop and late setup results remain serviced. |
| Native inventory and compact layout | SDK-controlled fixtures verify one RGBA8 catalogue profile, restricted GDI fallback, original error retention, bounded count/fetch/profile/topology retries and pre-dedup count checks. Verify 52-byte mode values, exact canonical lists, allowed sharing, distinct provenance and absent/present-empty semantics. |
| Authored/schema handoff | Inputs are retained types plus owned instances/data with explicit role selectors. Transport busy preserves custody; accepted ownership/aliases and Accepted/terminal/cancellation order are correct. Host conditioning composes/bakes; portable runtime output contains complete retained text/span targets with no dependency on declaration-asset lifetime. |
| Independent semantics | Mutate schema-valid baked reports to violate identity, provenance, known fields, relationships, range/list sharing and effective limits. Framework validation on worker rejects them and preserves old current. Acquired exact result is validated without an additional whole-block copy or native-staging reliance. |
| Metadata | Check native observation interval, capture/install IDs, operative native/schema limits, removed budget/deadline fields, defined 20-byte status encoding and all status transitions. New failed refresh status can accompany older current data; delivery failure does not rewrite publication outcome. |
| Servicing and cancellation | Exercise discovery, authoring, schema admission/execution, validation, publication and retirement, with control/completion intake and output pressure. Test restricted Host execution with independent worker progress, cancellation before Accepted and raced success. Measure entered-call/checkpoint delays and Host responsiveness. |
| Asynchronous timing/memory policy | Demonstrate elapsed work beyond the former five-second limit does not alone fail capture, using controlled/simulated timing where appropriate. No additional Platform 2 MiB/16 MiB thresholds or cross-phase memory tracker remain. Allocation failures preserve previous data; qualify actual size/peak through existing instrumentation and larger inventories. |
| Publication/readers/unload | Cold capture, explicit refresh, overlap rejection, requester departure, failed refresh, withdrawal and reload preserve their exact outcomes. Compare acquired historical bytes/descriptors across current replacement and producer unload. Capture publication is separate from recipient delivery. |
| R2 master semantics | Worker-observed consumer cancellation before master admission starts no capture; cancellation after admission abandons delivery while master work continues. Provider/lifecycle cancellation remains sticky for the capture. Exercise existing cancellation notification, late results and provider-obligation retirement. |
| Cleanup | Stop during every phase, including startup, long native work and retained schema/publication results. Prove accesses finish before release, native resources retire affinely, and serviced return/join and remaining pins gate unload. Do not claim elapsed time proves retirement. |
| Migration | Remove superseded Host report orchestration/transfer paths and maintained legacy layouts. Rebuild version-1 producer, validator, consumer, generator and maintained data together; obsolete version-1 bytes are rejected rather than accepted through compatibility paths. |

Both increments require affected portable checks on Windows/Linux and applicable
current CI builds for shared contracts, including supported 32/64-bit configurations.
Exercise one Host I/O/conditioning worker as well as normal supported placement.
Windows native qualification is separate from portable replay; no new Linux display
backend is implied. Run relevant existing endpoint/lifecycle/schema/input regressions
where shared paths change. Choose focused checks first and do not repeat a passing
matrix without a new change, failure or unresolved concern.

Record the public-interface/subprocess tests actually used, which native machine/
inventory was observed, and any unexercised failure or servicing boundary. Historical
checkpoint figures below do not satisfy this checklist. Independent review is
required before each scope's acceptance; no implementation or commit is authorised
by this plan itself.

## Scope B implementation evidence, 2 December 2026

The shared checkout is based on `d46d496bbcbc4d6fd175fd25fcfe10f2f60e8033`.
This record covers the implementation submitted for coordinator review. Local
logs, reconstructed reports and subprocess manifests are under
`build/platform-report-scope-b/`. Each integration case records its actual
worker count request, process exit and watchdog in `process-result.json`.
The Windows configurations used Visual Studio MSBuild. Linux used GCC/CMake
under WSL in `build/linux-identity`.

### Native Windows observations

On the RTX 4080 SUPER desktop, all four Windows configurations captured three
sources, three displays and three paths. Each report occupied 83,712 bytes. The
three RGBA8 catalogues contained 67, 75 and 648 modes. The native observation
used 66 calls in one attempt. The x64 Release inspection contained 22 native
identities, 96 identity bytes and 40 query outcomes. A Win32 inspector decoded
the x64 report, an x64 inspector decoded the Win32 Debug report, and Linux
reconstructed the x64 report for byte comparison with the Win32 inspector's JSON.

| Binary and I/O/conditioning workers | Capture, refresh, unload, reload evidence |
| --- | --- |
| x64 Release, one | `final-release-readers/platform-report-1-j22sxu_o` |
| x64 Debug, two | `final-win64-debug/platform-report-2-u01nppmm` |
| Win32 Release, two | `final-win32-Release/platform-report-2-r32i1iw2` |
| Win32 Debug, two | `final-win32-Debug/platform-report-2-swpkgsg4` |

The x64 Release cold and refresh files have SHA-256 hashes
`d90e6b2e3da2024e27a94e2bf5d503e2c2b2eb2c615f969b8c1529b0ab9ff77a` and
`43b2768a08be5d5c487c9ee713d250d2050115e21cb35daeb42f29b82d60ad2b`.
Copies made through their still-held acquisitions after reload have the same
respective hashes. Reload produced a new installation, a new revision-one
descriptor and a distinct report. The desktop comparison confirmed a primary
3840×1600 screen, a rotated 1080×2560 screen at (3840, −445), and a 3840×2160
screen at (−3840, −294).

Elapsed times below cover initial capture / first refresh in the listed runs.
The schema round trip includes service scheduling, composition and result return.
The native interval ends with the final topology observation.

| Configuration | Native interval | Compact and author | Schema round trip | Independent validation |
| --- | ---: | ---: | ---: | ---: |
| x64 Release | 15.26 / 5.50 ms | 16.39 / 14.25 ms | 80.65 / 80.74 ms | 1.42 / 1.40 ms |
| x64 Debug | 17.05 / 7.97 ms | 246.72 / 242.99 ms | 1,877.64 / 1,833.66 ms | 18.73 / 17.62 ms |
| Win32 Release | 16.51 / 6.95 ms | 18.03 / 19.14 ms | 94.14 / 97.09 ms | 1.82 / 1.72 ms |
| Win32 Debug | 18.68 / 9.08 ms | 611.67 / 595.51 ms | 4,318.02 / 4,275.69 ms | 41.32 / 41.89 ms |

The one-worker x64 Release live-window case recorded 1,132 replies during refresh,
with a longest `WM_NULL` response of 1.4204 ms. The two-worker Win32 Debug case
recorded 1,663 replies, longest 5.4917 ms. Both posted `WM_MOUSEMOVE` and
completed the native modal and window-destruction lifecycle. A separate 60-second
x64 Release native Input lifecycle passed with zero reported feed and history
loss (`final-release-input/lifecycle-2-ux0xvkej/report.json`). These are
observations on this desktop. No display modes or topology were changed.

### Controlled worker, schema and facility checks

- The execution-descriptor fixture holds public transport and service replies
  across turns. Busy schema and publication attempts retain the same payload
  pointer. The bootstrap relinquishes its acquisition and keeps its declaration
  identity. Capture composition uses retained declarations and owned
  instances/data with selectors 0/1/1. Bootstrap schema failure and registration
  failure unwind without discovery. Registration permits readiness before
  activation. A ready worker with no activation reports no runnable work.
- Shutdown was exercised before schema acceptance, before activation, during
  authoring and validation, on an admitted schema operation, after publication
  submission, and during discovery in a real Host subprocess. A stop before
  `SchemaProcessAccepted` sends no premature cancellation. A raced grant is
  released and its asset disposed separately. Withdrawal and outstanding
  publication results are processed before destruction. Real subprocesses
  require worker return/join and module retirement.
- Explicit cancellation delivered before master admission leaves the native
  call count unchanged. Cancellation after admission and real requester
  replacement both preserve master publication. The requester-departure log
  records capture 2, revision 2, completion abandoned. A controlled six-second
  native observation completed while the worker's execution context exposed a
  Host restriction. The fixture deferred schema service replies until the
  restriction cleared.
- Public reads cover no provider, no current, in-progress and failed status,
  overlap, exact successful refresh, and a later failed attempt with the prior
  bytes. Acquisition identities stay distinct. The independent generic
  `facility` case covers blocked delivery and commit/cancellation ordering.
  Controlled report tests inspect all 20 status bytes and the completed ID
  on success and failure, including a schema allocation failure.
- Schema-valid negative blocks cover installation/capture identity, changed
  version-one declarations, noncanonical masks and qualifiers, query
  provenance, topology links, unrooted data, partial mode overlap, copied
  identical ranges and effective limits. The SDK replay checks the single
  RGBA8 filter, successful-empty versus failed DXGI results, field-qualified
  GDI fallback, bounded count/fetch/profile retries, original-error retention
  during malformed virtual-aware fallback, and mode limits before compaction.

### Size and memory qualification

With `MORPHIC_REPORT_LARGE_REPLAY=1`, the x64 Release SDK fixture produced 1,024
distinct modes in a 90,336-byte validated block. The 4,096-distinct-mode case
passed native collection and authoring and reached the generic work-credit
limit during schema processing (4,194,305 requested, 4,194,304 allowed).
The fixture tests the reported limit. Platform adds no independent report-size
or transient-memory threshold.

The Release Host process peaked at 19,013,632 bytes working set and 11,198,464
bytes pagefile usage across cold capture, refresh and reload
(`native-peak/platform-report-1-otcx3j0k/process-memory.json`). The complete
Release test process running both larger replays peaked at 29,097,984 bytes
working set and 22,360,064 bytes pagefile usage (`large-sdk-release.json`).
These OS process counters include the rest of the engine or test harness.
Per-capture heap attribution was not measured.

### Build and regression record

The solution, Platform, Host, Framework, consumer tests, layout generator and
standalone pump, Input and DLL lifecycle fixtures were rebuilt on Windows x64
and Win32 in Debug and Release. Linux built the default CMake target set.
The source fingerprint for the 48 changed or removed non-documentation files is
`51187ccdf370157cedf9052fb82e8da9a74a34cc074ff45a21c49b789c1728e3`.
`sources.json` contains the base, per-file hashes and deletion entries. The
fingerprint is SHA-256 over sorted UTF-8 path, NUL, hex digest or `deleted`, NUL.

| Check | Passing evidence |
| --- | --- |
| Final report semantics, capture and retirement | `MorphicTests --platform-report` passed 1,478 checks in each Windows Debug configuration and Win32 Release. The x64 Release opt-in larger suite passed 1,573. Linux Debug passed 327 portable checks. |
| Final strict qualifier check on the physical desktop | The `review-x64-Release`, `review-x64-Debug`, `review-Win32-Release` and `review-Win32-Debug` subprocess directories contain fresh cold, refresh, retained and reload files. Both Debug and Release readers accepted the final native values. |
| Standard regression suite | `MorphicTests -t1` completed with `ALL TESTS PASSED` on Windows x64 and Win32, Debug and Release, and Linux Debug. The first Win32 Debug wrapper imposed a 300-second subprocess cutoff. The direct rerun completed successfully (`w32d-tier-final.log`). The existing x86 Debug CI pressure exclusions were preserved. |
| Public consumer, owner and Input regressions | `--pump-report` 14, `--pump-report-injected` 6, `--platform-execution` 80, `--platform-window` 6,402 and `--platform-input` 37,413 passed in x64 Debug. Linux window and Input passed 6,402 and 37,301. |
| Shared endpoint and schema paths | `--host-endpoints` passed 84,655 checks on Windows and 83,345 on Linux. Both `--schema-process` runs passed 17. The bounded `schema-process`, `facility` and `platform-shell` subprocesses passed on both systems. |
| Linux unsupported, one-worker and normal placement | `linux-one`, `linux-two`, `final-linux-two` and `review-linux` contain the corresponding case manifests. Unsupported native capture left Platform installed. Injected capture and publication succeeded on the portable path. |
| Actual return/join, retention and communication | Windows Debug/x64 DLL cases `service-lifecycle`, `service-start-failure` and `acquire-render-replace` passed under `build/lifecycle-runtime-4d95c5b7`. Linux CTest cases `MorphicLifecycleRetention` and `MorphicCommunicationFacade` both passed. |
| Repository checks | The policy validator reported zero errors and warnings with its existing negative-test suppression. The tracked line-ending check passed and the source diff passed the Git whitespace check. |

### Reproduction and coverage boundaries

Use `tests/host_pump/run_tests.py --engine <binary> --output-directory <dir>
--host-workers <1|2> --cases <cases>`. Windows real capture uses
`platform-report`. The controlled cases are `platform-report-injected`,
`platform-report-cancel`, `platform-report-shutdown` and
`platform-report-departure`. Add `--native --cases platform-native-report`
for the visible-window run. Linux uses its supported installation with
unsupported native discovery and the same controlled worker cases. Runtime
logs identify `platform:platform_report` for native discovery, authoring and
validation, and Host conditioning for schema processing. Idle and capacity
parking were checked through execution progress and message flow. No CPU
utilisation threshold is inferred from those checks.

For cross-ABI inspection run `MorphicSchemaFixture inspect-platform <input.bsd>
<output.json>`, then `tests/host_pump/check_report_desktop.ps1 -ReportJson
<output.json>` on the capturing desktop. Regenerating the maintained
`framework/platform/report_layout.inl` with `MorphicSchemaFixture platform-layout`
gave SHA-256 `99d55b4ee6263684e10b8706b1e7a85b510fb402adeffee0d86402a5fdf66aab`.
The checkout contains no tracked baked Platform snapshot. The standalone byte
comparison used the current Linux Framework and read each file's own installation
and capture IDs before checking it. The November Release file
`build/platform-report/windows-x64-Release/platform-report-2-37e9qsjm/cold.bsd`
(version 1, installation 2, capture 1, 148,696 bytes) was rejected as
`validation/invalid_data`. The current Release file (version 1, installation 4,
capture 1, 83,712 bytes) passed. Both files bound successfully to the generic
schema view. The exact paths and results are in `compare_versions.log`.
Earlier diagnostic archives were preserved.

The physical run covered the current three-screen topology. SDK replay supplied
API errors, fallback and count extremes. Startup failures, transport pressure,
pre-acceptance stop and late grants were exercised deterministically. No physical
adapter removal, driver fault, OS-wide memory exhaustion or forced native-call
interruption was attempted. No Linux native display backend is part of this work.

## Historical checkpoint evidence

The version-1 Platform report checkpoint was based on
`fc3c95737d30d2abebedb712d50a0056e2f37854`. Its review identified F1 in
independent Host admission and left capture placement/deadline qualification open
at that time. Scope B subsequently delivered the single-RGBA8 profile, 52-byte
shared mode values and generic Host schema composition/baking on conditioning.
Its worker placement was qualified as recorded above; the mandatory five-second
deadline was removed by agreement. These are no longer outstanding prerequisite
items. Rendering has its own separately scoped design/implementation gates.
[Coordinator review](platform_report_review.md) · [Current Rendering reference](rendering_vulkan.md)

**Historical pause, 19 November 2026; superseded by the completed scopes A/B.**
The user paused the handoff for independent Host communications review/refactoring,
then resumed and completed the revised integration. The evidence below remains
checkpoint evidence, separate from the scope B qualification above. See the
[current lifecycle and ownership contract](platform_report.md#lifecycle-and-ownership-checklist).

## F1 checkpoint verification

Host now requires a correctly scoped successful observation for present adapter/display labels, known GDI current fields, source annotations (including known false) and native identity evidence. A query with only depth available still supports that field. Failed or blocked enrichments remain admissible with their facts absent. DXGI output description and interface acquisition now have independent query outcomes. A failed interface lookup blocks its mode lists while preserving the earlier successful description and available GDI fallback.

The reviewer's exact Release cold sample still passes. After changing query 21 to failed/native-failure while retaining `known_fields=61`, the corrected validator returns `validation/invalid_data` (reason 2), with zero retained requested bytes. The original probe expected the defect and therefore exits 1 when the correction is present. The verification checked the exit code and all three output lines. The log is `build/platform-report/F1-query-provenance-probe.log`.

Windows x64 Debug and Release solution builds and the Linux GCC Debug Host/test build passed. Running `MorphicTests --platform-report --log-tag=platform-report-f1` on these builds yielded 1,235 passing checks on each Windows build and 221 on Linux. The portable cases cover failed, blocked, successful partial and wrong-subject facts. The Windows SDK replay also passed missing names, partial current fields and output-interface failure through the full bake and independent validator.

The two-worker x64 Release `platform-report` native lifecycle passed cold, refresh, unload/reload and historical byte comparison in `build/platform-report/F1-native/platform-report-2-kw0ngi5u/`. The three 148,912-byte captures each contain 43 query outcomes covering 72 native calls and 1,580 modes. GCC reconstructed all three. These extra three outcome rows distinguish the two operations for each output. The broader placement measurements and 40-outcome captures below are retained evidence from before F1.

## Actual Windows captures

The x64 Host loaded the production Platform DLL after Executive startup. Executive read current, requested a whole update and held both acquisitions across Platform unload and reload. The fixtures compared each historical acquisition with its original complete bytes, then released it through Host. Cold and refresh used Platform instance 2 and capture IDs 1 and 2. Reload used instance 3 and capture ID 3. Discovery ran without a window. The separate live-window case sent mouse input to a controlled window and sampled its message turnaround during update.

Final measurements below are in milliseconds except where indicated. The native interval comes from the report header. The longest Platform pump includes synchronous schema work and transfer preparation. Host settlement uses awake time from admission through incoming-owner destruction. Interrupted native or schema work can occupy a pump until the call returns.

| Build and capture | Native interval | Longest native call | Platform schema | Longest Platform pump | Host copy / adopt / validate | Host incoming retirement | Admission to settlement |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| x64 Release cold | 17.301 | 8.729 | 142.058 | 142.147 | 0.038 / 0.077 / 4.425 | 20.5 µs | 164.115 |
| x64 Release refresh | 8.188 | 0.977 | 140.803 | 140.890 | 0.034 / 0.064 / 4.401 | 31.1 µs | 157.734 |
| x64 Release reload | 15.488 | 6.860 | 144.918 | 145.016 | 0.035 / 0.074 / 4.391 | 25.3 µs | 165.129 |
| x64 Release live refresh | 9.363 | 1.079 | 151.965 | 152.066 | 0.046 / 0.066 / 4.490 | 14.0 µs | 166.281 |
| x64 Debug cold | 21.382 | 9.476 | 2553.384 | 2553.924 | 0.030 / 0.855 / 68.479 | 32.9 µs | 2645.368 |
| x64 Debug refresh | 10.847 | 1.062 | 2543.992 | 2544.491 | 0.044 / 0.779 / 64.557 | 41.7 µs | 2627.050 |
| x64 Debug live refresh | 11.910 | 0.935 | 2532.114 | 2532.618 | 0.039 / 0.793 / 64.826 | 37.3 µs | 2611.209 |

Release refresh without a window spent 2.848 ms preparing declarations, 59.471 ms authoring and adopting logical records, 78.280 ms baking, and 0.205 ms retiring schema staging. Historical Host backings took 17.9–31.2 µs each to retire in the three-capture Release run. Platform recorded 6,996,120 peak staged bytes and Host recorded 529,424 peak import bytes. Each complete block occupied 148,696 bytes.

The live window's maximum sampled response was **151.945 ms** over seven responses in Release and **2531.708 ms** over nine in Debug. Earlier live runs measured 143.616 ms and 2552.801 ms, respectively. The earlier window-independent Release samples that prompted the user decision spent 145.800–151.088 ms in schema work and 4.384–4.522 ms in Host validation. Both builds reproduced the stall after the instrumentation was split by phase.

**Win32 Debug native publication failed qualification on this desktop.** Two real attempts exceeded the five-second eligible deadline on their first capture. The second ran after build activity ended and spent 6.208 s in synchronous schema work, including 2.232 s in logical records and 3.861 s in baking. Host recorded a deadline failure, returned current as `not_ready` and released the producer through its receipt. The success-path runner exited 1 as expected for that observation. The failed runs are preserved in `windows-Win32-Debug/platform-report-1-8e6f53xf` and `windows-Win32-Debug/platform-report-1-9_z436o6` under the evidence root.

The targeted placement decision concerns Platform logical construction and baking and Host semantic validation. The next design review needs to account for these costs, the validated immutable handoff, and producer retirement during shutdown. Qualification should repeat the same three-display live session and the Win32 deadline case. The existing two-millisecond fairness target and five-second eligible deadline still apply.

## Desktop observations and retained evidence

The final cold report recorded 72 native calls, 73 possible CCD paths, three adapter rows, three sources, three displays and three active paths. Its six format-qualified catalogues held 1,580 mode rows. The report carried 25 native identities, 96 identity bytes and 40 query outcomes. Query provenance and the native keys identify what each adapter row represents.

An independent Windows Forms `Screen.AllScreens` check matched all three GDI source names, oriented rectangles and primary flags. The portrait display demonstrates why the separate observations matter.

| Source | GDI / Windows Forms desktop rectangle | CCD source-mode extent | CCD path rotation | GDI current refresh |
| --- | --- | --- | --- | ---: |
| DISPLAY1, primary | (0, 0), 3840 × 1600 | 3840 × 1600 | identity | 75 Hz |
| DISPLAY2 | (3840, −445), 1080 × 2560 | 2560 × 1080 | counterclockwise 90° | 60 Hz |
| DISPLAY3 | (−3840, −294), 3840 × 2160 | 3840 × 2160 | identity | 60 Hz |

WMI reported the NVIDIA GeForce RTX 4080 SUPER at integer 74 Hz and a Meta Virtual Monitor without a rate. The report preserves CCD/DXGI rational observations and GDI integer observations with their own provenance. The independent desktop comparison is reproducible with [check_report_desktop.ps1](../../tests/host_pump/check_report_desktop.ps1).

The local evidence root is `build/platform-report/`. The two lifecycle directories contain `cold.bsd`, `refresh.bsd`, `reload.bsd`, their reconstructed JSON and both historical byte copies. The live directories contain `window-refresh.bsd`, reconstructed JSON and the window event log. They are machine observations kept with the qualification run.

| Run | Directory under the evidence root |
| --- | --- |
| Release native lifecycle | `windows-x64-Release/platform-report-2-o3g0y_o4/` |
| Debug native lifecycle | `windows-x64-Debug/platform-report-2-ti2ng9om/` |
| Release live window | `final-live-release/platform-native-report-2-i0tu_bz0/` |
| Debug live window | `final-live-debug/platform-native-report-2-_fqhd9it/` |

Release cold and historical cold SHA-256 both equal `6f77e35e25b072fd9e5263f751bf6b2e6bb379a478db34324835fd9e589afa4d`. Release refresh and historical refresh both equal `b53006a7191ebf0fa7d26002c8feba498f40e12722a662c952b465803f763c7f`. The hashes survived the machine shutdown. All eight final acquired snapshots were reconstructed with GCC. The Win32 reader reconstructed the final x64 Release cold file byte-for-byte identically to GCC, SHA-256 `ff1752fd0f5e8de4000203317362463cfe88eb3951dafa15ca9df5b56daa1591` for the JSON. Both generators reproduced the maintained layout exactly, SHA-256 `e8d8bf2396a00e2aee7ebbaf3f0d6be2c7fe777e12c073fa7758db50619235c2`.

## Build and regression coverage

| Surface | Exercised result |
| --- | --- |
| Windows x64 Debug | Solution and affected fixture DLLs built. Ordinary `MorphicTests -t1` passed, including report, Host pump, input, window, schema and existing transport suites. Actual two-worker native capture, live-window refresh and historical reads passed. |
| Win32 Debug | Solution and affected fixtures built. Focused report had 1,172 passing checks and schema references had 4,127. One-worker injected Host capture, cancel, shutdown and requester replacement passed. The real native deadline failure is recorded above. |
| Windows x64 Release | Solution and affected fixtures built. Focused report had 1,172 passing checks and schema references had 4,127. Two-worker injected lifecycle, real lifecycle and live window passed. |
| Linux GCC Debug | Host, Platform, tests, schema inspector and affected fixture modules built. Ordinary `MorphicTests -t1` passed. The focused portable report run had 164 passing checks. Real backend returned `unsupported_backend` across activation, update and reload. |
| Authenticated Host lifecycle | Windows x64 Debug, Win32 Debug and Linux GCC Debug passed the one-worker injected cases. Executive and Platform independently acquired and released current. Host preserved earlier bytes across producer failure, semantic rejection and reload. Requester replacement completed across the accepted update. Unload and shutdown consumed the interruption receipt. |
| Existing Host / input behaviours | Windows x64 Debug and Linux GCC Debug passed two-worker `platform-shell`, `cleanup-credits`, `threaded-credits`, `modal-full` and `invalid-prefix`. Linux one-worker injected input `lifecycle` and `pressure` passed. |
| Integration | Solution/CMake policy checks passed. Nine source-extraction regressions passed, the input fixture matched 46 production entries, and the Visual Studio filter and line-ending checks passed. Linux exercised policy include-resolution symlinks. |

The Windows private SDK replay traverses the production CCD/GDI/DXGI state machine. It checks per-pump query counts, profile fallback, bounded count/fetch retries, final topology changes and reordered observations, clones and available inactive targets, invalid mode links, desktop image, unknown enumerants, rational refresh, ambiguous correlation, GDI field validity, zero modes, scoped fallback, denial, and global limit/deadline failures. The driver failure, buffer-growth, profile rejection and unstable-topology paths are injected observations. Native qualification observed the actual three-display configuration without changing it.

The portable capture fixture exercises busy ownership transfer, retry exhaustion, exact and backwards clock boundaries, external restriction, cancellation, and stale receipts. Host tests inject allocation failures into actual copy/adoption, check authenticated capture outcomes, receipt retention and zero residual control credit, and force a poisoned threaded POD reply after insertion. The recipient read that acquisition, its backing survived provider closure while the recipient was live, and Host retired it after terminal drain. The real-module runner separately covers stale/foreign outcome IDs, overlapping update and current reads through authenticated routes.

## Reproduction

Use `MSBuild MorphicEngine.sln /m /p:Configuration=Debug /p:Platform=x64`, substituting solution platform `x86` for Win32 Debug and configuration `Release` for x64 Release. The fixture projects take project platform `Win32` for the 32-bit build. Build `MorphicInputPlatform.vcxproj` and `MorphicPumpFixture.vcxproj` with each of `/p:FixtureRole=Executive`, `Provider` and `Replacement` for the pump fixture. The corresponding commands and solution-directory setting are in [the PowerShell runner](../../tests/host_pump/run_tests.ps1). Build `MorphicSchemaFixture.vcxproj` for independent layout/inspection. The Linux qualification build used these targets.

```text
cmake --build build/linux-identity --parallel 8 --target MorphicHost MorphicTests MorphicPlatform MorphicPumpExecutive MorphicPumpReplacement MorphicPumpProvider MorphicInputPlatform MorphicInputExecutive MorphicInputSecondary MorphicSchemaFixture
```

From the repository root, run the relevant binary with `-t1`, `--platform-report` or `--schema-references` and an output directory. The following commands reproduce the main runs.

```text
build/bin/x64/Debug/MorphicTests.exe -t1 --log-tag=platform-report-validation --output-directory=build/platform-report/windows-x64-Debug-unit
build/bin/Win32/Debug/MorphicTests.exe --schema-references --log-tag=platform-report-validation --output-directory=build/platform-report/windows-Win32-Debug-unit
build/bin/x64/Release/MorphicTests.exe --platform-report --log-tag=platform-report-validation --output-directory=build/platform-report/windows-x64-Release-unit
build/linux-identity/bin/MorphicTests -t1 --log-tag=platform-report-validation --output-directory=build/platform-report/linux-x64-Debug-unit
python tests/host_pump/run_tests.py --engine build/bin/x64/Release/MorphicEngine.exe --cases platform-report --host-workers 2 --output-directory build/platform-report/windows-x64-Release
python tests/host_pump/run_tests.py --engine build/bin/x64/Release/MorphicEngine.exe --cases platform-native-report --native --output-directory build/platform-report/final-live-release
python tests/host_pump/run_tests.py --engine build/bin/x64/Debug/MorphicEngine.exe --cases platform-report-injected platform-report-cancel platform-report-shutdown platform-report-departure --host-workers 1 --output-directory build/platform-report/windows-x64-Debug
python3 tests/host_pump/run_tests.py --engine build/linux-identity/bin/MorphicEngine --cases platform-report platform-report-injected platform-report-cancel platform-report-shutdown platform-report-departure --host-workers 1 --output-directory build/platform-report/linux-x64-Debug
python3 tests/host_pump/run_tests.py --engine build/linux-identity/bin/MorphicEngine --cases platform-report-injected platform-shell cleanup-credits threaded-credits modal-full invalid-seal --host-workers 2 --output-directory build/platform-report/linux-x64-Debug
python3 tests/input_host/run_tests.py --engine build/linux-identity/bin/MorphicEngine --output-directory build/platform-report/input-linux --host-workers 1 --case pressure
build/linux-identity/bin/MorphicSchemaFixture platform-layout build/platform-report/final-layout-gcc.inl
build/linux-identity/bin/MorphicSchemaFixture inspect-platform <capture.bsd> <capture.json>
pwsh -File tests/host_pump/check_report_desktop.ps1 -ReportJson <capture.json>
```

The offline inspector uses the shared schema export and strict JSON writer. Reconstructing all 1,580 mode rows requires an increased offline work budget of 67,108,864 credits. Production capture and publication enforce the version-1 effective limits recorded in each report.
