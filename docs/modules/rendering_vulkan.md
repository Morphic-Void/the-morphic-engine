# Rendering and Vulkan implementation

This describes the initial implementation through Stage 1C.1, committed as
`5c78a692` on 10 December 2026. It is a reference for the code being consolidated,
not a requirement to preserve its present class structure. Update it when that
code changes. The [shader-system roadmap](../backlog/shader_system_stages.md)
separates completed work from the broader system still to be designed.

## Implemented scope

Rendering supports an explicit Vulkan capability audit, a persisted comparison
baseline, device and surface setup, two fixed pipeline recipes, triangle
presentation and deterministic compute with CPU readback. These are bounded
workloads, not a general resource-binding or PSO-library API. Ordinary module
startup does not create a Vulkan device or execute either workload.

| Area | Current behaviour |
| --- | --- |
| Discovery | First-use loader/instance setup; bounded Vulkan queries combined with an independently acquired Platform report in an owned schema result. |
| Baseline | Load, validate, compare, explicitly adopt and save the combined audit. Known effects settle admission before adoption. |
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
| RenderPrep | Shader/resource requests, compilation and reflection, audit/baseline workflow, pipeline preparation and native pipeline children under a protected device grant; compute buffer allocation, mapping, host cache maintenance, readback and cleanup. |
| Rendering | Vulkan instance/device/surface and private queues; prepared-resource admission and use pins; graphics and compute command/descriptor/fence duties and actual native completion proofs. |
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
states are in [vulkan_baseline.hpp](../../rendering/runtime/vulkan_baseline.hpp) and
[vulkan_baseline.cpp](../../rendering/runtime/vulkan_baseline.cpp).

The loader and instance are acquired on explicit first use. Audit queries are
bounded and reject malformed, unsupported or over-limit data. Vulkan facts and
Platform observations retain their own provenance; audit-local indices do not
establish live display/window associations. The combined schema owns its result
after source acquisitions are returned.

Current-report reads do not imply refresh. Refresh is explicit, and a failed
refresh preserves a valid prior publication. Baseline loading and comparison use
independent owned observations. Host supplies generic fresh file reads, schema
processing and saving; Rendering decides compatibility and adoption.

Comparison distinguishes known changes from unavailable or uncertain facts.
Known impacts still apply when other comparison information is incomplete or
unstored. Pure uncertainty inhibits new use without declaring an otherwise valid
accepted native bundle intrinsically invalid. Adoption waits for the affected
admission acknowledgements, not for GPU destruction. Cancellation, revision
exhaustion or save failure cannot roll back an already applied closure. Adopted
in-memory state and successfully saved disk state are separate facts.

A surface-only comparison preserves a presentation bundle only when complete,
retained typed evidence proves all relevant changes are recipe-independent
geometry/revision. The bounded classifier checks structure, key, kind, knownness
and unchanged non-geometry siblings. It never infers a live display association.
Other known surface changes conservatively withdraw presentation records; they do
not invalidate independent headless records solely because a window changed.

## Device and surface authority

The backend requires Vulkan 1.1 or later. Headless device creation enables no
optional core features or device extensions for these recipes. Presentation adds
the swapchain extension and the selected complete KHR/EXT maintenance branch and
feature; the instance profile supplies the matching surface dependencies. This
minimal enablement is separate from the compiler's richer descriptive metadata.

Fresh selection determines the requested roles on the selected physical device.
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

A successful explicit compute or headless-graphics admission records independent
use for that generation's cleanup policy. Presentation-implied graphics does not.
This fact can retain a healthy device after ordinary window/surface close; it
cannot override global/instance drain, committed retirement, exact-link loss or
an already-started closing sequence. Failed, cancelled and status requests do not
create that fact.

Presentation installation/start requires a coherent successful read of the
currently ready window session and matching provider/window/surface/observation
facts. A ready minimized window is distinct from a closing session. Read retry,
stale creation provenance and cached status cannot authorize a new install.
Surface loss closes affected admission and services retirement; later setup is
explicit and obtains fresh identities.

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

