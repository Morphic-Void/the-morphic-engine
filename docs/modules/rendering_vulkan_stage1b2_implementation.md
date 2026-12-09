Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

File:   rendering_vulkan_stage1b2_implementation.md
Author: OpenAI Codex
Date:   09 Dec 26

# Stage 1B.2 implementation and evidence

The bounded H1/F1 correction is frozen for independent re-review under the
[complete handoff](rendering_vulkan_stage1b2_handoff.md). All five current builds,
237 selected controlled processes and eight installed-native creation/cleanup
checks completed within the limits below. Independent focused/Host re-review,
Platform delta applicability and overarching reconciliation remain pending.
No acceptance, commit, push or later-stage authority is claimed.

Candidate 6 remains immutable at `qualification-candidate-6/`, manifest
`2295f64e53d8be779417c6eb2007cc958f24fe982f9633e80e6603e61ca26739`.
Host final `01a25b5f-0a08-7292-9160-9aaa9f36517c` and focused review required
H1 [P1] and F1 [P2]; Platform final `01a25b5f-2009-7c23-adc6-eb14259158cd`
cleared its candidate-6 boundary only. Those findings were not waived.

The correction changes exactly three code files from candidate 6. The sole
production change calls existing `return_access()` after exact authenticated
child-open refusal clears the child hold. `ownership.cpp` adds the two refusal
order probes with busy return, real worker preparation gates and exactly-once
return checks. `pipeline_artifact.cpp` adds independently owned controlled
compiler-derived metadata fixtures. Neither the transform allowlist nor the
compiler/reflection contract changes. The version-1 wire contract is unchanged.

`build/validation/stage1b2/correction-20261209/` preserves the fresh 75-path raw
snapshot, all correction attempts, helpers and final `qualified/` package. Its
`package-manifest.json` seals this correction root; candidate 6 is separately
sealed and referenced. `qualified/delta-from-candidate6/` contains exact before,
after, patches and hashes; `qualified/sources.json` binds all 56 current inputs.
The initial 1,447 candidate-6 members and 202 binaries were reverified before
edits; final preservation rechecks those immutable bytes. The authorised external
plan-only delta to `0e5cb2262b1a2361c69ef86499ea820b3f993f6de8a37022814f84d070f4b815`
is separately preserved under `external-plan-candidate6/`. Owner documents remain
outside implementing changes. The exclusive correction window is released at
the correction seal and review dispatch; no further source/build/output work
is scheduled while independent review proceeds.

H1 red evidence is `red-h1/`: unchanged production, build exit 0, both tests exit 1
without timeout (763 passed/3 failed and 773 passed/1 failed). The first order
retains its unresolved grant/preparations after bounded servicing; the reversed
order also proves the missing immediate return, although later closure can
resume it. `green-h1/` uses the one-line fix and the same tests: 774 assertions
each, exit 0, no timeout. Both orders pass again on all five final binaries.

