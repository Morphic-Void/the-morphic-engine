# Configured same-module POD pipe

## Implementation boundary

The Host/Framework follow-up uses shared main at `0855bd289e4088876b8ac6d3a94bef072c1c3040`.
The reviewed [worker handoff](rendering_workers_stage1a1_handoff.md) had raw SHA-256
`11f0bcaae0350d827a16f32796ae2b82a72f74142a9ab3369e61fa3e8f71efbe`.
The [Rendering stage design](rendering_vulkan_stage1.md) had SHA-256
`54f69d6f63b0693badaa11c6bea64d94fcce4261a52cf45952ec50b6cced6d16`.
The worker implementation chat owns the concurrent Rendering integration and its
fixtures. It froze its sources for these builds after opting into the public mode.
The [worker implementation record](rendering_workers_stage1a1_implementation.md)
tracks its separate acceptance.

The connect intent selects `connections::EPodAdmission`. Host resolves both addresses
in the current endpoint table and checks exact client identity, module, nonzero
instance, live participation and closure. The requester can nominate two siblings.
The connection record and its two rings retain their mode from construction.
Each endpoint consents to its token and full offer. Its preamble checks the
installed descriptor against that offer before activation. An incompatible
request on the same POD pair returns `configuration_mismatch`.

The active configured route and its outgoing ring use structural type validity.
The receiver interprets the payload and decides which protocol messages to accept.
Default direct pipes, Host channels and the self route retain system-ID checks.
Both direct modes use the existing FIFO, notification, admission guard and
two-sided retirement. A full FIFO leaves ownership with the sender. Once a
publication enters the FIFO, failure to signal the peer reports
`published_wake_failed` and latches endpoint failure.

## Public execution layout

The execution contract remains version 1. The mode follows the intent's final
64-bit field and starts beyond the notification's prior tail padding.
The descriptor checks both guarded sizes when binding a module and admitting a
child descriptor. The source fixture checks the following sizes at compile time
and submits each prior guarded size separately to the real descriptor validator.

| Layout in bytes | Prior x64 | Current x64 | Prior Win32 | Current Win32 |
| --- | ---: | ---: | ---: | ---: |
| Execution intent | 112 | 120 | 104 | 112 |
| Execution notification | 144 | 152 | 144 | 152 |
| Invocation | 208 | 216 | 208 | 216 |

This change affects compiled engine/module interfaces and fixture DLLs. The
bootstrap inventory and stored asset formats retain their existing layouts.

## Reviewed source inputs

The following 17 repository-relative paths comprise this change's source and
maintained tests. The eighteenth path is this evidence record. The fingerprint
is SHA-256 over UTF-8 lines in the order shown, each containing the lowercase
raw-file SHA-256, two ASCII spaces, the path and LF. The record is outside the
digest to avoid self-reference. The source fingerprint at final build freeze was
`ea8b84d3bc7cb400d2650134e28cb81189f07e4e5c33fc4b97d98dcaf7a0555e`.

```text
framework/communications/connection_types.hpp
framework/module/module_execution.hpp
host/runtime/execution/direct_connections.cpp
host/runtime/execution/direct_connections.hpp
host/runtime/execution/direct_endpoint.hpp
host/runtime/execution/module_pipes.hpp
host/runtime/execution/module_preamble_communication.cpp
host/runtime/execution/module_preamble_lifecycle.cpp
host/runtime/host_endpoints.cpp
tests/connection_requests/run_tests.py
tests/connection_retention/run_tests.py
tests/test_suites/CommunicationFacade_test_cases.cpp
tests/test_suites/ConnectionEstablishment_test_cases.cpp
tests/test_suites/ConnectionRequests_test_cases.cpp
tests/test_suites/ConnectionRetention_test_cases.cpp
tests/test_suites/LifecycleRetention_test_cases.cpp
tests/test_suites/ModulePreamble_test_cases.cpp
```

Under `build/host-same-module-pipe/`, `reviewed-inputs.sha256` lists each raw
source digest. `freeze2-build-input-delta.sha256` identifies the 67 changed and
untracked non-documentation inputs across both implementations on this base.
Its SHA-256 is `0343f2061751111da3515a627f933fc1ba2e8a9be9a91892ebe581c15df17adc`.
The ten pre-existing coordinator documents, the worker's source and test files,
and its implementation record remain in their respective owners' scopes.

