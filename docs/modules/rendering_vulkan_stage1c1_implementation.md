# Vulkan stage 1C.1 implementation and evidence

Status: bounded follow-up implementation evidence prepared for narrow owner
re-review. The original final02 submission received CHANGES REQUIRED. Required
validation-layer qualification is explicitly unmet on Win32 and WSL; design
clearance and corrected test passes do not constitute implementation acceptance.

## Authority and preserved inputs

Ritchie authorised the separate bounded 1C.1 implementation in the focused
Rendering/Vulkan chat. Work is in the shared `main` checkout at initial HEAD
`40f715f109fa26c7ef23a06c89bff67b0afb6aee`, with an empty index. No branch,
commit, amend or push is part of this package. The 34 starting dirty paths and
their exact raw bytes/statuses were recorded before production work under
`build/validation/stage1c1-implementation-20261210/preflight/`; unrelated manual
material remains outside this implementation.

The reviewed 723-line handoff is SHA-256
`3878b3d646eeee0be5d4754240b16340fcab6ecb6c48f49f1ec04c8659f748cb`.
Its authorised 4,930-byte reflection clarification produces current handoff
`a9af0d4d40887d10c0613a45583484f507d1d7925a9c69a2e7316ec87d417e10`;
both identities and the coordinator's exact addition are preserved separately.
The coordinator-owned stage plan has legitimate external changes and is not an
implementation output. The latest observed plan hash is
`1897319b730bfb0d5ecee40584fcf678e61992ab9d2db532f72de6a4e28971c7`.
The subsequent coordinator-only plan state is
`09f6dcce596b13363d8f255b8911042b12f49092107001d286f589df4c14fb8b`;
its before/after/patch are preserved in the overarching review package. Neither
plan identity is an implementation source input or edited by this work.

## Implemented boundary

- The only compute recipe writes 256 `uint32` values `3*i+7`, with local size
  `(64,1,1)`, dispatch `(4,1,1)`, and one 1,024-byte storage-buffer binding.
  Pipeline records have only fixed graphics-triangle and compute-u32 kinds, with
  two total records. Runtime reflection independently checks the physical recipe
  and the original/runtime reflected schema. Truly absent UserType metadata is
  omitted from the bounded physical storage-buffer interpretation path; present
  unsupported annotations still fail.
- RenderPrep owns compilation, physical validation, the compute pipeline and
  buffer allocation/map/maintenance/readback/owned report. Rendering owns exact
  selected queue use, descriptor/command/fence creation, one submit/status proof,
  and native use retirement. The 48/112/128-byte peer layouts remain version 1.
  One device-owned workload reservation and scoped graphics/compute effect epochs
  protect admission and retained native work.
- Ordinary startup is dormant. `MORPHIC_VULKAN_COMPUTE_TEST=compute-u32` selects
  the explicit RunTests fixture, exports fixed binary/JSON reports for two fresh
  operations, then withdraws the accepted pipeline and joins the fixture scope.

## Source and output boundary

`build/validation/stage1c1-implementation-20261210/` is the owned evidence
root below. `preflight/` records the original 34 dirty paths and raw NUL Git
status before production edits. `final01-source/` and `final02-source/` hold
full raw copies, SHA-256 manifests and NUL status for every dirty path. The
final02 snapshot records HEAD `40f715f109fa26c7ef23a06c89bff67b0afb6aee`,
empty index and status SHA-256
`5d72a89e7281f1d3ea9505c1413117f5ad3908308bea9e46476048c56ea30ca6`.
Its 80 entries classify 45 implementation source paths, 32 original dirty
paths with unchanged bytes, the two independently preserved coordinator-owned
documents, and this draft implementation record. The exact final01-to-final02
patch is test-only pacing in `tests/vulkan_audit/ownership.cpp`, SHA-256
`31a2782e7f6aee7f19d2da9a5d4c2b46c96d4eed913087a259f4023424fb3f76`.
No production source changed between those snapshots. The source snapshot
manifest identifies every path and hash; the historical focused design/review
packages and earlier accepted stage artifacts are not implementation outputs.

`final03-source/` repeats the raw freeze after this evidence record was
expanded; its 45 implementation source hashes exactly match `final02-source/`.
The owned `final02-evidence-index.json` separately hashes 3,689 final-source,
binary, generated-fixture, configuration and raw-evidence files (4,122,596,124
bytes), including the copied pre-standalone output trees. A later documentation
revision is frozen under its own name rather than replacing this index.

The first final Release controlled matrix exposed a fixture scheduling race:
5,000 tight CPU turns could finish before the production one-millisecond fence
poll. Its failed 43-case raw result remains under `final01-controlled-win-x64-release/`.
The final02 fixture sleeps one millisecond every 128 controlled turns while
retaining the native status call as the only GPU proof. The corrected final02
Release matrix passed all 43 cases. `final01-*` builds, native runs, controlled
attempts and build snapshots remain preserved with their original binaries;
they are never represented as final02 evidence. Earlier `dev*` attempts,
including failed and intentionally retained ones, likewise retain their
distinct logs, input commands, binaries and build snapshots.

## Final builds and generated fixtures

