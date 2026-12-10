# Vulkan Stage 1B.3 implementation

Status: D1B3-1 diagnostic correction and available targeted qualification complete,
awaiting narrow independent re-review, 9 December 2026. This is not stage acceptance or
authority to commit/push. Missing native qualification remains explicit below.
The complete reviewed boundary is
[the 1B.3 handoff](rendering_vulkan_stage1b3_handoff.md). Accepted 1B.1/1B.2 records
and their frozen evidence remain authoritative for those earlier deliveries.

## Checkout and preservation

Implementation uses the reserved shared main checkout, without a branch/worktree
or subordinate chat. Independently observed HEAD is
`fce96aa325518e3b2370d2f308e465c3cf16914b`; the index was empty. Read-only Windows
and WSL process inspection found no competing engine/build/compiler activity.
The GIGABYTE utility historically named GCC.exe was not treated as a compiler or
terminated. The overarching coordinator acknowledged the acquired exclusive
source/build/output window. The initial window release is recorded in final-20261209/release.json. After the three P2 reviews, a fresh correction window was acquired with all 67 dirty paths archived in correction-preflight-20261209; its release is recorded separately in correction-20261209/release.json.

Evidence root: `build/validation/stage1b3-implementation-20261209/`.
`preflight/raw/`, its manifest and status preserve every one of the 32 starting
dirty paths. `preflight/source-before.zip` and its manifest preserve implementation
inputs before edits. Additional originals are under `preflight/additional-source-before/`.
The environment test catalogue's original is reconstructed from HEAD and is
identified as such, rather than claimed as a pre-edit raw capture.

The handoff, focused design record and overarching stage plan are coordinator-owned
and outside implementation edits. Their dispatch hashes are respectively
`7f3f73cc234359de8b0bb1ec66481baf5edd9d370e549cbedb31fc19345581e9`,
`e43ae42bf2143d150a784d1d51c80f05fa38139130bb701748c9232fdd75e675`, and
`b54235694925c8e9fe7cdb035f88ab250d5a32a0ba1260e6da6173de0b5a9fd3`.
During preflight the plan had legitimate intermediate coordinator bytes
`01fcf5375bca45fceb6060dd03acaef591ca84a44cc427b53a2e8d66f116e019`.
The coordinator's final dispatch plan was
`cb2d17c8db1c49b1cc0afa8830711df4034aa6a62642c1d4cf8de06ba95d7305`, preserved
separately as `preflight/external-plan.final.md`. Neither is restored to earlier
bytes. The coordinator's exact delta proof remains in
`build/validation/stage1b3-overarching-dispatch-20261209/`.

The later independent-review coordinator delta advances only the stage plan to
`2b141d26e2048335ece6df082ad82cbdd9969b6264c717fea0e151ab67792d0a`.
Its exact bytes are preserved in correction-preflight-20261209/external-plan.review.md
and its proof in build/validation/stage1b3-overarching-implementation-review-20261209/.
No earlier plan bytes were restored.

## Implementation boundary under qualification

`vulkan_session.hpp`, `vulkan_session_owner.cpp`, `vulkan_session_prep.cpp` and
`vulkan_session_native.cpp` add one explicit retained session conversation and
Rendering-owned native ledger. RenderPrep owns prepared pipeline children;
Platform retains native window ownership. Ordinary startup remains dormant.
The wire messages in `vulkan_messages.hpp` use final version 1, 48-byte layouts,
explicit reserved fields and Win32 pointer-padding checks. Execution-gate ACK,
native cleanup, pipeline pin retirement, result return and local result consumption
are independent obligations. Closure disposes local terminal bookkeeping without
requiring application `take_result`, while exact remote returns remain serviced.

Integration changes span device/instance retirement guards, pipeline withdrawal and
baseline effect epochs, coherent window observation and delayed worker wakes.
Current queue mapping comes from fresh successful ensure evidence; creation-purpose
labels remain provenance. A separate session-native predicate protects every
dependent parent retirement independently of pipeline child-scope closure.

The native ledger uses fixed storage for at most 16 actual images, FIFO, one
graphics submission in flight, zero-time acquisition and independent per-image
maintenance presentation fences. Each progress step issues at most one native call.
Acquisition cleanup uses a separate wait-only submission when needed. Unknown
outcomes retain ambiguous native obligations. Fence/resource-release counts make
no displayed-frame or scanout claim.

