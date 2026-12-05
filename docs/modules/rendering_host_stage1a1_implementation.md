# Stage 1A.1 Host implementation and validation

The bounded Host prerequisite passed the required local acceptance schedule on 5 December 2026. The focused coordinator independently cleared the implementation and evidence on the same date. The shared main checkout contains the reviewed changes.

## Source and ownership

The starting revision on 5 December 2026 was `04685d55261c52e0f09d3f56b162671322db6e26` on `main`. The initial inspection used `git status --short --branch --ignore-submodules=all`. The sandbox could not inspect nested submodule Git metadata. Existing changes in the documentation index, backlog, shader and PSO documents, and both untracked design handoffs predated this work. The focused coordinator owns the handoff and the shader coordinator owns the stage plan.

## Development checks

These checks used intermediate binaries. The final configuration and process results are recorded separately below.

| Check | Result |
| --- | --- |
| x64 Debug development solution build with the repository sandbox build settings | The initial build stopped at the platform-header policy check. Locator resolution moved into Foundation's filesystem layer. An intermediate build during message migration then found stale lifecycle types. |
| x64 Debug MSBuild solution `/t:Build /m:1` | Exit 0 after migrating the original request sites. Build output is in `build/host1a1-development-current.log`. Further changes followed. |
| x64 Debug lifecycle Executive fixture `/p:FixtureRole=Executive` | Exit 0. Output is in `build/host1a1-fixture-executive.log`. |
| One-worker inventory development run | First real launch exposed a self-management request arriving before the standard coordinator observed readiness. Host now retains that exact transition across activation. After rebuilding Host, all 30 inventory subprocesses returned the expected exit codes. The per-process log paths and exit codes are in `build/host1a1-inventory-second.log`. The run used the existing isolated fixture directory `build/lifecycle-runtime-1890f589` and the harness's `Test-ModuleInventory` function. The positive cases also verified that only the selected Executive bound. |

## Interface migration

The binding worker continues to negotiate core and execution functions while holding the native binding. The former file-based public load request carried an optional function query. Repository inspection identified no production consumer using that returned function pointer. The lifecycle fixture used the field for a negative query. The worker still checks rejection of an undefined function and unsupported core version.

The maintained inventory and bootstrap inputs are regenerated in each isolated acceptance directory. Host, real module DLLs and fixture DLLs must all be rebuilt together for the version-1 declarations.

## Intermediate controlled runs on 5 December

| Case / configuration | Exit | Evidence |
| --- | --- | --- |
| x64 Debug, one worker, real nested activation and waiter pressure | 0 | `build/host1a1-nested-dev.log` identifies the actual process logs in `build/lifecycle-runtime-d8860f53`. All 64 ordinary management waiters were occupied. The first module-pair acquisition progressed, the additional request returned busy, and the nested consumer acquired Rendering before its own readiness. |
| x64 Debug, `MorphicTests.exe --host-services` | 0 | `build/host1a1-h1-host-services2.log`, 6,120 passed, 0 failed. The controlled preamble fixture filled an ordinary ring and both fallback slots, checked committed but unissued success, then held ordinary dispatch after publication. It also exercised joined successes, unavailability after publication, withdrawal, and actual terminal quiescence. |
| x64 Debug, one worker, `platform-report-preparation` | 0 | `build/host1a1-h2-1.log` lists both process directories. Both runs obtained a P0 snapshot, unloaded P0, acquired P1 and held an admitted refresh at schema acceptance. The finish run released its late grant. The cancellation run settled without a grant. This preceded the delayed provider acknowledgement check. |
| x64 Debug, two workers, `platform-report-preparation` | 0 | `build/host1a1-h2-delay.log` lists both processes. The finish driver applied the accepted publication acknowledgement after actual withdrawal settlement. The cancellation driver withdrew before sending its pending publication. Both drivers checked exact correlations, provider-owned cleanup, the historical grant release, and Executive unload before P1 preparation. |
| x64 Debug, two workers, `--native --cases platform-native-preparation` | 0 | `build/host1a1-native-development.log` and `build/host1a1-native/platform-native-preparation-2-y_k218f0/process-result.json`. The fixture created its own HWND, observed an authenticated Windows modal scope, requested global shutdown and verified the HWND, descriptor and notification were live after unwind. It then released the borrow and verified destruction. |

