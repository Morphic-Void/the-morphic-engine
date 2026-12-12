# Rendering consolidation 2 — Platform and Vulkan report schemas

**Direction accepted by Ritchie, 12 December 2026.** This review follows the
[first Rendering consolidation](rendering_consolidation.md) at `32ed2636`.
It records three decisions and the first implementation review. Further work
requires separate instruction. The [Platform](../modules/platform_report.md)
and [Rendering](../modules/rendering_vulkan.md) references describe the current
contracts.

## Accepted decisions

1. **Prefer generated schema-compatible structures for report data.** Use
   explicit projections where the native representation differs. Give readers
   and writers the same source for field order, types and physical layout.
2. **Start typed serialisation on the existing authored-document path.** Prove
   the interface with both producers before deciding whether direct binary
   construction would justify changes to ownership or Host processing.
3. **Investigate combined reports separately using Foundation's `copy_data`.**
   Compare it with the current export and merge path before selecting a
   production implementation.

Keep [operational discovery](../../rendering/runtime/vulkan_selection_peer.cpp)
independent of report construction, publication, comparison and storage.
Explicit selection from a current audit can still pin its typed facts and
device map. Baseline adoption leaves running resources in place.

## First set — read an already bound report

**Coordinator review complete, 12 December 2026.** Combined capture now
borrows the checked Platform view for strict standalone validation.
[`TDataRecordReader`](../../foundation/schema/data_block_view.hpp) retains
the binding identity and the actual declaration index established during
[definition comparison](../../foundation/schema/types/type_compatibility.hpp).
Baseline comparison takes validated reports so the readers stay with their
views. The caller still pairs each generated C++ type with its canonical
name. The reader cannot infer C++ member correspondence from size and
alignment. Authoring, stored bytes and operational selection are unchanged.

On the 36,624-byte fixture, borrowed validation saved 95 allocation requests
on each architecture, totalling 142,712 bytes on x64 and 141,236 on Win32.
These are cumulative requests. Peak storage and elapsed savings remain
unmeasured. The implementation compared 28 pre-edit baseline summaries per
architecture with unchanged results. The large x64 fixture replayed on
Win32 with the same 2,049 differences and 3,181,130 work credits.

Review made the Host concurrency test's low word explicitly 32 bits and
moved deliberate LUID corruption to a separate copy. The full x64 Release
solution rebuild, subsequent incremental build and Win32 Release test build
had zero warnings and errors with the original project settings. Rebuilding
Core alone had left LNK4020 warnings in consumers. If they recur, rebuild
the consuming projects too. Final focused checks passed on each target
with 91,423 HostPump assertions and 2,269 Vulkan audit assertions across
`section`, `ownership`, `baseline-invalid-0` and `baseline-changes-0`.

### Agreed brief

Scope this to one implementation chat, followed by coordinator review and any
corrections. Keep the two changes independently reviewable. Use the existing
writers and fixtures as a stable source of observations throughout this set.

1. **Reuse the Platform binding during combined capture.** In
   [`CAuditCapture::progress`](../../rendering/runtime/vulkan_audit_capture.cpp),
   pass the already bound view to full-report validation. Share the existing
   traversal with the entry point that binds its own view. Retain standalone declaration,
   root and collection rules. Calling `begin_section` would admit extra content.
   Keep the view and acquisition alive through the last read, including on
   cancellation, and clear validation before clearing the view.
2. **Read selected generated records through one Foundation operation.** Try
   `PlatformDisplayModeValue` in Platform validation, `VulkanAuditAssociation`
   in audit validation and the corresponding reads in baseline comparison.
   These exercise nested values, a fixed byte array and repeated reads in two
   consumers. Keep independently recomputing the expected adapter match.
   Leave operational limits, header ingestion, unrelated scalar reads and the
   remaining record migrations alone.

Use the existing canonical definition checks at admission. Associate the
expected generated type with the actual declaration in that binding. Keep
view ownership, generation and extent checks on access. Avoid per-row name
resolution, allocation or repeated definition comparisons. A failed read must
leave its destination unchanged. If the two records require a general registry,
another member inventory or changes to the stored layout, pause the typed
portion for discussion and assess the binding change independently.

### Evidence to bring back

