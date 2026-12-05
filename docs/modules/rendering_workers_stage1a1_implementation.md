# Stage 1A.1 RenderPrep and Rendering worker implementation

## Disposition on 5 December 2026

The configured same-module Host pipe is committed on shared `main` at `1cef0ed36fe4cc2ab1e223ec720a2a201202ebd4`. The worker review boundary comprises the 50 source/fixture inputs listed below plus this record. **The worker package is ready for independent review by Rendering/Vulkan stage 1 design.** All three requested Windows builds and worker acceptance runs passed against the reordered catalogue. The worker changes are uncommitted.

The first native runs exposed a gap in the original handoff. The system-only Host facade and ring refused the worker-local closing marker. Ritchie adopted an explicit same-module mode for exact, authenticated endpoints. The coordinator requests `same_module_structural` for its two siblings. Each worker checks the offered and installed mode before using the connection. External test conversations use `registered_system`. Host owns the pipe, activation, capacity notifications and retirement.

The Shader system coordinator reconciled the Host design review and assigned the configured pipe to the existing Host prerequisite chat. The Host interface review used the worker handoff at SHA-256 `11f0bcaae0350d827a16f32796ae2b82a72f74142a9ab3369e61fa3e8f71efbe` and the focused design record at SHA-256 `54f69d6f63b0693badaa11c6bea64d94fcce4261a52cf45952ec50b6cced6d16`. The later worker-ordering handoff was read at `1ee8936a00ee750825ed24e424d5c5301dfade8dfa07f48eb55f40141cc2538a` and the focused design at `cb37c61627694e3b84e055a3ec03892e55878159afe326aa1f34b0b264a893ac`. The ten coordinator documents present at entry retain their separate ownership. [Worker handoff](rendering_workers_stage1a1_handoff.md) · [Focused design](rendering_vulkan_stage1.md) · [Stage plan](../backlog/shader_system_stages.md)

## Worker ownership and protocol

- The coordinator retains two fixed child configurations through terminal creation, controls and actual retirement. It submits one sibling connection after both children report readiness. Its own readiness follows the successful connection result for the exact endpoints.
- The designated `render_prep` worker owns shader, texture, asset, batch, codec and external test obligations. Explicit Rendering test conversations now address RenderPrep. The `rendering` worker handles the execution side. The production module retains the role `rendering` and implementation `rendering.main`.
- Each worker remembers the exact peer endpoint, address and connection token. Closure settles outstanding work and exchanges one `RequestsClosed` marker per direction. Fixture requests and results use eight bounded records per direction on each worker. A published result can arrive after either marker. The receiver remains pending until it consumes the last result. The pair must prepare before ordinary stop.
- The worker-local Platform helper submits the existing owned acquisition envelope only on first use. It retains busy output, consumes pending outcomes across closure, copies provider/edge values and handles exact dependency loss. The real fixture Executive releases first use after Rendering activation. The production paths for startup and shader/texture work have no acquisition call.
- The controlled selector, bounded Python wrapper and six native case groups exercise these paths. The new test DLL uses the same worker/coordinator handlers. Its creation, CPU hold, delayed delivery and first-use gates are fixture-only. The pressure cases distinguish the eight-operation window from the 1,024-slot Host ring.

## Exact source and fixture inputs

The following 50 paths and this evidence record comprise the worker-owned boundary. The SHA-256 of the listed inputs with the final thread order is `1a95bf8bbc14a1712ca44707dc656daa273eba8835f6e8bffbea5141c7cbd7b2`. In the displayed ordinal path order, hash each UTF-8 path, one NUL byte and the raw 32-byte SHA-256 of the file. Hash the concatenation with SHA-256. This record is excluded so its own digest does not change the input hash.