All five final02 engine solutions/trees built after the version-1 source was
frozen. The independent solution outputs are under `build/c1/final02-*`:

| Configuration | Build record | Final controlled result |
| --- | --- | --- |
| Windows x64 Debug | `final02-build-solution-final02-x64-debug.log` | `final02-controlled-win-x64-debug/manifest.json`: 43/43 |
| Windows x64 Release | `final02-build-solution-final02-x64-release.log` | `final02-controlled-win-x64-release/manifest.json`: 43/43 |
| Windows Win32 Debug (solution platform `x86`) | `final02-build-solution-final02-win32-debug.log` | `final02-controlled-win32-debug/manifest.json`: 43/43 |
| WSL GCC Debug | `final02-build-linux-gcc.log`, 515/515 targets | `final02-controlled-linux-gcc/manifest.json`: selected 20/20 |
| WSL Clang Debug | `final02-build-linux-clang.log`, 515/515 targets | `final02-controlled-linux-clang/manifest.json`: selected 20/20 |

The Windows controlled manifests bind `MorphicTests.exe` SHA-256 respectively
`308b6dcf9993b7c2f018d99f843bf2ffbd9aa722fd23e1d1e5c8bb8fa7bd1ed6`,
`870eb091c718a11cd78616a8e3f5e8a8311f81e9bef44043e13081e3dac8495d`,
and `e572e6f78f56fc4e13d0f2ef0af9e4701067fd1831b8097a6481d08844385b6c`.
The Linux manifest binary hashes are respectively
`f6a30fcbe0250c272d8a6488fa47926d245d87f40aa65ecf2ca919588264dde9`
and `9932cf126e9f36ce3eaf78e8cac11ba6b5a096bfabdc54cd53dc07fac60df42d`.
Each manifest records exact arguments, original console SHA-256, exit,
timeout and classification per case. The Windows 43 cases comprise 40 clean
exits 0 and three deliberate retained-failure exits 23; exit 23 proves that
unresolved native/parent duties prevent successful Host cleanup. Linux's
selected 20 include two retained exits 23.

Final `pipeline-artifact` runs passed 2,524 assertions on each Windows
configuration and both Linux compilers. Each final binary regenerated its own
`stage1c1-compute.*.bundle` under `final02-generated-fixtures-*`; these bundles
are bound by path in the native runner result and are never copied from a
development binary. The earlier Win32 solution invocation using the literal
`Win32` solution platform failed MSB4126; its original log is retained and the
correct solution platform `x86` built. Supported standalone Windows
`MorphicRenderingWorkersFixture` and `MorphicSchemaFixture` build outcomes are
recorded separately below; the pre-fixture solution trees were copied to
`final02-*-solution-snapshot/` before any standalone output reuse.

Both standalone projects rebuilt and linked for x64 Debug, x64 Release and
Win32 Debug, including the changed `shader_reflection.cpp` consumer. Their
six outputs and SHA-256 identities are:

| Configuration | Workers fixture DLL | Schema fixture EXE |
| --- | --- | --- |
| x64 Debug | `413b7e6eac96c9aee60b633b7c88ba4c264464597a8d506daaa7f07069d87a52` | `87377f368ccf63f3f4d876f942d07b600e9a1997f5c41ff4ceec6540294bfa26` |
| x64 Release | `814ccb20b9d5eef03fc289f44b92a63ff7aa594f907bb589b0ea0410b3edb3ce` | `5f68c26f9b8f5f1616690683b65762ed05434614ac3b76feaab4fb8a52333c65` |
| Win32 Debug | `6b2e762d3a63c164f5d340ffcce350589e60cc79b089d478a16e1ad201a7d03c` | `7fcd229937c0627c652a7aa85009434003b8f4a52215fc144c55f60115d26b01` |

The original standalone attempts all failed `LNK1101` because this installed
Visual Studio linker could not use its MSPDB140.DLL while generating link PDBs.
Isolated reattempts with VS 2022, explicit old/new tool paths and toolset, and
the unchanged debug-link setting failed the same way; their raw logs retain
the precise commands. A build-only imported targets file,
`final02-fixture-no-link-pdb.targets`, disables linker PDB generation and
incremental linking without changing project/source files or Debug/Release
compilation. The six successful final logs are
`final02-build-Morphic<project>-<configuration>-nopdb.log`, except the x64
Debug workers log is `final02-build-MorphicRenderingWorkersFixture-x64-debug-retry8-no-pdb.log`.
This tool-environment qualification is explicit; no failed link is counted as
a successful consumer build.

## Actual headless Vulkan qualification

Invoke the final runner with `python -B tests/vulkan_audit/run_tests.py
--suite compute-native --host <final02 MorphicEngine> --profile core
--validation <off|required|synchronisation> --pipeline-sources <same-binary
compute bundle> --watchdog 120 --output-directory <unique final02 directory>`.
Linux additionally uses `--allow-linux-native --device-selection uuid
--device-uuid 6d65736132352e322e382d3075627500`. Exact expanded commands,
module hashes, configuration and raw logs are in each `results.json` and
`.runner.log`. Ordinary startup does not opt into compute; the runner selects
the explicit `RunTests` fixture.

