Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

# Runtime testing audit: completed work and remaining coverage

Updated 03 Dec 2026 through SchemaProcess acquired-output lifetime settlement.
Completed batches are checked below;
remaining requirements are unchecked. The [current coverage reference](runtime_test_coverage.md)
defines what the tests actually establish. The [historical inventory](runtime_test_instrumentation_inventory.md)
keeps all 136 original families and their current dispositions; completed batches
must not be counted as complete replacement of every assertion in those families.

## Completed restoration work

- [x] Public COwnerWait contract and native signal/release/publication regressions.
- [x] Package preparation, native lifetime and component subscription tests.
- [x] POD/bulk quiescence, admitted-operation and native-join retention tests.
- [x] Pumped preamble deferred quiescence, stale controls and successor tokens.
- [x] Connection consent/refusal, partial installation, allocation rollback and retained POD results.
- [x] Pumped POD/bulk facade delivery, pressure, source identity and closure.
- [x] Request negotiation/conflicts, correlation reuse, delayed delivery and endpoint identity replacement.
- [x] Real-module ordered child unload and normal Host shutdown.
- [x] Schema processing completion/failure, cancellation, terminal pressure and joined missing-completion settlement.
- [x] Schema acceptance pressure and controlled recipient departure before/after execution.
- [x] SchemaPrepare completion/failure, full output, live/stopped acquisition cleanup and controlled recipient departure.
- [x] Retire completed design/restoration notes and consolidate current coverage.
- [x] Review SchemaPrepare fault sensitivity, timing, shared-library configuration and archive consistency.
- [x] Prune redundant original test references; retain all 74 unresolved/partial families and document archive provenance.
- [x] Retire queue-growth uncertain-publication requirements after the Host worker
  POD transports changed to `TRing` (`d5b3bcca`). Posting no longer allocates;
  full rings reject without publishing. The old SchemaPrepare `worker_poison`
  variants and SchemaProcess growth-poisoning subcase are obsolete, not restored
  coverage. Their archived source remains historical reference only.
- [x] SchemaPrepare full worker-input ring rejection and retirement retry through
  public service/transport interfaces, with acknowledged native read gates and
  the ordinary shared Core library.
- [x] SchemaPrepare missing completion before/after preparation and retirement
  clear: live-worker retention, actual native return/join and empty output drain,
  failure/credit settlement, abandoned storage cleanup and repeated settlement.
- [x] SchemaProcess retained inputs: distinct-source pins, independent derived
  outputs, acceptance/terminal pressure, cancellation, joined missing completion
  and partial-admission cleanup, using the ordinary shared Core library.
- [x] SchemaProcess published-output acquisitions: both release orders and output
  kinds, foreign/stale release rejection, closed-source acquisition rejection,
  isolated terminal/quiescence blockers, abandoned-acquisition cleanup, client
  isolation and repeated cleanup. Endpoint lifecycle state is fixture-controlled;
  full Host generation of quiescence remains separate.

## Reading the remaining work

The unchecked items are unclosed contracts or review decisions. Some have broader
surviving integration tests; that is not evidence that every removed boundary has
been replaced. In particular, provider/platform and maintenance families still need
case-by-case comparison before deciding what to add. No decision has been made to
reimplement every archived test or introduce production fault hooks.

## Host failure and shutdown

- [ ] Initial-scan submission failure must leave startup in a clean, stoppable state.
- [ ] A worker's final publication during failure must be observed before cancellation
  or retirement discards its result, notification ownership or retained replies.
  Coverage must force the termination/drain boundary; stress alone is not equivalent
  evidence.
- [ ] Fatal deadline/no-unwind behavior and clock setup/read errors need explicit
  policy checks with live resources. Repeated emergency entry must not extend the
  deadline. Existing `stop-timeout` covers graceful expiry with retained live state;
  it does not establish fatal behavior or actual native clock failure.
- [ ] Pinned-worker teardown refusal must retain the complete graph and live
  notifications/borrows; ordinary package joins and destroy refusal do not prove it.
- [ ] The Host's independent provider-borrow destruction gate remains an explicit gap;
  broader global-failure, batch and module-state retention checks still need
  case-by-case replacement decisions beyond the existing Host-pump scenarios.
  A borrow-gate replacement must reach sealing with a live borrow; withholding
  `work_complete` masks the Host predicate.

## Startup, maintenance and module execution

- [ ] Native creation refusal and bound-module provisioning rejection need rollback
  and child-result checks, including partial allocation cleanup, one failure
  result and no unintended child execution.
