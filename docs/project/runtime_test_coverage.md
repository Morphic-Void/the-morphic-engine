Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

# Runtime tests: current restored coverage

Updated 03 Dec 2026 through SchemaProcess acquired-output lifetime settlement. This is the maintained coverage
reference for completed restoration work. The [audit](runtime_test_instrumentation_audit.md)
lists outstanding requirements and review decisions. The historical
[inventory](runtime_test_instrumentation_inventory.md) maps each original family
to retained, replaced or still-missing checks; a completed batch does not mean
every assertion in its original family has been restored.

Use [building and testing](building_and_testing.md) for selectors and commands.
These cases use the existing MorphicTests/Host-pump ecosystem and the shared Core
and Basis Universal libraries. No `MV_HOST_RUNTIME_TESTS` layout or separate
unit-test application has been reintroduced. Existing independent tests remain.

## Owner wait

[Public checks](../../tests/test_suites/HostWait_test_cases.cpp) cover initialization,
invalid use, coalescing, acknowledgement, pending activity at expiry and persistent
release. The [native suite](../../tests/test_suites/OwnerWait_native_test_cases.cpp)
covers signal, release, repeated two-producer publication/drain cycles and Windows
thread-message integration. Native cases run separately from ordinary TimedWait.

Missing native signal/release variants are rejected. Response is measured after
the notification returns, with a separate reserve before the native timeout;
producer scheduling before notification is not charged to that response. The
publication completion bound is a watchdog. Producers are joined before destruction.
These portable checks give the thread an opportunity to park. The Windows
checks cover thread messages only. Visible-window acceptance runs separately.

The [Linux tests](../../tests/test_suites/OwnerWait_linux_test_cases.cpp) added
for LP03 use linker wrappers in MorphicTests with a thread-local probe.
They exercise the same Core code as Host. Gates force publication between
drain and acknowledgement, before parking and on return from timeout. They
also hold a final producer between publication and its write across a drain
or release, then join it before destruction. Gate synchronisation means these
tests cannot independently prove the pending word's memory ordering.

Real pipes and eventfds cover simultaneous activity, descriptor zero, borrowing,
counter saturation and all three poll fault flags. Scripted interruptions and
clock values check remaining time against one deadline. Injected failures cover
creation, read, write, polling, clock reads and preservation of the first
aggregate error. The wrappers control syscall boundaries outside the kernel.

## Package and subscription

The [package cases](../../tests/test_suites/ThreadPackage_test_cases.cpp)
cover preparation rejection, terminal state versus actual return, native TLS-exit
retention during join/retirement/shutdown, failed-preparation exit and component
subscription initial/restricted/resumed notifications. They check buffered data,
subscription pins, wait control, destruction affinity and balanced allocations.

The exit-gate controller acknowledges readiness before worker creation. Completion
is sampled before controller cleanup, and premature frees are recorded. Missing-join
variants fail without requiring a correct join to take a minimum time. Scheduling
can still let the exit gate expire before join entry; this is not deterministic
interception of that instruction. Subscription uses the existing installed-binding
shim and explicit public client signaling, not a real DLL or CHost fan-out.

The `ai-idle` case binds the real AI module, checks the standard coordinator's
child descriptor and starts that child in a Host thread package. With readiness
queued, it checks for `Waiting` and an unchanged heartbeat across 250 ms.
Consuming readiness wakes the child, which must advance its heartbeat and park
again before direct stop, join and unload. The separate [AI lifecycle fixture](../../tests/module_lifecycle/ai_lifecycle.py)
runs the full Host and matches each endpoint's join and retirement to its
activation and worker unload in incident order. The fixture Executive checks
native residency at readiness and absence after both explicit unloads.

## Connection retention

Eight [POD/bulk cases](../../tests/test_suites/ConnectionRetention_test_cases.cpp)
cover both quiescence orders, an admitted operation crossing closure, terminal
control state before return and native exit before join. Backing contents and both
notification pins remain usable until the relevant obligations settle. Native
progression is also checked with peer quiescence withheld after joining one side.
Early-retirement/missing-join faults are rejected; allocation accounting checks
backing before another fixture turn could access prematurely freed storage.

