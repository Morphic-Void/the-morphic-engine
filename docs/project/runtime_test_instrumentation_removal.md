Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

# Runtime instrumentation removal ledger

Implemented 29 Nov 2026 following explicit authorisation to remove
`MV_HOST_RUNTIME_TESTS`, its code/data and dependent tests, preserve independent
tests, and keep a local archive. Baseline revision:
`845af6b824f01d28737a59bcd3877e358ce3b959`.

This ledger records the original removal stage. Its removal counts and validation
results are historical, not claims about present coverage. Subsequent replacements
preserve the single Core library configuration and are recorded separately.

The [current coverage reference](runtime_test_coverage.md) consolidates completed
owner-wait, package/subscription, connection, preamble, ordered-shutdown and schema
work. Superseded implementation plans and restoration reports are retired from
maintained documentation and preserved in the local audit-consolidation archive.

The [current audit](runtime_test_instrumentation_audit.md) is the remaining-work
list. The inventory's current-disposition column links replacements to the
original families without changing their historical classifications or counts.

## Disposition of every audited case

The [136-family inventory](runtime_test_instrumentation_inventory.md) now has a
disposition for every row, retaining the original names, source lines, dependency
classification and parameter notes. Of the 84 dependent families, 81 were removed
in full and three retain separable public checks. All 52 independent families
remain. Their assertion bodies were compared with the archived originals,
ignoring comments and whitespace, and were unchanged. Runner composition changed
where it previously called removed cases.

The three partial removals are:

| Original family | Removed | Preserved |
| --- | --- | --- |
| HostWait `publication_boundaries` | Callback publication between native reset and acknowledgement; callback publication/release immediately before native park; the callback harness and its opaque state. | Public initialisation, coalesced publication/acknowledgement, observed value, pending activity at expiry and persistent released state. Signal calls are now asserted directly. Release is requested through the public API; this does not retain the old pre-park interleaving claim. |
| HostMaintenance `startup_rollback` | Native-create refusal branch; private `rolled_back` observation for both branches; loop over the two fault modes. | The already-installed notification branch: configure the notification, install Host execution, and assert startup rejection. The name is retained, but this case no longer establishes the private cleanup postconditions. |
| ModulePreamble `setup_allocation_rollback` | The entire second allocation sweep, synthetic Host child setup, before-client-start refusal, child result/idle/affinity assertions and native-create endpoint checks. | First sweep through client/channel/ring/reply/preamble allocation failure, clean partial state, empty attribution and eventual success. |

`installed_subscription` and the provider scenarios are removed in full. Although
only portions use injected flags, their setup and observations depend on the
removed Host friendship. Preserving those portions would require a replacement
setup interface, which is outside this removal stage.

Additional dependent test code outside the eight inventoried translation units:

- Audio's `service_tests` wrapper and `SAudioServiceExecution` adapter were removed,
  including their final destroyed-count and create/destroy thread-identity
  assertions. The wrapper solely drove the removed `run_audio_preamble_service`.
  Other Audio cases remain.
- TextureBatch no longer calls `run_rendering_preamble_protocol`. Its batch,
  shader, allocation and other independent tests remain.
- ErasedOwner no longer calls `run_executive_preamble_protocol` or its associated
  post-call empty-attribution assertion. Its preceding independent submission
  failure test and attribution assertion remain.
- DirectConnections no longer delegates to the five removed common connection
  groups. `bulk_backing_ownership` and `bulk_concurrent_exchange` remain.
- `tests/host_pump/check_fatal_shutdown.py` was deleted, along with its three
  MorphicTests fatal entry points. This removes the abnormal-process exit,
  live-worker/unwind-marker and deadline timing checks; they are archived, not
  replaced by the ordinary suite.

The pre-removal archive preserves the original requirements and limitations.
The [current audit](runtime_test_instrumentation_audit.md) tracks remaining coverage.
Lower pass counts after removal are an intentional coverage reduction, not
evidence of equivalent replacement coverage.

