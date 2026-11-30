Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

# Communication facade test restoration

Implemented 30 Nov 2026 as the next batch after connection establishment cleanup.
The later [request-contract restoration](connection_request_test_restoration.md)
adds reciprocal/configuration coverage and endpoint replacement described as gaps
at this stage. The [current audit](runtime_test_instrumentation_audit.md) lists remaining work;
the [inventory](runtime_test_instrumentation_inventory.md) maps replacements to
archived families without altering the historical removal counts.

## Fixture and library configuration

[CommunicationFacade_test_cases.cpp](../../tests/test_suites/CommunicationFacade_test_cases.cpp)
adds five bounded cases to the existing MorphicTests executable. Three real pumped
preambles participate through authenticated execution callbacks. A small driver
routes their actual lifecycle controls to the public connection coordinator.
Two independent connections allow one to close while the other carries data.

The existing `SBoundModuleTestAccess::install` binding shim is reused unchanged.
It is the only friend-based support. There are no new production friends, hooks,
conditional layouts, library variants or production source changes. All cases
link the ordinary shared libraries. This fixture does not load real DLLs or
execute a complete CHost driver.

Execution is sequential on one thread. Public Host restrictions suspend
establishment deadlines; the preamble clock advances one tick per read. Progress
uses bounded turns, without sleeps or minimum-duration assertions. A 20-second
subprocess watchdog bounds hangs; it is not the functional pass criterion.

## Restored observations

| Selector | Checks |
| --- | --- |
| `pod-exchange` | Twelve messages in each direction, routing by token and peer address. Verify exact delivery counts, FIFO, payload fields, asynchronous correlation, sender module and authenticated source address/endpoint/token. |
| `pod-pressure` | Pause the receiver, publish until the real lane reports busy, and require no sender work while capacity is unavailable. Resume consumption, require capacity-ready work, retry exactly the refused sequence and verify no loss, duplication or residual delivery. |
| `pod-isolation` | Two direct senders and a genuine Host input. A Host-shaped payload from a peer keeps direct authority. Pausing direct input still services Host input; resuming preserves each peer's FIFO. Close one connection with unread data and delayed quiescence: it becomes inactive and cancels its queued message while sibling traffic continues through closure and retirement. |
| `bulk-first`, `bulk-second` | Establish with either participant as producer, so the requester exercises producer- and consumer-initiated setup. Enforce facade roles and no POD pipe on bulk; verify exactly 129 usable bytes, no unpublished view, latest-state acquisition, stable held bytes across intervening publications, and release of the old view on an empty acquire. Hold a view through closure; check inactive operations, backing/pin retention and a usable POD sibling. Relinquish the view and acknowledge quiescence, then require backing release, absent token and continuing sibling traffic. |

Every fixture closes and retires each connection once, destroys each runtime once,
releases notification pins and transport backing, balances all allocations and
ends with empty memory attribution. The allocation observer uses the fixture's
ordinary allocator and records transport allocations made during installation.

A held bulk view is a borrow, not an independent ownership handle. Clearing the
local view does not itself tell Host anything: the module explicitly sends its
quiescence intent only after relinquishing the view. Retention is checked after
each coordinator progression, before another turn can dereference backing that a
faulty coordinator freed early. The test checks both producer directions, so each
participant in turn supplies the last required acknowledgement.

The bulk facade's `discard_and_acquire` releases its previous view even if there
is no new publication. The test asserts the resulting empty `consumer_data` view;
it does not impose a keep-the-old-view contract.

## Relationship to removed coverage

- `common_pod_exchange`: pumped bidirectional payload/FIFO/source coverage restored.
- `common_pod_pressure`: saturation and successful capacity recovery restored.
  Closing with a queued message is covered separately; cancellation while the
  output lane is completely full and allocation-free publication are not restored.
- `common_authenticated_selection`: two direct sources, Host separation,
  authenticated source metadata and direct-input pause/resume restored for pumped
  preambles. No scheduler fairness or native execution claim is made.
- `common_bulk_buffers`: valid producer/consumer direction, exact facade capacity,
  latest/held views and coexistence restored. Reciprocal request combinations,
  configuration conflicts and facade alignment metadata remain separate.
  Existing independent raw-buffer alignment/concurrency tests remain unchanged.
- `common_bulk_retained_closure`: normal pumped facade closure with a held view
  restored in both directions, extending the earlier component retention tests.
  The wake-failure branch remains untested.

## Validation and fault sensitivity

[The harness](../../tests/communication_facade/run_tests.py) runs separately in
the existing Windows CI matrix and Linux CTest matrix (`MorphicCommunicationFacade`).
Each case must exit zero and emit its successful report. Missing reports, crashes,
timeouts and unknown selectors fail. CTest allows 120 seconds for the harness.

Validation on 30 Nov 2026:

- All five cases passed in Windows Debug/Release x64/Win32 and Linux GCC/Clang
  Debug/Release.
- Isolated Windows x64 Debug and Linux GCC Debug probes each confirmed five
  successful baselines and 18 intended assertion failures across 13 fault variants.
- The Windows x64 Debug ordinary suite and preceding connection establishment,
  connection retention and lifecycle retention harnesses passed.
- Policy, Visual Studio filters, UTF-8/line endings, unknown-selector rejection,
  documentation links and diff whitespace checks passed.

Fault variants drop or duplicate POD publication, corrupt source identity or
classify peer traffic as Host, falsely accept full output, discard pressure
interest, force spinning, bypass direct-input pause, omit bulk publication or
acquisition, acquire twice, report a closing connection as active, or retire after
only one quiescence acknowledgement. Each negative run must fail the intended
assertion with exit 1; arbitrary crashes or timeouts do not qualify.

The probes compile one changed Host object into separate executables using the
normal test object and ordinary shared libraries. Production source and libraries
are never overwritten. Existing Windows Release Basis Universal LNK4020 symbol
warnings and isolated-probe LNK4075 warnings remain in the evidence.

## Limits and local archive

These cases observe readiness, not native notification delivery. They cannot
prove that a parked peer wakes after POD publication, capacity return or bulk
publication. Native notification failure and exact publish-on-failure semantics,
serviced/native endpoint pairings, full Host dispatch and real DLL behavior remain
separate. Source metadata checks do not prove all invalid/stale facade calls or
all routing rejection combinations. Bulk view checks do not replace concurrent
raw-buffer tests.

Reciprocal/multi-requester negotiation, configuration/version conflicts, full-lane
cancellation, scheduler fairness and endpoint replacement remain in the audit.
The shared-library architecture and existing independent tests are unchanged.

The local archive is
`not_for_redistribution/runtime-test-archive/2026-11-30-communication-facade-restoration/`.
It snapshots changed source/documents, matrix results, regression and mutation
logs, probe sources/commands and a validation summary with SHA-256 manifests.
The twelve pre-existing documentation-cleanup changes are identified separately;
the new work preserves them. Original and preceding restoration archives remain
unchanged.