| Final02 host | Off | Required | Synchronisation |
| --- | --- | --- | --- |
| Windows x64 Debug | Pass, two full reports and cleanup | Pass, two full reports and cleanup | Pass, two full reports and cleanup |
| Windows x64 Release | Pass, two full reports and cleanup | Pass, two full reports and cleanup | Pass, two full reports and cleanup |
| Windows Win32 Debug | Pass, two full reports and cleanup | **UNMET:** missing 32-bit validation layer | **UNMET:** missing 32-bit validation layer |
| WSL GCC Debug, selected llvmpipe | Pass, two full reports and cleanup | **UNMET:** missing validation layer | **UNMET:** missing validation layer |
| WSL Clang Debug, selected llvmpipe | Pass, two full reports and cleanup | **UNMET:** missing validation layer | **UNMET:** missing validation layer |

All nine passing runs are distinct, retained under `final02-native-<host>-<mode>/`.
Each passing `results.json` has all six compute checks true: two exact reports,
fresh buffer with retained pipeline, worker events, exact source copy, artifact
identity and full scope cleanup. Each report contains 256 owned values, 256
checked, zero mismatches, one successful submission and completion, native
buffer-use quiescence, return and complete cleanup. Values start at 7 and end
at 772. The second operation has a distinct buffer and operation ID while the
accepted compute pipeline is unchanged. The fixture withdraws it and joins
the device/instance. The validation-off results do not waive a missing layer.

Windows selects physical UUID `53dd59eafe67501fbb3c07d2cf43630d`, created
compute family 0, compatible host-visible coherent memory type 2 (flags 6),
1,024-byte requirement, alignment 16 and type mask 31. The WSL runs explicitly
select llvmpipe Mesa 25.2.8 / LLVM 20.1.2, UUID
`6d65736132352e322e382d3075627500`, family 0 and host-visible coherent
type 0 (flags 15), 1,024-byte requirement, alignment 64 and type mask 1.
These are separate actual device qualifications; the software result says
nothing about an unavailable Linux hardware driver. Neither installed device
selected noncoherent memory or an alternate compute family; those branches
have controlled evidence only. WSI availability is irrelevant to headless
compute. Required-layer failures occur before dispatch and their original
empty-report failures are not called cleanup or verification passes.

The installed Windows Vulkan SDK identity probe
`final02-vulkaninfo-windows-x64-corrected.txt` reports an NVIDIA GeForce RTX
4080 SUPER, driver `610.88.0.0` / `610.88`, API 1.4.341 and installed
`VK_LAYER_KHRONOS_validation` 1.4.363; the native ordered log records the
actual loaded layer and synchronization setting. The first probe used the
unavailable `vulkaninfo.exe` spelling, and its raw failure is retained as
`final02-vulkaninfo-windows-x64.txt`. WSL has no `/usr/bin/vulkaninfo`; its
failed read-only probe is `final02-vulkaninfo-linux.txt`. The earlier native
audit and final selected report supply the recorded llvmpipe identity, without
claiming an unavailable WSL probe succeeded.

## Required acceptance rows

| Reviewed row | Exact final evidence and boundary |
| --- | --- |
| Artifact/physical | `final02-artifact-win-*` and Linux controlled `pipeline-artifact`: actual DXC compilation, original/runtime schema-derived equality and independent raw SPIR-V check; 2,524 assertions each. Negatives cover signedness, stride, offset, binding, count, LocalSize, added resource, tampered reflected schema, malformed/present UserType metadata, absent-metadata omission, bound/depth/visit limits. Reflection-rich and stripped runtime facts are compared; unsupported present interpretations are rejected. |
| Memory | `compute-controlled` in all controlled manifests covers requirements mask, incompatible type, full-allocation map/flush/invalidate, coherent and noncoherent positives, allocation/bind/map/cache failures and bounds. Actual five off-mode native hosts report the selected requirement/type/flags above. Noncoherent installed-driver evidence is unavailable. |
| Execution | `compute-controlled` covers descriptor/command/fence partial failures, exact set/binding/range/barrier/groups/selected queue, submit OOM/lost/unknown, delayed/not-ready/OOM/lost/unknown status, invalidate failure, one submit and retained executable work. `compute-peer-recorded-effect` proves one recorded dispatch, zero submit when a gate wins; `-retained-status` deliberately retains unproved native use. No CPU wait, deadline or join is treated as fence proof. |
| Values/report | Actual native report pairs and `compute-peer` verify all 256 values, copied report after native handback, zero mismatches and sentinel removal. `compute-controlled` injects first/middle/last/multiple/sentinel faults and cache failure. `-cancel`, `-unconsumed`, `-pressure`, both `-worker-output-*` and `-duplicate-terminal` distinguish cancellation, verified output, busy transport and late/copy disposal. |
| Cross-owner lifecycle | `compute-peer-held-owner-first`, `-held-prep-first`, both `-worker-guards-*`, `-prerequisite-cancel`, `-publication-cancel`, `-foreign-result`, `-withdraw-held`, `pipeline-peer-compute-child-refused-before/after`, `compute-terminal-peer` and retained-loss cases cover both worker orders, actual Host peer retirement, prerequisites, exact slot, refused child and parent retention. The three exit-23 cases are intentional failures with native/parent duties retained. |
| Effects/coexistence | `compute-peer-coexist`, `-replace-compute`, `-limits`, `-busy-conflict`, both `compute-session-window*`, `-graphics-effect`, `-environment-effect`, `-environment-restart`, `-mixed-unstored`, `-mixed-gates`, `-recorded-effect`, and `pipeline-peer-compute-batch/offer-effects` cover two fixed kinds/capacity, one workload reservation, independent attachment effects, held batch/offer, mixed ACK ordering, stale epoch and fresh ensure. |
| Native | Five final hosts qualified off, x64 Debug/Release additionally required/synchronisation. Actual installed-driver reports bind selected queue, buffer requirements, one dispatch/submission, 256 values twice, distinct buffer/reused pipeline and complete join. Win32/WSL missing-layer modes remain **UNMET**. Controlled faults are never attributed to the installed driver. |
| Build/evidence | Five engine builds, all six standalone Windows fixture outputs and regenerated final bundles above. `final02-source/`, per-case manifests and native `results.json` preserve exact source/binary/config/raw identity. Earlier failed attempts are independently retained. Read-only implementation reviews remain separate. |

