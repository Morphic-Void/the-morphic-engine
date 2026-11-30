Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

# COwnerWait public-interface test restoration

Implemented 29 Nov 2026, following review of the replacement design. This is the
first restoration following the [runtime instrumentation removal](runtime_test_instrumentation_removal.md).
The archived pre-removal audit, case inventory and source archive preserve the
baseline. The [current audit](runtime_test_instrumentation_audit.md) tracks remaining coverage.

## Implementation and ownership

- [HostWait_test_cases.cpp](../../tests/test_suites/HostWait_test_cases.cpp)
  expands `publication_boundaries`; existing adapters, cadence and native-queue
  tests remain. These run through TimedWait in the ordinary suite and through
  `--timed-wait`.
- [OwnerWait_native_test_cases.cpp](../../tests/test_suites/OwnerWait_native_test_cases.cpp)
  provides focused native cases in the existing MorphicTests executable. It
  links the same MorphicCore configuration as all other engine consumers.
- [run_tests.py](../../tests/owner_wait/run_tests.py) runs each native case in a
  fresh process, with a 20-second timeout. It requires successful exit and the
  expected suite report, preserves console logs and writes `results.json`.
  A timeout or unsupported required capability is failure, never a successful skip.
- Windows CI runs the harness in Debug/Release x64/x86. CMake registers
  `MorphicOwnerWaitNative` for the existing Linux GCC/Clang Debug/Release matrix.
  Native cases are not duplicated in the ordinary suite.

Production COwnerWait, its class layout, native backends and shared build settings
are unchanged. There are no new production hooks, friends, fault controls or
capability queries. The two exact policy include allowances permit chrono/thread
only in the new native test file. No removed test is restored by raw private-state
access, and no separate unit-test project is introduced.

## Restored and expanded coverage

| Requirement | Current check | Boundary of the claim |
| --- | --- | --- |
| Initialization and invalid use | Invalid endpoint/signal/error/begin/wait before initialization, harmless pre-initialization release, successful initialization, rejected duplicate initialization, invalid deadline. | Uses public results; does not simulate OS allocation failure. |
| Coalescing and acknowledgement | Multiple signals leave activity pending; repeated waits do not acknowledge it; begin-cycle clears it; subsequent signals produce activity. | Does not count native notifications. |
| Expiry and persistent release | Pending activity wins over an immediate deadline; idle state times out; release wins over pending activity and survives acknowledgement, further signals and repeated release. | Ordered observations, not deterministic injection into the last timeout check. Release does not permit destruction while producers remain active. |
| Prompt native signal | Four attempts publish durable work and signal an owner given an opportunity to park. Observation must be within two seconds after the notification call returns, with at least one second left on the ten-second wait deadline. Observation before the return timestamp has zero post-return delay. | Readiness and a 25 ms delay are not proof of native parking. This is a bounded post-return observation check, not a measurement of native-call duration or an isolated kernel wakeup latency. |
| Prompt native release | Four attempts release an owner given an opportunity to park; same response/deadline separation, requiring `released`. | Same scheduling limitation as signal. |
| Repeated publication/drain cycles | Two producers publish 256 unique immutable values each, signal every publication, and await draining after each eight-value burst. Owner acknowledges before checking work and consumes each value in order. Producers and owner share a ten-second completion budget. | The completion bound is a watchdog, not a two-second throughput requirement. The durable storage uses its own release/acquire publication. This tests the owner/drain/wait protocol, not isolated COwnerWait memory ordering. |
| Windows native integration | Cross-thread message posting produces native activity and the expected message payload; engine signals also wake message-enabled waits. | Thread messages only; no visible-window/modal acceptance claim. Existing prequeued-message checks remain. |

The native tests treat activity as a hint, recheck durable work, and preserve one
overall wait deadline. Completion timestamps are captured before joining. All
producers are joined before owner destruction, including on assertion failures.
Each wake attempt must pass; the loop stops on failure rather than retrying until
success. Publication backpressure guarantees repeated cycles, not merely one
drain after all producers have finished. The subprocess watchdog bounds failures
even if a defective wait never returns.

Notification entry and return timestamps are recorded by the producer and read
only after joining; the owner's observation timestamp and remaining deadline are
captured before joining. Publisher work or descheduling before notification, and
descheduling before recording its return, are not charged to post-return response.
An observation during the call is valid. The independent one-second deadline
reserve rejects observations at or near native timeout even if the notifier's
return timestamp is later than the observation. Merely requiring a nonzero
remaining budget was insufficient: a review probe observed a native timeout
return with roughly 146 microseconds still on the engine clock.