The Python pump commands used `C:/Users/ritch/AppData/Local/Python/pythoncore-3.14-64/python.exe tests/host_pump/run_tests.py --engine build/bin/x64/Debug/MorphicEngine.exe`. The one-worker and two-worker report output directories were `build/h2-development` and `build/h2-delay`. The native output directory was `build/host1a1-native`. Changes to activation closure, child-only stop preparation and admission continued after these intermediate builds.

## Implementation under review

The Host dispatches the manifest scan and then the strict inventory read on its I/O worker. Fixed registered mount points retain their declaration order. Each selected DLL must advertise the inventory's implementation name and role before engine activation. The loader also negotiates the execution descriptor and its invocation, progress and intent layouts. Named selections and role defaults share the immutable inventory. Only the ensure and acquisition results carry evidence of readiness at commit.

The serial worker owns native binding jobs. Each role separately owns its activation and the exact instance reserved for that attempt. The first pending module-pair acquisition has its own waiter. Additional acquisitions and ordinary management requests share 64 slots. A committed acquisition stays in its producer until physical ordinary publication succeeds. Each endpoint retains its number of unissued successes and greatest issued ordinal for the edge. The failure callback waits for ordinary dispatch through that ordinal. Actual departure settles undeliverable results.

Closure and preparation are distinct lifecycle events. The standard coordinator observes the module-wide child set, including pending creations, and propagates preparation concurrently. A custom coordinator uses the same Host membership and child controls. The first preparation and stop controls for each target can be admitted even when the ordinary request table is full. The Host retains each correlated child preparation until the requester's callback has observed it. Preparation, ordinary stop, affine destruction and actual retirement have separate evidence.

Global closure rejects new Host work while the existing service, schema, facility and asset protocols can settle admitted work. Committed module edges protect provider preparation through consumer unload. Routes with outstanding operations, borrows or facility output also protect their provider. Platform latches native cancellation separately from teardown of the window and its report session. Rendering and Audio consume closure on their execution lanes while their existing replies and resource cleanup drain.

### ABI measurements

Two standalone programs compiled against the current declarations with Visual C++ for x64 and x86, then executed locally, both exited 0. The probes and binaries are in `build/host1a1-layout*`. The focused test suite pins these values at compile time.

| Record / offset in bytes | x64 | Win32 |
| --- | ---: | ---: |
| SExecutionV1 | 64 | 40 |
| SInvocation | 208 | 208 |
| SExecutionNotification | 144 | 144 |
| SExecutionProgress | 56 | 56 |
| SExecutionIntent | 112 | 104 |
| SExecutionNotification.preparation | 104 | 104 |
| SExecutionIntent.aggregate | 104 | 96 |

### Changed files

The following paths are relative to the shared repository root. The pre-existing coordinator documents are excluded.

