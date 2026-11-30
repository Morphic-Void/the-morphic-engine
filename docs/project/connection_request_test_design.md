Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

# Connection request identity and negotiation: replacement design

Review started 30 Nov 2026 after commit `9c21f29` restored the communication
facade cases. The design was accepted and implemented; the
[restoration record](connection_request_test_restoration.md) gives the actual
coverage, validation and limits. This document preserves the approved design.
The [remaining-work audit](runtime_test_instrumentation_audit.md) remains authoritative.

## Review of the removed checks

The original source in the local pre-removal archive was compared with the current
[coordinator](../../host/runtime/execution/direct_connections.cpp),
[preamble request handling](../../host/runtime/execution/module_preamble_lifecycle.cpp),
[facade routing](../../host/runtime/execution/module_preamble_communication.cpp) and
[Host endpoint resolution](../../host/runtime/host_endpoints.cpp).

| Archived family | Useful requirement for this stage |
| --- | --- |
| `common_bulk_buffers` | Complete the missing reciprocal-request combinations for either producer direction; existing facade data tests remain unchanged. |
| `common_bulk_configuration` | Refuse mismatched capacity or producer without damaging the original bulk connection or a coexisting POD connection. |
| `common_bulk_validation` | Reject zero/overflowing capacity and a producer outside the participant pair, with no connection exposure or retained storage. |
| `common_request_conflicts` | Distinguish version conflict, unavailable participant and duplicate pending request; allow recovery after participation. |
| `common_explicit_consent` | Reciprocal POD requests plus an independent requester share one handshake. Both consent outcomes reach every accepted requester exactly once. |
| `common_reused_correlation` | Repeatedly complete requests using the same correlation without leaking pending slots or misattributing results. The original repeats a rejected self-pair 48 times. |
| `common_delayed_request` | A legitimately delayed request observes closing, closed admission or a fresh successor according to its delivery point. |
| `common_address_replacement` | A new endpoint at the old address has a different identity/token; the old endpoint and old token cannot control or route to its connection. |

The requester-limit/departure family was also reviewed. Saturating eight requester
slots, terminal requester cleanup, global/per-client limits and bulk results held
across retirement are separate follow-up coverage. They require more participants
or explicit terminal-state setup and are not necessary for the first negotiation
batch. Existing establishment, lifecycle and facade tests remain intact.

## Contract distinctions the new tests must preserve

1. A duplicate **live correlation** is rejected synchronously by the preamble as
   `ESubmission::invalid`; no new lifecycle request or asynchronous result should
   exist. After the original result is consumed, that correlation can be reused.
   A second request from the same requester for the same pending pair, using a
   different correlation, reaches the coordinator and receives an asynchronous
   `EStatus::busy` result. These are different cases.
2. POD accepts connection version 1; zero is invalid and other nonzero versions
   are mismatches. Bulk requires a nonzero negotiated version, and an attached
   request must match the existing record's version. Do not turn the POD rule
   into an assertion that all bulk versions other than 1 are invalid. No contract
   version or production behavior needs changing for this test work.
3. A reciprocal request reverses the ordered first/second identities in its own
   result while sharing the same connection token. Assertions must preserve each
   request's argument order, rather than expecting every result to copy the
   first request's order.
4. Matching requests after activation report `already_connected`; a pending
   duplicate reports `busy`. Rejection of a conflicting request must not alter
   the accepted request's result or deactivate its connection.
5. Identity replacement can be tested at the coordinator/preamble boundary with
   separately constructed client records. That does not prove CHost's endpoint
   registry detachment or real DLL replacement. Those remain integration gaps.

## Approved implementation design

Use a focused `ConnectionRequests` suite in the existing MorphicTests executable,
with real pumped preambles and authenticated callbacks. Reuse the established
fixture approach and unchanged binding shim. No production accessors, new friends,
instrumented library variant or standalone test project is needed.

Start with the following bounded groups, then add the replacement-endpoint group:

| Group | Observable pass conditions |
| --- | --- |
| POD reciprocal success/rejection | A requests A/B, B requests B/A and C requests A/B before consent. A second C request with a different correlation gets `busy`. Exactly one offer/token per participant; no availability after only one consent. Both consents produce availability before participant success; rejection produces no availability. Each accepted requester receives one exact correlation/token/ordered-identity/status result. C receives no participant offer or close authority. |
| Bulk reciprocal and configuration/version conflicts | Both producer directions, matching reciprocal requests, differing capacity, differing valid producer and differing version. Verify one shared handshake for matches, precise conflict status otherwise, and continuing POD/bulk data access for the accepted connection. A later matching request reports `already_connected` with its own ordered identities. |
| Invalid and unavailable requests | Malformed bulk sizes/producer, invalid/POD-mismatched version, missing endpoint and self-pair. A participant delays its actual participation intent rather than having its state overwritten. Require the precise failure, no offer/activation, no retained connection, then a successful request after valid participation. |
| Correlation ownership/reuse | Reject reuse while pending before a second control leaves the preamble. Repeat 48 completed rejected requests, then reuse the correlation for success and a matching active-connection request. Count accepted requests, emitted results and callbacks independently. |
| Delayed request delivery | Hold one real outbound connect control in the driver, without synthesizing a pending request. Deliver during closing, after retirement with admission closed, and after retirement with admission open. Require closing rejection or a fresh successor token as appropriate. Repeat for POD and bulk where the same contract applies. |
| Endpoint replacement | Retire and stop the original endpoint normally; keep its record alive for safe stale-authority probes. Register a new client at the same address with a new identity and resolve future requests to it. Reject old-token routing and ignore old-client close/quiescence against the successor. Prove current-token exchange and source identity, then retire normally. Exercise POD and bulk ownership, with POD payload identity for the source check. |

The callback fixture needs a per-token event journal, explicit result records and
controllable consent/participation. It must not derive request correlations from
result counts, since out-of-order refusals are part of the test. Use fixed storage
with asserted bounds and independent expected records keyed by requester and
correlation. Preserve old client objects until all stale-authority probes finish.

Count result publications at the channel boundary as well as callbacks: the
preamble can coalesce duplicate pending result controls, so callback counts alone
are insufficient. A single-threaded driver may take the sole channel-reader role
to inspect a bounded batch, restore the exact messages before processing, and
assert restoration succeeds. Do not create concurrent readers or rely on private
coordinator record counts. Delayed controls must be restored/routed exactly once.

For stale quiescence sensitivity, hold the successor's real acknowledgement during
closure; otherwise an ignored/accepted stale acknowledgement is indistinguishable
while the record is active. Check backing and pins before any further held-view
access, then release the genuine acknowledgement and require cleanup.

Public Host restrictions suspend establishment deadlines; injected diagnostic
time and bounded turns remove timing thresholds. Each subprocess retains the
20-second watchdog. Require healthy preambles/coordinator, one destruction per
runtime, balanced allocation, released pins and empty attribution on completion.

## Sensitivity and completion criteria

Use isolated Host-object variants linked to the normal test object and shared
libraries. Candidates remove reciprocal matching, admit duplicate requests,
bypass configuration/version checks, reorder result identities, drop/duplicate
one fan-out result, retain a completed correlation slot, ignore a supplied routing
token, or accept stale endpoint authority. A probe qualifies only if the intended
assertion fails; crashes/timeouts do not establish sensitivity.

After implementation, run the new cases in the existing Windows x64/Win32
Debug/Release and Linux GCC/Clang Debug/Release builds. Add their bounded harness
to both existing CI matrices, run relevant ordinary/connection regressions once,
and validate fault sensitivity on Windows x64 Debug and Linux GCC Debug.
Update inventory dispositions only for demonstrated coverage and save source,
commands, logs and hashes in a new local archive. Retain explicit gaps for native
pairings, deadlines, notification failure, Host registry replacement and requester
limits/departure. Do not rewrite the completed facade archive.