Readiness has a separate five-second bound. These are finite, scheduling-dependent
regressions: extreme scheduling stalls can still exhaust readiness, completion or
subprocess budgets. Passing does not prove a particular native parking interleaving
or constrain time spent inside the notification call.

## Relationship to the removed tests and remaining gaps

The original `publication_boundaries` family has expanded public contract checks
and new native wake/release regressions. Its injected publication between native
reset and acknowledgement, and between the last check and native parking, are
**not** deterministically restored.

The original `delayed_signal` family remains archived. Concurrent publication
now exercises the public protocol, but it does not deliberately hold a producer
between its atomic publication and native wake. The old callback handshake and
private `m_failure` write are not restored.

Outstanding coverage is therefore:

1. Deterministic reset/acknowledgement/park and delayed-native-notification
   interleavings, including their backend-specific late-wake behavior.
2. Deterministic event creation/reset/signal/wait failure and stored-error
   propagation through `error`, `begin_cycle`, `signal` and `wait`.
3. Isolated evidence for the primitive's own acquire/release ordering. Successful
   queue/predicate publication and x86 execution do not prove this independently.
4. Deterministic publication at the final timeout decision. Ordered expiry checks
   and scheduling-dependent races must not be described as that proof.

These gaps do not require alternate Core layouts. If later justified, a separately
reviewed internal algorithm/native-operation separation could support controlled
tests without runtime fault switches; it is not part of this implementation.

## Sensitivity method

Validation uses the exact new native-test translation unit and a minimal main in
local probe executables. The normal probes link the production MorphicCore
archive. Two isolated copies of `owner_wait.cpp` replace only:

```cpp
// signal(): keep pending-state publication and failure checks, omit notification.
return (previous & k_pending) || wake_native();
// becomes:
return true;

// release(): keep released-state publication, omit the following notification.
(void)wake_native();
```

Each mutant is supplied as an explicit object ahead of the unchanged Core archive;
the archive supplies the normal deadline/wait-word implementation. The ordinary
repository source and shipping artifacts are never mutated. The signal test must
reject absent signal notification; the release test must reject absent release
notification. The Windows message-enabled signal case is checked as well.

This is stronger than the archived tests, which passed the missing-signal mutation
after approximately one second. It remains empirical sensitivity on the recorded
platforms, not proof that every possible scheduler execution detects the mutation.

## Initial restoration validation

The results in this section are local, on 29 Nov 2026, before the subsequent timing
review corrections described below. The public contract tests and production
implementation were not changed by those corrections.
The checkout baseline is `8408ad4dc1e15d60456d453efe9797516d77c103` plus this
uncommitted change. No remote GitHub CI run is claimed.

| Validation | Result |
| --- | --- |
| Windows Debug/Release, x64/Win32 | MorphicTests builds and all five native subprocess groups passed in all four configurations. Each signal/release/message group executes four attempts; publication uses both producers and repeated burst drains. |
| Windows timed-wait/public checks | All four configurations passed: 339 assertions, zero failures. |
| Windows ordinary integration | Full x64 Debug solution build and ordinary `-t1` passed. Other ordinary suites were not repeated because production code and their test bodies are unchanged. |
| Linux GCC 13.3, x64 Debug/Release under WSL Ubuntu | MorphicTests builds, `MorphicOwnerWaitNative` CTest and `--timed-wait` passed. TimedWait reports 338 assertions, zero failures. |
| Windows MSVC v143 / 14.44.35207 probes | Normal probe passed all five groups. Missing signal failed both `signal` and `signal-messages`; missing release failed `release`. Each mutant exited 1 with the response-limit assertion failing. |
| Linux GCC 13.3 and Clang 18.1.3 probes | Normal probes passed signal, release and publication. Both missing-notification mutants exited 1 for each compiler, with the response-limit assertion failing. Clang compiled the test and replacement owner-wait objects; the unchanged Core archive was the GCC Debug build. This is not a full Clang engine build. |
| Repository checks | Policy: zero errors/warnings, one existing suppressed negative-test diagnostic. Visual Studio filters: 15 pairs passed. Source extraction: all 11 tests passed. Line endings and `git diff --check` passed. |

Final Windows mutation processes took approximately 10.01–10.04 seconds each;
Linux mutant response observations were approximately 9.975 seconds after
publication. Normal native groups completed in approximately 0.01–0.16 seconds
per process, including four 25 ms parking opportunities where applicable. These
are observations, not required CI timings. No mutation passed by waiting for
deadline expiry, and no process watchdog was needed for these mutations.