```text
audio/module/binding/audio_binding.cpp
audio/runtime/audio_execution.cpp
audio/runtime/audio_execution.hpp
development/README.md
development/bootstrap/flow-test-inline.cfg
development/bootstrap/flow-test.cfg
development/bootstrap/modules.json
docs/modules/asynchronous_module_lifecycle.md
docs/modules/rendering_host_stage1a1_implementation.md
docs/project/bootstrap_configuration.md
executive/module/binding/executive_binding.cpp
executive/runtime/executive_execution.cpp
executive/runtime/request_preparation.cpp
executive/runtime/request_preparation.hpp
foundation/platform/filesystem/directory.cpp
foundation/platform/filesystem/directory.hpp
foundation/platform/module/binding.cpp
foundation/platform/module/binding.hpp
framework/module/module_binding.hpp
framework/module/module_execution.hpp
framework/module/module_identity.hpp
framework/module/module_messages.hpp
framework/module/module_owner_payloads.def
framework/module/module_requests.hpp
framework/system/runtime_ids.def
framework/system/system_type_ids.def
framework/threading/CEndpointContext.cpp
host/entry/MorphicEngine.cpp
host/entry/bootstrap_config.cpp
host/entry/bootstrap_config.hpp
host/module/bound_module.cpp
host/module/bound_module.hpp
host/module/module_inventory.cpp
host/module/module_inventory.hpp
host/module/module_service.cpp
host/module/module_service.hpp
host/runtime/execution/client_record.cpp
host/runtime/execution/client_record.hpp
host/runtime/execution/direct_connections.cpp
host/runtime/execution/module_endpoints.hpp
host/runtime/execution/module_lifecycle.hpp
host/runtime/execution/module_preamble.cpp
host/runtime/execution/module_preamble.hpp
host/runtime/execution/module_preamble_communication.cpp
host/runtime/execution/module_preamble_lifecycle.cpp
host/runtime/host.cpp
host/runtime/host.hpp
host/runtime/host_endpoints.cpp
host/runtime/host_ingress.cpp
host/runtime/host_maintenance.cpp
host/runtime/host_payloads.hpp
host/runtime/host_protocol_type_ids.def
host/runtime/services/service_borrows.cpp
host/runtime/services/service_facilities.cpp
host/runtime/services/service_router.cpp
host/runtime/services/service_router.hpp
host/runtime/workers/host_worker_thread.cpp
platform/module/binding/platform_binding.cpp
platform/runtime/input_acceptance.hpp
platform/runtime/platform_runtime.cpp
platform/runtime/platform_runtime.hpp
platform/runtime/report_capture.cpp
platform/runtime/report_capture.hpp
rendering/module/binding/rendering_binding.cpp
rendering/runtime/rendering_execution.cpp
tests/host_pump/executive_execution.hpp
tests/host_pump/fixture.cpp
tests/host_pump/modules.json
tests/host_pump/native_execution.hpp
tests/host_pump/provider_execution.hpp
tests/host_pump/report_execution.hpp
tests/host_pump/report_preparation_markers.hpp
tests/host_pump/run_tests.ps1
tests/host_pump/run_tests.py
tests/host_workers/run_tests.ps1
tests/input_host/execution.cpp
tests/input_host/execution.hpp
tests/input_host/execution_fixture.cpp
tests/input_host/execution_scenarios.cpp
tests/input_host/modules.json
tests/input_host/platform_fixture.cpp
tests/input_host/run_tests.py
tests/main/MorphicTests.cpp
tests/module_lifecycle/bundle_execution.hpp
tests/module_lifecycle/executive_execution.hpp
tests/module_lifecycle/fixture.cpp
tests/module_lifecycle/host_prerequisite_execution.hpp
tests/module_lifecycle/inventory_cases.ps1
tests/module_lifecycle/modules.json
tests/module_lifecycle/run_tests.ps1
tests/module_lifecycle/save_execution.hpp
tests/module_lifecycle/service_execution.hpp
tests/support/endpoint_fixture.hpp
tests/support/execution_facade_fixture.hpp
tests/support/host_environment.ps1
tests/test_suites/BundleService_test_suite.cpp
tests/test_suites/DebugService_test_suite.cpp
tests/test_suites/ErasedOwner_test_suite.cpp
tests/test_suites/ErasedPod_test_suite.cpp
tests/test_suites/HostMaintenance_test_cases.cpp
tests/test_suites/HostPump_test_suite.cpp
tests/test_suites/LifecycleExecution_test_cases.cpp
tests/test_suites/MessageHelpers_test_suite.cpp
tests/test_suites/ModulePreamble_test_cases.cpp
tests/test_suites/PlatformWindow_test_cases.cpp
tests/test_suites/PumpExecution_test_cases.cpp
tests/test_suites/SystemTypeIdentity_test_suite.cpp
tests/texture/run_tests.py
visual_studio/MorphicAudio.vcxproj
visual_studio/MorphicExecutive.vcxproj
visual_studio/MorphicFramework.vcxitems
visual_studio/MorphicFramework.vcxitems.filters
visual_studio/MorphicHost.vcxproj
visual_studio/MorphicHost.vcxproj.filters
visual_studio/MorphicInputExecutive.vcxproj
visual_studio/MorphicInputPlatform.vcxproj
visual_studio/MorphicInputSecondary.vcxproj
visual_studio/MorphicLifecycleFixture.vcxproj
visual_studio/MorphicLifecycleFixture.vcxproj.filters
visual_studio/MorphicPlatform.vcxproj
visual_studio/MorphicPumpFixture.vcxproj
visual_studio/MorphicPumpFixture.vcxproj.filters
visual_studio/MorphicRendering.vcxproj
visual_studio/MorphicTests.vcxproj
visual_studio/MorphicTests.vcxproj.filters
```

