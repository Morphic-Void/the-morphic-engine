# Rendering consolidation 4 — Memory allocation and object lifetime

**Historical investigation, 13 December 2026.** The memory work is complete.
See the [implemented decisions](rendering_consolidation.md#memory-and-object-lifetime)
and [qualification record](../project/completed_milestones.md#rendering-and-report-consolidation).
The withdrawal defect described below was fixed in `796051af`.

The findings and proposed checks below describe `9e7adc89`, before the memory
changes. File links follow the later source reorganisation. Line numbers refer
to the original review revision. Audio remains deferred.

**Address pipeline withdrawal first.** One permitted sequence can strand a
pending operation. The other findings concern simpler ownership, avoidable
allocations and capacity choices. The strongest local opportunities are a
typed pipeline stage and exact storage for fixed shader arrays. Both can
proceed independently of the [Foundation decisions](#foundation-capacity-decisions).

## Withdrawal can strand a pipeline candidate

[Pipeline preparation](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_prep.cpp#L135)
accepts withdrawal of any occupied record, and `status()` exposes the identity
of a candidate before acceptance (lines 135–146 and 216–237).

1. Native creation succeeds. The offer meets a busy transport, so the record
   remains unexposed and the phase stays `offering` (729–765).
2. A caller withdraws that identity. The record becomes closing without
   cancelling the operation.
3. [Cleanup](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_prep.cpp#L494) destroys
   the unexposed native objects and clears the record (494–516).
4. The offering phase waits for communication (643–664). The sender skips
   empty records. No offer or reply can advance this operation without
   intervention.

This is a defect by source inspection. The [current Prep callers](../../rendering/runtime/vulkan/vulkan_qualification.cpp#L705)
withdraw accepted resources. There is no runtime reproduction here. Restrict withdrawal
to accepted resources and use correlation-based cancellation for pending
preparation. Review this separately from storage changes.

Extend the [busy transport cases](../../tests/vulkan_audit/ownership.cpp#L790).
Reject premature withdrawal, then exercise both release of pressure and
cancellation. Check terminal delivery, exactly-once cleanup, retention of a
previously installed pipeline on failure and normal accepted withdrawal.
Cover an exposed offer awaiting its reply as well.

## Simplify ownership with existing types

### Pipeline stage

[CPipelinePrep](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_peer.hpp#L136)
stores bytes and a separate pointer for one complete, nonmovable `SStage`.
[Preparation](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_prep.cpp#L365)
constructs it in place. Completion and cleanup separately destroy it, clear
the pointer and release the bytes (457–459 and 500–505).

Use [TInstance](../../foundation/containers/TInstance.hpp#L205) for checked
construction, stable address and reset. It requests the object size with
the appropriate alignment, subject to allocator conditioning. The current
[byte resize](../../foundation/containers/ByteBuffers.hpp#L695) uses a growth
policy with a 4 KiB floor. Actual savings depend on stage size. Inline
storage would increase the idle worker footprint and require reconstruction
of one-shot jobs.

Keep the owner alive until the terminal response has been consumed and the
reports moved out. Rejected work that never ran can be cleaned up locally.
Cancellation alone does not end a queued borrow. Preserve retention where
completion is unresolved. Reusing allocation between stages is optional.
`emplace()` immediately destroys the previous object.

Check [terminal cases](../../tests/vulkan_audit/ownership.cpp#L4866) for
inline, queued, rejected, discarded and late responses, cancellation,
allocation failure and blocked publication.

### Fixed shader members

[TMembers](../../rendering/shader/shader_data.hpp#L88) represents include
roots, definitions, entries and reports. It builds a stable slot collection,
checks each assigned ordinal and maintains another count (241–312).
Insertion and erasure cease once initialisation finishes. Pipeline requests
have [one or two entries](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_prep.cpp#L343).

Keep the narrow interface and use [TVector](../../foundation/containers/TVector.hpp#L318)
with exact `allocate(count)` followed by construction within that capacity.
Handle zero without allocating. Derive the count from the vector. Prevent
subsequent growth while callers hold addresses. Verify nonthrowing construction
and move requirements for each member type. This removes slot bookkeeping
and surplus payload capacity even if Foundation lowers its minimum to 16.

Preserve recursive attribution and context replacement for nested strings,
definitions and artifacts. Recheck both [size-based request limits](../../rendering/runtime/shader/shader_compiler.cpp#L351)
and [actual group storage](../../rendering/runtime/shader/shader_requests.cpp#L28).
Exercise zero, one, two and maximum counts, ordering, moves, failed
initialisation and retry at the budget boundaries.

### Shader and texture jobs

[Shader requests](../../rendering/runtime/shader/shader_requests.hpp#L45) put a
separately allocated compile job in an already address-stable slot.
[Collection emplacement](../../foundation/containers/TUnorderedCollection.hpp#L360)
can construct a nonmovable job directly. Consider forwarding construction
into an `SJob` containing the compile job, submitting the member address
and erasing the slot after [terminal collection](../../rendering/runtime/shader/shader_requests.cpp#L60).
This removes one allocation per job. Larger blocks remain after a burst,
where individual owners currently release their storage.

Compare allocation count, peak bytes and bytes retained after draining.
Grow past a block with callbacks outstanding, complete out of order, cancel,
reject submission and reuse slots. Keep the current owner if retention
outweighs the saving. Defer [texture jobs](../../rendering/runtime/texture/texture_requests.hpp#L42).
Separate encode and decode collections would exclude invalid combinations
but each would retain capacity. A manually managed union adds lifetime work.

### Private Vulkan instances

[COwnerPeer](../../rendering/runtime/vulkan/vulkan_peer.hpp#L63) uses opaque
[execution handles](../../rendering/runtime/vulkan/vulkan_owner.cpp#L20) for
active and candidate instances. Prefer two `TInstance<CInstance>` owners
and move the candidate owner on promotion after retiring the old instance.
The object must stay put because [diagnostic callback data](../../rendering/runtime/vulkan/vulkan_instance.cpp#L342)
and published access refer to it. Keep [TExecutionInstance](../../framework/module/TExecutionInstance.hpp#L45)
at actual module execution boundaries.

Preserve explicit [retirement](../../rendering/runtime/vulkan/vulkan_instance.cpp#L497).
Library unload can fail after native destruction. Retain the owner for retry
and collect diagnostics before reset. Check preflight failure, cancellation,
promotion with an unchanged callback address and [failed unload followed by retry](../../tests/vulkan_audit/bootstrap_cases.cpp#L425).

## Decide whether TInstance should support incomplete types

[TInstance](../../foundation/containers/TInstance.hpp#L52) checks destruction
and size at class instantiation and sets up aligned storage (110–113).
Two consumers would benefit from deferring completeness-dependent checks
and configuration to operations defined where the type is complete. Keep
the same move-only representation and define enclosing owner construction
and destruction out of line. Verify that alignment and context capture still
occur correctly. Retain explicit local handling if this requires a new
erased owner, extra deleter state or wider vendor dependencies.

- [Reflection](../../rendering/runtime/shader/shader_reflection.cpp#L2878) prepares
  a hidden [CModule](../../rendering/runtime/shader/shader_reflection_spirv.hpp#L27)
  before dispatch. The callback borrows it exclusively and completes vendor
  allocation, extraction, destruction and audit. Independent results survive.
  Destroy prepared storage only after drain. Keep synchronous temporary
  construction local, preparation failure on the requester and the actual
  allocation charge passed to reflection. Preserve the [audited hybrid allocator](../allocators/reflection_memory_findings.md)
  and [scoped routing](../../rendering/runtime/shader/spirv_reflect_adapter.cpp#L26).
- [Baseline comparison](../../rendering/runtime/vulkan/baseline/vulkan_baseline_compare.cpp#L2033)
  already allocates exact storage for a private resumable state. Its cursors
  span service calls. Typed ownership would remove casts and manual destruction
  (2321–2349). Keep the operation allocator alive through both snapshots,
  charge the state and overlapping replacements to the owned-byte limit,
  and keep [returned evidence](../../rendering/runtime/vulkan/baseline/vulkan_baseline_compare.cpp#L270)
  in the parent context beyond operation teardown.

Check an over-aligned, forward-declared, nonmovable type with explicit
context, failed allocation, reconstruction, owner move and exactly-once
destruction. Exercise [reflection lifetime](../../tests/test_suites/ShaderReflection_test_suite.cpp#L2584)
and [comparison failure cases](../../tests/vulkan_audit/baseline.cpp#L254),
including cancellation, work and byte limits and result use after teardown.
Remove [placement permissions](../../policy/morphic_policy.cfg#L95) only
as their last uses disappear.

## Foundation capacity decisions

The proposed 16 is a minimum for automatic growth or initial slot allocation.
Exact sizes, caller limits, byte capacities and message admission each have
their own semantics. Keep the [growth curve](../../foundation/memory/memory_policies.hpp#L77)
and give independent decisions separate named constants.

| Scope | Proposed treatment |
| --- | --- |
| [TVector](../../foundation/containers/TVector.hpp#L217), [TPodVector](../../foundation/containers/TPodVector.hpp#L716), [TPodFifo](../../foundation/containers/TPodFifo.hpp#L309) | Lower the [vector floor](../../foundation/memory/memory_policies.hpp#L164) from 32 to 16. Include the [string index](../../foundation/containers/StringBuffers.hpp#L1226) in checks. Preserve explicit allocation and maximum limits. |
| [Ordered](../../foundation/containers/TOrderedSlots.hpp#L371) and [unordered](../../foundation/containers/TUnorderedSlots.hpp#L289) movable slots, including [ordered POD](../../foundation/containers/TPodOrderedSlots.hpp#L415) and [unordered POD](../../foundation/containers/TPodUnorderedSlots.hpp#L334) | Lower the separate initial clamps to 16. Align the [ordered](../../foundation/slots/TOrderedSlotManager.hpp#L123) and [unordered](../../foundation/slots/TUnorderedSlotManager.hpp#L119) manager defaults while retaining smaller explicit manager capacities. Account for metadata, keys and values on growth. |
| [TOrderedCollection](../../foundation/containers/TOrderedCollection.hpp#L512) and [TUnorderedCollection](../../foundation/containers/TUnorderedCollection.hpp#L429) | Lower initial slot metadata to 16. Keep 32 payload slots per buffer by default. Allow explicit 16 for suitable workloads. Update both validity checks (666 and 581) with the hint handling. |
| [CMemoryToken](../../foundation/memory/memory_token.hpp#L41), [byte and generic policies](../../foundation/memory/memory_policies.hpp#L150), TInstance | Keep the stable default of 32, byte floor of 4 KiB, separate generic default and single-object semantics. No production need identified for changing the generic default. |
| Threading transports | Preserve existing capacities. Separate queue policy before lowering the vector floor. |

### Cost of 16

With a sufficiently large maximum, appending one element at a time gives
`32 → 48 → 64` today and `16 → 24 → 32 → 48 → 64` under the proposal.
The first small allocation saves 16 element strides, or 64 bytes for a
4-byte element and 4 KiB for a 256-byte element, before allocator
conditioning. [Vulkan device facts](../../rendering/runtime/vulkan/audit/vulkan_audit_query.hpp#L64)
illustrate the potential for a few large records. The [device count](../../rendering/runtime/vulkan/audit/vulkan_audit_query.cpp#L364)
is also known when the records are appended, so consider exact sizing there.

At insertions 17 and 25, a growing vector incurs two extra allocations
and can relocate 40 elements in total. At the second replacement, old
and new storage can overlap for 56 slots. Capacity converges at 25.
A direct `reserve(16)` on an empty vector would request 24 under the
existing curve with the lower floor. Use exact allocation for known counts.

Stable payload blocks behave differently. The first mapping allocates a
block. Smaller blocks can roughly double block allocations for dense
collections, and [growth replaces the directory](../../foundation/memory/memory_token.hpp#L712)
when the block count changes. Lowering only initial metadata leaves the
first payload block unchanged. Preserve the [zero hint default](../../foundation/memory/memory_token.hpp#L263)
and power-of-two mapping when admitting explicit 16.

### Review transports separately

[TQueue](../../foundation/threading/transports/TQueueTransport.hpp#L73)
derives its minimum from the vector constant and calls the vector growth
policy (656–661). [Fixed initialisation](../../foundation/threading/transports/TQueueTransport.hpp#L545)
conditions all three buffers. A request for 16 currently yields 32 per
buffer. A shared floor change would yield 16 and could change when a
producer sees pressure or discards work. Growable initialisation also
uses the conditioned initial capacity in setting its maximum (577–597).

Preserve 32 independently for the queue, including non-power-of-two hints
and growth. [TRing](../../foundation/threading/transports/TRingTransport.hpp#L68)
and [TOwning](../../foundation/threading/transports/TOwningTransport.hpp#L71)
already have independent 32 minima. Check [Host module FIFO](../../host/runtime/execution/module_pipes.hpp#L93)
separately. It uses the vector policy for backing growth and has an explicit
admission limit. Keep that limit and verify behaviour on allocation failure.

Before changing the floor, lock down observed [queue behaviour](../../tests/test_suites/TQueueTransport_test_suite.cpp#L305)
for fixed and growable requests, zero, 16, non-powers, explicit maxima,
full, discard, drain and retry. Check actual capacities independently of the
constant under test. Consider any transport retuning in a separate review.

For containers, compare 0, 1, 16, 17, 24, 25, 32 and 33 on Win32 and x64,
including bulk requests, smaller maxima, slot reuse, stable addresses,
failed replacement and context accounting. Measure allocation calls,
overlapping peak bytes and post-drain storage. Revisit the
[policy expectation](../../tests/test_suites/CMemoryToken_test_suite.cpp#L206)
and contracts for [movable slots](../containers/MovableSlots.md#elements-and-ownership),
[ordered collections](../containers/TOrderedCollection.md#storage-and-stability) and
[unordered collections](../containers/TUnorderedCollection.md#storage-and-stability) alongside
any approved change. No speedup or net memory saving has been measured.

## Smaller, independent opportunities

| Source | Proposed check or change |
| --- | --- |
| [Audit validation](../../rendering/runtime/vulkan/audit/vulkan_audit_report.cpp#L776) | Share the association calculation using identity fields. Avoid reconstructing full device and association vectors. Retain independent validation of the reported associations. |
| [Queue inventory](../../rendering/runtime/vulkan/audit/vulkan_audit_query.cpp#L559) and [invalidation](../../rendering/runtime/vulkan/audit/vulkan_audit_query.cpp#L698) | Allocate only the selected legacy or extended representation. Release disposable extension and queue scratch at terminal capture once unused. Keep pinned selection facts. |
| [Heap comparison](../../rendering/runtime/vulkan/baseline/vulkan_baseline_compare.cpp#L1596) | Use a local array bounded by validated `VK_MAX_MEMORY_TYPES`. Preserve sorting, multiplicity and work charging. |
| [First baseline](../../rendering/runtime/vulkan/baseline/vulkan_baseline_compare.cpp#L2214) | Consider skipping sort indexes and sorting when there is no previous report. Complete required inspection and check diagnostics and limits first. |
| [Shader definitions](../../rendering/runtime/shader/shader_compiler.cpp#L843) | Reuse temporary bytes after arguments and provenance have been copied. |
| [Compute buffer](../../rendering/runtime/vulkan/compute/vulkan_compute_buffer.hpp#L84) | Remove write-only `m_bound` bookkeeping. |

For known-size [compiler artifacts](../../rendering/runtime/shader/shader_compiler.cpp#L1003),
[runtime derivatives](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_artifact.cpp#L865),
[codec outputs](../../rendering/runtime/texture/basis_codec.cpp#L259) and
[audit copies](../../rendering/runtime/vulkan/baseline/vulkan_baseline_report.cpp#L62),
prefer exact allocation and publish the logical size after a complete write.
Check failure paths, output equality, 16-byte shader alignment and baked-block
alignment. Avoid zeroing bytes immediately overwritten in full.

## Boundaries and review order

Preserve [memory routing](../memory/memory_subsystem.md) and
[container context rules](../containers/memory_contexts.md). Backing and
contained objects can capture different contexts. Moves transfer existing
attribution. The [batch runner](../../host/runtime/workers/batch_pool.cpp#L155)
installs the submitting context. Verify settled [worker destruction](../../rendering/runtime/render_worker.hpp#L90)
and empty attribution before [module unload](../../host/module/bound_module.cpp#L217).

Keep independent report snapshots and explicit [pipeline custody](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_consumer.cpp#L251),
[compute handback](../../rendering/runtime/vulkan/compute/vulkan_compute_prep.cpp#L220),
[buffer cleanup](../../rendering/runtime/vulkan/compute/vulkan_compute_buffer.cpp#L359) and
[presentation retirement](../../rendering/runtime/vulkan/session/vulkan_session_native.cpp#L346).
CPU object destruction cannot prove GPU or presentation completion. Keep
unresolved native use protected. Defer pooling until repeated workloads
justify its memory-type, coherency and retirement costs.

Review withdrawal independently, then stage ownership, fixed members and
private instances. Decide incomplete-type support before migrating either
opaque owner. Review transport isolation before any shared capacity change.
Measure direct job storage separately from capacity changes so their costs
can be distinguished. Take scratch reductions individually against unchanged
semantic evidence, failure behaviour and work budgets.