Windows Release links emitted LNK4020 warnings about type records in the existing
BasisUniversal PDBs. Builds and tests succeeded; vendor debug-symbol repair is
outside this change. Isolated MSVC probe links also emitted LNK4075 for the Debug
archive's edit-and-continue metadata versus the probe's linker optimization.

Initial working logs, probe sources and scripts are under `build/reviews/owner-wait/`.
The review reproductions are under `build/reviews/owner-wait-review/`, and the
corrected validation is under `build/reviews/owner-wait-timing-fix/`.
Durable reference evidence is separately preserved at:

```text
not_for_redistribution/runtime-test-archive/2026-11-29-owner-wait-restoration/
    evidence.zip
    manifest.json
    README.txt
    before-timing-fix-evidence.zip
    before-timing-fix-manifest.json
```

The current archive contains the final changed sources/docs/build metadata, unchanged
production wait sources, exact mutated sources, build/run scripts, validation
logs/results and the tracked patch. Its manifest records member hashes and
normal/probe binary and Core archive hashes; ZIP members were read back and
verified. Binaries are identified by hash rather than copied. This is an ignored
local reference archive, not a maintained alternative build. The first restoration
archive and manifest are retained under the `before-timing-fix` names. The original
pre-removal archive is untouched.

No Android/macOS execution, full Clang engine matrix, additional native Host
acceptance matrix, or deterministic internal fault injection was performed.

## Timing review corrections

The review identified two false failures in the first implementation:

1. Adding 80 ms of legitimate producer work between bursts failed the publication
   case after about two seconds, despite correct notifications.
2. Pausing the publisher for 2.2 seconds between publishing work and issuing its
   signal failed the response check, even though notification-to-observation took
   only 16 microseconds in the measured reproduction.

The implementation now separates the ten-second publication completion budget
from the two-second post-notification-return response bound. It also records the
notification-call interval, permits observation before the return timestamp, and
requires one second of remaining native-deadline headroom. It does not reset the
deadline or retry a failed attempt until success. No production code changed.

The validation probes use exact copies of the corrected test source, modifying
only test scheduling where specified. They link the unchanged production Core
archive, with explicit replacement owner-wait objects only for the missing-wake
mutants. The delay controls are local validation artifacts, not extra slow CI
cases or production fault-injection capabilities.

The deadline-reserve control compresses the wait to 200 ms and the reserve to
50 ms, pauses 100 ms before release and 150 ms before recording its return.
The normal backend must pass. A missing release notification must fail the
remaining-budget assertion even though its post-return delay is zero. This
specifically guards against concealing deadline-driven completion when the
notifier's recorded return follows the owner's observation.

### Corrected validation, 29 Nov 2026

| Check | Result |
| --- | --- |
| Windows Debug/Release x64/Win32 | All four MorphicTests builds and all five native subprocess groups passed. |
| Linux GCC 13.3 x64 Debug/Release | Both MorphicTests builds and `MorphicOwnerWaitNative` CTest passed. |
| Slow producer control | 80 ms between each eight-value burst passed with MSVC, GCC and Clang, taking approximately 2.57–2.61 seconds. |
| Delayed notification control | A 2.2-second pause after publishing work but before calling signal passed all four attempts with all three compilers. Each group took approximately 8.91–8.94 seconds; the delay was not charged to post-return response. |
| Delayed return-timestamp control | A 2.2-second pause after signal but before recording its return passed all four attempts with all three compilers. Observation during that interval correctly produced zero post-return delay. |
| Missing-notification sensitivity | Signal and release mutants failed with all three compilers. Windows message-enabled signal also failed. Each process exited 1, with the response-limit assertion rejecting approximately ten-second completion. |
| Deadline-reserve control | Normal compressed-deadline release passed all four attempts with all three compilers. The corresponding missing-release mutant failed its first attempt on the remaining-budget assertion despite zero post-return delay. |
| Structural checks | Policy checks passed in the builds; line endings, audit links, current-source/archive parity and `git diff --check` passed. |

There were 33 isolated probe invocations, all with their expected outcome: 23
normal/delay controls passed and ten mutation invocations failed as required.
The Linux Clang probes still use the unchanged GCC-built Core archive for the
deadline/backend implementation; this is not a full Clang engine matrix.

This validation reran the affected native cases. The unchanged ordinary and
public TimedWait suites were not repeated. Production Core remained unchanged;
the previous Release PDB and isolated Debug probe linker warnings remain as
recorded above. No remote CI result is claimed.
