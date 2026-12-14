# Canonical selection lookup optimisation

## Accepted on 7 December 2026

Commit `3853b242` delivered the private lookup optimisation, tests and original
record. A failed declaration-order probe still consumes work credits before
fallback. The default limits stayed unchanged.

The [review record](https://github.com/Morphic-Void/the-morphic-engine/blob/3b29a7332585097cf2b626d1c432d3402a1c0af0/docs/modules/rendering_vulkan_stage1a3_implementation.md#post-review-eof-correction-7-december-2026)
in the following commit, `3b29a733`, confirms that the combined Vulkan/Platform
export passed review. For both the current and refreshed reports tested, the
[lowest successful export ceiling](https://github.com/Morphic-Void/the-morphic-engine/blob/3b29a7332585097cf2b626d1c432d3402a1c0af0/docs/modules/rendering_vulkan_stage1a3_implementation.md#empirical-export-margin)
was 1,766,861 work credits. That left a margin of 2,427,443 below the
4,194,304-credit limit for those two reports. Each export failed with one
fewer credit.

## Historical implementation and qualification record

The original submission follows unchanged. Its pending review and integration
requirements were satisfied by the review and measurements above.

7 December 2026. Source and focused qualification are complete; coordinator
review and the complete combined Vulkan/Platform export gate remain pending.

## Boundary and behaviour

`CObjectSelection` now tests each supplied object name against the next schema
member or bit field in declaration order during its existing preparation scan.
The comparison uses exact length and contents across document name domains. It
does not compare unrelated name IDs or assume physical or lexical ordering.

Only an entirely matched contiguous declaration prefix enables direct ordinal
replay. Empty input, a full object and trailing omissions qualify. The first
mismatch permanently disables probing for that preparation and resolves that
same child through the existing lookup. Previous/order bookkeeping and the full
unordered index remain in use, including the already matched prefix. A missed
cursor query does not consume input. Reusing a selector resets the proof.

The existing getter charges are retained. Each probe additionally pays for a
length comparison and, for equal lengths, the byte comparison through the
overflow-safe byte meter. Health checks distinguish exhausted getters from
ordinary empty values or mismatches. Exhaustion stays sticky through traversal,
fallback and replay; there is no reset or refund. A failed probe therefore adds
real work for some noncanonical inputs, which can exhaust a near-limit operation
earlier. This is the explicitly accepted trade-off.

The production changes are confined to `values/value_codec.cpp` and the private
state/helpers in `values/value_codec.hpp`. There is no public API/ABI, stored
format, version marker or budget change, no retained name views or cache, and no
new serializer. Full upfront name validation, scalar/reference checks,
`export_selection`/`check_alternative`, and complete preparation/bake/publication
remain required. The no-remap bake overload and reference-free behaviour remain
unchanged.

## Qualification

Focused additions in `Schema_test_suite.cpp` exercise live and baked same-domain
and independent-domain selections, equal text with different IDs and equal IDs
with different text, nonlexical declaration/physical order, empty/prefix/omitted/
shuffled/unknown/extra input, bit fields, inherited bytes, diagnostic precedence,
and cursor reuse/misses/end.

`SchemaReference_validation_cases.cpp` adds 63/64/65 and 127/128/129-byte names
with late differences, measured byte-sensitive preparation/replay charges,
every work-credit cutoff through canonical and fallback selection, sticky
exhaustion, fresh retry, and public export rollback with independently checked
scalar, text and span values. Existing publication allocation-failure sweeps and
schema/reference/traversal regressions remain applicable.

Final uninstrumented Windows/MSVC Debug x64 and Linux/GCC Debug builds passed,
including affected consumers. On each platform, `MorphicTests --schema` passed
1,172 schema-model checks and 94,601 schema checks with no failures. That command
includes the reference/traversal, allocation-failure and transaction regressions.
The line-ending and targeted diff checks passed. Independent source and test
reviews found no actionable issue.

A removable counter measured actual `component()` searches separately during
preparation and replay, with these results for both live and baked inputs:

| Input | Children | Preparation searches | Replay searches |
| --- | ---: | ---: | ---: |
| Complete canonical object | 64 | 0 | 0 |
| Canonical prefix | 17 | 0 | 0 |
| Declaration-ordered object with an interior omission | 63 | 41 | 62 |
| Reverse declaration order | 64 | 128 | 0 |

All counter cases returned the expected children. The diagnostic suite initially
found a missing explicit size in a new test fixture; that fixture was corrected
before both final passing runs. Trace files were restored under exact hash guards,
all counters/hooks were removed, and final consumers were rebuilt. Diagnostic
binaries and logs are retained separately from final identities.

The frozen package and reproducible commands are under
`build/validation/schema-canonical-selection/`. Exactly five maintained paths
changed: the two codec files, the two test files and this record. Raw-hash checks
preserved every unrelated source input. Prior binaries were archived before
reuse; audit package-105, its implementation record, all 32 source inputs,
40 archived binary inputs and 1,833 evidence inputs still match their manifests.
No commits or pushes were made. No additional Release/Win32/Clang matrix or native
audit was run; the prior audit package's Release LNK4020 limitation remains.

## Integration gate

The audit owner must run the complete combined Vulkan/Platform bake/export and
inspection with the final rebuilt consumers under the unchanged 4,194,304-credit
limit, and report actual headroom. The earlier 4,624,382-credit cost model and
430,078-credit excess are diagnostic arithmetic, not an executed acceptance pass.
This schema qualification does not approve the audit package or close that gate.
