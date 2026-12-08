Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

File:   rendering_vulkan_stage1b1_implementation.md
Author: OpenAI Codex
Date:   08 Dec 26

# Stage 1B.1 implementation and evidence

Implementation and final qualification are complete; final package review and
overarching reconciliation remain pending. No acceptance or commit authority is claimed.
The reviewed [handoff](rendering_vulkan_stage1b1_handoff.md) defines the boundary.
Work is directly in shared main at
`159dfcf596f0ddde1c4f9ace19d3516a5e8da9d8`, without staging, branch, worktree or push.

## Preservation and coordination

The focused coordinator allocated the exclusive source/build/output window to
chat `01a255f6-a271-76c3-9051-6221971adffb`. The initial index was empty. All 30
pre-existing dirty files matched the dispatch statuses and raw hashes, including
the untracked branding files. Independent file-level status, exact raw copies and
hashes are in `build/validation/stage1b1/preflight-20261208`. Its
`preservation.json` SHA-256 is
`bdaae1f23011e9a2cefd086874bcb33a018a82c90fa58f831218902521b5bdf6`.

Initial recursive Git status failed because sandbox access to submodule metadata
was denied; top-level status was repeated with `--ignore-submodules=all`. Initial
sandboxed Windows CIM and WSL inspection was denied. Elevated read-only checks
succeeded: no running WSL distribution or engine/compiler/test work was observed.
The separately observed PID 15620 `GCC.exe` was identified using limited process
query access as `C:\Program Files\GIGABYTE\Control Center\GCC.exe`. No unrelated
process was stopped. These are preflight observations, not ongoing exclusivity
proof for later builds.

The coordinator-owned stage plan and both handoff records remain outside the
implementation edit boundary. Historical frozen packages and prior outputs must
remain identifiable; every output reused by a build will first be archived.

## Implementation and qualification status

The bounded Platform availability publication/subscription, Rendering window/surface
session, protected audit selection and device owner/preparation conversation are
implemented and qualified as recorded below. Device-purpose, queue, actual-surface queries,
creation/rollback, grant loss and explicit transition paths have development checks.
These statements describe development state, not runtime acceptance.

Development evidence is isolated under `build/validation/stage1b1`:

| Increment | Evidence directory | Development result |
| --- | --- | --- |
| Availability | `development-availability` | x64 Debug window checks: 6,880 passed. The preceding attempt had one fixture assertion failure; its exact binary/PDB/source and failed output are retained. |
| Device policy | `development-device` | x64 Debug: device 119, selection 28, query 3,558 and ownership 1,462 checks passed. These precede the peer/window integration. |
| Protected selection | `development-selection` | x64 Debug: device 129, ownership 1,472 and selection 28 checks passed. The ownership additions exercise the real capture's pin, refresh refusal, invalidation retention and exact return. Reciprocal transport was compiled but its loss schedules are not yet qualified. |
| Device peer/window integration | `development-device-peer` | x64 Debug held-loss 50, owner-marker-first 59, prep-marker-first 58, ownership 1,472 and device 129 checks passed. |
| Device peer schedules | `development-peer-tests` | Control/reuse/transition 1,157, post-teardown creation failure 630, reciprocal selection loss 286 checks passed. The preceding compile failure and source inputs are retained. |
| Window/input separation | `development-window-input` | x64 Debug window 7,431 and availability/input 760 checks passed, including both startup and independent retirement orders in the controlled Platform fixture. |
| Surface recheck and descriptors | `development-surface-recheck` | Final descriptor layout/padding checks compiled; seven current focused runner schedules passed. Two earlier builds rejected diagnostics exceeding existing logging format/argument limits; no logging capacity was enlarged. |
| Native device development | `development-native-device` | Real Rendering/Platform x64 Debug builds passed. Required-validation W1 compute and compute-to-presentation transition passed the new exact identity/grant/destruction checks. These are development packages, not final five-configuration qualification. |
| Native availability | `development-native-availability` | Required-validation before/after subscription crossed with input-first/graphics-first retirement passed (W1 input-first, W2 graphics-first). The observer and unassigned controller survive actual no-window publication. W2 compute-to-presentation transition also passed. Five preceding failed attempts are described below. |
| Device/selection preparation | `development-worker-device` | Production worker adapters passed both RequestsClosed orders with a retained device grant and with a reciprocal selection pin. Both preparations complete before either stop. First build rejected a const configuration passed to the existing mutable creation-context slot; corrected without a cast or interface change. |
| Native terminal peer | `development-terminal-device` | 93 checks passed: actual Host connection and native thread join with retained instance/device grants, followed by exact retirement and once-only controlled native destruction. Vulkan dispatch is controlled here; this is native Host/join evidence, not native GPU-driver coverage. |
| Native explicit selection | `development-native-selection` | Required-validation W1 presentation/current-identity and W2 compute/UUID reuse passed. The UUID case proves a fresh capture; current identity retains the selected capture. Both preserve the actual device identity and grant while reselecting. |
| Fault boundaries | `development-device-faults` | 24 x64 Debug focused schedules passed. Added support/format/mode allocation failures, count/fill overflows and exhaustion, empty inventories, missing dispatch, null native outputs, and cancellation of queued/already-published semantic busy replies without overwriting the admitted result. |
| Affected style | `development-style` | Prior raw source and explicit formatting changes archived. Changes add flow/switch braces and line breaks on affected lines only; verification found no non-brace token changes. Leading headers and tracked line endings passed. These edits require rebuilt final consumers. |
| Admission closure | `development-availability-admission` | The new availability fixture stops setup admission and drains accepted value operations and retained borrows. Its focused schedule passed. The first build used a nonexistent cancellation enum; the rejected source and build output are retained, followed by the corrected build. |
| Final identity guards | `development-final-guards` | 251 admission/notification checks passed, including stale participation/connection identities without premature settlement. Device checks cover complete KHR preference, complete EXT fallback and incomplete paths. Four touched input cleanup cases and the original terminal-peer case passed. Rebuilt native required-validation before/input-first W1 and after/graphics-first W2 passed. |