Explicit quiescence can legitimately retire a connection while its worker remains
alive. These tests do not impose a universal native-join requirement. Supplying
acknowledgements while a test-owned operation is held isolates the admission guard;
it does not endorse that sequence as normal module behavior. Exact join entry,
temporary unpin/re-pin and join refusal retain their documented gaps.

## Preamble lifecycle

Eight [pumped lifecycle cases](../../tests/test_suites/LifecycleRetention_test_cases.cpp)
cover POD/bulk deferred quiescence under real lane pressure and stale install/activate
controls during closing, after retirement and across a successor token. Returning
one lane slot makes pending quiescence runnable; publication and Host consumption
are distinct retention boundaries. Retirement/callback counts and allocation
ownership are checked. The ninth `guard-read` control validates the armed native
memory-fault mechanism; arbitrary nonzero exits are not accepted as evidence.

These are actual preamble/channel/coordinator checks with controlled scheduling,
not full CHost routing or native endpoint-pairing qualification.

## Connection establishment

Twenty [establishment cases](../../tests/test_suites/ConnectionEstablishment_test_cases.cpp)
cover POD/bulk rejection and unsupported consent in either order, queued and
unpublished blocked installation, and allocation-failure sweeps including partial
transport setup. Two POD cases retain an independent requester's success/cancellation
result through transport retirement, then require exactly one correct publication
and callback after capacity returns. Partial installation retains backing/pins
until actual quiescence delivery. Allocation failure, early-retirement and lost
result checks have isolated fault evidence.

The allocation sweep does not fail halfway through notification-pin acquisition.
Bulk result pressure, requester departure and capacity/deadline matrices remain
separate requirements.

## Communication facade

Five [facade cases](../../tests/test_suites/CommunicationFacade_test_cases.cpp)
cover bidirectional POD payload/FIFO/correlation/source identity, full-lane recovery,
two direct inputs separated from Host input, direct-input pause/resume, sibling
traffic during closure and bulk producer roles in both directions. Bulk checks
include exact usable capacity, latest/held views, release on empty acquisition,
closure retention and a usable POD sibling. Fault variants check delivery,
identity, pressure recovery, facade validity and early retirement.

Readiness is observed through pumped preambles; it does not prove native wake
delivery or scheduler fairness. Allocation-free POD publication, cancellation
while its output is full and explicit bulk facade alignment remain outstanding.

## Connection requests

Fifteen [request cases](../../tests/test_suites/ConnectionRequests_test_cases.cpp)
cover reciprocal POD requests plus independent-requester fan-out, either bulk
producer direction, capacity/version conflicts, invalid/unavailable requests,
48 completed correlation reuses and exclusion while a correlation is live.
Delayed requests distinguish closing, closed admission and a fresh successor.
Address replacement rejects old identities/tokens for routing, close and quiescence
while current-token traffic continues. Isolated faults target these obligations.

Each accepted request has one publication and callback. Replacement is controlled
coordinator/preamble identity replacement, not CHost registry detachment or a real
DLL reload. Requester/global/per-client limits and requester departure remain.

## Ordered shutdown

The real [Host-pump fixture](../../tests/host_pump/ordered_shutdown.hpp) covers
`ordered-unload` and `ordered-shutdown`. Both children must be ready before the
trigger. Child B cannot stop until A has retired; each checks explicit stop
permission, matching lifecycle identity and destruction on its creation thread.
Provider destruction and DLL unload follow both child retirements; explicit unload
also requires its correlated result.

Eager child stops and premature coordinator destruction are rejected. Lost stop
delivery is classified as failed liveness, not successful emergency cleanup.
Normal ordering is not imposed on emergency shutdown. The independent Host borrow
gate, pinned-worker teardown refusal and final-worker publication race remain.
Existing `stop-timeout` covers graceful expiry with retained live state; it does
not prove fatal no-unwind behavior or injected/native clock failures.

## Schema service

