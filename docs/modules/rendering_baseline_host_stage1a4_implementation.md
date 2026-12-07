Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

File:   rendering_baseline_host_stage1a4_implementation.md
Author: Ritchie Brannan
Implementation and evidence recording: OpenAI Codex
Date:   07 Dec 26

# Stage 1A.4 Host/file prerequisite implementation

## Authority, scope and current state

The bounded implementation and original scoped qualification are complete.
Host/Foundation cleared the original package; focused/Platform review requested
the bounded corrections recorded below. Correction-1 resolved F2 and its scanner
cases; focused/Platform re-review identified the remaining root-parent F1 boundary.
Correction-2 implementation, consumer rebuilds and focused qualification are
complete. Narrow independent re-review and
overarching reconciliation remain pending. Design
clearance is not runtime acceptance. Ritchie's 7 December instruction to start implementation was
confirmed by the overarching coordinator in turn
`01a250bf-0592-7390-9c74-73d5d1af2634` and dispatched by the Rendering/Vulkan design
coordinator to chat `01a250c3-12b4-7791-a1fe-fb94c599bc0b`. The exclusive shared
source/build/output window is released by the implementing chat only after the
frozen package below has been verified and handed back to the design coordinator.

The authoritative [handoff](rendering_vulkan_baseline_handoff.md) defines the
bounded generic Host/Foundation prerequisite. This record excludes RenderPrep
baseline load/adopt/compare/save orchestration, audit schema changes, Vulkan/device
work, GPU resources and later stages. No commit or push is authorised. Independent
focused and affected Host/Foundation/Platform implementation review, followed by
overarching reconciliation, is required before a separate commit request.

Base HEAD: `3b29a7332585097cf2b626d1c432d3402a1c0af0`, shared `main`; index empty.
Initial dispatch hashes matched: handoff
`ace261c1f71e8bed913173af269b54db6c1e18521925e404218318c7d37886c4`, focused design
`0b3a0e74975eac769e5a00ccfb21647b67ae788955d28a349be89cb7951341d2`.
Design clearance is not runtime or compiled ABI acceptance.

## Evidence preservation

Artifacts live under `build/validation/stage1a4-host-file/`. Initial state records
all 24 pre-existing dirty documentation paths (19 tracked and five untracked),
their raw SHA-256 hashes, branch, HEAD, index and process observations.
`base-source-manifest.json` records 767 existing source/tool inputs before edits.
`prior-binaries/manifest.json` identifies the 349 archived files copied from the
three affected Windows output directories and both existing Linux output
directories before reuse. Historical success/failure records and frozen manifests
are preserved. This implementation does not touch user baseline data or
`state:/rendering_device_display_audit.bsd`.

The first state-capture attempt failed because unqualified Git status traversed
restricted submodule metadata and CIM process inspection was denied. Repeating
with `--ignore-submodules=all` and `Get-Process` succeeded; no build/engine/WSL
process was visible. The narrower process observation does not claim complete
CIM command-line visibility.

## Implementation boundary

The current changes add a default-version-1 asset request prefix and opt-in
backing-file read policy, wide input ceilings, allocation-independent file
diagnostics and a concrete execution admission marker beyond the prior descriptor
size. `ByteStorage` remains the owning file-result/raw-asset carrier. Native reads
use one opened stream and publish no partial buffer on failure. Backing-file
resolution preserves logical-path validation and redirects, allows a missing
final leaf beneath an existing directory parent, and bypasses cache association.

Temporary save write/flush/close/replacement order remains intact. Bounded primary,
secondary and temporary-removal diagnostics distinguish failure stages. Successful
replacement has no subsequent ordinary-failure branch. This is not a universal
power-loss or network-filesystem durability guarantee. Length/end checks do not
promise an atomic snapshot against concurrent same-length writes.

## Final maintained paths and source boundary

The exact 37 maintained paths are listed here and copied, with their raw hashes,
into `frozen/maintained/` and `frozen/maintained-manifest.json`:

```text
docs/assets/asynchronous_asset_services.md
docs/modules/rendering_baseline_host_stage1a4_implementation.md
foundation/platform/filesystem/directory.cpp
foundation/platform/filesystem/directory.hpp
foundation/platform/filesystem/file.cpp
foundation/platform/filesystem/file.hpp
foundation/platform/filesystem/file_diagnostics.hpp
foundation/platform/filesystem/internal/file_utils.cpp
foundation/platform/filesystem/internal/file_utils.hpp
framework/assets/asset_messages.hpp
framework/module/module_execution.hpp
host/assets/asset_service.cpp
host/assets/asset_service.hpp
host/assets/asset_storage.hpp
host/filesystem/filesystem_image.cpp
host/filesystem/filesystem_image.hpp
host/module/bound_module.cpp
host/runtime/host_payloads.hpp
host/runtime/workers/host_worker_thread.cpp
policy/morphic_policy.cfg
tests/host_file/native_cases.hpp
tests/host_file/native_faults.cpp
tests/host_file/run_faults.py
tests/host_file/run_protocols.py
tests/host_file/run_tests.py
tests/host_pump/fixture.cpp
tests/host_pump/run_tests.py
tests/main/MorphicTests.cpp
tests/module_lifecycle/fixture.cpp
tests/module_lifecycle/inventory_cases.ps1
tests/test_suites/BundleRequests_test_suite.cpp
tests/test_suites/File_test_suite.cpp
tests/test_suites/ModulePreamble_test_cases.cpp
visual_studio/MorphicFoundation.vcxitems
visual_studio/MorphicFoundation.vcxitems.filters
visual_studio/MorphicTests.vcxproj
visual_studio/MorphicTests.vcxproj.filters
```

`final-code-candidate-2-manifest.json` pins 889 source/build/fixture inputs; its
SHA-256 is `14c7fcd470729304a0e97d613dc29bb50b59e72803cb3041b41869f4cddce50b`.
The freeze verifies every entry again, then adds the repository instructions and
attributes to `frozen/source-manifest.json`. The earlier candidate manifest remains
historical evidence; it precedes the final worker logging correction.

The initial 24 dirty documentation files were not edited by this implementing
chat. The stage-plan owner changed `docs/backlog/shader_system_stages.md` externally
during implementation; its initial hash and observed changes are preserved in the
document-preservation records. The other 23 matched the initial hashes at the last
pre-freeze check. Coordinator documents are excluded from the maintained-path list.

## Result and ownership contract

The request prefix and execution contract are both version 1. No transitional
reader, compatibility branch, alternate owning file-result type or enlarged POD
transport remains. Old-size and wrong-contract fixtures are rejection tests, not
legacy support. This portion changes no persisted audit/schema format, so it has
no baseline-data conversion or regeneration step. Compiled module and fixture
descriptors were regenerated against the final current headers.

Backing reads reject native and bundle targets, preserve path validation, follow
directory redirects and require existing parents without requiring write permission.
They bypass cache lookup and association. Detailed native outcomes distinguish actual
open absence, successful empty input, configured limits, allocation failure and
read/size/end/close failure. A wide length precedes narrowing, padding arithmetic
and allocation. Failed reads publish no partial buffer. The primary failure survives
a secondary close failure. The scalar public alternative has invalid asset identity,
unexamined document policy, zero findings and no borrowed views; malformed tags,
unknown-field encodings and inconsistent status/size combinations reject.

The authenticated empty owning result maps to allocation failure for raw, baked,
conditioned and bundle consumers. `ByteStorage` remains the same owning carrier;
raw retention moves that owner directly, while baked/conditioned/bundle paths use
their existing buffer move or retention. Exact worker/type/slot authentication and
borrowed filename lifetime remain in force. Fresh disposal preserves ordinary cache
associations. The focused fixtures cover retained diagnostic output under client
pressure, worker pressure, preparation/shutdown, late completions and single terminal
delivery; the existing ownership fixtures cover transfer custody and retirement.