This list contains 125 implementation and evidence files. The SHA-256 of the worktree inputs is `69a138f7b354563938b395da63ded60909b2424ee7c4d799c0db5df8334f7e5d`. For each entry above in sorted path order, excluding this evidence document, the digest covers the UTF-8 repository-relative path, one NUL byte and the raw 32-byte SHA-256 of that file. File bytes include the checkout line endings. The nine previously modified/untracked coordinator paths are outside this digest.

## Final configuration checks

All three solution rebuilds used `tools/invoke_sandbox_build.ps1 -Target Rebuild` with explicit configuration and platform from the repository root. The script selected Windows SDK 10.0.26100.0 and the 64-bit Visual C++ tool host. The Win32 solution configuration is named x86. The Release test executable was also relinked after the focused failure and pressure entry points were split out. The individual build logs retain compiler diagnostics, including the pre-existing C4319 warnings in `HostRestriction_test_cases.cpp`.

| Solution | Rebuild exit | Build output |
| --- | ---: | --- |
| Debug x64 | 0 | `build/host1a1-rebuild-debug64-acceptance.log` |
| Release x64 | 0 | `build/host1a1-rebuild-release64-acceptance.log`, followed by `build/host1a1-release64-current-tests.log` (exit 0) |
| Debug x86 | 0 | `build/host1a1-rebuild-debug32-validation.log` |

Each row below used a separate process launched from the repository root. Output is in `build/host1a1-<configuration>-final-<entry>.log` with configuration tags `debug64`, `release64` and `debug32`. Each process exited 0.

| MorphicTests entry | Debug x64 passed / failed | Release x64 passed / failed | Win32 Debug passed / failed |
| --- | ---: | ---: | ---: |
| `--module-preamble` | 35,478 / 0 | 35,478 / 0 | 35,478 / 0 |
| `--host-services` | 6,193 / 0 | | |
| `--host-endpoints` | 85,390 / 0 | | |
| `--host-maintenance` | 51 / 0 | | |
| `--platform-window` | 6,450 / 0 | | |
| `--texture-service` | 162 / 0 | | |

The x64 Debug preamble suite exercised a real failed Host wake after posting the final child-stop control with all ordinary creation records occupied. Each admitted control was present exactly once. It also observed an accepted binding job lose its worker without a result, retaining the role and its exact instance. The H1 fixture separately forced physical ordinary and fallback saturation, committed one or two acquisitions, serviced lifecycle input under pressure and again after ordinary publication, and observed success dispatch before unavailability. Terminal-endpoint cases kept the edge and undeliverable result through actual quiescence.

During failure qualification, emergency closure initially superseded an activation error. The corrected Host commits the activation error before withdrawing other waiters. A replacement which failed at startup then produced its original failure diagnostic after the outgoing Executive retired. A Debug pump fixture built against the earlier status values also failed its expectation. Rebuilding the DLLs together is required for the current contract. Intermediate x64 Debug and Win32 Debug links crossed a Foundation loader-signature edit and failed with LNK2019. The clean solution builds above include that edit.

