Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

# Package lifetime and subscription test restoration

Implemented 30 Nov 2026 after the public-interface replacement review. This is
the second restoration following the [instrumentation removal](runtime_test_instrumentation_removal.md),
after the [COwnerWait tests](owner_wait_test_restoration.md). The original audit,
inventory and immutable pre-removal archive remain the historical baseline.

## Implementation

[ThreadPackage_test_cases.cpp](../../tests/test_suites/ThreadPackage_test_cases.cpp)
adds seven focused cases to the existing MorphicTests executable. The
[Python harness](../../tests/thread_package/run_tests.py) runs each in a fresh
process with a 20-second watchdog, requires both successful exit and the expected
test report, and saves logs and JSON results. Windows CI runs it in the existing
Debug/Release x64/x86 matrix. CMake registers `MorphicThreadPackage` for the
existing Linux compiler/configuration matrix. These cases are not duplicated in
the ordinary suite; no separate test-only project is introduced.

Production code, object layouts, shared build settings and both static libraries
are unchanged. The tests use public package, client-record and lifecycle-channel
operations. The subscription fixture reuses the existing unconditional
`SBoundModuleTestAccess::install` helper to supply a synthetic installed binding;
it does not load a module DLL. No new friendship, Host private-state access,
fault flag, instrumentation macro or optional library configuration is added.
Two exact policy allowances permit chrono/thread in this test translation unit.

## Coverage and limits

| Case | Observable requirement | Limit |
| --- | --- | --- |
| `preparation` | A real native worker's preparation callback rejects startup. Preparation becomes failed, the entry callback is never invoked, terminal state is Failed, and subscription pins and buffered data survive until explicit join/retirement/shutdown. Final allocation attribution is empty. | This is raw package preparation rejection, not the old bound-module provisioning rejection before module creation. |
| `terminal` | A callback publishes Exited while remaining inside its entry function. `execution_ended()` stays false; join-only and subscription retirement refuse. After the callback returns, join succeeds while preserving wait control, the subscription pin/view and queued data. | Terminal control state is deliberately published through `CThreadContext`; this is a component contract test, not Host graph orchestration. |
| `join-exit` | After entry return, native TLS cleanup remains held. Join-only must wait through that gate and retain the package's resources, pin/view and queued marker. | Tests the native join path without manufacturing a join error. |
| `retire-exit` | Subscription retirement must wait through the native exit gate before returning success; it clears the pin/view but preserves wait control and queued data until shutdown. | Does not observe the exact instant of unpinning inside the call. |
| `shutdown-exit` | With no subscription pin, shutdown must wait through the native exit gate, then release wait control and package storage. The allocator flags any deallocation while the gate is still held. | The allocator observes allocations routed through the test memory context, not native handle destruction. |
| `prepare-exit` | Failed preparation also publishes returned execution before TLS cleanup. Subscription retirement must still wait through the exit gate; the entry callback remains uncalled. | Does not replace injected OS/native-create or join-failure scenarios. |
| `subscription` | An installed native preamble receives its initial notification and explicitly signalled restricted/resumed revisions. Retirement refuses while active. A real admission-close/seal protocol completes; create/destroy run on the same worker, with one destroy callback, and joined/drained retirement clears the subscription and pin. | Drives `SClientRecord::signal_restriction` directly. It does not exercise CHost fan-out, a real module DLL, or the old quiet-observation assertion. |

The package tests buffer a POD marker before releasing preparation. The worker
never consumes that queue. Only after native join does the owner take consumer
ownership and read the marker, demonstrating that a join-only operation has not
discarded pending data. Shutdown with a live notification pin is rejected.
All seven cases check balanced test allocations and empty final attribution.

The subscription driver drains actual lifecycle messages and observes returned
execution before setting the public client-record drain-proof fields. Its empty
ingress has no connection or owned-message traffic. This is not a substitute for
the Host's full drain/progress algorithm or connection quiescence tests.

## Native exit gate and timing

A test-owned thread-local object's destructor holds the worker after
`CThreadPackage` publishes `execution_ended()`. An already-running controller
releases it after the owner announces an impending join, either on observed
return or after 250 ms. The controller publishes a release acknowledgement on
entry; the owner waits with an acquire load before creating the worker. Merely
constructing the controller first is insufficient: on Windows, its native
startup can otherwise be delayed until the worker holds TLS teardown, preventing
the controller from running to release that gate. The readiness wait has a
five-second progress bound and does not consume the 250 ms join-observation window.
The destructor performs only atomic operations and yielding; it does not log,
allocate or create threads.

The owner snapshots gate completion immediately after the operation, **before**
announcing return to the controller and before joining the controller. Cleanup
therefore cannot turn a failed observation into a pass. There is no assertion
that a correct join must take a minimum elapsed time. An allocation ledger also
records frees during the held exit gate; normal teardown must leave it clear.

The completion flag proves that the held TLS section completed, not that the
flag itself observes the last instruction of native teardown. Production native
join supplies the full lifetime guarantee. Scheduling can let the 250 ms gate
expire between the owner's announcement and the operation, so this is a
mutation-sensitive regression, not deterministic interception of join entry.
Five-second progress bounds and the subprocess watchdog can still fail under
extreme scheduling stalls. These limits are watchdogs, not latency guarantees.