Early controlled invocations have `run.json` and `console.log`; the maintained runner
records equivalent commands, working directories, binary SHA-256, exits, elapsed
times and 30-second watchdogs in `results.json` with per-case logs. Native runs use
an explicit 120-second runner budget and retain ordered and raw engine logs.
Build logs and exit files preserve failed attempts as well as later results.
The first availability build failed before compilation because `python` was not
on the build environment's PATH; the configured Python executable was then added
explicitly. Selection compilation first rejected the new translation unit's
unregistered local-catalogue include, then rejected a local type name exceeding
15 characters. The exact policy entry and shorter identifier corrected those
build failures. Neither failure was a passing test or native qualification.

Before output reuse, exact previous binaries/PDBs were archived with raw identity
manifests. The initial complete x64 Debug binary directory is retained in
`development-availability/prior-x64-Debug.zip`; later incremental archives identify
the exact test binaries. Frozen accepted packages are not reused or modified.

The external coordinator plan update from
`fb34a80771fec03dc10faaf3abaa41e496cff447892be0460db4f9da55dcd54f` to
`dddead25074a6022d49e7561150ed66a6326e2027fffa1152b2f76e6d0510ce0`
is separately classified in `preflight-20261208/external-plan-update`, preserving
both prior and current bytes. It is outside the implementation changes.

One progress message to the design coordinator was rejected by automatic approval
review for missing direct human messaging authorization. No message was delivered
by that attempt. Ritchie then explicitly authorized coordination through the four
existing chats, and the progress report was sent successfully. No implementing
subchat or sub-agent was created.

The later candidate qualification and interim reviews are recorded below. Final
review corrections, exact package reconciliation and acceptance remain outstanding.

The first native launch named the project (`MorphicHost.exe`) instead of its actual
output (`MorphicEngine.exe`) and failed before process creation. Its launch record
and runtime directory are retained. The correctly named W1 compute attempt passed.
The first W2 ordinary-close attempt could not read a live engine log because the
writer denied concurrent read access. No close was posted. The runner raised a
permission error and waited for the child during exception unwinding; the engine
then logged its existing Executive eligible-operation stall and Rendering
coordinator failure. This is a failed/unhit close schedule, not a cleanup pass.
The next runner uses an explicit fixture-ready marker and checks the owned PID and
single exact Platform window class before posting WM_CLOSE; post-run evidence must
also match that HWND to Rendering's recorded surface. The second W2 close attempt
passed with required validation, balanced grants and complete native destruction.

The native availability/input development runs are retained separately under
`development-native-availability`. The first attempt failed while acquiring a
default controller before backend readiness; the fixture now requests an unassigned
controller, qualifying window independence without claiming connected hardware.
The second attempt selected the old secondary Rendering fixture absent from this
inventory. The third interpreted a Host connection notification as containing both
endpoints, although the existing contract supplies the peer endpoint in `first`.
Those two attempts exited with `0xC0000602`; neither proves cleanup. The fourth
reached Vulkan setup, then exposed an inactive window helper's retained close flag
being mistaken for active surface loss. The guard now requires an active window
session. The fifth attempt posted close after input readiness but before device
setup; Rendering cancelled setup and cleaned up, while the success-only fixture
failed. The runner now requires both independent readiness markers for this
schedule. Attempt six and the other three startup/retirement combinations passed.
All failed attempts retain their exact binary identities, configurations, logs and
observed exits; failed schedules are not relabelled as acceptance passes.

Before these real-module builds, all 30 preserved external files still matched
their expected raw hashes (including the separately classified coordinator plan
update), HEAD remained the dispatched baseline and the index remained empty.
Windows/WSL inspection found no other engine/compiler/test work or running WSL
distribution; the unrelated GIGABYTE process remained present and untouched.

Final maintained-source, binary, configuration, command/exit and evidence manifests,
failed/unhit attempts, limitations and independent review dispositions will be
recorded before claiming completion. The exclusive window remains held while
implementation is active.

After the device fault-injection build, a fresh preservation check still matched
all 30 pre-existing dirty files against their expected hashes, including the
classified coordinator plan update. HEAD is unchanged and the index is empty;
the record is `development-device-faults/preservation.json`.

The five-configuration build cycle is under `qualification`. Its prior-output ZIPs
and SHA-256 manifests preserve the complete existing binary directories, including
licences and nested output files. `source-before.zip` and `source-before.json`
identify the first build inputs; `preservation-before.json` verifies all 30 external
files, the baseline HEAD and empty index. Later attempts carry separate source
deltas and logs. These are qualification attempts, not a frozen accepted package.

The first GCC attempt rejected `std::size` without a declaring standard header.
The first Windows solution attempt stalled in MSBuild worker-node startup before
compilation; its exact owned parent/worker identities and stopped exit are retained.
Only those owned processes were stopped. The single-worker retry proceeded, but
both platforms rejected the added `<iterator>` under the existing include policy.
The third attempt instead uses the allowed fixed-array type trait and preserves
both preceding failures. No include-policy allowance was broadened for this fix.

The explicit native fixture now also accepts `--device-uuid` with
`--device-selection uuid` to select from the first device setup, then verify reuse
with fresh UUID discovery. This permits qualifying an explicitly named CPU/virtual
device without depending on automatic selection, which deliberately excludes it.
Only a nonzero 32-digit hexadecimal UUID is accepted; native result qualification
compares the actual selected UUID. This test control does not alter automatic
selection or ordinary startup. WSL currently advertises Mesa ICD manifests and no
Khronos validation-layer manifest; the subsequent explicit-UUID headless runs below
qualify the available driver with validation disabled.