The default multi-process MSBuild launched by the first Release lifecycle wrapper hit LNK1101 (MSPDB140.DLL version) in the sandbox. Its log is `build/host1a1-release64-smoke.log`. The native-tool retry uses the same wrapper and case selection with `PreferredToolArchitecture=x64`.

## Final process commands

Commands ran in PowerShell from the repository root. The process PATH included Python 3.14 at `C:/Users/ritch/AppData/Local/Python/pythoncore-3.14-64`. Fixture-building wrappers used `PreferredToolArchitecture=x64`. Each invocation ran in a fresh process. The harness verifies its child exit codes, including intentional startup failures. The outer driver also checks every wrapper exit code.

```powershell
$cases = @('host1a1-inventory', 'host1a1-acquisition', 'host1a1-preparation',
    'host1a1-pressure', 'host1a1-observation', 'host1a1-failure')
$smoke = @('host1a1-inventory', 'host1a1-acquisition', 'host1a1-preparation')
& ./tests/module_lifecycle/run_tests.ps1 -Configuration Release -Platform x64 -WorkerCount 1 -SkipSolutionBuild -Cases $smoke
& ./tests/module_lifecycle/run_tests.ps1 -Configuration Debug -Platform Win32 -WorkerCount 1 -SkipSolutionBuild -Cases $smoke
& ./tests/module_lifecycle/run_tests.ps1 -Configuration Debug -Platform x64 -WorkerCount 1 -SkipSolutionBuild -Cases $cases
& ./tests/module_lifecycle/run_tests.ps1 -Configuration Debug -Platform x64 -WorkerCount 2 -SkipBuild -Cases $cases
& ./tests/host_workers/run_tests.ps1 -Configuration Debug -Platform x64
& ./tests/host_pump/run_tests.ps1 -Configuration Debug -Platform x64 -WorkerCount 2 -Cases @('ordered-shutdown', 'borrow-cancel', 'borrow-shutdown', 'notify-shutdown', 'modal-shutdown')
& ./tests/host_pump/run_tests.ps1 -Configuration Debug -Platform x64 -WorkerCount 1 -Cases @('platform-report-preparation')
& ./tests/host_pump/run_tests.ps1 -Configuration Debug -Platform x64 -WorkerCount 2 -SkipBuild -Cases @('platform-report-preparation')
python ./tests/host_pump/run_tests.py --engine ./build/bin/x64/Debug/MorphicEngine.exe --output-directory ./build/host1a1-native --host-workers 2 --native --cases platform-native-preparation
python ./tests/texture/run_tests.py --engine ./build/bin/x64/Debug/MorphicEngine.exe --output-directory ./build/host1a1-texture --host-workers 1
python ./tests/texture/run_tests.py --engine ./build/bin/x64/Debug/MorphicEngine.exe --output-directory ./build/host1a1-texture --host-workers 2
```

Each configuration also rebuilt the lifecycle DLL roles MissingIdentity, MissingExecution, RenderingFailure, RenderingDisposal, Service, Passive, Executive and ExecutiveAlternative, the Input Executive, Secondary and Platform fixtures, and the pump Provider, Executive and Replacement. The role builds used MSBuild with `/t:Rebuild /p:BuildProjectReferences=false /m:1` after the solution rebuild. Per-role logs in `build/host1a1-final-*` record their output.

The first inventory run incorrectly expected a Windows DLL loader error for a logical file absent from the filesystem image. The corrected assertions exercise both boundaries. The absent file returns `binding_failed` before the Windows call. A selected file containing the fixture's TGA bytes reaches the native loader and reports Windows error 193 on the I/O worker. The test also exercises an absent unused entry and a working alternate Executive default.

Each final texture process passed 50 asset cases, 23 Rendering texture cases, 32 concurrent operations, 12 filesystem operations and bundle persistence. Both exited 0. See `build/host1a1-texture-w1-final.log` and `build/host1a1-texture-w2-final.log`. The process directories are `build/host1a1-texture/host-1-jyqkp5bd` and `build/host1a1-texture/host-2-wselcc0f`.

