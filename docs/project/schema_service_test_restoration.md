Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

# Schema service failure and completion restoration

Implemented 30 Nov 2026 from the accepted [design](schema_service_test_design.md).
The [inventory](runtime_test_instrumentation_inventory.md) records partial and
complete replacements by original family; the [audit](runtime_test_instrumentation_audit.md)
contains the remaining work. Historical removal counts and archives are unchanged.

This records the initial ten-case batch. The subsequent
[acceptance/departure restoration](schema_lifecycle_test_restoration.md) extends the
suite to thirteen cases and updates the current coverage limits.

## Implementation and observable coverage

[SchemaCompletion_test_cases.cpp](../../tests/test_suites/SchemaCompletion_test_cases.cpp)
initially added ten separately bounded cases to MorphicTests. A real `CThreadPackage` runs
production `SchemaProcessConditioning::execute()` and backing reclamation. The
controller uses the public `CAssetService` and existing endpoint fixture, reserves
reply credits through `CDispatch`, and consumes actual worker/client channels.
There is no private-state access, new production hook, conditional layout or
additional Core library configuration. The policy configuration permits the three
standard concurrency headers in this test file; validator implementation is unchanged.

| Selector | Verified outcome |
| --- | --- |
| `document` | Owned input produces a readable schema document containing the expected value. Acceptance, terminal result, acquisition release and disposal have the expected identities; worker reclamation releases the backing. |
| `runtime` | The same input produces a runtime data block readable through `CDataBlockView`, with the expected typed value and the same release/disposal obligations. |
| `invalid-schema` | Valid JSON with a scalar `types` section is accepted for processing, then fails as `invalid_schema` with the `invalid_source` diagnostic and input zero. This is structural admission during processing, not unresolved-type validation of document output. |
| `limit` | Zero work credits produce `limit_exceeded`, identify the work-credit limit and input zero, and report requested work greater than the allowance. |
| `allocation` | A synchronized, worker-local failure scope refuses the first conditioning allocation after admission. Injection is positively observed and the result reports `allocation_failed`, its reason and input zero. |
| `cancel-before` | Cancellation after receipt but before execution wins; request ownership is released and private backing is reclaimed. |
| `cancel-after` | Cancellation after execution but before completion publication wins over the worker's successful outcome; the result reports publication cancellation and private output is reclaimed. |
| `full-output` | A full 32-message recipient channel retains the terminal result and its one reply credit. Explicit retries neither allocate nor publish. After draining fillers, one usable success arrives and is released/disposed. |
| `lost-before` | The worker returns without executing a received job. Actual native return, join and complete queue drain precede `fail_pending`; the outstanding operation settles as transport `delivery_failed`. |
| `lost-after` | The worker executes and destroys its envelope, then returns without publishing completion. The same joined-drain failure settlement succeeds. |

Both lost-completion cases first acquire a successful result and keep it through
failure settlement. They verify live descriptor/backing allocations before reading
the historical value, then explicitly release and dispose it. All cases check
exactly-once replies, settled credits, eventual work/acquisition idleness and empty
memory attribution. Success disposal checks backing retirement before fixture
teardown, so a destructor cannot mask missing reclamation.

Failures use the result's tagged union correctly: the test checks failure fields
and `output_kind == none`, without reading inactive success members. The two
output baselines do not restore the old complete assembly/output matrix, alignment
assertions, retained-input pins or multiple-acquisition scenarios.

## Synchronization and failure containment

Acquire/release gates establish worker readiness, job receipt, execution permission,
execution completion and publication/return permission. Held gates make each tested
boundary stable; no elapsed-time interval is used as evidence that work cannot occur.
Only the worker reads its incoming queue and only the controller reads completions.
Joined workers and fully drained output are prerequisites to failure settlement.

The test allocator serializes its ledger and injection state. Freed allocations
are marked dead immediately but quarantined until worker, fixture and memory context
destruction. This makes premature-release assertions safe before dereference and
detects duplicate/mismatched frees. It does not detect arbitrary out-of-bounds writes.
Five-second waits bound missing progress; the Python harness independently limits
each process to 20 seconds. A failed prerequisite flushes its diagnostic and exits
without unwinding storage still accessible to a worker. Extreme scheduler starvation
can still exhaust these watchdogs; the bounds are not timing-performance assertions.

## Validation and sensitivity

All ten final cases passed in Windows x64/Win32 Debug/Release and Linux GCC/Clang
Debug/Release: 80 normal case runs. Both CI matrices run the new harness separately
from the ordinary suite; Linux uses `MorphicSchemaCompletion` in CTest.

Isolated Windows x64 Debug and Linux GCC Debug builds replace only a copied Host
translation unit and link the normal Core library. Each platform has an unmodified
ten-case baseline and 15 targeted negative checks across ten fault variants:

| Deliberate fault | Required rejection |
| --- | --- |
| Suppress acceptance or processing completion | Explicit five-second missing-reply assertion, not an unclassified crash or outer timeout. |
| Duplicate acceptance or terminal result | Duplicate/premature reply assertion; terminal duplication checked on success and failure. |
| Replace invalid-schema, limit or allocation failure with success | Expected terminal-status assertion in each of the three cases. |
| Ignore cancellation after execution | Expected cancelled terminal-status assertion. |
| Discard a busy terminal result | Retained result/credit/no-allocation assertion while the channel is still full. |
| Leak a terminal reply credit | Reply-idleness assertion. |
| Skip executing-operation failure transition | Missing-reply assertion in both lost-completion cases. |
| Free historical output during failure settlement | Backing-lifetime assertion before reading bytes, in both lost-completion cases. |

The existing ordinary suites, `--schema-process` shared-budget check and real
Host-pump `schema-process` case with one and two requested workers were also run
on Windows x64 Debug and Linux GCC Debug. The new selector rejects unknown cases.
Existing tests are preserved; `--schema-process` retains its original meaning.

Local source, scripts, compiler/link commands, logs, result summaries and mutation
evidence are archived at
`not_for_redistribution/runtime-test-archive/2026-11-30-schema-completion-restoration/`.
ZIP members and maintained-source snapshots are SHA-256 verified. Original and
preceding archives are checked against their recorded hashes and left untouched.

## Remaining limits

This is a controlled service fixture using production processing, not the complete
`CHostWorkerThread::operate()` or CHost pump. It does not establish CHost's final
publication/drain race, native backend failure, poisoned/uncertain dispatch,
cancellation inside the schema algorithm, or actual module departure/replacement
on a failure path. `SchemaPrepare` is a separate protocol and remains outstanding.

Acceptance-channel backpressure and controlled recipient departure are now covered
by the [extension](schema_lifecycle_test_restoration.md). Full admission/pressure/
deadline matrices, source ownership/pins, assembly combinations, multiple
acquisitions and explicit output alignment remain separate work. Schema-document
output preserves definitions; semantic unresolved-type rejection is not inferred
from the malformed-section case. Existing real Host-pump success/replacement
coverage complements these cases without closing their failure-path gaps.
