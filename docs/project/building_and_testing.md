Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

File:   building_and_testing.md
Author: Ritchie Brannan

# Building and Testing

## Owner-wait regression tests

Public `COwnerWait` contract checks run with the ordinary suite and
`MorphicTests --timed-wait`. Native signal, release and repeated-publication
regressions run separately through a bounded subprocess harness:

```powershell
python tests/owner_wait/run_tests.py --binary build/bin/x64/Debug/MorphicTests.exe --output-directory build/owner-wait
```

On Linux, use `ctest --test-dir <cmake-build-directory> -R '^MorphicOwnerWaitNative$' --output-on-failure`.
Windows CI runs the Python harness in all four build configurations; Linux CTest
runs it in every existing compiler/configuration job. Windows additionally tests
cross-thread message notification and engine notification with message waiting
enabled. These cases require a thread message queue, not a visible window.

Each case runs in a separate process with a 20-second timeout, logs and a JSON
result record. Direct `--owner-wait-native=<case>` selectors are intended for
diagnosis; use the harness for bounded validation. The cases are `signal`,
`release`, `publication`, and, on Windows, `message` and `signal-messages`.
Linux adds `linux-boundaries`, `linux-descriptors`, `linux-deadline` and
`linux-failures`. CMake links syscall wrappers into MorphicTests only.
Unsupported message selectors fail explicitly on other platforms. See the
[coverage reference](runtime_test_coverage.md#owner-wait) for coverage and limitations.

## Package lifetime regression tests

Run the package preparation, terminal/returned distinction, native exit,
subscription and idle AI service cases with the existing MorphicTests executable.

```powershell
python tests/thread_package/run_tests.py --binary build/bin/x64/Debug/MorphicTests.exe --output-directory build/thread-package
```

On Linux, use `ctest --test-dir <cmake-build-directory> -R '^MorphicThreadPackage$' --output-on-failure`.
Both CI matrices run this harness separately from the ordinary suite. Each case
has its own 20-second process watchdog and saved log/JSON result. The diagnostic
selector `--thread-package=<case>` accepts `preparation`, `terminal`, `join-exit`,
`retire-exit`, `shutdown-exit`, `prepare-exit`, `subscription` and `ai-idle`. Use the
harness for bounded validation. See the [coverage reference](runtime_test_coverage.md#package-and-subscription)
for the native TLS gate, scheduling limits and coverage still outstanding.

## Preamble lifecycle retention tests

Run the real-preamble pressure, stale-control and successor-token regressions:

```powershell
python tests/lifecycle_retention/run_tests.py --binary build/bin/x64/Debug/MorphicTests.exe --output-directory build/lifecycle-retention
```

The existing Windows and Linux matrices run this harness separately from the
ordinary suite (`MorphicLifecycleRetention` in CTest). Eight `pod-`/`bulk-`
cases cover `deferred`, `closing`, `retired` and `successor`. A ninth `guard-read`
control must produce the expected native memory fault after its armed marker;
the harness verifies that exit rather than treating any nonzero result as success.
Each subprocess is bounded to 20 seconds. See the
[coverage reference](runtime_test_coverage.md#preamble-lifecycle) for scope and evidence.

## Connection establishment and cleanup tests

Run the bounded real-preamble failure and cleanup harness:

```powershell
python tests/connection_establishment/run_tests.py --binary build/bin/x64/Debug/MorphicTests.exe --output-directory build/connection-establishment
```

Both existing CI matrices run these 20 cases separately from the ordinary suite
(`MorphicConnectionEstablishment` in CTest). POD and bulk cover rejection,
unsupported consent, queued/blocked installation and allocation-failure sweeps.
Two additional POD cases retain a separate requester's success/failure result
across transport retirement. The diagnostic selector is
`--connection-establishment=<case>`; use the harness for its 20-second per-process
watchdog, logs and JSON results. See the
[coverage reference](runtime_test_coverage.md#connection-establishment) for coverage,
fault sensitivity and remaining limits.

## Communication facade regression tests

Run the bounded real-preamble data and closure checks:

```powershell
python tests/communication_facade/run_tests.py --binary build/bin/x64/Debug/MorphicTests.exe --output-directory build/communication-facade
```

Both existing CI matrices run these five cases separately from the ordinary suite
(`MorphicCommunicationFacade` in CTest). The diagnostic selector
`--communication-facade=<case>` accepts `pod-exchange`, `pod-pressure`,
`pod-isolation`, `bulk-first` and `bulk-second`. They cover bidirectional POD
payload/source identity, pressure recovery, Host/direct input separation, bulk
roles and views, and closure while a sibling connection remains usable. Each
process has a 20-second watchdog, log and JSON result. See the
[coverage reference](runtime_test_coverage.md#communication-facade) for fault sensitivity
and limits; these controlled pumped cases do not prove native notification delivery.

## Connection request identity and negotiation tests

Run the bounded request-contract harness:

```powershell
python tests/connection_requests/run_tests.py --binary build/bin/x64/Debug/MorphicTests.exe --output-directory build/connection-requests
```

Both existing CI matrices run its 15 cases separately from the ordinary suite
(`MorphicConnectionRequests` in CTest). The diagnostic selector is
`--connection-requests=<case>`. Cases cover reciprocal consent/result fan-out,
bulk configuration/version conflicts, invalid and unavailable requests,
correlation reuse, delayed delivery, and endpoint-identity replacement for POD
and bulk. Each subprocess has a 20-second watchdog with log/JSON results. See the
[coverage record](runtime_test_coverage.md#connection-requests) for scope,
fault sensitivity and the distinction from full Host registry/DLL replacement.

## Schema service failure and completion tests

The harness runs thirty-three schema cases and seven registered-facility cases.

```powershell
python tests/schema_completion/run_tests.py --binary build/bin/x64/Debug/MorphicTests.exe --output-directory build/schema-completion
```

On Linux use `ctest --test-dir <cmake-build-directory> -R '^MorphicSchemaCompletion$' --output-on-failure`.
Both CI matrices run the harness separately from ordinary tests. The diagnostic
selector `--schema-completion=<case>` accepts `document`, `runtime`, `invalid-schema`,
`limit`, `allocation`, `cancel-before`, `cancel-after`, `full-output`, `lost-before`,
`lost-after`, `acceptance-full`, `departure-before` and `departure-after`.
The retained-input selectors are `retained-document`, `retained-runtime`,
`retained-compose`, `retained-acceptance-full`, `retained-full-output`,
`retained-cancel-before`, `retained-cancel-after`, `retained-lost-before`,
`retained-lost-after` and `retained-rejection`.
The lifetime selectors are `lifetime-multiple-{document,runtime}-{original-first,extra-first}`,
`lifetime-authentication-{document,runtime}`, `lifetime-abandon-{original,extra}`
and `lifetime-isolation-{document,runtime}` (ten concrete cases).
The facility selectors are `facility-pressure`, `facility-cancel-{early,admitted,committed}`
and `facility-exit-{early,admitted,committed}`. The real-module `facility` pump case
covers worker activation, both dispatch modes, cancellation, source disposal and unload.
Each process in the schema harness has a 20-second watchdog and log/JSON results.
The CTest harness limit is 820 seconds for its forty bounded subprocesses.
Log tags use `sc-<case>` to stay within the 48-character limit.
The existing `--schema-process` shared-budget selector is unchanged. See the
[coverage record](runtime_test_coverage.md#schema-service) for native worker gates,
fault sensitivity, the worker queue probe, controlled successor isolation and
the distinction from the complete Host loop.

## Prepared-schema completion and retirement tests

Run the fifteen bounded SchemaPrepare cases with:

```powershell
python tests/schema_prepare/run_tests.py --binary build/bin/x64/Debug/MorphicTests.exe --output-directory build/schema-prepare
```

On Linux use `ctest --test-dir <cmake-build-directory> -R '^MorphicSchemaPrepare$' --output-on-failure`.
Both CI matrices run the harness using the existing MorphicTests/Core build.
The selector `--schema-prepare=<case>` accepts `success`, `invalid-schema`, `limit`,
`allocation`, `full-success`, `full-failure`, `abandonment`, `departure-before`,
`departure-after`, `input-rejection`, `input-retirement`, `lost-before`, `lost-after`,
`retire-lost-before` and `retire-lost-after`. Each process has a 20-second watchdog
and log/JSON results; CTest allows 320 seconds for all fifteen.
See the [coverage record](runtime_test_coverage.md#prepared-schema-service) for
worker gates, acquired-result lifetime checks, full worker-input ring rejection and
retirement retry, and joined missing-completion settlement. Full Host join/drain
ordering remains separate. Queue-growth uncertain publication is obsolete after
the fixed-ring worker conversion. SchemaProcess completion and ordinary
prepared-schema tests remain separate.

## POD and bulk connection retention tests

Run the bounded connection-lifetime harness with:

```powershell
python tests/connection_retention/run_tests.py --binary build/bin/x64/Debug/MorphicTests.exe --output-directory build/connection-retention
```

On Linux, use `ctest --test-dir <cmake-build-directory> -R '^MorphicConnectionRetention$' --output-on-failure`.
Both CI matrices run the eight selectors separately from the ordinary suite.
The diagnostic selector `--connection-retention=<case>` accepts `pod-` or `bulk-`
followed by `quiescence`, `operation`, `terminal` or `exit`. Each quiescence case
checks both acknowledgement orders. Use the harness for the 20-second per-process
watchdog and saved logs/JSON results. See the [coverage reference](runtime_test_coverage.md#connection-retention)
for the controlled endpoint roles, native join checks and remaining gaps.

## Visual Studio layout

Open `MorphicEngine.sln` from the repository root. The engine's project files,
shared items, filters, and policy build target live in `visual_studio/`.
External projects remain under `external/`. Build outputs remain under
`build/`, and the Host's Visual Studio debugger working directory is the
repository root.

On x64 Windows, [Directory.Build.props](../../Directory.Build.props) defaults
C++ projects to the x64-hosted MSVC compiler, linker and librarian, including
when 32-bit MSBuild builds a Win32 target. An explicit
`PreferredToolArchitecture` takes precedence. The target platform still
determines the architecture of the engine and its modules.

All configurations share a Release x64 [policy validator](policy_validator.md#build-integration-and-reports).
Each independent developer build validates once before dependent compilation,
including direct project and fixture builds. [Windows CI](windows_ci.md#policy-validation)
shares the result across build steps within one matrix job.

Foundation uses the `foundation/` directory and `MorphicFoundation`
shared items. It contains reusable mechanisms and abstract identities.
`MorphicFramework` supplies configured catalogues, shared contracts and common
participation implementation. `MorphicCore` imports both shared-item files and
builds one static library per architecture/configuration. Executables, DLLs and
fixtures link that library, preserving separate binary-local registry and
reporting state. Module bindings and local type registrations remain in their
owning projects. Host-private repository, filesystem image, native module and
thread ownership live under `host/`; only Host and the tests compile those subjects.
The policy validator enforces the Foundation and Framework include boundaries.

The same ownership applies to Linux CMake: `MorphicCore` is a position-independent
static library with hidden symbols, linked into every consumer. Its public build
definitions keep consumers on the same Debug/Release diagnostic configuration.
Windows also supports Development and both Win32 and x64. Fixture-role properties
are removed from references to `MorphicCore`; they affect fixture code only.
The static library does not share mutable runtime state between DLLs, and does
not contain Host-private implementation or Basis Universal.

`BasisUniversal` is a separate static library containing the 32 vendor encoder,
transcoder and Zstd source files. Rendering and MorphicTests link the same archive
per architecture/configuration; each retains its own linked vendor state and its
own `rendering/runtime/texture/basis_codec.cpp` adapter. The library does not depend on Core.
`visual_studio/BasisUniversalSettings.props` supplies the archive and both consumers
with the same include path and SSE/OpenCL-disabled, KTX2-Zstd-enabled feature
switches. CMake publishes the equivalent requirements from `BasisUniversal` and
builds its C and C++ sources with position-independent code and hidden symbols.

Core, BasisUniversal and every engine consumer, including MorphicTests and the
fixtures, import `visual_studio/MorphicEngineSettings.props`. It disables compiler exception handling
and defines `_HAS_EXCEPTIONS=0` consistently for the MSVC standard library.
Projects retain explicit `ExceptionHandling=false` declarations for the policy
validator's static project audit, which does not evaluate property-sheet imports.
SuiteUTF already uses both settings. Linux applies `-fno-exceptions` through the
`MorphicEngineSettings` CMake interface target, inherited by Core's consumers and
used by BasisUniversal and SuiteUTF. The standalone policy validator retains
exception support.

After changing project items or Solution Explorer groups, run
`python -B tools/check_vs_filters.py` from the repository root. It checks existing
project/filter pairs in `visual_studio/` for missing C++ mappings, stale or
duplicate items, and undeclared filter names without changing XML. Intentional
virtual groups, root resource entries and projects without filters are allowed.
Pass project or shared-item paths to check specific pairs. Its focused tests run
with `python -B -m unittest discover -s tools/tests -p test_vs_filters.py`.

### Module source organisation

Module binding and local catalogues remain under each module's `module/binding`
and `module/types` directories. AI, Audio, Rendering and Executive expose their
execution descriptors from `runtime/*_execution.cpp/.hpp`; these implement module
execution contexts rather than native thread entry points. Platform retains its
small execution adapter beside its binding export and its domain runtime in
`platform/runtime`.

Host source is grouped by responsibility:

| Directory | Responsibility |
| --- | --- |
| `host/runtime` | Host orchestration, endpoint/ingress integration, cadence, restrictions, maintenance and shared Host protocol definitions. |
| `host/runtime/execution` | Common preamble, client records, channels, direct connections, retained replies and pressure handling. |
| `host/runtime/services` | Routed service operations, provider records and resource borrows. |
| `host/runtime/workers` | Host worker execution, batch runners and worker sizing. |
| `host/assets` | Asset storage/repository and asset-service orchestration, including schema and report operations. |
| `host/module` | Binding ownership and module load/unload/replacement service. |
| `host/threading` | Native thread-package lifetime and launch/wait support. |

`host_endpoints.cpp` and `host_ingress.cpp` implement parts of `CHost` alongside
`host.cpp`. `module_preamble_communication.cpp` and `module_preamble_lifecycle.cpp`
implement parts of `CModulePreamble` alongside `module_preamble.cpp`. These are
source divisions within their existing classes, not new runtime components.

Visual Studio keeps the existing component `include`/`src` grouping and mirrors
the relative source directories beneath it. Test fixture files use their matching
`Tests` subdirectories; Input fixture projects retain their intentional
`acceptance` groups. Lifecycle and Pump fixture projects have explicit filters.
The single-file Schema fixture remains at the project root. The filter checker
verifies correspondence and declared groups; it does not enforce semantic placement.

When moving a file, update its includes, project/filter entries, exact policy
classifications and current documentation links together. Linux CMake extracts its
source lists from the Visual Studio projects, so check that extraction and the
InputPlatform source/filter parity as well. Preserve dated validation paths as
historical evidence. Directory moves alone do not change ABI or stored-data versions.

### Execution test organisation

The [runtime testing audit](runtime_test_instrumentation_audit.md) tracks remaining
coverage and design decisions. The [removal ledger](runtime_test_instrumentation_removal.md)
records the historical removals and preservation of independent tests. Its
[case inventory](runtime_test_instrumentation_inventory.md) maps the original
families to their current replacements.

`ConnectionRetention_test_cases.cpp`, `LifecycleRetention_test_cases.cpp`,
`ConnectionEstablishment_test_cases.cpp`, `CommunicationFacade_test_cases.cpp` and
`ConnectionRequests_test_cases.cpp` hold the focused connection regressions.
Their bounded harnesses run separately from the ordinary suite as described above;
all use the same MorphicTests executable and shared library configuration.

`ModulePreamble_test_cases.cpp` covers the common Host execution machinery and
real module integration. `LifecycleExecution_test_cases.cpp`,
`PumpExecution_test_cases.cpp` and `InputExecution_test_cases.cpp` hold their
respective acceptance-fixture regressions. The ordinary HostPump suite calls
these groups. The removal ledger lists the retired focused selectors.

Shared support includes binding setup and allocation observations in
`tests/support/module_preamble_fixture.hpp` and bounded submission capture in
`tests/support/execution_facade_fixture.hpp`. Domain-specific validation and
custody state remain with each fixture.

Two additional fixture groups run separately from the ordinary suite in Windows
CI. Build MorphicTests and MorphicInputPlatform in the same configuration, then
run locally:

```powershell
$cases = @('platform-execution', 'pump-executive')
foreach ($case in $cases) {
    & .\build\bin\x64\Debug\MorphicTests.exe -t1 "--$case" "--log-tag=fixture-$case"
    if ($LASTEXITCODE -ne 0) { throw "Fixture group failed: $case" }
}
```

CMake registers the portable `pump-executive` selector with the
`execution-fixtures` label:

```sh
ctest --test-dir <cmake-build-directory> -L execution-fixtures --output-on-failure
```

Each group has its own process. `platform-execution` retains the Windows
InputPlatform report-stop checks; its former Host-driven production Platform
lifetime case was removed. Explicit invocation on other platforms reports that
the fixture is unsupported and returns failure. The real Host lifecycle, pump
and Input acceptance harnesses remain separate from these focused groups.

## Vulkan headers

Run `python tools/acquire_vulkan_headers.py` on Windows or
`python3 tools/acquire_vulkan_headers.py` on Linux before building Rendering
or MorphicTests. Use `--offline` to install from a cached, verified archive and
`--verify` to check an existing installation. Both builds verify the same
headers under `build/dependencies/vulkan-headers/include`. The operating
system supplies the runtime loader when an operation requests an instance.

## Shader compiler dependency

Before building, run `python tools/acquire_dxc.py` on Windows or
`python3 tools/acquire_dxc.py` on Linux. This acquires the official DXC
`v1.9.2609` package, checks its pinned SHA-256 and extracts matching headers,
libraries and licence files under `build/dependencies/dxc`. No system-installed
DXC or Vulkan SDK compiler is selected implicitly. CI performs the same step.

Visual Studio selects the x86 or x64 compiler DLL for the target. CMake uses the
Linux x86-64 shared library. Builds copy the compiler beside the executables and
retain package licence texts in `dxc-licences`. Deployment of shader compilation
requires those files; compilation does not require a GPU or graphics device.

The DXC adapter uses the engine's exception-free settings and checked engine
containers for temporary storage. Compiler interfaces return HRESULTs; adapter
allocation failures return explicit engine statuses. The private SPIRV-Reflect
adapter uses a per-operation `CHybridAllocator32` with chained buddy managers
and tracked allocations, with no exception compiler allowance. Initial manager
preparation failure is recoverable; allocation failure during vendor execution
terminates with a best-effort diagnostic. Valid frees reclaim individual
allocations; cleanup auditing and an independent sweep precede result publication.
An invalid free or outstanding allocation prevents schema publication. See the
[reflection checkpoint](../modules/shader_reflection_design.md#initial-adapter-checkpoint).
Ordinary suites include shader compilation and transport cases, so the compiler
must be deployed when running them. See the
[shader design](../modules/shader_compilation_design.md) for request/result use,
defaults and implemented reflection/deferred library work.

## Windows controller dependency

Platform and test builds restore pinned `Microsoft.GameInput` 4.0.306 using
`tools/acquire_gameinput.ps1`. The script verifies the package SHA-256 before
extracting to ignored `build/dependencies/gameinput`; first restore needs network
access. Both Debug/Release and x64/Win32 builds use matching vendor libraries.
The shared build target stages `GameInputRedist.dll`, `GameInputRawInputProxy.exe`
and `gameinput-licences` beside the binaries. Deploy all of these together.
No system installer is run. Microsoft's linked loader may select a compatible
installed runtime; the native smoke establishes runtime availability, not which
deployment location supplied it. Linux uses [direct evdev](../modules/linux_controller_input.md)
without the GameInput package. See the [Linux Host runner](../../tests/input_host/README.md#linux-usb-controllers)
for controlled CTests, windowless native discovery and opt-in USB observation.

On Windows, `MorphicTests --platform-controller-native` checks runtime startup, discovery and
four public pipe lifecycles; ready with zero devices is valid.
`--platform-controller-interactive` runs the 60-second physical harness described
in the [controller contract](../modules/controller_input.md#running-the-harness).

## Test executable

`MorphicTests` is the standalone engine test executable. It is built by default
with `MorphicEngine.sln`; running `MorphicEngine.exe` does not run it. Invoke
`MorphicTests.exe -t1` for the ordinary suites, `-t2` for the moderate harness
work (the default), or `-t3` for the full expensive modes. Test data and log
paths are resolved from the repository, so the executable can be launched from
Visual Studio, the repository root, or its build-output directory.

Every test log name contains the process ID. An optional validated tag can be
supplied for human or automation reconciliation, for example:

```powershell
MorphicTests.exe -t1 --log-tag=parallel-a
```

The runner prints the resulting absolute log-path pattern at startup.
Concurrent invocations therefore remain isolated even when the tag is omitted
or accidentally reused.

Test logs default to `development/logical-roots/test-logs`; non-log test output
defaults to `development/logical-roots/test-output`. Pass
`--output-directory=<path>` to override both locations; logs then use that
directory's `logs` child. Test output filenames retain the process ID and
optional tag.

To clear both default test directories while preserving their root `.gitkeep`
files, run `tools\clean_test_outputs.bat` (PowerShell 7 required). It works from
any current directory and removes nested output directories too. Add `-WhatIf`
to preview the targets. Run it after tests have finished; files still in use can
cause cleanup to fail. Explicit output-directory overrides and isolated harness
directories are not included.

General test output is not inventoried by the development filesystem image.
Host acceptance reads it back through `native:`. Image/cache and bundle-load
checks use a small fixture under `development/logical-roots/dev-workspace/acceptance/`;
its fixed filenames are reused across runs and are outside the cleanup script's
scope. Isolated Host harnesses stage their own copy of this directory.

The shared TGA input fixture is
`development/logical-roots/dev-source/test_input.tga`. The engine's logs use
`development/logical-roots/logs`, and policy-validator reports use its
`policy_validator` child. Run the engine from the repository root with a
[bootstrap configuration file](bootstrap_configuration.md), for example:

```powershell
.\build\bin\x64\Debug\MorphicEngine.exe development/bootstrap/flow-test.cfg
```

The configuration file is the Host's only command-line argument. Its
`log-directory` setting redirects logs; the DLL lifecycle harness selects
`development/logical-roots/test-logs` through generated files.

Set `host-workers=<positive integer>` to request the total number of Host I/O
and conditioning workers; the default is two. One worker handles both roles.
Two workers separate the roles: `bg_file_io` handles all I/O and
`bg_conditioning` handles all conditioning. Requests above the startup limit
are reduced and logged rather than rejected; at most two workers are created.

The limit permits two workers when at least eight logical hardware threads are
reported, and only the single shared worker below eight. The baseline allows for
five main threads (Host, Executive, debug, rendering and audio), accepting
one thread of OS headroom at eight reported hardware threads and two at nine.
Ten or more provide the preferred three threads of headroom. This is a sizing
heuristic without affinity or dedicated processor reservations.

## Linux X11 window acceptance

Install the development dependencies described in [Linux CI](linux_ci.md#x11-window-checks)
in the build environment. The [LP06 adapter](../modules/linux_x11_desktop_input.md)
adds private XI2 and XKB dependencies to the binaries used for headless and
window tests. Run from the checkout with a matching engine and fixture build.
Adapt the path to your build tree. CTest already runs the
headless cases. The following example uses the repository's isolated audio
harness and leaves separate logs for each case.

```bash
b=build/linux-ci
python3 -B tests/audio/run_headless.py python3 -B tests/host_pump/run_x11.py \
  --engine "$b/bin/MorphicEngine" --output-directory "$b/host-pump" \
  --mode isolated --server Xvfb --host-workers 2
```

For a nested server on an authorised X11 desktop, use `--server Xephyr`
instead. Both options require xauth. Disruptive cases run only against a
new private server. To exercise the current desktop, use the following
command in the session owner's environment. Expect temporary windows,
focus changes, movement, resize, maximise, minimise, restore and close.

```bash
for workers in 1 2; do
  python3 -B tests/audio/run_headless.py python3 -B tests/host_pump/run_x11.py \
    --engine "$b/bin/MorphicEngine" --output-directory "$b/host-pump" \
    --mode desktop --host-workers "$workers" || break
done
```

Each run starts the real Host with the pump fixture and Platform. Inspect
`process-result.json` for effective workers and the debug logs for the
established mode and fallback flag. The [qualification record](../modules/linux_host_wait_and_x11_window.md#native-qualification--17-december-2026)
distinguishes verified window behaviour from visual or graphics acceptance.

### X11 display report acceptance

The default Linux pump test clears `DISPLAY` for `platform-report`.
Use [native capture](../modules/platform_report_validation.md#lp05-native-topology--18-december-2026)
for a read-only check on the current desktop. For controlled failure and
recovery, run the same Host consumer on an authenticated disposable Xvfb
or Xephyr server.

```bash
b=build/linux-ci
for workers in 1 2; do
  python3 -B tests/audio/run_headless.py python3 -B tests/host_pump/run_tests.py \
    --engine "$b/bin/MorphicEngine" --output-directory "$b/host-pump" \
    --cases platform-report --isolated-report Xvfb --host-workers "$workers" || break
done
```

The test temporarily withholds a private copy of the child process's
authority file. The existing publication stays readable through the failed
refresh. Check the effective worker counts in the runner output and compare
`refresh.bsd` with `retained.bsd` and `historical-refresh.bsd`. The
[Core audit](../modules/rendering_vulkan.md#lp05-core-audit--18-december-2026)
has separate desktop and headless entry points.

### X11 desktop preparation

On Linux, `"$b/bin/MorphicTests" --platform-input-native` uses the selected
X server to create a private test window. It exercises master pairing,
checked selection failure, reacquisition, baseline replies, keymap refresh
and reselection after simulated master removal. Run it on an authenticated
isolated server. The capture case also requires the isolated harness
to identify its server. It changes focus and checks competing pointer
grabs. The probe does not drive a Host consumer or inject keystrokes.
The ordinary PlatformInput suite also compiles US and German XKB layouts
without a server, so headless test environments need the layout data.
The [LP06 record](../modules/linux_x11_desktop_input.md#implementation-record)
tracks coverage beyond preparation.

## Linux X11 input acceptance

Run the [real Host consumer](../modules/input_host_integration.md) on
a newly created server. Use Xephyr from an authorised X11 desktop or
Xvfb on a headless machine. Install the [test dependencies](linux_ci.md#x11-window-checks)
in the build environment. Start in the repository root and point `b` at
the matching build.

```bash
b=build/linux-ci
for workers in 1 2; do
  python3 -B tests/audio/run_headless.py python3 -B tests/input_host/run_tests.py \
    --engine "$b/bin/MorphicEngine" --output-directory "$b/input-host" \
    --source x11-isolated --server Xvfb --host-workers "$workers" || break
done
```

The runner creates the server with a private cookie. It checks that
the server rejects unauthenticated clients and verifies the connected
peer before using XTEST. The one-worker run also checks competing grabs.
After cold report acquisition the runner samples idle CPU, then exercises
resize and ordered input during a display refresh. The live acquisition is
saved as `window-refresh.bsd`.
Only the isolated mode drives input. Do not run an injector on a user's
desktop.

For a passive run on a real X11 desktop use `--source x11-passive` in
place of `--source x11-isolated --server Xvfb`. Add `--fullscreen` for a
full-screen windowed request. Expect temporary windows. These runs check
acquisition and retirement without supplying input. See the [LP06 evidence](../modules/linux_x11_desktop_input.md#implementation-record)
for what each mode establishes.

Use `--source x11-physical` only during a manual session on the intended
desktop. For 60 seconds the terminal shows focus, counts of text, edits
and button events, scroll totals and cancellations. Try changing layouts,
using dead keys and AltGr, switching focus and minimising and restoring
the window. The runner does not record typed characters. Review physical
behaviour separately from the automated pass result.

## Audio acceptance and headless Linux

The normal Executive now runs Rendering tests, then loads `MorphicAudio` and
requests its finite tone test, then continues the existing acceptance cases.
This can produce a five-second middle-C tone on the selected output. Loading the
Audio module alone does not open a device. Ordinary `MorphicTests -t1` Audio
checks use generated buffers and fake output; they never open a real device.

Linux builds require `pkg-config`, libpulse and libasound development files
(`libpulse-dev` and `libasound2-dev` on Ubuntu). The default route needs a
reachable PulseAudio or PipeWire-Pulse server. Connection or configured output failures fail the
request. Successful enumeration with zero sinks skips one test and lets
acceptance continue. Audio does not start a server or fall back to ALSA.

To select ALSA explicitly, set `MORPHIC_AUDIO_ALSA_PCM` for the Host process
to the exact playback PCM name (1–255 bytes). Audio reads the selection at
execution creation. An empty name, an unsupported format or an unavailable
named device fails the request. Unset the variable for PulseAudio.

The [native Linux listening check](../modules/audio_module_validation.md#native-linux-hdmi-listening-test)
used the desktop audio session. For silent headless acceptance, make the
`pulseaudio` executable available on `PATH` and run:

```sh
python3 tests/audio/run_headless.py ctest --test-dir build/linux-ci --output-on-failure
```

The wrapper clears any inherited ALSA selection for its children,
starts a private PulseAudio server with no sinks or sources, sets
`PULSE_SERVER` and stops that server after the run.
Host acceptance therefore exercises genuine absence. A separate CTest,
`MorphicPulsePlayback`, selects its own private sockets to check connection
failure, zero sinks and a 44.1 kHz virtual sink. `MorphicAlsaPlayback`
selects only the private null PCM in `tests/audio/private-alsa.conf`.
These fixtures leave the desktop server unchanged. Linux CI uses this
same path. Only run Host acceptance
without the wrapper for a deliberate listening session. See the
[Audio implementation and validation record](../modules/audio_module_validation.md)
for the distinction between submitted frames and listening evidence.

## Sandboxed Windows builds

Windows sandboxing can prevent MSBuild's SDK locator and native file tracker
from inspecting per-user directories. It can also expose both `PATH` and
`Path`, which .NET Framework build tasks reject when launching the compiler.
Use the repository helper to select an installed Windows SDK explicitly,
disable file tracking, and normalise the child-process environment:

```powershell
.\tools\invoke_sandbox_build.ps1 -RunTests -TestMode 1
```

The helper defaults to `Debug|x64`, discovers the newest installed Windows SDK
and MSBuild executable by numeric version, and uses the same development test-log
and test-output roots. It reports the selected MSBuild path/version and tool host
architecture. Installation directory names are not version ordering: `2022`
would sort ahead of the newer Visual Studio `18` directory as text.

On 64-bit Windows the helper explicitly selects the x64-hosted compiler and linker through
`PreferredToolArchitecture=x64`, including when building x86 targets. This avoids
the sandbox failure observed with x86-hosted PDB tools (`LNK1101: incorrect
MSPDB140.DLL version`) despite matching installed DLL versions. It does not change
the project toolset, target architecture or debug-information settings.

Configuration, platform, SDK version, MSBuild path, test mode, and log tag can all be
overridden through the script parameters. Because sandbox-safe file tracking is
disabled, a build invocation recompiles sources rather than relying on
MSBuild's tracked inputs.

The helper first runs `tools/check_line_endings.ps1`. This verifies the
effective Git attributes, rejects mixed or incorrectly checked-out line
endings, and requires a final newline in every non-empty tracked text file. It
can also be run directly from PowerShell when checking a working tree without
building.

## Acceptance and lifecycle harnesses

The portable Host-pump harness is `tests/host_pump/run_tests.ps1` on Windows and
`tests/host_pump/run_tests.py` through CTest on Linux, with one and two requested
workers. It loads real DLL/SO fixtures and the Platform shell without opening a
window. Ordinary tests cover deterministic borrow, notification, restriction,
maintenance and window-runtime behaviour. See the
[Host foundation](../modules/host_pump_foundation.md) and
[first-window evidence](../modules/platform_first_window.md#implementation-evidence-4-november-2026)
for the delivered coverage and checkpoint-specific limits.

The default pump runs reject incompatible invocation and progress layouts and
a competing native owner. Linux also runs `linux-owner`, `linux-malformed`
and `linux-failed`. The [descriptor fixture](../modules/host_timed_wait.md#lp03-validation--16-december-2026)
uses a private pipe in an isolated child with stdin reserved for fd 0.
It needs no display. To run just these cases against an existing Linux build
with the usual headless audio environment, use the following command from the
repository root. Set `build` to the CMake build directory.

```bash
python3 -B tests/audio/run_headless.py python3 -B tests/host_pump/run_tests.py \
    --engine "$build/bin/MorphicEngine" --output-directory "$build/host-pump" \
    --host-workers 2 --cases linux-owner linux-malformed linux-failed
```

The default pump cases include `ordered-unload` and `ordered-shutdown`, which
check coordinator-owned child stop order through real modules. To run just these
against already-built Host and pump fixtures:

```powershell
python tests/host_pump/run_tests.py --engine build/bin/x64/Debug/MorphicEngine.exe --output-directory build/ordered-shutdown --host-workers 1 --cases ordered-unload ordered-shutdown
```

See the [ordered-shutdown coverage](runtime_test_coverage.md#ordered-shutdown)
for assertions, fault sensitivity and remaining gaps.

Windows native acceptance is explicit: `tests/platform/run_native.py` exercises
the real adapter in process, while `tests/host_pump/run_tests.py --native` runs
move/size/menu scenarios through the real Host and loaded Platform DLL. These
tests require a desktop session, may move the pointer, and are excluded from
ordinary/headless runs. A harness timeout terminates an isolated process; it is
not proof of safe runtime unwind. The Windows CI matrix also runs controlled
Vulkan checks for DPI-only changes, zero surface extent and capability changes
at a fixed window size. These checks require no desktop.

The Executive runs 73 sequential and 32 concurrent acceptance operations
across raw, baked-document, JSON, TGA and LDR/HDR texture asset services, followed
by filesystem checks and a bundle bake/reference/save/close/reload flow. The standalone DLL
lifecycle harness, `tests/module_lifecycle/run_tests.ps1`, builds real module
fixtures and checks bootstrap, replacement, shutdown, asset disposal and bundle
lifetimes, including queued and inline batch borrowers. See
the [asset](../assets/asynchronous_asset_services.md) and
[module](../modules/asynchronous_module_lifecycle.md) references for details.

The [private lifecycle inventory](../../tests/module_lifecycle/modules.json)
selects `MorphicAI` for the `ai` role. The development inventory and production
Executive leave AI unloaded. Run the [Stage 1 fixture](../../tests/module_lifecycle/ai_lifecycle.py)
on Windows with `./tests/module_lifecycle/run_tests.ps1 -Cases ai-lifecycle`.
On Linux run `ctest --test-dir <build> -R '^MorphicAILifecycle' --output-on-failure`.
The fixture verifies three activations, two explicit unloads and normal shutdown
with the last instance active. With readable Host logs, the harness retains
`ordered.log` and `process-result.json` in the directory it prints. The
separate `ai-idle` package case checks the service wait and wake.

Requested batch-runner counts remain subject to Host's hardware budget.
`bundle-batch-stop` explicitly skips its queued-cancellation workload when the
effective count is zero, while still checking clean Executive teardown. With a
runner available it requires the active borrow to settle before join/retirement.
The existing `batch-exit` case likewise reports an unavailable-runner skip;
ordinary bundle and batch cases continue exercising their inline fallback.

After building, `tests/host_workers/run_tests.ps1` checks invalid bootstrap settings,
default/shared/dedicated-worker acceptance, reduction diagnostics and worker
lifetime. Both scripts accept `-Configuration` and `-Platform`; the lifecycle
harness also accepts `-WorkerCount` to exercise transitions with a shared worker
or a dedicated conditioning worker. Both harnesses stage an isolated development
filesystem under `build/`, retaining its logs and output for inspection without
inventorying accumulated output from other runs.

Intentional rejection scenarios still produce error-level diagnostics. The Host
acceptance harnesses share `tests/support/host_expected_diagnostics.json` and
require each expected error exactly once, with its source, text and scenario
interval checked across the event and direct logs by incident ID. Unexpected,
duplicate or missing errors fail acceptance. The lifecycle harness separately
checks its deliberate bundle failures, service failures and assertion counts.
Required acceptance markers and codec entry breadcrumbs use the enabled `info`
level in Debug and Release. Per-texture progress uses `detail`; the Windows Debug
harness checks those records, while both platforms verify execution routing from
the codec breadcrumbs' producer identity in every configuration. Lifecycle load
failures are matched as specific errors, separately from contract assertions.
The debug-service suite verifies filtering and explicit immediate delivery.

Windows CI builds Debug/Release on x64 and x86. Every configuration runs ordinary
suites, plus Lifecycle, Pump and Input acceptance with one and two requested workers,
including all eleven Input cases (`work-pressure` and `load-smoke` included).
The Host-worker harness and focused execution fixture regressions also remain
enabled in every configuration. Debug x86 has a [75-minute job limit](windows_ci.md)
after the full suite exceeded 60 minutes. Other Windows jobs retain 45 minutes.
Production deadlines and test thresholds are unchanged. The LP05 jobs
exercise combined Vulkan audit replay and [inspect acquired reports](../../tests/host_pump/inspect_reports.ps1)
after both pump runs. Release jobs use the opposite reader architecture.
Desktop comparison depends on CCD discovery in the hosted session.
Diagnostics include the isolated Host-worker and lifecycle logs and output.
[Linux CI](linux_ci.md) runs GCC/Clang Debug/Release builds, ordinary suites and
the normal Host acceptance flow with one and two requested workers through CTest.

The [messaging closeout validation record](linux_ci.md#messaging-consolidation-closeout-20-october-2026)
distinguishes local validation of the messaging commits from the latest hosted
Windows/Linux runs. Hosted success applies to the run's checked-out revision;
local commits require a push before those workflows can validate them.

The separate direct TGA round-trip helper is compiled into `MorphicTests` as a
manual test but is intentionally not registered or invoked.

Reflection allocator fatal failures are tested only in disposable child processes:

```powershell
python tools/tests/test_reflection_arena_fatal.py --binary build/bin/x64/Debug/MorphicTests.exe --output-directory build/reflection-arena-fatal
```

On Linux, `ctest --test-dir build/shader-linux -R MorphicReflectionArenaFatal
--output-on-failure` runs the same harness. It injects failure when adding a buddy
manager or allocating the tracked index/payload. It also checks oversized
requests and `calloc` size overflow,
requiring the expected fatal exit and matching panic fields. Every invocation
retains logs and captured output in
a fresh UUID directory, so previous logs cannot satisfy a new run. Do not invoke
the `--reflection-arena-fatal` test executable switch in the ordinary runner.
The ordinary suites cover recoverable initial preparation failure, alignment and
zeroing, mixed buddy/tracked storage, chain growth, valid reclamation,
interior/foreign/double frees, cleanup omissions, audit failure preventing schema
publication, captured-context isolation, nested/concurrent routing and fallback
reclamation. Reflection cases also cover sparse IDs, nested/shared types, source
replacement and continuations, generated large shaders, oversized preflight
storage and invalid root references. Structural arena sizing, bump reservation
and aggregate estimated-working-memory admission are no longer production
contracts; reflection retains explicit artifact/count/depth/result and individual
allocation limits without an aggregate reflection memory cap.
