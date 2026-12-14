# Rendering consolidation 2 — Platform and Vulkan report schemas

**Direction accepted by Ritchie, 12 December 2026.** This review follows the
[first Rendering consolidation](rendering_consolidation.md) at `32ed2636`.
The [Platform](../modules/platform_report.md) and
[Rendering](../modules/rendering_vulkan.md) references describe the current
contracts. The first set landed in `0db93391` after the separate Host test
warning fix in `dc3ba04e`.

**Production design accepted by Ritchie, 12 December 2026.** The
[third set](#third-set--evaluate-snapshot-ownership-and-scheduling)
established the tradeoffs. The [fourth set](#fourth-set--implement-snapshot-composition)
replaced export and merge (A) in `002348a4` with independent snapshot composition (C)
for all combined reports. Rendering uses the existing Host service and
composes synchronously in a dedicated RenderPrep phase.

**Concluded by agreement with Ritchie, 13 December 2026.** The
[fifth set](#fifth-set--bind-collections-and-share-reference-writing) landed
in `eacdaff2`. The [sixth set](#sixth-set--evaluate-typed-authoring)
established where typed authoring earns its cost. The
[seventh set](#seventh-set--share-platform-value-construction-and-protect-vulkan-mappings)
completed the production changes in `85c72152`. All four production sets
passed schema coordinator review.

## Independent Rendering review

**Approved on 13 December 2026.** The independent review of
`32ed2636..85c72152` found no blocking defects or required corrections.
The report consolidation is complete through set 7. Sets 2, 3 and 6 were
controlled evaluations. The original briefs and early findings below are
historical.

| Change | Reviewed behaviour |
| --- | --- |
| `dc3ba04e`, separate Host test fix | The low-word complement is explicitly 32 bits. Host runtime behaviour is unchanged. |
| `0db93391`, set 1 | [Strict Platform validation](../../framework/platform/report_validation.cpp) borrows an already bound view. [Typed reads](../../foundation/schema/data_block_view.hpp) require the admitted definition, actual type, owner and view generation for mode and association records. |
| `002348a4`, set 4 | [Capture](../../rendering/runtime/vulkan/audit/vulkan_audit_capture.cpp) releases the Platform grant after an aligned snapshot. Host bakes only Vulkan. [Multi-source repacking](../../foundation/schema/blocks/data_copy.cpp) preserves all roots and relocates references. [Payload placement](../../foundation/schema/blocks/data_candidate.cpp) follows the grouped description when sources revisit a type. |
| `eacdaff2`, set 5 | [Platform bindings](../../framework/platform/report_collections.def) prevent same-size vector swaps. [Logical reference writing](../../foundation/schema/values/reference_value.hpp) retains absent, empty and targeted values. [Vulkan admission](../../rendering/runtime/vulkan/audit/vulkan_audit_report.cpp) verifies ranges once and checks ownership and exact coverage. |
| `85c72152`, set 7 | [Complete-value construction](../../foundation/schema/document/data_reconstruction.cpp) serves bulk import and [Platform authoring](../../platform/runtime/report_candidate.cpp). Vulkan keeps positional writing with explicit enum mappings. Independent tests check field meanings and failure paths. |

**Publication and failure boundaries.** RenderPrep validates the exact Platform
grant and computes associations while the acquisition protects the source.
If Platform preparation fails, a Vulkan-only report can still carry the
failed Platform status. The incomplete Vulkan contribution stays private.
Failure during composition, final admission or publication preserves the
prior current report. The caller and current report own separate copies.
Regression cases cover stale replies, cancellation and cleanup through
quiescence. Operational device selection remains independent. The Host
request, schemas, stored layouts and work allowances are unchanged. Repacking
can preserve internal padding that the old path cleared without changing
logical observations.

**Evidence and tradeoffs.** In the [snapshot evaluation](#third-set--evaluate-snapshot-ownership-and-scheduling),
tracked x64 construction peak fell from 4.97 to 1.48 MB at 790 modes.
The [production schedules](#fourth-set--implement-snapshot-composition)
showed shorter gaps between RenderPrep turns at 790 modes and longer gaps
at two modes. Ritchie accepted that cost for infrequent reports. Synchronous
composition can delay Prep work and cancellation. Concurrent frame timing
and worst-case latency remain unmeasured. Native checks cover one Windows
machine and driver. See [production qualification](#production-qualification)
for the final tests, matched exports, work thresholds and timing limits.

The independent review checked the saved results of 116 focused Release
processes, both generated layouts on x64 and Win32, and the native capture
and acquisition records. All 56 logical export pairs matched on disk. The
54 minimum work thresholds and the comparison observations also matched
between the set 7 control and final builds. Git ignores the local evidence
directories. The regression cases and recorded results accompany the source.
See [remaining opportunities](#remaining-opportunities) for deferred work.

## Accepted decisions

1. **Prefer generated schema-compatible structures for report data.** Use
   explicit projections where the native representation differs. Give readers
   and writers the same source for field order, types and physical layout.
2. **Start typed serialisation on the existing authored-document path.** Prove
   the interface with both producers before deciding whether direct binary
   construction would justify changes to ownership or Host processing.
3. **Combine complete baked contributions in Foundation.** The
   [second set](#second-set--compare-combined-report-construction) tested
   `copy_data` with explicit roots. Expose complete multi-source repacking
   so each producer can evolve its own authoring independently.

Keep [operational discovery](../../rendering/runtime/vulkan/device/vulkan_selection_peer.cpp)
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

### Original first-set brief

Scope this to one implementation chat, followed by coordinator review and any
corrections. Keep the two changes independently reviewable. Use the existing
writers and fixtures as a stable source of observations throughout this set.

1. **Reuse the Platform binding during combined capture.** In
   [`CAuditCapture::progress`](../../rendering/runtime/vulkan/audit/vulkan_audit_capture.cpp),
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

## Second set — compare combined report construction

**Evaluation and coordinator review complete, 12 December 2026.** Test-only
experiment at `0db93391`. No production change. The three paths used the same
controlled Vulkan observations, independently resolved Platform declarations,
strict borrowed validation, associations and provenance.

| Path | Construction | Disposition after set 2 |
| --- | --- | --- |
| A | Export Platform, promote, rewrite modes positionally, merge with authored Vulkan and bake. | Keep as the production reference. |
| B | As A, passing named modes straight to the merge. | Reject as a replacement. The 1,025-mode case exceeded the existing work allowance. |
| C | Bake and generically bind a private Vulkan contribution. Combine both protected blocks with `copy_data`, explicitly rooting every instance and collection. | Preferred candidate for integration assessment. |

### Measured costs

Release elapsed milliseconds, median of six rotating samples after warm-up.
Each successful run includes binding and validating the Platform source,
construction, source release, independent final admission and separate caller
and current copies. Fixture construction, live scheduling and queueing are
excluded. C held the original source through composition. The proposed
snapshot cost is **not included**.

| Target | Platform modes | A | B | C |
| --- | ---: | ---: | ---: | ---: |
| x64 | 2 | 47.58 | 47.36 | 56.11 |
| x64 | 257 | 104.35 | 102.88 | 57.14 |
| x64 | 1,025 | 299.70 | Rejected | 56.93 |
| Win32 | 2 | 54.39 | 53.87 | 64.08 |
| Win32 | 257 | 115.80 | 115.10 | 64.91 |
| Win32 | 1,025 | 334.28 | Rejected | 67.27 |

At 1,025 modes on x64, A spent 74.77 ms exporting, 12.49 ms promoting,
66.56 ms rewriting and 124.80 ms merging and baking. C spent 13.69 ms
baking Vulkan, 1.41 ms binding it and 26.58 ms copying. These are individual
stage medians. Both paths still author Vulkan and validate the final report.

Separate allocator runs exclude the pre-existing source and facts. Peak
means simultaneously live bytes tracked by the test context.

| Target and modes | Requests A / C | Cumulative bytes A / C | Peak bytes A / C |
| --- | ---: | ---: | ---: |
| x64, 2 | 1,406 / 1,949 | 5,695,632 / 6,370,216 | 1,237,552 / 1,057,560 |
| x64, 1,025 | 2,530 / 1,949 | 56,278,992 / 6,701,096 | 5,536,048 / 1,270,168 |
| Win32, 1,025 | 2,530 / 1,949 | 55,764,276 / 6,239,472 | 5,477,032 / 1,226,472 |

At 1,025 modes B exceeded 4,194,304 work credits on both targets. Downward
probes on x64 found minimum admitted limits of 1,537,342 for A's export and
3,177,059 for merge/bake, against 615,793 for C's bake and 1,518,864 for
copy. These are separate operation limits. They do not measure total work.

### Correctness and limits of the evidence

- Successful routes produced matching logical exports across repeats and
  architectures. C matched the union of both inputs, including declarations,
  selections, shared ranges, mode qualifiers, text, absent and empty values,
  associations and provenance. The authors omit empty groups. The generic
  baker rejected an explicit zero-row collection.
- The fragment alone failed final admission. Remapped IDs, reordered
  catalogues and equivalent rational refresh rates gave no differences.
  Large changed reports gave 2,049 differences on both paths. Comparison
  used 3,181,130 credits on A and 3,179,138 on C.
- Focused limit, allocation failure and fallback probes passed. Generic
  copy carried an invalid raw enum that export rejected. Standalone and
  final semantic validation both rejected it. A changed padding byte passed
  both gates. Preserve semantic checks and review persisted padding separately.
- The full Win32 Release two-report A case passed. The original full Debug
  case timed out twice at 30 seconds, including an idle retry. The reduced
  257-mode case passed. Single Debug constructions and earlier comparison
  replay leave the full Debug schedule unqualified. The initial Win32
  Release build reported five C4244 warnings in external Basis Universal.

Local evidence under `build/schema-composition-set2/` is ignored by Git.
`commands.txt` records reproduction steps and binary identities. `set2.inl`
extends an isolated copy of [the baseline fixture](../../tests/vulkan_audit/baseline.cpp).
`summary.py` produced `stages.csv`. `compare.py` checked the per-case
exports and recorded `observations.txt`. The figures above preserve the
decision evidence independently of that local directory.

## Third set — evaluate snapshot ownership and scheduling

**Evaluation and coordinator review complete, 12 December 2026.** The
test-only prototype at `0db93391` compared A, C holding the source through
composition, and C taking an independent snapshot (S in the evidence).
Snapshot C transfers the admitted local result to the caller and still
copies the current publication. Held C makes both copies.

### Construction and storage

Release elapsed milliseconds, median of six rotating samples after warm-up.
The 790-mode case approximated the earlier Windows inventory with one device,
298 extensions, 16 layers and six queues. It produced 148,208 bytes. The
other cases used the smaller Vulkan inventory from set 2.

| Target | Modes | A | Held C | Snapshot C |
| --- | ---: | ---: | ---: | ---: |
| x64 | 2 | 47.72 | 55.10 | 56.16 |
| x64 | 790 | 251.04 | 70.03 | 70.34 |
| x64 | 1,025 | 295.94 | 58.24 | 58.69 |
| Win32 | 2 | 56.34 | 67.08 | 68.31 |
| Win32 | 790 | 275.15 | 80.58 | 81.28 |
| Win32 | 1,025 | 326.29 | 65.56 | 66.47 |

On representative x64 input the snapshot took 0.08 ms to copy and 1.03 ms
to rebind. Local source retention fell from 124.97 ms on A and 58.49 ms on
held C to 1.40 ms on snapshot C. Separate allocator runs measured cumulative
construction requests of 40.75 MB on A and 8.53 MB on snapshot C, with peaks
of 4.97 and 1.48 MB. These figures exclude the existing source and facts.
Tracking Host and Prep together, including the prior current report and both
provider generations, gave peaks of 5.99 and 2.50 MB.

### Service behaviour and decision

The controlled schedules used the Host asset service, one native conditioning
worker, controlled Platform grants and retirement, a 2 ms dispatch delay and
3 ms of reply pressure. These individual observations include protocol work.
They are separate from the construction medians.

| 790 modes, elapsed ms | x64 A | x64 snapshot C | Win32 A | Win32 snapshot C |
| --- | ---: | ---: | ---: | ---: |
| Longest gap between Prep turns | 117.06 | 29.45 | 129.27 | 36.10 |
| Host worker execution | 100.42 | 20.96 | 120.88 | 23.93 |
| Platform grant to retirement | 121.31 | 4.21 | 133.62 | 4.65 |

At two modes the longest Prep gap rose from 10 to 27 ms on x64 and 12 to
33 ms on Win32. Copy runs synchronously. At 790 modes a cancellation signal
during copy took 26.6 ms on x64 and 31.5 ms on Win32 to reach quiescence.
Shutdown took 26.4 and 33.2 ms respectively. These samples give no upper bound.

Reports are infrequent, typically at startup, recovery, substantial change
or requested re-audit. Ritchie accepted the small-report cost in return for
simpler ownership and the gains on representative inputs. The
[Rendering session](../../rendering/runtime/vulkan/session/vulkan_session_owner.cpp) can
advance frames using installed resources without per-frame Prep replies.
New resources, control and completion handling on Prep may wait. Batch
submission can run inline and would need completion routing. Extending Host
would change its processing and ownership contracts. Neither is justified
by the current evidence.

Logical exports matched across routes and architectures. Changed baselines
gave 1,579 differences at 790 modes and 2,049 at 1,025. The probes exercised
replacement, stale replies, cancellation, shutdown, late success, forced
failures and prior publication. An early shutdown needed two further turns
to settle a busy native access return after the capture result.

The final focused Release logs passed for 65 x64 and 49 Win32 cases. Final
builds were warning-free. Live native refresh, concurrent frame timing and
the full Win32 Debug schedule remain unqualified by this experiment.
Local evidence in `build/schema-composition-set3/` is ignored by Git.
`commands.txt` describes reproduction and case names. `stages.csv`,
`service.csv`, `credits.csv` and `observations.txt` record the results.

## Fourth set — implement snapshot composition

**Coordinator review complete, 13 December 2026.** The production changes
in `002348a4` preserve Vulkan-only reporting, operational selection,
the Host message contract and stored report layouts. The
[capture reference](../modules/rendering_vulkan.md#capture-limits-and-storage)
accounts for the twelve separately bounded operations, overlapping owners
and cleanup retries. The experimental credit split was discarded.

The new multi-source `repack_data` overload exposed a locator ordering defect
in the [shared publisher](../../foundation/schema/blocks/data_candidate.cpp).
Contributions can revisit a type after another group. Payload placement now
follows the grouped description while keeping entry indices stable for
references and parents. The [regression case](../../tests/test_suites/SchemaReference_validation_cases.cpp)
checks overlapping ranges and an unreferenced collection after releasing
the sources.

### Production evidence

- Final x64 and Win32 Release solution builds and the Win32 Debug test build
  had zero warnings and errors. On each Release target 63 focused cases
  passed 80,745 assertions. A separate 35 controlled worker schedules passed
  on each target. Logical exports matched the combined inputs and the set 3
  observations after accounting for capture identity and times.
- The Win32 Debug `baseline-bounds-1` case authored and independently
  validated two 131,960-byte reports containing 1,025 modes each. Comparison
  found 2,049 differences using 3,179,138 credits. The run finished in
  19 seconds under the unchanged 30-second watchdog. The earlier timeout
  applied to path A. The new run included authoring. The separate limit
  injection case also passed.
- Native current and refresh capture passed on x64 and Win32 with 790 modes
  and balanced acquisitions. The x64 native schema shutdown case exercised
  a Vulkan-only request.

In the controlled 790-mode service case the longest observed gap between
Prep turns was 28.64 ms on x64 and 34.27 ms on Win32, compared with 117.06
and 129.27 ms on A. Tracked service peaks were 2.50 and 2.43 MB. At two
modes the gaps increased from 10.27 and 11.73 ms to 26.36 and 33.88 ms.
These are individual observations. Concurrent live frame timing remains
unmeasured. Reproduction commands, observations, service traces and native
and Debug results are local to `build/schema-composition-set4/`.

### Accepted implementation brief

### Foundation and ownership

1. Expose complete multi-source repacking, preferably as a small overload
   of [`repack_data`](../../foundation/schema/data_copy.hpp). Share the
   existing preparation, [`CDataCopy::all`](../../foundation/schema/blocks/data_copy.cpp)
   and publication code with the single-source operation. Keep explicit
   root selection available through `copy_data`. Test repeated backing,
   distinct sources with conflicting names, compatible and conflicting types,
   empty domains, shared dependencies and failure with an empty destination.
2. In [`CAuditCapture`](../../rendering/runtime/vulkan/audit/vulkan_audit_capture.cpp),
   strictly validate the exact Platform grant and compute associations under
   protection. Take an aligned owned snapshot using
   [`copy_audit_block`](../../rendering/runtime/vulkan/baseline/vulkan_baseline_report.cpp).
   Clear validation and borrowed views before release. Settle release and
   route closure, including retries, then bind the snapshot before authoring.
3. Send only the owned Vulkan document through the existing
   [Host request](../../framework/assets/schema_messages.hpp) with `existing`.
   A successful Platform claim makes this intermediate result incomplete.
   Keep it private, bind it generically under acquisition and combine the two
   blocks synchronously in a separate RenderPrep phase.
4. Clear both input views and discard the owned snapshot. Release the Host
   acquisition and dispose of its temporary asset. Independently bind and
   validate the complete result.
   Clear its views and use [`release_local`](../../foundation/schema/blocks/baked_data_block.cpp)
   to transfer it to the caller. Prepare a separate current copy before
   installing report, provenance, generation, facts and device map together.

### Failure, storage and work policies

- **Failure and cancellation.** Source preparation failures, including
  snapshot copy or rebind, retain the Vulkan-only fallback with failed
  Platform status. Clear the associations, Platform identity and revision.
  Preserve the Vulkan capture identity. Failed
  composition, admission or publication leaves the prior current report
  intact. Preserve local diagnostics separately from Host status. Observe
  cancellation at phase boundaries and before publication. Drain late grants,
  busy releases, disposal and native access returns through quiescence.
- **Padding.** Preserve payload-internal padding on copy as allowed by the
  [block format](../schema/common-binary-block.md). A deliberately inserted
  `0xA5` query padding byte survived save and reload on C. Path A cleared it.
  Both validated and compared equal. Engine producers must initialise unused
  storage deterministically. [Authored construction](../../foundation/schema/document/schema_runtime.cpp)
  already zeroes payloads. Test both ordinary output and the altered byte.
  Avoid an extra clearing traversal or changes to generic copy semantics.
- **Bounded processing.** Retain operation limits and account for the whole
  request, including operation counts, traversal, authoring, attachment,
  source and result sizes, overlapping storage and retries. Avoid repeating
  expensive work on busy delivery. Representative x64 minimum admitted limits
  summed to 5,295,595 credits on A and 3,944,934 on snapshot C. The trial
  split of 4,142,000 credits across nine operations passed the tested sizes.
  These probes establish feasibility only. Keep fixture-specific thresholds
  out of production and distinguish measured consumption from probed limits.

### Removal and acceptance checks

Remove `prepare_platform_modes`, `mode_members`, the promoted Platform tree
and the combined `merge_two` branch in Rendering. Update the
[baseline fixture](../../tests/vulkan_audit/baseline.cpp) and replace
[rewrite tests](../../tests/vulkan_audit/ownership.cpp) with composition and
ownership coverage. Preserve independent logical inspection, including the
[test fixture's Platform export](../../rendering/runtime/vulkan/vulkan_qualification.cpp)
while the grant is protected.

Check current and refresh provenance, semantic rejection, shared ranges,
logical exports and baseline differences after source retirement. Exercise
failure and cancellation around submission, composition and publication under
pressure. Confirm independent caller and current storage. Compare production
costs with set 3 on x64 and Win32. Include the full Win32 Debug two-report
schedule with its existing watchdog and focused native combined capture where
available. Record any outstanding qualification gaps.

Update maintained fixtures and implementation references with the production
change. Follow the [pre-release rules](../../AGENTS.md) for affected contracts.
After coordinator review, reassess shared typed authoring for both producers.
Direct binary construction and further scheduling changes remain separate
decisions.

## Fifth set — bind collections and share reference writing

**Coordinator review complete, 13 December 2026.** No blocking findings.
The implementation preserves the schemas, stored layouts, Host contracts,
snapshot ownership, operational selection, work limits and cancellation
boundaries established through `002348a4`.

- The [Platform list](../../framework/platform/report_collections.def) binds
  all nine candidate vectors and validation tables by member, record, logical
  name and ID policy. Compilation rejected both exchanges of the 28-byte
  adapter and identity vectors. Vulkan uses [twelve descriptions](../../rendering/runtime/vulkan/audit/vulkan_audit_report.hpp)
  throughout authoring and admission. Baseline comparison binds its eight
  tables explicitly. Tests retain independent expectations for all 21 pairs.
- [Foundation](../../foundation/schema/values/reference_value.hpp) constructs
  the reference literals. Producers still interpret local IDs and sentinel
  states. Export retains its metering, unsigned `first` and re-encoding check.
  A targeted zero count still reaches the baker with its target and offset.
- [Vulkan admission](../../rendering/runtime/vulkan/audit/vulkan_audit_report.cpp) checks
  each device ordinal and its seven ranges once. Absolute and recorded bounds
  precede use. Up to 64 checked row views, physical API versions and extension
  slices remain on the stack for the owner checks after the extension scan.
  Exact inventory, independent association checks and the distinction between
  invalid input and exhausted resources remain in force.

Adding a collection still requires storage, ownership, coverage and comparison
decisions. Adding an engine-owned Vulkan field still requires keeping positional
writing in step with the declaration. A future typed writer would have to
reduce that obligation while preserving native projections, semantic checks
and independent test expectations.

### Review evidence

The x64 and Win32 Release runs each passed 42,640 assertions across 33
processes. Three focused Win32 Debug runs passed 10,252 assertions. Final
builds reported zero warnings and errors, with two existing policy diagnostics
suppressed. Native current and refresh captures succeeded on both architectures
with 790 modes. All 46 controlled logical exports matched their pre-change
counterparts byte for byte. Baseline decisions, differences and comparison
work counts also matched.

Controlled 790-mode stage medians in milliseconds from 17 trials per build
and architecture, before and after the change.

| Stage | x64 before | x64 after | Win32 before | Win32 after |
| --- | ---: | ---: | ---: | ---: |
| Platform authoring | 12.876 | 12.258 | 14.938 | 14.928 |
| Platform validation | 0.264 | 0.264 | 0.264 | 0.264 |
| Vulkan authoring | 4.168 | 3.994 | 4.343 | 4.276 |
| Vulkan-only validation | 5.022 | 4.949 | 5.310 | 5.372 |
| Combined validation | 8.788 | 8.554 | 9.116 | 9.251 |

These local measurements exclude service scheduling and composition.
Tracked allocation counts and bytes were unchanged in the four measured
stages. Platform authoring was outside the allocation probe. The small
Win32 validation increases warrant recording alongside the x64 decreases.
One series cannot establish a lasting performance change.
Local evidence in `build/schema-bindings-set5/` includes `commands.txt`,
`review.md`, `exchange.log`, `stages.csv`, `exports.csv` and the case logs.

### Original brief

**Approved by Ritchie, 13 December 2026.** One implementation pass starting
at `002348a4`, followed by coordinator review and corrections. Keep the
three changes independently reviewable. Preserve snapshot composition,
operational selection, schema definitions, stored layouts, Host contracts,
work limits and cancellation boundaries.

### 1. Give each collection one authoritative description

Platform currently pairs [nine collection names](../../framework/platform/report.hpp)
with two independently ordered lists in the
[writer](../../platform/runtime/report_candidate.cpp) and
[validator](../../framework/platform/report_validation.cpp).
`PlatformAdapter` and `PlatformNativeIdentity` both occupy 28 bytes, have
four-byte alignment and begin with an ID. The writer's stride check cannot
detect exchanging their source vectors. The validator also relies on
positions 5 and 7 to skip ID indexing for mode values and bytes.

Bind each candidate vector to its collection through its generated record
type where unambiguous. Make the validator's destination and ID policy
explicit. Preserve the order required for traversal, batching and output
without making position determine identity.

In [Vulkan audit](../../rendering/runtime/vulkan/audit/vulkan_audit_report.cpp), reuse
the twelve collection descriptions for authoring, span targets, range
checks and inventory validation. Reuse the appropriate subset in
[baseline comparison](../../rendering/runtime/vulkan/baseline/vulkan_baseline_compare.cpp).
Keep field names, ownership, cardinality and comparison policy with the
modules. Share simple mechanics in Foundation where both producers benefit.
Avoid additional per-row allocation, type resolution or a runtime registry.

If safe binding requires extensive generation changes, a registry or
redesigning the producers' data structures, pause that part for discussion
and continue the independent work below.

### 2. Write logical references through Foundation

Platform's `logical_value`, Vulkan's `CRow::span` and
[Foundation export](../../foundation/schema/blocks/data_export.cpp)
independently build reference literals. Use the existing
[reference grammar](../../foundation/schema/values/reference_value.hpp)
to guide a small shared writing operation. Keep capture-local string lookup,
the choice of target and the meaning of missing observations with the
producer. Foundation owns the document representation and destination IDs.

Distinguish absent text from an empty string and absent spans from
present-empty and populated spans. An explicitly targeted zero-length
span still needs its target and bounds checked. Preserve named and positional
contexts, accepted integer semantics for `first`, export round-trip checks,
metering and failure diagnostics. Avoid silently changing inspection output.

### 3. Consolidate Vulkan device validation

`validate_audit_body` checks device IDs and seven owned ranges before
`audit_facts` traverses them again. Map every check to its surviving owner
before removing duplicate reads. Preserve prerequisites before allocation,
indexing or iteration, including absolute maxima and tighter recorded limits.
Keep declaration and provenance checks, exact collection coverage, independent
association validation and the distinction between malformed input and
resource failure.

### Acceptance and stopping point

- Demonstrate that same-size Platform records cannot silently exchange
  targets. Keep independent expected names, types and field inventories in
  tests. Check missing, extra, misnamed and wrongly typed collections.
- Exercise reference states, malformed ranges, target mismatches, allocation
  failure and work limits. Compare logical exports and baseline outcomes
  with the committed inputs, including after source release.
- Check wrong device ordinals, ownership, gaps, overlaps and excessive counts.
  Preserve rejection before unsafe use and retain useful diagnostics.
- Compare representative Platform and Vulkan authoring and validation costs
  on x64 and Win32 against `002348a4`. Capture any missing baseline before
  changing the relevant path. Separate stage measurements from service times.
  Record warnings, commands, evidence paths and any unqualified cases.

Review what disappeared and what a field or collection change now requires.
Reconsider typed record writing and selected further ingestion only after
that review. General declaration import, direct binary construction and
scheduling changes remain outside this set.

## Sixth set — evaluate typed authoring

**Evaluation reviewed and direction accepted by Ritchie, 13 December 2026.**
Test-only prototypes on `eacdaff2` compared the existing writers with a
shared traversal based on [bulk reconstruction](../../foundation/schema/document/data_reconstruction.cpp).
Platform exercised the generated header and all nine row types. Vulkan
exercised Bounds, Association and Query, including a typed Bounds read.
The named alternative changed those same three Vulkan records. The 26-field
device and 47-field header were assessed without migrating them.

### Results and decisions

Controlled Release medians in milliseconds for a 790-mode, one-device
fixture. Each architecture ran 12 measured rounds with rotating order after
warm-up. Platform authoring covers the header, all batches and transfer.
Vulkan intervals include declaration preparation, authoring and baking.

| Operation | x64 | Win32 |
| --- | ---: | ---: |
| Platform current authoring | 14.52 | 16.32 |
| Platform shared authoring | 13.09 | 15.86 |
| Vulkan current through bake | 29.49 | 32.34 |
| Vulkan named through bake | 29.60 | 32.52 |
| Vulkan typed with `prepare_output` through bake | 33.75 | 37.12 |
| Vulkan typed with a second parse through bake | 33.81 | 37.58 |

**Share the Platform traversal.** Platform already retains resolved
declarations. Sharing scalar, enum, structure, array and bit-field handling
removes a second implementation of those rules. Authoring used 125 allocations
on each target at 790 modes, with unchanged tracked bytes and peaks. The
prototype also changed integer metadata and how fresh children were appended.
The timings do not isolate those effects. Baking dominated construction and
the measurements establish no service latency improvement.

**Keep Vulkan's positional writer.** A resolved live source must remain
stationary and unedited. Both typed routes paid for independent declarations
and a mutable output tree. Preparing that output with `prepare_output` added
43 layout keys to inspection and increased the combined report from 150,512
to 153,328 bytes. A second parse preserved the output but raised document
allocation requests from 116 to 259. Named construction avoided that setup.
At eight devices and 106 queries it raised the minimum passing Vulkan bake
allowance from 895,212 to 1,112,051 credits on x64 and from 895,062 to
1,111,901 on Win32. These are fixture-specific admission thresholds. Keep
the existing work limits and preserve headroom for larger reports.

**Retain existing readers.** The typed Bounds read reduced the representative
minimum passing admission allowance by 390 credits with no clear elapsed
benefit. It still needed seven reverse assignments and extra binding logic.
The existing typed Association and Platform mode readers remain useful.

### Qualification and limits

Each architecture passed 115,536 assertions in 61 processes. Final builds
reported zero warnings and errors and two existing policy suppressions.
Of 248 inspection files including controls, 198 matched the corresponding
control byte for byte. The remaining 50 differed only by the 43 additional
layout keys above. Baseline decisions, comparison work and fingerprints
matched across variants and architectures after retiring the sources.
The tests also covered allocation failures, declaration reordering, invalid
values and shared, absent and empty references.

These controlled CPU trials did not qualify native refresh, service latency,
Debug behaviour or cancellation timing. Local evidence under
`build/schema-authoring-set6/` includes `review.md`, `commands.txt`,
`stages.csv`, `paired.csv`, `limits.csv`, `exports.csv` and per-case logs.

## Seventh set — share Platform value construction and protect Vulkan mappings

**Coordinator review complete, 13 December 2026.** No blocking findings.
The [shared traversal](../../foundation/schema/document/data_reconstruction.cpp)
handles Platform's generated header and nine collections and Foundation's
bulk import. Positional output is independent of the reference decoder.
Platform resolves local references synchronously and retains its eight-row
batches. Bulk import retains its own diagnostics and per-record fidelity
checks. The [Vulkan writer](../../rendering/runtime/vulkan/audit/vulkan_audit_report.cpp)
maps the three Query enums explicitly and uses the same status mapping for
the header. Unsupported values now fail authoring. The valid zero path
remains `none`. Schema definitions, generated layouts, stored formats, work
allowances, Host ownership and operational selection are unchanged.

### Production qualification

The coordinator checked the implementation diff against the handoff, the
archived binaries and run records, all 56 before-and-after export pairs
across the two targets, stage measurements and 54 minimum passing work
thresholds. Logical exports matched byte for byte. Baseline decisions,
comparison work and fingerprints matched after source release. The changed
790-mode case produced 1,579 differences and the 1,025-mode case produced
2,049. Tracked allocation counts, cumulative bytes, stage-end live bytes
and peaks matched for all measured stages and sizes.

Controlled Release medians in milliseconds for 790 modes, one device and
12 measured trials after warm-up. Before and after ran separately. These
measurements do not establish a change in service latency.

| Stage | x64 before | x64 after | Win32 before | Win32 after |
| --- | ---: | ---: | ---: | ---: |
| Platform authoring | 14.894 | 14.293 | 16.617 | 15.979 |
| Platform bake | 100.563 | 98.142 | 104.292 | 104.467 |
| Vulkan authoring including parse | 4.594 | 4.522 | 4.700 | 4.693 |
| Vulkan bake | 25.051 | 24.760 | 27.330 | 27.175 |
| Combined validation | 9.361 | 9.272 | 9.759 | 9.893 |

- x64 Release, Win32 Release and Win32 Debug solution builds passed with
  zero warnings or errors. A fresh x64 schema fixture build cleared the
  incremental linker's LNK4020 warnings. Both generated layouts matched
  the maintained files on both architectures.
- The 58 focused Release processes per architecture passed 149,095 x64 and
  149,094 Win32 assertions. The difference comes from the number of failing
  probes checked in the shared schema work-budget search.
- The full Win32 Debug two-report schedule passed in 19.17 seconds. An
  additional combined query and authoring test exceeded 30 seconds. The
  runner now exercises both cases separately. After the test-only split,
  both passed on all three targets, taking 20.13 and 12.77 seconds respectively
  on Win32 Debug under the unchanged 30-second watchdog.
- Native current and refresh capture passed on both Release targets with
  790 modes, advancing Platform capture and revision from 1 to 2 with
  balanced acquisitions. This covers one Windows machine and driver.

Commands, logs, exports and measurements are local to
`build/schema-authoring-set7/`. See `review.md`, `commands.txt`, `stages.csv`,
`limits.csv`, `exports.csv`, `comparisons.csv` and the `split/` results.

### Remaining opportunities

Ritchie and the coordinator agreed to stop here. Known-field masks still encode
domain-specific interpretation and the evidence for further typed reads
does not justify additional bindings. Revisit those choices when a new
field or consumer demonstrates a concrete need. Direct binary construction
would reopen ownership and processing contracts. Declaration ingestion is
a separate tooling question. No further work set has been authorised.

### Original implementation brief

**Approved by Ritchie, 13 December 2026.** One production implementation
pass from `eacdaff2`, followed by coordinator review and corrections.
Keep the following three parts independently reviewable.

### 1. Share complete-value construction

Factor the complete-value traversal used by Foundation bulk reconstruction.
Replace [Platform's private traversal](../../platform/runtime/report_candidate.cpp)
for the header and all nine collections. Keep the operation internal and
bounded. Preserve the generated record and canonical declaration pairing,
including the [typed collection bindings](../../framework/platform/report_collections.def).
Size and alignment alone cannot establish identity. Retain the existing
declaration lifetime, positional output and eight-row batch boundary.

Keep output shape independent of whether a reference callback is present.
Platform owns capture-local ID and sentinel interpretation and the choice of
span target. Foundation owns literal construction and the baker assigns
destination IDs. Keep any callback synchronous and make ownership of fresh,
disjoint child nodes explicit. Avoid per-row resolution or new staging copies.

Separate traversal failures from bulk-specific diagnostic translation.
Preserve the importer's named compounds, positional singleton exception,
range and depth limits, per-record reconstruction checks and diagnostics.
Keep raw bulk reference restrictions, selection, export and metering intact.

### 2. Make Vulkan enum mapping explicit

In [audit authoring](../../rendering/runtime/vulkan/audit/vulkan_audit_report.cpp), replace
unchecked numeric indexing for Query kind, status and path and the header's
Platform status. Map supported operational enumerators explicitly to their
schema labels. Reject unsupported values during authoring. Preserve the valid
zero path `none`. Keep the positional writer, native mappings and operational
selection independent of report schema preparation.

### 3. Maintain independent regression coverage

The evaluation exchanged two valid observed limits and the report still
passed semantic admission. Bake seven distinct Bounds values and check each
by its schema name independently of the writer's ordering. The trial used
2 attempts, 43 devices, 157 queues, 211 layers, 911 extensions, 32,767
aggregate extensions and 7,999 calls. Check Association LUID byte order,
Query labels, signed results, wide counts, diagnostic text and the difference
between an omitted result and an observed zero. Cover invalid enum values
at every replaced lookup, including the header.

Exercise shared construction with nested and fixed-array values, bit fields,
enum errors, reference states, invalid extents, depth and allocation failures.
Verify bulk import and independent report admission and comparison after
source release. Keep expected values independent of production mappings.

### Validation and stopping point

Compare current and revised production paths on x64 and Win32 Release,
including representative authoring and bake costs, allocation behaviour,
logical exports and baseline outcomes. Check combined capture, failure and
prior publication, native current and refresh where available, and the full
Win32 Debug two-report schedule under its existing watchdog. Record commands,
warnings, evidence and qualification gaps. Update the affected implementation
references to match the final code.

Preserve schemas, generated layouts, stored formats, Host contracts, snapshot
ownership, scheduling, cancellation and work allowances. A public writer API,
declaration cache, generated writer, direct binary construction and declaration
ingestion remain outside scope. After review, Ritchie and the coordinator will
decide whether further gains justify continuing. No further set is assumed.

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

[`CAuditQuery`](../../rendering/runtime/vulkan/audit/vulkan_audit_query.cpp) collects
[`SAuditFacts`](../../rendering/runtime/vulkan/audit/vulkan_audit_query.hpp) separately
from native device handles. The [reviewed mapping](../../rendering/runtime/vulkan/audit/vulkan_audit_members.def)
covers 202 members in 12 native structures. It drives native checks, the
`mapped` writers and the [schema generator](../../tools/generate_vulkan_audit_schema.py).
Keep its explicit choices for `VkBool32` to `b8`, `size_t` to `u64`, finite
floats, fixed arrays and bounded character data. Exclude `sType` and `pNext`.
Memory heaps and types use the reported counts and separate collections.

The generator also declares engine-owned records. Despite the available
[generated layout](../../rendering/runtime/vulkan/audit/vulkan_audit_layout.inl),
[`author_audit`](../../rendering/runtime/vulkan/audit/vulkan_audit_report.cpp) repeats their
order in positional `CRow` calls. In the same file, `audit_facts` and
`validate_audit_body` extract many fields by name. Collection names, target
types and enum labels also recur across authoring and validation.

### Three records for evaluating reads and writes

| Record | Writing and ingestion at the start of the review | What should remain local |
| --- | --- | --- |
| `VulkanAuditBounds`, 28 bytes | Seven ordered `limits.add` calls and seven named `scalar` reads. Swapping two unsigned values can leave a well-formed report. | Operational defaults, projection from `SAuditLimits`, `valid()` and checks against observed counts. |
| `VulkanAuditAssociation`, 24 bytes | Writer builds an eight-byte LUID array. Reader extracts each scalar and traverses the array with `audit_bytes`. | Match devices to adapter evidence, distinguish unavailable, absent and ambiguous matches, and recompute the expected association on validation. |
| `PlatformDisplayModeValue`, 52 bytes | Platform already walks the generated record. Rendering later rewrites its exported named members into positional arrays. | Native qualifiers, knownness, refresh interpretation, exact compaction and comparison policy. |

For bounds, the intended shape is one complete-record write from a generated
value and one complete-record read into that same type. If the operational
type differs, assign the report fields by name in one projection. Generating
the layout removes the second ordering decision. It cannot tell whether an
observation was populated correctly. Use distinct nonzero fixture values.

For modes, set 4 removed the seven-child limit in `mode_members` along with
the rewrite. A seventh knownness bit still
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
[`row_value`](../../rendering/runtime/vulkan/baseline/vulkan_baseline_report.cpp) and
[`read_row`](../../rendering/runtime/vulkan/baseline/vulkan_baseline_compare.cpp).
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

## Combined capture at `0db93391`

[`CAuditCapture::progress`](../../rendering/runtime/vulkan/audit/vulkan_audit_capture.cpp)
checks the acquired provider, revision and capture. A current read may carry
an older successful observation with status from a later failed attempt.
A refresh grant must identify its successful completed capture. Rendering
validates the source, computes associations, calls
[`export_data`](../../foundation/schema/blocks/data_export.cpp), promotes the
result, rewrites mode rows and releases the acquisition. Host processes
`merge_two` for combined input or `existing` for Vulkan alone. Rendering
validates the result and retains independent caller and current storage.

The second set showed that [`copy_data`](../../foundation/schema/blocks/data_copy.cpp)
can avoid reconstructing Platform in the controlled cases. It merges type
catalogues, imports roots and dependencies, copies selections and relocates
text and collection IDs. It also reloads sources, allocates staging and checks
the result. A fragment claiming successful Platform capture is incomplete
until the Platform section is present. Keep logical export for inspection.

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

**Persistence and comparison.** [Baseline loading](../../rendering/runtime/vulkan/baseline/vulkan_baseline_report.cpp)
owns disk bytes, binds them, checks status widths before narrowing and
validates historical provenance. Its metered, aligned `copy_audit_block` is a
candidate for a Foundation exact-copy helper. Preserve the
[stable report slots and save protocol](../../rendering/runtime/vulkan/baseline/vulkan_baseline.cpp),
including unresolved reads, rejection evidence and uncertain saves. Allocation
failure cannot establish corruption. Keep the [502 field classifications](../../rendering/runtime/vulkan/baseline/vulkan_baseline_fields.def)
and domain comparison rules. Compaction compares exact mode representations.
Comparison can reduce equivalent rational refresh rates and must preserve
unknown facts and ambiguous identities.

**Declaration ingestion and shaders.** The [native inventory](../../tests/vulkan_audit/field_inventory.py)
already checks selected pinned header declarations independently. Revisit a
general [source importer](schema_follow_on.md#earlier-source-ingestion-direction)
when another consumer needs it. [Pipeline preparation](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_prep.cpp)
uses source bundles and fixed recipes. [Shader reflection](../../rendering/runtime/shader/shader_reflection.cpp)
derives declarations from SPIR-V. Preserve independent original/runtime
[physical checks](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_artifact.cpp).
The [fixture bundle reads, artifact dumps and compute JSON](../../rendering/runtime/vulkan/vulkan_qualification.cpp)
serve test evidence. They do not establish a production persistence contract.

## Evidence for reassessment

The [recorded x64 Release sample](../modules/rendering_vulkan.md#consolidation-evidence-on-12-december-2026)
had 790 modes, an 83,712-byte report and an 89.668 ms schema round trip.
That interval includes scheduling and result delivery. It cannot predict a
copying saving. Measure authoring, export, promotion, composition, baking and
validation separately, alongside work credits, peak storage, acquisition
duration and longest worker turn. The fourth set resolved the Win32 Debug
schedule by exercising full construction and comparison.

Use the [Platform fixture](../../tests/support/report_fixture.hpp),
[audit ownership cases](../../tests/vulkan_audit/ownership.cpp),
[baseline cases](../../tests/vulkan_audit/baseline.cpp) and
[classification inventory](../../tests/vulkan_audit/baseline_inventory.py).
Check malformed and reordered declarations, same-width field swaps, Win32 and
x64 conversions, empty and shared references, and results after source release.
Compare logical observations and baseline outcomes across both paths. Exercise
allocation failure, cancellation and stale acquisitions. Verify that failure
preserves previous publications and leaves operational selection independent.
