Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

# Windows continuous integration

The workflow in `.github/workflows/windows-ci.yml` runs on pushes, pull requests,
and manual dispatch. It builds `MorphicEngine.sln` on GitHub-hosted
`windows-2022` runners using Visual Studio 2022 and the projects' v143 toolset.
Each run has four independent jobs: Debug and Release on x64 and x86.
Debug x86 has a 75-minute job limit for the full test suite and fixture builds.
The other configurations have a 45-minute limit.
One failed job does not cancel the other configurations. A newer run for the
same workflow, event, and ref cancels an older run still in progress.

Each job checks out the repository and its submodules, acquires the pinned DXC
distribution and Vulkan headers, verifies line endings and the pinned Audio
initializer, validates policy, builds the solution, and runs
`MorphicTests.exe -t1`, the Host-worker acceptance harness,
the DLL lifecycle harness, and the Host-pump harness. The ordinary suites include
the synthetic Platform input and configuration tests and prepared-schema tests.
Policy errors and test failures fail the job.

## MSVC host tools

The workflow selects x64 MSBuild. The [shared project default](../../Directory.Build.props)
selects x64-hosted MSVC tools independently of the MSBuild process.
In the diagnostics artifact, check `build/ci/msbuild.log` for `CL.exe`,
`link.exe` and `Lib.exe` under `HostX64\x86` for Win32 or `HostX64\x64`
for x64. The validator build in `build/ci/policy.log` uses `HostX64\x64`
in every job.

## Policy validation

