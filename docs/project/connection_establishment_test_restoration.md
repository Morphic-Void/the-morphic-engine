Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

# Connection establishment failure and cleanup restoration

Implemented 30 Nov 2026 following the reviewed replacement design. This extends
coverage after the [lifecycle retention restoration](lifecycle_retention_test_restoration.md).
The later [request-contract restoration](connection_request_test_restoration.md)
adds reciprocal/fan-out, configuration, correlation and endpoint replacement
coverage. The [current audit](runtime_test_instrumentation_audit.md) lists remaining work;
historical removal inventories and original source archives remain unchanged.

## Fixture and build configuration

[ConnectionEstablishment_test_cases.cpp](../../tests/test_suites/ConnectionEstablishment_test_cases.cpp)
adds 20 separately bounded selectors to the existing MorphicTests executable.
It uses the same fixture approach as LifecycleRetention: real pumped preambles,
authenticated callback intents and a small driver routing actual lifecycle
messages to the public connection coordinator. The third preamble is an
independent requester for the POD result-retention cases.

The existing `SBoundModuleTestAccess::install` helper is reused unchanged for
in-process binding. This is the only friend-based support; it does not inspect
connection or preamble state. There are no new friends, production test hooks,
conditional layouts, library variants or production source changes. No real DLL
is loaded, and the driver is not a complete CHost implementation.

All roles execute sequentially on one thread. A paused preamble's input queue
can be filled through its public channel. The test temporarily takes the sole
consumer role to remove precisely identified padding before resuming that
preamble. Padding never reaches production dispatch. Actual writable capacity
is used, and an additional write must fail to prove pressure was established.

The public Host restriction API suspends establishment deadlines throughout each
fixture. Its scope is released at teardown. Preamble diagnostic time advances
one tick per injected clock read. Consequently scheduler delay cannot substitute
a timeout for the intended rejection/cancellation outcome. These are not deadline
or native scheduling tests. Progress is bounded by turn counts and a 20-second
subprocess watchdog, with no sleeps or minimum-duration assertions.

## Restored observations

| Selectors | Coverage |
| --- | --- |
| `pod-` / `bulk-` + `reject-first`, `reject-second`, `unsupported-first`, `unsupported-second` | Hold one consent while the other is accepted. No installation, result or availability may appear. Then reject from the selected endpoint; require the exact failure status, correlation, token and participant identities, no availability, one closing/retirement per endpoint, no transport allocation and complete cleanup. |
| `pod-` / `bulk-` + `queued-first`, `queued-second` | Both installations are published, but only one preamble consumes and acknowledges installation. Stop the other before it consumes its queued installation. The late installation must not override stop or generate an installation acknowledgement. Neither endpoint may activate. |
| `pod-` / `bulk-` + `blocked-first`, `blocked-second` | Fill one endpoint's input lane before installation publication. Only the other endpoint can receive and acknowledge installation. Cancel before returning capacity; the previously unpublished installation must not be sent during cleanup. Neither endpoint may activate. |
| `pod-allocation`, `bulk-allocation` | Measure allocation attempts during successful record creation and transport setup, then repeat with a fresh fixture failing each observed ordinal. Require the selected failure to occur, setup to stop there, one `allocation_failed` result, no activation and complete cleanup. This includes failure of the reverse POD pipe after the forward pipe succeeds. |
| `pod-result-success`, `pod-result-failure` | Block a separate requester's result lane while both participants progress. Retire the transport with a success or cancellation result still pending. Require participant idleness, backing/pin release and a surviving requester obligation. Restore capacity, require exactly one result publication and callback, and verify all copied identity/status fields. |

Both partial-installation families hold the installed module's quiescence intent.
The other endpoint acknowledges, but neither runtime may be destroyed and both
notification pins and all transport backing must remain. Releasing the held
intent permits exactly one retirement per endpoint. Both endpoint orderings are
covered. A retention check runs after ordinary coordinator progression, before
another preamble can use backing reclaimed by a faulty coordinator.

The allocation ledger captures installation allocations separately from retained
coordinator collection capacity. Partial transport storage must be released by
cleanup; all allocations must balance and memory attribution must be empty after
fixture destruction. Immediate record-allocation refusal is checked through its
actual callback and control flush, rather than treating coordinator `empty()` as
proof that no client-owned result remains.

