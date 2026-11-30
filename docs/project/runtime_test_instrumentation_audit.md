Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

# MV_HOST_RUNTIME_TESTS pre-removal audit

Audit date: 29 Nov 2026. Baseline source revision:
`845af6b824f01d28737a59bcd3877e358ce3b959`.

This records the pre-removal review and baseline. The subsequently authorised
removal is documented in the [implementation ledger](runtime_test_instrumentation_removal.md),
with a disposition for every case in the inventory and a verified local archive.
The findings and validation below describe the original baseline, not current
test coverage. The static libraries and replacement test design remain future work.

Subsequent work: the shared libraries have since been implemented. The
[public-interface COwnerWait restoration](owner_wait_test_restoration.md) records
the first replacement tests, their native-notification sensitivity checks and
the coverage still outstanding. The subsequent [package and subscription restoration](thread_package_test_restoration.md)
records preparation, native join/retention and normal subscription checks, with
explicit gaps for injected join refusal and connection coverage. The historical
findings below are unchanged.
The [connection retention restoration](connection_retention_test_restoration.md)
subsequently adds POD/bulk component lifetime checks, including native join
sensitivity, without restoring private access or injected join failure.

## Findings

The macro combines three different things: extra object storage, injected runtime
behaviour, and privileged access to otherwise unchanged objects. Removing only
its definitions will not produce a buildable test executable. Removing every
test file that uses it would discard substantial unrelated coverage.

The [case inventory](runtime_test_instrumentation_inventory.md) records 136 case
families in the eight directly affected test translation units: 12 use added
instrumentation, 72 depend on conditional private access, and 52 have no identified
dependency on this macro. These are source-level families, not assertion counts;
parameterised families contain multiple scenarios. Some instrumentation families
also contain independent subcases. The inventory now separately records each
row's disposition during the authorised removal.

`COwnerWait` is the Foundation obstacle to a single consistently built library:
the macro adds four pointers to its layout and changes its implementation. A
runtime switch or an accessor returning `unsupported` cannot correct a mismatch
between the layout compiled into a consumer and the layout compiled into a
library. The Host-only changes must also be consistent wherever those Host
classes are compiled. Merely removing the macro does not combine any builds.

The strongest reasons to preserve test *requirements* are native lifetime and
resource retention, final worker publication during failure, startup rollback,
and fatal shutdown without unsafe unwinding. The present implementations vary
in how convincingly they establish those requirements. In particular, the two
instrumented wait cases do not reject omission of native notification in the
isolated experiment recorded below.

## Baseline and evidence boundaries

The main checkout was clean before this audit using
`git status --short --ignore-submodules`. Existing binaries dated 24/25 Nov were
not treated as proof of the current source. A fresh x64 Debug solution build and
local test execution are recorded in the validation section below.

A subsequent full `git status --short` and `git submodule status`, with read
access to the submodule metadata, confirmed no source/dependency modifications
and all four submodules at their recorded gitlinks. Only the new inventory document
was untracked at that check. Gitlinks: SPIRV-Reflect
`f3e261fda74ca81b44d1941931c6b7b5fe236d0e`, SuiteUTF
`fc51720c5ec3f1c0fd2face660f5fc6919ae1288`, Basis Universal
`9bebe16726b3a61c8c213eeee3b7cffb462ef34e`, miniaudio
`9634bedb5b5a2ca38c1ee7108a9358a4e233f14d`.

Source references and line numbers in this audit refer to the baseline revision.
The immutable revision preserves the complete assertions, fixtures, parameters,
comments and registration paths, including those that may later be deleted:

```powershell
git show 845af6b824f01d28737a59bcd3877e358ce3b959:tests/test_suites/HostWait_test_cases.cpp
git show 845af6b824f01d28737a59bcd3877e358ce3b959:tests/test_suites/ModulePreamble_test_cases.cpp
```

Do not substitute aggregate pass counts for this inventory. `TTestContext`
counts assertions, has no library-capability report, and returns success whenever
its failed count is zero. A shortened suite can therefore pass after losing tests.
The module `RunTestsResult` protocol has unavailable/skipped statuses, but that is
not a report of the linked Foundation library's instrumentation configuration.