F1 `f1-attempt-1/` built successfully but exited 1 without timeout: 2,421 passed,
10 failed. An ordinary UserType annotation on a live interface variable was
rejected by the existing interface reflector. This fixture failure is preserved;
the reflection contract was not expanded. `f1-attempt-2/` uses a valid unused
declared struct type for ordinary UserType and passes 2,483 assertions. Each final
configuration also passes 2,483. The [UserType extension](https://raw.githubusercontent.com/KhronosGroup/SPIRV-Registry/main/extensions/GOOGLE/SPV_GOOGLE_user_type.asciidoc)
permits variables, types and structure members.

Each stage has four controlled forms: ordinary HlslSemantic, ordinary UserType,
member HlslSemantic and member UserType. The typed forms use an explicit unused
two-float struct, fresh result ID and valid member/type provenance. The three
accepted extension declarations are exercised, including user_type with implicit
decorate_string support and an explicit decorate_string declaration. Tests compare
the full retained header/instructions/IDs/order, exact removal counts and original
versus runtime physical shape, and fail every reached allocation point. Each
configuration exports eight positive input/runtime pairs and 144 rejected inputs:
zero/short/overrun word counts, truncated bytes, zero/out-of-bound IDs, unterminated
or padded strings, malformed extension strings, unknown/counter string decorations,
unknown extension and functional counter dependencies in OpDecorate, OpDecorateId
and OpMemberDecorate. Rejection never publishes a partial runtime artifact.
`qualified/controlled-artifact-manifest.json` independently decodes all 40 pairs
and hashes all 720 rejected exports. Cancellation remains covered through the
existing batch/terminal/child/access cancellation tests; the synchronous derivation
function has no separate cancellation API.

Unmodified installed-compiler outputs continue to contain only ordinary
HlslSemantic and hlsl_functionality1. Their native validation is distinct from
the controlled variants, which never reach the native driver. Candidate 6's
407 assertions did not qualify the missing forms or dedicated residual cases;
the new branch evidence supersedes that overbroad coverage claim.

## Preservation and exclusive window

The initial HEAD is `114abaea7fb8e36637659acdad7bc881e4d96fee`; the index is empty.
All 31 dirty files were independently copied by raw bytes and verified under
`build/validation/stage1b2/preflight-20261209/dirty`; `manifest.json` records their
size and SHA-256. This includes branding and all owner/coordinator documents.
At initial dispatch, the handoff matched hash
`1d2f82db9b666dacae0855bae2d690bcf2b3f86d6cae451c9ee67d5c9a8eb0d3`.
The legitimate external coordinator plan change from `1c99fe57` to `eaef8a2e`
is separately recorded under `external-plan-dispatch` and remains outside the
implementation. No owner documents are restored or edited.

Windows and WSL process inspection found no conflicting build or engine process.
The resident GIGABYTE `GCC.exe` was left alone. The allocated exclusive shared
source/build/output window was acquired and reported to the focused and
overarching coordinators before source edits or builds. The original window was released at the candidate-6 seal and review dispatch.
The later bounded H1/F1 correction window is recorded above.

All 17 members of the immutable accepted 1B.1 R3 package were independently
verified. At original preflight, all 370 then-current output-file hashes matched that package's binary archives;
the archives preserve those exact bytes before any output reuse. The proof is
`prior-r3-package.json`, `current-binaries.json` and `binary-preservation.json`.
Earlier 1A/1B.1 evidence, including failures and unavailable qualifications, is
retained in its original locations without relabelling.

Initial tooling attempts encountered sandbox denial of CIM/WSL inspection and
submodule git status, and the WindowsApps Python alias could not execute. Read-only
CIM/WSL inspection succeeded with escalation; repository status uses
`--ignore-submodules=all`. Subsequent Python uses the installed explicit
`pythoncore-3.14-64/python.exe`. No build or runtime claim follows from these checks.

## Acceptance ledger

The final corrected compiled inputs are `correction-20261209/qualified/sources.json` and
`sources.zip`, rooted at the unchanged HEAD above. Paths in this section are under
`build/validation/stage1b2/correction-20261209/qualified/`. `acceptance-map.json` maps
all eight handoff rows and four explicit guard groups to exact source and
per-configuration evidence SHA-256 identities. `qualification-summary.json`
records final process outcomes; `binary-classification.json` distinguishes current
qualified binaries, unchanged runtime dependencies, symbols and preserved
historical files. The parent `correction-20261209/package-manifest.json` seals the maintained record
and raw source/binary/configuration/results package. Independent review remains pending.

| Handoff boundary | Final implementation and evidence |
| --- | --- |
| Compile and physical recipe | `vulkan_pipeline_artifact.*` and fixed `fixtures/triangle.hlsl`; `checks-*/pipeline-artifact` covers 2,483 checks: original physical/bound checks plus the separately labelled controlled annotation/extension forms, residual dependencies, allocation failures and exact retained-word equality described above. `pipeline-native-faults` checks fixed state/API/format rejection. Every successful native path exports both original/runtime SPIR-V and rich/derived reflection with SHA-256. |
| Native creation | `vulkan_pipeline_native.*`; all five creation boundaries, nonnull partial handles, all eight missing dispatch entries and idempotent cleanup in `pipeline-native-faults` (220 checks). x64 Debug/Release headless and presentation required-validation creation pass. Win32 and Linux validation-off creation are separate; required validation is unavailable there. No GPU work is submitted. |
| Publication | `vulkan_messages.hpp`, pipeline peers; 48-byte/8-aligned version-1 layout and all offsets asserted on both pointer widths. `pipeline-peer`, queued, pressure, reject-0/1/2, wake-0..10 and terminals cover two-slot pressure, unconsumed/late/cross-generation data, actual short prefix, busy obligations, accepted wake failures, cancellation and once-only terminals. |
| Replacement | `pipeline-peer` and terminals preserve exact valid old resources across failed replacement and held readers, close/retire the exact old generation after acceptance, reject late obsolete offers, and do not resurrect cancelled resources. `pipeline-window-3` proves actual single/multiple-display geometry-only identity preservation and fresh explicit replacement after withdrawal. Format/state mismatches are negative cases. |
| Device dependency | Device owner/prep plus pipeline peers establish child scope before inline/queued jobs. Held-owner-first and held-prep-first retain two live bundles and an actual blocked native callback, exercise both RequestsClosed orders and both preparations before stop. Child-cancel/access-cancel cover busy child acknowledgment and late device-grant return. Child-refused-before/after prove both owner-closure/refusal orders, busy serviced return, no native jobs, exactly-once grant return and both preparations settling. Terminal-peer uses actual Host/native join with unresolved children; worker-loss separately uses controlled production retirement. Both intentionally retain parent/backing and exit 23, never claim successful cleanup. |
| Independence | Held callback tests permit 16 repeated protected Rendering reads and closure while Prep is blocked. `pipeline-peer-coexist` uses the sole CRenderPrep receiver for pipeline zero, shader high-bit and texture nonzero completions with actual batch/return-publisher lifetimes. Existing `rendering-workers` controlled suite passes on all five configurations; the supported Windows standalone fixture startup and independent completion/shutdown smokes pass separately. CPU-only independence; no frame/GPU or inline-Prep responsiveness claim. |
| Invalidation | Baseline effects wait and pipeline epoch/inhibition precede adoption/finish. `pipeline-peer-effects`, offer-effects, epoch and baseline-0..4 cover held jobs/offers/readers, busy closed acknowledgment, normal/cancelled adoption, save failure, exhausted revision and reduced-storage incomplete known impact. `pipeline-geometry` and window-3 prove exhaustive typed geometry preservation, sibling/knowledge/truth/range/truncation/incomplete/unstored negatives, headless preservation and fresh explicit identities. Unchanged baseline-owner/state/files retain candidate-6 results with their old source/binary identities explicitly recorded in the map; they were not rerun. Known invalidation is never rolled back. |
| Portability and ABI | All maintained engine/affected consumers build on x64 Debug/Release, Win32 Debug, GCC and Clang from the same 56 frozen inputs plus exact base. Each configuration regenerates and qualifies its source bundle. All contract markers are final version 1; no transition/compatibility path was retained. Windows standalone fixture is explicitly rebuilt outside the solution; it has no existing Linux target. Candidate-6 `factoring-delta.json` proves the earlier moved wire declarations byte-identical; this correction changes no wire/binding/standalone source. |

| Configuration | Build | Selected checks | Installed-native creation |
| --- | --- | --- | --- |
| Windows x64 Debug | Solution + two standalone test dependencies pass | 49 pass; two expected exits 23 | Required validation: headless W1 and presentation W2 pass; dormant ordinary startup passes |
| Windows x64 Release | Solution + two standalone test dependencies pass | 49 pass; two expected exits 23 | Required validation: headless W1 and presentation W2 pass |
| Windows Win32 Debug | Solution x86 + Win32 standalone dependencies pass | 49 pass; two expected exits 23 | Required layer remains unavailable/unmet (historical failed attempt retained); current validation-off headless W1 and presentation W2 pass |
| Linux GCC Debug | All maintained CMake targets pass | 45 pass; two expected exits 23 | Required layer remains unavailable/unmet (historical failed attempt retained); current validation-off headless W2 passes; WSI unsupported |
| Linux Clang Debug | All maintained CMake targets pass | 45 pass; two expected exits 23 | Same observed WSL layer limit; separate validation-off headless W2 passes; WSI unsupported |

Every normal selected test exits 0 without timeout. All ten deliberate retention
subprocesses exit 23 without timeout. The fixed preparation workload is complete;
reduced-storage, over-bound schema/artifact and injected-allocation probes are
labelled controlled boundary tests, not full-scale workload/GPU qualification.
Controlled native/transport/wake failures do not claim installed-driver faults.
The actual Host join and controlled worker retirement are distinct tests.

Final source bundle SHA-256 is
`2eeba95b22b0b90d2b8318bd69a0f567c2c426032c2cb72aaae12c97cb765dd7` on
all configurations. Native `results.json` files retain exact source/binary controls,
all eight stage exports, original/runtime hashes and word-removal accounting.
The Windows vertex original/runtime pair is
`6397c673fdec0c7abca52f4e5f74b69d492aaa6797e5678a14ad3957c5d28552` /
`6340d01de3fd06fc8c06a0d2d42bcd82469f8371bcef31ed4554c0c3591b297a`;
fragment is `ef60704699828a1d6f9d0ba572678db8472c22636b447aeecb75da57ac2d56c9` /
`2ae172268c54e92fd595c39a84a44f710e2d929f1c8aba105e2820fad76e4ad9`.
Three/two annotations and one extension per stage are removed (249 to 222 and
136 to 115 words); all other words/header/IDs/order remain. Device creation logs
prove zero requested core features, no GOOGLE device enablement and no WSI
extension in headless mode. Physical equivalence is rechecked before native work.

## Historical development evidence, not current qualification

Each build attempt has `sources.zip`, `sources.json`, `command.json`, `build.log`
and its actual `build.exit`. Runtime attempts additionally retain the executable,
`test.log` and `test.json` with executable SHA-256, command, actual exit code,
timeout flag, duration and 30-second watchdog. No failed attempt is overwritten.
The source archive excludes coordinator-owned documentation and branding; policy
configuration is included from the integration policy update onward.

| Evidence directory below `build/validation/stage1b2/` | Observed development outcome |
| --- | --- |
| `development-artifact/attempt-1` and `attempt-2` | Policy/include and C++ build failures, preserved. |
| `development-artifact/attempt-3` and `attempt-4` | Builds passed; 197 assertions passed and two physical checks failed. Diagnostic inspection established Position and the varying share a reflected vertex group. |
| `development-artifact/attempt-5` | Corrected group traversal; 199 assertions passed. |
| `development-integration/attempt-1` and `attempt-2` | Policy and catalogue/binding/iteration build failures, preserved. |
| `development-integration/attempt-3` | Build passed; artifact test exit 0, no timeout, 199 assertions. Binary `18e9848f6522a43d6f8871399465f2ba2a33865bdefff423d8224b027c8ea6ce`. |
| `development-native/attempt-1` | Direct installed-driver headless creation with required validation: 43 assertions, exit 0, no timeout, zero diagnostics/errors/drops. Binary `f60ee4313b5043278b15f6f4e4a870215f1299a33bfee77daa3e6ed184257c9e`. This is serial native creation evidence, not a production worker-lifetime claim. |
| `development-native-faults/attempt-1` | Controlled dispatch: all five creation failure boundaries, returned partial handles, missing dispatch and idempotent destruction; 184 assertions, exit 0, no timeout. Binary `26f5420417f88fb0bb516140cd864eb5b85a1573f7224fff095eb70ca445a71b`. No installed-driver fault is claimed. |
| `development-peer/attempt-1` | Full inline preparation created native children but offer rejection exposed an empty-slot closure flag bug; exit 1, 11 failed assertions, no timeout. |
| `development-peer/attempt-2` | Slot reset fixed: full controlled peer creation/replacement, held old protection, two-slot pressure and child/device/instance cleanup; 1805 assertions, exit 0, no timeout. Binary `4b17d8e6e0c736fc7a44166288362975f91f632c121b4f05eb49a94a050a6bd6`. |
| `development-effects/attempt-1` | Existing baseline-owner workflow with effects integration: 6134 assertions, exit 0, no timeout. Binary `132d96f968454a1f3bcf7143acdfd2ede6f5f004ae16e48ddb42187d7cfb5217`. |
| `development-geometry/attempt-1` | Fixture construction failed because output backing was reused; five failed assertions, exit 1, no timeout. No positive proof claimed. |
| `development-geometry/attempt-2` | Real canonical report comparisons: geometry positive; nongeometry sibling, knowledge-mask, truth, incomplete/unstored/uncertain and invalid range negatives. 138 assertions, exit 0, no timeout. Binary `6cf53fb49fb58ef047038a66dfc247a17cda1f97d520ef37fe83538a3cfa2a6c`. |

The native run used UUID `53dd59eafe67501fbb3c07d2cf43630d`, API 4206592 and
format 37. Runtime stage word counts were 249 to 222 and 136 to 115, respectively,
with three/two annotations and one extension declaration removed. Exact retained
word equality is tested separately. The FNV identities printed by these development
fixtures are transformation diagnostics; final exported artifact SHA-256 identities
are still required.

## External design clarification

The surface-effects clarification is an authorised external owner delta, not an
implementing edit. Its exact handoff hash is
`1abe83d163977c3fcebe0abb80d1c73f91a5b309851af7b218f4988094b739c3`;
the focused record is `9a44f5a1be92e7039c75775aaf4b9b1a74654333bb742b38686d8a769b866533`.
The coordinator plan changed separately to
`6e415958ea363ba148d40750825d1e6321cdbd34025cece430a9f72b64b6c99f`.
Owner archives and the implementer's `external-surface-effects-20261209/` retain
the raw additions and identities. Earlier snapshots remain intact.

The current geometry classifier accepts only complete retained comparisons whose
surface differences are exact `PlatformDesktopState.rectangle`,
`PlatformSignalState.extent`, or `PlatformDesktopImageState.path_source_extent`
structure/leaf sequences. It compares the entire retained identity/key prefix,
requires unchanged shape and scalar kinds, rejects every other known surface
field, rejects missing/unknown/unstored evidence and meters work. This proves only
intrinsic recipe independence; it does not establish current window readiness,
surface format, association or installation authority. Real single/multiple-display comparisons and exact accepted-bundle preservation
passed in the development checks below; final-input qualification is pending.

## Additional development checks

- `development-peer/attempt-3`: 1805 checks passed after status, current-grant
  validation and monotonic child/resource slot ordering changes.
- `development-protocol-1`: queued delivery through the real batch client and
  sole CRenderPrep completion receiver, 1842 checks passed. Sibling run
  `development-protocol-1-pressure` passed 1899 checks on the same binary with
  three busy responses for each protocol message kind. Delivery is controlled;
  this is not installed Host runner qualification.
- `development-artifact-6`: two checks failed when strict metadata validation
  initially omitted the fragment OriginUpperLeft requirement. `development-artifact-7`
  corrected that exact requirement and passed 199 checks. Both attempts remain.
- `development-artifact-8`: 391 checks passed, including eight independently
  authored physical-negative shaders, malformed/header/ID/string/requirement
  mutations, artifact byte ceiling and all reached derivation/physical-check
  allocation points. Failed allocation outputs remain empty and test memory
  attribution drains. Binary SHA-256
  `5fe535854a9c485e5db23f0c38064c4641f95e9295109643418771dfadc358f1`.
- `development-protocol-2`: 3175 checks passed for queued terminals, both discarded
  outcomes, rejected submission, failed native replacement, cancellation before
  work and with retained queued work, and unconsumed terminal admission. Each
  failed replacement retains the exact accepted pipeline and leaves three native
  children. Binary SHA-256
  `9110b03ac78a1175f8c77520fa3e2ad573ff68712175f798931feeaeed9aa0cf`.
- `development-held-1`: policy build failure. The runtime helper mistakenly ran
  the prior protocol-2 executable, whose selector fell through the old basic peer
  case. The recorded exit 0 and 1833 checks are **not held-callback evidence**.
  `qualification.json` identifies the stale binary and failed build; all original
  files are preserved. The helper now refuses runtime after a failed build.
- `development-held-2`: build succeeded, but the controlled worker fixture omitted
  participation correlation zero; 12 assertions failed before pipeline admission.
  No held-callback result is claimed. The next attempt fixes that fixture field.

All executed tests above had actual exit 0 except the explicitly failed attempts,
no watchdog timeout, and a 30-second process watchdog. Exact source archives,
binaries, commands, exit codes and logs remain in their per-attempt directories.
These are development checks; the complete final acceptance package is pending.

`development-held-3` and `development-held-3-prep-first` passed 734 checks each
on binary `eee86caaf10a8b465cc38fcfb022ea06ffdd27f2451274cbe082f17a1fee0745`.
The production peers and worker preparation logic have two occupied bundles, a
held reader and a controlled native callback thread. Both RequestsClosed markers
arrive before stops; preparation remains pending while the callback is held and
while the old reader remains. Exact cleanup completes after both release. This is
not an installed Host batch-runner claim.

`development-terminal-1` uses actual Host connection retirement and native peer
join, with three controlled native children and an unresolved child scope. Owner
retirement returns false after the join, and device/instance/backing remain
retained. It passed 98 assertions and deliberately exited **23**, not zero, with
no timeout, on binary
`f9dd14d6b1888d127a80647f9f8f12d1e7f359a4f72a7f22140926306366d757`.
`qualification.json` records the expected nonzero failure-path outcome. The
isolated process avoids owner destructors; no clean proof, orphan recovery or
successful native cleanup is claimed.

`development-geometry-3` failed four assertions while constructing the second
canonical display because equal mode lists were duplicated. The first four
single-display cases still passed. `development-geometry-4` changes the fixture
to share the canonical equal mode lists; its result is recorded independently.

The multiple-display case in `development-geometry-4` passed 172 checks. Native
presentation fixtures are kept separate from controlled Platform sessions:
`development-window-1` crashed with actual exit 3221225477 because its test-only
Platform construction used the Rendering memory context. The context correction
in `development-window-2` passed the three P2 cases (1604/1508/1508 checks).
Its effects case failed one fresh-ensure assertion because the comparison fixture
had reset the controlled audit dispatch. `development-window-3` restores that
fixture dispatch and passes 2687 checks, including exact identity preservation
for single/multiple-display geometry, uncertainty inhibition, busy closure with
retained native readers, and a later fresh resource identity.

`development-baseline-1` failed three fixture path assertions. The corrected
`development-baseline-2` and its `case-1` through `case-4` siblings passed
3503/3479/3504/3485/3474 checks respectively on exact binary SHA-256
`6cc7a4e606d4bb2b0587e46080ba391f6b30577834cdf12f8d0bf4bf1206d1d1`.
These cases use the actual baseline workflow with normal adoption, cancellation,
save failure, revision exhaustion and reduced comparison storage. All wait for
the exact closed acknowledgment; held native reads outlive that barrier. Known
closure survives every terminal outcome. Each exited zero without timeout;
reduced result storage is a labelled bounds probe, not full-scale evidence.

Production-worker development qualification is now explicit RunTests only, using
`MORPHIC_VULKAN_PIPELINE_TEST=triangle` and a current generated source bundle.
`development-engine-1` rebuilt the x64 Debug solution successfully and generated
the bundle. Its first native invocation used an incorrect fixture filename and
failed before launching the engine; the failed invocation is retained. The
corrected invocation exited 1 after Executive's internal eligible-operation stall,
without an outer watchdog timeout. The fixture loaded only document alignment
(32 bytes), while a bundle requires 128-byte alignment; it also skipped consuming
an admitted retirement result once its prior test outcome was already false.
Both fixture problems are corrected in the next source snapshot.

`development-engine-2` rebuilt successfully. The epoch exhaustion and old queued
native work probes passed 1398 and 1795 checks on binary
`efd0be31aa00888e2c99b6eb7c2b5505faad17048f5e49183ca0611039740183`.
The production headless required-validation run created, accepted, withdrew and
destroyed the native pipeline and exported the exact original/runtime artifacts.
It nevertheless hit the unchanged **120-second watchdog**, so the whole run is
failed/unproved. Its historical runner records exit null after timeout; no actual
killed-process exit value is inferred. Ordered logs show child_cleaned before
device return and device/instance destruction, then final worker teardown stalls.
The cause is `CPipelinePrep::lost()` changing an already-clean `done` scope back
to `lost` on ordinary final connection closure. The next source corrects this
terminal-state regression and adds a completed-scope retirement check. The runner
now retains the killed process's actual wait result for future timeouts.

## Production-worker and protocol development follow-up

`development-engine-3` rebuilt the full x64 Debug solution successfully. Its
headless and presentation-configured production-worker runs both passed required
validation with actual exit 0, no timeout and complete worker preparation,
destruction and joins. The headless run used one batch worker; presentation used
two. Each has its own exact five-binary identity map, input bundle, original and
runtime SPIR-V/reflection exports, ordered log, process result and runner snapshot.
This corrects the earlier teardown failure without relabelling that failed run.
The same build passed 407 artifact checks (including schema depth/visit bounds)
and 220 controlled native/state/dispatch/partial-handle cleanup checks.

The first `development-engine-3` coexistence test failed 21 assertions because the
test transport intercepted an unrelated audit asset release. The bounded slot
filter correction is in engine-4; the failed fixture remains preserved.

`development-engine-4` rebuilt the full solution and passed shader/texture/pipeline
completion coexistence (1904 checks), twelve malformed replacement descriptors
(two groups of 3462), four device/API/format/queue eligibility negatives
(959/965/965/965), cancellation while child_opened is busy (1159), and an offer
already queued when invalidation occurs (1813). Ten published-but-wake-failed
message kinds each passed 1842 checks. The rejection reply gets a separate case
in the next build. These tests use actual production peer/batch components with
controlled transport/native dispatch; they do not claim installed wake failures.
All these processes exited 0 with no timeout under the 30-second watchdog.

The child-open cancellation test exposed a terminal-ordering requirement: failed
preparation without another live resource must wait for its late child-open and
child-clean acknowledgment obligations before reporting cleanup complete. The
engine-4 fix retains an open shared scope legitimately while another bundle lives.
An already-clean final scope remains terminal after ordinary link closure.

`development-engine-5` passed both actual eight-byte descriptor-prefix negatives
(1880 checks), rejection published-wake-failed delivery (3470), and updated
coexistence/duplicate/cross-generation checks (1913). A misspelled selector now
fails explicitly (exit 1, one deliberately failed assertion), rather than falling
through to an unrelated successful case. The production-worker retirement loss
fixture passed 276 checks, observed `EExecutionStatus::failed` with retained native
children/parents, and intentionally exited 23 without timeout. Its retirement
notification is controlled; the earlier terminal-peer subprocess independently
uses actual Host retirement/native join. Neither is successful cleanup evidence.

`qualification-candidate-1/sources.json` and `sources.zip` freeze the current
implementation, fixtures, runners, build control files and exact base commit.
The maintained implementation ledger is still live and excluded from that compiled
input identity, as are every owner/coordinator document and branding change.
Each final configuration archives its pre-build and post-build binaries separately,
verifies source and index stability, and records the actual build result. Runtime
checks refuse failed builds or mismatched binaries and use the regenerated fixture
from that same configuration. Final qualification and independent reviews remain
pending while these checks execute.

The first frozen completion candidate failed its x64 Debug build (exit 1, no
watchdog timeout) because the new device-extension evidence used a raw string
argument unsupported by the event logger. No runtime test followed that failed
build. Candidate-2 switches that line to the existing rich-string logging API;
its full x64 Debug build passed (exit 0). The added capability-reuse test passed
2174 checks on binary `7b12e5ba1039f63444732557cc6ccb5ffd7955b7e9b753d97d4588c30580a355`,
proving fresh graphics preparation on a compute-created device while the held
creation access remains byte-identical and the device generation is unchanged.

Candidate-3 additionally closes a source-audit gap: cancellation before child_open
can leave a late device-access grant outstanding. With no other live bundle,
cleanup now returns that grant through the existing lane and withholds the failed
operation terminal until actual return publication, including busy return. Shared
live bundles keep their scope. A targeted held-grant/held-return test covers this
case. The native fixture also preserves an explicitly selected UUID in its fresh
pipeline ensure, for deterministic existing Linux device selection. Earlier
candidate packages remain immutable and are not final acceptance evidence.

Candidate-3 passed all 49 selected x64 Debug checks, including its late-grant/
busy-return cancellation probe (1152 assertions), all P2/geometry effects cases,
five baseline effect outcomes and both expected-failure child processes. Every
normal process exited 0 without timeout; the two child-retention processes exited
23 as intended. The two final source-formatting parentheses produced candidate-4,
whose full x64 Debug build passed. Candidate-5 corrects one diagnostic mapping
found in the final source audit: derived-runtime reflection failure retains its
actual scalar reflection status, with explicit limit/allocation/reflection outcomes,
and physical-equivalence failure no longer leaves a success diagnostic. The
successful path is unchanged. Candidate-5 was the diagnostic-correction qualification input;
prior candidate sources, binaries and results remain separately preserved.

Candidate-5 passed all 49 x64 Debug selected checks, installed required-validation
headless and presentation creation, and dormant ordinary startup, each with
actual exit 0 and no timeout (the two intentional child-retention subprocesses
exit 23). Its x64 Release solution build also passed. These candidate identities
remain historical observations, not the final source qualification.

Candidate-6 closes an affected-consumer discovery: the standalone
`MorphicRenderingWorkersFixture.vcxproj` is outside the solution. Its shared
CRenderPrep originally gained an unnecessary direct native completion dependency.
The exact version-1 wire enums, 48-byte message and all offsets/alignment checks
now live in native-independent `vulkan_messages.hpp`. CRenderPrep keeps one typed
CPipelinePrep binding and one fixed typed completion thunk defined in Vulkan
integration; a second binding cannot replace the first. Reserved correlation zero
still has exactly one receiver, propagates `complete(response)` failure, and fails
when unbound. Existing shader/texture routing is unchanged. The focused coordinator
cleared this exact factoring before application. No registry or alternate receiver
was introduced.

Final Windows builds explicitly include the standalone fixture in x64 Debug,
x64 Release and Win32 Debug. Its existing source uses `getenv_s`, its native runner
is PowerShell, and it has no CMake target. It is not claimed as a Linux consumer;
no new portability target was invented. The existing MorphicTests controlled
RenderingWorkers suite is included on all five main configurations. The existing
native fixture startup and independent-completion lifecycle smoke is run on each
supported Windows configuration, with its Executive fixture rebuilt as a current
test dependency. The inner native watchdog remains 30 seconds.

Before/after binary ZIPs are raw directory preservation, not an assertion that
every member was rebuilt. In particular, historical stack128 executable copies
are preserved and excluded from current qualification. The final binary manifest
will distinguish rebuilt targets, unchanged runtime dependencies and these
unqualified historical copies. No old binaries or failed evidence are relabelled.

The final candidate-6 GCC build and all 43 selected checks passed. Its first native
required-validation attempt exited 1 without timeout because the installed WSL
loader lacks `VK_LAYER_KHRONOS_validation`; no instance was created. The original
failed process and unmodified qualifier output remain under `native-gcc-Debug/`.
`linux-required-validation-limit.json` separately classifies that observed shared
installation limit. The subsequent current-binary, two-worker headless run with
validation off passed under `native-gcc-Debug-off/`; this does not satisfy required
validation and does not qualify unsupported Linux WSI/presentation. No dependency
installation or environment change was made to turn an unmet check into a pass.

The final evidence audit identified that the existing standalone lifecycle runner
deletes each bootstrap configuration after use. Only its two affected smoke cases
were repeated per Windows configuration, with the same frozen sources/binaries,
to capture the actual complete configuration bytes before deletion. All six
processes passed again without timeout. `workers-config-*/observed-configurations/`
contains those observed raw inputs, and each qualification records why this
bounded repeat was necessary. Earlier smoke results and runtimes remain preserved.
No pipeline or unrelated historical matrix was repeated for this evidence gap.

## Correction source and consumer identities

Current source manifest SHA-256: `ab534466d9a1351091178a6f74482abcb3ea408963192314db7017d757603fa9`.
The exact production/test delta is `qualified/delta-from-candidate6/identities.json`;
all other 53 frozen inputs match candidate 6. The maintained record is sealed
separately from source inputs so review/status prose cannot change binary identity.

All five maintained engine/test targets were rebuilt. The Windows standalone
RenderingWorkersFixture and its LifecycleExecutive smoke dependency were explicitly
built on x64 Debug/Release and Win32 Debug, then startup and independent completion/
shutdown were checked with saved actual bootstrap bytes. The existing standalone
project has no Linux target; no new portability target was introduced.

Current native paths are x64 Debug/Release required-validation headless W1 and
presentation-configured W2; Win32 validation-off headless W1 and presentation W2;
GCC/Clang validation-off headless W2. No required-layer failure was rerun solely
to reproduce the known environmental limit. The three candidate-6 actual failed
required attempts remain explicitly old-binary evidence and unmet limits in the
map. Linux WSI remains unsupported. Controlled faults and intentional exit-23
retention paths are not installed-driver failure or successful cleanup claims.
