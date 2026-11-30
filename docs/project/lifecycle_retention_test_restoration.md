Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

# Preamble deferred quiescence and stale-control restoration

Implemented 30 Nov 2026 following the replacement-design review. This follows
the [connection retention restoration](connection_retention_test_restoration.md).
The original `common_deferred_quiescence` remains archived; its replacement is
described separately rather than changing historical removal counts.

## Scope and fixture

[LifecycleRetention_test_cases.cpp](../../tests/test_suites/LifecycleRetention_test_cases.cpp)
adds eight cases to MorphicTests: `pod-` and `bulk-` versions of `deferred`,
`closing`, `retired` and `successor`. A ninth subprocess, `guard-read`, verifies
that the test-owned inaccessible descriptor page actually faults on a read.

Two real `CModulePreamble` instances run sequentially on one native thread.
Their callbacks participate, consent and acknowledge quiescence through the
authenticated communication facade. A small Host driver consumes their actual
lifecycle records and calls the public coordinator methods. It also acknowledges
empty shutdown frontiers so both real runtime destroy callbacks complete.
There are no simulated native workers, private connection lookups, fabricated
quiescence flags or production test hooks. Core and Basis Universal configurations
and all production source remain unchanged.

The fixture reuses the existing `SBoundModuleTestAccess::install` unchanged.
This retained friend helper installs in-process binding stubs; consequently,
the fixture is not entirely friend-free. It does not inspect preamble or
connection state. No DLL is loaded and no new friend access is introduced.

Channel roles are driven sequentially with no competing producer or consumer.
Pressure padding is explicitly marked and discarded by the test driver; it is
never interpreted as a legitimate coordinator acknowledgement. The ring can
round up its requested capacity, so the fixture fills its reported writable
capacity and checks that the next publication fails.

The preambles use the existing injectable awake-clock interface, advancing one
tick per read. Wall-clock delays cannot accidentally expire a diagnostic timer
and change a `work_pending()` assertion. Progression is bounded by explicit
turn counts and the subprocess watchdog, with no sleeps or minimum-duration
assertions. This does not test native wake delivery.

## Coverage and observations

All eight cases establish a real connection and observe successful participation,
availability and connection-result callbacks. One module then withholds its
quiescence intent while the peer acknowledges. The fixture fills that module's
outgoing lifecycle lane, lets its callback relinquish the connection, and checks:

- Storage and both notification pins remain retained without delivery of the
  acknowledgement to the coordinator.
- The full lane parks pending quiescence rather than making `work_pending()` spin.
- Reading exactly one padding record makes the pending acknowledgement runnable.
- The preamble publishes quiescence exactly once into that space. Backing remains
  retained until the Host driver actually consumes the acknowledgement.
- Both endpoints receive retirement exactly once; backing and pins are released.
- Repeated turns introduce no duplicate acknowledgements or retirement callbacks.
- Both runtimes shut down and are destroyed once; all allocations balance and
  final memory attribution is empty.

An allocator ledger captures only transport installation allocations while
decisions are delivered. It excludes the coordinator's retained collection
capacity. After every ordinary coordinator progression, the fixture verifies
retention if an acknowledgement remains absent, before another preamble turn
can touch prematurely reclaimed backing under a mutation.

The additional case-specific checks are:

| Case | Checks |
| --- | --- |
| `deferred` | The pressure/retry/retirement sequence above, independently of stale traffic. |
| `closing` | Stale install and activate records during blocked quiescence cause no availability callback, reopen no facade and cause no endpoint failure. |
| `retired` | Both stale records are ignored after retirement. The facade reports no token, active state or closing state, and the preamble has no runnable work. |
| `successor` | A fresh connection reuses the first empty preamble slot with a distinct token. An old install is ignored while the successor is accepted, and an old activate is ignored while it is installed but not activated. Legitimate activation then succeeds with the successor's identity, followed by normal retirement. |