## Complete macro-controlled surface

The search scope was tracked engine/build/test source, excluding vendor sources
and generated build output. No direct macro use was found in Framework or Basis
Universal. Framework users can nevertheless embed/use Foundation's `COwnerWait`.
All source guards use `defined(MV_HOST_RUNTIME_TESTS)`: setting the macro to `0`
still enables these blocks.

| Location at baseline | Storage, access or action controlled by the macro |
| --- | --- |
| [owner_wait.hpp](../../foundation/platform/threading/owner_wait.hpp), 63, 73 | Friend `platform::threading::SOwnerWaitTestAccess`; `m_test_context`, `m_test_before_ack`, `m_test_before_signal`, `m_test_before_park`. Four pointers added to the object. |
| [owner_wait.cpp](../../foundation/platform/threading/owner_wait.cpp), 91, 118, 172 | Before native signal after setting pending; after native reset and before pending acknowledgement; before native park. Hooks are null by default. |
| [CThreadPackage.hpp](../../host/threading/CThreadPackage.hpp), 105 | Friends `threading::SThreadPackageTestAccess` and `threading::SDirectConnectionTestAccess`; booleans `m_test_fail_join`, `m_test_reject_create`. |
| [CThreadPackage.cpp](../../host/threading/CThreadPackage.cpp), 114, 164 | Refuse native thread creation; return false from join before attempting the normal join. These simulate failure at the package boundary, not an actual OS creation/join failure. |
| [host.hpp](../../host/runtime/host.hpp), 195 | Five friends listed below; reject-initial-scan boolean, clock-failure selector, opaque state pointer, after-worker-drain callback, after-worker-failure callback, before-client-start callback. These precede further members and affect layout. |
| [host.cpp](../../host/runtime/host.cpp), 165 | Suppress initial filesystem scan submission. |
| [host.cpp](../../host/runtime/host.cpp), 792, 822 | Callback after a worker queue drain and callback after worker-failure processing. |
| [host.cpp](../../host/runtime/host.cpp), 960, 975, 986, 1019 | Override results from fatal deadline read (mode 4), graceful deadline start (1), graceful deadline read (2), fatal deadline start (3). Modes 1/3 use native error 123; 2/4 use 456. |
| [host_endpoints.cpp](../../host/runtime/host_endpoints.cpp), 219 | Invoke callback before a prepared client package starts; fixtures use this to refuse creation. |
| [host_maintenance.hpp](../../host/runtime/host_maintenance.hpp), 58 | Friends `SHostRuntimeTestAccess`, `SHostMaintenanceTestAccess`; no added state here. |
| [module_service.hpp](../../host/module/module_service.hpp), 103 | Friends `SHostMaintenanceTestAccess`, `SModulePreambleTestAccess`; no added state here. |
| [direct_connections.hpp](../../host/runtime/execution/direct_connections.hpp), 50 | Friend `host::SDirectConnectionTestAccess`; no added state here. |
| `tests/support/direct_connection_fixture.hpp`, 14 (now archived) | Compile-time error unless the macro is defined. |
| [MorphicTests.vcxproj](../../visual_studio/MorphicTests.vcxproj), 73, 80, 87, 91, 434 | Definitions in Debug, Development, Release, Win32 and final compile settings. Release tests are also instrumented. |
| [CMakeLists.txt](../../CMakeLists.txt), 142 | Private compile definition on MorphicTests. |

The five CHost friends are `SHostRuntimeTestAccess`, `SHostMaintenanceTestAccess`,
`SModulePreambleTestAccess`, `SPlatformHostTestAccess`, and `SReportHostTestAccess`,
all in namespace `host`. Together with the other declarations, there are nine
distinct namespace-qualified conditional accessor types. Friendship itself adds
no object storage, although conditionally changing class definitions still needs
consistent compilation.

### Fixture dependency chain

- `SOwnerWaitTestAccess` writes the four hook pointers and directly injects the
  existing `m_failure` atomic. Removing extra fields alone leaves that latter
  dependency on the conditional friend.