## Development evidence (not final acceptance)

Each development build captures exact source inputs and prior output bytes before
overwriting them. `build_attempt.py` records build command, PID, exit and source
stability. Final qualification will use a separate frozen package.

| Attempt | Observed result | Scope and disposition |
| --- | --- | --- |
| development-01 | Build exit 0; inputs unchanged | Initial x64 Debug affected test/Rendering compilation. |
| development-02 | Build exit 0; inputs unchanged | Added controlled native adapter. Exact executed test binary/PDB retained in test-binary.zip. |
| development-02/session-native | Exit 0, 6,231 assertions | Controlled adapter only; no installed-driver or visual evidence. |
| development-02 effect schedules | Four schedules exit 1 | pipeline-peer-effects, pipeline-peer-offer-effects, pipeline-peer-baseline-0 and -1 exposed missing fixture gate routing and obsolete immediate-ACK assumptions. Raw failures retained; fixture correction and rerun pending. |
| development-03 | Build exit 0; inputs unchanged | Closure, evidence freshness, budget, refresh and native-failure corrections. All five affected controlled schedules above now exit 0; exact binary and raw process results retained. |
| development-04 | Build exit 0; inputs unchanged | Regenerated current triangle fixture. This test-project build did not rebuild the production Rendering DLL; no native run used it as if it had. |
| development-05 | Full x64 Debug solution build exit 0; inputs unchanged | Refreshed host and production modules before the first installed-driver run. |
| native-01 | Engine exit 0; runner exit 1 | 600 accepted presents, complete graphics/presentation drain and exact joins. Effective layer activation was present, but the runner expected different startup wording. Raw failed qualification remains preserved. No visual capture: window ended before capture. |
| native-02 | Engine and runner exit 0 | Same development-05 native source/binaries; corrected runner preserved separately in runner-inputs.zip. 600 accepted presents and complete cleanup. Layer startup explicitly lists core, synchronization, parameter, object and thread checks. Computer Use capture failed; no visual qualification. |
| development-06 | Build exit 0; inputs unchanged | Isolated native suite, 15/16 combined session/window schedules and affected pipeline-window-3 passed. session-window-8 failed one assertion: repeated suboptimal rebuilt twice for an unchanged fingerprint. Raw failure retained. |
| development-07 | Build exit 0; selected checks exit 0 | Corrected fingerprint update ordering; made dispatch lookup one call per progress step and added supplied-budget timing diagnostics. Native, session-window-0/8/10/15 passed. |
| development-08 | Build exit 0; checks exit 0 | Expanded native suite: 15,031 assertions across creation/record/reset/submit/present/fence/release/loss/bounds and every missing dispatch entry. Session/window protocol negatives: 2,239 assertions including unreadable descriptors rejected before dereference, separate busy terminal and retained-result validation. |
| development-09 | Build exit 0; four worker-window schedules failed | The new worker fixture omitted Rendering's independent Platform dependency request callback. Failure occurred before window/device creation; all raw failures retained. |
| development-10 | Build exit 0; three worker schedules passed, late-terminal schedule failed | Corrected independent dependency routes. Late arrival after local preparation exposed a real admitted-start rejection; the FIFO peer marker had not yet arrived. |
| development-11 | Build exit 0; four worker schedules passed | Corrected admitted-start versus local preparation. Both preparation orders, held graphics/presentation and copied/late local terminal disposal pass without application consumption. |
| development-12 | Build exit 1; no binary executed | New diagnostic exceeded the existing 128-byte format capacity. Exact failed source/output retained; split into two bounded identity/obligation records. |
| development-13 | Build exit 0; native and 15/16 new boundary schedules passed | All seven published-wake-failed outputs, stop/cancel pressure, coalesced exact gates, queued start and pre-submit closure, DPI/revision and close/input retention passed. Provider-stop cleanup passed its native assertions but the outer fixture expected no_window instead of unavailable. |
| development-14 | Build exit 0; all new guards except one fixture assertion passed | Corrected provider-stop expectation. Current created-family mapping, headless prepared-resource use, missing capability/format/entry checks, rebuild failure and absolute-deadline ingress/diagnostic checks pass. Actual Host join with unresolved injected session ledger exits expected 23, 128 assertions. Held transition passed cleanup but a test predicate consumed its result twice. |
| development-15 | Build exit 0; transition and six authentication cases passed; two allocator cases failed | Fixed destructive test predicate. Actual worker source/address/token rejection passes with unreadable payload pointers. Allocation injection missed the vectors' construction-time allocator binding; both raw failures retained. Generation exhaustion passed. |
| development-16 | Full solution build exit 0; corrected allocation cases passed | Reconstructed empty test vectors under the intended failure allocator. Final-version descriptor size assertions compile. |
| native-03 | Engine/runner exit 0; no visual capture | Exact title filter used MorphicEngine instead of the actual Morphic Engine caption; independently recorded PID/window and all native checks pass. No visual claim. |
| native-04 | Engine/runner exit 0; initial black image retained | Corrected window selection and activation. Capture preceded drawing; later capture found the already-closed window. No triangle proof from this attempt. |
| native-05 | Engine/runner exit 0; actual triangle/gradient observed | Bound to PID 86096, HWND 135444, native thread 6276. visual-series.json and visual-observation.json bind five captures to exact development-16 inputs. Images 2–4 visibly show the triangle/gradient; images 0–1 show initial black. Core/object/thread/parameter and synchronization validation are confirmed active, 600 complete frame duties and clean joins. |
| development-17 | Build and three controlled schedules passed | Lost-submit/successful-fence accounting and both active peer-loss orders passed; loss cases intentionally exit 23 with retained remote parents. |
| qualification-candidate-01 | Successful build; superseded before runtime checks | Preserved exact source/binaries before adding idle-Prep, coalesced-resize and loss-classification coverage. |
| qualification-candidate-02 | Successful build; targeted native test failed two assertions | Device loss followed by surface loss incorrectly entered ambiguous retention. Exact failed source, binary and red output retained. |
| qualification-candidate-03 | All five builds, controlled schedules, workers and four native runs passed | Exact successful evidence retained, including direct visual triangle/gradient. Superseded only by the bounded repository-formatting correction. |
| qualification-candidate-04 | Builds/runtime qualification passed; independent review CHANGES REQUIRED | Original composite final seal 6e358f27... and UTF-8 record correction abf2a94a... remain immutable. Three P2 compositions H1B3-1/P1B3-1/F1B3-1 required bounded correction. |
| qualification-candidate-05 | All builds and four native runs passed; Win32 W46 test assertion failed; superseded | Aggregate test-turn call assertion counted two actual bounded worker invocations as one. Self-review additionally found the paused final-device-loss cleanup wake and selected-fixture closure consumer gaps. All exact outcomes and visual evidence retain their candidate05 identity. |
| qualification-candidate-06 | Bounded correction qualification below | Includes the two further bounded completion/closure fixes and per-actual-invocation budget assertions. All development failures are separately retained; see correction-regressions.json. |

