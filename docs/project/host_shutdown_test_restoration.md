Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

# Ordered child shutdown: restored coverage

Implemented 30 Nov 2026 following the accepted first batch in the
[Host shutdown design](host_shutdown_test_design.md). This replaces the behavior
checked by the archived `HostMaintenance::ordered_shutdown` family through real
module loading and public execution callbacks. Other families from that review
are not marked restored.

## Cases and evidence

The existing [Host-pump harness](../../tests/host_pump/run_tests.py) now includes:

- `ordered-unload`: load the provider and wait for both serviced children to be
  ready; request provider unload; require A's retirement before B's stop and a
  correlated successful unload result before Executive exit.
- `ordered-shutdown`: establish the same ready provider, then unload the Executive
  to initiate normal Host shutdown. Require the provider's ordered child cleanup,
  coordinator destruction and DLL/SO unload to complete successfully.

The [fixture](../../tests/host_pump/ordered_shutdown.hpp) keeps native child state
inside the provider instance. Each child checks atomic stop permission; B also
requires an acquire observation of A's retirement. This detects eager Host stop
delivery even when the native callbacks happen to execute in A/B order.
The coordinator matches endpoint identities, correlations and statuses, rejects
duplicate lifecycle notices, and requires one create/start/stop/destroy per child.
Destruction must execute on the child's creation thread, separately from the Host
thread. Native counters are inspected only after the retirement notice.

Completion requires both child retirements and both accepted stop results.
The provider destruction callback refuses to free an incomplete instance, with an
immediate diagnostic that survives fatal shutdown. The harness requires exact
counts and ordering for readiness, A cleanup/retirement, B cleanup/retirement,
provider completion/destruction, DLL unload and, for explicit unload, its result.
Pumped coordinator destruction is observed through its callback and module unload;
the serviced-child endpoint-retirement log is not a coordinator event.

No sleep or fixed number of progress turns establishes readiness or ordering.
The existing operation deadlines and process watchdog bound stalled runs; they
are not negative evidence that an operation has not happened yet. The original
private-phase/module-container assertions are intentionally replaced by externally
observable lifecycle outcomes, rather than reintroduced as accessors.

## Validation

Both cases pass on Windows x64/Win32 Debug/Release and Linux GCC/Clang
Debug/Release. They use one and two requested Host workers, except Windows Win32
Debug, which retains the existing one-worker CI policy: 30 positive case runs
across eight compiler/configuration combinations.

Isolated Windows x64 Debug and Linux GCC Debug Host variants exercise both cases
against each of three faults:

| Fault | Required rejection evidence |
| --- | --- |
| Normal Host stop eagerly stops children | Immediate child stop-permission/order diagnostic and failing harness outcome. |
| An accepted provider-child stop is acknowledged but not delivered | Immediate fault-site evidence, no successful provider deactivation, and failing/hung process outcome. This is a liveness check; later emergency cleanup is not normal completion. |
| The pumped coordinator receives a premature destruction callback | Immediate incomplete-cleanup diagnostic and failing harness outcome; the fixture retains child context instead of freeing it. |

Each platform also runs an isolated unmodified Host baseline. Thus the negative
validation comprises six targeted rejections per platform, plus two baseline
passes. The fault copies live only under local validation output; production
sources, Core configuration and normal binaries are not replaced by fault builds.

Nineteen existing Host-pump scenarios pass on Windows x64 Debug and GCC Debug,
covering normal/mixed execution, activation failure, pump failure, shutdown with
pending work, replacement, destroy refusal, graceful timeout, and all existing
borrow/notification variants. Ordinary Debug tests are also checked on these two
platforms because they include the shared fixture implementation.

## Remaining limits and archive

This does not restore final background-worker publication during failure,
pinned-worker teardown refusal, the independent provider-borrow destruction gate,
global-failure phase/target combinations, fatal deadline/no-unwind probes or native
clock/join refusal. Emergency shutdown deliberately bypasses ordinary child
ordering and is not subject to the two new normal-stop cases.

No new friends, production test hooks, macros, configuration variants or library
projects were added. Existing test selectors and cases remain in place. The cases
join the existing default Host-pump CI invocation without another fixture build.

Local reference material is stored in
`not_for_redistribution/runtime-test-archive/2026-11-30-ordered-shutdown-restoration/`.
It contains the final changed sources, approved design, validation scripts,
isolated mutation sources/commands, runtime logs and SHA-256 manifests. Original
and preceding archives remain unchanged. Raw intermediate runs are retained as
development evidence; `validation-summary.json` identifies final accepted results.