- [ ] Startup module requests, self-change, child readiness/outcomes, requested Host
  stop and stop identity need coverage through the maintenance driver.
- [ ] FIFO/frontier ordering, sealing lanes, terminal batches, bounded/reentrant
  maintenance, deferred retirement and retained-capture pressure remain to review.
- [ ] Host retained ingress/output, fallback continuation, admission turns, replacement
  results, operation-owned results and reports need end-to-end lifetime checks.
- [ ] Remaining coordinator child creation/failure and real DLL lifecycle scenarios
  need integration coverage, including Audio, Rendering and Executive
  startup/protocol interactions beyond the existing fixtures.
- [ ] Subscription coverage still needs Host fan-out and quiet/resume behaviour
  through the complete Host driver.

## Connection contracts and integration

- [ ] Activation timeout/pressure and per-client/global/requester limits remain.
- [ ] Requester departure and terminal-result cleanup need coverage beyond normal
  reciprocal and multi-requester negotiation.
- [ ] Partial notification-pin acquisition failure needs a separate design; allocator
  failures occur before pins are acquired.
- [ ] Bulk result delivery after retirement and cancellation while POD output is full
  remain. Full Host registry detachment/replacement and real DLL replacement are
  still separate from controlled endpoint-identity replacement.
- [ ] Serviced/native endpoint pairings, full Host routing and quiet/resume wakeups
  remain beyond the pumped POD/bulk facade cases. Source metadata checks do not
  establish scheduler fairness or native capacity notification delivery.
- [ ] Allocation-free POD facade publication and bulk facade alignment metadata
  still need explicit replacement checks.
- [ ] Notification failure and exact publish-on-failure semantics remain untested
  by the replacement connection cases.
- [ ] Failed module creation, full Host drain/progress integration and serviced/native
  execution pairings remain distinct from the controlled component fixtures.

## Schema, provider and platform integration

- [ ] Schema processing still needs the full assembly/output and admission-rejection
  matrices and explicit alignment checks. Retained-input
  lifetime is restored for single-source outputs and three distinct composed
  sources; duplicate-source aliasing and mixed owned/retained inputs remain.
  The old owning-ingress full/retry and internal-submission assertions remain.
  Public wrong-client acquisition release is now covered by the lifetime cases.
- [ ] Recipient departure/replacement through the real Host registry and DLL lifecycle,
  pressure/deadline boundaries and native backend failure remain. Acquired-output
  cleanup with outstanding batch returns, captured ingress heads or retained
  preambles remains beyond the three isolated lifecycle blockers covered here.
  Controlled joined-worker failure settlement does not establish CHost's final
  completion-publication/drain race.
- [ ] The full Host's join/drain-before-settlement ordering remains distinct from
  the controlled SchemaPrepare fixture, which supplies that ordering correctly.
  Native join failure/refusal is not simulated by the worker-return cases.
- [ ] Real provider DLL participation needs its refusal, borrow/notification/credit
  cancellation, retirement and ownership-accounting scenarios reviewed.
- [ ] Platform report handoff and capture stop/pressure/departure boundaries, together
  with Host window-shutdown scope, remain to review.

## Native-operation coverage requiring a design decision

- [x] [Linux owner wait](runtime_test_coverage.md#owner-wait) drain, acknowledgement,
  park, delayed signal, timeout and backend failure boundaries covered in LP03.
- [ ] Windows COwnerWait reset/acknowledgement/park interleavings, delayed native
  notification and publication at the final timeout decision lack deterministic
  checks. Isolated acquire/release evidence remains open on both platforms.
- [ ] Windows event creation/reset/signal/wait failures and stored-error propagation need a
  controlled mechanism if they are to be tested. Native join failure/refusal
  likewise lacks negative retirement and cleanup coverage.
- [ ] Native join-entry observation remains scheduling-dependent. Connection pin
  retention is checked before and after progression, but temporary unpin/re-pin
  remains unobserved. Native retirement paths also lack early-unpin checks
  conditional on an already-quiescent peer.

## Suggested next reviews

1. The most valuable remaining Schema assembly/admission/budget boundaries,
   including duplicate-source and mixed owned/retained input cases.
2. The independent Host provider-borrow destruction gate and global failure with
   acknowledged outstanding obligations. Keep normal ordering and emergency policy
   separate, and establish fault sensitivity before claiming restoration.
3. Full Host worker termination, final publication and output-drain sequencing;
   component tests that call settlement after joining do not establish this contract.

Native backend failures and exact interleavings need an explicit support/design
decision. Preserve the single built library; completed plans do not authorize
new hooks or a broader implementation.