## Eight mandatory composed schedules

| Handoff schedule | Production composition evidence |
| --- | --- |
| 1. Two kinds/capacity/actual queue | `compute-peer-coexist`, `-replace-compute`, `-limits` exercise held immutable access, both total slots, same-kind replacement, preserved other kind and created-queue eligibility/absent-family negatives. |
| 2. Single graphics/compute reservation | `compute-session-window`, `-inverse`, `compute-peer-busy-conflict`, `-pressure`, `-retained-status` compose paused/between-frame graphics and accepted compute, busy return, safe completion and retained failure without two native reservations. |
| 3. Buffer/readback/parent gates | Both `compute-peer-held-*`, both `-worker-output-*`, `-unconsumed`, `-duplicate-terminal`, `-withdraw-held`, `compute-terminal-peer` hold actual peer/native/readback/report duties; local peer-reading quiescence precedes native destruction while parent close waits for both. |
| 4. Prerequisite/cancel/foreign/result | `-prerequisite-cancel`, `-publication-cancel`, `-foreign-result`, `-cancel`, both `-worker-guards-*` and both `-worker-output-*` exercise zero-dispatch early cancel, post-submit held-fence verified values, copied/late terminal closure and selected fixture busy settlement. |
| 5. Effects with held work | `pipeline-peer-compute-batch-effects`, `-offer-effects`, `compute-peer-recorded-effect`, `-environment-effect`, `-mixed-unstored`, `-mixed-gates`, `-graphics-effect` exercise known/uncertain/unstored scopes, pre-submit/submitted work, serial ACK and no premature mixed-effect baseline. |
| 6. Fresh admission/old replay | `-environment-restart`, `-graphics-effect`, `-limits`, `-foreign-result`, `-duplicate-terminal`, `-mixed-gates` reject stale capture/slot/generation/counters and prove fresh ensure after full no-exposure catch-up; existing graphics readiness stays exercised in `pipeline-peer-effects` and `-offer-effects`. |
| 7. Native failure/time bounds | `compute-controlled`, `-pressure`, `-wake-0..3`, `-gate-wake-5/6`, `-retained-status`, `-worker-loss`, `compute-terminal-peer` cover all reached partial calls, status table, six-second held proof, zero budget, one-millisecond finite wake, actual-native overrun diagnostic and deliberate retention. |
| 8. Actual repeated all-value compute | Every passing `final02-native-*` run uses the final actual compiler bundle and installed selected driver, all 256 values twice, new buffer/operation, retained pipeline, then full fixture shutdown. Actual-device facts stay separate from controlled metadata/noncoherent/fault cases. |

The composition rows use the actual production owner/Prep workers or actual
Host/Rendering peer paths with a controlled Vulkan dispatch table where stated;
isolated low-level fault cases are identified separately. A zero CPU reader
count or joined peer alone never proves GPU completion. `compute-controlled`
also checks exactly-once actual-native overrun logging and rate-bounded
diagnostics; the final native runs had no overrun.

## Exceptions, environment limits and review

Final01's failed Release matrix, the original Win32 solution-platform error,
the first Linux native invocation lacking `--allow-linux-native`, the earlier
development source/fixture failures, the first overlong log tags, and all
final02 required-layer failures retain separate raw inputs and outcomes under
the evidence root. Three final02 exit-23 Windows cases and two selected Linux
exit-23 cases deliberately preserve unresolved native/parent obligations and
must never be reported as successful cleanup. No layer was installed or
environment silently changed. The first final02 standalone Windows fixture
builds encountered the Visual Studio `LNK1101` MSPDB140.DLL mismatch; their
raw logs and the successful build-only linker-PDB override are preserved
separately above.

Read-only focused Rendering/Vulkan, Host/Foundation, Platform applicability
and overarching implementation/evidence review are required. Their actual
dispositions and any narrowly preserved correction will be appended here;
the preceding design-review CLEAR responses are not implementation acceptance.
No source is staged or committed, and Ritchie retains push authority.