After each recoverable failure a fresh request succeeds on the same endpoints,
with a new token and correlation, then retires normally. Queued-installation
cases stop an endpoint, so their recovery control creates a replacement fixture
after the original fixture has fully released its memory. Every real runtime
is destroyed exactly once.

The result cases distinguish transport lifetime from pending request lifetime:
`empty()` includes both. A successful result held through closure must remain a
success. The failure case cancels after transport installation has been published
but before activation, so its retirement checks include real allocated backing.
Duplicate publication is counted at the input queue before the preamble consumes
it: callback counts alone are insufficient because pending duplicates can coalesce.

## Relationship to the archived tests

- `common_bulk_allocation`: restored and extended to POD and a sweep of all
  allocation attempts reached in record creation and installation.
- `common_partial_installation`: restored for POD/bulk and both endpoint orders;
  the queued-after-stop case is retained, with blocked publication added.
- `common_explicit_consent`: the one-consent barrier and explicit rejection are
  restored and extended to unsupported consent and either refusing endpoint.
  Reciprocal requests, multiple attached requesters and their fan-out are not
  restored by these cases.
- `common_result_after_retirement`: the independent-requester POD success case
  is restored; cancellation-result retention, exact publication counting and
  recovery are added. Bulk/requester-departure/correlation-reuse coverage remains.

These are replacements with observable outcomes, not reinstated private-state
assertions. The original removal counts and archived originals are preserved.

## Validation and sensitivity

[The harness](../../tests/connection_establishment/run_tests.py) runs separately
from the ordinary suite in the existing Windows CI matrix and Linux CTest matrix
(`MorphicConnectionEstablishment`). Each subprocess must exit zero and emit its
successful suite report. Timeout, crash, missing report and unknown selector are
failures. CTest allows 450 seconds for the complete harness.

Validation on 30 Nov 2026:

- All 20 cases passed in Windows Debug/Release x64/Win32 and Linux GCC/Clang
  Debug/Release, including each selector's internal allocation/recovery cases.
- Windows x64 Debug and Linux GCC Debug isolated mutation probes each confirmed
  20 successful baseline cases and 47 intended assertion failures across 13
  production-object variants.
- The Windows x64 Debug ordinary suite passed. The preceding eight connection
  retention cases and eight lifecycle retention cases plus guard control passed.
- Policy validation, Visual Studio filter validation, UTF-8/line-ending checks,
  unknown-selector rejection and `git diff --check` passed.

Mutation variants cover ignored refusal, installation after only one consent,
activation after one installation, retirement after one quiescence acknowledgement,
acceptance of installation after stop, wrong allocation-failure status, leaked
partial POD backing, dropped/duplicated results and corrupted result correlation,
token, participant identity or status. Every negative probe must exit with the
specific intended assertion; arbitrary crashes/timeouts do not qualify.

The probes replace one Host object in a separate executable, linked against the
normal test object and ordinary shared libraries. Production source and libraries
are never overwritten. A duplicate-publication probe initially survived callback
counting; the final queue-level assertion detects it on both platforms.

Existing Windows Release Basis Universal LNK4020 symbol warnings and isolated
probe LNK4075 warnings are retained in the evidence. Builds are not represented
as warning-free.

## Remaining limits and archive

Allocator failures precede notification pin acquisition. They do not exercise
failure after one pin has been acquired, native notification failure, or temporary
unpin/re-pin within a coordinator call. Pumped partial-installation cases observe
both pins after the other endpoint has acknowledged; native retirement paths
remain separately qualified by the earlier connection tests and their limits.

This batch does not cover activation deadlines, arbitrary protocol conflicts,
limits, reciprocal/multi-requester fan-out, bulk result backpressure across
retirement, requester departure, endpoint address replacement, full Host routing,
real DLL binding or native execution pairings. Existing independent tests remain.

The local archive is
`not_for_redistribution/runtime-test-archive/2026-11-30-connection-establishment-restoration/`.
It contains the final changed source/documents and validation/mutation evidence,
with SHA-256 hashes for all members and artifacts. Its manifest identifies the
pre-existing uncommitted documentation cleanup separately and references the
original removal and preceding restoration archives. Earlier archives are unchanged.