## Candidate 1 qualification and review

The immutable review package is `review-candidate-1/source.zip`, SHA-256
`a3562f2c6ce814548289ca8ac1a1164c82310d431890236dca2a583640a160a6`.
Its 55-entry `source.json` SHA-256 is
`99e0243a06412f61127b08080c8d64d1ad8b1986af66ed29a2ac3a7021a123be`.
`qualification-so-far.json` indexes the 25 result descriptors available at that
freeze. This candidate is retained even though review required corrections.

All five affected configurations built successfully in `qualification/attempt3`:
Windows x64 Debug/Release, Win32 Debug, GCC Debug and Clang Debug. The first Win32
solution invocation incorrectly used `Platform=Win32`; MSBuild rejected that
solution label before compilation (MSB4126). The preserved retry uses `Platform=x86`,
which maps to the Win32 projects. Windows builds use `/m:1 /nr:false` following the
earlier worker-startup stall. The x64 Release build returned zero but reported
LNK4020 about a corrupted debug type record in MorphicCore.pdb. Its exact build log
and output identity remain attached to this qualification; it is not attributed to
an earlier accepted linker-warning package.

`qualification/checks-<configuration>/controlled/results.json` records all 25
device-controlled schedules passing on each of the five configurations, under the
unchanged 30-second watchdog. These include the production worker preparation
orders and native Host terminal-peer join with controlled Vulkan. They do not
replace native driver qualification.

Native qualification uses the real Host, Rendering and Platform modules and the
explicit 120-second runner budget:

| Configuration | Saved cases | Observed result and scope |
| --- | --- | --- |
| x64 Debug, required validation | `presentation-W1`, `presentation-W2`, `transition-W1`, `transition-W2`, `compute-W2`, `graphics-W2`, `compute-graphics-W1`, `compute-presentation-W2`, `current-W1`, `uuid-W2`, `before-input-W1`, `before-graphics-W2`, `after-input-W1`, `after-graphics-W2` | All 14 processes passed their then-current assertions. Real GPU UUID `53dd59eafe67501fbb3c07d2cf43630d`; complete KHR maintenance branch and shared queue family 0. UUID result provenance was subsequently found defective by review; this earlier pass is not evidence that R1 was correct. |
| x64 Debug dormant | `dormant`, W2 | Passed ordinary dormant startup. |
| x64 Release, validation off | `presentation-W1`, `compute-W2` | Both smoke cases passed. |
| Win32 Debug, required validation | `presentation-W1`, `compute-W2` | Both failed before instance creation because the 32-bit Khronos validation layer is unavailable. This additional qualification remains unmet; controlled tests are not a substitute. |
| Win32 Debug, validation off | `presentation-off`, `compute-off`, W1 | Both real setup/cleanup smoke cases passed. |
| GCC Debug, validation off | `native-identity`, `compute-W1`, `graphics-W2`, `compute-graphics-W1` | Audit discovery and three explicit-UUID headless cases passed on llvmpipe LLVM 20.1.2 / Mesa 25.2.8-0ubuntu0.24.04.2, UUID `6d65736132352e322e382d3075627500`. |
| Clang Debug, validation off | `compute-graphics-W2` | Explicit-UUID headless union passed on the same available CPU driver. |

The native paths are under `qualification/checks-<configuration>`. Each result
descriptor includes binary hashes, exact runtime configuration/input hashes,
process command, working directory, exit, watchdog outcome, actual identities and
raw/ordered logs. The Windows orchestration command ledger is `commands.json`.
Native destruction diagnostics report zero unexpected validation errors, drops or
truncations in the passing required-validation runs. EXT maintenance and separate
queues are controlled coverage only. Linux WSI remains explicitly unsupported;
no new backend or Linux presentation qualification is claimed. No connected
controller hardware qualification is inferred from the unassigned controller.

All three candidate reviewers independently matched the 55 archived inputs and
25 indexed result descriptors. Focused review reported R1/P2: compatible fresh
UUID reuse returned the original device creation capture instead of the current
operation's selected capture. Saved proof is
`qualification/checks-x64-Debug/uuid-W2/native-c_orvdz6/ordered.log`: capture 2
granted at line 400, reuse at line 409, but capture 1 returned at line 411. The
review-approved correction uses the current selected plan for selection fields,
preserving actual device generation/enabled profile and internal creation
provenance. Status without a new selection continues to describe active creation
provenance; successful retirement has no active identity.

Host/Foundation and Platform reported no actionable source defect in their
inspected candidate boundaries. All reviewers withheld final clearance pending
the combined retained-window/device-failure and surface-recheck evidence, final
Win32 qualification reconciliation, corrected source and final manifests. Platform
also requested cancellation with delayed output, provider retirement with a live
observer, held-retiring capacity and subscriber-local notification failure cases.
These are interim dispositions, not final implementation acceptance.

The coordinator separately updated `docs/backlog/shader_system_stages.md` from
`dddead25074a6022d49e7561150ed66a6326e2027fffa1152b2f76e6d0510ce0` to
`07457d43c5240166e83701b46f19e81316acdb031bdb8bf8859ef5bdeb709df9`.
The final raw bytes and delta classification are archived under
`preflight-20261208/external-plan-review-update`. Reported intermediate prefixes
`38044016...` and `b84a7efb...` were not captured and are not claimed as raw archives.

## Candidate review supplement