## Corrected final01 submission after implementation review

The original `final04-source/manifest.json` (`7ac08a42...`), original record
(`b5c63d45...`), and corrected original `final05-evidence-index.json`
(`22b091b6...`) remain unchanged. The independent focused, Host/Foundation,
Platform and overarching reviews of that submission returned CHANGES REQUIRED
on ten scoped P2 findings. The correction was authorised in the existing
implementation chat; it adds no workload, API, policy or native extension.
All earlier evidence, including failed native attempts and deliberate exit-23
retentions, retains its original binary and source provenance. The preceding
`final02` claims describe that original submission only; the following rows
are the corrected acceptance mapping and supersede those claims where they
were found incomplete.

`correction-final01-source/manifest.json` is the separately frozen corrected
source/raw-status boundary, SHA-256
`9daa4ca02e469cce61da4a51a6a3d7d6937749e20dd4ed29fdab60cec03aa5f0`.
It records 83 dirty paths, including the three newly changed tracked test
entries that were absent from the initial 80-path freeze. Sixteen paths differ
from the original frozen submission; the 32 unrelated pre-existing dirty
paths remain byte-identical. The legitimate coordinator handoff and plan
deltas are accounted separately. The first corrected freeze attempt and its
generated Python cache files were preserved as an attempt record; cache files
were removed only after checking their exact owned paths. This record's later
documentation bytes are frozen separately from the source snapshot.

### Corrected builds, consumers and fixtures

The corrected source was built in isolated `build/c1/correction-final01-*`
roots: Windows solution x64 Debug, x64 Release and Win32 Debug; WSL GCC Debug
and Clang Debug. Windows uses MSBuild 17.14.60; Linux fresh CMake/Ninja trees
completed 515 of 515 targets for each compiler. The three Windows roots were
copied from the original preserved output trees before building, with counts
and bytes in `correction-final01-build-root-provenance.json`; the Linux roots
were freshly configured. The six supported standalone Windows consumers
(`MorphicRenderingWorkersFixture.dll` and `MorphicSchemaFixture.exe` in each
Windows configuration) rebuilt in separate `*-fixtures` roots with provenance
in `correction-final01-fixture-build-root-provenance.json`. The prior
`final02-fixture-no-link-pdb.targets` build-only linker PDB workaround was
reused without changing source. Every build log is named
`correction-final01-build-*.log`; Linux configuration logs are
`correction-final01-configure-linux-*.log`. All affected contracts remain
version 1 and all affected consumers were rebuilt against current code.

The rebuilt `MorphicTests` from each of the five configurations regenerated
its own `correction-final01-generated-fixtures-<configuration>/` bundles;
the compute bundle is 896 bytes and the generator `runner.log` reports 8
passing fixture checks in each. `correction-final01-summary.json` binds
the five exact engine/test/rendering/platform/executive/audio binary hashes,
six standalone output hashes, five generated compute bundle hashes, controlled
manifests and current reflection logs to the corrected source manifest.
Build commands and parameters are retained in the build logs/configuration
records and runner commands are retained in each manifest/results record.
The summary is independently generated by
`summarize_correction_evidence.py`; its SHA-256 is
`1bbc2364167e49ac1e56d0a39723939897b2aac281e9e6abe8d8296eeb357980`.

### Corrected controlled and native outcomes

`correction_controlled_matrix.py` ran 63 selected production-worker/peer and
controlled-call cases in each Windows configuration: 60 clean exit 0 and
three intentional retained-duty exit 23 per configuration, no failed
assertions or timeouts. `correction_linux_controlled.py` ran 39 selected cases
on each final WSL test binary: 37 clean exit 0 and two intentional exit 23.
Each `correction-final01-controlled-*/manifest.json` preserves the exact
binary hash, command, console hash, classification and assertion outcome for
each case. Exit 23 remains failure/retention evidence, never successful
cleanup. The current generic `ShaderReflection` selector also passed 5,934
assertions and zero failures in **each** of the five final configurations,
in `correction-final01-reflection-*/runner.log`. The corrected
`pipeline-artifact` selector passed 2,694 assertions in final Windows Debug;
the case-specific negatives below are distinguished from the retained
graphics assertions in that aggregate.

Nine distinct corrected actual headless native runs passed: Windows x64
Debug and Release each in off, core-required and synchronization-required
modes; Win32 Debug off; WSL GCC and Clang off against selected Mesa llvmpipe.
The independent `audit_correction_native.py` wrote
`correction-final01-native-audit.json` (SHA-256
`ae99730b3a2cfa0f4ad3d99e4ed32998d0bd0b5c66d0975eb7bd7f5c475ea003`).
It checked the live binary and producer bundle hashes, all 18 raw binary/JSON
report hashes, all 256 values for **each** operation, one actual submission
and completion, matching created queue family 0, host-visible compatible
memory, quiescent use, complete buffer/fixture/peer cleanup and two distinct
operations with a retained pipeline. It also independently checked the
original 780-byte and runtime 644-byte SPIR-V word streams: removing exactly
two GOOGLE extensions and two descriptive annotations yields identical
retained words and header. Source/runtime reflection schemas are equal after
the two absent descriptive fields (`rendering.buffer.interpretation` and
`rendering.hlsl.semantic`) are omitted. Both physical schemas and raw SPIR-V
are validated in production. The audit identifies the Windows NVIDIA UUID
`53dd59eafe67501fbb3c07d2cf43630d` separately from WSL llvmpipe UUID
`6d65736132352e322e382d3075627500`; neither result qualifies an unselected
device or a noncoherent installed-driver allocation.