Each matrix job builds the Release x64 [validator](policy_validator.md#build-integration-and-reports)
and runs it once before the solution. The solution, lifecycle, pump, report
reader and input build steps each require that job's successful policy step.

Before validation and at the start of each build step, `tools/check_ci_checkout.ps1`
checks tracked changes against `GITHUB_SHA` and looks for new files, including
ignored files in the checkout and its initialised submodules. Keep generated
outputs under `build/` and `development/logical-roots/`. Only untracked files in
those two top-level output areas are excluded.

The script passes approval only to that step's child builds. Project builds
within a group must leave policy inputs unchanged. Start a new checked step
after any preparation that could change source. A changed checkout fails the
job. The diagnostics upload includes the original report and the policy
step's text and binary logs under `build/ci/`.

## Test coverage

Seven bounded regression harnesses also run in every configuration, separately
from the ordinary suite and using the same MorphicTests executable and libraries:

| Harness | Coverage |
| --- | --- |
| [Owner wait](building_and_testing.md#owner-wait-regression-tests) | Native wakeups and publication |
| [Package lifetime](building_and_testing.md#package-lifetime-regression-tests) | Preparation, native exit and subscription lifetime |
| [Connection retention](building_and_testing.md#pod-and-bulk-connection-retention-tests) | POD/bulk quiescence, admitted operations and native lifetime |
| [Preamble lifecycle](building_and_testing.md#preamble-lifecycle-retention-tests) | Blocked quiescence, stale controls and successor tokens |
| [Connection establishment](building_and_testing.md#connection-establishment-and-cleanup-tests) | Consent refusal, allocation rollback, partial installation and retained POD results |
| [Communication facade](building_and_testing.md#communication-facade-regression-tests) | POD exchange/pressure, source identity, bulk views and isolated closure |
| [Connection requests](building_and_testing.md#connection-request-identity-and-negotiation-tests) | Reciprocal negotiation, conflicts, correlation reuse, delayed delivery and endpoint identity replacement |

Each case has a 20-second subprocess watchdog and saved log/JSON results. The
establishment harness has 20 selectors; its allocation selectors sweep the
allocations reached during setup. These checks do not add another library build.

The separate execution-fixture step runs `platform-execution` and
`pump-executive`. The four Host-private provider selectors were removed with
`MV_HOST_RUNTIME_TESTS`; see the
[removal ledger](runtime_test_instrumentation_removal.md). The real Host pump
acceptance harness and its Provider DLL remain in CI.

Foundation (`MorphicFoundation`) and Framework shared implementations are compiled
once into `MorphicCore.lib` per architecture/configuration. The engine, modules,
tests and fixture DLLs reference that project and link their own runtime state.
Fixture-role builds reuse the same library. Host-private module,
filesystem-image and thread owners are explicit Host/test sources. The library
owns the shared imports across both architectures and all three configurations.

Rendering and MorphicTests also reference `BasisUniversal.lib`. Its encoder,
transcoder and Zstd sources compile once per architecture/configuration rather
than once in each consumer. The library and both consumers import the same Basis
feature settings and disable exceptions consistently. Their engine adapters and
linked runtime state remain local to each binary.

The solution platform named `x86` maps to project platform `Win32`, so its test
executable is loaded from `build/bin/Win32/<configuration>`. The x64 jobs use
`build/bin/x64/<configuration>`. Tests run from the repository root and write
ordinary-suite output beneath `build/ci/tests`. The bounded harnesses use their
own subdirectories under `build/ci`, such as `build/ci/connection-establishment`.

Each job builds the six standalone lifecycle fixture roles using the MSBuild
selected by CI, reusing the solution build through `-SkipSolutionBuild`. It runs
the lifecycle cases with one requested Host worker, then reuses those binaries
with `-SkipBuild` for two requested workers in every configuration. The Host may
reduce the latter to one worker according to its hardware-thread policy; this does not guarantee a
dedicated conditioning worker on every runner. Cases include replacement,
dependent-asset disposal, startup failures, rendering drain, bundle ownership and
notification lifetimes, and normal Host/Executive/Rendering acceptance. Debug
bundle cases verify I/O building and conditioning-worker preparation, including
the shared-worker fallback.

Each job also builds the three Host-pump fixture roles and runs the portable
pump cases with one requested Host worker, with a second pass requesting two
workers in every configuration. These cover Platform startup,
provider validation, replacement, service borrows, notifications, modal work,
deadlines, and shutdown. The visible native-window cases require an interactive
desktop and are not part of CI.

After both pump runs, the [report reader](../../tests/host_pump/inspect_reports.ps1)
checks capture and instance numbers and compares historical reports with the
originals. Release uses a reader of the opposite architecture. The runner
compares the reloaded report with the desktop if CCD captured it and records
any skipped comparison. Separate [combined audit cases](../modules/rendering_vulkan.md#lp05-core-audit--18-december-2026)
exercise Windows and RandR evidence on both Windows and Linux. The
[profiles case](../modules/linux_x11_vulkan_surfaces.md#windowless-audit-and-replay)
checks recorded XCB and Win32 enablement without creating a surface.

The real Host Input fixtures use the same worker-pass selection. All four Windows
configurations run both worker passes and all eleven synthetic Input cases,
including `load-smoke` and `work-pressure`. CI does not pass `-CompatibilityCheck`.
Ordinary suites, Host-worker checks and execution fixture regressions also run in
every configuration. The [LP05 x86 Debug run](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50220615700/job/154886984337)
reached 60 minutes during the input fixture build. The extra 15 minutes
apply to this job only. Production deadlines, fixture timeouts and test
thresholds remain unchanged.

The Pump `cleanup-credits` case remains required on every configuration. Its
512 sequential transfer/acquisition pairs and disposal-credit setup have a fixed
20-second fixture allowance; subsequent operations retain the ordinary
10-second allowance. Progress and busy retries do not restart either deadline.
The process watchdog remains 35 seconds. Failure logs identify the cause,
operation state, elapsed time and allowance; provider checkpoints record setup
and settlement progress. Each Pump process also writes `process-result.json`,
including on failure, so its elapsed time and exit status survive checker errors.
These are fixture limits, not production service deadlines.

Every job attempts to upload a separate diagnostics artifact, including after
failure. It contains the MSBuild text and binary logs, test console output,
test logs and output files, Host-worker/lifecycle console output and isolated
runtime logs and test output, Host-pump console output and isolated runtime
diagnostics, and policy reports that were produced. Artifacts are retained for
seven days. Failed checkout or setup steps may produce no
diagnostics artifact; their errors remain in the Actions job log.

The workflow does not run the more expensive `-t2` and `-t3` modes. Linux CI
also runs ordinary suites and Host asset/texture/filesystem/bundle acceptance; the
standalone DLL lifecycle harness is currently Windows-only.

## Enabling and using the workflow

The push trigger runs when the commit reaches the `github` remote. Pushing
only to `origin` does not trigger GitHub Actions. Each run checks the
committed revision and its pinned submodules. No additional repository
secrets are needed for the current public submodules. GitHub Actions
must be enabled and the referenced actions allowed by repository or
organization settings.

After pushing, open the repository's Actions tab and select **Windows CI**.
Inspect each job's build and test steps, or download its diagnostics artifact.
The **Run workflow** button becomes available once the workflow is on the
default branch. Branch protection and required checks are configured
separately; adding this file does not change those settings.

The actions are pinned to commit hashes. When upgrading them, verify their
upstream release and update the hash and version comment together. The runner
label selects the Windows/Visual Studio generation, but GitHub updates the
installed tools within that image over time.