Thirty-three [schema cases](../../tests/test_suites/SchemaCompletion_test_cases.cpp)
use a real worker, production conditioning and public service/channel operations:

- `document` / `runtime`: readable owned-input output, correlated acceptance and
  terminal result, explicit acquisition release/disposal and backing reclamation.
- `invalid-schema` / `limit` / `allocation`: admitted malformed-section, exhausted
  work-credit and scoped conditioning-allocation failures with their diagnostics.
- `cancel-before` / `cancel-after`: cancellation wins on either side of execution.
- `full-output` / `acceptance-full`: terminal or acceptance backpressure retains
  the required credits and ownership without retry allocation, then delivers once.
- `lost-before` / `lost-after`: actual worker return/join and queue drain precede
  failure settlement; an earlier acquired output stays readable until release.
- `departure-before` / `departure-after`: the stopped original endpoint retains
  its pending obligation; a separate successor gets no reply or operation. Private
  output and credit retire before teardown, with no late result.
- `retained-document` / `retained-runtime`: source production and acquisition
  release settle before retained admission. Disposal stays unpublishable before
  execution and between execution and completion. After completion the source
  disposes and reclaims, while the independent derived output remains readable.
- `retained-compose`: three distinct source assets/backings supply types,
  instances and data. Every source must remain protected, then reclaim. Reusing
  one asset in several slots would allow a surviving pin to mask an omitted pin.
- `retained-acceptance-full` / `retained-full-output`: source protection starts
  before acceptance/dispatch and ends at worker completion even if the derived
  terminal result cannot yet publish. The disposal endpoint remains unblocked.
- `retained-cancel-before` / `retained-cancel-after`: cancellation must preserve
  source protection until completion, then release it and reclaim private output.
- `retained-lost-before` / `retained-lost-after`: an acknowledged native return
  gate retains the source and worker obligation before actual return, join and
  output drain. Joined failure cancels deferred disposal with `delivery_failed`.
  Schema output admission remains closed, so a fresh disposal is not a valid
  retry; `close_schema_outputs()` drops its asset record during shutdown instead.
  Source reclamation must then finish while the failed terminal reply is blocked,
  preventing eventual operation destruction from masking a missing settlement
  unpin. The reply reports transport failure; private storage and credits settle
  once, and repeated failure settlement must neither free nor publish twice.
- `retained-rejection`: a valid first retained source followed by an invalid
  second asset produces no acceptance and an admission/retained-source diagnostic
  for input one. Worker cleanup, source disposal and reclamation must settle any
  partial pin; immediate validation-time rollback is not required.
- `lifetime-multiple-{document,runtime}-{original-first,extra-first}`: the
  original process-result token and an additional bytes acquisition identify the
  same immutable output with distinct tokens. Pending disposal rejects a new
  acquisition without a token/view. Both release orders preserve the surviving
  bytes; repeating the first release is rejected without affecting the survivor.
  Final release permits one disposal and one worker reclamation.
- `lifetime-authentication-{document,runtime}`: a foreign client cannot release
  the sole acquisition of an asset. After valid release and reclamation, a stale
  release is rejected and a separate asset's acquisition remains valid. The
  separate backing cannot mask premature disposal of the first asset.
- `lifetime-abandon-{original,extra}`: live-client cleanup preserves an acquired
  output. With the client stopped, active invocation, incomplete ingress drain
  and missing terminal-before-drain observation each independently prevent
  cleanup; the other conditions are satisfied. After all three are clear, cleanup
  releases the abandoned acquisition and permits disposal/reclamation exactly
  once. Repeated cleanup adds no work or replies. The two cases isolate the
  original process-result acquisition and a subsequent bytes acquisition.
- `lifetime-isolation-{document,runtime}`: cleaning up a quiescent client settles
  that client's acquisition while another client's acquisition of the same output
  remains readable and continues to defer disposal. Repeated cleanup must leave
  the survivor intact; its explicit release permits final reclamation.

Worker gates establish stable boundaries. The acceptance probe samples its request
before reading the queue, distinguishing no dispatch from delayed scheduling.
The synchronized allocator quarantines frees; backing lifetime is checked before
dereference, and failed results use only the active tagged-union fields.
Five-second progress bounds and twenty-second process watchdogs contain failures.