## Diagnostic correction D1B3-1 — candidate07

The focused and overarching candidate06 reviews resolved H1B3-1, P1B3-1 and
F1B3-1, with Host/Foundation and Platform scoped clearances. They required one
further P2 correction: direct owner observation/query completion polling bypassed
the native-call budget-overrun diagnostic. Candidate06 and its complete evidence
remain immutable under seal `e25b3a650556ec93369079b26b2f646081d67a480b13a5c9f561a0a1e2767863`.

This diagnostic supplement changes two Rendering files and four test files;
1,013 other source inputs are identical to candidate06. `diagnostic-boundary.json`
and `diagnostic.patch` enumerate the exact delta. `SStepTiming` is shared by
the direct `completions` wrapper and `progress`; nested paused progress uses a
private untimed `poll_completions` body. The guard is active only after that body
actually performs a native status call. Delayed calls log one identified warning;
skipped/no-work polling logs none. There is no persistent timing state, wire/API
version change, lifecycle policy change, or new admission permission.

Current evidence root is `build/validation/stage1b3-implementation-20261209/qualification-candidate-07/`.
Current source manifest SHA-256 `77de6aed253b391b3a227ab61f3e2475713d2fc3721f9e05af64e347353b011b`;
source ZIP `168d14eded27318fe308a5de5d7f479efc6885bdde25463370b801ac2ca0de41`. The separate exact supplement is
`diagnostic-20261209/`; `seal.json`, independent verification and release records
bind its source, binary, configuration and raw evidence. Contracts remain final
version1 with no transitional path; each affected fixture was regenerated.