## Lifecycle, acquisition and pressure outcomes

The one- and two-worker x64 Debug lifecycle commands both exited 0. Their logs are `build/host1a1-debug64-lifecycle-1-accepted.log` and `build/host1a1-debug64-lifecycle-2.log`. The isolated generated inventories and per-PID logs are in `build/lifecycle-runtime-328e76a5` and `build/lifecycle-runtime-3b679c57`. Each ran 41 inventory processes and all six requested lifecycle groups. The pending-acquisition, failed successor and refused-destroy scenarios are additional processes inside those groups. Intentional failures had Host exit 1. The controller checked the exact expected error and retirement disposition before passing each case.

In both worker configurations the dedicated pressure run passed 8,820 assertions, observation/dependency delivery passed 478, and lost binding worker passed 7. In the one-worker acquisition run, the conditioning module acquired Rendering during its own activation and later replaced Audio instance 7 with 8. Its stale unload of 7 left 8 live. In the one-worker preparation run, child 0 reported token 9, the late child's creation returned after preparation began, child 1 reported token 21, and the coordinator settled the overlapping child-only request with the original token 9. The Executive unloaded at event 111, conditioning began preparation at 116 and unloaded at 127, and Rendering unloaded at 142. The pending-acquisition process observed provider entry with readiness withheld, one closing result and actual unload. The self-replacement failures accounted for the outgoing endpoint's correlation 100 exactly once.

The x64 Release inventory, acquisition and preparation smoke command exited 0. The per-case dispositions are in `build/host1a1-release64-smoke-accepted.log` and the runtime is `build/lifecycle-runtime-3b7b62e2`.

The worker acceptance wrapper exited 0. See `build/host1a1-workers-final.log` and `build/host-workers-488b0904`. Invalid bootstrap structure and numeric options were rejected, and the six valid configurations used effective worker counts 2, 1, 2, 2, 2 and 2. The two routes for texture work, filesystem flow, bundle persistence, device-independent asset tests and worker exit checks passed.

The Win32 Debug inventory, acquisition and preparation smoke command exited 0. The per-case dispositions are in `build/host1a1-debug32-smoke-final.log` and the runtime is `build/lifecycle-runtime-a1488f15`. All three configurations used rebuilt fixture DLLs.

The x64 Debug two-worker pump regression wrapper exited 0. `build/host1a1-pump-regressions-final.log` gives the five individual directories under `build/pump-x64-Debug`. Ordered child shutdown, borrow cancellation and shutdown, notification shutdown and modal shutdown each passed. Each directory contains its raw logs and `process-result.json` with actual process exit and watchdog disposition.

## Platform report and native lifetime evidence

The two H2 wrappers and all four controlled Host processes exited 0. The case directories below are under `build/pump-x64-Debug`. Each contains the four fixture marker files, current bootstrap/inventory, per-PID logs and `process-result.json`. The wrappers wrote `build/host1a1-h2-w1-final.log` and `build/host1a1-h2-w2-final.log`. Schema conditioning and reclamation ran on `bg_file_io` with one worker and `bg_conditioning` with two.

| Case directory | Service request | Published revision | Terminal consumer grant | Consumer unload / P1 preparation / P1 unload event |
| --- | ---: | ---: | ---: | --- |
| report-preparation-finish-1-uiaxwkf1 | 157 | 2 | 7 | 294 / 299 / 323 |
| report-preparation-cancel-1-alkmcmmc | 148 | 1 retained | 0 | 2040 / 2045 / 2069 |
| report-preparation-finish-2-j61xtd2r | 153 | 2 | 7 | 292 / 297 / 321 |
| report-preparation-cancel-2-boq5j4ed | 145 | 1 retained | 0 | 2038 / 2043 / 2067 |

