Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

# Schema acceptance backpressure and recipient departure

Implemented 30 Nov 2026 after initial schema completion commit `1c0d613`.
This extends the existing native fixture and harness from ten to thirteen cases.
The [initial restoration](schema_service_test_restoration.md) describes the common
allocator, worker gates and containment. No production source, test hook, library
configuration or policy allowance changed in this step.

## Added coverage

| Selector | Observable contract |
| --- | --- |
| `acceptance-full` | Fill the actual 32-message recipient channel before submitting. Explicit retries preserve the envelope, both reply credits and publication count without allocation. The worker confirms a queue observation after the retries, with its receipt count still zero. Drain fillers and require exactly one acceptance and one successful completion with expected identity/correlation, readable output, release and disposal. |
| `departure-before` | An accepted operation is received but execution remains gated. Stop the controlled recipient and release abandoned acquisitions. The operation and terminal credit remain associated with that endpoint, and its borrowed envelope stays live until execution. Completion causes no late reply and settles/reclaims the private operation before teardown. |
| `departure-after` | Execute successfully, then stop the recipient while completion publication is gated. Produced backing stays live until completion is delivered, then is reclaimed once without a late reply or leaked acquisition/credit. |

Both departure cases keep the original endpoint alive and construct a distinct
successor with the same module ID and a new identity. They check that the successor
has no operation, reply or reserved credit while the old operation remains pending.
`detach_client` runs only after settlement. These controlled endpoints have no
native client execution or active callback/batch to quiesce: setting their public
phase models a stopped recipient, not actual module shutdown.

The worker samples the requested probe generation **before** its queue read and
acknowledges after that observation. Erroneously dispatched work held at the execution
gate acknowledges with a nonzero receipt count. This distinguishes absence of dispatch
from a worker that has not been scheduled. Execution/publication gates make lifetime
checks stable. Five-second progress bounds and twenty-second process watchdogs
remain containment limits, not timing assertions.

The worker records produced bytes before publishing its execution handshake. The
departure checks consult the synchronized quarantine ledger without dereferencing
that pointer. Reclamation and service/reply idleness are checked before destructors.

## Validation

All thirteen cases passed on Windows x64/Win32 Debug/Release and Linux GCC/Clang
Debug/Release: 104 normal runs, including the original ten after the enqueue/acceptance
split and shared filler helpers were introduced.

Isolated Windows x64 Debug and GCC Debug builds each passed thirteen unmodified
baseline cases, rejected sixteen targeted faults, and passed a delayed-probe case:

| Fault or scheduling variant | Required outcome |
| --- | --- |
| Dispatch despite busy acceptance | Acknowledged worker receipt count detects premature dispatch. |
| Consume a credit or allocate on busy acceptance retry | Retained-envelope/two-credit/no-allocation assertion. |
| Duplicate or suppress acceptance after capacity returns | Duplicate-reply or explicit missing-reply assertion. |
| Suppress processing completion | Explicit missing-terminal-reply assertion. |
| Publish to a departed endpoint, both boundaries | Unexpected-reply assertion. |
| Leak its terminal credit, both boundaries | Pre-teardown operation/reply-idleness assertion. |
| Skip private reclamation, both boundaries | Explicit work-settlement assertion. |
| Destroy the borrowed envelope before execution | Envelope-lifetime assertion before releasing the worker. |
| Free produced bytes before completion | Backing-lifetime assertion before allowing completion. |
| Inject a stray reply into the successor, both boundaries | Successor-isolation assertion. This is a fixture-level negative control, not a real Host routing mutation. |
| Delay the requested queue probe by 250 ms | Normal success. This isolated scheduling control adds no sleep to maintained tests. |

Negative cases require exit code 1 and the named assertion; crashes and outer
timeouts are not accepted. Fault builds use copied sources and the normal Core
library. Ordinary suites, the shared-budget selector, real Host-pump schema
processing with one/two requested workers, and unknown-selector rejection also
passed on both Debug platforms.

## Audit and archive

The [inventory](runtime_test_instrumentation_inventory.md) records the acceptance
branch of `process_full_output` and controlled `process_departure` replacement.
The [remaining audit](runtime_test_instrumentation_audit.md) retains actual Host/DLL
replacement, published-acquisition abandonment and other uncovered contracts.
These cases do not reuse the old endpoint address, install a successor in the Host
registry, or establish native client retirement, final publication/drain races,
uncertain dispatch or prepared-schema (`SchemaPrepare`) lifetimes.

Local evidence is archived at
`not_for_redistribution/runtime-test-archive/2026-11-30-schema-lifecycle-restoration/`:
final changed sources, prior audit/restoration snapshots, matrix and regression logs,
isolated fault sources, compiler/link commands and SHA-256 manifests. All ten
preceding archives remain frozen and verified.
