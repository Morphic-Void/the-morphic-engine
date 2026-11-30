Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

# POD and bulk connection retention test restoration

Implemented 30 Nov 2026 following the replacement-design review. This follows
the [package/subscription restoration](thread_package_test_restoration.md).
The [original inventory](runtime_test_instrumentation_inventory.md) and
[removal ledger](runtime_test_instrumentation_removal.md) retain their historical
family names and counts; replacement coverage is described separately here.

## Scope and implementation

[ConnectionRetention_test_cases.cpp](../../tests/test_suites/ConnectionRetention_test_cases.cpp)
adds eight focused selectors to the existing MorphicTests executable:
`pod-quiescence`, `bulk-quiescence`, `pod-operation`, `bulk-operation`,
`pod-terminal`, `bulk-terminal`, `pod-exit` and `bulk-exit`.
The quiescence selectors each exercise both acknowledgement orders with fresh
fixtures. The exit selectors each exercise peer acknowledgement before and after
native join, giving twelve scenario executions across the eight subprocesses.

Production sources, class layouts and the shared Core/Basis Universal build
configurations are unchanged. No instrumentation macro, fault field, new friend,
exported test API or separate test project is introduced. The exact chrono/thread
policy allowances apply only to the new test source. Existing independent bulk
backing-ownership and concurrent-exchange tests remain unchanged.

The fixture drives `CDirectConnections` with public `SClientRecord` and
`CModuleChannel` operations. It registers both participants, consumes their
participation/offer/install/activate/result messages, and submits the corresponding
consent and activation acknowledgements. Descriptors and notification handles
come from actual installation messages, never private record lookup.

This is a Host component driver, not a real module facade or complete CHost loop.
The fixture owns both lifecycle-channel roles sequentially. A real raw
`CThreadPackage` worker supplies the native lifetime, admitted-operation and
late-signal interleavings, but never consumes those lifecycle channels. No module
preamble is activated and no DLL is loaded. Public endpoint identity/wake fields
are provisioned explicitly; native returned/joined state is never fabricated.

## Coverage

| Selectors | Checks |
| --- | --- |
| `*-quiescence` | Closing refuses new admission. Either endpoint's acknowledgement alone leaves the connection, captured backing and both notification pins retained. The POD payload remains readable; a previously acquired bulk consumer view remains intact while that consumer withholds acknowledgement. Both acknowledgement orders are checked. After both sides relinquish access, the coordinator releases backing/pins and publishes retirement once, while the native worker is still alive. |
| `*-operation` | A real worker acquires `CDirectOperation` before closure, then waits. New admission is refused. The coordinator retains backing/pins while the operation is outstanding, even after both controlled acknowledgements. The admitted operation subsequently publishes and signals successfully; its POD payload or bulk bytes are verified before progression retires the connection. |
| `*-terminal` | A callback publishes terminal control state while remaining inside its entry function. The client has not yet returned, so terminal fallback cannot retire it. The peer acknowledges quiescence, but both pins/backing remain and package shutdown refuses. A final native notification succeeds. Once entry returns and empty Host ingress is observed, progression performs join and retirement. |
| `*-exit` | The same setup holds the returned worker in native TLS cleanup. With peer quiescence and drained admission already established, `CDirectConnections::progress()` must itself join the worker before retiring the connection. The exit-gate completion snapshot precedes controller cleanup, and the allocator records any captured-backing free before gate completion. A second fresh fixture withholds peer acknowledgement until after progression joins the native side; both pins and backing must still be retained, then retire after that acknowledgement. No explicit package join occurs before either progression call. |

All variants check final idle/empty coordinator state, released connection pins,
released captured backing, no duplicate retirement messages, retained package
wait control until package shutdown, and empty final memory attribution with
balanced allocations. A terminal participant need not receive a retirement
message; the live peer must receive one. Explicitly quiescent live participants
both receive it.

The admitted-operation case intentionally supplies coordinator acknowledgements
while a test-owned operation is held. This isolates the admission-drain guard
from the two acknowledgement guards. It is a defensive component input, not a
claim that a correct module preamble acknowledges quiescence with outstanding
operations. The test driver also consumes the completed publication directly
before the next progression call; it does not exercise module facade access
after quiescence.

## Storage, thread ownership and failure safety

The allocator captures allocations only while the second consent installs the
transport. It observes their release without knowing private offsets, record
layout, allocation sizes or addresses in advance. Coordinator collection capacity
and endpoint channel allocations are not mistaken for transport backing that
must be released at connection retirement. All fixture allocations must be gone
after teardown, including that retained collection capacity.

The fixture asserts captured storage and pin retention before inspecting
descriptors/data or allowing a held worker to resume. Fatal prerequisite failures
exit the subprocess rather than dereference released memory or unwind state still
borrowed by a native thread. No descriptor, notification handle or view is used
after connection retirement. Consumer views are relinquished before that side's
normal explicit acknowledgement. The worker is the sole publisher during the
admitted-operation scenario; the driver is the sole consumer.

Native exit uses the readiness-handshaked TLS gate established by the package
tests: the controller must acknowledge entry before worker creation. The 250 ms
gate-release window begins only when the owner announces progression. The owner
snapshots gate completion immediately after progression, before announcing return
or joining the controller. There is no minimum-duration assertion for correct
joins. TLS cleanup performs only atomic operations and yielding.