Save ordering remains temporary write, flush, close, replace. The existing primary
worker error log is retained. An additional bounded report is emitted only when a
secondary flush/close or temporary removal actually fails; it carries primary and native
domain/code facts without another public save reply. Successful replacement has no
subsequent ordinary failure branch. Production code contains no test injection hooks.

## Compiled layouts

All figures below are bytes. Diagnostic offsets are observed 0, allowed 8, native
error 16, domain 20, operation 21, validity 22, reserved 23; alignment is 8.

| ABI | Diagnostic | AssetViews | AssetResult | AssetLoadRequest | SExecutionV1 | Appended contract offset |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Windows x64 / GCC x64 / Clang x64 | 24 | 32 | 48 | 72 | 72 | 64 |
| Windows Win32 | 24 | 24 | 40 | 56 | 48 | 40 |

Request offsets (size/version/file/format/alignment/policy/decode/read policy/maximum)
are `0/4/8/40/48/56/60/61/64` on x64 and `0/4/8/28/32/36/40/41/48` on Win32.
Result offsets (asset/views/kind/status/document policy/findings) are
`0/8/40/41/42/44` on x64 and `0/8/32/33/34/36` on Win32. Compile-time assertions,
POD round trips and guarded old-descriptor storage confirm the complete layout and
rejection before reading the appended field. Real module queries prove the poison
value is not accidentally accepted when a current-size provider omits the contract.
Child admission rejects before create/traffic and completes its existing closure.

## Rebuilds and qualified checks

Every command, argument, configuration, exit and log is retained under
`build/validation/stage1a4-host-file/`. `invoke_build.ps1` uses the existing MSBuild
with `/m:1`, `/nodeReuse:false`, `/p:PreferredToolArchitecture=x64` and
`/p:TrackFileAccess=false`, or the existing CMake build directories with parallelism
4. The Windows solution uses x86 for Win32; individual projects use Win32.
`rebuild_consumers.ps1` rebuilds nine Lifecycle roles, three Pump roles, three Input
modules, RenderingWorkersFixture and SchemaFixture for each Windows configuration.
The Linux CMake graph rebuilds all its affected engine, module and fixture targets.

The completion build chain is `final-build-*`, `final-consumers-*`, relevant
`final-refresh-*`, then `logging-final-*` for the final Host worker correction.
All completion build exits are zero. Earlier successful builds are not substituted
for a failed later build. The final correction affects Host and MorphicTests, not
the already rebuilt module descriptors or Core file algorithm.

Windows engine/modules use VS v143 14.44.35207 and MSBuild 18.11.1.51303.
The private compiled-source fault harness uses the existing VsDevCmd default
14.51.36231 with the rebuilt Core/UTF libraries; its exact commands and hashes are
recorded separately. Linux uses GCC 13.3.0 and Clang 18.1.3, CMake 3.28.3 and Python
3.12.3 in the existing Ubuntu WSL environment. No tools or dependencies were installed.

`qualified-<configuration>-<case>/result.json` identifies the final test binary and
runner hashes, exact command, runtime, timeout and exit. Every cell below passed
with exit zero and zero failed checks:

| Configuration | Backing Host | Ownership | Module/child ABI | Native files |
| --- | ---: | ---: | ---: | ---: |
| Windows x64 Debug | 9,198 | 16,458 | 35,507 | 178 |
| Windows x64 Release | 9,198 | 16,458 | 35,507 | 178 |
| Windows Win32 Debug | 9,198 | 16,458 | 35,507 | 178 |
| GCC x64 Debug | 9,198 | 16,394 | 35,458 | 179 |
| Clang x64 Debug | 9,198 | 16,394 | 35,458 | 179 |

Controlled Host/ownership/ABI processes have 30-second watchdogs; isolated native
file processes have 120 seconds. `faults-final-*` passes on all five configurations:
wide size before allocation, padding overflow, short input, observable growth/size
change, read/size/allocation/close errors, primary/secondary preservation, write,
flush, close, replacement and cleanup failure, old target bytes and successful retry.
The generated private source, substitutions, compiler command, linked libraries and
binary identities are retained. This is controlled fault evidence, not proof that
every native fault was physically reproduced.