- `SThreadPackageTestAccess` supplies failure flags, preparation-state changes,
  and observations of retained/rolled-back package resources.
- `threading::SDirectConnectionTestAccess` exposes package resources, fabricates
  running/exited state for controlled workers, supplies create/join refusal and
  marks preparation. Some cases execute production queues synchronously without
  creating a native thread; they do not establish native affinity or scheduling.
- `host::SDirectConnectionTestAccess` finds private connection records, accesses
  endpoint descriptors, counts requests, observes bulk capacity/notifications,
  and expires a connection budget.
- `module_preamble_fixture.hpp` includes the direct-connection fixture and defines
  `SModulePreambleTestAccess`: installs/drives/clears Host graphs, controls module
  replacement and retirement, observes private services, starts/progresses
  workers/batches, and uses the before-client-start hook for refusal. Its separate
  `SBoundModuleTestAccess` and DLL allocator are not themselves governed by this
  macro and are also used by independent cases.
- SchemaService's `SFixture` and `SProcessFixture`, ModulePreamble's common
  bulk/multi-connection fixtures and executive startup harness, and the provider
  execution runner inherit these dependencies. Searching only for the macro in
  test bodies misses them.

The inventory also records callers in Audio, TextureBatch, ErasedOwner,
BundleRequests, TimedWait and HostPump. Deleting an affected source file requires
addressing those registrations and preserving its independent helpers/cases.

## Coverage carried by conditional private access

These groups need an explicit disposition even if the immediate goal is only
to remove added test storage and calls. Their dependency often comes from setup
or inspection rather than from the property being tested.

| Group | Coverage that would be lost by wholesale removal |
| --- | --- |
| HostRuntime notification retention | Actual worker shutdown with notification ownership/pins retained until their obligations settle. |
| HostMaintenance | Startup and self-change requests; child readiness/creation outcomes; requested host stop; ordered shutdown; FIFO and lane/frontier handling; terminal batch retention; bounded/reentrant maintenance; deferred retirement and capture pressure. |
| Common connection fixtures | Bulk/POD configuration, allocation and exchange; activation/timeouts/partial installation; consent, limits, conflicts and correlation reuse; pressure/cancellation; authenticated endpoint selection; close-during-signal, deferred quiescence and address replacement. Controlled interleavings do not alone establish native concurrency. |
| Host/preamble integration | Retained ingress/output, fallback/frontiers, provider borrow destruction gates, child execution, real DLL execution, failure shutdown, destroy refusal, replacement-result retention, operation-owned results and reports. |
| Audio/Rendering/Executive integration | Preamble service/protocol interactions, execution lifetime, startup acknowledgements and test-result routing. These helpers are called from other suites, not just HostPump. |
| PlatformWindow / PlatformReport | Host shutdown scope; report handoff at three phases and capture stop/pressure/departure boundaries. The other platform cases are independent neighbours. |
| SchemaService | Schema processing/rejection, transport ownership and pins, drain/failure/departure, pressure/deadlines/full output, worker publication poisoning and vanished recipients. Its synthetic worker has no native thread; the separate shared-budget algorithm test does not need this setup. |
| Provider execution | Real provider DLL participation, borrow/notification/credit cancellation and refusals, retirement and ownership accounting across 16 scenarios. |

These are plausible component or integration requirements to reintroduce. Private
layout inspection is an implementation choice, not the requirement itself. For
the current controlled fixtures, assertions about private counters/state are
useful evidence about the driven transition but are weaker than an independent
consumer observing the complete production path.

## Assessment of the injected cases