| Configuration | Affected build commands | Targeted processes |
| --- | --- | --- |
| x64-Debug | 3, all exit0 | 16, all expected outcomes |
| x64-Release | 3, all exit0 | 16, all expected outcomes |
| Win32-Debug | 3, all exit0 | 16, all expected outcomes |
| gcc-Debug | 1, all exit0 | 3, all expected outcomes |
| clang-Debug | 1, all exit0 | 3, all expected outcomes |

All 11 commands rebuilt the affected final engine/consumers, including Windows
RenderingWorkersFixture and LifecycleFixture. The 54 targeted processes contain
49 exit0 outcomes and five intentional retained-parent exit23 outcomes. Those
five `session-terminal-peer` runs prove retention at an explicit failure boundary,
not successful cleanup. Raw commands, PIDs, logs, actual binary hashes and exact
before/after outputs are preserved per configuration. Unaffected passing full
matrices were not repeated. `diagnostic-case-map.json` maps the changed guard and
all affected regression compositions; W82–84 run on all three Windows builds,
while direct/nested native diagnostic guards run on all five configurations.

`diagnostic-regressions.json` preserves all five development attempts. Red01/02
failed test compilation/include policy and executed no binary. Red03 preserves
an additional authored-fixture timing mistake. Red04 uses all 83 exact candidate06
Rendering inputs and reproduces the missing direct warnings plus the nested
skipped-poll false warning; its delayed nested route passes. Green01 passes all
four targeted processes. Final tests retain the one-call bound, finite remaining
wakes, held graphics/presentation proofs, no cached drawing, cleanup and worker
preparation/stop obligations. A timeout or diagnostic never authorises retirement.

One fresh x64 Debug two-worker installed-driver run uses candidate07:
PID `69812`, HWND `8523412`. Required core/object/thread
and synchronization validation are confirmed active, with 600 acquired,
submitted, accepted-present, graphics-completed and presentation-release counts,
complete child/parent drain and exact paired preparation/stop/destruction/Host
joins. The returned raw visual PNGs and direct observation record bind the
triangle/gradient to that PID/window, source, binary and isolated layer configuration.
There is no scanout or displayed-count inference. `loaded-modules.json` records
the loaded loader/driver/layer identities. `reused-evidence.json` explicitly retains
the other full native/visual/worker evidence as candidate06 evidence; none is
relabeled as candidate07 execution.

Win32/WSL required Khronos layers remain absent and Linux native WSI unsupported.
Controlled faults and retained-parent failures remain distinct from actual driver
runs. Fresh read-only environment inventories retain these limits; the initial
sandbox-denied Windows registry read is recorded as a failed observation before
the successful authorised read. No environment installation or persistent setting
change occurred. Prior failed attempts and unknown outcomes remain preserved.

The fresh diagnostic preflight archived all 67 dirty paths and verified source,
HEAD/index and Windows/WSL process ownership. The legitimate external plan delta
to `c8d27c6758dad216164dde0d50b94055afea7acc308b3bb8e0e1dd0e47cf6543`
is archived separately in `diagnostic-preflight-20261209/`; no coordinator-owned
document was edited or restored. Independent final preservation/process checks
and explicit window release are recorded in the supplement. Narrow focused and
overarching re-review plus affected-owner applicability remain required; this
record confers no acceptance, commit, push or later-stage authority.

## Reused candidate06 evidence and acceptance mapping

The following source/build/runtime tables and complete acceptance map retain
their candidate06 meaning. They are historical evidence reused for unchanged
behavior, supplemented by the candidate07 delta and targeted results above.
Paths in those sections resolve under candidate06 unless explicitly stated.
Their original exact record remains archived with the candidate06 seal.

## Candidate06 source and configuration evidence

Candidate06 evidence root: `build/validation/stage1b3-implementation-20261209/qualification-candidate-06/`.
All relative evidence paths below are inside this root. `sources.zip` preserves the
exact compiled source inputs; `sources.json` hashes each input. `boundary.json`
enumerates every changed implementation/test/build boundary separately from
unchanged provenance inputs, including earlier accepted source and unrelated
branding. Coordinator-owned documents are excluded from implementation edits.
The final immutable package and its seal are recorded in `correction-20261209/` beside
this candidate. Failed development/candidate runs remain separately preserved.

