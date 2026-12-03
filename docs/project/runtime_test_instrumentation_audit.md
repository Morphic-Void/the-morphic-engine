Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

# Runtime testing audit: completed work and remaining coverage

Updated 03 Dec 2026 for the fixed-ring Host worker transports.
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
  matrices, retained-input ownership/pins, multiple acquisitions and explicit
  alignment checks beyond the two owned-input completion baselines.
- [ ] Recipient departure/replacement through the real Host registry and DLL lifecycle,
  abandonment of already-published SchemaProcess acquisitions, pressure/deadline boundaries,
  and native backend failure remain.
  Controlled joined-worker failure settlement does not establish CHost's final
  completion-publication/drain race.
- [ ] Prepared-schema (`SchemaPrepare`) full worker-input ring handling needs focused
  checks: a new preparation returns `busy` without dispatch or a retained operation;
  retirement preserves the prepared schema and retries after capacity returns.
  The nine [replacement cases](runtime_test_coverage.md#prepared-schema-service)
  cover full client output, not these worker-input boundaries. General worker
  saturation and result retention tests do not establish these service contracts.
- [ ] SchemaPrepare joined missing-completion settlement remains separate: a worker
  can still fail after accepting work even though posting cannot fail through growth.
- [ ] Real provider DLL participation needs its refusal, borrow/notification/credit
  cancellation, retirement and ownership-accounting scenarios reviewed.
- [ ] Platform report handoff and capture stop/pressure/departure boundaries, together
  with Host window-shutdown scope, remain to review.

## Native-operation coverage requiring a design decision

- [ ] COwnerWait reset/acknowledgement/park interleavings, delayed native notification
  and publication at the final timeout decision lack deterministic checks.
  Its own acquire/release ordering also lacks isolated evidence.
- [ ] Event creation/reset/signal/wait failures and stored-error propagation need a
  controlled mechanism if they are to be tested. Native join failure/refusal
  likewise lacks negative retirement and cleanup coverage.
- [ ] Native join-entry observation remains scheduling-dependent. Connection pin
  retention is checked before and after progression, but temporary unpin/re-pin
  remains unobserved. Native retirement paths also lack early-unpin checks
  conditional on an already-quiescent peer.

## Suggested next reviews

1. `SchemaPrepare` full worker-input ring rejection and retirement retry, followed
   by joined missing-completion settlement. Use public interfaces and positive
   worker handshakes; distinguish input pressure from the covered full client output.
2. Schema retained-input pins, multiple acquisitions and abandonment of already
   published output, followed by the most valuable admission/budget boundaries.
3. The independent Host provider-borrow destruction gate and global failure with
   acknowledged outstanding obligations. Keep normal ordering and emergency policy
   separate, and establish fault sensitivity before claiming restoration.

Native backend failures and exact interleavings need an explicit support/design
decision. Preserve the single built library; completed plans do not authorize
new hooks or a broader implementation.
