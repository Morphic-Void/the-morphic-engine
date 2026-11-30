Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

# Schema service failure and completion: replacement design

Reviewed 30 Nov 2026 after ordered shutdown was committed as `fa92f4e`.
The proposal below was accepted and implemented. See the
[restoration record](schema_service_test_restoration.md) for final cases, validation
and precise limits; this document preserves the rationale and approved scope.

## Review findings

The pre-removal `SchemaService_test_cases.cpp` was compared with the current
[asset-service interface](../../host/assets/asset_service.hpp),
[process state machine](../../host/assets/asset_schema_process.cpp),
[prepared-schema path](../../host/assets/asset_schema.cpp),
[worker execution](../../host/runtime/workers/host_worker_thread.cpp), and the
retained tests. The original archive is unchanged.

There are two distinct service protocols: `SchemaProcessRequest` creates retained
schema-document or runtime-data output, whereas `SchemaPrepareRequest` acquires
a prepared view from an existing asset. Their result, admission and retirement
rules differ; the same fixture can eventually exercise both, but one should not
stand in for the other.

| Removed family | What it actually checked | Proposed disposition |
| --- | --- | --- |
| `process_operations` | Assembly/output combinations, retained inputs, byte alignment, acquisitions and disposal. | Use a small successful completion baseline first; defer the full assembly/output and multi-acquisition matrix. |
| `process_worker_failure` | First, a conditioning allocation failure; separately, transport growth failure after potentially exposing work. | Restore the allocation result independently. Publication poisoning remains separate from worker execution failure. |
| `process_drain` | Lost completion followed by simulated worker termination, with an earlier acquired output remaining readable. | Replace simulated termination with a real worker return and join before service failure settlement. |
| `process_full_output` | Blocked acceptance and terminal output retain reply credits and operation state; retry does not allocate. | Cover terminal output first, including exactly-once delivery. Acceptance backpressure follows separately. |
| `process_departure` | Completion after recipient departure does not publish to that client or a replacement; output is reclaimed. | Follow the first batch using the same worker gates; distinguish controlled endpoint departure from real module replacement. |
| `schema_full_output`, `worker_poison`, `vanished_recipient` | Prepared-schema publication, retirement, uncertain dispatch and vanished recipients. | Follow with explicit `SchemaPrepare` cases; no claim that process tests restore these. |
| `process_rejection`, `process_transport_and_pins`, `process_pressure`, `process_deadlines` | Admission validation, input ownership/pins, capacity and budget boundaries. | Keep their remaining assertions visible; the first batch restores only named failure/completion subcases. |

The archived fixture used private access to manufacture worker resources and
terminal state, executed jobs synchronously, and called service completion itself.
Its allocation-failure state was also used synchronously. Moving that fixture
unchanged onto native threads would introduce unsynchronised allocator access.

Existing coverage should remain intact:

- `process_shared_budget` directly checks schema processing at its exact shared
  work-credit boundary, including input preservation and empty failed output.
  It does not test service admission, worker completion or reply ownership.
- `pump_schema_custody` checks the module client's handling of busy submission,
  acceptance, stop/cancel, acquired results, release/disposal and replacement
  handoff through a supplied facade. Its synthetic replies do not exercise
  `CAssetService` failure settlement.
- The real Host-pump `schema-process` case covers successful processing,
  retained declarations across Executive replacement, output reading and
  reclamation on the effective conditioning worker. It remains the integration
  baseline for the controlled service tests proposed here.

## Recommended first batch

Add focused cases to the existing MorphicTests ecosystem. Keep the current
`--schema-process` shared-budget check and introduce an explicit service selector
so historical selector coverage is not silently redefined. No separate test
application or library configuration is needed.