For x64 required/synchronization runs, the native runner preserved the
installed `VK_LAYER_KHRONOS_validation` manifest and DLL SHA-256, isolated
settings SHA-256, actual loaded layer identity, effective core/synchronization
messages and a no-validation-error check. Requested flags alone were not
counted. Each native `results.json` and `validation-configuration.json`,
`validation.log`, loader output and copied layer module provide the exact
configuration/input/raw identity. Fresh `correction-final01-vulkaninfo-windows-x64.txt`
(exit 0, SHA-256 `3668018cd008705ea82bf67d6a020e6d916bdd4e78b7588f31ab115c923278a0`)
reports NVIDIA GeForce RTX 4080 SUPER, driver 610.88.0.0, Vulkan instance
1.4.363 and installed validation layer 1.4.363. The WSL native logs select
Mesa llvmpipe 25.2.8 / LLVM 20.1.2. These are device-specific observations.

The two Win32 required/synchronization and four WSL GCC/Clang
required/synchronization corrected attempts remain **UNMET**: the exact
32-bit `C:\VulkanSDK\1.4.363.1\Bin32\VkLayer_khronos_validation.json` and
WSL `/usr/share/vulkan/explicit_layer.d/VkLayer_khronos_validation.json`
manifests are absent. The current runner exited 1 before launching the final
engine; raw `*-unmet/runner.log` and layer inventories are retained. The
original final02 actual-engine missing-layer attempts remain separate. No
layer was installed; off-mode success is not a waiver. The first corrected
x64 Debug synchronization/off launch attempts failed due a PowerShell
reserved-variable collision; their raw logs are preserved, and the separately
named `*-retry01` runs use the final binary and pass. A failed intermediate
graphics-reserved controlled case and its attempted broader busy result were
preserved; that source change was reverted after confirming the production
busy return has zero resource/epoch identity, and the final case passes.

### Review findings and exact corrected cases

| Review finding | Correction and final-source evidence |
| --- | --- |
| F1C1-1, bounded `OpExecutionMode` | `vulkan_pipeline_artifact.cpp` checks instruction length before operand access; final `pipeline-artifact` covers one-word/truncated compute and shared graphics variants and confirms no partial artifact publication. |
| F1C1-2, physical reflection | `pipeline-artifact` covers real structured and raw rich-to-stripped omissions, schema-vs-raw mutations, raw set/binding/stride/offset/NonWritable and extra-resource faults, signedness/local-size/count/qualifier negatives, untagged uniform, supported fixed-prefix shape, wrong-target/malformed/unknown-present UserType. It verifies absent metadata is omitted without inventing structured/raw. The current generic reflection selector passes separately in all five configurations. |
| F1C1-3, fixed sentinel | `vulkan_compute_buffer.cpp` initializes every word to `0xFFFFFFFF`; `compute-controlled` proves all-word setup and untouched-sentinel mismatch, along with wrong first/middle/last/multiple values. |
| F1C1-4, composed retirement/restart | `compute-peer-cleanup-parent-hold` holds Prep after execution handback through invalidate/copy/unmap/destroy/free against parent/global closure and then settles. `compute-peer-environment-restart` includes a second locally acknowledged no-exposure effect, offer catch-up and explicit fresh ensure/start, old capture/current/result/ACK and stale generation/link/slot rejection. |
| H1C1-1, merged gate epochs | `compute-peer-merge-unpublished-cg/gc` and `compute-peer-merge-latest-cg/gc` cover both effect orders and both unpublished/latest locations, effective coalesced scopes/newest serial, immutable published gate bytes and fresh admission. `-graphics-effect` keeps unrelated compute epoch stable. |
| H1C1-2, late cancellation | `compute-peer-cancel-late-terminal`, `-cancel-cleanup` and `-cancel-mismatch` preserve explicit cancelled outcome with independent all-value/mismatch facts and failure precedence, including terminal-ready-before-copy and busy cleanup. |
| H1C1-3, terminal invariants | `compute-peer-malformed-terminal` injects twelve outcome/counter/cleanup/failure-field contradictions; rejected results retain real native/readback obligations. |
| H1C1-4, actual worker wake failures | `compute-peer-worker-wake-0..5` exercise published-wake-failed settlement through actual worker dispatch. `compute-peer-worker-late-owner-first` and `-prep-first` exercise genuinely late terminals after both preparation orders; `-worker-output-*` separately covers already copied output. The helper wake/gate cases cover their own lower-level paths. |
| P1C1-1, independent surface close | `compute-session-window-close` closes an ordinary Platform window/surface while independent compute is held, then proves no cancellation/early parent retirement and all-value completion/cleanup. |
| P1C1-2, effective validation | The corrected native runner uses the existing isolated validation qualifier for compute, checking activation, loaded module/manifest/settings hashes and errors. The four Windows x64 required/sync runs pass; the six missing-layer modes remain UNMET. |