`development-window-device` retains the prior test/Rendering binaries, source
deltas, builds and failed assertions before reuse. The combined real owner/prep,
Host service router and Platform runtime bridge uses controlled Vulkan dispatch
and a simulated native window adapter. Its passing six schedules distinguish
preflight observation failure with the old device preserved, post-teardown
observation failure with no active device, and replacement creation failure with
the exact existing provider/window/surface and instance retained. Explicit retry
works on a coherent minimized observation. Additional cases cover union-device
ordinary close, close during creation and provider stop. A persistent availability
observer remains usable through retained-window failure and does not prevent
actual native-adapter window destruction. These are composition checks, not real
GPU fault injection.

The new availability tests exercise cancellation before and after borrow
preparation, retain closing records while provider output is busy, then drain
late completion without touching the creator window. Host may already deliver
its cancellation terminal while provider output remains delayed. Provider stop
holds publication backing until the live observer quiesces. Eight-record capacity
includes a held retiring slot, and only a fully released slot can be reused. Both
initial-ready and subsequent-publication notification failures retire only the
affected subscriber; the creator/window and another observer remain usable.

The first combined run had one incorrect early-close expectation (cancelled
instead of the observed surface_lost). The first availability supplement had two
incorrect assertions expecting no Host cancellation terminal while provider output
was busy. Both failed source/binary packages and logs are preserved. A runner
invocation first used the unsupported suite name `controlled` and was rejected
before launch. The native UUID follow-up runner first had an unmatched parenthesis
and failed import before launch; its raw source and exit are retained. A repeated
`--case` invocation selected only its last value (`device-peer-stale`); it is
reported only as that one passing schedule. The subsequent separate invocations
passed `platform-window` (20,312 checks), `device-peer-control`,
`device-peer-failure` and `device`. No failed or unhit attempt is relabelled a pass.

The R1 supplement adds UUID reuse followed by explicit-current selection from
the returned identity under the same device/grant, with no extra create/destroy.
The native fixture and runner now demand the same follow-up; native validation of
that change is pending. Final affected rebuilds and reviews remain pending.

The combined valid-window schedules subsequently passed with real desktop input
acquired directly from the discovered provider/window identity, including its
initial boundary acknowledgement. Input remains active through the three failure
cases. `retained-input-boundary/platform-window.log` records 20,462 passing checks.
The preceding fixture omitted that boundary acknowledgement and failed six
assertions; its source/binary/log package remains in `failed-input-boundary-fixture`.

The first native UUID-follow-up attempt under `development-native-followup` reached
fresh capture 2 and returned that corrected selection identity. The new fixture
then attempted another control before servicing the previous result return and
received busy. It entered its failure cleanup path and eventually reported the
Executive stall; this is not a passing reuse/cleanup schedule. The runner then
indexed an incomplete result list and raised `IndexError`, before writing its final
result descriptor. `failed-followup-fixture.zip` preserves the exact source and
Rendering binary; `failed-process-recovery.json` records the known identities and
the limitation that the original subprocess exit was not persisted. It is unknown,
not inferred from destruction logs. The runner exit is 1. Raw logs and configuration
remain in `uuid-presentation-W2/native-yea_1thc`. The fixture now services the result
return before submitting the follow-up while retaining its device grant. The
runner rejects incomplete results without indexing them, and writes raw process
outcomes before running evidence assertions.

## Confirmed native surface-loss correction

Source inspection identified that an established session could retain a surface
after a native query returned `VK_ERROR_SURFACE_LOST_KHR`. The focused coordinator,
Platform owner and overarching coordinator confirmed the bounded stage-1 policy
before this correction: retire that session through the existing serviced path,
retain independent compute/instance backing where valid, and create a fresh
session only on an explicit request. Generic stale binding or changed observation
does not trigger this rule. No surface-only replacement or new Host/Platform
observation/retirement contract is introduced.

The coordinator appended this clarification to its two design records. Their
current hashes are handoff
`9a95df53fa178be3a423d8b101453c7b450626953ae5ef10c83d1441f6ccae52` and
focused design `b20ce8870457b379ba64282b12765a81bbcf3793cf9c6d378abb0ac109954225`.
`design-surface-loss-20261208` retains exact before/after/addition bytes and additive
restoration proofs; delta SHA-256 is
`29f4375a680c24610ebee71c295c67a3d9069eaf889068001d8ea9253ed00aeb` and patch SHA-256
is `359c46fc53a0237be9daf2d0106f39c0d39344692f2a63b291849623aaa98edc`.
Implementation independently verified/copied current bytes under
`preflight-20261208/external-surface-loss-design`. These remain external changes.
The coordinator plan's additional raw snapshots are `external-plan-loss-review`
(`265205aa...`), `external-plan-local-cleanup` (`9d1d9d77...`) and
`external-plan-policy-confirmed` (current
`788467dde5be5ccadb2419c14fce6b19a5091347800e2b05972374c7924dc9d2`). Each has its
own full hash/delta record; none replaces or erases its predecessor.

The corrected owner gates its local terminal on the required selection/grant,
native-child/surface and creator borrow/notification/route cleanup, preserving
the failing native operation and VkResult. Surface queries now identify the exact
failing entry point in that diagnostic. Once no surface remains, the result no
longer describes its stale configuration. Independent desktop input may retain the
closing native window after Rendering reports local cleanup complete; service
status and local session identity do not prove native absence. Persistent
availability separately establishes eventual no-window after input release.

The supplement adds confirmed query loss before old-device closure, after actual
old-device teardown, and with an independent compute-capable union. It holds a
presentation grant's return to check that destruction/terminal publication wait
for that exact obligation, then holds real input beyond local cleanup, observes
native survival, releases input and explicitly retries with fresh window/surface
generations. The fake driver rejects reuse of its recorded lost handle. These
tests use controlled Vulkan errors and the real Host/Platform service paths.
The first loss fixture consumed an allowed post-teardown/compute-retention result
while asserting all terminals must wait for a presentation grant, and expected a
more specific diagnostic than the old generic `surface query`. Its nine assertion
failures and exact binary/source are preserved under `failed-loss-fixture`;
the corrected schedule only imposes grant retirement where that grant must close.
Final loss qualification and affected rebuilds are still in progress.