| Case group | Required observable outcome |
| --- | --- |
| Successful completion | One acceptance followed by one terminal success, matching request identity/correlation and contract version. Validate usable output, release and disposal, worker reclamation and eventual service/reply idleness. Cover both output representations with small valid inputs. |
| Processing failure | An admitted request with valid transport but invalid schema, and a separate deliberately exhausted processing budget, produce the appropriate terminal status and diagnostic fields, without exposing a success acquisition. All accepted obligations settle. |
| Conditioning allocation failure | Fail an allocation inside the actual processing execution, after admission/setup. Require positive evidence that the injected allocator refused a request, an `allocation_failed` terminal result, and complete cleanup. |
| Cancellation boundaries | Cancel once the worker has received the job but before execution; separately cancel after execution but before its completion is delivered. Require one cancelled terminal result, no successful acquisition, and reclamation of any privately produced output. |
| Terminal output backpressure | Fill the controlled recipient's actual channel before routing worker completion. Explicit service/output retries must preserve the pending result and its credit. Free capacity and require one complete result, no duplicates, no retry allocation and usable output through release/disposal. |
| Missing worker completion | Run two variants: return without executing the received job, or execute it and return without publishing completion. After a real join and complete queue drain, call `fail_pending`; require `delivery_failed`, released request ownership and settled credits. An earlier successfully acquired output must remain usable until explicitly released. |

Every case must distinguish operation completion (`work_idle`) from complete
asset/acquisition cleanup (`is_idle`). Do not call `release_client_acquisitions`
as an unconditional shortcut while a live client still owns its result.
Check the result fields appropriate to each failure stage, including absence of
success payload, rather than treating every non-success status as equivalent.

## Fixture and synchronization

Own a `CAssetService`, the existing `SCommonEndpointFixture`, and one real
`CThreadPackage`. Configure the service through its ordinary methods and reserve
reply credits through the same dispatch rules as other controlled Host-service
fixtures. Drive output retries through the public ready/retry methods.

Use `ThreadConfig`'s entry/preparation callbacks and `CThreadContext` for the
worker. Fixture-owned gates identify these boundaries: worker ready, job received,
permission to execute, execution finished, and permission to publish completion
or return without it. Run `SchemaProcessConditioning::execute()` for processing
and the existing backing deallocation operation for reclamation. Do not duplicate
the schema-processing algorithm or directly overwrite private operation state.

Only the native worker consumes its incoming queue. Only the controlling thread
drives the service and consumes worker completions. Gates use acquire/release
synchronization and retain all fixture storage until native return and join.
The controller may hold a consumed completion before passing it to `complete`;
this is a controlled service boundary, not a claim to run the complete Host loop.

Use a test-local allocator callback with synchronized accounting and a failure
scope restricted to the conditioning execution. Do not share the existing
non-atomic `TAllocationFailureFixture` across concurrent Host/worker operations,
or select an incidental global allocation number. Arm failure after the worker
handshake, and verify it actually occurred in the intended scope.

Never call `fail_pending` while a worker can still borrow input. It requires
stopped workers; the fixture must join, drain all published completions into the
service, and only then settle the missing result. Cleanup needs a release path
for every worker gate. A subprocess watchdog contains a broken fixture without
unwinding live worker-owned storage.

There are no elapsed-time ordering assertions. Held gates make the relevant
boundary stable while the controlling thread calls the service. Bounded waits
are failure containment only. A test must not declare a missing notification or
result merely because a thread did not run within a short observation window.

## Sensitivity and validation required before recording restoration

Use isolated fault builds to suppress or duplicate acceptance/completion, replace
a failure result with success, ignore cancellation after execution, discard a
busy terminal result, leak its reply credit, and skip the executing-operation
failure transition. Require the corresponding identity/count/status/idleness
assertion or explicitly classified liveness failure. The historical acquired
output check should reject premature release during failure settlement.

For premature-free variants, use allocator lifetime accounting/quarantine to
detect the invalid release before reading freed bytes. A crash alone is not
sufficient evidence that the intended assertion is sensitive. Include an
unmodified baseline for every isolated build procedure.

Validate the final cases on Windows x64/Win32 Debug/Release and Linux GCC/Clang
Debug/Release. Run the existing shared-budget check, ordinary affected tests and
real Host-pump `schema-process` case; retain its one/two-worker placement coverage.
Archive final sources, commands and fault evidence locally, update individual
inventory dispositions precisely, and leave original archives untouched.

## Explicit limits

This batch does not prove CHost's final worker publication/drain race, native
backend failure, uncertain queue publication, cancellation during the inner schema
algorithm, prepared-schema lifetimes, full admission/pressure/deadline matrices,
or real module departure/replacement on a failure path. The worker entry is a
test driver using production processing, not `CHostWorkerThread::operate()`.

No production hook or new friend is justified for this batch. If implementation
uncovers a boundary that cannot be controlled through these interfaces, narrow
the claim or discuss the required design change before adding support. Preserve
the single built Core library and existing module-local state/type registration.