The successor stages are established through visible offer/decision/install
messages, not private phase writes. The fixture does not duplicate transport
payload tests or claim full module execution-mode coverage.

## Descriptor rejection before access

Stale install messages carry a pointer to a test-owned unreadable page rather
than a dangling production pointer. Both the closing-phase rejection and the
absent/wrong-token rejection must occur before reading that descriptor. The
page is mapped inaccessible on Windows and Linux and released after successful
fixture teardown. Failure to allocate or release it fails explicitly.

The harness treats `guard-read` as successful only when its armed marker is
followed by the specific native access-violation/segmentation-fault exit. An
ordinary case must exit successfully with its test report. An arbitrary crash,
timeout or ignored selector cannot count as a passing ordinary case. Windows
error dialogs and Linux core dumps are disabled for these subprocess probes.

These checks observe actual descriptor reads; they do not make a claim about
microarchitectural speculative execution. No external memory is targeted.

## Validation and sensitivity

The focused harness is
[tests/lifecycle_retention/run_tests.py](../../tests/lifecycle_retention/run_tests.py).
Windows CI runs it in Debug/Release x64/x86. CMake registers
`MorphicLifecycleRetention` in the existing Linux matrix. Each subprocess has
a 20-second watchdog; CTest allows 210 seconds for the complete harness.
The ordinary suite does not duplicate these cases.

Isolated mutation probes exercise the following regressions independently for
POD and bulk:

- Discarding quiescence after a failed enqueue.
- Reporting pending work despite a full lifecycle lane.
- Failing to report pending work when capacity returns.
- Retiring before the first endpoint's acknowledgement.
- Accepting an install in the closing phase.
- Accepting activation in the closing phase.
- Reading a rejected descriptor before validating the token/phase.
- Ignoring exact-token identity during install lookup.
- Activating an installed successor using an old token.

Mutation executables replace one Host object at a time, using the normal test
object and the normal shared libraries. Production source, binaries and libraries
are never overwritten. Assertion failures must match their intended assertion;
descriptor-read probes must have the armed marker and specific native fault exit.

Validation completed on 30 Nov 2026:

- All eight cases and the guard-page control passed in Windows Debug/Release
  x64/Win32 and Linux GCC/Clang Debug/Release. The complete focused harness took
  approximately 0.15-0.5 seconds locally.
- Windows x64 Debug and Linux GCC Debug isolated probes each confirmed 27
  outcomes: eight successful baseline cases, the expected guard-control fault,
  and 18 targeted regression failures. All used the final normal test object.
- The Windows x64 Debug ordinary suite returned zero with `ALL TESTS PASSED`.
  The preceding eight connection-retention selectors also passed unchanged.
- Policy validation, Visual Studio filters, line endings, UTF-8 checks and
  `git diff --check` passed. Source snapshots and archive hashes were verified.

Initial fixture validation exposed the ring's capacity rounding; the final test
uses its reported capacity. Final Windows Release links retain the existing
Basis Universal LNK4020 debug-symbol warnings; isolated non-incremental mutation
links report LNK4075. These are retained in evidence, not claimed as warning-free
builds. The earlier inventory's UTF-8 punctuation was preserved during editing.

## Fixture limits and related coverage

These cases cover POD/bulk deferred quiescence and stale controls. The later
[establishment tests](connection_establishment_test_restoration.md) cover consent
refusal, allocation rollback, partial installation and retained POD results.
Neither fixture qualifies the native execution pairing matrix, full CHost
routing, real DLL binding/lifetime, OS wake failure, activation deadlines,
address replacement or arbitrary stale protocol traffic. The
[current audit](runtime_test_instrumentation_audit.md) tracks remaining work.

The local archive is
`not_for_redistribution/runtime-test-archive/2026-11-30-lifecycle-retention-restoration/`.
Its source and evidence snapshots have a SHA-256 manifest, including a reference
to the original pre-removal archive. Earlier restoration archives are unchanged.