| Case family | What the current assertions establish | Limitation and requirement worth preserving |
| --- | --- | --- |
| `publication_boundaries` | Coalescing/acknowledgement, pending activity at expiry, publication/release at the hook before park, persistent released state. | Publication at acknowledgement is synchronous on the owner thread; observing 42 does not independently demonstrate inter-thread acquire semantics. No prompt-wakeup bound. Preserve state transitions and a real wakeup regression separately. |
| `delayed_signal` | A held producer can finish after acknowledgement; later acknowledgement clears pending; injected stored failure propagates to begin/signal/wait. | Accepts either activity or timeout; the entered flag supplies its own release/acquire synchronisation. It does not isolate the owner's memory ordering or prove prompt native wake. |
| `rejected_scan` | Failed initial submission leaves no scan in flight; workers exist and can be shut down; final phase/count are clean. | A boolean bypasses posting. It checks Host rollback, not the transport's real failure mechanism. Keep rollback as a behavioural requirement. |
| `final_worker_publication` | Two real workers; one fails, the other publishes after Host observed empty queues; final scan failure is retained before cancellation; resources/replies settle. | Heavy private setup. The after-failure callback also drives output retry for a synthetic recipient outside the module registry. It is partly a driver, not a passive observation of end-to-end delivery. Preserve the ordering invariant and make that distinction explicit in a replacement. |
| `clock_failures` | Graceful clock start/read failure marks failure/reporting and retains an incomplete phase; diagnostics contain codes 123/456. | No live workers in these two cases; substring checks do not count exactly one diagnostic despite the comment. Preserve failure policy, but do not claim actual live-resource retention or exactly-once logging from these assertions. |
| `fatal_probe` | Subprocess modes 3/4 inject fatal clock failure; mode 0 uses the real deadline. A real worker remains live. The harness checks fatal exit, armed/live markers, no unwind marker, and timing. | Isolated abnormal processes are necessary. This checks one destructor marker, not every possible cleanup; no ordinary-suite or current CI registration for this harness was found. |
| `startup_rollback` | Already-installed notification and refused creation both roll back package setup. | Only the second branch needs the injected refusal. The first and explicit cleanup observations can be preserved independently. |
| `failed_preparation_join` | Real native preparation failure produces no created child; refused join prevents retirement and retains package state; permitting join allows cleanup. | Join refusal is injected, not an actual OS join error. Strong resource-lifetime requirement; keep the negative assertion before allowing cleanup. |
| `installed_subscription` | Real native subscriber receives restriction changes, stops repeated quiet observations, resumes, and retains subscription/resources until a successful join; create/destroy thread identities match. | Only the final join-refusal portion needs the added failure field. Do not lose normal subscription and affinity coverage with that portion. |
| `common_native_join_retention` | POD and bulk variants keep connection storage/notification ownership until native execution is joined; permitting the join enables retirement. | Distinguishes execution-ended from joined. Replacing it with a purely synchronous model would lose a material native-lifetime check. |
| `setup_allocation_rollback` | Allocation-failure sweeps reclaim partial client/child setup; the second sweep reaches deliberate native-create refusal, checks one failed result and no child execution. | First sweep is independent of the Host injection. Preserve allocation cleanup and single-result assertions; do not recreate broad private access simply to retain the current setup. |
| Provider `mixed-refused` | The real Provider DLL's mixed scenario receives a controlled child-creation refusal while its Host graph is driven by the fixture. | One of 16 named provider scenarios; all use Host private access, but only mixed-refused uses this macro's added refusal fields. Other refusal scenarios use allocation/communication mechanisms. |

### Wait-test sensitivity experiment

An isolated Windows x64 probe on 28 Nov extracted the assertion bodies of
`publication_boundaries` and `delayed_signal` unchanged and linked the current
`owner_wait.cpp` and `wait_word.cpp`. Includes and the driver were reduced to those
needed by the two cases. Toolchain: MSVC 14.44.35207, C++17,
`MV_HOST_RUNTIME_TESTS=1`, Windows SDK 10.0.26100.0.

| Probe | Observed result |
| --- | --- |
| Original implementation | 33 passed, 0 failed; reported elapsed 0 ms. |
| Scratch mutation replacing `return (previous & k_pending) || wake_native();` with `return true;` | 33 passed, 0 failed; reported elapsed 1012 ms. |

The mutation omits native notification from signal; it leaves pending state
publication intact. The deadline allows a later pending-state recheck to report
activity. This is evidence that these two cases do not reject that defect on the
tested backend. It is not evidence that the whole suite passes the mutation, that
all backends behave identically, or that the primitive is incorrect. Repository
sources were not mutated. Local probe sources/binaries and `results.txt` remain
under `build/reviews/runtime-instrumentation/`; that ignored directory is not a
durable archive, so the transformation and observed results are recorded here.