The device child scope opens before inline or queued native creation. Native
children must be destroyed before affirmative child-clean and device-access
return. A refused scope resumes the retained grant return, including busy return.
Lost cleanup proof retains the parent/backing and fails; joining a CPU job is not
a substitute. RenderPrep's single reserved-zero batch receiver remains bound to
its construction-time pipeline handler and outlives late publishers.

## Admission, effects and lifetime

Graphics and compute have scoped execution epochs on the exact peer/device
scope. One immutable published gate and a bounded later pending gate carry the
newest applicable serial/reason. Coalescing unions scope and advances every
included local epoch. A pure graphics-only effect leaves compute authority alone
when no earlier compute scope is included.

Prep latches admission closure first. Rendering closes new start/frame admission
on its serial lane and acknowledges that closure before dependent baseline
adoption. An older acknowledgement cannot settle a later gate. A newer proven
no-exposure epoch can catch up after complete retirement, but does not reopen
admission on an offer. Reopening needs explicit fresh eligibility/ensure/start at
the current epoch; stale captures, results, links and generations remain invalid.

Lifetime pins and admission are separate. An ordinary withdrawal blocks new use;
an already accepted compute use retains its pin through completion. An
invalidation gate cancels forbidden queued/recorded/unsubmitted work. Already
submitted obligations still need their actual completion/retirement proof.
Cleanup-only work needed to settle an acquired image or submitted operation is
permitted after workload admission closes.

One device-owned workload reservation excludes concurrent graphics sessions and
compute operations, including paused graphics and compute before submission.
Independent pins cover native commands/GPU work, buffers, pipeline children and
copied/remote result backing. A closed acknowledgement proves neither GPU
completion nor native destruction.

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

Minimization pauses new workload admission. Graphics and every pending per-image
presentation proof continue to be serviced during pause, observation retry and
surface query. Refresh drains an already acquired image before waiting for new
surface facts. Acquisition, failed submission, present enqueue and device-loss
paths retain distinct duties; no timeout is a completion proof.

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

Cancellation preserves the prerequisite ensure's exact terminal consumer and
busy return until settled; it never consumes a foreign slot. Cancellation before
submission produces no successful readback. Safely completed submitted work can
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

Paths below are relative to the repository root. The headers are the authority
for current message layouts, constants and checked versions.

