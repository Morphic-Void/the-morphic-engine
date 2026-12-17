# Rendering consolidation

**Complete through `e4cf377f` on 14 December 2026.** All six parts of the
post-Stage 1 consolidation are closed. The five changes in the original review
below were the first part. See the [implementation reference](../modules/rendering_vulkan.md)
for current behaviour and the [milestone record](../project/completed_milestones.md#rendering-and-report-consolidation)
for qualification by checkpoint.

[Designing for simplification](../architecture/design-for-simplification.md)
draws out the principles behind these decisions for use in other systems.

## Completed work

| Area | Outcome |
| --- | --- |
| 1. Simplification | `32ed2636` retained the two workers, stabilised the device during use and separated selection from report adoption. It simplified pipeline and compute handoffs, scheduling and report handling. |
| 2. Report schemas | [Four production sets](rendering_schema_consolidation.md#independent-rendering-review) through `85c72152` shared typed reads, reference writing and record construction. RenderPrep combines an independent Platform snapshot with the baked Vulkan contribution. |
| 3. Library loading | `3c538d2a` shared native operations and diagnostics in Foundation. Host, Vulkan and DXC retain distinct search and lifetime rules. The separate [bootstrap change](../system/module_bootstrap.md) in `9e7adc89` removed `query_function` and added destination capacity checks. |
| 4. Memory and object lifetime | The [ownership and storage changes](#memory-and-object-lifetime) fixed premature pipeline withdrawal, replaced manual construction, reduced temporary storage and separated queue capacity from container growth. |
| 5. Source layout | `c9a4be20` grouped 70 runtime files by responsibility. The [source map](../modules/rendering_vulkan.md#source-map) locates worker coordination, private shader and texture code and the Vulkan backend. |
| 6. Definition spacing and grouping | `fc40699f` established [the repository convention](../../AGENTS.md#type-definitions-and-grouping) and applied spacing. `c89e6a6e` added section banners across the codebase. |

### RenderPrep qualification follow-up

In `e4cf377f`, explicit Vulkan test scenarios moved out of
[vulkan_prep.cpp](../../rendering/runtime/vulkan/vulkan_prep.cpp). The peer
still manages instance control, borrowed access and the order of local work.
Its embedded [CPrepQualification](../../rendering/runtime/vulkan/vulkan_qualification.hpp)
owns test selection, scenario state, replies and evidence collection. Device
tests now keep their own copy of the instance generation. Only the normal
access protocol updates the peer's generation.

A shutdown test can reply while deliberately holding an audit or baseline
operation. Closing the peer releases those holds and delivers any delayed save
reply before baseline processing resumes. See the
[validation record](../project/completed_milestones.md#renderprep-qualification-follow-up).

## Memory and object lifetime

The [original memory investigation](rendering_memory_consolidation.md)
records the proposals and tradeoffs before implementation.

The first correction was independent of allocation policy. A caller could
withdraw an unaccepted pipeline by identity while delivery was busy, leaving
the preparation operation waiting for a reply that could never arrive.
`796051af` restricted withdrawal to accepted records. Pending work uses
correlation-based cancellation. [Acceptance transfers custody](../modules/rendering_vulkan.md#shader-artifacts-and-prepared-pipelines)
even when cancellation crosses the reply.

- `e7ecd591` moved pipeline stages and private Vulkan instances to `TInstance`.
  `e8e4f821` gave fixed shader member arrays exactly sized vectors.
  `e3332bad` extended [typed ownership](../containers/memory_contexts.md#backing-ownership-and-contained-objects)
  to forward-declared reflection and comparison state. Native retirement and
  callback completion remain explicit.
- `55400b94` separated [queue capacity](../threading/transports/TQueueTransport.md)
  from the [vector growth policy](../containers/TVector.md#capacity-and-failure).
  Automatic vector, POD vector and POD FIFO growth starts at 16 elements.
  Movable slots, manager defaults and initial collection metadata also use
  16. Stable payload blocks still default to 32 and allow an explicit 16.
  The queue still rounds both arguments of `initialise_growable(16, 24)`
  to 32, preserving admission and backpressure. `6311c2e1` simplified
  inherited storage access in slots and collections.
- `c5380075` added shader saturation, callback lifetime and slot reuse tests.
  Each job retains its own `TInstance`. Storing jobs directly in slots reduced
  allocation calls but increased retained and peak bytes in the measured bursts.
- `56652f2c` reduced audit and baseline scratch, avoided duplicate shader
  definition storage and sized known outputs directly. First-baseline sorting
  remains because skipping it changed which inputs fit the work and storage
  limits.

The smaller initial allocation trades retained space for earlier growth.
In the x64 and Win32 sequential append probes, a vector of 16 four-byte
values used 64 bytes instead of 128. At the 17th append the old and new
buffers briefly occupied 160 bytes together, then the vector retained 96.
These are bytes charged to the test memory context. The probe did not
measure process memory or throughput.

The [report review](rendering_schema_consolidation.md#remaining-opportunities)
records where further serialisation and ingestion work stopped. Audio memory
work, texture job redesign and pooling remain deferred. Broader resource binding,
libraries and providers belong to the [shader roadmap](shader_system_stages.md).

## Original simplification review

This review covers Stage 1 through compute and readback at `5c78a692`,
reviewed at `d458bcb5`. The subsequent checkout at `ec0753b4`
has the same Rendering sources. The [shader roadmap](shader_system_stages.md)
covers future functionality. The question here is how little machinery the two
demonstrated workloads need.

**Keep the division between RenderPrep and Rendering. Simplify what can change
while they are working.** Most of the avoidable coordination comes from allowing
parent replacement, fresh selection, baseline effects, resource replacement and
execution to overlap. Each participant then has to establish which version is
usable, who can still read it and which acknowledgement ends that right. A
stable device and explicit points for change remove whole classes of questions.
Changing the messages into individual flags would leave those questions intact.

| Change | Accepted direction |
| --- | --- |
| 1. Device lifetime | Share a stable context. Retain a healthy device after ordinary window close until explicit shutdown or coordinated replacement. |
| 2. Selection and reporting | Select at setup or explicit reselection. Separate reports from execution. Apply consequential changes through coordinated reconfiguration. |
| 3. Resource ownership | Transfer a finished pipeline once. Pass a compute buffer through exclusive phases. |
| 4. Scheduling | Check progress at useful work boundaries and use measured service delays to refine them. |
| 5. Report representation | Reuse validated views while their source is held. Keep independent copies where lifetimes require them. |

**Eliminate the requirement for live invalidation of operational resources.**
Observation, comparison and baseline adoption can proceed without changing
what running work may use. Actual device loss, surface loss, window closure and
other changes to native validity still require timely handling.

## Implementation choices

The existing serviced link publishes access on demand. Prep keeps the
device context across jobs and withdrawals. One shared indicator records
whether peer retirement would leave unresolved children. A control result
ends the loan of typed selection facts. The independent audit path can still
publish reports while the established workloads run.

Rendering takes pipeline custody when it publishes acceptance. It destroys
the bundle after last use and reports retirement once. Compute buffer lifetime
follows the Prep operation phase. The result acknowledgement remains because
the peer can still be reading that separately owned result.

Platform yields between native operations and after batches of eight local
steps, including heap operations. The supported input includes up to 8,192
CCD paths. The live sample was too small to justify an uninterrupted sort
at that limit. The [current reference](../modules/rendering_vulkan.md#validation-entry-points-and-limits)
records the measurements and qualification limits.

The following findings refer to the initial implementation at `5c78a692`.
Source links point to the corresponding files in the working tree.

## How the initial implementation reached the GPU

1. The [coordinator](../../rendering/runtime/rendering_coordinator.cpp) connects
   two required serviced workers. Their readiness establishes the sibling link.
   Vulkan setup remains lazy. Rendering loads the runtime and owns the instance,
   device, surface and queues.
2. RenderPrep obtains instance access, discovers typed Vulkan facts and produces
   a schema report through Host. [Audit publication](../../rendering/runtime/vulkan/audit/vulkan_audit_capture.cpp)
   installs the report, provenance, facts and physical-device handle map together.
   Rendering borrows a [selection view](../../rendering/runtime/vulkan/device/vulkan_selection_peer.cpp)
   back from Prep to select, create or reuse a device.
3. [Pipeline preparation](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_prep.cpp)
   obtains protected device access and opens a child scope. Prep arranges
   compilation, reflection and native creation, then offers an immutable
   descriptor. Prep retains the native children. Rendering accepts and pins
   the resource for use.
4. [Graphics start](../../rendering/runtime/vulkan/session/vulkan_session_prep.cpp) and
   [each compute operation](../../rendering/runtime/vulkan/compute/vulkan_compute_prep.cpp)
   reject current-selection replay and run a fresh ensure. Graphics pays this
   cost once per session, regardless of frame count. Compute also holds the
   pipeline across the prerequisite. Rendering records, submits and tracks
   native completion.
   Prep handles the compute allocation and eventual CPU readback.
5. Closing admission stops new work. Both workers still service cancellations,
   returns, completion and cleanup. A result may have readers after native use
   ends. A submitted command may still be running after a CPU job returns.

This arrangement protects real hazards, including late batch completion,
replacing an object while another thread can see it, and losing evidence of
native completion. The first three changes address which hazards can arise.
The last two address work performed on the remaining paths.

## Is the work on the right threads?

**Yes, for the demonstrated responsibilities.** Preparing assets and shaders,
building unpublished objects, discovering capabilities and servicing reports can
take substantial CPU or driver time. Keeping those duties on the Prep side lets
Rendering service presentation, queues and outstanding GPU work. The
[batch service](../modules/batch_runners.md) can run coarse work on other cores
or inline on the requester under pressure or with zero runners. Inline work
can delay Prep. Counting two workers says little about actual CPU utilisation.

The compute fixture deliberately writes just 256 words. Allocation, handoff and
readback can look disproportionate at that scale. It exercises the complete
path and provides a precise correctness check. It supplies no evidence of a
poor division of labour for a representative workload. Keep buffer preparation
and readback with Prep. Revisit placement only with evidence about queue delay,
time spent in each phase and missed service opportunities under real work.

| Relationship | Stage 1 consequence |
| --- | --- |
| Independent host operations | Prep or its job can create a new pipeline or buffer on a stable device while Rendering uses unrelated objects. [Both pipeline calls](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_native.cpp) use a null pipeline cache and default allocation callbacks. There is no shared application cache to lock here. |
| Ordering dependency | Finish creation and publish a complete candidate before first use. Finish host writes and any required flush before device consumption. No general device mutex follows from this ordering. |
| Conflicting host access | [Queue roles](../../rendering/runtime/vulkan/device/vulkan_device.cpp) can resolve to the same family and queue index zero. Keep submission and presentation on Rendering, along with command pools, command buffers, descriptor allocation and updates. This gives operations requiring external synchronisation one serial owner. |
| Retirement dependency | Close new use, settle CPU readers and jobs, prove GPU and presentation completion where applicable, destroy children and only then their parents. A readiness flag cannot prove retirement. |
| Scheduling policy | The [single workload reservation](../../rendering/runtime/vulkan/device/vulkan_device_owner.cpp) excludes compute even during paused graphics and reserves compute before submission. Keep that simple restriction initially. Vulkan does not require this whole-session exclusion. |

The relevant Vulkan rules are [host threading behaviour](https://docs.vulkan.org/spec/latest/chapters/fundamentals.html#fundamentals-threadingbehavior),
[graphics](https://docs.vulkan.org/refpages/latest/refpages/source/vkCreateGraphicsPipelines.html)
and [compute pipeline creation](https://docs.vulkan.org/refpages/latest/refpages/source/vkCreateComputePipelines.html),
[queue submission](https://docs.vulkan.org/refpages/latest/refpages/source/vkQueueSubmit.html)
and [presentation](https://docs.vulkan.org/refpages/latest/refpages/source/vkQueuePresentKHR.html).
Permission to overlap calls gives no guarantee of driver parallelism or speedup.

## Five accepted changes

### 1. Publish one stable context for a period of operation

Replace the device through a coordinated stop and restart. Keep explicit
first use and distinguish worker readiness, instance availability and device
readiness. An audit may need only the instance.

Rendering creates and publishes each completed context once. Prep and its jobs
can read the stable handles, dispatch functions, enabled profile and physical
facts needed for their work. Rendering alone uses the queues. Keep mutable window,
swapchain and operation state outside the shared data. A few single-writer
indicators with ordered publication and reliable wake-up can communicate readiness
and stop. Keep messages for requests, payload transfer and terminal outcomes.

This removes repeated [access and return negotiation](../../rendering/runtime/vulkan/device/vulkan_device_peer.hpp),
close-versus-grant races and child-scope handshakes whose sole purpose is to
keep a replaceable parent alive. Keep identities where asynchronous work or
external observations could outlive their source. A job still needs its inputs,
receiver and parent until it actually finishes.

| Phase | Required order |
| --- | --- |
| Start | Connect workers, establish the requested profile and publish complete state before allowing use. |
| Run | Build candidates privately, hand off finished work and use the same context throughout. |
| Stop | Close new work on both lanes. Keep servicing replies, cancellations and cleanup. Settle queued and inline jobs, outstanding native work and presentation. |
| Retire | Destroy children after their last use. End all access to the context before [device destruction](https://docs.vulkan.org/refpages/latest/refpages/source/vkDestroyDevice.html), instance teardown and loader release. Only then publish a replacement. |

Loss or an unproved completion remains exceptional. Retain affected backing and
report failure where safe destruction cannot be established. A CPU join alone
is insufficient. Check held native calls, late jobs and failed cleanup against
[lifetime](../../tests/vulkan_audit/lifetime.cpp) and
[ownership](../../tests/vulkan_audit/ownership.cpp) cases.

On ordinary window close, retire presentation and retain a healthy device
until explicit shutdown or coordinated replacement. This removes the
[record of prior independent admission](../../rendering/runtime/vulkan/device/vulkan_device_owner.cpp)
at the cost of holding resources longer for a presentation-only user. Check
that closing the only window drains presentation even when the device stays
alive and that a new window requires fresh surface observations.

### 2. Separate operational selection from reports and baseline adoption

[Device ensure](../../rendering/runtime/vulkan/device/vulkan_device_prep.cpp) requests a
fresh Vulkan audit with `EDisplayMode::none`. This skips the Platform report
request but still requires Vulkan authoring, schema processing, validation,
publication and cleanup. A report allocation or schema failure can therefore
block use of an otherwise suitable retained device. Fresh evidence currently
also protects against reopening work after an invalidation.

Establish operational facts directly at setup and explicit
reselection. Check the effective API, actually enabled extensions and features,
and membership of required families in the created queues. Continue to obtain
coherent live window and surface observations before presentation. Device
stability cannot make an obsolete surface current. Keep explicit audit reads
and refresh independent, preserving the previous publication on refresh failure.

Ordinary session starts and compute operations use the established device.
A newly preferable device can wait for explicit reselection. If the enabled
profile is insufficient, require setup before that use. Apply any required
device change through coordinated stop and restart.

Baseline adoption updates the comparison reference. A report, comparison or
adoption must neither withdraw a working pipeline nor inhibit new use of an
otherwise valid context. Apply consequential operational changes separately,
through coordinated reconfiguration after affected work has settled. Preserve
known changes and uncertainty in the comparison, unknown disk state, rejection
evidence and the distinction between adoption and a confirmed save.

Remove [adoption's dependency on live admission closure](../../rendering/runtime/vulkan/baseline/vulkan_baseline.cpp).
Retire the [published and pending gates](../../rendering/runtime/vulkan/session/vulkan_session_prep.cpp),
scope merging, epoch catch-up, acknowledgement handling and geometry exceptions
where they exist solely for those effects. Keep the checks and retirement paths
needed for real native changes, cancellation, shutdown and outstanding uses.

Check that adopting changed or incomplete evidence during graphics or compute
leaves valid work usable until explicit reconfiguration. Exercise repeated
starts with report production unavailable, explicit reselection, incompatible
profiles, stale windows, failed refresh and
[baseline comparisons](../../tests/vulkan_audit/baseline.cpp) with mixed evidence.

### 3. Give each native resource one responsible owner at each phase

The [peer records](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_peer.hpp) and
[consumer](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_consumer.cpp) track both
sides of offer, acceptance, withdrawal, closure, return and retirement. This
makes sense while Prep destroys objects that Rendering may still be using.
It also requires each side to reconstruct how far the other has progressed.

**Pipelines** — Prep owns the unpublished candidate, including partial failure
cleanup. Transfer the complete native bundle once to Rendering for installation,
use and eventual destruction. Keep CPU diagnostics and reflection on Prep.
Define exactly when custody transfers and who disposes of a rejected candidate.
Keep the old accepted bundle until the replacement succeeds and retire it only
after last use. Keep the present two slots across both recipes and one preparation
operation. This can remove mirrored retirement records, remote use counts and
repeated returns. Rendering still tracks its own outstanding native uses.

The cost is moving final destruction onto the execution lane. If that proves
expensive, return a retired bundle once to Prep after the last use. Avoid
concurrent destruction authority in either arrangement. A busy send leaves the
sender responsible. A published send with a failed wake has already transferred
custody under the [transport contract](../modules/direct_pod_connections.md).

**Compute** — Use one operation record with exclusive access by phase. Retain
the existing useful separation of work.

1. [Prep](../../rendering/runtime/vulkan/compute/vulkan_compute_buffer.cpp) allocates, maps,
   initialises and, if required, flushes a fresh buffer. The mapped pointer
   stays local.
2. [Rendering](../../rendering/runtime/vulkan/compute/vulkan_compute_native.cpp) binds the
   buffer, records both memory dependencies, submits and proves completion.
   It releases its execution children before handing the buffer back.
3. Prep invalidates noncoherent memory as needed, copies and checks all 256
   values against `3 * i + 7`, unmaps, destroys the buffer and frees memory.
   The owned CPU result can live independently.

This can remove duplicate pins and result-return exchanges where one stable
record already protects the same use. Keep distinct protection for a submitted
operation, an outstanding reader or a queued publisher. Never recycle the record
while a peer can access it. Cancellation before submission has no successful
readback. After submission, cancellation still requires completion handling and
cannot become success merely because verification passes.

Exercise failed replacement, withdrawal during use, busy handoff, cancellation
on both sides of submission and lost completion proof. The
[pipeline](../../tests/vulkan_audit/pipeline_native.cpp) and
[compute](../../tests/vulkan_audit/compute_controlled.cpp) fixtures give
starting cases. Retain native repeated dispatch with independently owned results.

### 4. Schedule useful units of work and measure service delays

The [Platform agreement](../modules/platform_report.md#agreed-capture-timing-policy)
already removed the mandatory capture deadline. The earlier bespoke transient
memory budget was also retired. There are several different controls left.

| Control | Purpose and agreed treatment |
| --- | --- |
| Counts, retries, bytes and schema work credits | Bound enumeration, allocation and traversal. Keep finite limits and useful failure diagnostics. The runner's [audit-budget](../../tests/vulkan_audit/run_tests.py) checks export work credits, not milliseconds. |
| Serviced callback budget | Yield so lifecycle, cancellation, output and other work progress. Keep meaningful checkpoints and park on genuine waits. |
| Optional Host deadline | Platform normally supplies a zero anchor. Preserve the generic eligible-time contract when supplied. [Host processing](../../host/runtime/workers/host_worker_thread.cpp) checks the budget and passes cancellation into [schema processing](../../foundation/schema/document/schema_runtime.cpp). |
| Poll and diagnostic intervals | A normal one-millisecond pending GPU wake and a five-second lack-of-progress report serve different purposes. Neither releases a resource. |
| Measurements and harness timeouts | Retain phase timings and detection of stalled tests. Neither a passing watchdog nor an elapsed deadline bounds an entered driver call. |

[Platform capture](../../platform/runtime/report_capture.cpp) limits a native
slice to the smaller of the supplied budget and 0.5 ms. The
[Windows implementation](../../platform/native/windows/report_windows.cpp)
checks elapsed time inside loops and resumes heap sorting. Elsewhere,
[candidate construction](../../platform/runtime/report_candidate.cpp) sorts
a mode list synchronously and authors eight rows at a time. Likewise, Vulkan
[discovery](../../rendering/runtime/vulkan/audit/vulkan_audit_query.cpp) advances in small
steps while export, authoring and validation include synchronous work. The
smallest step says little about the longest interval before control returns.

Keep report work off the window pump. Use natural phase or
bounded batch boundaries, with finer checks only where measured service delays
justify them. Try simpler sorting where the supported input and measured delay
allow it. Resolve device entry points once per enabled profile and context,
leaving optional presentation dependencies conditional. Group short command
recording operations in [graphics](../../rendering/runtime/vulkan/session/vulkan_session.hpp)
and compute. Keep explicit points before submission, at cancellation, around
expensive calls and while awaiting external progress. Retain partial-failure
cleanup information even if individual call states disappear.

Larger steps may worsen service latency. Check the longest gap in control and
completion intake, time to observe cancellation, window responsiveness and total
capture time under output pressure and with one Host worker. Where a
[controlled test](../../tests/vulkan_audit/compute_controlled.cpp) counts one
call per advance, preserve its delayed-call and stop-before-submit protection
when changing the expected cadence. No timing target follows from the fixture.

### 5. Remove unnecessary conversions and copies in the report path

Follow the data before designing general schema support.

1. Platform stages logical values and builds document nodes.
   [Capture](../../platform/runtime/report_capture.cpp) requests Host
   `compose_roles` with retained declarations and a baked result. Platform
   validates under acquisition before publication.
2. For a combined report, [Rendering](../../rendering/runtime/vulkan/audit/vulkan_audit_capture.cpp)
   acquires the Platform snapshot, copies and validates it, exports and promotes
   it, and rewrites mode data for composition. It
   [authors the Vulkan document](../../rendering/runtime/vulkan/audit/vulkan_audit_report.cpp)
   and requests Host `merge_two`. Vulkan-only capture uses `existing`.
3. Rendering validates and repacks the result. `CAuditCapture::publish` makes
   independent current storage as well. [Baseline inspection](../../rendering/runtime/vulkan/baseline/vulkan_baseline_report.cpp)
   reopens and validates report data, including copied storage.

[Recorded Platform refresh measurements](../modules/platform_report_validation.md)
on x64 Release were 5.50 ms native, 14.25 ms compacting and authoring, 80.74 ms
for the schema round trip and 1.40 ms independent validation. Win32 Debug
recorded 4,275.69 ms for that round trip. The interval includes scheduling,
composition and result return. These observations justify investigating the
path. They do not isolate copying cost, establish Vulkan timings or predict a
saving from any particular change.

First inspect immutable bytes under an existing acquisition
where its lifetime suffices. Reuse resolved declarations with their backing
and validated internal views for the same immutable revision. Retain independent
storage for results that must survive release or replacement. Validate incoming
disk data and preserve provider identity, capture provenance, knownness and
semantic checks. A long-held acquisition can delay retirement, so copying may
still be the simpler choice at a lifetime boundary.

Then consider shared schema support for the repeated typed construction and
composition demonstrated by both producers. Schema-guided copying or direct
use of suitably represented structures must account for widths, padding,
relocation, pointers, text identifiers, spans and absent versus empty data.
Raw Vulkan structures cannot simply become portable baked bytes. Compare
logical results, including unknown fields and mode associations, on 32- and
64-bit layouts and after source release. Measure the same phases again.

## What to preserve and how to proceed

Keep independent reflection of original and transformed shader artifacts and
the bounded SPIR-V checks. They protect actual shader and device compatibility.
Keep [session retirement](../../rendering/runtime/vulkan/session/vulkan_session_native.cpp)
through minimisation, retry and stop, including acquired-image cleanup.
Graphics completion and [presentation completion](https://docs.vulkan.org/guide/latest/swapchain_semaphore_reuse.html)
are separate. Keep the maintenance fence per image. An accepted present counts
towards the frame budget without proving scanout.

The [existing qualification record](../modules/rendering_vulkan.md#validation-entry-points-and-limits)
distinguishes Windows x64 native results from controlled failure, queue and
noncoherent cases. The original review added no runtime evidence. The
Win32 Debug two-report schedule that timed out on export and merge later
passed with [snapshot composition](rendering_schema_consolidation.md#fourth-set--implement-snapshot-composition).

### Original review order

1. Separate typed selection from report creation. Decouple baseline adoption
   from operational eligibility and check both active workloads independently.
2. Establish the stable context and demonstrate orderly stop and restart before
   removing grants. Simplify one pipeline transfer, then compute handback.
3. Remove redundant report transformations and measure again before changing
   scheduling granularity. Review any shared schema facility against both
   actual producers.

The [completed work](#completed-work) records the subsequent decisions on
report composition, loading, memory, source layout and code style.