### Eight mandatory production compositions, corrected mapping

| Handoff schedule | Corrected production composition and evidence |
| --- | --- |
| 1. Two kinds/capacity/current queue | `compute-peer-coexist`, `-replace-compute`, `-limits` retain two total kind-constrained pipeline slots, one compute operation/buffer and actual created queue eligibility. |
| 2. One workload reservation | `compute-session-window`, `-inverse`, `compute-peer-busy-conflict`, `-graphics-reserved`, `-pressure`, `-retained-status` compose graphics/compute admission and native/use drain without double submission. |
| 3. Buffer/readback/parent gates | Both `-held-*` and `-worker-output-*`, `-unconsumed`, `-duplicate-terminal`, `-withdraw-held`, `compute-terminal-peer`, plus new `-cleanup-parent-hold` compose native handback, each Prep cleanup stage, local peer-reading quiescence and eventual parent close. |
| 4. Cancel/foreign/late/busy | `-prerequisite-cancel`, `-publication-cancel`, `-foreign-result`, `-cancel`, `-cancel-late-terminal`, `-cancel-cleanup`, `-cancel-mismatch`, `-malformed-terminal`, both `-worker-guards-*` and `-worker-output-*` cover both preparation orders and retained terminal duties. |
| 5. Held effects and ACK order | `pipeline-peer-compute-batch-effects`, `-offer-effects`, `compute-peer-recorded-effect`, `-mixed-unstored`, `-mixed-gates`, four `-merge-*`, `-graphics-effect` prove serial/scope publication, mixed ACK and no early baseline save. |
| 6. Catch-up and replay | Expanded `-environment-restart` composes two effects, full retirement, local no-exposure ACK, offer catch-up, fresh ensure/start and stale identity/old-result rejection; `-graphics-effect` verifies independent graphics-only change. |
| 7. Native failures/time/wake | `compute-controlled`, `-pressure`, actual-worker `-worker-wake-0..5`, both `-worker-late-*`, lower-level `-wake-0..3`/`-gate-wake-5/6`, `-worker-loss`, `-retained-status` and `compute-terminal-peer` cover reached partial calls, status/cache failures, bounded one-call steps, finite wake and intentional failure retention. |
| 8. Actual repeated compute | All nine passing `correction-final01-native-*` runs bind final binaries/bundles/selected device and preserve two actual 256-value reports, fresh buffer/operation, retained pipeline and complete fixture join. |

Controlled faults are distinguished from actual installed-driver outcomes.
No native result is manufactured from a CPU timeout or peer join. The exact
source, binary, configuration, command, raw outcome and changed-versus-reused
provenance are indexed in the separately frozen corrected evidence package.
Final implementation/evidence acceptance remains subject to read-only focused,
Host/Foundation, Platform and overarching re-review. No stage, commit or push
has been performed.

## Bounded follow-up final02 after correction re-review

The four read-only reviews of `correction-final01` cleared F1C1-1/-3/-4,
H1C1-1–4 and P1C1-1–2. Focused and overarching reviews withheld overall
acceptance for one residual F1C1-2 test evidence gap: annotation-free RAW
original/runtime reflected physical equality and removed Offset rejection.
They also requested a Host evidence-row name correction and AGENTS formatting
in new/substantively changed code. The existing focused coordinator dispatched
only these three items; no production behavior or native policy change was
authorised or made. Platform and Host scoped clearances remain distinct from
overall stage acceptance.

The `correction-final02-preflight/manifest.json` (SHA-256
`6e7f56b76a6a27c0feaa10b91b1edd4e03d80b45fbe8362b498d8da31b6376a3`)
preserves all 83 live dirty raw paths and NUL Git status before this follow-up.
HEAD is still `40f715f109fa26c7ef23a06c89bff67b0afb6aee` on shared main;
the index remains empty. The coordinator's subsequent legitimate plan-only
delta is `09f6dcce...` to
`f23161b9ad5f36e065063461eec490e426d566c13299e5528ad7ff6fbdf11618`,
archived under `stage1c1-overarching-correction-review-20261210/`. It is
not restored or edited by implementation. Handoff `a9af0d4d...` and all 32
unrelated pre-existing dirty files remained exact. The earlier
`correction-final01` seal/source/index/record and all original final04/final05
packages remain immutable; this final record is a separate freeze.

The separately frozen follow-up source is
`correction-final02-source/manifest.json`, SHA-256
`5a808646dfce10a496d1198daeaa10a2c4a249d2ec9d8b29991aa58153c55dc0`.
`correction-final02-source-delta.patch` (SHA-256
`d325f74a546a75910e976c5b3989d0a24b4f2e59a42136771679441323068e8d`)
and `correction-final02-source-delta.json` (SHA-256
`1f81692696a9cf41e35b581904049d3574485f70fe9ea593c3258a70aaf3f853`)
bind all 16 changed paths against the exact preflight raw bytes. Fourteen
are conditional-flow/switch formatting only: in each, removing ASCII
whitespace and braces leaves identical byte order, independently checked in
`correction-final02-formatting-equivalence.json` (SHA-256
`7e971618529890127b078fda02d6cfd25d0eaaf6d13ee996464e0d1a32a6030f`).
The other two paths are `tests/vulkan_audit/pipeline_artifact.cpp`, with
the new reflection assertions, and this evidence record's corrected mapping.
No shader, descriptor, allocation, submission, gate or worker behavior was
changed. All affected internal layout/contract markers remain version 1.