`protocols-final-*` records real DLL/SO admission rejection and existing normal,
H1 schema-process and H2 preparation finish/cancel protocols at both worker counts
on all five targets. These use the existing 35-second per-process protocol watchdog
(300-second outer collector guard). Release/GCC/Clang protocol records precede only
the worker's secondary-log correction; their unchanged admission/lifecycle code and
module binaries are reused, while final Host/file tests validate the rebuilt worker.
No unrelated historical matrix was rerun.

Windows `inventory-workers-final-*` records inventory rejection and W1 pressure,
drain, child-first and late-create on all three targets, with both worker counts and
the existing 30-second process watchdog. Production normal-startup also passed on
all three Windows targets at both worker counts. Release's first corrected startup
pass is in `startup-final-x64-release-03/recovery.json`; its second-worker pass is
`startup-final-x64-release-05/result.json`. The Debug and Win32 records include startup
directly. Existing H1/H2/W1 busy/stale-route and actual retirement assertions remain
in force. This does not claim the later baseline discovery/restart workflow.

Tracked text line endings and `git diff --check` pass. The new source/header files
retain leading blank lines and final newlines. Visual Studio item/filter CRLF,
encoding and BOM state are preserved. No commit, push or branch/worktree was made.

## Native scope and remaining limits

Windows native files ran on local ReFS under Windows 10.0.26300.0. Actual sharing
denial exercises read-open failure; replacement denial preserves the old target and
normal temporary cleanup succeeds. Linux `/tmp` reports the ext2/ext3 filesystem
family under WSL2 kernel 6.6.87.2; non-root permissions exercise actual read denial,
replacement denial and failed temporary removal, followed by permission restoration
and successful retry. Sparse native files of 4 GiB + 1 retain their uint64 length,
reject a smaller configured ceiling first and report allocation failure when uncapped,
including on Win32. Native results/logs from `/tmp` are copied into this package.

There is no NTFS, remote/network filesystem, universal crash-durability or power-loss
claim. Native short-read/close/write/flush faults are not all reproducible on demand;
those paths have explicitly controlled evidence. Same-handle checks do not detect
every concurrent same-length write and do not promise an atomic snapshot. Existing
native discovery/driver/device coverage limits remain; no later RenderPrep baseline
workflow, GPU resource creation or device execution is implemented or qualified here.

Release LNK4020 warnings about Core PDB type records persist in the current builds;
they are neither waived nor relabelled. The standalone Windows fault link also emits
LNK4075 for EDITANDCONTINUE/OPT:ICF. Existing untargeted Win32 Development/Release and
x64 Development output directories are preserved, unmodified historical outputs,
outside this package's current rebuilt configurations and qualification claim.

## Preserved failed attempts and corrections

- Initial unrestricted Git submodule/CIM inspection and later Get-Volume CIM access
  were denied; scoped Git, Get-Process and DriveInfo supplied the recorded observations.
  Default WSL access was denied; authorised tool execution used the existing WSL setup.
  A final pipe-bearing WSL process-query pattern was interpreted by its command shell
  and yielded usage/errors; the subsequent direct `ps` capture supplies the actual
  process observation. The failed query is not evidence of quiescence.
- `build-01` failed exact include policy; `build-02` exposed three private resolver
  callers still passing the old boolean; `build-03` rejected direct allocation in the
  private harness. Exact include allowances, current resolver intents and the existing
  test allocator resolved these. No broad policy waiver or extra owning conversion remains.
- `faults-01-x64-debug` failed command quoting; `faults-02-x64-debug` hit its 30-second
  watchdog while attempting a CRT closed-descriptor fault. The maintained harness uses
  deterministic private read/error wrappers. The timeout is never retirement evidence.
- Initial Host checks had four fixture assertions using ordinary disposal for a bundle;
  the fixture now uses the existing bundle closure protocol. Native Windows attempts
  `tests-02` and `tests-03` incorrectly expected handle sharing to force both replacement
  and removal failure. Their logs remain; final native scope claims replacement failure
  with successful cleanup, and labels failed cleanup as controlled Windows evidence.