```text
framework/communications/module_tests.hpp
framework/system/thread_ids.def
policy/morphic_policy.cfg
rendering/module/binding/rendering_binding.cpp
rendering/module/types/local_type_ids.def
rendering/module/types/local_types.hpp
rendering/runtime/platform_dependency.hpp
rendering/runtime/render_prep.cpp
rendering/runtime/render_prep.hpp
rendering/runtime/render_worker.hpp
rendering/runtime/rendering_coordinator.cpp
rendering/runtime/rendering_execution.cpp
rendering/runtime/rendering_execution.hpp
tests/environment/local_type_ids.def
tests/environment/local_types.hpp
tests/environment/test_environment.cpp
tests/host_workers/run_tests.ps1
tests/main/MorphicTests.cpp
tests/main/run_tests.cpp
tests/module_lifecycle/executive_execution.hpp
tests/module_lifecycle/fixture.cpp
tests/module_lifecycle/modules.json
tests/module_lifecycle/run_tests.ps1
tests/module_lifecycle/service_execution.hpp
tests/rendering_workers/controlled.cpp
tests/rendering_workers/coordinator_cases.hpp
tests/rendering_workers/fixture.cpp
tests/rendering_workers/fixture_progress.hpp
tests/rendering_workers/lifecycle_gates.hpp
tests/rendering_workers/local_type_ids.cpp
tests/rendering_workers/local_type_ids.def
tests/rendering_workers/local_type_ids.hpp
tests/rendering_workers/peer_messages.hpp
tests/rendering_workers/peer_operations.hpp
tests/rendering_workers/platform_fixture.hpp
tests/rendering_workers/process_checks.ps1
tests/rendering_workers/run_tests.py
tests/rendering_workers/shader_probe.hpp
tests/support/host_diagnostics.ps1
tests/test_suites/LifecycleExecution_test_cases.cpp
tests/test_suites/TextureService_test_suite.cpp
tests/texture/run_tests.py
visual_studio/MorphicLifecycleFixture.vcxproj
visual_studio/MorphicLifecycleFixture.vcxproj.filters
visual_studio/MorphicRendering.vcxproj
visual_studio/MorphicRendering.vcxproj.filters
visual_studio/MorphicRenderingWorkersFixture.vcxproj
visual_studio/MorphicRenderingWorkersFixture.vcxproj.filters
visual_studio/MorphicTests.vcxproj
visual_studio/MorphicTests.vcxproj.filters
```

## Catalogue reorder and scope audit

The compiled Host and test thread registries derive their indices, encoded IDs and names from `framework/system/thread_ids.def`. The positions below are zero-based catalogue indices. A combined runtime address also contains a module ID.

| Thread | Previous worker build | Reordered worker build |
| --- | ---: | ---: |
| `rendering` | 3 | 3 |
| `render_prep` | 41 | 4 |
| `audio` | 4 | 5 |
| `simulation` (lifecycle fixture) | 5 | 41 |
| `batch_runner_00` through `batch_runner_31` | 9–40 | 9–40 |

The count remains 42. All other indices retain their values. Host ingress decodes the thread index before indexing a module/thread table sized by `thread_ids::k_count`. The child-control retention tables also use that count and the decoded child index. The batch pool and texture-batch fixture derive each runner from `batch_runner_00_index + index`. Audio, RenderPrep and simulation clients construct addresses from named declarations. The debug/identity tests' literal malformed IDs and structural field-capacity tests are independent of catalogue assignments.

A search of the maintained inventories, fixture configs, generators, expected outputs and data found name-based declarations and no persisted thread ordinal that needed conversion. Host registration rows, test registration rows and inlined addresses are compiled into their respective artifacts. Clean builds regenerate these, including the fixture DLLs. The native launch harnesses generate new config/inventory trees and process logs. The standalone schema reference executable consumes Foundation and authored report schema text. Neither consumes the configured thread catalogue, so its stored reference reports fall outside this reorder.

The worker source manifest is `build/render-workers-ordered/sources.sha256` (file SHA-256 `3c7336317dee93c307b302cd191205f5fec763d33123865bd9d4e60d1bb2c140`). `freeze.py` in that directory compares all 50 files to the previous input manifest and checks relative declaration order, all 32 runners and all three changed indices. Only the catalogue changed. The committed Host inputs have their own review boundary.

## Rebuild and requalification

All commands run from `D:\TheMorphicEngine`. Local evidence is under `build/render-workers-ordered/`. The evidence driver `rebuild.ps1` executes each solution rebuild and its matching fixture rebuilds in sequence. The x86 solution platform produces Win32 project outputs.

```powershell
& ./tools/invoke_sandbox_build.ps1 -Configuration Debug -Platform x64 -Target Rebuild
& ./tools/invoke_sandbox_build.ps1 -Configuration Release -Platform x64 -Target Rebuild
& ./tools/invoke_sandbox_build.ps1 -Configuration Debug -Platform x86 -Target Rebuild
# Run after each matching solution build.
& ./build/render-workers-ordered/rebuild-fixtures.ps1 -Configuration $configuration -Platform $projectPlatform
```

Each fixture invocation uses MSBuild `/t:Rebuild /m:1 /p:BuildProjectReferences=false /p:PreferredToolArchitecture=x64`. It covers lifecycle roles MissingIdentity, MissingExecution, RenderingFailure, RenderingDisposal, Service, Passive, Executive, ExecutiveAlternative and WorkerPlatform, pump roles Provider, Executive and Replacement, and the three Input DLL fixtures and RenderingWorkers fixture. Each project and role has a separate transcript. The driver hashes the products named by MSBuild into one binary manifest per configuration.

