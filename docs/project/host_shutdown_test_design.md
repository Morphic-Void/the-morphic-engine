Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

# Host failure and shutdown: coverage review and replacement design

Reviewed 30 Nov 2026 against commit `47b7d63`. The ordered-child-shutdown batch
was accepted and implemented; the [restoration record](host_shutdown_test_restoration.md)
describes its coverage and validation. The review below preserves the findings
at that baseline. The [remaining-work audit](runtime_test_instrumentation_audit.md)
records outstanding requirements; the original local archive remains unchanged.

## What the removed tests actually established

The comparison used `HostRuntime_test_cases.cpp`, `HostMaintenance_test_cases.cpp`
and `ModulePreamble_test_cases.cpp` in the local pre-removal source archive for
baseline `845af6b8`, together with the current Host and Host-pump fixtures.

| Removed check | Original evidence and limits | Surviving coverage and remaining gap |
| --- | --- | --- |
| `final_worker_publication` | Two real native workers, but private Host setup and callbacks forced publication after the Host observed empty queues while a sibling had failed. Verified that the final scan result survived failure settlement instead of becoming a generic delivery failure. | Package join tests do not exercise this Host boundary. Public module failures do not reproduce a background-worker failure at this exact point. The deterministic race check remains missing. |
| `notification_shutdown_retention` | Forced the Host directly to its complete phase with a pinned worker package and synthetic module records. Refused teardown had to retain the whole graph, usable notifications and borrowed storage. Cleanup manually revoked retention. | `notify-shutdown`, `notify-abandoned` and `notify-replacement` exercise real notification/borrow lifetimes. `deactivate-failed` checks whole-runtime retention after destroy refusal. Neither establishes the pinned-worker teardown-refusal path. |
| `ordered_shutdown` | A coordinator created two serviced children, stopped A first, and stopped B only after A ended. Checked cleanup order, one destruction per child and native-thread affinity. Host assembly and driving were private, but the ordering protocol used public execution callbacks/intents. | `mixed` creates real serviced children and checks lifecycle/affinity, but requests both stops without an A-before-B dependency. This is a useful, directly replaceable gap. |
| `provider_borrow_destruction_gate` | Held a borrow while a provider requested completion. Asserted that sealing/destruction remained blocked, including after consumer quiescence but before provider retirement finished. | Existing provider fixtures withhold `work_complete` until their own borrow cleanup finishes. They exercise valid lifetime management, but can mask removal of the Host's independent borrow gate. |
| `global_failure_shutdown` | Covered Executive and provider create/start/runtime failure, initial and replacement creation, synthetic lost-reply accounting failure, another module's continued cleanup, and ordinary replacement isolation. | `activation-null`, `activation-failed`, `pump-failed`, `invalid-submission`, `borrow-provider-failed` and `replacement` cover substantial real-module behavior. They do not reproduce the complete target/phase matrix, deliberate reply-accounting corruption or all retained-state assertions. |
| `clock_failures` and fatal probe | Injected clock setup/read errors; fatal probes retained a deliberately stalled native worker and checked termination without stack unwinding. Repeated emergency entry must not extend the deadline. | `stop-timeout` exercises actual graceful expiry with live state and subsequent cleanup. Fatal expiry, clock errors and no-unwind evidence remain distinct gaps. Injection never proved an actual native clock failure. |
| `rejected_scan` | Injected initial-scan submission refusal and checked a clean, stoppable startup. | No equivalent submission-refusal replacement was identified in the inspected fixtures. An ordinary scan failure is a different condition. |

## What should remain in place

Keep the existing [Host-pump harness](../../tests/host_pump/run_tests.py) and its
ordinary `PumpExecution` cases. In particular:

- Borrow cases cover normal completion, cancellation, abandonment, shutdown and
  provider failure; notification cases also cover replacement and a real native
  publisher's final signal followed by join.
- The harness checks native retirement order explicitly for abandoned borrowers
  and abandoned/replaced notification consumers. It requires cleanup markers in
  the shutdown cases, but does not apply that same full ordering assertion to
  every case.
- `shutdown-pending` requires a cleanup reply after Executive exit was requested.
  `threaded-credits` exercises pending retained results during serviced shutdown.
- `deactivate-failed` requires the retained-runtime outcome and rejects provider
  unloading. This is destroy-refusal coverage, not native join-refusal coverage.

These are source-level coverage findings. This review did not rerun the matrix or
perform mutations against these existing cases. Their presence is not evidence
that every similar removed assertion is covered, or that every targeted mutation
would currently be detected.