The source remains final version 1: session start/result descriptors are 88/192
bytes; session and execution-gate wires are 48-byte, align-8 PODs with all offsets,
reserved fields and supported Win32 pointer padding explicitly checked. No
task-scoped compatibility or temporary contract path remains. Current fixtures
were regenerated by each configuration's rebuilt `pipeline-fixtures` case.

| Configuration | Build / consumers | Controlled cases | Worker handlers / standalone smoke |
| --- | --- | --- | --- |
| x64-Debug | 3 successful build commands; exact outputs archived | 90/90 pass | Pass / 2 affected startup/independent cases pass |
| x64-Release | 3 successful build commands; exact outputs archived | 90/90 pass | Pass / 2 affected startup/independent cases pass |
| Win32-Debug | 3 successful build commands; exact outputs archived | 90/90 pass | Pass / 2 affected startup/independent cases pass |
| gcc-Debug | 1 successful build commands; exact outputs archived | 7/7 pass | Pass / Windows standalone fixture not applicable |
| clang-Debug | 1 successful build commands; exact outputs archived | 7/7 pass | Pass / Windows standalone fixture not applicable |

For each configuration, `build-<configuration>/results.json`, `build.log`, consumer
logs and `after-output.zip/.json` identify commands, PID/exits and exact final
engine/consumer bytes. `before-output.zip/.json` retains overwritten bytes.
`checks-<configuration>/results.json` records each result and executed binary hash;
each case directory contains raw console/native diagnostics and process identity.
`fixtures.json` records regenerated fixture hashes. `workers-controlled-*` and
`workers-config-*` preserve watchdog results and exact transient bootstrap bytes.
Linux CMake caches and compile commands are preserved before/after the builds.
`provenance/external-inputs.zip/.json` additionally freezes 1,213 unchanged
external source/header inputs. All four external submodule HEADs match the root
gitlinks and have clean status; the unused nested googletest checkout remains
uninitialised. Windows build tracking and its supplement preserve actual compiler
commands/read sets and lastbuildstate (v143, VCTools 14.44.35207, Windows SDK
10.0.26100.0); `windows-tools.json` hashes the installed tool binaries without
confusing installation with selection. Vulkan-Headers remain the verified
1.4.321.0 pin, independently of the installed 1.4.363.1 validation SDK.
No unrelated passing 1A/1B matrices were repeated.

Three Windows cases intentionally exit 23: `session-terminal-peer` and
`session-window-55/56`. Linux also runs `session-terminal-peer`. Their assertions
pass because unresolved native/remote backing is retained at the explicit failure
boundary. They are not successful native cleanup. `session-terminal-peer` includes
an actual Host join with an injected unresolved local session ledger and no
pipeline-child-scope pin, independently testing the local parent gate. The two
window loss orders inject exact-link loss; they do not claim actual Host joins.

## Complete acceptance and guard map

`Wn` means `checks-<Windows configuration>/session-window-n/`; all 82 run in all
three Windows configurations. `Nn` is scenario n inside `session-native`, run in
all five configurations. `case-map.json` gives every scenario's explicit meaning.
All nine handoff acceptance rows map as follows; detailed native outcome branches
are separately enumerated below.