### Clock-backend correction

The shutdown deadline uses `CWaitDeadline`'s awake clock. On Windows its backend
resolves `QueryUnbiasedInterruptTimePrecise` from KernelBase/Kernel32 and returns
`unsupported` if the export is absent. That native function returns no failure
status. Linux/Android use `clock_gettime(CLOCK_MONOTONIC)` and can report native
failure. See [wait_word.cpp](../../foundation/platform/threading/wait_word.cpp),
64-108. The earlier discussion in terms of QueryPerformanceCounter was incorrect.
The synthetic native errors test Host policy, not reproduction of the Windows
clock API's actual failure mode.

## Test placement and future library consistency

Foundation wait state/deadline tests and many bounded queue, storage, facade,
schema-processing and protocol state-machine tests can be candidates for a small
standalone executable. `process_shared_budget` is a concrete independent case
currently grouped with Host schema-service fixtures. Controlled connection and
schema-service scenarios could also become component tests with a suitable setup
interface; moving the existing friend-dependent source into a new executable
alone does not remove that dependency.

Native joins, real worker publication, module load/context/allocator lifetime,
Host shutdown, and fail-fast subprocesses still need native/component integration
coverage. Preserve both deterministic state-machine tests and the native lifetime
assertions where each establishes a different property.

For any later replacement interface, decide these separately:

1. **Binary consistency:** one class definition and compiled implementation per
   intended library configuration across all its consumers, including tests.
2. **Capability:** which controllable scenarios the compiled implementation
   supports. An explicit `unsupported` result can be appropriate; it must not be
   silently counted as a successful test or hide required CI coverage.
3. **Activation:** how a supported hook is scoped, installed, reset and prevented
   from leaking across tests/threads. Turning activation off does not remove its
   storage, code or callable capability.

A narrow operation such as requesting a particular simulated outcome is less
coupled than arbitrary member writes or knowledge of offsets. It still requires
an architectural decision about storage and calls in the single library. This
audit does not prescribe leaving a general-purpose production fault injector.
Host-private test control should not require moving Host responsibilities into
Foundation/Framework. The current module binding identity/version checks do not
advertise this instrumentation configuration.

## Security and scope boundaries

The audited Host hooks are private native in-process mechanisms. Their setters
were found in the test accessors; no environment variable, network endpoint or
module message that installs these Host hooks was identified. This is a source
reachability observation, not a security certification. C++ friendship is not a
security boundary, and null-by-default callbacks are still compiled capability.
The failure controls can suppress work, delay/retain resources or force process
termination when deliberately activated in the test executable.

Removing this macro is not removal of all test infrastructure. In particular:

- `MV_INPUT_ACCEPTANCE`, its synthetic adapters/traces and fixture service
  registration are separate. Keep acceptance-only artifacts and production
  packaging decisions distinct; they are not silently covered by this removal.
- Runtime module test requests/results in Audio/Rendering are separate service
  behaviours. Their removal or security assessment would be another scope.
- Unconditional friends such as `SBoundModuleTestAccess`, other platform/execution
  test accessors and allocation-failure helpers remain outside this macro's scope.
- Lifecycle, Pump, Input and Schema fixture DLLs do not disappear merely because
  this macro is removed from MorphicTests. Their build duplication still needs
  the agreed library/build consolidation.

## Removal and restoration ledger requirements

Before a later removal is accepted, reconcile its diff against both this surface
table and the case inventory. Record each case/subcase as retained, moved,
temporarily removed, deliberately retired, or replaced, with its registration
and replacement location. Do not mark a replacement equivalent solely because
its pass count matches the baseline.

For each restored requirement, record the observable failure it must catch and
validate sensitivity to a representative defect where practical. Priorities are:
prompt real wakeup without relying on deadline expiry; publication/ack ordering;
no native-resource retirement before successful join; final publication before
failure cancellation; clean startup rollback; and fatal termination without
unwinding live execution. Timing allowances must distinguish the required
behaviour while tolerating supported CI scheduling.