The RAW test now re-reflects the original rich artifact into an independent
copy, proves its interpretation is `raw`, erases **only that descriptive
field in the test copy**, then validates both original and stripped runtime
through the complete `check_pipeline_physical` schema and raw-SPIR-V path and
asserts equal `SPipelinePhysical`. The original rich reflection still says
`raw`; the stripped runtime omits interpretation. A second test removes the
sole `OpMemberDecorate Offset` instruction from an otherwise valid stripped
artifact and requires reflection rejection with no schema, or physical
rejection if reflection succeeds. The saved final runs returned reflection
status 7 and no schema. These tests add no production parser fallback or
source-interpretation inference. The earlier structured positive, present
unsupported UserType, and all prior physical negatives remain in place.

The H1C1-4 and schedule-7 rows above now name
`compute-peer-worker-wake-0..5` for **actual worker dispatch** and
`compute-peer-worker-late-owner-first`/`-prep-first` for a terminal delivered
after preparation starts. Lower-level `compute-peer-wake-*` and
`-gate-wake-*` cases, and already-copied `-worker-output-*`, retain their
distinct evidence roles. This corrects record attribution only.

### Final02 follow-up build and targeted validation

All five final engine configurations rebuilt from the frozen source in
`build/c1/correction-final02-*`: Windows x64 Debug, x64 Release, Win32 Debug,
and fresh WSL GCC/Clang Debug (each 515/515 Ninja targets). The three Windows
roots were copied from preserved correction-final01 roots before reuse;
`correction-final02-build-root-provenance.json` records exact file counts and
bytes. `build_correction_final02_windows.ps1` records the exact MSBuild
commands, exit codes and log SHA-256 in `correction-final02-windows-builds.json`.
`build_correction_final02_linux.sh` contains the exact fresh CMake/Ninja
commands, with configure/build raw logs. All builds exited 0. The six
supported standalone Windows worker/schema fixture consumers rebuilt in
separate copied output roots; exact commands, exit codes, output provenance
and logs are `correction-final02-fixture-builds.json`,
`correction-final02-fixture-build-root-provenance.json` and
`correction-final02-build-Morphic*` logs. The same preserved build-only linker
PDB workaround was used. No original binary or output root was overwritten.

Every one of the five final `MorphicTests` binaries ran the focused
`pipeline-artifact` selector (**2,705 passed, 0 failed**),
`compute-controlled` (**4,668/0**), `pipeline-fixtures` (**8/0**) and the
current `ShaderReflection` suite (**5,934/0**). Each run has its exact
command, binary hash, exit code and console hash in
`correction-final02-tests-*.json`; the raw console/logs and generated
fixtures are under the correspondingly named directories. Each rebuilt
binary regenerated a current 896-byte compute bundle. The package summary
`correction-final02-summary.json` (SHA-256
`aaaebd47ecb09c1c2b97d7d12ba992227ff6af70ac03a58bb55cef4c2e703ca2`)
binds the final engine/test/module and six standalone hashes, all five
bundles, targeted selectors, source delta and formatting proof.

The previous nine actual native successes and 18 all-256 reports are
**reused evidence from correction-final01 binaries**, not reruns with the
final02 binaries. Their exact original source/binary/configuration/raw
identities remain in `correction-final01-native-audit.json` (SHA-256
`ae99730b3a2cfa0f4ad3d99e4ed32998d0bd0b5c66d0975eb7bd7f5c475ea003`)
and its indexed native directories. The follow-up changes to production are
the 14 byte-order-equivalent formatting edits above; the only new semantic
assertions are in the artifact test. This is the explicit unchanged-native
provenance boundary authorised by the consolidated dispatch. The six absent
Win32/WSL required-layer modes remain **UNMET**, with their original failed
raw attempts; the off-mode successes do not waive them. Controlled noncoherent,
alternate-family and fault outcomes are not installed-driver qualifications.

The first copied-tree development build failed on the existing MSPDB140.DLL
link mismatch, a retry failed on Windows' inaccessible `python` app alias,
and a third build succeeded with the preserved build-only PDB setting and
installed Python path. Their raw logs, exits and inputs are separately
accounted in `correction-dev15-attempts-complete.json`; no engine/test was
launched in either failed build. The earlier correction-final01 failures and
intentional retained-duty exit 23 outcomes remain with their original inputs.

This final02 supplement is ready for narrow focused, Host/Platform
applicability and overarching read-only review. Its final record, build
outputs, configuration and raw evidence are sealed in a separate index after
this text; its index hash is reported with the review dispatch to avoid a
self-referential document. No source has been staged or committed, and Ritchie
retains push authority.