Fault evidence covers lost/duplicate replies, wrong outcomes, cancelled-result
override, leaked credits, dispatch before acceptance, retry allocation, skipped
failure settlement/reclamation and premature storage release. A delayed queue probe
passes. The successor stray-reply check is a fixture negative control, not a real
Host-routing fault. Broader assembly, admission/pressure/deadline matrices remain;
document output is not semantic type resolution. Existing shared-budget and real
Host schema-process tests remain intact.

Retained-input checks retain only asset IDs and non-owning allocation markers
after acquisition release. The source producers have no outstanding work or
acquisitions, and no concurrent users provide another pin. Checking both disposal
readiness and replies is essential: the asset record or reclamation queued behind
the gated worker can keep bytes alive despite a missing pin. Allocation liveness
alone, successful processing, or a full disposal reply channel would be weaker
evidence. No released source descriptor or byte view is dereferenced.

These cases preserve the ordinary Core build and use public service/channel
operations, production conditioning, test-local native worker gates and the
existing quarantining allocator. Owning-ingress full/retry, internal submission,
duplicate-source aliasing, mixed owned/retained input and the full
assembly/alignment matrix remain. Multiple acquisitions, wrong-client release and
acquired-output abandonment are covered by the lifetime cases above. Full CHost
join/drain ordering and native join failure remain separate from fixture ordering.

At the retained-input restoration, the thirty-case harness (including seven facility cases) passed across Windows
x64/Win32 Debug/Release and Linux GCC/Clang Debug/Release: 240 matrix executions.
On Windows x64 Debug and Linux GCC Debug, twelve isolated service mutations are
rejected in 25 case/fault pairs per platform: omitted pins (all or each input
slot), ignored operation borrows, early dispatch/cancellation/acceptance unpin,
omitted completion/joined unpin, partial-rejection cleanup loss and unpin deferred
until terminal publication. The partial-rejection fault removes both completion
unpin and eventual operation destruction; either correct cleanup path suffices.
Two premature-settlement fixture controls also fail; they test the oracle, not
CHost ordering. Each rejection requires exit code 1 and its intended assertion,
not a crash or subprocess watchdog timeout. Ten isolated baselines and all ten
cases with 250 ms delays at native readiness, receipt, execution, return-gate and
queue observations pass on each platform. Exact evidence and source hashes are
in the local `2026-12-03-schema-process-retained-inputs` archive. Earlier archives
and the still-partial original SchemaService references are unchanged.

Lifetime-settlement checks use a separate live disposal endpoint and per-client
service-idle checks, alongside allocation liveness. A remaining asset record or
another client's acquisition must not mask missing cleanup. No descriptor is
dereferenced after its acquisition is released; surviving bytes are read only
while another valid acquisition is held. Ordinary disposal also checks acquisition
identities, so this proves the external lifetime contract, not each backing-lease
mechanism independently.

The lifetime fixture sets public Host endpoint state to test the asset service's
response to quiescence; it does not prove that CHost establishes that state in the
correct order. Native client return/join, outstanding batch returns, captured
ingress heads, retained preambles and real registry/DLL replacement remain separate.
Readiness, execution and queue handshakes bound worker activity; no short silence
interval establishes retention. The original `process_full_output` live-cleanup
check did not exercise actual abandonment and could be masked by the asset record.

The forty-case harness passes across Windows x64/Win32 Debug/Release and Linux
GCC/Clang Debug/Release (320 matrix executions). On Windows x64 Debug and Linux
GCC Debug, sixteen isolated production mutations are rejected in 38 case/fault
pairs per platform: missing acquisition records or quiescence requirements,
premature or omitted cleanup, foreign/stale release acceptance or corruption,
release of every acquisition of an asset, ignored acquisition protection, and
each of the three endpoint quiescence blockers. Thirteen mutations affect asset/
schema services; three affect endpoint quiescence predicates. Every rejection
requires exit code 1 and the intended assertion, not a crash or subprocess
watchdog timeout. Ten isolated baselines and ten positive controls with 250 ms
worker readiness/receipt/execution/queue-observation delays pass on each platform.
Exact sources, commands, logs and the initial log-tag length correction are in
`2026-12-03-schema-process-lifetime-settlement`. Core and production sources are
unchanged; isolated variants replace Host/test objects and link the ordinary Core
library. Earlier archives remain immutable, including the now-historical original
`process_full_output` body.

