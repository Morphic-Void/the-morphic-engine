# Host cadence and native event waiting

Implementation authorised 6 November 2026, following the direct POD connections.
The public contract is platform-neutral. Windows and the current Linux shell are
the initial implementation targets; Android and macOS native UI drivers remain
future work, with their requirements constraining this interface.

## Scheduling contract

Host retains scheduling policy: nominal 120 Hz housekeeping opportunities in awake
monotonic time, bounded fair work passes, operation deadlines and shutdown.
Cadence points are anchored to one origin. Early wakes preserve the next point;
overruns skip missed periods without catch-up passes. Suspend pauses awake time.
Timer precision, descheduling and native callback duration prevent any hard
8.333 ms response guarantee.

Host waits only after a complete pass and durable state/output checks. Exhausting
a drain budget requests another fair pass. Waiting for peer capacity, a borrow,
an asynchronous result or a deadline does not by itself prevent sleeping.
`SExecutionProgress::work_pending` means that another invocation can make progress now.
Native-event ownership is a separate registration, retained through stopping
until native resources and callbacks have relinquished it.

The current module ABI is version-1 `SExecutionV1`, exported as
`morphic_module_execution_v1`. Host drives both pumped and serviced preambles.
The `k_execution_native_events` flag reserves exclusive native-event ownership
before creating a pumped context; a second owner is rejected before callbacks.
`SExecutionProgress::native_source` lends one typed source until owner re-entry.
The [preamble](../../host/runtime/execution/module_preamble.cpp) withdraws it
before each invocation, including lifecycle callbacks and destruction. Only
successful, validated progress grants a new loan. A failed call leaves no loan.
The exclusive role survives gaps and stopping. The same capability gates the
durable application-stop request in `stop_requested`.

For each execution, new sources use increasing nonzero generations without
wrap. The same live source can renew its generation, including through a
successful cleanup callback after a failed invocation. Returning `none` or
receiving a source fault retires that generation. Replacement requires a fresh
generation even when the descriptor number is reused. Windows Platform assigns
its queue source a generation independent of the window token.

Host matches a source failure to the module instance, endpoint, kind, descriptor
and generation. It excludes the source before the next turn and passes the
generation and diagnostic once in `SInvocation::wait_failure`. Stale failures
have no effect. Only the owner services the resource and decides how to recover.

Each pumped delay in `next_wake_ns` can shorten the outstanding deadline.
An early callback cannot postpone it. A service pass starting at or after
the deadline consumes it. Retained or inactive pumps cease to limit waiting.
Serviced workers continue to use the latest delay with their epoch wait.

The wait is shortened to the earliest applicable Host-owned deadline. Existing
Host-eligible budgets retain restriction exclusions; a paused budget does not
become an expired native deadline. Ordinary idle sleep remains eligible time.
Every wait return rechecks work and time; wake reasons are hints, not exclusive
proof that a particular operation completed or expired.

## Serviced child idle waits

A serviced child's version-1 [execution descriptor](../../framework/module/module_execution.hpp)
may supply the trailing `wait` callback. Initial and dynamically requested
children use the same contract. Pumped callbacks and standard coordinators
cannot opt in. The Host native-event flag and borrowed source remain exclusive
to the pump. Rebuild all participants for the current descriptor and context
sizes, including children that leave `wait` null.

At creation, `SExecutionContext::engine_wake` supplies a wait-only Windows
manual-reset event or Linux nonblocking eventfd. The module may register it
through destruction. Only Morphic signals, acknowledges, drains and closes it.
Host establishes the target before dependency notices and retains it through
join, notification pins and the last batch return publisher. A worker without
the callback uses only its ordinary predicate.

The [driver](../../host/runtime/execution/module_preamble.cpp) acknowledges
the native wake before observing the epoch and checking durable work.
Producers always signal the opted-in target first and then advance and wake
the epoch, even during shutdown. A coalesced signal carries no count or source
identity. Publication transfers ownership even if waking fails. In particular
a batch response is consumed once and a failed capacity wake after a direct
read ends dispatch of that item before the handler can run.

Busy execution keeps servicing asynchronous work. At idle the same bound
thread may take one native step, limited by the earliest real deadline and a
provisional 250 ms fault guard. The limit is absolute awake nanoseconds. Check
remaining time before blocking. The callback cannot communicate, submit batch
work, report progress, acknowledge preparation or request stop. Cached handles
have the same restrictions.