The corrected loss/availability aggregate subsequently passed 26,721 checks in
`development-window-device/loss-2-platform-window`; the device policy case also
passed. `qualification-corrected` freezes 55 source entries and 16 exact prior
affected outputs, with all 30 external files matching their classified expected
hashes, unchanged HEAD and empty index. Rendering and test builds passed on all
five configurations. The first x64 Debug/GCC/Clang controlled cycles each passed
24 cases and failed only the newly added assertion that queried an intentionally
returned grant in `device-peer-return-busy`. The one-line correction compares
queryability with the actual held/returned state. Its exact prior source and all
five test binaries are archived in `prior-return-assertion.zip`; all five test
consumers rebuilt. Targeted control/return-busy reruns passed on x64 Debug, GCC
and Clang. The x64 Release full 25-case controlled run passed.

Win32's expanded `platform-window` aggregate hit its unchanged 30-second watchdog;
the other 24 controlled cases passed. The timed-out aggregate's stdout is empty,
so no per-schedule progress, quiescence or cleanup is inferred. Its exact binary
hash, command and timeout are in the result/process records and the binary is
preserved in `development-config-status/prior-Win32-tests.zip`. The independent
combined schedules are now split into `platform-device-window` (healthy failures,
ordinary/early close, provider retirement) and `platform-device-window-loss`
(three confirmed-loss compositions), alongside `platform-window` for its original
window and availability boundaries. There are now 27 focused runner schedules,
each retaining the original 30-second watchdog; production limits are unchanged.

The corrected production binaries passed seven x64 Debug required-validation
native cases: UUID presentation W2 with the explicit-current follow-up under one
device/grant, transition W1, compute W2, graphics W1, current-identity presentation
W1, before/input-first W1 and after/graphics-first W2. Dormant W2 passed. x64
Release and Win32 Debug each passed validation-off presentation/compute W1 smoke.
GCC W1 and Clang W2 passed the explicit CPU-UUID compute/graphics union and the
UUID-to-current follow-up, validation off. These 13 native processes and one
dormant process are in `qualification-corrected/checks-*`; no missing Win32
validation layer or Linux WSI capability is reclassified by these results.

Candidate 2 is frozen at `review-candidate-2/source.zip`, SHA-256
`f0f8dc18a5a1b8284bda08ce6cbdc5343bfdd17db8c3569a7737abed69cd5f4a`, with 55-entry
source manifest `0cc74dec306f22b12c1781d7cf99635eac6484b442ce788d1dd30626eabf5c05`.
The exact 12-path candidate-1 patch is
`bb5f1feac4b09a80863a1504197bb1dee2d30b6b4a6701868bbe3e7c11fa5658`.
Focused review independently matched those inputs and rechecked all 13 corrected
native saved logs. R1 is resolved in source and saved evidence; the native-loss
cleanup path follows the clarified policy. Review identified R2/P2: status after
compute-device retention and fresh-surface reuse could tag its original creation
configuration with the new surface identity. The bounded approved correction
omits configuration unless the full provider/window/surface/observation binding
matches the current session. Undefined format denotes unqualified configuration,
and drawable_pending is cleared with it. No cache or layout change is introduced.
The new regressions distinguish a 1024x576 replacement from the original
1920x1080 window, verify explicit fresh ensure then status, and cover a same-surface
revision change. Candidate 2 remains immutable. This correction and the split
Win32 schedules first passed development checks in `development-config-status`.

## Final qualification and frozen review package

`qualification-final` freezes the final build inputs: source ZIP SHA-256
`e8f6b714079e6c4674b7b6c150636134dfdca53f45ba41d01c466e4b94d170f5` and 55-entry
source manifest `0ea67ba1d785ae51ea65aae926101e8ea46867c9dc533aaff809313dcc105e75`.
Only this maintained evidence record changes after that build-input freeze; the
final review package reconciles its prior/current bytes separately. The production
R2 correction does not change any contract layout or add a cache. The other
candidate-2 changes are the split runner schedules, their distinct-binding status
assertions, the returned-grant fixture assertion correction and this record.

All five Rendering and test builds passed against these final inputs. Their eight
build command arrays, logs and zero exits are in `qualification-final/build-*`.
The earlier complete affected-consumer builds at the final version-1 layouts are
under `qualification/attempt3`; the subsequent candidate-2 affected builds are
under `qualification-corrected`. Final changes affect Rendering and its test
consumer, both rebuilt on all five configurations. The other affected consumers
retain their previously rebuilt binaries, which the package also freezes. New
availability, selection/device access and message contracts finish at version 1;
unchanged input V4 remains V4. The build invokes the maintained catalogue and
policy generation steps. No transition compatibility implementation or maintained
legacy artifact is introduced; historical failed and accepted archives are evidence.

| Final configuration | Controlled result | Native result |
| --- | --- | --- |
| Windows x64 Debug | 27/27 processes passed | Seven required-validation processes passed: UUID presentation W2 followed by explicit-current reuse, transition W1, compute W2, graphics W1, current presentation W1, before/input-first W1 and after/graphics-first W2. Dormant W2 also passed. |
| Windows x64 Release | 27/27 processes passed | Validation-off presentation and compute W1 smoke passed. |
| Windows Win32 Debug | 27/27 processes passed | Validation-off presentation and compute W1 setup/cleanup passed. Earlier missing-layer required-validation attempts remain unmet. |
| GCC Debug | 27/27 processes passed | Validation-off explicit CPU-UUID compute/graphics union W1, including UUID-to-current reuse, passed. |
| Clang Debug | 27/27 processes passed | Validation-off explicit CPU-UUID compute/graphics union W2, including UUID-to-current reuse, passed. |