In each independent process, P0 was exact instance 2. The Executive kept snapshot grant 3 and revision 1 across P0 unload, acquired P1 instance 3 with dependency token 4, and revalidated the historical immutable view during preparation token 18. P1 capture 2 observed schema request 7 accepted for service operation 1 before the consumer requested shutdown. The fixture held 1,025 ordinary results, submitted a fresh read which returned closing, and drove the admitted operation to one terminal result using the public protocol. In the finish runs, publication request 8 won, its acknowledgment was delayed through withdrawal of registration 2, and the consumer released late grant 7. In the cancellation runs, withdrawal won, the rejected publication left revision 1 and the service returned grant 0. In both outcomes the provider released its own schema grant 8 and settled disposal. The consumer settled all FIFO results and the independent grant 3 before actual unload. P1 preparation token 21, declaration disposal, stop and final unload followed. Exact release and disposal ordinals are in the logs.

The separate two-worker native command and real Windows process both exited 0. See `build/host1a1-native-final.log` and `build/host1a1-native/platform-native-preparation-2-9qp1xo17/process-result.json`. Event 71 recorded the Host-authenticated modal scope. Event 72 observed unwind with the actual HWND, descriptor and notification still live for preparation token 11. Event 73 recorded borrow retirement and destruction of the fixture window. The watchdog did not expire.

## Review scope and limits

`git diff --check --ignore-submodules=all` and `tools/check_line_endings.ps1` passed. A byte-level check verified LF, final newline and applicable C++ header conventions in all 11 newly authored files. `python tests/input_host/check_sources.py --root .` exited 0 and matched 46 Platform fixture source/header entries with their project filters. At focused review, all implementation changes were unstaged on the reviewed base revision. Original design documents and the coordinator's stage plan retain their pre-existing worktree edits.

Native evidence covers Windows modal/window and borrowed-storage lifetime. The report runs use controlled report rows with real Host, Platform and schema execution. Fresh native display enumeration, Linux discovery, GPU/Vulkan execution and Win32 Release are outside this qualification. Dependency failure and undeliverable terminal races include deterministic transport-level coverage. The refused-destroy case intentionally retains a failed runtime graph.

## Independent review disposition

On 5 December 2026, **Rendering/Vulkan stage 1 design** (chat `01a23cd2-01cb-7973-9aac-bea4720a0b4b`) returned scoped clearance for the bounded stage 1A.1 Host prerequisite, with zero blocking or actionable findings. The reviewer independently reproduced the input digest `69a138f7b354563938b395da63ded60909b2424ee7c4d799c0db5df8334f7e5d` at HEAD `04685d55261c52e0f09d3f56b162671322db6e26`, accounted for the 125 listed paths and confirmed the nine pre-existing coordinator changes.

The review covered the inventory and ABI migration, exact-instance lifecycle and acquisition, both H1 delivery gates, child membership and preparation, observation, service and provider retirement ordering, both H2 outcomes with one and two workers, and the Windows native case. The coordinator inspected the source, deterministic fixtures and saved build/process evidence and independently checked the diff. The original implementing runs supplied runtime qualification. No source corrections were requested. Material changes to these inputs require targeted review and evidence.

## Overarching review and commit authorisation

On 5 December 2026, **Shader system coordinator** (chat `01a1e40c-5e5e-7de2-bda8-02d4b040bb19`, review turn `01a246f3-3014-71d0-a90d-68e3ea6a896e`) independently reproduced the reviewed input digest, inspected implementation and fixture assertions, and checked the saved H2, native and focused validation results. It cleared the bounded Host prerequisite with no blocking or actionable findings. Its stage-plan update is outside the 125-path implementation boundary.

Ritchie authorised **Rendering/Vulkan stage 1 design** to arrange this commit while preserving unrelated changes (turn `01a246f6-578e-7363-8332-bad90338682b` in the overarching chat). The focused coordinator delegated the commit of the 125 paths listed above on shared `main`. The reviewed implementation digest excludes this evidence record. Ritchie retains responsibility for pushing.