## Production and configuration removals

Every block in the archived audit's macro-controlled surface was removed:

- `COwnerWait`: conditional friend, opaque context pointer, three callbacks and
  their three call sites. The normal native signal/reset/wait operations remain.
- `CThreadPackage`: both conditional friends, create-refusal and join-failure
  booleans, and the branches suppressing native creation/join.
- `CHost`: its five conditional friends, initial-scan refusal boolean,
  clock-failure selector, opaque state pointer, after-drain/after-failure/
  before-client-start callbacks and all associated branches/call sites. Initial
  scan submission and deadline handling now use their ordinary paths directly.
- `CHostMaintenance`, `CModuleService` and `CDirectConnections`: conditional
  friend declarations only; no other production behaviour was changed.
- Visual Studio: all five `MV_HOST_RUNTIME_TESTS` definitions removed.
  CMake: the MorphicTests compile definition removed.
- The mandatory-macro `direct_connection_fixture.hpp` and its project/filter
  entries were deleted. `module_preamble_fixture.hpp` retains independent
  binding/allocation support, with the Host-control accessor and its unused
  binding-identity setter removed.
- The HostWait-specific `chrono`/`thread` policy include exceptions were removed
  after their race harness was deleted. Other tests' permissions remain.

The resulting production implementation is the previous non-instrumented path.
No new compatibility branch, capability query or runtime enable switch was added.
There is no changed stored-data format or versioned module contract to reset;
the removed private test layouts are no longer a separate build configuration.

Unrelated runtime module tests, `MV_INPUT_ACCEPTANCE`, unconditional accessors,
fixture DLLs and their real Host acceptance harnesses remain. This removal does
not claim to remove all test facilities from production or to combine builds.

## Runners, CI and documentation

The following selectors and their runner definitions/declarations were removed:

```text
--audio-execution
--common-bulk
--common-establishment
--common-multi
--common-native-join
--common-pod
--destroy-refusal
--execution-failure
--host-fatal-deadline
--host-fatal-read-clock
--host-fatal-start-clock
--maintenance-pressure
--ordered-execution
--provider-execution
--provider-notification
--provider-refusals
--provider-retirement
--rendering-execution
```

Their help entries were removed where present. No empty replacement runner was
left returning success. The five common connection suite wrappers, ordered and
pressure maintenance wrappers, and cross-suite declarations/calls were removed.
HostRuntime still runs context-installation failure; HostMaintenance still runs
the public notification rejection; SchemaProcess/SchemaService still run the
shared-budget preservation case. Help text describes that narrower scope.

Windows CI's focused execution step now runs `platform-execution` and
`pump-executive`. The four private-Host provider groups were removed from CTest
as well. `platform-execution` now contains only the independent Windows
InputPlatform report-stop case, so its Linux CTest registration was also removed;
explicit non-Windows invocation returns failure with an unsupported message.
Linux retains `pump-executive` under the `execution-fixtures` label. The real Host
Provider acceptance tests and fixture builds remain.

Lifecycle service/executive focused runners retain their independent fixture
cases while dropping the private Host integration additions. Current build/test
instructions were updated. Older implementation/maintenance results are marked
as historical rather than rewritten as current coverage.

## Local archive

The original removal created an 861-file whole-source archive under
`not_for_redistribution/runtime-test-archive/2026-11-29-845af6b8/`. Its original
verification and removal totals below are historical.

After the SchemaPrepare restoration/review, completed and independent test
references were retired on 30 Nov 2026. The current archive contains:

```text
remaining-reference-source.zip
manifest.json
reference-retirement.json
pre-retirement-manifest.json
README.txt
additional-originals/policy/morphic_policy.cfg
case-dispositions.json
changed-files.json
post-removal-validation.json
post-removal-validation.txt
validation/
final-runtime_test_instrumentation_*.md
```