| Responsibility | Entry points |
| --- | --- |
| Coordinator and worker lanes | [rendering_coordinator.cpp](../../rendering/runtime/rendering_coordinator.cpp), [render_prep.cpp](../../rendering/runtime/render_prep.cpp), [rendering_execution.cpp](../../rendering/runtime/rendering_execution.cpp) |
| Peer protocol and explicit fixture | [vulkan_peer.hpp](../../rendering/runtime/vulkan_peer.hpp), [vulkan_messages.hpp](../../rendering/runtime/vulkan_messages.hpp), [vulkan_prep.cpp](../../rendering/runtime/vulkan_prep.cpp), [vulkan_owner.cpp](../../rendering/runtime/vulkan_owner.cpp) |
| Instance, audit and selection | [vulkan_instance.cpp](../../rendering/runtime/vulkan_instance.cpp), [vulkan_audit_capture.cpp](../../rendering/runtime/vulkan_audit_capture.cpp), [vulkan_audit_selection.hpp](../../rendering/runtime/vulkan_audit_selection.hpp) |
| Baseline and comparison | [vulkan_baseline.cpp](../../rendering/runtime/vulkan_baseline.cpp), [vulkan_baseline_compare.cpp](../../rendering/runtime/vulkan_baseline_compare.cpp) |
| Device, window and grants | [vulkan_device.cpp](../../rendering/runtime/vulkan_device.cpp), [vulkan_device_owner.cpp](../../rendering/runtime/vulkan_device_owner.cpp), [vulkan_device_prep.cpp](../../rendering/runtime/vulkan_device_prep.cpp), [vulkan_window.cpp](../../rendering/runtime/vulkan_window.cpp) |
| Artifacts and native pipelines | [vulkan_pipeline_artifact.cpp](../../rendering/runtime/vulkan_pipeline_artifact.cpp), [vulkan_pipeline_native.cpp](../../rendering/runtime/vulkan_pipeline_native.cpp), [vulkan_pipeline_peer.hpp](../../rendering/runtime/vulkan_pipeline_peer.hpp), [shader_reflection.cpp](../../rendering/runtime/shader_reflection.cpp) |
| Prepared records and effects | [vulkan_pipeline_prep.cpp](../../rendering/runtime/vulkan_pipeline_prep.cpp), [vulkan_pipeline_consumer.cpp](../../rendering/runtime/vulkan_pipeline_consumer.cpp) |
| Graphics session | [vulkan_session.hpp](../../rendering/runtime/vulkan_session.hpp), [vulkan_session_owner.cpp](../../rendering/runtime/vulkan_session_owner.cpp), [vulkan_session_prep.cpp](../../rendering/runtime/vulkan_session_prep.cpp), [vulkan_session_native.cpp](../../rendering/runtime/vulkan_session_native.cpp) |
| Compute and host readback | [vulkan_compute.hpp](../../rendering/runtime/vulkan_compute.hpp), [vulkan_compute_owner.cpp](../../rendering/runtime/vulkan_compute_owner.cpp), [vulkan_compute_prep.cpp](../../rendering/runtime/vulkan_compute_prep.cpp), [vulkan_compute_native.cpp](../../rendering/runtime/vulkan_compute_native.cpp), [vulkan_compute_buffer.cpp](../../rendering/runtime/vulkan_compute_buffer.cpp) |

## Validation entry points and limits

[Building and testing](../project/building_and_testing.md) describes the build
configurations. [tests/vulkan_audit/run_tests.py](../../tests/vulkan_audit/run_tests.py)
is the bounded runner; `--help` lists controlled/native suites, exact binary/host,
selection, validation, worker and output options. Use current regenerated source
bundles from [the `pipeline-fixtures` generator](../../tests/vulkan_audit/pipeline_artifact.cpp)
where required. ShaderReflection, pipeline-artifact, compute-controlled and worker
fixtures exercise separate contracts; a runner's requested validation setting is
not proof that a layer or synchronization validation was active.

The explicit RunTests selections include `MORPHIC_VULKAN_PIPELINE_TEST=triangle`
and `MORPHIC_VULKAN_COMPUTE_TEST=compute-u32`; these are fixture controls, not a
public application workflow. The native compute runner checks two fresh
operations on a retained pipeline, every owned value, cleanup and actual joins.
The session runner separately checks accepted presents, both completion duties
and cleanup. A screenshot proves observed output only, not every present or scanout.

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
  device. Native Linux window-system composition is unsupported, not qualified by
  its unsupported-selector checks.
- Alternate queue-family/noncoherent/failure/notification schedules use controlled
  adapters where labelled. Retained-parent exits demonstrate failure/retention,
  not successful cleanup or actual installed-driver fault injection.
- The Win32 baseline author/export/merge timeout remains an unmet schedule;
  full-size comparison replay does not qualify it. Native file/save evidence has
  its recorded ReFS/WSL backend limits. Earlier failed runs remain failures.
- Final formatting/test-only compute changes have current rebuilt consumers and
  targeted reflection/artifact checks; their reused native/whole-composition
  evidence retains its earlier source and binary identity. No fresh native result
  is inferred from that reuse.

Saved raw qualification remains under local `build/validation/` stage roots;
Git and those archives retain the implementation history. After code consolidation,
select validation for changed behaviour and affected consumers. Historical passes
are not evidence for a changed implementation, and unchanged passing matrices do
not need repetition merely because documentation was retired.