The Windows combined healthy and native-loss fault schedules report 8,146 and
6,396 passing assertions respectively. The final Win32 runs took 21.677 and
15.781 seconds, below the unchanged 30-second controlled watchdog. On GCC and
Clang these two window selectors each perform only two unsupported-backend checks;
they do not execute the Windows compositions or qualify Linux WSI. The original
Win32 aggregate timeout remains a failed, unqualified attempt with no inferred
progress or cleanup. Native cases retain their explicit 120-second runner budget.

`qualification-final/reconciliation.json` verifies 135 controlled, 13 native and
one dormant process across 19 result descriptors. Every process exited zero and
did not time out; each recorded current binary/input hash matches the live file
(with explicit read-only `/mnt/d/TheMorphicEngine` to Windows path mapping).
It also verifies all 55 final-build source hashes and eight build exits. The
tracked line-ending check and all 55 scoped header/newline/whitespace checks
passed. The first final Clang launch was denied WSL access by the sandbox before
qualification started; the authorized elevated retry passed. This tool-access
failure is recorded separately in `sandbox-launch-denial.json`.

The maintained commands are reproducible from `qualification-final/build-windows.ps1`,
`build-linux.ps1` and `qualify.py <configuration>` (use a fresh output directory
instead of overwriting frozen evidence). Windows builds use MSBuild 18, `/m:1`,
`/nr:false` and the explicit configured Python PATH. Linux builds use the existing
GCC/Clang CMake directories and targets `MorphicRendering MorphicTests`. Each
`checks-*/commands.json` records the full runner command and exit; each result
descriptor records the executable, configuration, actual identities and raw logs.

The final acceptance mapping is deliberately scoped:

| Boundary | Exact final evidence |
| --- | --- |
| Purpose/selection/queue/query/creation failures | `checks-*/controlled/device.log`, `selection.log` and device-peer control/stale/preflight/failure cases; exact creation inputs and both maintenance branches are controlled. |
| Retained healthy window and surface rechecks | Windows `controlled/platform-device-window.log`, scenarios 0–5: actual prior-device teardown before replacement failure, exact retained session/instance, input usability, preflight/post-teardown observation change, explicit retry, ordinary/early close and provider retirement. |
| Confirmed native loss and R2 configuration binding | Windows `controlled/platform-device-window-loss.log`, scenarios 6–8: exact failing query/VkResult, held presentation grant, local terminal while real input retains the window, subsequent no-window and fresh setup; retained compute-device status omits stale configuration, while matching-bound fresh devices report 1024x576. Same-surface changed revision is also checked in scenario 1. |
| Availability acquisition/retirement | Windows `controlled/platform-window.log`: delayed cancellation before/after preparation, held retiring capacity, live observer at provider stop, subscriber-local notification failures, readiness/publication races and persistence beyond window destruction. |
| Reciprocal grants/loss/preparation | `controlled/device-peer-*.log`, `device-worker-*.log` and `selection-worker-*.log`; both RequestsClosed orders and both child preparations before stop. `device-terminal-peer.log` uses actual Host/native join with controlled Vulkan dispatch. |
| Native availability and independent input/graphics retirement | x64 Debug `before-input-W1` and `after-graphics-W2`, supplemented by the previously frozen opposite startup/retirement combinations in `qualification`. These use actual Platform HWND/surface identities. |
| Native setup/reuse/transition/headless and dormant startup | The 13 final native result descriptors and dormant descriptor listed above, plus the unchanged earlier W1/W2 transition and independent headless qualifications under `qualification`. |

Controlled loss/creation errors use production owner/preparation and real Host/
Platform service paths with controlled Vulkan and a simulated native window
adapter. They do not claim driver-injected loss or a real HWND. Native required
validation on the available Windows GPU observes UUID
`53dd59eafe67501fbb3c07d2cf43630d`, complete KHR maintenance and shared queue family
0, with zero unexpected validation errors and complete destruction diagnostics.
EXT maintenance and separate families remain controlled-only. Linux uses the
explicit llvmpipe CPU UUID recorded above with validation off; WSI and unavailable
validation layers remain unqualified. No pipeline, swapchain, submission,
presentation workload or compute readback is exercised. Prior 1A/Host/input,
ReFS/WSL, comparison-replay, Win32 author/export/merge timeout and linker-warning
qualifications keep their original exact identities and limits.

Focused review independently matched the final 55-entry archive, inspected the
complete R2 production delta and all positive/negative binding regressions, and
read the five 27/27 controlled result sets with binary hashes and watchdogs. It
resolved R2 with scoped source/regression clearance; this was saved-evidence review,
not a runtime rerun or final package acceptance. Host/Foundation's candidate-2
source review found no actionable boundary defect; Platform's candidate-2 source
review likewise remained pending the final R2/evidence reconciliation. Final
focused, affected-owner and overarching dispositions are still required.

The coordinator's candidate-2 external plan delta is archived under
`preflight-20261208/external-plan-candidate-2`: SHA-256
`788467dde5be5ccadb2419c14fce6b19a5091347800e2b05972374c7924dc9d2` to
`2549b47c8bf67ed94e2fab2332495bc531dbca17d61d9c24c6aa365bd419c334`.
This supersedes the earlier plan status only and remains outside implementation.
The subsequent plan-only review update is separately archived under
`preflight-20261208/external-plan-final-review`, with current SHA-256
`d633db67d17f4cb644f8fe28f02bcb62483d98269aa600cf33ac8bf4659fd967`.
Its predecessor bytes remain in the candidate-2 plan archive.