The original `pre-removal-source.zip` and duplicate `removal.patch` were deleted.
The [reference-retirement record](runtime_test_coverage.md#original-reference-retirement)
lists the completed families removed and the unresolved work retained. Current
per-member/artifact hashes and before/after provenance are in the manifests above.
All 74 unresolved/partial family bodies remain unchanged; retired spans in mixed
files preserve historical line positions. Use the current curated ZIP when
consulting an outstanding case. These extracts are references, not a second build
or a compatibility implementation. The source revision remains available in Git.

Historical validation documents and replacement archives retain their original
point-in-time descriptions and hashes. The retirement record explicitly accounts
for the authorized baseline-archive changes; the other archives are unchanged.

## Validation

All four Windows solution builds and ordinary suites passed on 29 Nov 2026:

| Configuration | Architecture | Solution build | Ordinary `-t1` | Four focused groups |
| --- | --- | --- | --- | --- |
| Debug | x64 | Exit 0 | Exit 0, all tests passed | All exit 0 |
| Debug | x86 / Win32 | Exit 0 | Exit 0, all tests passed | All exit 0 |
| Release | x64 | Exit 0 | Exit 0, all tests passed | All exit 0 |
| Release | x86 / Win32 | Exit 0 | Exit 0, all tests passed | All exit 0 |

The focused groups were `platform-execution`, `pump-executive`,
`lifecycle-executive` and `lifecycle-service`, each in its own process. Solution
builds used `tools/invoke_sandbox_build.ps1`, MSBuild 18.11.1.51303, the v143
toolset and Windows SDK 10.0.26100.0. Tests used per-configuration output
directories and process-tagged logs. No removed test was replaced by a skip or
an empty successful suite.

Both initial Release platform-focused runs reported 137 passed / 14 failed
against existing InputPlatform DLLs dated 24 Nov. Rebuilding
`MorphicInputPlatform.vcxproj` from the current source in each Release
architecture resolved both failures: 151 passed / 0 failed. No source or
assertions were changed to resolve them. Initial failures are retained as
`release-*-platform-execution.pre-rebuild.log`. The already-passing ordinary
Release suites were not repeated: the retained platform-focused case is the
only suite code that loads this fixture DLL. Debug fixtures and other separate
fixture DLLs were reused; the normal engine modules were rebuilt with each
solution.

Additional checks passed:

- The 52 independent assertion bodies match the archived originals after
  whitespace/comments are ignored. All 81 fully removed bodies are absent;
  the three partial cases remain as described above.
- All ten affected production files match their former macro-disabled source
  paths, apart from whitespace. Active source, build configuration and policy
  contain no `MV_HOST_RUNTIME_TESTS` references or removed accessor references.
- At removal, all 861 archived originals matched their SHA-256 manifest; the policy original
  has its separate recorded hash.
- Final policy validation: zero errors, zero warnings, one existing suppressed
  negative-test diagnostic. Early x64 Debug build warnings about the now-removed
  HostWait include permissions were resolved by the policy edit. Existing vendor
  encoding and unrelated HostRestriction compiler warnings were not changed.
- Visual Studio filters: 14 pairs checked; CMake source extraction for
  MorphicTests and the InputPlatform source/filter parity check passed.
- Tracked line endings, new audit-file LF/final newlines, audit links and
  `git diff --check` passed.

Full local logs remain under `build/reviews/runtime-removal/` and are copied to
the archive's `validation/` directory. `post-removal-validation.txt` records all
reported suite/focused counts and log hashes; the JSON records exit results and
MorphicTests/InputPlatform binary hashes. Final removal-stage audit documents are preserved beside
the curated reference ZIP. Counts are observations, not fixed expectations for future
replacement coverage.

This validates the four Windows build/ordinary-test configurations, not a remote
GitHub CI run. Linux execution, Development configuration, t2/t3 and the full
real-Host/interactive acceptance matrices were not run. No stored data required
conversion, and no static-library performance claim is made by this removal.

## Changed-file and helper ledger

This historical table accounts for changed tracked files at removal; the case
inventory accounts separately for each removed or reduced family. Outstanding
reference bodies and shared helpers remain in the curated archive. Completed and
independent test copies and the duplicate patch have since been retired; consult
the reference-retirement record for current retention. Original tracked versions
remain in Git. The original policy file is in `additional-originals/policy/morphic_policy.cfg`.

| File | Change / removed helper types |
| --- | --- |
| `.github/workflows/windows-ci.yml` | Edited. |
| `CMakeLists.txt` | Edited. |
| `docs/modules/host_restriction_maintenance.md` | Edited. |
| `docs/modules/module_preamble_implementation.md` | Edited. |
| `docs/project/building_and_testing.md` | Edited. |
| `docs/project/windows_ci.md` | Edited. |
| `foundation/platform/threading/owner_wait.cpp` | Edited. |
| `foundation/platform/threading/owner_wait.hpp` | Edited. |
| `host/module/module_service.hpp` | Edited. |
| `host/runtime/execution/direct_connections.hpp` | Edited. |
| `host/runtime/host.cpp` | Edited. |
| `host/runtime/host.hpp` | Edited. |
| `host/runtime/host_endpoints.cpp` | Edited. |
| `host/runtime/host_maintenance.hpp` | Edited. |
| `host/threading/CThreadPackage.cpp` | Edited. |
| `host/threading/CThreadPackage.hpp` | Edited. |
| `policy/morphic_policy.cfg` | Edited. |
| `tests/host_pump/check_fatal_shutdown.py` | Deleted. |
| `tests/main/MorphicTests.cpp` | Edited. |
| `tests/main/run_tests.cpp` | Edited. |
| `tests/support/direct_connection_fixture.hpp` | Deleted. Removed: `SDirectConnectionTestAccess`. |
| `tests/support/module_preamble_fixture.hpp` | Edited. Removed: `SModulePreambleTestAccess`. |
| `tests/test_suites/Audio_test_suite.cpp` | Edited. Removed: `SAudioServiceExecution`. |
| `tests/test_suites/DirectConnections_test_cases.cpp` | Edited. |
| `tests/test_suites/ErasedOwner_test_suite.cpp` | Edited. |
| `tests/test_suites/HostMaintenance_test_cases.cpp` | Edited. Removed: `CChildExecution`, `CDirectPump`, `CSubscriber`, `SBoundModuleTestAccess`, `SChild`, `SClock`, `SHostMaintenanceTestAccess`, `SOrderedStop`, `SThreadPackageTestAccess`. |
| `tests/test_suites/HostRuntime_test_cases.cpp` | Edited. Removed: `SHostRuntimeTestAccess`, `SUnwindGuard`, `SWorkers`. |
| `tests/test_suites/HostWait_test_cases.cpp` | Edited. Removed: `SOwnerWaitTestAccess`, `SPublication`. |
| `tests/test_suites/ModulePreamble_test_cases.cpp` | Edited. Removed: `CBulkPeerExecution`, `ECase`, `SCommonBulkFixture`, `SCommonMultiFixture`, `SCommonNativeJoin`, `SControlledServicePeer`, `SExecutiveStartupHarness`, `SFailureExecution`, `SPeer`, `SPrivateAdmittedOperation`. |
| `tests/test_suites/PlatformReport_test_cases.cpp` | Edited. Removed: `SReportHostTestAccess`. |
| `tests/test_suites/PlatformWindow_test_cases.cpp` | Edited. Removed: `SFrame`, `SPlatformHostTestAccess`. |
| `tests/test_suites/PumpExecution_test_cases.cpp` | Edited. |
| `tests/test_suites/SchemaService_test_cases.cpp` | Edited. Removed: `SFixture`, `SProcessFixture`. |
| `tests/test_suites/TextureBatch_test_suite.cpp` | Edited. |
| `visual_studio/MorphicTests.vcxproj` | Edited. |
| `visual_studio/MorphicTests.vcxproj.filters` | Edited. |