## Registered facilities

The schema completion harness also runs seven [facility cases](../../tests/test_suites/Facility_test_cases.cpp).
They exercise registration, immutable backing, transaction admission, cancelled waits,
retained terminal replies and endpoint retirement through service/channel operations.
The `facility` pump subprocess loads real fixture modules and checks conditioning and
reclamation placement for each worker configuration. See the [facility validation record](../modules/host_facilities_validation.md).

## Prepared-schema service

Fifteen [SchemaPrepare cases](../../tests/test_suites/SchemaPrepare_test_cases.cpp)
run in the existing MorphicTests executable, with the same Core library:

- `success`: one correlated acquired descriptor with readable value 42; release
  acknowledgement, worker clear and retirement completion are distinct boundaries.
- `invalid-schema`, `limit`, `allocation`: malformed schema, source-byte limit and
  construction allocation failure preserve the worker diagnostic and map to the
  expected service status, without an acquisition or descriptor.
- `full-success`, `full-failure`: the actual result channel is full; repeated retry
  retains the result and one credit without allocation or early retirement, then
  publishes once after space becomes available.
- `abandonment`: cleanup cannot reclaim a live client's acquisition. After the
  client stops, cleanup schedules worker retirement exactly once.
- `departure-before`, `departure-after`: stop the recipient before execution or
  between execution and completion. The original operation/credit remains until
  settlement; neither the old endpoint nor a separate successor receives a result.
  Private output is reclaimed on the worker before fixture teardown.
- `input-rejection`: stop the native reader at an acknowledged gate, fill the
  worker input ring and require six requests to return one correlated `busy`
  result each, without acquisition, retained work, leaked credits or service failure.
  The worker drains the fillers and acknowledges an empty-queue probe; rejected
  work must not appear later. A fresh request using the same source then succeeds
  and retires normally. Final source disposal and allocator accounting check cleanup.
- `input-retirement`: acquire a valid result, hold and fill the worker input ring,
  then release the acquisition. Repeated progress must retain payload storage
  without allocation, worker dispatch or terminal failure. After the native reader
  drains the fillers, retirement dispatches once, clears on the worker and remains
  outstanding until completion. No descriptor is dereferenced after release.
- `lost-before`, `lost-after`: the native worker accepts preparation, then returns
  failure before construction or after constructing a valid private result, without
  publishing completion. An acknowledged return gate holds it alive while service
  progress must retain the operation, result credit, source and any prepared storage.
  A requested source disposal must remain deferred, including not becoming ready
  for publication. After actual return, join and an empty POD/owning output drain,
  `fail_pending()` produces one `conditioning_failed` result with preparation
  diagnostic `invalid_request` and no acquisition/view. The deferred disposal is
  canceled with `delivery_failed`; a fresh disposal succeeds during final cleanup.
- `retire-lost-before`, `retire-lost-after`: after acquisition release, the worker
  accepts retirement but returns without completion before or after clearing the
  prepared storage. While it is held alive, the service retains the operation;
  storage is live before clear and released after clear. Joined settlement reclaims
  any remaining storage without another worker dispatch or client reply. Repeating
  settlement must not free storage or publish replies twice in any of the four cases.

A real native worker invokes the public prepared-schema owner. Readiness,
execution, publication and retirement handshakes establish the boundaries; a
queue probe distinguishes absent work from an unscheduled worker. Five-second
progress bounds and twenty-second subprocess watchdogs are failure limits, not
short silence windows. The synchronized allocator quarantines frees and checks
payload lifetime before reads; tests stop reading descriptors when acquisitions
are released. Final accounting requires every fixture allocation to be released.
The allocation case calibrates the last construction allocation through a
successful public-owner preparation, then positively verifies failure injection.
It does not claim that parser allocation failures report `allocation_failed`:
those currently report `invalid_source` with the parser diagnostic.

