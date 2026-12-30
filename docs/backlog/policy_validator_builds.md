# Windows policy validation plan

Completed 30 December 2026. All three stages passed local and hosted checks. The
[validator reference](../project/policy_validator.md#build-integration-and-reports)
describes current behaviour.

## Why change it

Every invocation checks the whole repository. Project, configuration and
platform only label reports. In [Windows CI run 50519320069](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50519320069),
each job reported 43 validations. In Debug x86, 35 calls after the solution
build accounted for roughly 20 minutes of log intervals. The main solution
build took about seven minutes on both Debug platforms. Debug Win32's slower
test execution provides useful coverage of a different performance profile.

## Decisions

- Build one **Release x64** host tool per Windows workspace. Rebuild it when
  its inputs change. Engine architecture, configuration and fixture role do
  not affect the checks it performs.
- Validate once before dependent compilation in each independent developer
  build. Share the result within that build only. A persistent timestamp
  cache can miss new or deleted files, changed include resolution and projects
  discovered outside the solution.
- Validate once per Windows CI matrix job. Separate MSBuild processes may
  reuse success only for that job's unchanged checkout. Independent runners
  keep their own tools and evidence, avoiding a cross-job artifact dependency.
- Preserve failure enforcement, diagnostics, all engine configurations and
  runtime tests. Leave Linux's shared CMake check and compiler-host selection
  unchanged.

## Implementation and acceptance

1. **Host tool.** All six solution configurations and direct references use
   the Release x64 `build/tools/MorphicPolicyValidator.exe`. A configuration
   switch reused the tool. A source edit rebuilt it. Policy regression and
   source extraction checks passed where supported.
2. **Developer builds.** The validator project owns `RunMorphicPolicy`.
   VS 2022 and parallel MSBuild each ran it once per Debug x64 solution build.
   Incremental, individual project and fixture builds retained enforcement,
   including a rebuild, `ClCompile` and `BuildProjectReferences=false`. Clean and design-time
   checks ran no validation. An unreferenced violation, a missing policy input
   and an invalid policy edit blocked builds in a disposable copy. Corrected
   builds passed.
3. **Windows CI.** The [workflow](../project/windows_ci.md#policy-validation)
   requires successful validation and checks the checkout once per build group
   outside MSBuild, avoiding repeated Git calls from build nodes.
   A local Debug x86 simulation ran policy once across the solution and 18
   fixture builds. Missing or stale results and changed inputs blocked reuse.
   A failing candidate retained diagnostics and published no success. The
   corrected candidate passed.

## Hosted results and decision

Windows job durations (minutes:seconds), measured from the first to the last
job log timestamp. The final run includes the separate
[x64 MSVC host-tool default](../project/building_and_testing.md#visual-studio-layout).

| Windows job | [Baseline](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50519320069) | [Shared validation](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/52744326940) | [With x64 host tools](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/52758214773) |
| --- | ---: | ---: | ---: |
| Debug Win32 | 44:32 | 29:51 | 28:26 |
| Debug x64 | 29:54 | 18:26 | 12:16 |
| Release Win32 | 12:06 | 12:01 | 9:33 |
| Release x64 | 18:27 | 17:11 | 10:25 |

Both changes passed all four Windows jobs and all four Linux jobs
([shared validation](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/52744326858),
[host tools](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/52758214801)).
Each Windows job ran validation once, down from 43 times. The final Debug
Win32 job spent 3:53 building the solution and 11:47 running ordinary tests.

**Defer further optimisation.** Keep the full matrix and test coverage.
The x64 jobs already used x64 tools and also varied substantially between
runs. Runner variability makes it difficult to isolate the host-tool effect
or justify further tuning from these timings.