- Production startup exposed an extra ordinary primary-save error log. It now retains
  the existing primary log and adds bounded secondary reporting only when needed.
  The first correction's 137-byte format exceeded the existing 128-byte cap and failed
  Windows/GCC compilation (`logging-fix-*`); the final shorter wording preserves the cap.
- Startup collector attempts preserve a denied test-junction setup, the duplicate-log
  diagnostic failures, a copy of a concurrently active fixture's log, and an array/scalar
  PowerShell binding error. The collector now captures its own runtime explicitly.
  The successful Release worker-1 runtime was recovered without rerunning or rewriting
  its pass; the missing worker-2 case was then run successfully. Collection failures are
  distinguished from engine failures in their records.

## Original frozen review package

The package index is
[`frozen/index.json`](../../build/validation/stage1a4-host-file/frozen/index.json).
It pins the maintained-source, full source-input, current binary and evidence
manifests, including this document's raw bytes. `frozen/binaries/` contains verified
copies of the three qualified Windows output directories, both Linux bin directories,
their static libraries and the three Windows UTF libraries. Historical binary archives
and all failed/successful runtime records remain intact and are covered by the evidence
manifest. The initial Debug UTF library was not separately archived before its first
rebuild; later harness/current hashes identify only rebuilt bytes, not a claimed
historical identity. Release/Win32 UTF and Linux static libraries were archived before
reuse in `prior-windows-static/` and `prior-linux-static/`.

The index is the frozen cut; later status annotations or coordinator documents do
not change it. The implementing chat returns this package and releases its shared
source/build/output window to the Rendering/Vulkan design coordinator for independent
focused and affected Host/Foundation/Platform implementation reviews, then overarching
reconciliation. Those reviews, and any separately requested commit, are not implied by
the implementation or test results recorded here.

## Review correction 1: F1 and F2

The design coordinator returned the exclusive source/build/output window under the
existing bounded authority after independent review. Host/Foundation's original
scoped clearance is turn `01a250ff-ab78-7d93-b25e-8bbbe1405caa`; Platform's findings
are turn `01a250ff-bf32-7df3-a651-52c3b4d008b9`. This correction does not change the
adopted interface, version-1 markers, ABI, native read/save algorithm or ownership
protocol. It requires narrow focused/Platform re-review and applicable Host review,
then overarching reconciliation. No commit, push or later RenderPrep work is included.

The separate evidence root is `build/validation/stage1a4-host-file-correction-1/`.
`initial-state.json` records the same base HEAD, shared main, empty index and hashes
of the already dirty paths. Initial Windows and WSL process inspection found no
conflicting build/runtime. `original-verification.json` records verification of all
379 prior binary live/archive entries, 37 maintained archives and 3,898 evidence
entries before reusing outputs. The original index remains SHA-256
`70b40df68e29e1b9f33a2629b56c993fe143d67cd5183b55966100163335bc64`.
The original archived bytes of this record remain SHA-256
`bce4104abc53725f34f755ba6ab114c391b461cfc9f9239db1b35a232b0ece3a`;
this maintained document now includes correction evidence and is not that archive.
No original frozen package or coordinator document is edited by this correction.
During final freeze, the coordinator-owned stage plan changed externally from
`a452664a51a44bdbf254ff837ed300b5a9123307fef2b5ec7bbe489d4ad1d644` to
`1f08e47657169117d690742d38d5cce30c04c2881f2674692fd863afeccd1101`, recording
the F1/F2 review and correction dispatch. The strict preservation guard stopped
the first freeze. Its complete partial output and generator are retained under
`failed-freeze-1/`, with no published index. The final preservation manifest pins
this observed external status update as changed; it does not claim unchanged
stage-plan bytes. The implementing chat made no edit to that path.
The design coordinator independently attributed this exact update to overarching
turn `01a25102-d810-7bd2-a13f-91759fc47703` and confirmed it is expected status
work outside the source boundary; it requires no additional build.

Exactly five maintained source/fixture files change from the original package,
plus this implementation record:

- `host/filesystem/filesystem_image.cpp`: for backing reads only, validate the
  effective physical parent after applying a final file's source override. A
  scanner-preserved package/bin leaf beneath a redirected bin overlay can no
  longer bypass the parent check. Logical validation, directory redirects,
  read-only roots and absent-final-leaf support remain; no final-leaf symlink
  policy is introduced. The default resolver path is unchanged.
- `tests/test_suites/BundleRequests_test_suite.cpp`: construct the overlay with
  `scan_root`, load its original local.json contribution, remove only that leaf,
  then remove its empty physical parent. The real Host/worker fixture requires
  respectively success, `not_found/open` with native error known, and
  `read_failed/resolve` without native absence/error attribution. It verifies
  the default resolver still returns the original physical path, default public
  mapping is unchanged, and the redirected read-only branch still loads after
  the original parent disappears. Both worker schedules run this fixture.
- `host/runtime/workers/host_worker_thread.cpp`: the existing extra save report
  now labels its second tuple `secondary` and includes the actual secondary
  operation, domain and code. The primary tuple and removal domain/code remain.
  Its eight scalar arguments and format fit the unchanged logging bounds. The
  existing primary log and single public save reply are unchanged.
- `tests/host_file/native_faults.cpp` and `tests/host_file/run_faults.py`: add
  write+flush and write+flush+close+remove controlled combinations. They require
  primary write/ENOSPC, first secondary flush/EIO and independent cleanup facts;
  retain the previous write+close+remove case and old-target-before-replacement
  checks. The generated private test translation unit copies the actual current
  worker reporting block byte-for-byte and invokes its real debug macros,
  bounded transport, formatter and writer. It does not replace logging macros
  or introduce a production Host hook. The runner verifies three exact emitted
  secondary messages, seven primary messages for seven failures, and no added
  message for successful replacement. Writer stop and execution retirement are
  checked, not inferred from a timeout.

`source-delta.json` records exact before/after hashes; `source-candidate.json`
pins the 891 complete source inputs used for qualification. The new frozen
`correction.patch` provides the six-path delta against archived original bytes.
The correction index pins the current maintained/source manifests, the complete
379-entry binary manifest and correction evidence. Changed binaries have new
verified archives under this correction; unchanged entries explicitly reference
their immutable predecessor archives. The original evidence and failed attempts
are neither overwritten nor re-labelled as current qualification.

Only MorphicHost and MorphicTests consume the changed production translation
units. Windows rebuilds use the existing driver with `-NoReferences` and exact
`build-<configuration>-host/tests.json` command/exit records. GCC and Clang use
their existing CMake directories; each log shows the five affected object
compilations and two executable links. Core, module and fixture descriptors are
unchanged and their identities remain in the binary manifest. No repeated ABI,
module/child rejection, full ownership, H1/H2/W1 or native replacement matrix is
claimed; the unaffected original qualification remains explicitly reused.

Correction validation uses the unchanged 30-second controlled watchdog. Host
fixtures run on Windows ReFS and isolated Linux `/tmp` roots. The save-fault
suites are controlled compiled-source evidence, including their logging path;
they do not claim native reproduction of every write/flush/close/removal fault.
Windows normal-startup runs its current live output executable in isolated
fixture working directories with one and two workers. Its established error-log
expectations and actual process exit checks remain in force.

| Correction configuration | Host/file checks | Controlled faults and emitted log | Normal startup, 1 / 2 workers |
| --- | --- | --- | --- |
| Windows x64 Debug | 9,272 passed, zero failed | Passed | Passed / passed |
| Windows x64 Release | 9,272 passed, zero failed | Passed | Passed / passed |
| Windows Win32 Debug | 9,272 passed, zero failed | Passed | Passed / passed |
| GCC x64 Debug | 9,272 passed, zero failed | Passed | Unaffected original protocol evidence reused |
| Clang x64 Debug | 9,272 passed, zero failed | Passed | Unaffected original protocol evidence reused |

