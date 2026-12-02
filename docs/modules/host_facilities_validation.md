# Generic Host facility implementation and validation

2 December 2026. Scope A is an uncommitted change against `d5b3bccabafbfd05d77f6e6092035d06be8e72c7` on shared main. The coordinator [cleared the initial implementation](platform_report_review.md#scope-a-independent-implementation-review-2-december-2026). The [usage guide](host_facilities.md) describes the version-1 interface. The acceptance criteria and R1/R2 decisions are in the [reviewed handoff](platform_report_validation.md#increment-a-generic-host-facilities).

## Simplification follow-up, 2 December 2026

The coordinator [cleared the eight-file follow-up for closeout](platform_report_review.md#scope-a-simplification-delta-re-review-2-december-2026) with no blocking or actionable findings.

Ordinary acquisitions use their ordered collection key as their identity. Ordinary, schema-output and checkpoint-report grants read that key from their live reserved slot. Release looks up the key, checks the recipient and erases the matching slot. Facility snapshot release still checks the reply publication ordinal. Each successful release settles exactly one acquisition.

Withdrawal progress skips a detached registration while the output retry owns its outstanding reply. The strengthened pressure case blocks that reply across another owner turn, observes the registration limit while blocked, and checks the exact token and correlation when capacity returns. Startup registration and public opening share the exact contract number/version lookup. Each still enforces its own authentication, dispatch and readiness rules.

The original acceptance record below corresponds to the first coordinator-reviewed manifest. Follow-up artifacts are under `build/facility-validation/simplification/`. The files `reviewed-manifest.json` and `source-manifest.json` identify the two source states. `changes.patch` is their eight-file source and fixture diff. Each configuration's `checks.json` records the exact commands and exit codes. The adjacent build, test and runtime logs contain the individual results.

The Host and test targets rebuilt on all six configurations in the build table below. Each passed all 20 schema/facility cases (4,139 assertions), `--bundle-service` (760 assertions) and `--host-services` (5,683 assertions). Bundle coverage includes foreign, duplicate and stale releases. Windows x64 Debug and Linux GCC Debug also passed all nine prepared-schema cases each.

All 26 selected real Host subprocesses passed. Every configuration ran `facility` and `platform-report-injected` with two workers. Both primary Debug builds also ran those cases with one worker, plus `normal`, `empty-provider`, `schema-process`, `platform-report-departure` and `platform-report-cancel` with two workers. The follow-up `review-evidence.json` indexes these results. Repository line-ending and diff checks passed.

## Readability follow-up, 2 December 2026

After the simplification review, the readability pass expanded conditional returns, state changes and loop bodies in the Scope A implementation and fixtures. The patch in `build/facility-validation/readability/changes.patch` starts from the working copy with the user's formatting edits. The adjacent `source-manifest.json` identifies the tested revision of each source file.

Windows x64 Debug rebuilt the Host, tests and all three pump fixture DLLs. All 20 schema/facility cases passed (4,139 assertions), as did HostServices (5,683) and BundleService (760). The real Host passed `facility` with one and two workers and `mixed`, `bad-provider-contract` and `bad-provider-stride` with two workers. The build logs and case results are in the same evidence directory. Policy, source whitespace and line-ending checks passed.

## Implementation and ownership

| Responsibility | Implementation and retirement boundary |
| --- | --- |
| Declaration and authentication | The module export supplies the advertisement size, version and declaration stride. Each entry has an explicit dispatch mode. Host keeps the immutable declaration array under the module binding from startup. It authenticates the registering worker from the incoming channel and verifies the installation, declared contract and version. Both worker and coordinator readiness gate discovery and activation. Existing window and Input declarations select coordinator dispatch. [Advertisement](../../framework/module/service_provider.hpp) · [Endpoint startup](../../host/runtime/host_endpoints.cpp) |
| Publication and status | The owning record is 96 bytes. A POD status or read fits the 48-byte payload. The Host owner checks registration, publisher, expected revision, source representation and optional original deadline. It first leases candidate backing. For a routed success it binds a private, already reserved recipient slot to the candidate. Only then does it replace current and mark the exact operation complete. Failed checks leave the previous current and status available. Mutation result delivery follows the recipient FIFO publication frontier. [Framework messages](../../framework/services/facility_messages.hpp) · [Facility transactions](../../host/runtime/services/service_facilities.cpp) |
| Exact delivery and abandonment | A routed snapshot request reserves its terminal credit, operation and potential reader acquisition before provider dispatch. Cancellation before commitment retires the private reservation and selects a cancelled consumer result. Delivered provider work retains its command until settlement. Publication against that exact cancelled operation may advance current and report abandoned delivery. Commitment before cancellation freezes the successful grant even with full output. [Service router](../../host/runtime/services/service_router.cpp) |
| Backing and reclamation | The current lease and each granted reader lease independently retain immutable Host schema output. Each reader slot owns its frozen descriptor and copied status. Closing producer admission or disposing the source handle leaves these leases valid. Ordinary acquisition release verifies the recipient. Proven non-delivery can discard a private reservation. A possibly exposed grant survives until release or endpoint execution and queues are quiescent. Final output destruction runs through existing conditioning. [Backing retention](../../host/assets/asset_facility.cpp) · [Acquisition lifecycle](../../host/assets/asset_service.cpp) |
| Withdrawal | One reserved state per registration admits its terminal obligation under output pressure. Withdrawal closes new opens, reads and commands, releases current and cancels outstanding work. Provider obligations and route borrows settle before detaching the handler. A blocked committed consumer reply and independent readers hold only Host storage. A successor registration gets a fresh token. [Ingress](../../host/runtime/host_ingress.cpp) · [Withdrawal and output](../../host/runtime/services/service_facilities.cpp) |

Facility registration and revision counters skip zero. Revision conflicts compare equality and routes check the active exact identity. The design assumes potentially colliding references have retired before a full 64-bit cycle. The advertisement, messages and snapshot descriptor are version 1. The historical two-field service declaration has an incompatible stride. All maintained provider declarations, consumers, fixture exports and IDE file lists were updated. This change introduces no persisted facility format. The subprocess harness creates fresh assets and runtime roots with the rebuilt modules.

## Increment A evidence

| Criterion | Observation |
| --- | --- |
| R1 mixed dispatch and activation | The pump fixture loads a non-Platform provider with two coordinator services and one facility. Its serviced child attempts opens before and during registration, rejects registration of a coordinator contract, registers its own declared key, observes duplicate `occupied`, reports ready independently, and receives activation. A serviced Executive exercises both coordinator contracts and then the facility. Controlled opens separately hold back each readiness gate. Size, historical descriptor stride and missing dispatch mode are rejected by real module loading. |
| Identity, admission and pressure | The controlled `facility-pressure` case rejects the wrong version, foreign acquisition/actor, stale token, wrong operation, another active registration's operation, an unflagged operation, incompatible representation, malformed status, short version-1 layout, invalid/expired anchor and revision conflict. It fills 64 routes and 64 registrations in groups of 16. It holds 256 acquisitions across replacement, observes busy before another routed dispatch, then tests reserved withdrawal with both the provider ring and its configured fallback reply FIFO full, retained mutation results and dispatched work. A live historical reader remains through withdrawal. The ordinary HostPump suite separately fills the shared 256-operation table. |
| Current and failure preservation | Real consumers read after the producer releases its source acquisition and disposes the handle. Two different baked documents deliver four independent acquisitions. Consumers verify provider, revision, copied status and byte content after provider unload, then release all four. A controlled runtime-data publication verifies the full original byte pointer and size. An acquired ordinary raw asset fails the publication representation check. A mutable live document cannot supply the prerequisite immutable byte acquisition. A scoped allocator fails construction of an owning publication while revision 1 is current. The old revision and status remain readable. A provider-declared failed completion returns no grant. |
| Exact result under pressure | The controlled committed cases fill the recipient ring, commit revision 1, retry against full output and then publish revision 2 from a different backing before draining the first result. The live-reader path checks the two byte addresses, revisions and copied statuses. The exit path proves definite non-delivery releases the private grant. An exposed success survives cancellation and terminal phase until actual quiescence or explicit release. |
| R2 live cancellation | The real provider and consumer synchronize using public requests and copied status. Cancellation before master admission produces one cancelled terminal and leaves revision zero. Cancellation after schema work is admitted produces one cancelled terminal and permits publication of revision 3 with an abandoned delivery disposition. For commitment first, the serviced consumer holds its receive callback, sends 1,025 status reads and then the snapshot request. The provider writes a subprocess-local marker after its successful publication result. The consumer submits the real cancellation, then enough zero-reply records to prove Host consumed it before resuming receipt. It drains the correlated filler results and exactly one acquired success. |
| Requester departure | Six independently bounded cases cross explicit cancellation and requester departure with the points before master admission, after admission and after commitment. The controlled endpoint roles drive the production router and channels. They probe provider cancellation, terminal count, retained operations, definite non-delivery and possible exposure. The real DLL run separately checks serviced return, affine destruction, endpoint retirement and provider unload with historical readers. |
| Worker placement and regressions | Each real facility run verifies three schema conditionings and three final backing reclamations on the selected Host worker. A one-worker runtime uses `bg_file_io` for both roles. A two-worker runtime uses `bg_conditioning`. Platform report checkpoint, Input, coordinator dispatch, schema service, direct endpoint and borrow regressions cover their shared infrastructure. |

The [controlled cases](../../tests/test_suites/Facility_test_cases.cpp) own both roles of real endpoint channels and use public service/component operations. The [module fixture](../../tests/host_pump/facility_execution.hpp) uses authenticated Framework communication through the normal Host process. The controlled requester-loss schedules and quiescence proofs are distinct from a native process crash. The bounded fixture marker and polling deadline belong to its isolated subprocess. No capture deadline is imposed by the facility.

## Build and test record

Local evidence root is `build/facility-validation/`. Its `source-manifest.json` records the base commit and SHA-256 of each changed production, fixture, policy and project file. Its `review-evidence.json` indexes per-case assertion counts, effective worker placement and individual runtime directories. Windows directories use `windows-<Configuration>-<Platform>` and Linux directories use `linux-gcc-debug` and `linux-clang-release`. Version-1 layout assertions compile in Windows Win32 and x64. Linux targets are x86-64.

| Build | Schema / facility cases | Ordinary | Live facility, requested workers |
| --- | ---: | --- | --- |
| Windows MSVC Debug x64 | 20/20 | Passed | 1 and 2 |
| Windows MSVC Debug Win32 | 20/20 | Passed | 1 and 2 |
| Windows MSVC Release x64 | 20/20 | Passed | 1 and 2 |
| Windows MSVC Release Win32 | 20/20 | Passed | 1 and 2 |
| Linux GCC Debug | 20/20 | Passed | 1 and 2 |
| Linux Clang Release | 20/20 | Passed | 1 and 2 |

Each schema harness ran 13 existing schema cases and seven facility cases, with 4,088 passing assertions per build. Of these, 3,249 belong to the seven combined schema/fixture subprocesses. The pressure subprocess accounts for 2,491. Per-case counts, exit status and watchdog outcomes are in `schema-final/results.json` and the adjacent logs. The focused Executive fixture separately passed 177 assertions per build in `pump-executive.txt`. Each `ordinary.txt` ends with `ALL TESTS PASSED`. The Windows HostPump suite reported 85,639 passing assertions per configuration and Linux reported 84,033.

Windows builds used Visual Studio 18 Community MSBuild. The solution maps its x86 platform to project platform Win32. Build each project from the repository root with the same configuration, supplying `/p:SolutionDir=<absolute-root>\`. The Input fixture projects and three pump roles have separate project build steps.

```text
MSBuild.exe MorphicEngine.sln /m:4 /nologo /v:minimal /p:Configuration=<Debug|Release> /p:Platform=<x64|x86> /p:SolutionDir=<root>\
MSBuild.exe visual_studio/<MorphicInputPlatform|MorphicInputExecutive|MorphicInputSecondary>.vcxproj /m:4 /nologo /v:minimal /p:Configuration=<configuration> /p:Platform=<x64|Win32> /p:SolutionDir=<root>\
MSBuild.exe visual_studio/MorphicPumpFixture.vcxproj /m:4 /nologo /v:minimal /p:Configuration=<configuration> /p:Platform=<x64|Win32> /p:FixtureRole=<Provider|Executive|Replacement> /p:SolutionDir=<root>\
cmake --build build/preamble-final/linux-gcc-debug -j 6
cmake --build build/preamble-final/linux-clang-release -j 5
```

The local `build-windows.ps1`, `build-tests.ps1`, `build-live-fixtures.ps1` and `test-config.py` in the evidence root preserve the invocations. Windows solution, project, final fixture and test build logs are in each configuration directory. The Linux builds use the existing CMake caches and Ninja. The final fixture-only rebuild used the three targets `MorphicPumpProvider MorphicPumpExecutive MorphicPumpReplacement` and `-j 6` on Linux, and the three role projects with `/m:2 /p:BuildProjectReferences=false` on Windows.

From the repository root, substitute the per-configuration output and binary directories. Windows binaries are under `build/bin/<platform>/<configuration>` with the `.exe` suffix. Linux binaries are under `build/preamble-final/<configuration>/bin`.

```text
python tests/schema_completion/run_tests.py --binary <bin>/MorphicTests --output-directory <out>/schema-final
<bin>/MorphicTests --pump-executive --log-tag=pump-executive --output-directory=<out>/pump-executive
<bin>/MorphicTests -t1 --log-tag=facility-ordinary --output-directory=<out>/ordinary
python tests/host_pump/run_tests.py --engine <bin>/MorphicEngine --output-directory <out>/pump-final --host-workers <1|2> --cases facility
```

Each run under `pump-final/facility-<workers>-*/` contains its bootstrap, marker, process result, console log and timestamped runtime logs in `development/logical-roots/test-logs/`. The [runner](../../tests/host_pump/run_tests.py) checks the placement, terminal, cancellation and unload markers and rejects unexpected runtime diagnostics. The final blocked-delivery extension affected only the pump fixture.

Windows x64 Debug and Linux GCC Debug each passed another 22 pump cases across the two commands below, plus three synthetic Input cases. See `pump-2.txt`, `declarations/*/process-result.json` and `input-*.txt`.

```text
python tests/host_pump/run_tests.py --engine <bin>/MorphicEngine --output-directory <out>/pump --host-workers 2 --cases facility bad-provider-mode bad-provider-stride bad-provider-size normal ordered-unload schema-process platform-report-injected platform-report-cancel platform-report-departure borrow-cancel notify-abandoned
python tests/host_pump/run_tests.py --engine <bin>/MorphicEngine --output-directory <out>/declarations --host-workers 2 --cases bad-provider-version bad-provider-flags bad-provider-count bad-provider-null bad-provider-contract bad-provider-duplicate bad-provider-query empty-provider mixed platform-shell platform-report-shutdown
python tests/input_host/run_tests.py --engine <bin>/MorphicEngine --output-directory <out>/input --host-workers 2 --case <lifecycle|acquisition-cleanup|shutdown-blocked> --rate 120
ctest --test-dir build/preamble-final/linux-gcc-debug -R '^Morphic(ConnectionRetention|LifecycleRetention|ConnectionEstablishment|CommunicationFacade|ConnectionRequests|SchemaPrepare|ThreadPackage)$' --output-on-failure -O /mnt/d/TheMorphicEngine/build/facility-validation/linux-gcc-debug/boundary-ctest.log
```

All seven selected CTest regressions passed. The Windows compiler logs retain pre-existing warnings in Basis Universal and the Host restriction tests. The repository build policy check reported zero errors, zero warnings and one pre-existing suppressed negative-test diagnostic. `python tools/check_vs_filters.py` checked 15 project/filter pairs and skipped two projects without filters. `tools/check_line_endings.ps1` and `git diff --check --ignore-submodules=all` passed.

## Qualification boundaries

The fixture forces definite queue backpressure, requester loss, provider-declared failure, a real failed envelope allocation and existing schema conditioning allocation failure. The facility Host mutation path uses preallocated registration and reader slots. Genuine OS wake failure after transfer, process-wide memory exhaustion, a full 64-bit counter cycle and a native provider crash were not injected. Platform native inventory, report capture and display qualification belong to Increment B.