Failed prerequisites that could leave a live worker referencing stack storage
exit the subprocess immediately rather than unwind unjoined state. Ordinary
assertion failures with a safe cleanup path continue through join and teardown.
Unsupported behavior, timeout and premature process exit are failures, not skips.

## Relationship to the removed tests

The inventory's original family names and counts remain unchanged:

- `failed_preparation_join`: partially replaced by `preparation`, `prepare-exit`
  and the retention checks. Bound-module provisioning rejection and injected
  owner-side join refusal remain untested by this replacement.
- `installed_subscription`: normal component subscription, restricted/resumed
  observations, orderly shutdown, thread affinity and retention are restored.
  CHost notification fan-out, the old quiet-window check and injected join
  refusal are not restored.
- `common_native_join_retention(false/true)`: POD/bulk connection cases remain
  deferred. Package retention does not establish connection endpoint, ring,
  backing ownership or terminal-fallback quiescence. Connection retirement can
  also use explicit per-side quiescence while execution is still live; it must
  not be described as universally requiring a native join.

No safe public owner-side operation was identified that deterministically forces
an OS join failure. Self-join would violate the package owner's usage contract.
That gap is recorded explicitly rather than reintroducing a private failure flag.

Subsequent work: [POD/bulk connection retention tests](connection_retention_test_restoration.md)
now cover component quiescence, admitted operations and native lifetime. The gaps
above describe this package-only restoration; the later audit records which
connection requirements were restored and which remain outstanding.

## Validation and local reference archive

Validation completed on 30 Nov 2026:

- All seven cases passed in Windows Debug/Release x64/Win32, with the existing
  shared Core/Basis Universal libraries. Those four Core library files were not
  rebuilt by this task.
- All seven cases passed through CTest in Linux GCC and Clang, Debug and Release.
  Each complete harness took approximately 1-1.5 seconds locally.
- The Windows x64 Debug ordinary suite reported `ALL TESTS PASSED`, with no
  residual service/memory-state diagnostic. Existing independent tests are
  unchanged; only the focused selector and help text were added to their runner.
- Isolated Windows x64 Debug and Linux GCC Debug executables replaced only the
  package object. Seven unmodified control cases passed on each platform.
  A native-join bypass was rejected in all four exit-gate cases, ten runs each
  per platform (40/40 rejections on each). Reporting join success before entry
  return failed `terminal`; discarding the buffered queue after join failed
  `preparation` and `terminal`. Every rejection was verified against its targeted
  assertion, not merely a nonzero process exit. No mutant replaced production
  source, ordinary executable, or shared library.
- Policy validation passed during builds; Visual Studio filter validation,
  tracked line endings, changed/new-file format checks and `git diff --check`
  passed. An unknown focused selector returned failure.

Windows Release linking still reports the pre-existing Basis Universal PDB
LNK4020 warnings. Isolated Windows probe links report LNK4075 because their
non-incremental link omits Edit and Continue; neither warning comes from the new
source. These are recorded in the logs, not reported as warning-free builds.
The Linux probe setup initially selected the Host compile-command entry instead
of the Tests entry. It was corrected to select and assert replacement of the
actual Tests object before the reported sensitivity runs; the archive retains
those corrected commands and their matching results.

### Readiness review fixes

The review identified missing controller-start acknowledgement and an invalid
Windows-1252 dash byte in this document. The test now waits for controller entry
before launching the worker, and the document is valid UTF-8. The native join
operation, completion snapshot, exit-gate release conditions and 250 ms window
are unchanged. No minimum join-duration assertion was added.

Validation after these fixes:

- All seven cases passed again in Windows Debug/Release x64/Win32 and Linux
  GCC/Clang Debug/Release. The ordinary suite result above is from the original
  implementation; that unaffected suite was not repeated for this test-only fix.
- Windows x64 Debug and Linux GCC Debug mutation probes each passed seven
  unmodified controls and rejected 40 skipped joins, one premature-success
  mutation and two discarded-storage cases at their targeted assertions.
- A Windows probe substituted only the test controller construction with a
  suspended native thread. An independently running helper resumed it after
  250 ms, forcing delayed native startup rather than merely delaying code inside
  an already-started thread. All four exit-gate cases passed with the handshake.
  Removing only the readiness wait made all four exceed the probe's four-second
  watchdog. Retaining the handshake and bypassing native join made all four fail
  the original completion assertion. The probe uses isolated source/object/executable
  copies and does not change the production controller or the CI watchdog.
- Policy/build checks, Visual Studio filters, line endings, changed/new-file
  UTF-8 decoding and archive/source/hash verification passed.

The local archive is
`not_for_redistribution/runtime-test-archive/2026-11-30-thread-package-restoration/`.
It contains the replacement source snapshot, audit, commands, mutation sources,
logs and a SHA-256 manifest. It supplements, and does not alter, the immutable
pre-removal archive or the earlier COwnerWait restoration archive.
`before-readiness-fix.zip` preserves the complete preceding restoration archive,
including its original source, evidence and manifest. Current snapshots and
evidence record the readiness fix and corrected document encoding separately.