| Handoff row | Exact implementation boundary | Executed evidence |
| --- | --- | --- |
| Control/ABI | `vulkan_messages.hpp` layout/valid; `vulkan_session.hpp` descriptors; `vulkan_session_owner.cpp::receive/service`; `vulkan_session_prep.cpp::receive/service/close`; existing worker authentication | W1/2/12–32/46–51/59–64/74/75; W16 covers prefixes, reserved/padding, exact slot/session/generation/epoch and unreadable pointers; W17–20 exercise actual workers and H1B3/P2. |
| Actual capabilities | `CSessionOwner::ensured/admit/query`; private `CDevice::queue`; fresh device-control evidence | W39–45, W52/53; native missing-entry/setup loops. Current created queues and enabled maintenance are checked independently of provenance labels. |
| Frame ledger | `CSessionNative::progress/completions/poll/drain/failure`, fixed image array and per-image duties | N0–63 plus all-sixteen-fence paused loop; W3–5/31/39/65–72/76/77. Submit/present queues captured separately; no semaphore reuse before tracked completion. |
| Lifetime | Session pin `admit/finish`; independent `native_pending`; `vulkan_device_owner.cpp` close, transition, explicit retirement, independent surface and instance gates | W0–5/17–20/35–38/55–57; `session-terminal-peer`; installed-driver pin/child/parent retirement ordering and exact joins. |
| Window/rebuild | `CWindowSurface::current_observation`; `CSessionOwner::query/progress`; native old-generation drain | W5–9/33–38/54/58/65–72/76/77; native enumeration bounds; `pipeline-window-3`; Platform bridge retains independent input and non-retaining observation. |
| Effects | `CPipelinePrep::apply_effects` exact epoch barrier; session inhibit/gate/ACK; consumer withdrawal | W10/11/16/26/27/30–32/55/56/62/73/75; four affected pipeline effects/baseline schedules on all five configurations. |
| Servicing | Owner invocation deadline; native absolute poll deadline/remaining wake; worker next_wake integration | `session-native` deadline/999-ingress/5-second held-fence loops and N59; W17–20/57/65–72; controlled worker suite and standalone startup/independent smokes. |
| Native success | Explicit `triangle-present` test selector; `session_runner.py` isolated layer setup/activation checks | Four x64 installed-driver runs below; final Debug two-worker captures bind geometry/gradient to the exact PID/window/source/binary configuration. |
| Fault/limits | Native exact partial ledger and loss classification; bounded counters/slots/generation/facts allocation | N1–63 plus missing-entry/setup loops; W16/38/41–45/52–56. Unknown native results retain, actual-loss semantics are controlled injections, and missing backend/layer qualification remains explicit. |

| Explicit guard | Source and exact check |
| --- | --- |
| Dormant ordinary startup; no production Executive workflow | `CPrepPeer` explicit RunTests selector only; controlled worker and standalone startup smoke; Executive source unchanged. |
| One session; no unbounded replies; immutable backing; exact duplicate stop/cancel | Owner/prep fixed state and `receive/service`; W12–16/21–30. Busy terminal has its own bounded slot; W16 covers late duplicate cancellation after return. |
| H1B3/P2 local discard independent of remote returns | Prep `close/progress/receive`; W1/2/17/18 with no application take_result and busy return; W78–81 compose selected-fixture closure, busy failed scalar reply and both worker preparation/stop orders. |
| No descriptor reads after loss; copied native handles continue local drain | Owner `lost`, copied bundle/setup; W55/56 and actual joined retention fixture. |
| Native gate independent of pipeline child scope and CPU join | Device owner `retire_device/retired/service_local/native_children`; `session-terminal-peer` deliberately has no child-scope pipeline pin. |
| Normal finite/stop cleanup retains healthy parent/bundle | W0/14/57 plus native session result before explicit fixture-wide withdrawal. |
| Fresh audit/ensure/recipe under acknowledged epoch only | Prep `start` rejects current-selection replay; owner `ensure_started/ensured/admit`; W10/16/30–32/52/53. |
| Uncertainty does not erase known/incomplete/unstored impacts | Pipeline `apply_effects`; W10/11 plus four affected baseline/effects cases. |
| Gate ACK means admission closure, not GPU proof | Owner gate before service ACK; W10/11/30/31 with held graphics/presentation. |
| One immutable published gate plus latest unpublished epoch | Prep inhibit/gate_reply; W26/27/30. Wrong/older ACK does not settle newer state. |
| All retire paths preserve local native children | Explicit gates at device-owner grant/loss/transition/ordinary close/independent-compute surface paths; W3–5/19/20/35–38/55/56 and joined fixture. |
| Current coherent ready/open snapshot and exact binding | Window `current_observation`; owner before query and recheck; W6/7/33–36/58. No cached install on retry. |
| Pixel size, minimize pause, revision-only preservation and coalesced rebuild | W5–9/33/34/58. Same-fingerprint suboptimal bounded to one rebuild; repeated outdated pauses. |
| Old swapchain destroyed before null-oldSwapchain replacement | Owner query generation and native drain; W5/8/38/58; adapter asserts old-generation object count. |
| FIFO, <=16 actual images, bounded three attempts, positive extent | Native setup/enumeration and owner query; N25/26/33–35 and invalid-setup loop. |
| Actually created queues, exact enabled KHR/EXT entries, no alias fallback | Owner admit and resumable session dispatch; W39–45, 31 missing-entry variants and setup loop. |
| Proper attachment layout, external barrier, concurrent distinct-family sharing | Native render/submit states and controlled command callbacks; N0, W39 and all four synchronization-validated driver runs. |
| Frame budget counts accepted presents; drains every remaining duty | Native result counters and owner budget; N0/19–22/40/56, W0/15/57; native runs each 600 accepted presents. No displayed count. |
| At most eight native calls / one draw-present per invocation; supplied budget | Implementation uses at most one session native call per progress invocation, dispatch included; adapter counts every call; N59; worker budget hook precedes event handling. |
| Absolute 1ms polling; remaining wake; no ingress starvation/callback spin | Native poll/defer/next_wake and window retry deadline; exact 999-intervening-ingress controlled checks; held graphics and present diagnostic loops. |
| Five-second diagnostic cannot authorise destruction | Held-fence tests cross six seconds with all 16 native handles retained, then explicitly release proof; identity includes instance/device/session/resource/swapchain generation and pending masks. |
| Allocation and arithmetic exhaustion refuse without stale authority | W16/52–54, N56, actual-count and setup bounds; final Win32 size/padding compilation and protocol negatives. |