- Compare owned and borrowed standalone validation on the same valid and
  malformed reports. Include a combined block that passes section validation
  but fails standalone admission. Exercise cancellation and grant release.
- Cover a same-sized wrong type, a changed definition under the same name,
  foreign and stale views, and failed reads. Check mode qualifiers, distinct
  LUID bytes, ambiguous matches and unchanged baseline differences on x64 and
  Win32. Reuse the focused fixtures linked below.
- Demonstrate one source binding for capture and standalone traversal. Compare
  binding and traversal cost on the same input and build, separating measured
  timings or allocations from conclusions based on the code. Keep export and
  final combined-result validation separate in that accounting.
- Show what disappeared and what callers now need to maintain. Trace a field
  change for each record. Report any remaining duplicate mappings, extra work
  per row and limitations of the evidence.

### Stop and reassess

After review, classify the remaining findings as resolved, obsolete, worth
trying next or deferred. Agree whether another single implementation pass
would remove a material cost or source of drift. Repeat this review after
each authorised set and stop when the likely gains are marginal.

The leading candidates for reconsideration are complete reference-free
authoring on the current Host path, including `VulkanAuditBounds`, and the
independent baked-composition experiment below. Neither belongs to this first
set. Keep references, direct binary construction, broad generation changes
and a general declaration importer outside it as well.

## Findings at the start of the review

### Platform already has typed report data

The [canonical declarations](../../framework/platform/report_types.inl) drive
the [generated layout](../../framework/platform/report_layout.inl).
[`write_report_layout`](../../tools/schema_reference_fixture.cpp) calls
`schema::generate_cpp` for both reports and adds size, alignment and offset
assertions. [Windows capture](../../platform/native/windows/report_windows.cpp)
translates CCD, GDI and DXGI observations into the generated header and nine
record vectors in [`SReportCandidate`](../../platform/runtime/report_candidate.hpp).
Text IDs refer to capture-local strings. Ranges describe intended rows.

[`compact_list`](../../platform/runtime/report_candidate.cpp) sorts and
deduplicates mode values and shares identical complete lists in equivalent
contexts. In the same file, `logical_value` reads scalar bytes, looks up enum
labels, walks structures, unpacks Boolean fields and authors text and named
spans. `CReportAuthor::append_batch` pairs the vectors by position with
[`k_collections`](../../framework/platform/report.hpp) and emits up to eight
rows per call. A typed collection binding could associate each vector with
its declared element and collection name directly.

[`CReportCapture::prepare_schema`](../../platform/runtime/report_capture.cpp)
retains a declaration asset per installation and keeps separate local resolved
types with their source. Each capture transfers an owned instances/data tree.
Host uses `compose_roles` to combine it with the declarations and bake an
independent block. The [Framework validator](../../framework/platform/report_validation.cpp)
checks the returned block under acquisition before facility publication.
Platform owns capture identity, limits, evidence, topology, knownness and
catalogue sharing. Those checks remain independent of the author.

### Vulkan has two different mapping approaches

[`CAuditQuery`](../../rendering/runtime/vulkan_audit_query.cpp) collects
[`SAuditFacts`](../../rendering/runtime/vulkan_audit_query.hpp) separately
from native device handles. The [reviewed mapping](../../rendering/runtime/vulkan_audit_members.def)
covers 202 members in 12 native structures. It drives native checks, the
`mapped` writers and the [schema generator](../../tools/generate_vulkan_audit_schema.py).
Keep its explicit choices for `VkBool32` to `b8`, `size_t` to `u64`, finite
floats, fixed arrays and bounded character data. Exclude `sType` and `pNext`.
Memory heaps and types use the reported counts and separate collections.

The generator also declares engine-owned records. Despite the available
[generated layout](../../rendering/runtime/vulkan_audit_layout.inl),
[`author_audit`](../../rendering/runtime/vulkan_audit_report.cpp) repeats their
order in positional `CRow` calls. In the same file, `audit_facts` and
`validate_audit_body` extract many fields by name. Collection names, target
types and enum labels also recur across authoring and validation.

### Three records for evaluating reads and writes