The frozen `review-final` package contains the exact maintained path/source ZIP
and manifest, candidate-2 delta/patch, final build-source reconciliation, complete
five-configuration output archives/manifests, file-level checkout status and
preservation proof, all result-descriptor identities and an evidence manifest.
Its raw-evidence ZIP includes non-ZIP records/configurations/logs; existing raw ZIP
archives remain in place and are indexed by exact size/hash rather than duplicated.
`package.json` identifies each package member. Review/closeout annotations will
be recorded separately without altering this frozen package. The exclusive window
is released only after that freeze and a final no-owned-work process check.

## R3 capability-based reuse correction, 8 December 2026

The immutable first final package `review-final/package.json`, SHA-256
`5aeaac4b3e4e5db19758dcaea5331d2880b2a0d2c4fdf6699887c08c22c5e5c4`,
received scoped focused, Host/Foundation and Platform source/saved-evidence
clearances. Their final dispositions are preserved in `closeout`. Overarching
review then found R3/P2: creation-purpose labels incorrectly forced a transition
when the actually created queue families and native enablement were sufficient
for a fresh headless request. Overall acceptance was withheld. Those earlier
clearances and the package remain historical, unchanged evidence.

The reviewed correction compares validated actual and required profiles, API,
the enabled complete maintenance branch when required, and exact membership of
every freshly selected required family in the immutable created family set.
Fresh selection still determines eligibility and role families. Reuse neither
changes that policy nor creates/fetches queues or enables native capabilities.
Current request and role mapping remain private operation state. Access/result
enabled profiles retain creation provenance; protected descriptor bytes, device,
grant and generation remain unchanged. No public layout or version changed.

A private generation-local independent-admission fact records only successful
creation/ensure for a request without presentation or with explicit compute.
It includes headless graphics, excludes presentation-implied graphics, and is
used consistently for ordinary close, confirmed native loss and surface cleanup.
It is never capability evidence. Failure, cancellation, status and transition
required do not set it. Actual successful device retirement resets it; request
begin/cancellation and incomplete retirement do not. Existing latch reset points
are preserved. An exact live-generation closing guard cancels incoming or pending
uncommitted ensure after drain commitment, without retracting closing/returns;
old closing metadata cannot block a fresh generation. Global closure, parent
retirement and committed transition still drain all owed backing.

The R3 exclusive correction window was explicitly returned by the design
coordinator under overarching concurrence. `development-capability-reuse` holds
its preflight: HEAD/main/index unchanged, all 85 dirty files archived by raw bytes,
all 370 prior binary entries and all 16 first-final package members reverified.
The 30 external/manual files remain outside implementation. The current external
plan is `562be16dba71bacd178e589bb985867f03e30acd788e4eec8c7c17a8cc6fa153`;
handoff is `8fc2da78eab99f6e9b3e4c90fca253e3a56463399680d185763bf5fc6311546f`;
focused design is `7c59d08a250c6e5a96ba80766055d3651b0f77fd9bf6c247ce94e0ada65294ce`.
Their actual bytes are in `prior-dirty-bytes.zip`; `external-deltas.json` records
their authorized change from the first freeze. The append-only design proof is
separately preserved in `design-r3-reuse-20261208`. No historical package was
restored or rewritten. Process checks found only the previously identified
GIGABYTE Control Center `GCC.exe`, not a conflicting compiler or engine run.

Red evidence deliberately keeps production unchanged: the device tests report
423 passes/8 failures and owner control 1,465 passes/1 failure. These remain failed
test attempts; the harness zero exit means it observed the expected failures.
After correction, `green-first` passes profile/owner/reuse and R1/R2 combined
regressions. `green-window-first` passes twelve new schedules, in four bounded
groups (4,353; 4,326; 3,637; 5,256 assertions). They distinguish successful from
failed/cancelled independent admission through ordinary close and native loss,
both drain/admission orders, blocked terminal output, replacement resetting the
fact, fresh setup despite historical closing metadata, and parent retirement.
Held and unconsumed grants retain byte-identical protected access. Combined
window faults still use real owner/Host/Platform/input paths with controlled
Vulkan and a simulated native adapter, not driver loss.

`native-first` rebuilds x64 Debug Rendering/Tests and passes three required-
validation reuse processes: compute to graphics W1, graphics to compute W2 and
compute to union W1. Each proves unchanged protected access/grant/generation and
one native create/destroy pair. Exact commands, inputs, binary archives and logs
are retained. The final rebuild and qualification are recorded below; overall
acceptance remains subject to the separate corrected-package reviews.

### Native availability fixture failure and bounded correction

The first R3 final run, `qualification-r3/checks-x64-Debug/after-graphics-W2/`
`native-9g5a_6i2`, exited 1 without timeout. Its device checks and zero Vulkan
diagnostics do not establish overall cleanup: the Executive fixture failed
before its no-window acceptance marker and the required preparation/join check
did not pass. This remains a failed attempt, not a passing or inferred-clean run.
The other first R3 controlled sets passed 32/32 on all five configurations.

Two separately archived native diagnostic reproductions also failed:
`development-capability-reuse/availability-diagnostic-x64/attempt-1/native-jpr6hhha`
and `availability-diagnostic-state/attempt-1/native-ssdyx7nw`. They isolate the
first failing condition in `availability_exercise`, final exercise step 3:
no-window/window 0, observer and controller live, source/borrow/Rendering helpers
healthy, but `active()` false. The controller snapshot read succeeded in active
phase with pending work 1, ingress 0, local boundary request 15, no prepared local
boundary and a successful acquisition terminal. The fixture incorrectly treated
transient pending controller work as fatal. This condition was unchanged by R3;
no production Platform or Host fault was established from these observations.