This remains a finite scheduling-dependent regression, not deterministic
interception of native join entry. Descheduling around the operation/observation
can let the gate finish before a missing join is observed. Five-second progress
bounds and the outer watchdog can fail under extreme stalls. Gate completion
observes the held TLS section; the production native join supplies the complete
thread-lifetime guarantee. These limits are not claims of native wake latency.

The coverage review found that releasing a notification pin just before native
join escaped the original eight selectors. The additional exit scenario leaves
the peer unacknowledged across the join, then checks both pin counters on the
owner thread before acknowledging that peer. This detects the demonstrated early
unpinning of either endpoint without reading Host-owned, non-atomic counters from
TLS cleanup or a controller thread. The original, fully retirement-eligible run
remains first so the additional peer guard cannot mask missing-join regressions.
This is a post-join retention check, not continuous observation inside progression:
temporary unpin/re-pin, or early unpin conditional on the peer already being
quiescent, is not independently observed. No production test hook is added.

## Relationship to removed coverage and remaining gaps

- `common_native_join_retention(false/true)`: restored through real callback,
  native-exit, pin and backing checks. Pending POD contents and bulk view contents
  now provide additional storage witnesses. The old injected join-refusal branch
  and deliberately failed module-create callback are not reproduced.
- `common_bulk_retained_closure(false)`: backing/view retention and eventual
  retirement are partially replaced. Module-facade inactive-return behavior and
  module callback delivery are outside this component fixture.
- `common_bulk_retained_closure(true)` and POD wake-failure variants: notification
  failure injection and exact publish-on-failure semantics remain deferred.
- `common_close_during_signal`: admitted publication and notification crossing
  closure are covered for both POD and bulk. This does not restore the old
  pumped/serviced module-preamble pairing matrix or facade authentication.
- Connection setup limits, conflicts, expiry, address replacement and full
  Host/module integration remain separate work. Allocation failure and partial
  installation are covered by the later
  [establishment tests](connection_establishment_test_restoration.md).

OS join failure remains unforced: the test does not reintroduce a private refusal
flag or misuse self-join. Explicit quiescence can legitimately retire connections
while native execution remains live; tests must not impose a universal join rule.

## Execution and validation

[run_tests.py](../../tests/connection_retention/run_tests.py) runs each selector
in a fresh process, requires successful exit and the expected report, saves logs
and JSON results, and enforces a 20-second timeout. Unsupported/unknown cases fail.
Windows CI runs it in Debug/Release x64/x86; CMake's
`MorphicConnectionRetention` runs in the existing Linux compiler/configuration
matrix with a 180-second overall timeout. The ordinary suite does not duplicate
these cases.

Validation completed on 30 Nov 2026:

- All eight selectors passed in Windows Debug/Release x64/Win32 and Linux
  GCC/Clang Debug/Release. The complete harness took approximately 1.1-1.6 seconds
  locally. The final POD checks verify the message type and payload value.
- The Windows x64 Debug ordinary suite completed with exit code zero and
  `ALL TESTS PASSED`. It ran before the additional POD payload-value assertion
  and deferred-peer exit scenario, both confined to the focused selectors;
  ordinary test bodies are unchanged. Unknown focused selectors fail explicitly.
- Isolated Windows x64 Debug and Linux GCC Debug mutation runs each passed eight
  baseline controls and rejected 88 targeted regressions. Removing the
  coordinator's join condition and bypassing the package's native join each
  failed both exit selectors on ten repetitions per transport: 40 missing-join
  rejections per platform. Dropping either endpoint's quiescence guard failed
  both transport selectors (four rejections); bypassing admission drain failed
  both operation selectors (two); early unpinning failed both terminal selectors
  (two). Releasing either endpoint's pin immediately before the native join
  failed both exit selectors on ten repetitions per transport and endpoint
  (40 further rejections). Every rejection matched its expected assertion, not
  merely nonzero exit.
- Each mutation replaced only its selected Host/package object in an isolated
  executable using the normal test object and shared libraries. The final test
  object was relinked into all probes after the deferred-peer scenario was added.
  No mutation overwrote production source, ordinary executable or a shared library.
- Build policy checks, Visual Studio filters, line endings, changed/new-file
  UTF-8 checks and `git diff --check` passed. Maintained source snapshots and
  archive member hashes were verified.

The initial GCC/Clang compile identified an ambiguous empty-view assignment;
the final source explicitly resets `CMemoryConstView`. Windows Release links
retain the pre-existing Basis Universal PDB LNK4020 warnings. Isolated Windows
probe links report LNK4075 because their non-incremental link omits Edit and
Continue. These warnings are retained in the logs, not described as warning-free
builds.

The local reference archive is
`not_for_redistribution/runtime-test-archive/2026-11-30-connection-retention-restoration/`.
It preserves maintained source snapshots, commands, isolated mutation sources and
logs with a SHA-256 manifest. The original pre-removal archive and both earlier
restoration archives remain unchanged. `before-pin-retention-fix.zip` preserves
the preceding source/evidence/manifest and the review probe that originally
passed all eight selectors despite unpinning before join.

## Related coverage

The [preamble lifecycle tests](lifecycle_retention_test_restoration.md) cover
blocked quiescence and stale controls. The
[establishment tests](connection_establishment_test_restoration.md) cover consent
refusal, allocation rollback, partial installation and retained POD results.
Both use real pumped preambles and the same library configuration. The
[current audit](runtime_test_instrumentation_audit.md) tracks remaining work.