- Return `resume` after one step, including device-local trouble. The next
  normal turn checks controls first. Discard captured work on stop or if its
  device has since been replaced, even when a descriptor number is reused.
- Return `engine_only` only for a side-effect-free decline. The driver rechecks
  work and the original epoch and recomputes the real deadline. An indefinite
  epoch wait is possible. The fault guard applies only to native blocking.
- Return `failed` for aggregate failure with the platform wait or clock
  diagnostic, or Linux wake poll events. Leave the diagnostic empty on other
  returns. Malformed results fail the execution.

The first native diagnostic survives until Host reporting. A signal failure
also wakes Host independently before the epoch wake. Native waiting ends on
failure or stopping. Ordinary cleanup can still wake the epoch, service replies
and retain Exiting until destruction. The guard bounds a cooperative wait when
the native signal itself fails. It cannot preempt a blocked callback.

The device-free `--module-preamble` fixture exercises the serviced driver and
reports elapsed nanoseconds per publication for one publisher, no sleeping
consumer and bursts of one or 64 wakes including acknowledgement. These
measurements do not establish device latency or scheduling guarantees.

## Aggregate wake and lifetime

Foundation's `foundation/platform/threading/` and `foundation/threading/` contain native wake,
wait and control primitives. Framework's worker context and shared resources
borrow the owner wake and Host execution view. `host/threading/CThreadPackage.*`
owns native execution and the shared-resource lifetime; publication of a terminal
worker state does not transfer or end that ownership.

One stable, non-owning endpoint accepts signals from all Host-relevant producers:
Host-bound POD/owner publication, initial thread readiness, termination/failure,
batch completion/quiescence, pumped-client notification, capacity returned to
Host output, and stop/debug shutdown requests. Direct data continues waking only
its participants. No payload or ownership travels in the wake itself.

Producers publish durable state before signalling. A coalesced pending word is
acknowledged once at the beginning of an owner cycle, before all durable checks.
Windows resets its event and Linux drains its eventfd before acknowledgement. Nothing clears
the wake between the final checks and parking. A concurrent publication therefore
either participates in the acquired checks or leaves a durable pending wake.
Delayed native signals and spurious returns are harmless hints. Publication and
signal outcomes remain separate: a failed wake never authorises retransmission.

Create the target before publishing endpoints. Keep it alive through every final
signal and successful native join, including debug and batch publishers. Failed
joins retain the complete runtime graph. Release interrupts a waiter but does not
prove publisher quiescence. Setup errors fail startup; runtime clock/wait/wake
errors enter controlled failure cleanup, never a silent indefinite wait. The
existing nonblocking cleanup path remains available when waiting has failed.

## Native integration and portability

Low-level wait words retain their engine-only role, including private futexes
on Linux. [COwnerWait](../../foundation/platform/threading/owner_wait.hpp)
accepts one typed source per call. An empty source selects only the aggregate
wake. A nonempty source needs a nonzero generation and a supported kind.
Windows combines an aggregate event with optional message-queue readiness.

Linux keeps one nonblocking, close-on-exec eventfd even when running headlessly.
Every publication updates the pending word. Only the first pending publication
writes the counter. One read drains it before acknowledgement. Release stays
set and signals independently. A saturated counter already has a wake pending.

`ppoll` watches this counter and optionally one borrowed readable descriptor
(including zero). Foundation never drains or closes the borrow. After interruption
it recomputes the timeout from the same awake deadline. At expiry it probes
without blocking and rechecks pending work and release. Pending engine work also
allows a nonblocking probe of the borrow. A source hangup, error or invalid
descriptor returns `source_failure` with the full poll flags, even with data
ready. This leaves the aggregate usable for cleanup. Aggregate and clock errors
take the Host wait failure path with the operation, domain and native code.
The first aggregate error is stored atomically. Its eight-byte diagnostic
requires eight-byte alignment for native compare-exchange with Clang on x86-64.

Windows subscribes to native readiness only while a viable Platform pump owns
native event servicing. Selected thread-queue activity must be consumed or given
an explicit disposition under that owner's invocation/lifetime protection; an
unread thread message must not cause permanent ready spinning. Window/input
semantics remain in Platform. The existing native maintenance timer and modal
maintenance rules remain in force.