Each Host run has its exact binary identity, command, exit, duration and captured
logs in `host-*/result.json`. Each `faults-*/result.json` also pins production,
harness, generated source, copied reporting block, Core/UTF and private binary
identities and the expected/actual emitted messages. The same existing Windows
engine toolset and separate private-harness toolset described above are used.
Release LNK4020 remains observed; private Windows harness LNK4075 and all existing
ReFS/WSL/native-coverage limitations remain. No tools were installed, and no user
baseline file or baseline discovery/restart workflow was touched.

The correction's `attempts.json` preserves the initial evidence-verifier relative
path mistake, denied unscoped Git submodule traversal and literal-wildcard read
errors with their corrections. These were inspection/collection errors, not
passing checks. It also records the externally changed stage-plan freeze guard.
No correction build/runtime failure has occurred. Tracked line
endings and the scoped Git whitespace check pass. Final preservation and source
checks are enforced by `freeze_correction.py` before writing the new index.

The correction package is
[`stage1a4-host-file-correction-1/frozen/index.json`](../../build/validation/stage1a4-host-file-correction-1/frozen/index.json).
This new cut is returned for independent review; original Host/Foundation scoped
clearance does not itself accept the correction. The shared build window is
released only after final verification and handoff of this cut.

## Review correction 2: native root parents

Platform's superseding finding in turn `01a25113-5d6a-7521-85e8-e4bdb4025c75`
and the focused review identified that an admitted or retained absolute leaf
source can live directly under `/` or a Windows drive root. Correction-1 dropped
that parent separator; merely keeping it would still fail because the existing
file-oriented native-path converter rejects roots. The coordinator returned the
exclusive window for this specific correction. Host scoped clearance and F2
resolution remain separate from acceptance of this final F1 refinement.

Correction-2 artifacts are isolated under
`build/validation/stage1a4-host-file-correction-2/`. The initial snapshot records
the same HEAD/main/empty index and all dirty-path hashes. Both earlier frozen
packages and their archive/evidence entries were verified before reusing outputs;
the correction-1 live source/binary entries also matched. Its immutable index is
`e03ee440dce22109f19a763e2e378ce5ef1bb25e91d254b6ef1b04fa095ce9c2`, and its
archived implementation record is
`ecf0cc8e4e71d376fcd70205a406c0d17410b86862b1a27a32fe5fbcdeab73e3`.
The original freeze, correction-1 freeze, failed first correction-1 freeze, all
historical failures and all previously recorded source/binary identities remain.

Exactly four source/fixture paths change from correction-1, plus this record:

- `host/filesystem/filesystem_image.cpp` retains the POSIX root separator and,
  on Windows, a drive-root separator when extracting the effective final-leaf
  parent. Its backing-read-only check and existing failure publication remain.
- `foundation/platform/filesystem/directory.cpp` accepts exactly `/` on POSIX
  and ASCII drive-letter/colon/separator roots on Windows in `directory_exists`.
  It queries the native directory attributes and preserves the existing
  symlink/reparse rejection. All other paths continue through `makeNativePath`.
  The general file converter, directory enumeration, UNC/extended-path policy,
  final-leaf link policy and default resolver policy are unchanged.
- `foundation/platform/filesystem/directory.hpp` documents this narrowly scoped
  directory-root exception; signatures and binary layouts do not change.
- `tests/test_suites/BundleRequests_test_suite.cpp` adds metadata-only admitted
  and retained-source cases to the focused Host/file entry point. The test uses
  `CImage::written` solely to record a retained source; it performs no native
  write. An absent fixture-named root leaf resolves for both forms, as does an
  admitted root-backed image. Missing parent directories reject, the default
  resolver retains its metadata behavior, and invalid directory-root forms
  reject. Windows additionally checks both slash forms, an unavailable drive,
  and rejected UNC/extended source forms. The unchanged file converter still
  rejects root-only locators. Existence queries before and after confirm the
  fixture-named root leaf remains absent. No root-level file is created or removed.

The scanner overlay's missing-parent versus missing-leaf public outcomes and
read-only/redirect cases remain part of each focused run. F2's worker source,
controlled harness and runner remain byte-identical to correction-1. No native
save/read algorithm, ownership, ABI or version-1 marker changes in this refinement.