## Native outcome table coverage

| Reviewed native branch | Controlled scenarios |
| --- | --- |
| Acquire success/suboptimal ownership | N0/18/23/57/58 |
| Zero-time acquire timeout/not-ready, no acquired state | N16 plus absolute-deadline loop |
| Acquire out-of-date / surface-lost | N17/43 |
| Partial create/record/reset failure and reset without submit | N1–15/32–39/51/52/54/58 |
| Submit success and host/device OOM no-enqueue | N0/19/30/47 |
| Cleanup-only acquired semaphore consumption / retry | N19/30/36–39/47/48/54/57/58 |
| Present success/suboptimal | N0/18 and window W8 |
| Present out-of-date/surface-lost enqueued waits | N21/22; W9 |
| Present host/device OOM no-enqueue | N20/40 |
| Separate graphics and per-image presentation success/not-ready | N27/28 and held-deadline loops; W3–5/19/20 |
| Release success / surface-lost / device-lost / unknown | N19/31/49/55/63 |
| Whole-generation device loss, including successful later fence observation | N44–46/48/49/54/60–63; owner drain is latched before subsequent native progress. |
| Unexpected/validation-failed outcome retains ambiguous duties | N23/24/50–55; explicit retained-parent joined fixture. |
| Paused final presentation proof reports device loss, host OOM or unknown | Additional three-fault loop in `session-native`: a cleanup continuation or finite diagnostic wake remains; unknown outcome retains all unresolved native duties. |

`session-native` also tests every required core and both exact KHR/EXT maintenance
entry-point absence and invalid actual prerequisites. Controlled Vulkan/native
adapter outcomes are not actual installed-driver fault observations. Real driver
OOM, device/surface loss and ambiguous native failure were not induced.

## Candidate06 installed-driver and visual qualification

| Candidate06 run | PID | Engine/runner | Result |
| --- | --- | --- | --- |
| x64-Debug, 1 worker(s) | 82612 | 0 / 0 | Required layer and synchronization validation active; 600 accepted presents and complete drain/joins |
| x64-Debug, 2 worker(s) | 92468 | 0 / 0 | Required layer and synchronization validation active; 600 accepted presents and complete drain/joins |
| x64-Release, 1 worker(s) | 84476 | 0 / 0 | Required layer and synchronization validation active; 600 accepted presents and complete drain/joins |
| x64-Release, 2 worker(s) | 2004 | 0 / 0 | Required layer and synchronization validation active; 600 accepted presents and complete drain/joins |

Each `native-*/run/results.json` contains effective activation checks and native
counts. `inputs.json`, runner-input archives, `bootstrap.cfg`, copied settings,
validation configuration, exact installed layer manifest/DLL and ordered/raw logs
bind the run. `loaded-modules.json` in all four final runs
identifies the actual loaded Vulkan loader, GPU driver and validation layer hashes.
Candidate-03 Debug one-worker's sandboxed read-only module monitor could not
observe modules; its failed observation is preserved separately. Final module
inspection uses explicitly authorised read-only access to each owned process.