| Record | Current writing and ingestion | What should remain local |
| --- | --- | --- |
| `VulkanAuditBounds`, 28 bytes | Seven ordered `limits.add` calls and seven named `scalar` reads. Swapping two unsigned values can leave a well-formed report. | Operational defaults, projection from `SAuditLimits`, `valid()` and checks against observed counts. |
| `VulkanAuditAssociation`, 24 bytes | Writer builds an eight-byte LUID array. Reader extracts each scalar and traverses the array with `audit_bytes`. | Match devices to adapter evidence, distinguish unavailable, absent and ambiguous matches, and recompute the expected association on validation. |
| `PlatformDisplayModeValue`, 52 bytes | Platform already walks the generated record. Rendering later rewrites its exported named members into positional arrays. | Native qualifiers, knownness, refresh interpretation, exact compaction and comparison policy. |

For bounds, the intended shape is one complete-record write from a generated
value and one complete-record read into that same type. If the operational
type differs, assign the report fields by name in one projection. Generating
the layout removes the second ordering decision. It cannot tell whether an
observation was populated correctly. Use distinct nonzero fixture values.

For modes, adding an eighth member currently exceeds the seven-child limit in
[`mode_members`](../../rendering/runtime/vulkan_audit_report.cpp). Removing
the rewrite would remove that restriction. A seventh knownness bit also
affects `mode_fields`, the API-specific `baseline_fields`, `known_bit` and the
64-entry mask histogram. Use generated masks where possible and review the
meaning of the new fact separately.

## What Foundation can supply

The [selection traversal](../../foundation/schema/values/instance_selection.cpp)
already knows about complete values, structures, fixed-array strides, bit
fields and reference decoding. The [scalar codec](../../foundation/schema/values/value_codec.cpp)
handles widths and enum labels. Investigate reusing that traversal behind a
small typed operation. Existing `export_selection` emits named structures and
checks faithful reconstruction with `check_alternative`. Preserve those export
guarantees and account for Platform's positional input and work budget.

On ingestion, compare Framework's `read`, audit's `scalar`, baseline's
[`row_value`](../../rendering/runtime/vulkan_baseline_report.cpp) and
[`read_row`](../../rendering/runtime/vulkan_baseline_compare.cpp).
[`CDataBlockView`](../../foundation/schema/data_block_view.hpp) already checks
owner and generation and exposes bounded bytes. After matching the expected
definition, copying into a live, trivially copyable generated record is a
simple starting point. Equal size alone cannot establish correspondence.
Keep text and span lookups tied to the bound view.

The first set removed the duplicate Platform binding in
`CReportValidation::begin`. Its borrowed full-report entry point retains
standalone rules. `begin_section` deliberately allows unrelated declarations.
Also consider
retaining canonical audit declarations with their backing across validations
if repeated parsing proves material.

## Can the combined path avoid reconstructing Platform?

[`CAuditCapture::progress`](../../rendering/runtime/vulkan_audit_capture.cpp)
checks the acquired provider, revision and capture. A current read may carry
an older successful observation with status from a later failed attempt.
A refresh grant must identify its successful completed capture. Rendering
validates the source, computes associations, calls
[`export_data`](../../foundation/schema/blocks/data_export.cpp), promotes the
result, rewrites mode rows and releases the acquisition. Host processes
`merge_two` for combined input or `existing` for Vulkan alone. Rendering
validates the result and retains independent caller and current storage.

Try baking the Vulkan contribution with the calculated associations and
provenance, then combining it with the protected Platform block through
[`copy_data`](../../foundation/schema/blocks/data_copy.cpp). It merges type
catalogues, imports selected roots and dependencies, copies selections and
relocates text and collection IDs. It also reloads sources, allocates staging
and checks the result. Keep logical export for inspection.

Before choosing that path, establish all of the following.

- Retain every required entry, shared range and mode association. Validate the
  final combined report independently. A Vulkan fragment claiming successful
  Platform capture is incomplete until the Platform section is present.
- Compare holding the acquisition across the Vulkan bake with taking an
  independent snapshot. Clear every borrowed view before release. Include
  retirement delay and peak concurrent storage in the comparison.
- Preserve cancellation, work limits, failure diagnostics and service
  responsiveness. Decide how failed source preparation differs from failed
  final composition. Today a failed source export can yield a Vulkan report
  with failed Platform status.