## Development findings

The first x64 Debug solution rebuild returned 0. The initial focused same-module
case passed 3,398 assertions. After adding deterministic install-mismatch and
failed-wake tests, all four connection groups passed. The combined
`--module-preamble` run returned 1 with 35,456 assertions passing and 33 failing.
All 33 came from two lifecycle service fixture conversations that installed the
old ambient Rendering thread ID. The worker owner migrated those fixtures to
`render_prep` and refroze its sources. The original run is preserved in
`initial-module-preamble.log`. The final build manifest includes that correction.

## Host acceptance cases

- `same-module` uses actual Host request records, preambles, lifecycle lanes and
  rings. A third-party requester nominates two distinct endpoints in one instance.
  It holds one consent, joins a matching reciprocal request, checks conflicts
  before and after activation, and exercises registered local, registered system,
  unregistered local, unregistered system and undefined IDs. The receiver records
  both unsupported IDs independently of transport admission. The test fills all
  1,024 slots, observes busy, drains and retries, then checks the exact receive
  count. A replacement at the old address obtains a fresh token, fresh consent and
  the default policy. The old token cannot submit.
- `distinct-instance` uses the same module ID and different exact live instances.
  `invalid` also exercises different modules, an undefined mode, and structural
  mode with otherwise valid bulk parameters. Existing cases check unavailable,
  version mismatch, closure, pending results and coexistence with bulk.
- `changed-mode` changes just the installed mode after both participants
  consent. The preamble reports lifecycle failure before either endpoint activates.
  `configured-wake-failure` substitutes a notification backed by a controlled
  failing wake target. The actual facade returns `published_wake_failed`,
  the FIFO contains exactly one message and the peer consumes it once.
- `pod-structural-operation` holds a real native worker's admitted operation
  across closure and both quiescence acknowledgements. The backing and pins
  remain live until the worker finishes publication and releases admission.
  The fixture then verifies the retained payload, retirement and allocation balance.

For Linux syntax coverage, the two existing Debug CMake compile databases
(`build/linux-identity` and `build/linux-bundle-clang-debug`) supplied the real
GCC and Clang defines and include paths. `python3 build/host-same-module-pipe/linux-syntax.py`
replaced object emission with `-fsyntax-only` for all ten changed C++ translation
units, including their Host and test target variants. All 14 invocations per
compiler returned 0. The two `*-syntax.log` files contain the full commands and
individual exits. Linux runtime, hosted CI, display and GPU qualification are
outside this evidence.

## Windows process evidence

The x64 Debug Host-level runners completed 19 ConnectionRequests, 20
ConnectionEstablishment, 5 CommunicationFacade and 9 ConnectionRetention processes.
Every process exited 0 and its runner verified the success report. The corrected
`--module-preamble` run passed all 35,489 assertions. Raw console logs and JSON
results are in `build/host-same-module-pipe/x64-Debug-tests/`.

The x64 Release solution and all 16 fixture rebuilds returned 0. Its preamble
suite passed 35,489 assertions. The same-module, distinct-instance and invalid
request cases passed 13,965, 649 and 2,321 assertions respectively. The first
retained-operation invocation exited 2 during argument parsing because the local
evidence runner prefixed its log tag beyond the executable's 48-character limit.
The original CLI output is in `release64-invalid-tag.log`. The same executable
ran the same selector with the shorter tag and passed all 79 assertions, exit 0.
The runner uses the shortened tags for Win32.

Win32 Debug returned 0 for the clean solution, all 16 fixture rebuilds and
all five smoke processes. The preamble, same-module, distinct-instance, invalid
request and retained-operation cases passed 35,489, 13,965, 649, 2,321 and
79 assertions respectively. This also compiled and ran the legacy-size rejection
checks against the 32-bit layout. At release of the build window all 67 build
inputs and the 17-path Host fingerprint matched the recorded freeze byte for
byte. The index was empty, `git diff --check --ignore-submodules=all` returned
0, and all ten coordinator documents matched the first build snapshot.

Each output manifest contains raw SHA-256 for 23 rebuilt executable/DLL paths.
The per-project command logs, the three manifests and `final-verification.log`
are in `build/host-same-module-pipe/`.

