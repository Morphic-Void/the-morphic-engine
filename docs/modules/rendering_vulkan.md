# Rendering and Vulkan implementation

This describes Stage 1 through compute/readback and the
[completed consolidation](../backlog/rendering_consolidation.md#completed-work) of those
workloads. The [shader-system roadmap](../backlog/shader_system_stages.md)
covers the broader system still to be designed.

## Implemented scope

Rendering supports an explicit Vulkan capability audit, a persisted comparison
baseline, device and surface setup, two fixed pipeline recipes, triangle
presentation and deterministic compute with CPU readback. These are bounded
workloads, not a general resource-binding or PSO-library API. Ordinary module
startup does not create a Vulkan device or execute either workload.

| Area | Current behaviour |
| --- | --- |
| Discovery | First-use loader/instance setup; bounded Vulkan queries combined with an independently acquired Platform report in an owned schema result. |
| Baseline | Load, validate, compare, explicitly adopt and save the combined audit. Adoption changes only the reference for future comparisons. |
| Device and window | Explicit selection/ensure/retirement, protected native access, coherent Platform window/surface observations and serviced loss/close. |
| Prepared pipelines | Fixed vertex/fragment triangle or compute-u32 recipe; two total records shared by both kinds. |
| Graphics | Swapchain, command submission, graphics and presentation completion, finite-budget or explicitly stopped triangle session. |
| Compute | One dispatch writes 256 unsigned 32-bit values; independently owned CPU readback verifies every value. |

## Workers and ownership

The Rendering module has a coordinator and two required serviced siblings,
`RenderPrep` and `Rendering`. Readiness follows their exact sibling connection.
The connection uses Host's authenticated same-module structural POD mode. Each
worker owns its mutable state on its serial callback lane; batch jobs retain their
inputs and completion receiver until actual completion.

| Owner | Duties |
| --- | --- |
| RenderPrep | Shader/resource requests, compilation and reflection, typed discovery, reports and baseline, private pipeline candidates, compute allocation, host cache maintenance and readback. |
| Rendering | Instance, device, surface, queues, installed pipelines, command and descriptor state, graphics and compute submission, GPU and presentation completion. |
| Platform | Native window and display facts, provider/window identities, coherent observation and native backing lifetime. |
| Host | Generic module/child lifecycle, exact endpoints and transports, assets/files/schema services and independent acquisition/backing retirement. |

Device, instance, endpoint, resource, operation and grant identities are correlated
exactly. A pointer, copied status, creation-time role label or a replaced endpoint
is not authority to use a live object. Published descriptors and their backing
remain immutable until their exact conversation settles.

`RequestsClosed` closes new application work while results, returns, cancellation
and cleanup remain serviceable. Busy output has not transferred custody and is
retained for retry. A published message whose wake fails has transferred custody;
it is not retransmitted as a fresh request. Both workers prepare before ordinary
stop, and actual connection retirement ends peer reads. CPU quiescence or join
alone does not prove GPU completion or permit native-parent destruction.

The [Vulkan loader](../../rendering/runtime/vulkan/vulkan_loader.cpp) uses
Foundation's native library operations behind `SLoader`. The
[instance owner](../../rendering/runtime/vulkan/vulkan_owner.cpp) holds candidate
and active instances in separate `TInstance` owners. Promotion moves the owner,
keeping the instance address stable for callbacks. Retirement must succeed
before reset. If unloading fails, the worker can retry retirement without
repeating native creation or destroying the instance twice.

The current generic contracts are documented in
[module lifecycle](asynchronous_module_lifecycle.md),
[direct POD connections](direct_pod_connections.md),
[asset services](../assets/asynchronous_asset_services.md),
[Host schema processing](../schema/host-schema-processing.md) and
[Platform reports](platform_report.md).

## Audit and baseline

The baseline is one schema data block (`.bsd`), normally at
`state:/rendering_device_display_audit.bsd`. `CBaseline::configure` accepts a logical
path override before first use. Operate with one writer per path; Host does not
provide a global baseline-writer lock. Loading uses a fresh bounded backing-file
read. Unread or unresolved disk state inhibits saving. Known rejected bytes may
be replaced only after retaining bounded rejection evidence (up to 64 KiB, with
original size/truncation recorded); failure to retain it leaves the state unresolved.

Saving uses Host's replacement protocol for the exact adopted revision, protecting
the existing file through ordinary failed replacement. An ambiguous save outcome
remains explicitly unknown. A failed or unconfirmed save cannot turn adopted
in-memory state into confirmed saved state. The current interfaces and operation
states are in [vulkan_baseline.hpp](../../rendering/runtime/vulkan/baseline/vulkan_baseline.hpp) and
[vulkan_baseline.cpp](../../rendering/runtime/vulkan/baseline/vulkan_baseline.cpp).

The loader and instance are acquired on explicit first use. A Core request
can reuse a presentation instance. The audit records that instance's profile
and enabled names. [LP08 admission](linux_x11_vulkan_surfaces.md#windowless-audit-and-replay)
checks the captured Win32 or XCB dependencies on either OS. Surface support
stays with the live device operation. Audit queries are
bounded and reject malformed, unsupported or over-limit data. Vulkan facts and
Platform observations retain their own provenance; audit-local indices do not
establish live display/window associations. The combined schema owns its result
after source acquisitions are returned.

A current read can return the prior successful Platform capture with status
from a later attempt. A refresh grant must identify the successful completed
capture. [RenderPrep](../../rendering/runtime/vulkan/audit/vulkan_audit_capture.cpp)
checks the exact provider, revision and identity, validates the standalone
report and computes adapter associations under that acquisition. It takes an
aligned byte snapshot, clears the borrowed views and settles both release and
route closure before binding its own copy. Failure during this preparation
clears the Platform identity, revision and associations. The same Vulkan
capture can proceed with failed Platform status.

Host processes one owned Vulkan document with `existing`. For a combined
audit its result is a private fragment. RenderPrep binds it under acquisition
and synchronously [repacks both complete blocks](../schema/text-and-spans.md)
in a dedicated turn. This can delay other Prep work and cancellation until
the next turn. Both input views and the snapshot retire before Host release
and disposal. RenderPrep then independently binds and validates the combined
block, clears the view and transfers local ownership to the caller. Vulkan-only
capture validates and copies the acquired Host result directly. Authored
payloads start zeroed. Repacking preserves internal padding and relocates
declared references. Inspection exports logical values independently.

A separate current copy must succeed before installing the report, provenance,
generation, facts and device map together. Composition, admission or publication
failure and cancellation preserve the prior report. Native access retirement
can still invalidate its device handles. [Capture results](../../rendering/runtime/vulkan/audit/vulkan_audit_capture.hpp)
keep Platform preparation and local failure stages and diagnostics separate
from Host schema status. A successful Host result alone cannot publish a report.

[Audit collection descriptions](../../rendering/runtime/vulkan/audit/vulkan_audit_report.hpp)
pair the twelve record types with their logical names. The author, span checks
and final inventory use the same pairs. Baseline comparison explicitly binds
its device and Platform tables to the descriptions it needs. A new collection
still needs an author, ownership and count rules, a coverage check and an
independent test expectation. A new field still needs a declaration, projection,
validation and baseline classification.

The [positional writer](../../rendering/runtime/vulkan/audit/vulkan_audit_report.cpp) explicitly
maps Query kind, status and path to schema labels. The header uses the same status
mapping for Platform. Unsupported values fail authoring, including zero kind or
status. Path zero means `none`. The [controlled tests](../../tests/vulkan_audit/audit_cases.cpp)
check exported labels and seven distinct Bounds values by name, since exchanging
two valid limits can still pass semantic admission.

[Audit admission](../../rendering/runtime/vulkan/audit/vulkan_audit_report.cpp) first checks
declarations, provenance and any Platform section. It bounds the header ranges
and validates the recorded limits before reading device ordinals and their seven
ranges. Properties and features have one row per device. Queue, heap, memory
type and format ranges must cover consecutive rows. A fixed array for up to
64 devices retains the checked row views, physical API versions and extension
slices across the extension scan. The scan verifies owner order and counts,
including the instance prefix. Each device slice must then agree with its owner.
Admission recomputes associations from device identities and validated Platform
evidence, then verifies the exact collection inventory. It bounds the association
check by the device and adapter limits. Resource exhaustion leaves historical
input unresolved.

### Device correlation

The [properties query](../../rendering/runtime/vulkan/audit/vulkan_audit_query.cpp)
records LUID validity and extends the properties chain for advertised
`VK_EXT_physical_device_drm` and `VK_EXT_pci_bus_info`. The version-1 device
row records which queries applied, the separate primary and render presence
flags and numbers, and the PCI domain, bus, device and function. Undefined
inactive values are cleared before authoring. Admission checks the extension
inventory, query path, flags, ranges and inactive storage before using them.

Use the [Platform identity permissions](linux_x11_display_reporting.md#identity-and-audit)
within the captured system context. A current read during an update or
after a failed attempt can still supply useful desktop facts. It cannot
establish a new device match. Replay checks the recorded provider state
and recomputes each association without querying the reader's hardware.

| Result | Required evidence |
|---|---|
| Matched | One consistent adapter, unique across the devices, with enough inventory to rule out competing claims |
| Ambiguous | Conflicting evidence or multiple candidates for the device or adapter |
| Absent | Sufficient comparable inventory with no match |
| Unavailable | No comparable identity, inadequate coverage, stale context or no Platform section |

An empty adapter span has no collection entry. Its successful enumeration
can still establish absence for a device with comparable evidence. Treating
every missing entry as unavailable made an unchanged Windows baseline
unresolved and forced an unnecessary save. The ownership regression keeps
the original saved-equivalence assertion. Both profiles now exercise empty,
failed and stale observations as well as incompatible device evidence.

Only a match carries an adapter link. System addresses can change between
captures. The [baseline comparison](#baseline-adoption) treats them as
observations and checks persistent identity separately. An association
neither selects a device nor establishes surface support.

### Capture limits and storage

One combined request uses at most twelve separately bounded operations.

| Stage | Operations | Large simultaneous owners |
| --- | --- | --- |
| Protected source | Attach, bind, snapshot copy | Provider bytes, binding and validation scratch, then snapshot |
| Preparation and Host | Adopt snapshot, bind, process Vulkan | Snapshot and binding, authored Vulkan tree transferred to Host, Host staging and fragment |
| Composition | Attach fragment, bind, repack | Snapshot, fragment, both bindings, repack scratch and independent output |
| Admission and publication | Bind result, validate, copy current | Local result and validation scratch, then caller block and prepared current copy |

Each operation retains the [Foundation limits](../../foundation/schema/data_operation.hpp),
including 4,194,304 work credits, 64 MiB inspected and 64 MiB owned, and a
16 MiB result ceiling. The twelve credit ceilings sum to 50,331,648.
A failed snapshot bind followed by Vulkan-only capture uses at most eleven
operations, including the direct caller copy. At composition the two input
blocks and output can total 48 MiB. The previous current report, retained
facts, canonical declarations and any provider replacement can also be live.
Operation storage includes scratch and can overlap these blocks. The limits
do not specify a single process memory ceiling.

[Query completion](../../rendering/runtime/vulkan/audit/vulkan_audit_query.cpp)
releases temporary extension and queue inventories. Selection can still use
the captured facts and physical device handles. The
[baseline comparison](../../rendering/runtime/vulkan/baseline/vulkan_baseline_compare.cpp)
charges its private state to the operation budget. It keeps the first capture's
ordering work so that initial and later comparisons enforce the same limits.

These sums bound the separate meters. They do not measure elapsed time or
all CPU work. Container checks charge the input size and meter scratch.
There is one [standalone traversal](../../framework/platform/report_validation.cpp)
in batches, one association pass over up to 64 devices and the validated
adapter identities, and one Vulkan authoring pass bounded by the
[query limits](../../rendering/runtime/vulkan/audit/vulkan_audit_query.hpp). Final admission
checks both sections and recomputes the matches. Busy delivery retains the
same envelope or cleanup obligation. A terminal refusal can require another
release, close or disposal request. Retries cannot repeat capture, authoring,
baking, repacking or admission. Cleanup depends on continued service and can
outlast cancellation.

### Baseline adoption

LP05 separates four decisions. Framework first admits the recorded layout
and evidence. Platform supplies the profile's field masks and
[query qualifications](../../framework/platform/report_validation.cpp).
Rendering compares supported observations individually, then applies
[baseline policy](../../rendering/runtime/vulkan/baseline/vulkan_baseline_report.cpp).
A valid report may still be unsuitable for adoption. Missing required facts,
a reduced discovery profile and failed enumerations matter independently of
the global coverage flag. The recognised Windows DXGI limitation and rooted
whole-backend unsupported result retain their earlier outcomes on replay.

Historical matching requires permitted, persistent evidence of the same
kind or a unique, consistent association to a Vulkan device UUID. Check all
comparable evidence for conflicts. When the displays have no persistent keys,
compare unordered observations with multiplicity. A lost transform or output
property changes coverage while an independently observed change in desktop
geometry remains visible. Compare each complete mode list with its preferred
and active membership resolved to values. A failed list leaves absence
unproved. Logical monitor membership without endpoint identity establishes
member and active counts only. Labels and capture-local numbers cannot
establish a historical correspondence.

Baseline load and candidate validation use two stable report slots. Compare
against the adopted slot and swap roles on adoption. This keeps each bound
view with its backing. A cancelled, unusable or incomplete comparison can
leave the previous baseline in place. Known differences and uncertainty remain
observable. Neither comparison nor adoption changes operational eligibility.
Apply consequential device changes separately by coordinated transition.

## Device and surface authority

The backend requires Vulkan 1.1 or later. Headless device creation enables no
optional core features or device extensions for these recipes. Presentation adds
the swapchain extension and the selected complete KHR/EXT maintenance branch and
feature; the instance profile supplies the matching surface dependencies. This
minimal enablement is separate from the compiler's richer descriptive metadata.

Setup and explicit reselection use typed Vulkan discovery. Prep supplies the
selection and physical-device map with the control request and protects its
backing until the result or exact link retirement. A current selector can also
name a pinned audit publication. Automatic pipeline preparation reuses matching
typed facts. No report construction or Host schema processing is required.
Reuse checks the effective API, actually enabled native features/extensions and
membership of every required family in the immutable set of created queues.
Each created family has queue index zero. A physically advertised capability is
not an enabled capability, and a queue from another eligible family cannot replace
the freshly selected family merely because it could perform that role.

`SDeviceAccess.enabled` and device-result enablement describe immutable creation
provenance. Historical purpose bits and role assignments do not restrict later
compatible use. Current request-role mapping remains private. Reuse preserves
device/generation/grant identities and descriptor bytes; genuine insufficiency
requires explicit transition rather than silently recreating the device.

[Actual surface queries](linux_x11_vulkan_surfaces.md#actual-surface-queries)
check every queue family before asking for capabilities, formats or modes.
A driver-supplied undefined format is invalid. Selection, recheck and session
refresh require the exact supported format and colour-space pair.

A healthy device survives ordinary window closure and surface retirement,
including a device created solely for presentation. Window recreation requires
fresh surface evidence. Device loss, committed replacement, instance teardown
and shutdown close affected work. Rendering drains execution and presentation,
waits for Prep to finish jobs and release the context, then retires the device.
Replacement publishes a new generation only after retirement.

Presentation installation/start requires a coherent successful read of the
currently ready window session and matching provider/window/surface/observation
facts. The observation in a surface binding is Platform's 64-bit
`presentation_revision`. Rendering requests presentation notifications and
also receives readiness, close and failure signals. Window moves, focus and
DPI alone leave this revision unchanged. A capability change can invalidate
the binding at constant client size. A ready minimized window keeps its borrow. Read retry,
stale creation provenance and cached status cannot authorize a new install.
Surface loss closes affected admission and services retirement; later setup is
explicit and obtains fresh identities.

On Linux the [XCB surface owner](linux_x11_vulkan_surfaces.md#surface-lifetime-and-recreation)
verifies the client on its own connection and keeps it through surface
destruction. Disconnect precedes borrow quiescence. Confirmed loss retires
the session. Explicit setup obtains a fresh identity and rechecks the device.

Window availability is a separate Host-routed Platform contract from the Platform
report. Rendering is the window creator and ordinary close controller; Platform
owns the native window. Either startup order and a `no_window` observation are
valid. A persistent availability observer/controller can survive local surface
retirement without reserving input or retaining native window backing. Independent
input ownership may keep a closing native window alive after Rendering's local
cleanup. The acceptance fixture exercises these relationships; it is not a
production Executive application loop. See [window.hpp](../../framework/platform/window.hpp),
[window_state.hpp](../../framework/platform/window_state.hpp) and
[window_availability.cpp](../../platform/runtime/window_availability.cpp).

## Shader artifacts and prepared pipelines

RenderPrep establishes [DXC availability](shader_compilation_design.md#initial-implementation)
at startup. If DXC is unavailable, pipeline preparation reports
`compilation_failed` with `compiler_unavailable` in the stage report.
Other RenderPrep work can continue. Retrying compiler startup requires a restart.

The compiler retains its full original SPIR-V and reflection. Rendering derives a
separate native-runtime copy for the fixed recipes. This bounded transform removes
only validated GOOGLE semantic/UserType string decorations and now-unneeded
extension declarations. It checks instruction/string bounds and residual uses,
rejects counter-buffer/unsupported uses, preserves the header and every retained
word in order, and publishes no partial result. It is not a generic SPIR-V repair
or proof of Vulkan validity. Remaining requirements must match the actual device.

Original and runtime modules are reflected independently. Physical checks traverse
schema facts and raw SPIR-V, including stage/interface/resource/descriptor/layout,
access and local-size facts. Only descriptive metadata may differ. Original rich
reflection remains intact; hashes and exact removal accounting are retained.

For the restricted physical storage-buffer shape with one runtime-array member,
truly absent UserType metadata yields no `rendering.buffer.interpretation` key.
It does not imply structured or raw source semantics. The fallback requires a
conservative module-wide proof of absence; an INVALID library enum alone is
insufficient. Unsupported-present, malformed and wrong-target metadata cannot use
that fallback. Rich supported raw/structured labels and physical offset, stride,
qualifier and descriptor checks remain in force. See the
[reflection contract](shader_reflection_design.md#resources-structures-and-buffer-layouts).

There are two total prepared-resource records across both pipeline kinds and one
preparation operation. Replacement may retain the old accepted record while the
new candidate completes. Failure does not destroy an otherwise valid prior
record. A slot is reusable only after its own publication, use and retirement
obligations settle.

[Pipeline preparation](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_prep.cpp)
keeps its stage in a `TInstance` while a queued job can borrow it. Prep consumes
the terminal batch response before releasing that storage. To cancel pending
preparation, use its correlation. Cancellation is refused once finishing has
begun. Withdrawal by resource identity requires an accepted record, even if
status already exposes the candidate's identity.

The device access grant publishes a stable context for Prep and its jobs.
It can span multiple candidates, withdrawals and operations. Rendering alone
uses the queues. Prep marks child obligations before it can dispatch work.
That indicator protects the parent if the link is lost. Clearing it requires
actual cleanup, including the last compute buffer. An explicit return can wait
for a held call or job. The batch receiver outlives late publishers.
During shutdown, a pipeline awaiting device setup consumes the terminal
outcome before Prep discards unclaimed device results.

Prep owns a candidate through creation and any rejection. Rendering copies
the finished descriptor and takes responsibility for destruction when it
publishes acceptance, including a failed wake after publication. A busy reply
leaves custody unchanged. Replacement closes the old installed bundle only
on successful acceptance. Rendering destroys the bundle after the last local
reader releases it and sends a single retirement notice. Prep can then reuse
the slot. Lost completion or cleanup evidence retains affected backing.

If cancellation crosses a published acceptance, the terminal result can report
both `cancelled` and `accepted`. The accepted pipeline closes for retirement.
The previous pipeline of the same kind is not restored.

## Workload admission and lifetime

One device-owned reservation excludes concurrent sessions and compute,
including paused graphics and compute before submission. Starts use an
installed recipe and its device generation. They do not initiate discovery or
capture. An incompatible request requires explicit setup or preparation.
Graphics checks the live binding, configuration and presentation support on
created queue families. A changed format can require a new recipe. Window or
surface loss still closes affected presentation.

Dispatch tables are resolved lazily per workload and reused on the same
device generation and profile. Short recording commands run together.
Cancellation, submission, external waits and retirement remain distinct steps.
## Triangle session

The fixed recipe uses a procedural triangle, vertex/fragment stages with a
consumed floating-point inter-stage value, one colour attachment, one sample,
no application descriptors or vertex buffers, and no depth or blending. Dynamic
viewport/scissor permits extent changes without changing the intrinsic recipe.
A missing compatible prepared pipeline yields `needs_prepare`; there is no
implicit recompile or device transition.

The session uses FIFO presentation, at most one graphics submission in flight and
a separate presentation fence per swapchain image. It owns the swapchain,
image-view, framebuffer, command and synchronization children.
Graphics fence completion and maintenance presentation completion are separate
obligations. Frame budget counts accepted presents (success or suboptimal), not
displayed/scanout frames. Reaching the budget still drains every outstanding use.
Normal stop destroys session children/pins while retaining healthy parent objects
and the accepted pipeline.

A window must have a confirmed, shown, nonzero client to admit new work.
Minimization can preserve the previous dimensions. A surface with zero extent
also suspends admission. Graphics and every pending per-image
presentation proof continue to be serviced during pause, observation retry and
surface query. Refresh drains an already acquired image before waiting for new
surface facts. A change of graphics or presentation family also drains and
rebuilds the native session, even at the same pixel extent. Acquisition, failed
submission, present enqueue and device loss each have distinct cleanup duties.
A timeout cannot prove completion.

Pending native work uses finite remaining-delay wakes, normally a one-millisecond
poll interval. A five-second lack of actual progress is diagnostic only. Bounded
steps check the supplied callback deadline; a nonpreemptible native call can
exceed it and is logged once. Poll activity alone does not reset the progress
clock. Paused work with no native duties can wait for durable notification.

## Compute and readback

The sole recipe writes `3 * i + 7` for all 256 `uint32` elements (7 through 772),
using local size `(64,1,1)` and dispatch `(4,1,1)`. One storage-buffer descriptor
has set 0, binding 0, count 1, offset 0, stride 4 and range 1,024 bytes. It is a
fixed physical binding, not general structure correspondence.

Prep creates a fresh buffer/allocation for every operation. It queries actual
requirements and dedicated-allocation requirements/preferences, selects a valid
HOST_VISIBLE type (coherent preferred, then lowest suitable index), checks size
representability, and maps the whole allocation. Every element is initialized
to `0xFFFFFFFF`. Noncoherent memory uses whole-allocation flush/invalidate ranges.
The mapped pointer never crosses to Rendering.

Rendering creates its descriptor/command/fence children, records host-write to
compute-write and compute-write to host-read dependencies, and submits once on
the selected created compute queue. There are no timeline semaphores, sync2 or
cross-queue ownership transfers in this recipe. Fence-status success establishes
the dependency before execution handback. Rendering destroys execution children;
Prep then invalidates as required, copies and verifies all values, unmaps,
destroys the buffer and frees memory before releasing its remaining native pin.
Thus execution handback alone cannot authorize device/instance destruction.

The Prep operation phase protects the allocation until cleanup, independently
of pipeline retirement. Reading a retained failure report leaves the buffer
and its device protected, including failures before publication. Cancellation before submission produces no successful
readback. Safely completed submitted work can
still be copied/verified while the outcome remains cancelled, with mismatch facts
reported separately. Late cancellation during local cleanup is reflected in the
terminal outcome. Native failure and cleanup failure retain their own diagnostics.
Unproved completion or device loss is never reported as successful values.

Remote terminals validate exact correlated identities, outcome/counter/failure
invariants and cleanup facts before state advances. A local copied result and its
remote backing return settle independently. During preparation, already copied or
late-arriving local results are discarded internally without waiting for the
application to call `take_result`; exact busy returns and native duties continue.
The explicit RunTests fixture also ends its local wait on closure without
inventing successful cleanup.

## Source map

The worker lanes and shared resource requests live in [rendering/runtime](../../rendering/runtime/).
Its [shader](../../rendering/runtime/shader/) and [texture](../../rendering/runtime/texture/)
directories hold the private implementations. The corresponding contracts remain
in [rendering/shader](../../rendering/shader/) and [rendering/texture](../../rendering/texture/).

The [Vulkan backend](../../rendering/runtime/vulkan/) keeps instance setup, loader
access and the shared peer protocol at its root. Each subdirectory groups code
by responsibility, so the RenderPrep and Rendering sides of a pipeline handoff
both live in [pipeline](../../rendering/runtime/vulkan/pipeline/).

Paths below are relative to the repository root. The headers are the authority
for current message layouts, constants and checked versions.

| Responsibility | Entry points |
| --- | --- |
| Coordinator and worker lanes | [rendering_coordinator.cpp](../../rendering/runtime/rendering_coordinator.cpp), [render_prep.cpp](../../rendering/runtime/render_prep.cpp), [rendering_execution.cpp](../../rendering/runtime/rendering_execution.cpp) |
| Peer protocol and local service order | [vulkan_peer.hpp](../../rendering/runtime/vulkan/vulkan_peer.hpp), [vulkan_messages.hpp](../../rendering/runtime/vulkan/vulkan_messages.hpp), [vulkan_prep.cpp](../../rendering/runtime/vulkan/vulkan_prep.cpp), [vulkan_owner.cpp](../../rendering/runtime/vulkan/vulkan_owner.cpp) |
| Explicit RenderPrep qualification | [vulkan_qualification.hpp](../../rendering/runtime/vulkan/vulkan_qualification.hpp), [vulkan_qualification.cpp](../../rendering/runtime/vulkan/vulkan_qualification.cpp) |
| Instance, audit and selection | [vulkan_instance.cpp](../../rendering/runtime/vulkan/vulkan_instance.cpp), [vulkan_audit_capture.cpp](../../rendering/runtime/vulkan/audit/vulkan_audit_capture.cpp), [vulkan_selection_peer.cpp](../../rendering/runtime/vulkan/device/vulkan_selection_peer.cpp), [vulkan_audit_selection.hpp](../../rendering/runtime/vulkan/device/vulkan_audit_selection.hpp) |
| Baseline and comparison | [vulkan_baseline.cpp](../../rendering/runtime/vulkan/baseline/vulkan_baseline.cpp), [vulkan_baseline_compare.cpp](../../rendering/runtime/vulkan/baseline/vulkan_baseline_compare.cpp) |
| Device, window and grants | [vulkan_device.cpp](../../rendering/runtime/vulkan/device/vulkan_device.cpp), [vulkan_device_owner.cpp](../../rendering/runtime/vulkan/device/vulkan_device_owner.cpp), [vulkan_device_prep.cpp](../../rendering/runtime/vulkan/device/vulkan_device_prep.cpp), [vulkan_window.cpp](../../rendering/runtime/vulkan/device/vulkan_window.cpp) |
| Artifacts and native pipelines | [vulkan_pipeline_artifact.cpp](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_artifact.cpp), [vulkan_pipeline_native.cpp](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_native.cpp), [vulkan_pipeline_peer.hpp](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_peer.hpp), [shader_reflection.cpp](../../rendering/runtime/shader/shader_reflection.cpp) |
| Pipeline custody and retirement | [vulkan_pipeline_prep.cpp](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_prep.cpp), [vulkan_pipeline_consumer.cpp](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_consumer.cpp) |
| Graphics session | [vulkan_session.hpp](../../rendering/runtime/vulkan/session/vulkan_session.hpp), [vulkan_session_owner.cpp](../../rendering/runtime/vulkan/session/vulkan_session_owner.cpp), [vulkan_session_prep.cpp](../../rendering/runtime/vulkan/session/vulkan_session_prep.cpp), [vulkan_session_native.cpp](../../rendering/runtime/vulkan/session/vulkan_session_native.cpp) |
| Compute and host readback | [vulkan_compute.hpp](../../rendering/runtime/vulkan/compute/vulkan_compute.hpp), [vulkan_compute_owner.cpp](../../rendering/runtime/vulkan/compute/vulkan_compute_owner.cpp), [vulkan_compute_prep.cpp](../../rendering/runtime/vulkan/compute/vulkan_compute_prep.cpp), [vulkan_compute_native.cpp](../../rendering/runtime/vulkan/compute/vulkan_compute_native.cpp), [vulkan_compute_buffer.cpp](../../rendering/runtime/vulkan/compute/vulkan_compute_buffer.cpp) |

## Validation entry points and limits

[Building and testing](../project/building_and_testing.md) describes the build
configurations. [tests/vulkan_audit/run_tests.py](../../tests/vulkan_audit/run_tests.py)
is the bounded runner; `--help` lists controlled/native suites, exact binary/host,
selection, validation, worker and output options. Use current regenerated source
bundles from [the `pipeline-fixtures` generator](../../tests/vulkan_audit/pipeline_artifact.cpp)
where required. ShaderReflection, pipeline-artifact, compute-controlled and worker
fixtures exercise separate contracts; a runner's requested validation setting is
not proof that a layer or synchronization validation was active.

RenderPrep checks the Vulkan selectors only for an explicit Rendering
`RunTests` request. Its embedded `CPrepQualification` owns scenario progress,
test replies and evidence files. The peer still schedules the real operations.
It lets the fixture inspect the Platform source before audit progress can
release it. A shutdown scenario can finish its reply while holding an audit
or baseline operation. Closing the peer releases those holds and delivers
any delayed save reply before baseline progress resumes.

The explicit RunTests selections include `MORPHIC_VULKAN_PIPELINE_TEST=triangle`
and `MORPHIC_VULKAN_COMPUTE_TEST=compute-u32`. Both are fixture controls.
The native compute runner checks two fresh
operations on a retained pipeline, every owned value, cleanup and actual joins.
The session runner separately checks accepted presents, both completion duties
and cleanup. A live sighting establishes visibility during the observed
interval. Presentation accounting requires separate completion evidence.

### LP09 Linux hardware qualification

See the [RX 7600 qualification record](linux_x11_vulkan_rendering.md#implementation-and-qualification)
for Linux worker processes, validation settings, both hardware workloads
and recovery. The Linux [presentation runner](../../tests/vulkan_audit/run_tests.py)
requires native and desktop opt-ins. It selects `triangle-present` for
the strict 600-present baseline, `triangle-changes` for window changes
and `triangle-reopen` or `triangle-transition` for the two recovery runs.
These fixture selections leave ordinary startup unchanged.

### LP08 XCB surface qualification

The [device and close fixtures](linux_x11_vulkan_surfaces.md#native-device-and-close-fixtures)
record the supported families, exact format and configuration, maintenance
path and actual grant use across retirement. The RX 7600 passed explicit
recreation with required validation. The [integrated Host runs](linux_x11_vulkan_surfaces.md#integrated-qualification)
covered ordered input and window replacement during a native report refresh
on Xephyr. See [LP09](#lp09-linux-hardware-qualification) for live swapchain work.

### LP05 Core audit · 18 December 2026

The desktop runner requires a successful current read and refresh on both
operating systems. It compares the Platform section with its source under
acquisition, checks the two increasing revisions and captures, then requests
a standalone audit. For a Linux Core run set `bin` to the absolute executable
directory and `out` to a fresh output directory. Use an authorised X11
desktop for the first command.

```sh
python3 -B tests/audio/run_headless.py python3 -B tests/vulkan_audit/run_tests.py \
  --host "$bin/MorphicEngine" --suite audit-native --allow-linux-native \
  --profile core --validation required --output-directory "$out/desktop"
env -u DISPLAY python3 -B tests/audio/run_headless.py python3 -B tests/vulkan_audit/run_tests.py \
  --host "$bin/MorphicEngine" --suite audit-native --allow-linux-native \
  --profile core --validation required --standalone-only --output-directory "$out/headless"
```

GCC Debug passed both runs with Khronos validation, zero diagnostic errors
and balanced acquisitions. A separate reader admitted all four acquired
blocks. The generic schema export agreed with production inspection. The
two combined blocks matched the [Platform observations](platform_report_validation.md#lp05-hardware-identity--18-december-2026)
and a separate `vulkaninfo` read. RADV reported DRM primary 226:1, render
226:128, PCI 0000:23:00.0 and no valid LUID. Both observations matched
adapter 1 on the RX 7600. The software device had no comparable identity.
Both devices had unavailable associations in each standalone audit.

The controlled runner exercised combined RandR and Windows reports,
lost coverage, LUID, individual DRM nodes, PCI-only evidence and conflicting
claims. Review caught a mixed claim that could leave another device falsely
matched. Tests now reverse the device order, split the claim across two
adapters, preserve an unaffected match and reject forged replay. Partial
inventories preserve conflicts and withhold definitive matches and absences.
Authoring also checks allocation of empty collections before pruning.
The inventories checked 216 native members and 575 baseline fields, rejecting
eight and ten deliberate mismatches respectively. Both earlier native version-1
audit blocks bound generically and passed their original reader. The revised
reader rejected both at admission.

The [native baseline runner](../../tests/vulkan_audit/baseline_native.py)
also supports Linux Core with `--allow-linux-native`. Run it through the
same audio harness with `--host "$bin/MorphicEngine" --profile core
--validation required --output-directory "$out/restart"`. The isolated
Host first saved a combined audit and then restarted. The second process
inspected the historical report before loading Vulkan. The 121,812 restored
bytes matched the first save exactly, with SHA-256
`fdfb5577ce9e4a5ab8f9b96a6c4ed0cdc3a38aa3d852375b5397943e66a88b68`.
An independent reader admitted the first save, restored block and refreshed
save. The normal state path remained untouched.

After the empty-inventory correction the full GCC Release
`audit-controlled` run passed 151 cases with 144,332 assertions and both
inventory checks. Clang Release replayed the seven pairs of 1,025-mode
reports from GCC with 161 further assertions. The rebuilt GCC Debug engine
also passed the desktop sequence with two effective workers, including one
dedicated conditioning worker. The independent reader verified both matches
and the standalone result. The controlled association
fixtures use fixed observation times. Each CI job prints the SHA-256 of
the exact combined bytes it admitted. GCC and Clang in Debug and Release
agreed on both values.

| Controlled profile | Combined block SHA-256 |
|---|---|
| RandR | `4609d681078e43431cfc754451bda57bdec7647069438c91cf5900c7eccd134b` |
| Windows | `9ffb217419493bbace121ffb4f6bdc9e9610cbd358c7b427f69354fb949bdd93` |

### Consolidation evidence on 12 December 2026

The x64 Release controlled cases exercised baseline changes during active
work, explicit transitions, close and surface loss, replacement and rejection,
late batch completion, cancellation, failed wakes and deliberate retention
after unproved completion. An explicit transition with a held present exposed a
race in the reported closure reason. Moving replacement handling to the acceptance
point restored `closing` in `session-window-37` on both x64 and Win32 Release.
The one-Host-worker Platform runs covered refresh,
cancellation, shutdown and preparation under output pressure.

For a 790-mode refresh with 66 native calls and an 83,712-byte report, the
longest Platform turn was 1.277 ms before the scheduling change and 1.266 ms
afterwards. Native capture took 5.408 and 5.210 ms respectively. The later
schema round trip took 89.668 ms. A separate live refresh recorded 2,803
window replies with a maximum sampled response of 1.262 ms. These are single
observations. They neither isolate the cost of copying nor bound native calls.

On Windows x64 Release, native audit, explicit device transition, pipeline
creation and two verified compute readbacks passed with diagnostics off.
The initial required-validation runs failed because the Vulkan loader
could not open a registered Epic Online Services overlay manifest. After the
stale 32-bit and 64-bit registrations were disabled, both versions of
`vulkaninfo` ran without loader errors.

Both required-validation runs passed on the corrected x64 Release build
in `32ed2636`. The triangle session completed all 600 graphics submissions
and released all 600 accepted presentations. Both compute operations verified
all 256 words with zero mismatches. Neither run reported Vulkan diagnostics.
The local results are in `build/review-eos-session/` and `build/review-eos-compute/`.
The [subsequent report qualification](../backlog/rendering_schema_consolidation.md#production-qualification)
covers report capture and comparison separately.

One swapchain creation step exceeded its supplied budget by about 168 ms, illustrating
the limit of cooperative checkpoints. No new visual capture or Linux
qualification is claimed.

### Subsequent consolidation checks

The [milestone record](../project/completed_milestones.md#rendering-and-report-consolidation)
separates later report, loader, memory and source layout checks by revision.
The [controlled pipeline cases](../../tests/vulkan_audit/ownership.cpp)
exercise blocked and exposed offers, premature withdrawal, cancellation
across acceptance and rejection of cancellation after finishing begins.
These checks exercise the protocol independently of a physical GPU.

### Earlier qualification

Initial implementation qualification has these practical limits:

- Windows x64 Debug/Release have native triangle and headless-compute evidence,
  including effective core/synchronization validation, loaded layer/module/settings
  identity, no validation errors and actual worker joins. Triangle/gradient capture is
  bound to the observed process/window; compute verifies all 256 values per run.
- Win32 and GCC/Clang consumers build and pass their selected controlled suites.
  Win32/WSL compute runs without validation are separate evidence. Required-layer
  and synchronization qualification remains **unmet** where the installed layer
  was absent; an off-mode success does not waive it.
- Linux native headless compute was exercised on an explicitly selected software
  device. Linux window-system composition was unsupported at that checkpoint.
  See [LP08](#lp08-xcb-surface-qualification) for subsequent XCB surface coverage.
- Alternate queue-family/noncoherent/failure/notification schedules use controlled
  adapters where labelled. Retained-parent exits demonstrate failure/retention,
  not successful cleanup or actual installed-driver fault injection.
- The earlier Win32 Debug export and merge path timed out. On 13 December
  2026 the [snapshot path](../backlog/rendering_schema_consolidation.md#fourth-set--implement-snapshot-composition)
  authored, validated and compared two full 1,025-mode reports in 19 seconds
  under the original 30-second watchdog. Native file/save evidence retains
  its recorded ReFS/WSL backend limits.
- Final formatting/test-only compute changes have current rebuilt consumers and
  targeted reflection/artifact checks; their reused native/whole-composition
  evidence retains its earlier source and binary identity. No fresh native result
  is inferred from that reuse.

Saved raw qualification remains under local `build/validation/` stage roots;
Git and those archives retain the implementation history. After code consolidation,
select validation for changed behaviour and affected consumers. Historical passes
are not evidence for a changed implementation, and unchanged passing matrices do
not need repetition merely because documentation was retired.
