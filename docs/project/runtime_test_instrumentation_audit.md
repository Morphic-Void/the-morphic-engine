Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

# Runtime testing audit: completed work and remaining coverage

Reviewed 19 December 2026 through `bad292e`. This review incorporates
Linux parity evidence through LP09 and the LP10 desktop listening check.
Checked items record specific outcomes. Unchecked items identify a missing
guarantee or a comparison still needed. Keep the [coverage reference](runtime_test_coverage.md)
and the [136-family inventory](runtime_test_instrumentation_inventory.md)
for the original scope and archive provenance. The counts below belong to
their respective checkpoints.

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

## Host and Platform evidence since the restoration review

Use the following evidence when comparing archived assertions. The
[Linux parity plan](../backlog/linux_parity.md#active-programme) owns native
feature delivery and physical qualification. This audit tracks the specific
runtime guarantees that remain to be established.

- [x] **LP03 owner wait (`6f440f3`).** [Linux boundary tests](runtime_test_coverage.md#owner-wait)
  exercise drain, acknowledgement, park, delayed signal, interruption,
  expiry and backend errors. The [Host fixture](../modules/host_timed_wait.md#lp03-validation--16-december-2026)
  adds simultaneous progress, descriptor reuse, fault delivery and shutdown
  while readable. LP04 and LP06 subsequently exercised a real XCB source.
- [x] **LP04 window acquisition and retirement (`7ea8e94`).**
  [Portable cases](../modules/linux_host_wait_and_x11_window.md#portable-validation--17-december-2026)
  cover delayed establishment, cancellation and retirement. The
  [X11 Host runner](../../tests/host_pump/run_x11.py) checks failed creation,
  independent identity, shutdown during verification, quiescence and module
  unload. Unexpected loss after establishment exercises controlled emergency
  shutdown. Window creation failure and module provisioning refusal occur at
  different boundaries.
- [x] **LP06 desktop lifetime (`a237ba2`).** [Capture checks](../modules/linux_x11_desktop_input.md#native-capture-and-delivery)
  cover competing grabs and release after a late grant. The
  [Host and component cases](../modules/linux_x11_desktop_input.md#host-integration)
  distinguish shutdown with unread input and actual module unload from the
  controlled case where quiescence precedes the offer result. The
  [mapper regression](../../tests/test_suites/InputMapper_test_cases.cpp)
  preserves capture during text retargeting under continuous motion.
- [x] **Existing Platform report integration.** The [pump runner](../../tests/host_pump/run_tests.py)
  exercises injected publication, preparation finish and cancellation,
  requester departure and shutdown. The [validation record](../modules/platform_report_validation.md)
  distinguishes portable and injected evidence from native display capture.
- [x] **LP05 report lifetime (`6200e24`).** [Integrated qualification](../modules/platform_report_validation.md#lp05-integrated-qualification--18-december-2026)
  covers failed refresh with the prior revision retained, recovery and
  historical reads across unload and reload. Worker closure stops ordinary
  submissions while allowing settlement of admitted refresh work.
- [x] **LP07 controller lifetime (`dabceba`).** [Controlled Host cases](../../tests/input_host/README.md#linux-usb-controllers)
  cover empty and denied discovery and four-pipe delivery. The
  [witnessed shutdown](../modules/linux_controller_input.md#closing-with-input-active)
  retained a held input until close and verified borrow quiescence, endpoint
  retirement and both unloads. [Observed disconnect ordering](../modules/linux_controller_input.md#release-before-detected-removal)
  distinguishes an earlier native release from cancellation itself.
- [x] **LP08 surface and grant lifetime (`bc46870`).** [Native close checks](../modules/linux_x11_vulkan_surfaces.md#native-device-and-close-fixtures)
  verify that surface retirement and disconnect permit continued use of a
  healthy device grant. Explicit setup revalidates the new window and surface.
- [x] **LP09 worker lifecycle (`badf30e`).** All nine [worker process cases](../modules/linux_x11_vulkan_rendering.md#worker-process-qualification)
  exercise the real Host on Linux. They cover reactivation, late creation,
  startup and link failure, held results, two-way pressure and drain,
  independent progress and Platform reuse. Both platform checkers verify
  destruction, join and retirement. The [controlled recovery cases](../modules/linux_x11_vulkan_rendering.md#controlled-recovery-and-shutdown)
  separately force withheld completions and retained parents.
- [x] **LP10 ordinary playback (recorded in `bad292e`).** The [Linux HDMI run](../modules/audio_module_validation.md#native-linux-hdmi-listening-test)
  established audible playback, cleanup and Audio exit. Further audio
  qualification is deferred. No device fault was forced.
- [x] **Host acquisition and disposal.** The same [acceptance run](../../tests/texture/run_tests.py)
  checked shared borrows, deferred disposal, stale release and client exit.
  Compare these with the remaining acquisition cases before porting fixtures.
  They leave the independent provider destruction gate open.

## Reading the remaining work

For each archived case compare the trigger, state held at that point and
observable outcome with the surviving test. Reuse matching evidence. Keep
only the unmatched assertions open and record any obsolete premise separately.
Successful retirement alone cannot show that premature retirement was refused.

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
- [ ] Compare remaining coordinator child creation and failure, service startup,
  Executive replacement and routing with the [LP11 fixture comparison](../backlog/linux_parity.md#lp11).
  Reuse the nine Rendering worker cases above. Distinguish the fixture's
  refused startup from native thread creation failure. Keep Windows DLL
  guarantees and Linux ELF residency separate. Defer Audio-specific cases with LP10.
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
- [ ] Compare provider refusal, borrow, notification and credit cancellation,
  retirement and ownership accounting with the specific Platform cases above.
  A pointer capture grant is distinct from a Host notification pin. Keep
  the independent [destruction gate](#host-failure-and-shutdown) open.

### Platform boundaries still open

The [report cases](runtime_test_instrumentation_inventory.md#platformreport)
and [window case](runtime_test_instrumentation_inventory.md#platformwindow)
at `845af6b` forced the following conditions. The integration evidence above
establishes the broader outcomes. Retain these narrower questions wherever
the current contract still applies. [LP05](../backlog/linux_parity.md#lp05)
established native capture and replay. Its recovery checks leave the
allocation and full-ring conditions below to be compared explicitly.

- [ ] **Report handoff, phases 0–1.** Verify rejection with an allocation
  failure receipt at each of the two allocation points, then provider idle
  with no outstanding replies.
- [ ] **Report handoff, phase 2.** With a full consumer ring, retain one
  owed result without allocation or early exposure. Verify a single acquisition
  after capacity returns and readable bytes after provider closure until
  consumer retirement.
- [ ] **Capture boundaries, scenarios 0–1.** Check stop before the provider
  reads the request, correlation of the cancellation and interrupted receipt,
  and retention while the provider reply path is full. Verify settlement
  after publication independently of receipt consumption.
- [ ] **Capture boundaries, scenario 2.** Verify a stopped provider stays
  non-idle until its terminal and input-drain conditions hold. Requester
  departure exercises the other side of the exchange.
- [ ] **Window shutdown scope.** Check emergency stop during a live window
  through the Host maintenance driver. Verify destruction occurs once,
  callbacks finish, restrictions clear and the pump deactivates before
  retirement. Compare [portable window checks](../../tests/test_suites/PlatformWindow_test_cases.cpp)
  with LP04 and LP06 evidence before adding coverage. The archived fixture's
  exact callback count needs a current contract justification.

## Native-operation coverage requiring a design decision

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

1. **Provider lifetime with [LP11](../backlog/linux_parity.md#lp11).** Compare
   the [borrow scenarios](../../tests/host_pump/borrow_execution.hpp) and
   [runner assertions](../../tests/host_pump/run_tests.py) with the destruction
   predicate. Reach sealing with work complete and a live provider borrow.
   Show refusal while held and progress after quiescence. Check that removing
   the predicate would fail the test. Review global failure separately.
2. **Worker termination and final publication.** Compare LP09's held result
   with the full Host failure path. Force a final publication at termination
   and verify join, output drain and settlement in order. The existing
   Schema worker fixtures supply part of that ordering themselves.
3. **Schema assembly and admission.** Prioritise duplicate-source aliasing,
   mixed owned and retained inputs, and rejection at budget boundaries.
   This review can proceed independently of Linux hardware.

These are shared runtime priorities. The [Linux programme](../backlog/linux_parity.md#active-programme)
tracks filesystem, timing and diagnostic comparisons separately. No historical
family count has been revised on the strength of a broader integration pass.

Native backend failures and exact interleavings need an explicit support/design
decision. Preserve the single built library; completed plans do not authorize
new hooks or a broader implementation.
