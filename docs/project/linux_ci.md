Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

# Linux CI

`.github/workflows/linux-ci.yml` runs four x64 builds: Debug
and Release with GCC and Clang on Ubuntu 24.04. Pushes, pull requests, and manual
dispatch trigger it independently of Windows CI. Each job configures CMake, builds the
engine, modules, policy checker, and tests, then runs the ordinary `-t1` suites
and the real Host asset, texture, filesystem and bundle acceptance flow through
CTest if the build succeeds. Host acceptance requests one and two workers in
separate runs and checks the effective count against the hardware limit.

All four jobs must pass for the workflow to succeed. Build, policy, and test
failures fail the job and workflow. Read the stage results for each compiler and
configuration in the run summary and job logs. Later build/test stages are
skipped when their prerequisites fail; the other matrix jobs continue to run.
Requiring these checks before merging is controlled separately by the repository's
branch protection or ruleset settings.

Each job attempts to upload seven-day diagnostics artifacts even after a
failure: tool versions, source-extraction test results, configure/build/test
logs, generated source manifests, compile commands, CMake configuration logs,
CTest logs, test output, Host acceptance diagnostics, and policy reports. Checkout/setup failures may occur
before these files exist.

## Rendering workers

Run `ctest --test-dir <build> -R '^MorphicRenderingWorkers' --output-on-failure`
after a full build. The controlled test and two headless Host tests use the
[worker fixtures](../../tests/rendering_workers). Each Host test exercises
[nine process cases](../modules/linux_x11_vulkan_rendering.md#worker-process-cases)
with one or two requested background workers. The two Rendering service
threads are separate from this count. Check the effective count in the
per-process results under `rendering-workers/` in the build or CI artifact.
The independence case needs the pinned DXC library. These tests require
neither a display nor a Vulkan device.

## Controlled Vulkan pipelines

`MorphicVulkanPipelines` runs the [controlled shader, pipeline, compute
and peer cases](../../tests/vulkan_audit/pipeline_runner.py) in separate
processes. Use `ctest --test-dir <build> -R '^MorphicVulkanPipelines$' --output-on-failure`.
Each case has a 90-second watchdog. Six cases deliberately keep parents
alive after a failure and require exit 23 with their own passing summary.
The rest require exit zero. CI retains the case logs and `results.json`
under `logs/vulkan-pipelines`. See [hardware compute](../modules/linux_x11_vulkan_rendering.md#fixed-pipelines-and-compute)
for the separate RADV procedure.

The workflow also runs `--suite session-controlled` through the
[Vulkan runner](../../tests/vulkan_audit/run_tests.py). Window cases
use isolated Xvfb. The `session-native` case in that controlled list
uses a test dispatch inside MorphicTests. The separate
[physical baseline](../modules/linux_x11_vulkan_rendering.md#strict-presentation-baseline)
uses the `session-native` suite with MorphicEngine. See
`logs/vulkan-sessions` in the CI diagnostics.

## Linux controllers

CTest runs [six controlled Host cases](../../tests/input_host/README.md#linux-usb-controllers)
with one and two requested workers. Use
`ctest --test-dir <build> -R '^MorphicInputHost-evdev-' --output-on-failure`
to select them. The cases supply empty discovery, a denied open or four
devices through controlled calls. They require no input permissions or
display. Native discovery and witnessed USB input are separate local checks.

## X11 window checks

The Linux build needs system XCB and XKB development files. On Ubuntu
use `pkg-config`, `libxcb1-dev`, `libxcb-xinput-dev`, `libxcb-xkb-dev`,
`libxkbcommon-dev`, `libxkbcommon-x11-dev`, `libxcb-randr0-dev` and
`libxcb-dri3-dev`. CI also installs
`xkb-data` for layouts and `libx11-data` for Compose tables.
Platform, the Input Platform fixture and MorphicTests link the [native adapter](../modules/linux_x11_desktop_input.md#portability-and-dependencies)
privately, including [display reporting](../modules/linux_x11_display_reporting.md#session-and-topology).
MorphicRendering links only the base XCB library for its
[private verification connection](../modules/linux_x11_vulkan_surfaces.md#private-xcb-verification).
The isolated Xvfb checks exercise reply scheduling, identity, surface
retirement, device reuse and session refresh with controlled Vulkan calls.
The shared libraries must be installed even on headless hosts. A server
and server-side DRI3 support are optional for engine startup.
The pump consumer fixtures use XCB to verify the window independently.
Host, Foundation and Framework have no XCB dependency.

Desktop acquisition requires XInput 2.1 or newer and XKB on the server.
A server without either extension can still host a window.

`MorphicX11Headless` runs through CTest with missing and invalid display
names. Each CI job also runs [isolated X11 acceptance](../../tests/host_pump/run_x11.py)
using Xvfb and xauth, requesting two workers. Its private test manager can
delay mapping or destroy the test window. The runner only suspends or
terminates a disposable server it started. The CI diagnostics include
`logs/x11.log` and per-case results under `host-pump`. See the
[desktop instructions](building_and_testing.md#linux-x11-window-acceptance).

Each job also exercises [report failure and recovery](building_and_testing.md#x11-display-report-acceptance)
with one and two requested workers. See `logs/display-x11-1.log`,
`logs/display-x11-2.log` and the saved publications under `host-pump`.
Controlled combined audits replay RandR and Windows observations in both
CI workflows. Each also checks [Win32 and XCB profile replay](../modules/linux_x11_vulkan_surfaces.md#windowless-audit-and-replay)
without a Vulkan driver. The [Core audit](../modules/rendering_vulkan.md#lp05-core-audit--18-december-2026)
and [native surface checks](../modules/linux_x11_vulkan_surfaces.md#native-device-and-close-fixtures)
run separately on the RADV workstation.

For [X11 desktop input](building_and_testing.md#linux-x11-input-acceptance),
CI also installs `libxcb-xtest0` and `x11-xkb-utils`. The independent Python
test client loads XTEST only for an authenticated isolated server. No
engine binary links it. Each job requests one and two Host workers in
separate production Platform runs on Xvfb. Inspect `logs/input-x11-1.log`,
`logs/input-x11-2.log` and the per-run `input-host` directories. Check
`effective_workers` in `report.json` when the processor limit caps a
two-worker request.

## Build definitions

The Visual Studio solution remains the Windows build entry point. The
root `CMakeLists.txt` supports Linux-only, single-configuration Debug and Release
builds for GCC and Clang. It does not replace or rewrite Visual Studio files.

At configuration time, `tools/cmake_sources.py` reads each target's `.vcxproj`
and follows shared `.vcxitems` imports and the recognised engine and Basis settings
property sheets. It writes source manifests into the build directory. CMake
watches the input project files and extractor so edits
cause reconfiguration on the next build. No generated manifests are committed.

`MorphicCore` is a static library containing Foundation and Framework, including
the concrete SYSTEM owner-operation table. Its Visual Studio project owns both
shared imports; consumers reference the library and compile only their own sources.
CMake builds the library once per configuration with position-independent code
and hidden symbols. Each final executable/DLL retains separate runtime state.
The target supplies public include roots and configuration definitions; consumers
continue to use explicit `framework/...` includes.

Foundation uses the `foundation/` directory and `MorphicFoundation` shared-item name.
All Foundation and Framework implementations are contributed by those imports;
Host-private module binding, filesystem image, thread ownership and configuration
substitution are explicit sources only in Host and the test executable.

The extractor handles unconditional source entries, relative paths, and the
`MSBuildThisFileDirectory` and `ProjectDir` path prefixes used by this repository.
It rejects conditional source selection, unrecognised per-file compile metadata, wildcards,
unknown path variables, unrecognised custom imports, missing files, paths
outside the repository, and shared-import cycles. It does not evaluate arbitrary
MSBuild logic or translate compiler settings, include paths, target types, or
project dependencies; those are explicitly defined in CMake and must be reviewed
when their Visual Studio equivalents change. The DXC exception accepts
only the reviewed metadata for `shader_compiler.cpp` in Rendering,
RenderingWorkersFixture and Tests.

Foundation and Framework sources are compiled once into `MorphicCore`, matching
the Visual Studio ownership. Linux symbols default to hidden visibility, with module
entry points exported by the existing platform macros. Engine targets and
the BasisUniversal and SuiteUTF libraries disable exceptions through the
`MorphicEngineSettings` interface target. Core propagates this requirement to its
consumers. The policy checker retains
exception support and does not link that settings target.
GCC builds also use `-fno-gnu-unique` for Core, its consumers, BasisUniversal and
SuiteUTF. GNU-unique template statics can otherwise keep a retired module loaded despite `dlclose`,
preventing a later binding from receiving fresh module-local state; see
[GCC's code-generation options](https://gcc.gnu.org/onlinedocs/gcc/Code-Gen-Options.html).
The `BasisUniversal` static library compiles the vendor encoder, transcoder and
Zstd C source once. Rendering and MorphicTests link it and inherit its Basis
include path and SSE/OpenCL-disabled, KTX2-Zstd-enabled definitions, matching
the Windows build. Exception flags apply only to C++; both C and C++ symbols
retain hidden visibility inside each final binary. The archive also propagates
`--exclude-libs` for itself, preventing Zstd's explicit export attributes from
exposing its API through a consumer. The engine's codec adapter and vendor
initialization state remain binary-local.
The policy checker runs before engine target compilation and policy errors
stop the build.

Each production target adds its own module root for module-relative includes.
MorphicTests adds the Host, Executive, and Rendering roots because it compiles
sources and consumes headers from those modules. Its build-selected LOCAL
catalogue still comes from `tests/environment`; the Host catalogue comes from
`host/module/types`. Cross-module includes retain their repository-relative
prefixes. These include directories are maintained explicitly in both CMake
and the Visual Studio projects.

CTest also runs `MorphicPolicyIncludes`, exercising the policy checker's
module-relative resolution, catalogue-name collisions, explicit cross-module
paths, missing includes, and ambiguity diagnostics. It also rejects forbidden
Foundation and Framework dependencies through relative, absolute, ambiguous and
symbolic-link paths, including angle operands with system-header permissions.

Debug and Release use the same engine build definitions as their Visual Studio
counterparts. Debug enables development checks and information level 3;
Release disables development checks and uses information level 1. CMake's
standard Release flags enable optimization and define `NDEBUG` for all targets.

The module filenames are `MorphicExecutive.so` and `MorphicRendering.so`,
without a `lib` prefix. They are Linux ELF shared libraries loaded with `dlopen`.
Shared bootstrap and manifest files expand `${module_extension}` at configuration
read time; C++ request producers use the platform module filename helper. Module
requests and filesystem entries retain complete filenames. Old `.dll` build
outputs are excluded from Linux module discovery; there is no legacy fallback.
CTest runs `tests/texture/run_tests.py` against the engine
with a fresh filesystem for each worker count, exercising LDR/HDR conditioning,
bundle bake/reference/save/close/reload and clean rendering shutdown. Ordinary
suites include bundle format, construction, lifetime and real-worker request
tests. The separate Windows DLL lifecycle harness is not included.

## Running locally on Linux or WSL

Install Git, Python 3.10 or newer, CMake 3.22 or newer, Ninja, GCC, and Clang.
On Ubuntu, the build tools can be installed with:

```sh
sudo apt-get update
sudo apt-get install build-essential clang cmake ninja-build python3 pkg-config \
  libpulse-dev libasound2-dev \
  libxcb1-dev libxcb-randr0-dev libxcb-dri3-dev libxcb-xinput-dev libxcb-xkb-dev \
  libxkbcommon-dev libxkbcommon-x11-dev \
  xkb-data libx11-data
```

The isolated Audio checks also need the standalone `pulseaudio` daemon on
`PATH` and its matching `module-native-protocol-unix` and `module-null-sink`
modules. On a PipeWire desktop, keep the existing audio service running.
Use a private PulseAudio installation or launcher on the test shell's `PATH`
that lets the daemon find its own modules. The fixture starts and stops
its own servers.

From a checkout with the SuiteUTF and Basis Universal submodules initialized:

```sh
python3 -B -m unittest discover -s tools/tests -p test_cmake_sources.py -v
cmake -S . -B build/linux-gcc -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++
cmake --build build/linux-gcc --parallel 2
python3 tests/audio/run_headless.py ctest --test-dir build/linux-gcc --output-on-failure --no-tests=error
```

The [Audio fixture](building_and_testing.md#audio-acceptance-and-headless-linux)
isolates Host acceptance from the desktop. `MorphicPulsePlayback` also
exercises a disconnected socket and a private virtual sink.
`MorphicAlsaPlayback` loads an isolated ALSA configuration containing
only a null PCM. Neither test requires an audio device.

For Clang, use a separate `build/linux-clang` directory and
`-DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++`. For Release, choose a separate build directory
(for example, `build/linux-gcc-release`) and use `-DCMAKE_BUILD_TYPE=Release`.
Run each following command only if the preceding command succeeded. The builds
use the current working-tree files, including
uncommitted changes. GitHub uses the revision checked out for the workflow.

Build products stay in the chosen build directory. Policy reports are written
under `development/logical-roots/logs/policy_validator`; ordinary test logs and
outputs use the build directory's `test-output` child. The module test finds
the executive library next to the `MorphicTests` executable in `bin`.
Each Host acceptance run stages a fresh directory under `host-acceptance`,
retaining the console output, engine logs, bootstrap file and generated assets.

## Local validation

### Messaging consolidation closeout, 20 October 2026

The [messaging consolidation](completed_milestones.md#message-and-ownership-consolidation)
is committed through `3db76d6`. CMake already selects separate Host and ordinary-test
LOCAL catalogues through target-private include paths; source extraction follows
the updated Visual Studio shared items. `MorphicOrdinary` includes the message
helper, ownership, type-identity and completion-protocol tests. No workflow change
is required to pick up this work.

Local validation of `3db76d6` passed on Ubuntu 24.04 in WSL with GCC 13.3 and
Clang 18.1, both Debug and Release. Each configuration built the engine, modules,
policy checker and tests, then passed all three CTest entries: ordinary suites
and Host acceptance with one and two requested workers. The five source-extraction
tests also passed. Policy checks reported zero errors and warnings.

Configure, build and test logs are in `build/messaging-closeout/`. The reused
build directories are `build/linux-identity` (GCC Debug),
`build/linux-identity-release` (GCC Release), `build/linux-bundle-clang-debug`
(Clang Debug) and `build/linux-texture-clang-release` (Clang Release); their CTest
and Host acceptance directories retain the detailed output. Windows
Debug/Release x64/Win32 results for the same implementation are recorded in the
[completion milestone](completed_milestones.md#message-and-ownership-consolidation)
and were not repeated for this documentation-only closeout.

The Windows workflow covers Debug/Release on x64/x86, ordinary suites, Host-worker
acceptance and all lifecycle cases with one and two requested workers. Linux
covers GCC/Clang Debug/Release, ordinary suites and Host acceptance with one and
two requested workers. The Windows-specific lifecycle harness remains outside
Linux CI; the two platforms do not claim identical integration coverage.

Hosted status was checked on 20 October 2026: all four
[Windows jobs](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/39409579737)
and all four [Linux jobs](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/39409579727)
passed at remote `main` revision `060791b`. That revision precedes the messaging
commits. These hosted results do not validate `3db76d6`; confirmation of that
revision requires the user's push and subsequent workflow runs.

Compiler warnings observed during this check are recorded separately from policy
validation: Clang reports the existing out-of-range comparison in
`schema_declarations.cpp:84`; GCC Release reports a potential null-destination
write in `BakedDocument_test_suite.cpp:1707`. The latter fixture proceeds to
`memset` after non-fatal allocation expectations. That test source is unchanged
by messaging consolidation. No warning suppression or production change was
introduced as part of this documentation closeout.

The separate follow-up commit `8ed19f1` removes the redundant schema comparison
and guards test setup failures and buffer writes. GCC Release and Clang Debug
builds passed without either warning; both configurations passed all three CTest
entries. Policy, whitespace and line-ending checks also passed. Follow-up build
and test logs are in `build/warning-fixes/`.

### Bundle integration and review corrections

The [bundle completion record](completed_milestones.md#bundle-assets-and-virtual-bindings)
records the 12 October GCC/Clang Debug/Release validation and the 13 October
GCC Debug revalidation after the architectural corrections. Those are local WSL
results; they do not establish hosted CI execution. Clang retains the existing
`schema_declarations.cpp` comparison warning.

### Texture integration follow-up, 10 October 2026

GCC 13.3 Debug and Clang 18.1 Release on Ubuntu 24.04 in WSL passed the
updated build, ordinary suites and Host texture acceptance. Each Host run
completed 71 sequential asset cases (including 23 texture cases), 32 concurrent
saves and 12 filesystem cases, with clean rendering shutdown. The ordinary
`TextureService` suite passed all 39 admission/disposal checks. Source-extraction
tests and policy checks also passed. These are local results; the updated
four-job hosted matrix has not yet run.

### Initial portability validation

With SuiteUTF revision `fc51720c5ec3f1c0fd2face660f5fc6919ae1288`, the engine,
modules, policy checker, and ordinary tests pass the following local checks:

| Platform | Compiler | Configuration | Build, policy checks, and `-t1` |
| --- | --- | --- | --- |
| Ubuntu 24.04 in WSL, x64 | GCC 13.3 | Debug | Passed |
| Ubuntu 24.04 in WSL, x64 | GCC 13.3 | Release | Passed |
| Ubuntu 24.04 in WSL, x64 | Clang 18.1 | Debug | Passed |
| Ubuntu 24.04 in WSL, x64 | Clang 18.1 | Release | Passed |
| Windows, x64 | MSVC v143 | Debug | Passed |

Validation used a snapshot of committed engine source plus the portability
fixes and the updated SuiteUTF revision, excluding unrelated in-progress schema
work. The source-extraction tests and workflow syntax checks also passed during
CI setup. Hosted Linux runner results still need to be confirmed after push.

Separate local engine acceptance runs passed for both Debug compilers and GCC
Release. Clang Release completed the 48 sequential and 32 concurrent asset
operations, then exited with code 1 during the filesystem image exercise on
one run; three subsequent runs passed and exited cleanly. The cause of this
intermittent failure was unresolved at that stage. Those historical engine
acceptance runs were separate from the original CI ordinary test suites;
the workflow now includes the isolated Host acceptance harness described above.

The initial build exposed non-portable attribute placement in SuiteUTF and
Core declarations. SuiteUTF's update addresses its compatibility issues; the
engine fixes move `[[nodiscard]]` before declaration specifiers, explicitly
include `<cstring>`, correct two Windows platform guards, use standard C++17
aligned allocation in the queue/ring tests, and make bounded TGA header byte
conversions explicit. The existing ordinary suites, including transport and
image tests, were run without changing the test runner or its registered suites.