The Windows backend uses a manual-reset event and `MWMO_INPUTAVAILABLE` with
`QS_ALLINPUT`, so already-observed input remains visible. Platform drains the
whole owning thread queue under its invocation/restriction protection, including
sent callbacks dispatched by `PeekMessage`. `WM_QUIT` latches the Host stop
request; other windowless thread messages are explicitly consumed and discarded.
Window messages retain normal translation and dispatch. Every removed record
counts against the bounded count/time slice. A live idle window does not claim
immediately runnable work, and failed native teardown cannot leave a stale
pending flag driving an unbounded loop.

The [X11 adapter](linux_host_wait_and_x11_window.md#x11-implementation)
renews a readable source from connection through retirement. Buffered events,
available replies and due timers can require dispatch with an idle socket.
When none of these apply, Platform probes the descriptor without blocking
before entering native restriction. Repeated empty restriction transitions
would notify observers and wake Host again. Foundation still owns the
combined blocking wait.

Android's `ALooper_pollOnce`/wake and an AppKit-compatible macOS main-loop driver may execute
native callbacks while waiting. The common contract permits this under explicit
callback authority and module lifetime protection. An ordinary Host turn cannot
run recursively; work observed in a nested/modal loop stays pending. Protecting
callback lifetime must not place normal sleeping inside a Host restriction.
Native callback execution is not preempted by a wait timeout. Neither future UI
backend is claimed implemented or validated by this increment.

## Validation requirements

Cover coalesced and concurrent publication around acknowledgement and parking,
delayed native signals, deadline preservation, cadence overruns, capacity wakes,
idle providers, stop/terminal publication, and target lifetime. Exercise Windows
native activity and modal maintenance and Linux operation without a native UI.
Measure idle wait behaviour separately from deterministic correctness tests.

## LP03 validation — 16 December 2026

The final version-1 build passed 42/42 CTests in each external Linux x86-64
tree with GCC 13 and Clang 18, Debug and Release. The [Foundation cases](../project/runtime_test_coverage.md#owner-wait)
cover the wake races and failures. [Preamble tests](../../tests/test_suites/ModulePreamble_test_cases.cpp)
check withdrawal inside callbacks, invalid and failed returns, renewal during
stop, stale identities and generations, fault delivery on a lifecycle event,
earliest deadlines and exclusion after destruction or refusal.

The [Host fixture](../../tests/host_pump/descriptor_execution.hpp) ran with
one and two effective background workers in each tree. Host parked through
idle intervals and detected one pipe hangup. The owner replaced fd 0 atomically,
then serviced 2,048 self messages and 255 one-byte reads in each run. At least
64 service slices made progress on both streams. The owner requested shutdown
with one byte still readable and closed the pipe on stop before unloading.
These counts describe the fixture. They establish bounded interleaving under
this workload without measuring general latency or CPU usage.

The [pump harness](../project/building_and_testing.md#acceptance-and-lifecycle-harnesses)
also checks duplicate ownership during an empty loan, rejection of earlier
layouts, malformed progress and failed renewal. The ordinary modal cases
exercise simulated restrictions. Visible Windows interaction requires a
separate desktop run. Linux XCB and buffered event dispatch belong to LP04.

## Initial validation — 6 November 2026

- Windows Debug x64 and Linux Debug builds pass. Ordinary suites pass on both;
  the timed-wait suite includes 304 assertions covering the aggregate wake,
  publication/parking interleavings, release, adapters and cadence arithmetic.
- Real-module Host pump acceptance passes all 45 cases with one and two workers
  on each platform, including rejection of unauthorised native-stop/readiness
  claims. Linux policy, reflection-failure and both Host acceptance groups pass.
- Windows native-window acceptance passes 391 assertions, including bounded
  queue-wide thread-message draining and durable `WM_QUIT` translation. Real-Host
  move, resize and menu/modal acceptance also passes. Portable window tests cover
  idle/backlogged registration, stopping and failed teardown.
- An isolated Windows activation-timeout fixture records 622 Host turns and
  618 wait calls over approximately five seconds. Sampling the Host thread for
  3.02 seconds records 15.625 ms CPU time (about 0.52% of one core). This is a
  local observation, not a timing or performance guarantee; the fixture's
  Executive thread has its own polling behaviour.
- The former delayed-reply fixture counted 10,000 pump calls. It now uses a
  finite awake-time delay, retaining the shutdown-cleanup check without assuming
  a busy Host loop. Only the initially failing pump groups were rerun on Linux.

Native Linux UI, Android/macOS native drivers, and other build configurations
are outside this validation increment. Failed-join retention and final-publisher
lifetime were also reviewed; existing Host maintenance tests remain in the
ordinary suites. Source/manifest whitespace and line-ending checks pass.