Keep this baseline revision available through normal repository history. The
baseline remains executable reference material; it need not remain a second
production library configuration. No branch, tag, commit or worktree was created
by this audit.

## Pre-removal validation record

Validation ran on 29 Nov against the unchanged baseline sources. Local logs are
under `build/reviews/runtime-pre-removal/`. The durable
[baseline excerpts and SHA-256 manifest](runtime_test_instrumentation_baseline.txt)
record the ordinary suite reports, focused reports, fatal output, console/build
log hashes and executable/DLL identities. Original logs and binaries under
`build/` are local ignored artifacts and may be cleaned or overwritten.

| Validation | Observed result |
| --- | --- |
| `tools/invoke_sandbox_build.ps1 -Configuration Debug -Platform x64` | Exit 0. MSBuild 18.11.1.51303, v143 / MSVC 14.44.35207, Windows SDK 10.0.26100.0. Vendor Basis source emitted C4828 encoding warnings. |
| `MorphicTests.exe -t1` | Exit 0, `ALL TESTS PASSED`; all reported suites had zero failures. Relevant reports: TimedWait 344, HostPump 112026, Audio 3244, BundleRequests 3145, TextureBatch 2070, ErasedOwner 1217 passed assertions. |
| `--provider-execution` | 23918 passed, 0 failed; exit 0. |
| `--provider-refusals` | 167 passed, 0 failed; exit 0. |
| `--provider-retirement` | 109 passed, 0 failed; exit 0. |
| `--provider-notification` | 4260 passed, 0 failed; exit 0. |
| `--platform-execution` | 175 passed, 0 failed; exit 0. |
| `--pump-executive` | 177 passed, 0 failed; exit 0. |
| `tests/host_pump/check_fatal_shutdown.py` | Harness exit 0: start-clock 0.110 s, read-clock 0.080 s, real deadline 10.084 s. Each child had the expected fatal exit and markers. |
| Audit integrity | All 136 inventory entries checked against source function/line positions; local document links checked. Prior wait-probe assertion bodies and the exact single mutation checked against this revision. |

Assertion totals can depend on driven turns and timing; they are observations,
not expected constants for future tests. No failures were patched or tests
disabled during this audit.

The solution build refreshed MorphicTests and its normal engine modules. The
separate Lifecycle, Pump and Input fixture DLLs were reused from the existing
25 Nov outputs; they were not rebuilt by the solution. Their hashes are recorded
so that this limitation is visible. This is a local Windows x64 Debug execution
baseline, not proof of a fresh complete fixture build or of x86, Release, Linux,
the full acceptance harnesses, t2/t3, or current GitHub CI results. Those matrices
were not run for this documentation task.

Commands used for execution (with per-process logs and output directories):

```powershell
.\build\bin\x64\Debug\MorphicTests.exe -t1 --log-tag=pre-removal-audit `
    --output-directory=build/reviews/runtime-pre-removal/tests

$cases = @('provider-execution', 'provider-refusals', 'provider-retirement',
    'provider-notification', 'platform-execution', 'pump-executive')
foreach ($case in $cases) {
    & .\build\bin\x64\Debug\MorphicTests.exe -t1 "--$case" `
        "--log-tag=audit-$case" "--output-directory=build/reviews/runtime-pre-removal/$case"
    if ($LASTEXITCODE -ne 0) { throw "Failed: $case" }
}

python -B tests/host_pump/check_fatal_shutdown.py `
    --tests build/bin/x64/Debug/MorphicTests.exe
```

The local invocation used the installed Python 3.14 executable explicitly because
the WindowsApps command alias was unavailable inside the sandbox. The fatal
harness writes its child logs using its own endpoint-fatal tags. The six focused
groups and the ordinary suite have separate output directories.

## Subsequent preamble lifecycle restoration

The [deferred-quiescence and stale-control restoration](lifecycle_retention_test_restoration.md)
adds real-preamble pressure and exact-token checks for POD and bulk without
restoring conditional library instrumentation. Historical removal counts remain unchanged.