- If direct composition costs too much, consider emitting positional complete
  records during logical export to remove the mode rewrite alone.

## Later options and boundaries

**Text and spans.** A capture string ID or range is meaningful only in its
source context. Let the producer resolve it to logical text or a named target
and range. Let Foundation intern strings and assign destination IDs. Preserve
absent, present-empty and populated values. Reuse
[reference construction](../../foundation/schema/blocks/reference_construction.cpp)
and [runtime baking](../../foundation/schema/document/schema_runtime.cpp).

**Direct construction.** [Live bulk capture](../../foundation/schema/live_bulk_data.hpp)
already supports reference-free bytes and writable storage.
[`CDataBlockEdit`](../../foundation/schema/data_block_edit.hpp) accepts logical
inputs for reference-aware edits. The [Host request](../../framework/assets/schema_messages.hpp)
accepts owned trees or retained schema documents. Any new route for binary
collections must settle ownership, metering and cancellation across that
handoff. A borrowed vector cannot survive destruction of its candidate.

Check widths, offsets, alignment, array stride, byte order, padding and object
lifetime before copying or constructing in place. Clear unused storage for
deterministic output. The [block format](../schema/common-binary-block.md)
allows internal payload padding. Block alignment alone does not establish
typed access to arbitrary nested bytes. Keep the initial format unchanged.
Any later contract change follows the [pre-release policy](../../AGENTS.md),
including final version 1 markers, removal of transitional paths, rebuilds,
regeneration and validation. Reused version numbers cannot prove layout.

**Persistence and comparison.** [Baseline loading](../../rendering/runtime/vulkan_baseline_report.cpp)
owns disk bytes, binds them, checks status widths before narrowing and
validates historical provenance. Its metered, aligned `copy_audit_block` is a
candidate for a Foundation exact-copy helper. Preserve the
[stable report slots and save protocol](../../rendering/runtime/vulkan_baseline.cpp),
including unresolved reads, rejection evidence and uncertain saves. Allocation
failure cannot establish corruption. Keep the [502 field classifications](../../rendering/runtime/vulkan_baseline_fields.def)
and domain comparison rules. Compaction compares exact mode representations.
Comparison can reduce equivalent rational refresh rates and must preserve
unknown facts and ambiguous identities.

**Declaration ingestion and shaders.** The [native inventory](../../tests/vulkan_audit/field_inventory.py)
already checks selected pinned header declarations independently. Revisit a
general [source importer](schema_follow_on.md#earlier-source-ingestion-direction)
when another consumer needs it. [Pipeline preparation](../../rendering/runtime/vulkan_pipeline_prep.cpp)
uses source bundles and fixed recipes. [Shader reflection](../../rendering/runtime/shader_reflection.cpp)
derives declarations from SPIR-V. Preserve independent original/runtime
[physical checks](../../rendering/runtime/vulkan_pipeline_artifact.cpp).
The [fixture bundle reads, artifact dumps and compute JSON](../../rendering/runtime/vulkan_prep.cpp)
serve test evidence. They do not establish a production persistence contract.

## Evidence for reassessment

The [recorded x64 Release sample](../modules/rendering_vulkan.md#consolidation-evidence-on-12-december-2026)
had 790 modes, an 83,712-byte report and an 89.668 ms schema round trip.
That interval includes scheduling and result delivery. It cannot predict a
copying saving. Measure authoring, export, promotion, composition, baking and
validation separately, alongside work credits, peak storage, acquisition
duration and longest worker turn. The Win32 baseline author/export/merge
timeout remains unresolved. Comparison replay alone cannot qualify it.

Use the [Platform fixture](../../tests/support/report_fixture.hpp),
[audit ownership cases](../../tests/vulkan_audit/ownership.cpp),
[baseline cases](../../tests/vulkan_audit/baseline.cpp) and
[classification inventory](../../tests/vulkan_audit/baseline_inventory.py).
Check malformed and reordered declarations, same-width field swaps, Win32 and
x64 conversions, empty and shared references, and results after source release.
Compare logical observations and baseline outcomes across both paths. Exercise
allocation failure, cancellation and stale acquisitions. Verify that failure
preserves previous publications and leaves operational selection independent.