The changed directory implementation is compiled into MorphicCore. Windows
completion rebuilds include Core, Host, Tests, all four production modules and
the 17 current supplemental fixture roles/targets for each of the three qualified
configurations. `build_windows.ps1`, `rebuild_consumers.ps1` and the individual
JSON/log pairs preserve every exact command and exit. Both existing Linux CMake
graphs rebuild Core and affected sources and relink their current dependent
executables/modules. These rebuilds refresh Foundation links; they do not imply
another run of unrelated lifecycle, ABI or ownership matrices.

| Correction-2 configuration | Focused Host/file checks |
| --- | --- |
| Windows x64 Debug | 9,338 passed, zero failed |
| Windows x64 Release | 9,338 passed, zero failed |
| Windows Win32 Debug | 9,338 passed, zero failed |
| GCC x64 Debug | 9,309 passed, zero failed |
| Clang x64 Debug | 9,309 passed, zero failed |

The difference is the Windows-only drive/UNC/extended-root assertions. Each run
uses the existing 30-second controlled watchdog and records the current test
binary hash, command, process exit and runtime logs in `host-final-*/result.json`.
Windows runtime fixture data remains on ReFS; Linux runtime fixture data remains
in isolated `/tmp` roots. Root queries are read-only native checks, not native
root-level persistence qualification. Unaffected original/correction-1 ABI,
ownership, H1/H2/W1, startup, F2 fault/logging and native replacement evidence is
explicitly reused. Their old binary identities are not represented as new runs.
Existing LNK4020 remains observed in the completion Release links. Earlier
private-harness LNK4075 and all ReFS/WSL/native-coverage limits remain recorded.

The initial remaining-consumer queue unwrapped a single-element PowerShell array
and constructed an invalid combined project filename. MSBuild returned MSB1009
before compilation. Its uniquely named JSON/log remain; the corrected typed-array
queue uses distinct project records. This failure is recorded in `attempts.json`
and is not substituted with an apparent pass. No root-test runtime failure has
occurred. No tool/environment installation or root/user-baseline data mutation
was performed.

A final source-style check added the required expression parentheses in the new
POSIX native query and test expressions. This changes no behavior. The earlier
successful correction-2 builds/runs and initial candidate hashes remain recorded;
completion uses `build-final-*`, `consumers-final-*` and `host-final-*` records
from rebuilt consumers and focused tests against the final exact source bytes.
All 74 completion build commands exit zero: 21 Windows Core/engine/production
module builds, 51 Windows supplemental fixture builds, and two Linux build graphs.
All five final focused runs exit zero with the counts above. Completion whitespace,
line-ending and process-state checks are recorded separately from earlier checks.

The stage-plan owner independently updated its coordinator-only document during
this window from `1f08e47657169117d690742d38d5cce30c04c2881f2674692fd863afeccd1101`
to `933ab8e8b3e914818d1f0998a9e568b9a732be2fe40c0bb65a5d3600c9cad3e7` to record
the superseding F1 finding and correction-2 dispatch. Exact owner confirmation
was relayed by the design coordinator. The preservation manifest records this
external status change explicitly; the plan is excluded from implementing edits.

`final-source-delta.json` pins the four final before/after source hashes and
`final-source-candidate.json` pins all 891 final source inputs. The initial
candidate/delta files remain historical evidence. The new frozen maintained manifest and
`correction.patch` identify the five-path delta. Its complete binary manifest
archives changed current outputs and explicitly references unchanged predecessor
archives. `freeze_correction.py` verifies both earlier packages, source stability,
completed rebuilds, focused result identities and document preservation before
publishing the new index:
[`stage1a4-host-file-correction-2/frozen/index.json`](../../build/validation/stage1a4-host-file-correction-2/frozen/index.json).
The implementing chat releases the shared window after verification and returns
this cut for focused/Platform and applicable Host review, then overarching
reconciliation. No implementation acceptance, commit, push or RenderPrep dispatch
is implied by this package.