| Output manifest | SHA-256 of manifest |
| --- | --- |
| x64-Debug-binaries.sha256 | `986ce48fc30a52eaa52ee1cf50e4a476d71a2bdcf8801a8eebe163222fa2cc0a` |
| x64-Release-binaries.sha256 | `7684c07dd701995e4a1f77d89a3444f3b15b3d8657636177aab751386824a81a` |
| Win32-Debug-binaries.sha256 | `ccb0bdf18c6827821c505e016e7672aa1ce8cd59257c50b203668eb989f1343e` |

The real-DLL runs used x64 Debug and one Host worker. Each process exited 0,
matched its expected exit, and recorded `timed_out: false`. Each case's process
JSON and full ordinal log are under the indicated `build/lifecycle-runtime-*`
directory.

| DLL and case | Runtime / PID | Observations |
| --- | --- | --- |
| Production `MorphicRendering.dll`, `render-workers-startup` | `15ce1336` / 76216 | Instance 2 activated endpoints 4/5 on token 1 at ordinals 72/73. Both consumed their peer's closing marker at 87/89, then the DLL unloaded at 117. Replacement instance 3 activated endpoints 14/15 on token 2 at 169/170, consumed markers at 184/186, and unloaded at 212. Both tokens carried mode 1. |
| Instrumented Rendering DLL, `render-workers-drain` | `1c250d62` / 71024 | RenderPrep and Rendering ran on native threads 79796 and 38896. Each admitted eight fixture operations and reported busy on the ninth. Both settled eight results with zero failures or outstanding work. Pair preparation completed before stops at 115/116. |
| Instrumented Rendering DLL, `render-workers-child-first` | `1c250d62` / 7080 | Endpoints 4/5 activated on token 1. Endpoint 5 held an admitted terminal result at 94. Closing markers were consumed at 103/108. Endpoint 4 was locally prepared at 109. Endpoint 5 reported pending at 118, delivered its held result at 119, and reached zero outstanding at 121. Both stops followed at 130/131, with DLL unload at 142. |
| Instrumented Rendering DLL, `render-workers-late-create` | `1c250d62` / 14116 | The lifecycle checker verified the late-created membership barrier and stop ordering with no active sibling link. |

The fixture DLL compiles the production worker implementation with controlled
operations and gates. The child-first gate delays delivery to the actual worker
callback after the result has reached the preamble. It proves that the receiver
can still settle that obligation after the markers. The controlled worker suite
separately checks terminal handling after either marker and duplicate rejection.
The standalone production DLL run exercises the same Host
facade and rings through replacement. The failed-wake and refused-install cases
use explicit in-process fault injection. They measure the publication and lifecycle
outcomes without requiring an operating-system wake failure.

The worker owner also supplied the x64 Debug one- and two-Host-worker results.
I recomputed its 50-file boundary fingerprint
`5b55a41795d8b5c4eda43511efb045eae10d700991b05958ccdff53ee0860f27`
using the worker record's algorithm. Those 50 paths and the 17 Host inputs
account for the complete frozen build delta. I checked the controlled run's
1,305 passing assertions and the nine process-result JSON files at each worker
count (`1c250d62` plus `2762c7b7` for one, `49ff76be` for two). Each
record matched configuration, worker count and expected exit, with no timeouts.
The two injected failure cases per worker count exited 1 as specified. The
two-worker child-first log (PID 29340) shows pending at 120, delivery at 121
and consumption at 124. The checked filenames, PIDs and exits are recorded in
`worker-record-verification.log`. The worker owner tracks the full worker matrix.

The completed worker evidence record had raw SHA-256
`6ef5d6fc6d611fecf8e683aa159a77855a5e3c25fffdc63ba09b3e56b0102d21`
when cross-checked. Its x64 Release and Win32 Debug controlled logs each report
1,305 passed and zero failed. I also checked the four saved native worker process
JSONs per configuration (startup, drain, child-first and late-create). All eight
exited 0 without timeout against the corresponding rebuilt DLLs. Release
child-first ran as PID 87948 in `b44bf7d3`. Win32 child-first ran as PID
80240 in `788ed9a0`, with pending/delivery at ordinals 114/115 and both stops
at 126/127. These observations concern the configured link; independent worker
integration acceptance belongs to the worker review.

## Reproduction