The surviving BundleRequests prepared-schema tests still exercise production
workers, multiple acquisitions, source disposal, wrong-client release and acquired
view survival after joined failure settlement. PreparedSchema's independent owner,
budget and configuration tests are preserved.

For the original nine cases, isolated fault checks reject dropped/duplicate or miscorrelated replies, wrong
status/diagnostic mapping, leaked credits, discarded busy results, retry allocation,
live-client abandonment, omitted stopped-client cleanup/retirement and premature
clear/operation destruction. Delaying native readiness, queue observations and
execution acknowledgement by 250 ms still passes every case. These checks passed
on Windows x64 Debug and Linux GCC Debug; normal cases passed all eight existing
Windows/GCC/Clang Debug/Release configurations. Exact counts and commands are local.

The two input-ring cases additionally reject twelve isolated service faults on
Windows x64 Debug and Linux GCC Debug: wrong `busy` mapping, retained rejected
operations, dropped/duplicate replies, leaked credits, treating busy retirement
as terminal, early clear/erase, marking an unposted retirement as reclaiming,
allocation during busy retry, missing retirement dispatch and erase before its
completion. Two isolated baselines and both cases with 250 ms delays before native
readiness, read-gate acknowledgement, receipt, execution acknowledgement and queue
probes pass on each platform. All eleven normal cases pass across the eight
Windows/GCC/Clang Debug/Release configurations. The new evidence is in
`2026-12-03-schema-prepare-ring-pressure`; the earlier nine-case fault evidence
remains in its original archive. Core and production sources are unchanged.

The four missing-completion cases pass across the same eight configurations
(fifteen current cases per configuration). On Windows x64 Debug and Linux GCC
Debug, thirteen isolated service mutations are rejected in 27 case/fault pairs:
omitted preparation/retirement settlement, wrong failure diagnostics, missing
stopped-worker state, retained abandoned operations, dropped/duplicate or
miscorrelated failure results, exposed failed views, leaked credits, premature
retirement clear/erase and ignored source-borrow protection. Four additional
fixture negative controls deliberately call settlement at the live return gate
and are rejected; these are not mutations of CHost's join sequencing.
Four isolated baselines and all four cases with 250 ms delays before readiness,
receipt, execution acknowledgement, return-gate acknowledgement and native return
pass on each platform. The local `2026-12-03-schema-prepare-missing-completion`
archive records exact variants, commands and outcomes. CTest allows 320 seconds
for fifteen 20-second subprocesses; internal five-second progress bounds remain.

The fixed-ring worker conversion (`d5b3bcca`) makes the former queue-growth
uncertain-publication cases obsolete: posting does not allocate, and a full ring
rejects without publication. The new input cases check `busy` rejection and retained
retirement retry; the existing full-output cases exercise the client channel.
The construction allocation-failure case remains applicable. The missing-completion
cases establish service settlement when its caller correctly joins and drains first;
they do not establish that CHost always supplies that ordering, final-publication
races, native join failure/refusal, full Host registry/DLL replacement, the broader
retained input/pin matrix, or the SchemaProcess lifetime settlement covered
separately above. Deferred
raw-source disposal checks the combined service protection, not each pin in isolation.
The original successor stray-reply fault is a fixture
negative control, not a Host-routing mutation. Earlier validation details and
isolated sources remain in the local `2026-11-30-schema-prepare-restoration` archive.

## Validation records and retired reference material

Completed batches were reviewed and validated with their applicable Windows/Linux
matrices and isolated fault checks. Counts, commands, intermediate attempts and
precise platform limits live in immutable local evidence, not a rolling claim
that every old check was rerun after every later change. The preceding documentation-only
consolidation did not rerun runtime matrices.

All paths below are beneath `not_for_redistribution/runtime-test-archive/`:

| Work | Local reference/evidence directory |
| --- | --- |
| Original removal metadata and outstanding references | `2026-11-29-845af6b8` |
| Owner wait | `2026-11-29-owner-wait-restoration` |
| Package/subscription | `2026-11-30-thread-package-restoration` |
| Connection retention | `2026-11-30-connection-retention-restoration` |
| Preamble lifecycle | `2026-11-30-lifecycle-retention-restoration` |
| Establishment | `2026-11-30-connection-establishment-restoration` |
| Facade | `2026-11-30-communication-facade-restoration` |
| Request identity/negotiation | `2026-11-30-connection-requests-restoration` |
| Ordered shutdown | `2026-11-30-ordered-shutdown-restoration` |
| Schema completion/failure | `2026-11-30-schema-completion-restoration` |
| Schema acceptance/departure | `2026-11-30-schema-lifecycle-restoration` |
| SchemaPrepare completion/retirement | `2026-11-30-schema-prepare-restoration` |
| SchemaPrepare worker-input ring pressure | `2026-12-03-schema-prepare-ring-pressure` |
| SchemaPrepare joined missing-completion settlement | `2026-12-03-schema-prepare-missing-completion` |
| SchemaProcess retained-input lifetime | `2026-12-03-schema-process-retained-inputs` |
| SchemaProcess acquired-output lifetime settlement | `2026-12-03-schema-process-lifetime-settlement` |

Thirteen superseded design/restoration documents were retired from maintained
documentation after their current coverage and unresolved requirements were
consolidated here and in the audit. Their exact pre-cleanup bytes, including the
later annotations, are preserved in `2026-11-30-audit-consolidation`. Git history
also retains them. Historical removal totals and replacement validation evidence
are unchanged; the original code archive was pruned as described below.

## Original reference retirement

After the SchemaPrepare review, the local original-code archive was curated on
30 Nov 2026. Its `remaining-reference-source.zip` replaces `pre-removal-source.zip`;
the duplicate `removal.patch` was deleted. The current ZIP has 583 members: 12 test/
fixture reference files and 571 non-test baseline context files. The retained test
files are reference extracts, not a buildable test project.

The cleanup removes 278 redundant whole test-file copies, the original bodies of
all 52 independent families preserved in live tests, five additional live Audio
case/runner bodies, and these ten completed families:

- HostMaintenance: `ordered_shutdown`, including its dedicated helper block.
- ModulePreamble: `common_bulk_configuration`, `common_bulk_validation`,
  `common_request_conflicts`, `common_delayed_request`, `common_reused_correlation`.
- SchemaService: `process_drain`, `process_departure`, `schema_full_output`,
  `vanished_recipient`.

All 74 families retained at the 30 Nov cleanup retain their original bodies and
line positions, with shared fixtures and the Audio service adapter retained.
Following the fixed-ring worker conversion, `worker_poison` and the growth-poisoning
subcase of `process_worker_failure` are historical reference only, not outstanding
replacement requirements. This audit update does not alter the archive or its hashes.
The `process_full_output` body is now historical reference after the lifetime
settlement cases restored live-client preservation and added abandonment checks;
it has not been deleted in this batch. Keep the partially replaced assembly/transport,
pressure/deadline, Host/provider and platform cases. Lifetime restoration does
not replace every assertion in the still-partial families. Partial restoration is not
permission to discard the remaining original requirements.

The baseline directory's current `manifest.json` hashes the curated artifacts;
`reference-retirement.json` records every removed member/family and before/after
hash. `pre-retirement-manifest.json` preserves the original hash metadata without
retaining deleted code. Earlier restoration manifests record the baseline hash
as it existed then; the retirement record explicitly supersedes that expectation.
Other archives remain unchanged, including replacement tests, isolated faults and
validation evidence. Original tracked source remains available in Git at the
inventory's baseline revision; no Git history was rewritten.

The `2026-11-30-schema-prepare-closeout` directory records the final documentation,
review/validation summary and reference-retirement manifest. Commit metadata is
recorded locally after committing. No runtime matrix was repeated for this
reference/documentation-only cleanup.