## Recommended first implementation: ordered child shutdown

Extend the existing real-module Host-pump fixture with two focused cases:

1. **Ordered provider unload.** The Executive requests normal provider unload
   only after the coordinator reports both children ready. The coordinator stops
   A, waits for its retirement, then stops B. The Executive must receive the
   correlated unload result and exit normally.
2. **Ordered Host shutdown.** Establish the same ready state, then request normal
   Host shutdown. The same child dependency must survive the Host's stopping
   sequence; the coordinator and DLL must remain alive through both retirements.

Both children use the public `SExecutionV1` callbacks and existing
`create_child`/`stop_child` intents. Keep fixture state inside the provider DLL,
with per-instance child records. Use atomics for observations shared with native
child threads; consume destruction records only after the retirement notice.

The coordinator records permission immediately before submitting each stop.
A stop callback without that permission is an explicit failure, even if its
cleanup happens to run in the expected order. B additionally requires evidence
that A retired. This detects the Host eagerly stopping children, including when
thread scheduling would otherwise make an incorrect simultaneous stop look valid.

Require each child to be created, ready, ended, retired and destroyed exactly
once, with matched endpoint/correlation identities and destruction on its creation
thread. The coordinator's destroy callback checks both child retirements. The
harness requires successful process completion and provider retirement/unload
markers, and rejects emergency/fatal diagnostics in these normal-stop cases.

Readiness is an explicit prerequisite for the stop trigger. Do not infer it from
a delay. Progress through callbacks and authenticated notices; do not use a
fixed number of scheduler turns as proof of completion or non-completion. Use the
existing process watchdog only as a hang bound, not as the correctness oracle.

This requires no new production friends, private layout access, test macros,
clock injection or alternate Core build. Reuse the fixture projects and current
CI placement, including the existing x86 Debug worker-count exception.

### Required sensitivity checks

Before recording either case as restored, use isolated validation variants to:

- Make normal `CHost::stop_module` stop the children eagerly. The permission/order
  assertion must reject this, independently of child scheduling order.
- Suppress the coordinator's accepted child-stop delivery. The case must fail to
  reach its required terminal evidence; classify a watchdog result as a liveness
  failure rather than an order assertion.
- Permit coordinator destruction before child retirement. Its destruction guard
  must reject the premature callback without freeing live child context.

Verify the unmodified cases on Windows x64/x86 Debug/Release and the supported
Linux configurations, with the existing one/two-worker policy. Run relevant
existing Host-pump regressions after changes to shared fixture code. Archive the
final fixture source and fault-validation evidence locally using the established
restoration convention; do not modify historical archives.

## Subsequent work and design limits

**Independent provider destruction gate:** useful, but a separate focused design
is needed. `SExecutionProgress::work_complete` explicitly does not grant resource
retirement. A replacement must reach sealing with a live provider borrow and
permit eventual retirement through valid public operations. Merely delaying
`work_complete`, as the current fixture does, cannot test the Host predicate in
`progress_module_frontiers`. Require mutation sensitivity to removing
`provider_borrows_retired` before claiming this gap closed. Establish how the
fixture observes that boundary and safely finishes cleanup before implementation;
do not substitute elapsed time for that proof.

**Global failure with retained state:** follow with a focused real-module case
where all participants report ready before one callback returns failure, while
another participant owns an acknowledged outstanding obligation. Check stop
delivery and continued cleanup before destruction. This would complement existing
provider-failure cases; it would not restore create/replacement failures or
synthetic reply-accounting corruption. Emergency shutdown intentionally bypasses
normal child ordering, so it must have different expectations from the first batch.

**Final worker publication:** retain as an explicit gap. The production safeguard
samples worker termination *before* draining output; empty queues observed before
the final publication cannot authorize cancellation in the same turn. CHost's
public entry point cannot force publication into that interval. Stress alone is
not an equivalent replacement. If deterministic coverage is required, separately
review a production decomposition that makes the drain/settlement decision
controllable through an ordinary component interface, or an isolated validation
instrumentation approach. Neither is authorized by this proposal, and neither
should reintroduce configuration-dependent Core layouts.

**Fatal deadline and native refusal paths:** leave the existing graceful-timeout
case in place. A fatal probe requires its own subprocess design, expected exit
classification and positive live-resource/no-unwind evidence. Native clock/join
failure still needs a deliberate support decision. Do not incur another ten-second
fatal deadline in every CI case merely to replace an injected policy assertion.
