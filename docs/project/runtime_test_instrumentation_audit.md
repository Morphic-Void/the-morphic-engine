Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

# Runtime testing: remaining coverage review

Updated 30 Nov 2026. These are outstanding coverage requirements and limits.
Each still needs a decision to restore, replace or deliberately retire the check.

## Host failure and shutdown

- Initial-scan submission failure must leave startup in a clean, stoppable state.
- A worker's final publication during failure must be observed before cancellation
  or retirement discards its result, notification ownership or retained replies.
- Graceful and fatal deadline failures need explicit policy checks with live
  resources, including diagnostic reporting and fatal termination without unsafe
  unwinding. Tests must distinguish an injected policy outcome from an actual
  backend failure.
- Global failure and ordered shutdown must preserve notification, batch, provider
  borrow and module-state lifetimes until their obligations settle.

## Startup, maintenance and module execution

- Native creation refusal and bound-module provisioning rejection need rollback
  and child-result checks, including partial allocation cleanup, one failure
  result and no unintended child execution.
- Startup module requests, self-change, child readiness/outcomes, requested Host
  stop and stop identity need coverage through the maintenance driver.
- FIFO/frontier ordering, sealing lanes, terminal batches, bounded/reentrant
  maintenance, deferred retirement and retained-capture pressure remain to review.
- Host retained ingress/output, fallback continuation, admission turns, replacement
  results, operation-owned results and reports need end-to-end lifetime checks.
- Provider-borrow destruction gates, pumped destroy refusal, coordinator children
  and real DLL create/run/destroy paths need integration coverage, including
  Audio, Rendering and Executive startup/protocol interactions.
- Subscription coverage still needs Host fan-out and quiet/resume behaviour
  through the complete Host driver.

## Connection contracts and integration

- Configuration/version conflicts, invalid producer/consumer selection, reciprocal
  requests and consent/result fan-out to multiple attached requesters need checks.
- Activation timeout/pressure, conflicting/delayed requests and
  per-client/global/requester limits remain.
- Partial notification-pin acquisition failure needs a separate design; allocator
  failures occur before pins are acquired.
- Bulk result delivery after retirement, requester departure, correlation reuse,
  cancellation while POD output is full and endpoint address replacement need coverage.
- Serviced/native endpoint pairings, full Host routing and quiet/resume wakeups
  remain beyond the pumped POD/bulk facade cases. Source metadata checks do not
  establish scheduler fairness or native capacity notification delivery.
- Allocation-free POD facade publication and bulk facade alignment metadata
  still need explicit replacement checks.
- Notification failure and exact publish-on-failure semantics remain untested
  by the replacement connection cases.
- Failed module creation, full Host drain/progress integration and serviced/native
  execution pairings remain distinct from the controlled component fixtures.

## Schema, provider and platform integration

- Schema processing/rejection, transport ownership and pins, drain, worker failure,
  recipient departure, pressure/deadlines, full output, publication poisoning and
  vanished recipients need replacement service-level coverage.
- Real provider DLL participation needs its refusal, borrow/notification/credit
  cancellation, retirement and ownership-accounting scenarios reviewed.
- Platform report handoff and capture stop/pressure/departure boundaries, together
  with Host window-shutdown scope, remain to review.

## Native-operation coverage requiring a design decision

- COwnerWait reset/acknowledgement/park interleavings, delayed native notification
  and publication at the final timeout decision lack deterministic checks.
  Its own acquire/release ordering also lacks isolated evidence.
- Event creation/reset/signal/wait failures and stored-error propagation need a
  controlled mechanism if they are to be tested. Native join failure/refusal
  likewise lacks negative retirement and cleanup coverage.
- Native join-entry observation remains scheduling-dependent. Connection pin
  retention is checked before and after progression, but temporary unpin/re-pin
  remains unobserved. Native retirement paths also lack early-unpin checks
  conditional on an already-quiescent peer.