The correction is confined to `tests/input_host/execution_availability.cpp`.
Exact zero-window, observer and controller lifetime checks remain fatal. Pending
activity now uses the existing poll/service path until `active()` succeeds;
only then may cleanup begin. It neither clears pending state nor rearms the
stage deadline. Existing service processing and deadline/failure handling remain
unchanged. Temporary diagnostics were removed; `execution.cpp` was restored by
exact hash proof. No completed-availability controlled facade was invented:
the two native reproductions, inspected service/deadline behavior and corrected
native ordering runs form this narrow evidence, not a deterministic controlled
pending-work regression. Permanent failure or nonsettlement is not a pass.

Diagnostic failures are retained in `development-capability-reuse/diagnostic-attempts.json`:
the first diagnostic link failed with LNK1101/MSPDB140 version mismatch, and
retry with the established explicit x64 tool architecture passed; an attempted
archive while that build was active failed on the locked DLL before any native
run, retaining its partial archive; a diagnostic-only compile with unqualified
snapshot types failed and its namespace-qualified retry passed. Exact source
archives, command arrays, exits and logs remain separate. None is relabelled as
runtime qualification. The earlier Win32 aggregate timeout and missing-layer
attempts likewise retain their original failed/unmet dispositions.

### Corrected final qualification and package

`qualification-r3` freezes the R3 Rendering/test inputs and their five affected
builds. `qualification-r3-settled` freezes the subsequent one-file fixture delta
and rebuilds InputExecutive and Tests on all five configurations. Its source ZIP
SHA-256 is `bb8cbe9d125a055dae1d0ef44efe9988ac4163f43ab5b20e4f83712c68037161`;
source manifest is `8f0ad2807de5093bead7df30451da02454b1e160d66e13c6575570a77d1d8fc7`.
All 16 recorded final build exits are zero. Rendering source/binaries remain
unchanged across the fixture correction; each affected consumer and current
maintained artifact is rebuilt against the unchanged final version-1 layouts.

| Configuration | Current controlled processes | Native device/availability evidence |
| --- | --- | --- |
| Windows x64 Debug | 32/32 passed; maximum 8.36 seconds | Ten required-validation processes: eight unchanged device/headless/transition/selection/reuse runs and the corrected before/input-first W1 and after/graphics-first W2 availability runs. Dormant W2 also passes. |
| Windows x64 Release | 32/32 passed; maximum 0.58 seconds | Presentation, compute and compute-to-union reuse W1 smoke, validation off. |
| Windows Win32 Debug | 32/32 passed; maximum 20.57 seconds | Presentation, compute and compute-to-union reuse W1 setup/cleanup, validation off. Required validation remains unmet because the 32-bit layer is absent. |
| GCC Debug | 32/32 passed; maximum 2.02 seconds | Explicit CPU-UUID union and compute-to-union reuse W1, validation off. |
| Clang Debug | 32/32 passed; maximum 2.67 seconds | Explicit CPU-UUID union and compute-to-union reuse W2, validation off. |

The exact x64 Debug native set is UUID presentation W2 with current follow-up,
transition W1, compute W2, graphics W1, current presentation W1, compute-to-graphics
reuse W1/automatic, graphics-to-compute reuse W2/current, compute-to-union reuse
W1/UUID, and the two corrected availability schedules. The seven new R3 reuse
processes across configurations prove actual shared-family sufficiency with
unchanged protected descriptor/grant/generation and no extra device creation.
Missing families/API/native features/WSI/malformed profiles retain negative
controlled coverage; advertised support never supplies unenabled native features.

`qualification-r3-settled/reconciliation.json`, SHA-256
`cc3fc80412af2fbf723b319b1c1d1a1592c3bda926d9f296903ea819553d5417`,
selects 26 exact result descriptors: 160 current controlled processes, 20 native
processes and one dormant startup. All selected processes pass with zero exit
and no timeout, and every recorded current binary/input identity matches.
The 18 unaffected native device results plus dormant result come from
`qualification-r3` with their original, still-current binaries. Both availability
results come from `qualification-r3-settled` with the rebuilt InputExecutive.
The original failed after/graphics-first result and superseded first controlled/
before-input results stay archived and are not substituted into that passing set.

The four new Windows compositions cover scenarios 9–20. Final Win32 durations
are 11.93, 12.54, 8.57 and 15.42 seconds; healthy/loss R1/R2 regressions take
20.57/15.47 seconds. The controlled watchdog stays 30 seconds and native budget
120 seconds. On Linux the healthy/loss and four reuse-window selectors each run
only two unsupported-backend checks, not the Windows compositions or Linux WSI.
Controlled native-window/Vulkan faults retain their simulated-adapter boundary.
No driver-loss, EXT/separate-queue native, missing-layer, swapchain, pipeline,
submission, presentation-workload or compute-readback qualification is implied.
All earlier warnings, failed schedules and accepted historical limits remain.

Reproduce the affected builds with each qualification directory's
`build-windows.ps1` and `build-linux.ps1`; `qualify.py <configuration>` records
the complete runner commands and exits. Use fresh output directories, preserving
the frozen records. The final reconciliation also verifies all 55 maintained
source identities and scoped header/newline/whitespace checks. The tracked
line-ending check passes. No legacy compatibility or unrelated contract reset
was introduced; input remains V4.

`review-r3/package.json` identifies the separate immutable correction package:
55 maintained source paths, exact delta/patch against the first final package,
both build-input reconciliations, complete five-configuration binary archives,
current external-file preservation, all result descriptor identities and raw
evidence. Historical ZIPs are retained and indexed by raw size/hash rather than
duplicated inside its non-ZIP evidence archive. The maintained record is the only
post-build input reconciliation edit. Focused/Host/Foundation/Platform narrow
reviews and overarching disposition are recorded separately in `closeout-r3`;
they do not alter frozen package bytes. The shared window is released explicitly
after package verification and a no-owned-work check. No commit or push authority
is present.