The bounded catalogue probe links the actual rebuilt Host and test registration-table objects with the matching MorphicCore. It validates both views, looks up every expected name by its encoded ID, checks each index and verifies all 42 composed module/thread address round trips in each view. Its expected order is independent of the declaration file. The extra native scenarios exercise the moved Audio and simulation identities, the arithmetic batch-runner path, inline execution and exit disposal. The combined Debug preamble covers both migrated ambient worker conversations.

```powershell
$root = './build/render-workers-ordered'
& "$root/registry.cmd" x64 x64 Debug MDd
& "$root/acceptance.ps1" -Name debug64
& ./tests/module_lifecycle/run_tests.ps1 -Configuration Debug -Platform x64 -WorkerCount 1 -SkipBuild -Cases @('audio-lifecycle','service-lifecycle','batch','batch-inline','render-exit-disposal')
& "$root/acceptance.ps1" -Name release64
& "$root/acceptance.ps1" -Name debug32
```

For Debug, the acceptance script runs the bounded `tests/rendering_workers/run_tests.py --binary build/bin/x64/Debug/MorphicTests.exe --output-directory build/render-workers-ordered/debug64-controlled`, then uses `tests/module_lifecycle/run_tests.ps1 -Configuration Debug -Platform x64 -SkipBuild` with `-WorkerCount 1` and `2`. The selected cases are startup, drain, pressure, failure, independent and platform (all prefixed `render-workers-`) and `tests-routing`, `tests-self-stop`, `tests-client-unload`. The harness adds child-first, late-create and link-failure. The two injected failures must exit 1. All other cases must exit 0 with their case-specific event ordering.

The same script runs `MorphicTests.exe --texture-service`, `--texture-batch` and `--module-preamble`, then `tests/texture/run_tests.py --engine build/bin/x64/Debug/MorphicEngine.exe --host-workers 1` and `2` with `--output-directory build/render-workers-ordered/real-texture`, and `tests/host_workers/run_tests.ps1 -Configuration Debug -Platform x64`. For x64 Release and Win32 Debug it runs the bounded worker wrapper, matching compiled-registry probe, and native one-worker startup, drain and routing smoke cases including both drain subcases. The script preserves all console outputs, exact command arguments and per-case native log paths.

## Evidence on the reordered binaries

| Windows configuration | Controlled worker suite | Native worker results |
| --- | --- | --- |
| x64 Debug | 1,305 passed, zero failed, exit 0 inside the watchdog | All 12 process cases passed at each of one and two Host workers. Native roots `build/lifecycle-runtime-2783aa1f` and `build/lifecycle-runtime-a75ac9b8`. Per-process logs and expected exits are listed in `debug64-w1.log` and `debug64-w2.log`. |
| x64 Release | 1,305 passed, zero failed, exit 0 inside the watchdog | One-worker startup, drain, routing, child-first and late-create each exited 0. `release64-w1.log` lists native root `build/lifecycle-runtime-3015e9d3`. |
| Win32 Debug | 1,305 passed, zero failed, exit 0 inside the watchdog | One-worker startup, drain, routing, child-first and late-create each exited 0. `debug32-w1.log` lists native root `build/lifecycle-runtime-958c3204`. |

| x64 Debug observation | Ordered process evidence |
| --- | --- |
| Post-marker result and pair preparation | In child-first PID 88096, endpoints 4/5 consumed both markers on token 1 by event 110. RenderPrep reported locally prepared at 111. The receiver reported pending at 120, delivered its held result at 121 and logged consumption at 124. Both stop events followed at 132/133, and the DLL unloaded at 144. Each worker destroyed its state on its own thread before join and retirement. |
| Independent work and compiler placement | In PID 13356, events 48–51 show the DXC pixel shader compile on RenderPrep, its fixture hold on endpoint 4/thread 56684, Rendering completing value 36 on endpoint 5/thread 49424, then release of RenderPrep. The process exited 0. |
| Platform first use | In PID 25676, endpoints 4/5 shared provider 3 and dependency 4. Endpoints 15/16 of the replacement Rendering instance reused that provider on dependency 6. Both retired at 184/186 before Platform's preparation at event 201. The controlled cases also exercised unavailable, pending and late dependency outcomes. |
| Pressure, partial starts and required failures | Each active direction admitted eight operations, refused the ninth and settled its eight results. Controlled cases verified retained busy publications, failed wake after publication, external backpressure, post-marker result acceptance and invalid peer traffic rejection. Child-first and late-create passed, and required-worker and required-link failure returned the expected exit 1 with verified retirement. |
| Resource suites and real texture use | `texture-service.log` records 162 passing assertions and `texture-batch.log` records 2,011 including shader cases. The two real Host runs each completed 23 texture cases, 50 sequential asset cases, 32 concurrent operations, 12 filesystem operations and bundle persistence. Their artifacts are in `real-texture/host-1-630kdosl` and `real-texture/host-2-3ku4frxh`. |
| Moved identities and batch placement | In `identity-disposal.log` all five processes exited 0, native root `build/lifecycle-runtime-c3761331`. Audio PID 42884 exercised the public route and repeated test before unload. The service fixture in PID 19816 used the last-slot simulation identity across acquisition, disposal and retirement. Queued batch PID 83264 and inline batch PID 89724 checked execution placement. PID 20380 completed exit disposal, including rejected operations and the 1 MiB save. |
| Host worker configurations and common callbacks | Six real worker-count configurations verified codec execution inline on RenderPrep and on batch runners, plus bootstrap and invalid-setting checks. See `host-workers.log` and `build/host-workers-b40f7eb4`. The combined `--module-preamble` passed 35,489 assertions, including the migrated ambient-thread cases. |