Final visual proof is `native-x64-Debug-workers-2/visual-observation.json`, with
exact PID/HWND/native-thread/source/binary/configuration identities and explicitly
identified visible captures. Direct inspection confirms triangle geometry and
the interpolated green/pale-yellow/pink gradient on black. Every black capture is also retained without a triangle or per-present visibility claim. Candidate-03's first
Debug run had an overescaped screenshot selector; its failed capture remains
separately recorded. Fences and accepted-present counts make no scanout/displayed
claim.

The visual observation record also preserves a preview/PNG discrepancy: two
tool previews appeared black while their returned PNG bytes matched the visible
triangle. Direct saved-PNG inspection resolved this; the initial metadata remains
archived. Candidate05's corresponding old classification is corrected in this
record's linked observation disposition without changing its immutable evidence.

Win32 required installed-driver validation remains unmet: the installed SDK has no
Bin32 Khronos validation manifest, and no suitable registered Win32 layer was
found. WSL has no Khronos validation layer; native Linux WSI remains unsupported
at this stage. `linux-environment.json` in this candidate records exact
GCC/Clang/CMake identities and installed layer manifests. Separate final Windows/WSL process inventories confirm release after owned work exits.
Controlled tests and off-mode runs do not substitute for these missing gates.
No layer or dependency was installed and no persistent environment setting changed.

## Review and release boundary

Final source/binary/raw-evidence sealing and preservation/process checks are
recorded separately in `correction-20261209/`. Focused implementation review, affected
Host/Foundation and Platform re-review, and overarching reconciliation remain
required. Any correction gets a separately preserved bounded package. No stage
acceptance, commit or push authority follows this record.

## Bounded correction review findings

Parent: immutable `final-20261209/` plus `record-correction-20261209/`. All four reviews withheld acceptance for three P2 findings. This package changes no coordinator document, Host or Platform production interface, wire version, workload recipe or later-stage scope.

The correction delta is six Rendering production files and four test files, enumerated with before/after hashes in `correction-boundary.json`; the other 1,009 frozen source inputs remain unchanged provenance. The original complete implementation boundary is separately retained in `boundary.json`.

| Finding | Correction | Exact regression evidence |
| --- | --- | --- |
| H1B3-1 | Retain ensuring until the exact prerequisite terminal is consumed; authenticate its control slot; let closed device control independently dispose local terminal and service remote return. The selected triangle fixture replies failed during closure without waiting for a discarded local terminal or claiming native cleanup. | W59–64/74/75/78–81; correction-red-01/02/04/05 and correction-green-01/02/03/04; final Windows configurations and shared native guards on all five. |
| P1B3-1 | Rotate completion polls across graphics and every pending image during pause/observe/query, with absolute deadlines and no new frame admission; drain an acquired image before entering a potentially unreadable refresh; schedule cleanup when a paused final proof reports a known native fault. | W65–72/76/77; all-sixteen-image and paused final-proof device-loss/OOM/unknown native guards; correction-red-02/03/04 and correction-green-02/04; one native call per session invocation. |
| F1B3-1 | Synchronize a strictly newer proven unexposed epoch despite a prior closed gate; keep that gate closed and invalidate ensure authority until fresh explicit admission. | W73 and existing W10/30–32; old result/ACK/current-selection/wrong-generation and pending-use negatives. |

`correction-regressions.json` records every development attempt, actual failures and production-source equality for red runs. The first green attempt retained two authored-fixture failures honestly; corrected fixtures and substantive expanded compositions passed in correction-green-02; correction-green-03 fixes the two immediate-continuation assertions, with both cases passing. Correction-red-04/05 reproduce the additional two gaps against exact candidate05 production; green04 passes the targeted fixes. Candidate05 W46 failed an aggregate test-turn assertion; the final per-worker-invocation assertion checks the actual supplied-budget contract. Required cleanup/retention and missing-layer limitations are unchanged.

Candidate06 source manifest SHA-256 `1de58890dc4daa68b5bfcb496eac2ddf33443e09edb7450ba75d97d7988e3897`, source ZIP `1aef7eebacc81b13d619e5d82889e4d295bddfcc75eb1e2ef577451d556d6ebe`. The bounded production/test delta versus candidate04 is frozen in `correction-boundary.json` and `correction.patch`. Original candidate04 binaries, source, visual evidence and failed attempts retain their original identities; none is relabelled as corrected-code execution.