Run from the repository root in PowerShell. The recorded Windows builds used
MSBuild 18.11.1.51303, SDK 10.0.26100.0 and the native x64 tools. The existing
solution wrapper also runs the repository line-ending check. The local evidence
directory contains `qualify.ps1`, `rebuild-fixtures.ps1`, `test-host.ps1`,
per-project logs and the process exit ledger in `qualification.txt`.

```powershell
& ./tools/invoke_sandbox_build.ps1 -Configuration Debug -Platform x64 -Target Rebuild
& ./tools/invoke_sandbox_build.ps1 -Configuration Release -Platform x64 -Target Rebuild
& ./tools/invoke_sandbox_build.ps1 -Configuration Debug -Platform x86 -Target Rebuild
```

Immediately after each solution rebuild, rebuild each fixture using the same
configuration and project platform (`Win32` for solution platform `x86`).
The project invocation was the following, with `/p:FixtureRole=<role>`
appended for each of the multi-role projects.

```powershell
$msbuild = 'C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe'
& $msbuild "./visual_studio/$project.vcxproj" /t:Rebuild /m:1 "/p:Configuration=$configuration" "/p:Platform=$platform" "/p:SolutionDir=$PWD\" /p:BuildProjectReferences=false /p:PreferredToolArchitecture=x64 /v:minimal
```

| Fixture project | Builds per configuration |
| --- | --- |
| MorphicLifecycleFixture | MissingIdentity, MissingExecution, RenderingFailure, RenderingDisposal, Service, Passive, Executive, ExecutiveAlternative, WorkerPlatform |
| MorphicPumpFixture | Provider, Executive, Replacement |
| MorphicInputPlatform, MorphicInputExecutive, MorphicInputSecondary, MorphicRenderingWorkersFixture | One build each |

The Host suites use the existing bounded subprocess runners. The first loop ran
on x64 Debug. On each smoke configuration the second loop selected same-module
negotiation, distinct-instance rejection, invalid requests, and an operation held
across closure. All three configurations also ran the combined preamble suite.
The local runner gives each selector its own log tag and output directory.

```powershell
$binary = "./build/bin/$platform/$configuration/MorphicTests.exe"
$output = "./build/host-same-module-pipe/$platform-$configuration-tests"
foreach ($group in 'connection_requests','communication_facade','connection_establishment','connection_retention') {
    python "./tests/$group/run_tests.py" --binary $binary --output-directory "$output/$group"
}
foreach ($selector in '--connection-requests=same-module','--connection-requests=distinct-instance','--connection-requests=invalid','--connection-retention=pod-structural-operation') {
    $label = $selector.Substring(2).Replace('=','-')
    & $binary $selector "--log-tag=$label" "--output-directory=$output/$label"
}
& $binary --module-preamble --log-tag=pipe-module-preamble "--output-directory=$output/module-preamble"
& ./tests/module_lifecycle/run_tests.ps1 -Configuration Debug -Platform x64 -WorkerCount 1 -SkipBuild -Cases @('render-workers-drain')
& ./tests/module_lifecycle/run_tests.ps1 -Configuration Debug -Platform x64 -WorkerCount 1 -SkipBuild -Cases @('render-workers-startup')
```

## Independent review

On 5 December 2026, the focused Rendering/Vulkan stage 1 design coordinator
(`01a23cd2-01cb-7973-9aac-bea4720a0b4b`, final review turn
`01a247a8-2f76-7260-8438-ab56b340f25d`) granted scoped implementation
clearance with no actionable findings. The reviewer reproduced both source
fingerprints and the Win32 binary manifest digest, inspected the Host/Framework
delta, and checked the raw replacement and child-first ordinal logs against the
controlled fixture's actual delivery boundary. This disposition covers the
17 listed inputs and this record.

The Host interface owner, Reconfiguration coordinator
(`01a1a120-2e81-7ed0-ab47-2a00ef03bee2`, turn
`01a247a1-af79-7d21-a0d3-d67578aa56b8`), granted scoped implementation
clearance with no actionable findings after verifying the Win32 evidence. The
owner independently matched the 17-file fingerprint and all 67 combined build
inputs, checked the layout and lifetime contracts, and inspected the saved
Windows results, production DLL replacement and two-worker settlement trace.
Both reviews were read-only. The shared build window has returned to the worker
implementation owner.