## Final verification and review boundary

All three clean solution builds and all 48 configuration-specific fixture rebuilds exited 0. The compiled Host and test registry probes passed on each architecture/configuration. The final binary checks verified the 23 executable/DLL paths per configuration against the following SHA-256 manifests under `build/render-workers-ordered/`.

| Manifest | SHA-256 of manifest |
| --- | --- |
| `x64-Debug-binaries.sha256` | `2365bdb860c8dbacefcf78786db5108c84a4a46a0dd9ce1200230dad37f36bc2` |
| `x64-Release-binaries.sha256` | `a1f282bb9d001be376c97c27ede74380be51491b825027ba5b4b98e284548361` |
| `Win32-Debug-binaries.sha256` | `1b4cfd0c08428cc8148940a33f445295ff20cb962cbaf6f0e171f76d7590ccd8` |

`builds.log` records build exits. `verified.log` verifies the three watchdog JSON records, 24 full worker lifecycle processes, ten cross-configuration smoke processes, five extra identity/batch/disposal cases and the additional Debug suites and real texture/worker-count flows. The exact 50-file non-documentation delta, source digests, worker headers, line endings and matching Visual Studio project/filter entries also passed verification. The shared index was empty at freeze. The following commands reproduce the checks from the repository root.

```powershell
$python = 'C:/Users/ritch/AppData/Local/Python/pythoncore-3.14-64/python.exe'
& $python ./build/render-workers-ordered/freeze.py
& $python ./build/render-workers-ordered/verify-source.py
& $python ./build/render-workers-ordered/verify.py debug64 extra release64 debug32
git diff --check --ignore-submodules=all
& ./tools/check_line_endings.ps1
```

## Historical evidence

The previous run used worker fingerprint `5b55a41795d8b5c4eda43511efb045eae10d700991b05958ccdff53ee0860f27` on `0855bd28` plus the then-uncommitted Host prerequisite. A byte-for-byte copy of its record is `build/render-workers-ordered/preorder-implementation.md`, SHA-256 `6ef5d6fc6d611fecf8e683aa159a77855a5e3c25fffdc63ba09b3e56b0102d21`. Its 67-input manifest is `build/host-same-module-pipe/freeze2-build-input-delta.sha256`, SHA-256 `0343f2061751111da3515a627f933fc1ba2e8a9be9a91892ebe581c15df17adc`. The one-/two-worker Debug process roots include `1c250d62`, `2762c7b7` and `49ff76be`, with earlier Release and Win32 smoke roots `b44bf7d3` and `788ed9a0`. Those logs and the `build/render-workers-final-*` transcripts describe the old thread numbering.

Earlier in development, the system-only pipe rejected the closing marker after the independent shader, texture and first-use Platform scenarios exercised their domain work. The configured pipe resolved that failure. A prior combined preamble run exposed two test conversations with the old ambient worker identity. Both now select RenderPrep. The committed Host record covers its interface layout and separate transport evidence. [Host implementation and review evidence](host_same_module_pipe_implementation.md)

## Qualification limits

The worker matrix covers the specified Windows configurations. Linux worker runtime, Win32 Release, hosted CI, native display timing, GPU progress and Vulkan remain unqualified by this record. The CPU hold proves independent worker execution. Worker fixture pressure exercises the eight-operation window and controlled output refusal. The Host record covers transport-level capacity and wake-failure semantics. H1/H2, existing Platform/report/schema coverage and the local CI repair retain their earlier evidence boundaries.
