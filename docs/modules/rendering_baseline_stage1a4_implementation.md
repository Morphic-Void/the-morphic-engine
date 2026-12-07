# RenderPrep baseline stage 1A.4 implementation and evidence

**Corrected implementation submitted for independent review. Acceptance pending.**

Ritchie's 7 December 2026 dispatch authorised this bounded implementation in
shared `main`, using Astra 6 Extra-High. The Rendering coordinator's complete
[baseline handoff](rendering_vulkan_baseline_handoff.md) remains the acceptance
contract. This record does not authorise a commit, push, later stage, GPU resource
creation or a new implementing chat.

## Preserved starting point and shared window

The implementation started from `d64af496b6f8b06b37823345c225141bde0959d9`,
whose sole parent is `3b29a7332585097cf2b626d1c432d3402a1c0af0`. Initial inspection
found an empty index, no production delta, and 27 dirty documentation paths
(21 tracked, six untracked). Those exact raw files, statuses and SHA-256 identities
are archived under `build/rendering_baseline_stage1a4_20261207/initial/`.
The exclusive source/build/output window was acquired after the process and
checkout checks. It is released with this frozen submission; subsequent corrections
require coordination of another source/build/output window.

Dispatch handoff SHA-256:
`6fba51862f65377631e021a78343706d1c15d33c969673ffebecb875eb3ef25c`.
Focused reviewed record SHA-256:
`91b336b542129e6a8d97fb4dbd2f58714401b0393d727c03626d1fe276a2d8aa`.

The overarching coordinator separately updated `docs/backlog/shader_system_stages.md`
from `bb72c57bfb7b1c3a9112fe797d64cd8176c5cbd34a6e35b5d7da804c0a74fd54`
to `5e8f0fd63ab4be5bf3cfae6e4306a733a09ce72c889bf786b3f9de060f2dfa25`.
Both versions are preserved; the final version is archived in
`initial/external-coordinator/`. The intermediate `60f9a716...` was the coordinator's
in-progress edit, not implementation work. This plan is outside our source boundary.

`preserve.py` verified 379 predecessor binary identities and their archived copies
against the accepted Host/file package. Matching live outputs refer to that immutable
archive; differing live outputs were copied before reuse. `initial/prior-binaries.json`
records the disposition. `initial/base-source-manifest.json` captures 975 initial
source inputs. Prior failed attempts, accepted packages and commit audits remain intact.

## Implementation boundary

`CBaseline` is a private RenderPrep owner beside `CAuditCapture`. Check(current or
refresh), exact-revision RetrySave, exact Cancel and once-only TakeResult share one
mutating admission and reserved owning result. Direct capture stays excluded until
that result is taken. Correlations, revisions and Host slots never wrap. Status,
read and inspection use owned CPU data. Ordinary startup remains dormant; the first
explicit Check loads the fixed configured Host logical path before requesting Vulkan.
The default is `state:/rendering_device_display_audit.bsd`. Native fixtures configure
their own isolated path and never use the normal baseline leaf.

The live 1A.3 report/native map, adopted historical CPU block and successful disk-save
provenance remain separate. Loading cannot restore instance/grant/device authority,
selection or enabled settings. Equivalent observed metadata may advance memory
without rewriting a known-saved equivalent. A failed save remains unsaved through an
equal observation. Usable uncertain observations can be adopted, but uncertainty
alone does not trigger a rewrite; explicit RetrySave records them without asserting
compatibility. A later successful read establishes disk status without rolling the
adopted CPU block back.

`CBaselineReport` copies aligned raw backing-file bytes before Host disposal, enforces
the 16 MiB ceiling and validates current exact declarations, profile, version and
Rendering/Platform semantics. Allocation/work failures remain unresolved and inhibit
overwrite. Rejected evidence is independently owned and bounded to 64 KiB; oversized
contents are uninspected. Canonical version-1 discrimination remains strict. No
engine-owned layout/format marker changed, and no legacy compatibility was introduced;
the unrelated existing baked-container format version is unchanged.

`CBaselineComparison` uses 502 explicit field classifications and typed sorted
records. Vulkan correspondence requires a unique exact device UUID. Platform keys
use native paths and unambiguous within-report associations, preserving native scopes
and uncertainty instead of promoting LUID, labels or order into persistent identity.
Full mode/filter tuples, reduced rationals, masks, remapped references and multiset
multiplicity are compared without serialized-report or padding equality. Known
independent facts retain changes and dependency impact beside uncertainty. Mandatory
environment invalidation is independent of adoption/save, and rebuild execution is
not-applicable. The existing 16 MiB result, 64 MiB source/working, 262,144 record and
4,194,304 credit limits remain unchanged; sorting/comparison are serviced in bounded
steps, with sticky exhaustion and retained established impact.

Saving uses an exact immutable owned `BakedAssetTransfer` with save/baked/discard.
Submission busy retains that envelope; accepted work is never resent. Exact terminal
authentication and unexpected retained-asset disposal settle through cancellation
and preparation. Before adoption, cancellation preserves the prior block; afterwards
it does not roll back. An admitted save reports its actual result even under outer
cancellation. Owner/result/Host obligations remain pending through both preparations,
stops and actual joins. No shutdown save, new scheduler, cross-module opcode, generic
file mechanism or resource execution was added. Accepted Host primary/secondary/
orphan reporting and qualified replacement behavior are reused unchanged.

The explicit native module-test fixture adds an admitted-save terminal hold through
preparation. It is selected only by the existing explicit test request/environment
selector; it adds no ordinary application flow or public operation. Acceptance remains
subject to independent focused, affected-owner and overarching review of the frozen
source/evidence package.

## Evidence mapping

Every handoff row maps to maintained executable cases below. The completion table
and frozen manifests identify the final inputs; historical attempt records identify
the exact source/binary each earlier pass actually exercised. The controlled entry point is
`tests/vulkan_audit/run_tests.py --suite audit-controlled --binary <MorphicTests>
--case <case> --output-directory <unique evidence directory>`.

| Handoff row | Concrete cases and qualified evidence |
| --- | --- |
| First use/restart | `baseline-owner`, `baseline-reload`; `baseline_dormant.py` ordinary startup; `baseline_native.py` isolated missing first use and actual restart with CPU exact bytes/facts before Vulkan loading, no live authority and normal baseline untouched. |
| Host outcomes | Reuse accepted Host/file `qualified-<configuration>-host`, `qualified-<configuration>-ownership`, `qualified-<configuration>-native` and `faults-final-*` with immutable identities/limits. `baseline-load` consumes detailed missing/empty/oversize/allocation outcomes, protects unknown old files, owns rejected bytes, and disposes late/busy storage. |
| Layout/diagnostics | Reuse accepted `qualified-<configuration>-abi` and `protocols-final-*` old-size/contract/POD diagnostics matrix. No message layout changes. `baseline-counters`, `baseline-load` and boundary cases exercise exact local identity, owned diagnostics, bounded rejection and cleanup. |
| Validation | `baseline-invalid-{0..3}` covers 16 malformed/current-layout/version/reference/semantic inputs; `baseline-cpu` and `baseline-alloc-load` cover copy/validation exhaustion as unresolved. `baseline-load` proves overwrite inhibition and bounded rejected evidence. |
| Platform usability | `baseline-platform-{0..3}` full and six allowed unsupported/not-applicable subsidiaries; `baseline-usability-{0,1}` wrong subsidiary reason/failure/blocked, required query unsupported, unaccounted limited, canonical unsupported rooted/unrooted. `baseline-owner`, `baseline-reload`, `baseline-state` cover real-zero controlled inventory, absent provider, retained good baseline and newer failed/in-progress metadata. |
| Equality | `baseline-changes-{0..4}`, `baseline-gpu-{0..2}`, `baseline-devices`, `baseline-bounds-0`: reordered IDs/collections/storage/provenance, exact rationals, masks/raw qualifiers/filter context, scoped LUID changes, heap-reference remapping and typed multisets. |
| Changes/ambiguity | `baseline-cpu`, `baseline-changes-{0..4}`, `baseline-gpu-{0..2}`, `baseline-devices`: device/driver/environment change, absent/duplicate/conflicting identities, informational labels/modes, format dependency impact, known change with uncertainty and confirmed removal. Rebuild stays not-applicable. |
| Adoption/save | `baseline-owner`, `baseline-reload`, `baseline-state`, `baseline-counters`: partial live publication preserves good baseline; uncertainty-only adoption stays unsaved; failure does not become saved equality; exact retry/cancel and old read retry never roll back the adopted report. |
| File failure | Reuse accepted native/controlled `qualified-*-native` and `faults-final-*` temporary/write/flush/close/replace/cleanup evidence, including primary/secondary/orphan reporting and replacement qualification. `baseline-state` proves failed save preserves simulated old bytes and unsaved adoption; `baseline-files` applies real file round-trip/replacement to a controlled valid report. Windows native owner/save/restart is separate. GCC and Clang Linux file runs passed. |
| Lifecycle | `baseline-boundary-{0..15}` covers exact cancel/preparation at owner and capture boundaries, late load/save, retained submission/cleanup pressure, no new work and one terminal. `baseline_native.py --save-preparation` retains the actual admitted save terminal through close and proves both child preparations before stops and actual joins. Reuse unchanged W1/1A.3 busy/stale/native-grant retirement evidence. |
| Bounds | `baseline-cpu`, `baseline-alloc-load`, `baseline-alloc-compare`, `baseline-bounds-{0..6}`, `baseline-bounds-loaded-{0,1,3,4,5,6}`, `baseline-counters`: input/output/working/record/work/revision/slot limits, 40 selected allocation positions per load/compare, 1,024-mode serviced sorting, cancellation and preserved established impact without false equality/adoption. Allocation-site coverage is selected, not exhaustive. |

Required final affected builds: Windows x64 Debug and Release, Win32 Debug, GCC and
Clang consumers. Controlled processes retain 30-second watchdogs and native processes
120 seconds. Required Windows native runs cover required validation at one and two
Host workers, restart/reload, canonical Platform preservation and Release smoke.
Linux native file evidence is separate from native combined discovery: the current
non-Windows Platform backend supplies no canonical report for that acceptance path.

## Attempts and limits

The evidence root is `build/rendering_baseline_stage1a4_20261207/`. Unique labels
retain failed and successful attempts. From `build-owner-debug-03` onward,
`attempt-inputs/<label>/manifest.json` and the adjacent copied source/build inputs
identify the exact compile input snapshot. Earlier exploratory compile inputs were
not fully archived at each edit; those attempts cannot serve as the final source
identity evidence.

- `build-report-debug-01`: x64 Debug MorphicTests compile passed. This preceded the
  completed owner/comparison implementation.
- `report-query-debug-01`: existing controlled query/field-inventory regression
  passed against that exploratory binary; it is not baseline acceptance.
- `build-owner-debug-01`: failed policy checking for new private source include and
  placement registrations. Narrow registrations were added.
- `build-owner-debug-02`: failed compilation on local string/view API use and an
  explicit aggregate-construction rule. Corrections were made; no test pass is claimed.
- `build-owner-debug-03`: failed the debug-event eight-argument bound; the new
  terminal log was reduced to the supported argument count.
- `build-owner-debug-04`: x64 Debug MorphicTests compile passed. Exact source/build
  inputs and executable/PDB are archived. `cpu-debug-01` found four once-only result
  failures after resource exhaustion; clearing the moved diagnostic corrected them.
- `build-owner-debug-05`: x64 Debug compile passed. `cpu-debug-02` passes the initial
  CPU comparison/validation cases. The first `baseline-owner`, `baseline-load` and
  `baseline-reload` runs failed because the new captured-zero fixture encoded absent
  topology. Canonical validation correctly rejected it; no pass is inferred for the
  affected schedules. The fixture was corrected to present-empty topology.
- `build-owner-debug-06`: x64 Debug compile passed. `baseline-cpu-debug-02` and
  `baseline-load-debug-02` passed. Owner/reload runs exposed fixture assumptions:
  immediate admission despite configured pressure, and an incorrect current-read
  reply mode. Both failures and the corrected schedules are retained.
- `build-owner-debug-07`: x64 Debug compile passed. `baseline-owner-debug-03`
  (5,150 assertions) and `baseline-reload-debug-03` passed. The new topology fixture
  failed strict canonical validation before comparison.
- `build-owner-debug-08`: x64 Debug compile passed. Added fixture diagnostics located
  the topology failure in mode validation. The integer-Hz fixture incorrectly used
  denominator zero; the canonical format requires `60/1`.
- `build-owner-debug-09`: x64 Debug compile passed. `baseline-platform-{0..3}-debug-05`
  passed full and all six allowed unsupported/not-applicable subsidiary variants.
  `baseline-alloc-load-debug-05` and `baseline-alloc-compare-debug-05` passed 40
  selected allocation-failure positions each, with empty allocator attribution after
  destruction. These are selected probes, not exhaustive allocation-site coverage.
  The comparison result-limit probe retains an established typed impact without
  pretending to contain a complete difference. Full native fixture self-comparison
  establishes equality; unavailable identity facts in limited variants remain
  unresolved. These are controlled fixtures, not native Windows discovery.
- `build-owner-debug-10`: x64 Debug compile passed. `baseline-changes-{0,1,3}-debug-06`
  passed reorder/local-ID/storage, rational, label/mode/mask/filter, scoped-LUID,
  profile fallback, successful-retry and device-replacement cases. Group 2 retained
  one failed assertion: removing a scoped GDI name did not actually make endpoint
  correspondence ambiguous. Its intended ambiguity case was corrected to contain
  conflicting persistent monitor evidence, without weakening comparison.
- `build-owner-debug-11`: x64 Debug compile passed. `baseline-changes-2-debug-07`,
  `baseline-platform-0-debug-07`, `baseline-owner-debug-07`, `baseline-cpu-debug-07`
  and `baseline-alloc-compare-debug-07` all passed. This includes mandatory known
  environment impact alongside unrelated uncertainty. The independent maintained
  baseline inventory checks 502 explicit classifications, including named mask
  bits, and rejects eight deliberate mismatches. The runtime coverage guard checks
  the same maintained structure/bit-field catalogue against checked declarations.
- `build-native-debug-12`: full x64 Debug solution build passed; 104 current outputs
  are archived with identities. `native-w1-debug-01` completed native discovery,
  saves and normal lifecycle, but the runner incorrectly expected numeric boolean
  log fields. This remains a failed runner attempt, not a final native pass.
- `native-w1-debug-02`: first use passed. Restart proved exact historical bytes and
  typed facts before Vulkan loading, then exceeded the Executive's existing
  30-second eligible-operation stall limit during the combined current/refresh
  inspection schedule. The process exited 1, without the required normal pair of
  preparations; it is not lifecycle acceptance. Its cancellation and actual joins
  are retained, not treated as normal preparation. The three boolean-parser edits
  were recovered from archived input and verified against the contemporaneous
  runner hashes in `inputs-exact-reconstruction/`; this is explicitly a verified
  reconstruction, not a claimed pre-run copy.
- `build-boundary-debug-13`: full x64 Debug solution build passed; 104 outputs are
  archived. `native-w1-debug-03` passed first use (21.38 seconds) and actual restart
  (27.41 seconds), required validation, exact CPU reload before Vulkan, canonical
  Platform preservation, successful saves, both preparations and actual joins.
  Scheduling is split into current first use and refresh restart under unchanged
  30-second Executive and 120-second native-process limits. `baseline-counters-debug-08`
  and all 16 `baseline-boundary-*-debug-08` groups passed. These controlled groups
  cover exact cancellation and preparation across baseline and capture boundaries,
  late accepted results, busy cleanup, and admitted save completion after cancellation.
- `build-baseline-debug-14`: full x64 Debug solution build passed. Adds conservative correspondence when a
  preferred native path changes but a Vulkan association remains, independent
  known-query proof for mode changes alongside unrelated uncertainty, stricter copy
  budget accounting, malformed historical fixtures and a native preparation fixture
  which retains an admitted save terminal. `baseline-changes-{2,3,4}-debug-09`,
  `baseline-invalid-{0..3}-debug-09`, CPU and both selected allocation groups passed.
  `native-w2-debug-01` passed actual first use and restart with required validation.
  `native-save-preparation-w1-debug-02` and `native-save-preparation-w2-debug-01`
  passed native operations with controlled scheduling: actual successful save
  terminal consumed after close, outer cancellation retained, then both child
  preparations before stops and actual joins. W1 `-01` failed before launch because
  its command named nonexistent `MorphicHost.exe`; its prelaunch failure record is
  retained. `native-dormant-w1-debug-01` passed ordinary startup with no baseline
  admission, Vulkan load or state file, plus normal preparation and actual joins.
- `build-extended-tests-debug-15`: x64 Debug affected test consumer build passed.
  `baseline-gpu-{0..2}-debug-10` and `baseline-state-debug-10` passed typed queue/heap
  multiset and heap-reference remapping, feature/limit/format/driver changes, absent
  UUID, newer failed/in-progress provider metadata, old read retry without rollback,
  and failed-save/cancel/retry state. All three large-mode groups failed: the fixture
  violated canonical per-catalogue sorting, then continued with an unready view and
  exited `0xc0000005`. No bounds pass is claimed from those attempts. The fixture
  was corrected to preserve canonical lists while relocating their storage, and
  comparison admission now rejects an unready view with an owned failure result.
- `build-final-fixtures-debug-16`: affected x64 Debug test consumer build passed. Adds
  the corrected large-mode cases, canonical usability veto/root fixtures, native
  file replacement over a controlled valid report, and scoped code-style changes.
  All three large-mode groups, CPU admission, usability group 0 and native file
  replacement passed (`*-debug-11`). The large comparison used 2,151,565 credits,
  14,534,464 peak working bytes and 2,049 differences over 2,398 serviced steps.
  Cancellation retained 1,972 differences and mandatory environment impact;
  working/result/work/record limits produced incomplete results without equality.
  Usability group 1 failed two fixture constructions because `native_identities`
  was encoded absent instead of the required empty span. Those failures are retained.
- `build-device-tests-debug-17`: affected x64 Debug test consumer build passed.
  `baseline-devices-debug-12` passes two-device re-enumeration, duplicate UUID,
  confirmed removal and successful zero device inventory. `baseline-usability-1-debug-12`
  passes the corrected canonical whole-unsupported root and unrooted rejection cases.
- The first completion builds used separate `completion-*` labels. These
  use scoped final style changes, without schema/message-layout or format changes.
  `completion-gcc-debug-19` failed before launch with WSL `E_ACCESSDENIED`; the
  authorised elevated retry `completion-gcc-debug-20` built the Rendering module
  but failed two test translation units because their new `UINT_MAX` uses lacked
  explicit `<climits>`. Neither attempt is a GCC completion pass.
  `completion-x64-debug-18`, `completion-gcc-debug-21`, `completion-x64-release-22`
  and `completion-clang-debug-23` passed. At that checkpoint, production binaries
  were built at 18; only two test-header inclusions differed at 21. The Debug consumer refresh
  is `completion-x64-debug-tests-24` (passed); Win32 uses solution platform
  `x86` in `completion-win32-debug-25` (passed).
  `native-w1-debug-04` passed required-validation first use and actual restart against
  production build 18. `native-w2-release-01` passed the same lifecycle/save/reload
  schedule against Release 22. Six selected Release controlled cases passed.
  `native-w2-debug-02` passed required-validation first use/restart against
  production build 18. The Release build retains LNK4020 warnings about Core PDB
  type records; the observed warnings are preserved in the complete build log.
  `gcc-targeted-final-01` passed eight selected cases; `clang-targeted-final-01`
  passed six. Both include `baseline-files` on actual Linux `/tmp` (ext2/ext3 family,
  WSL2 6.6.87.2, UID 1000), using a controlled valid Windows-profile report. This is
  native file replacement evidence, not Linux native Platform discovery. Runtime
  files and exact commands/results are copied into the corresponding package.
  `completion-win32-debug-25` passed. Its selected CPU, invalid-layout, counter,
  admitted-save preparation, device inventory and native file cases passed; the
  combined `baseline-owner` and `baseline-bounds-2` processes hit the unchanged
  30-second watchdog and remain failed/unsatisfied schedules. Additional selectors
  run individual owner cases and individual bounds probes with the same data and
  limits. `completion-win32-split-tests-26` passed. Individual owner scenarios 0–2
  passed, but each 1,024-mode bounds probe 3–6 still timed out. The old buffered
  logs do not locate those timeouts precisely; they cannot establish comparison
  completion or quiescence. No production limit or watchdog was changed.

Inherited qualifications remain: Windows local ReFS and Linux WSL file coverage do
not establish NTFS/network/universal durability. Controlled faults are labelled as
such. Existing Release LNK4020 and historical standalone-fault LNK4075 evidence is
not erased or relabelled. Actual current warnings will be recorded in the final
build table. Unchanged 1A.2/1A.3 and accepted Host/file matrices are reused, not
silently rerun or reattributed to this implementation.


## Final configurations and commands

Production source stopped changing at `final-*-27..31`. Relative to snapshot 26,
only expression parentheses/whitespace changed in two production files;
`final-parentheses-only-production-delta.json` identifies those exact bytes. The
later replay changes affect only `baseline.cpp`, `audit_cases.cpp` and the Python
runner. All affected consumers were rebuilt against the final sources. No public
message, module contract, schema or stored-format layout changed. The existing
exact version-1 checks remain; no transitional implementation or maintained legacy
fixture was introduced. Archived rejected inputs and failed binaries are historical
evidence, not supported runtime formats.

| Configuration | Final production build | Final affected test consumer | Targeted final evidence |
| --- | --- | --- | --- |
| Windows x64 Debug | `final-x64-debug-27` | `replay-x64-debug-tests-37` | `baseline-bounds-loaded-2-debug-final-01`; native one/two workers below; earlier selected CPU/owner/limits/usability/boundary/file runs remain tied to their actual binaries. |
| Windows x64 Release | `final-x64-release-28` | `replay-x64-release-tests-39` | `baseline-bounds-{0,1}-replay-producer-release-02`; final native two-worker smoke/restart; six selected controlled cases at build 22. |
| Windows Win32 Debug | `final-win32-debug-29` | `replay-win32-debug-tests-38` | `*-win32-final-03` supplemental 256-mode and owner case; full 1,024-mode `baseline-bounds-loaded-{0,1,3,4,5,6}-win32-final-01`; prior CPU/layout/counter/lifecycle/device/file cases at 25. |
| GCC Debug | `final-gcc-debug-30` | `replay-gcc-debug-40` | `gcc-targeted-final-02` owner/work-limit/native-file; `baseline-bounds-loaded-2-gcc-final-01`; earlier eight-case set at 21. |
| Clang Debug | `final-clang-debug-31` | `replay-clang-debug-41` | `clang-targeted-final-02` owner/result-limit/native-file; `baseline-bounds-loaded-0-clang-final-01`; earlier six-case set at 23. |

All entries in both build columns passed. Exact executable, arguments, configuration,
start/end and exit are in each `<label>.json`; full output is in `<label>.log`.
`attempt-inputs/<label>/manifest.json` and copied inputs bind each compilation to its
actual sources. `binaries/<label>/manifest.json` and adjacent copies bind the outputs.
Archives also contain unchanged support outputs; inclusion does not mean every
archived file was recompiled. Final Linux top-level binary archives contain 18 files;
earlier 21-file recursive archives also included dependency licence files.

Windows production commands use MSBuild `MorphicEngine.sln /t:Build /m:1
/nodeReuse:false /p:Configuration=<Debug|Release> /p:Platform=<x64|x86>
/p:SolutionDir=D:\TheMorphicEngine\ /p:PreferredToolArchitecture=x64
/p:TrackFileAccess=false /v:minimal`. Test-only refreshes use
`visual_studio/MorphicTests.vcxproj`, `Platform=Win32` for the 32-bit project,
and `/p:BuildProjectReferences=false`. Linux commands are
`wsl.exe -d Ubuntu -- cmake --build /mnt/d/TheMorphicEngine/build/<linux-identity|linux-bundle-clang-debug> --parallel 4`.
The existing Ninja configurations are Debug. Their generated configuration and
Vulkan-Headers SDK 1.4.321.0 archive pin
`2cd90f9d20df57eac214c148f3aed885372ddcfe` are included in the frozen configuration
manifest. No dependencies were installed or upgraded.

The replay test initially used portable `getenv`, which MSVC rejects under the
repository's warnings-as-errors policy. Attempts `replay-*-tests-32..34` failed;
their output archives contain the prior executables, not successful replay builds.
GCC/Clang attempts 35/36 passed. Windows now uses the existing `getenv_s` convention;
37–41 all passed. The two `*-replay-producer-release-01` commands inadvertently ran
the older executable after those failed builds. Their old bounds assertions passed,
but they produced no paired artifacts and do **not** qualify artifact production.
`replay-producer-01-unsatisfied.json` records this distinction. Nothing was erased.

The native command is `python -B tests/vulkan_audit/baseline_native.py --host
<configuration>/MorphicEngine.exe --workers <1|2> --validation required
--output-directory <unique evidence path>`. The profile is Core and native watchdog
120 seconds; the Executive's existing eligible-operation limit is unchanged.

| Final native package | Build | First use / restart seconds | Result |
| --- | --- | --- | --- |
| `native-w1-debug-final-05` | 27 | 25.522 / 29.727 | Passed |
| `native-w2-debug-final-03` | 27 | 24.802 / 31.239 | Passed |
| `native-w2-release-final-02` | 28 | 6.349 / 6.559 | Passed |

Each actual restart independently loaded exact saved bytes and typed facts before
Vulkan, restored no native authority, preserved the canonical Platform facts, saved
an exact adopted report and completed both worker preparations before stops/actual
joins. The ordinary baseline file was unchanged. Total process duration is not the
Executive's serviced-operation stall duration. Dormant startup evidence is
`native-dormant-w1-debug-01` and `native-dormant-w2-debug-final-01`; the admitted-save
through-preparation runs are `native-save-preparation-w1-debug-02` and
`native-save-preparation-w2-debug-01`. Their earlier binary/source identities are
retained and are reused for unchanged behavior, not relabelled as later binary runs.

## Win32 scale qualification and remaining limitation

The original 1,024-mode Win32 author/validate/export/merge/compare schedules at
25/26 exceeded 30 seconds. Those exact schedules remain failed/unsatisfied. No
acceptance waiver is inferred from the smaller fixture or subsequent replay.
Supplemental 256-mode Win32 cases at 29 passed equality, cancellation and four
injected limits. They establish the following failure paths at that smaller size:

| Probe | Injected ceiling | Observed smaller-input behavior |
| --- | --- | --- |
| `baseline-bounds-3` | Half measured 3,725,492-byte peak: 1,862,746 bytes | Working-storage limit, incomplete/unresolved; no false equality. |
| `baseline-bounds-4` | 1,024 result bytes | Result limit before a complete difference could be stored; known change/environment impact retained separately. |
| `baseline-bounds-5` | Measured 578,409 credits minus 100 | Work limit at 578,309 credits; 513 differences and known impact retained. |
| `baseline-bounds-6` | 4,096 cumulative typed records | Record limit reached during construction; incomplete/unresolved, no false equality. Mode count alone is not the cumulative atom/record count. |

The coordinator authorised a separate replay to remove repeated fixture authorship
from the consuming process. Final x64 Release producer cases 0 and 1 emit exact
strictly valid paired blocks. Case 0 relocates mode storage/catalogue enumeration;
case 1 changes driver and 1,024 mode heights. Each contains 1,024 GDI modes plus one
DXGI mode. Producers are `baseline-bounds-{0,1}-replay-producer-release-02`, using
build 39 and its archived source snapshot. Their `fixture_outputs` include paths
and hashes; the frozen replay mapping ties them to each consumer.

Replay invocation adds `--case baseline-bounds-loaded-N --baseline-previous <bsd>
--baseline-current <bsd>` to the existing controlled runner. The runner copies and
hashes inputs, and records original and copied before/after hashes. Win32 independently
reads at alignment 128 under the 16 MiB ceiling, owns a copy, passes the complete
current container/declaration/profile/version/Rendering/Platform validation, poisons
and releases the read backing, checks usability and exactly 1,025 mode records, then
runs the **same comparison/assertion helper** as the producer. Every operation inside
the consuming process remains within its unchanged 30-second watchdog.

Win32 replay cases 0, 1, 3, 4, 5 and 6 passed in 1.408, 2.131, 2.012, 2.050, 2.084 and
1.493 seconds respectively. The complete changed comparison used 2,398 serviced
steps, 2,151,565 credits, 13,941,940 peak bytes and 2,049 differences. Cancellation
retained 1,972 differences and mandatory environment impact. Each injected limit
remained incomplete/unresolved; result/work limits retained known impact. x64 Debug
and GCC replay group 2 passed all four probes; Clang replay group 0 passed equality.
This qualifies full-scale Win32 read/strict-validation/comparison of those current
valid reports. It does **not** qualify Win32 end-to-end author/export/merge performance
at that scale or reconstruct a pass of the original failed schedules.

## Frozen package and review boundary

The review entry point is
[`frozen-review-01/index.json`](../../build/rendering_baseline_stage1a4_20261207/frozen-review-01/index.json).
It binds the exact 27 maintained implementation paths (26 source/test/build paths and
this record), raw archives, implementation patch, source inputs, binaries,
configuration, preservation proof, all evidence and reused upstream identities.
`run-index.json` is a navigation aid across historical successes/failures, not a
unique-case count; source/binary/input identity comes from the original manifests
and per-run results. `qualification-links.json` connects final configurations,
producer/consumer artifacts and unchanged production identities explicitly.

The source manifest covers the 904 selected repository compile/tool inputs plus
AGENTS/attributes/submodule pins. The final per-attempt snapshots match exactly.
Generated Linux build configuration, runtime inputs and pinned Vulkan header archive
are separately captured; external SDK/toolchain and non-Windows native-backend limits
remain as qualified. No claim is made that a selected source manifest alone contains
an entire compiler/SDK installation.

Accepted Host/file evidence is reused from the original index SHA-256
`70b40df68e29e1b9f33a2629b56c993fe143d67cd5183b55966100163335bc64`,
correction 1 `e03ee440dce22109f19a763e2e378ce5ef1bb25e91d254b6ef1b04fa095ce9c2`,
and correction 2 `c048366a077bc7727bfa0794fe9af038b3c5cc6ec9d8a8702cd7d66df636cd83`.
The immutable accepted Host record is SHA-256
`4462572577399a97fc497501c48d0234634cf80903b2ee5da17c24ab5399c632`; its later maintained
status annotations are not substituted for that identity. Reused 1A.2 B1 package is
`688e3bde70f36a088cb31f11a5bc2245e40b43fc77a220327f1e872353ca7e5a`;
1A.3 close-correction and EOF package identities are
`be22d019c65dfcce1784fc668bc6752d33c4ddb31ea5bc7ef921c30aad119fb9` and
`c04d201fdae4ffd34ab75e9fc8f287479530f06f4f471c7db368e456a22568f0`.
Their complete qualification/coverage limits and historical failures remain intact.

All 27 initial documentation paths remain byte-identical except the separately
approved coordinator plan update documented above. HEAD and index remain unchanged.
Tracked line-ending and whitespace checks, new-file final-newline/header checks,
Python parsing, build policy guards and field coverage checks pass. No source/build
process remains owned by this submission when the window is released.

Independent focused Rendering and affected Host/Foundation/Platform implementation
review, followed by overarching reconciliation, remain required. This is a concrete
review submission, **not acceptance or permission to commit**. No commit or push was
performed. There is no logical-device, surface, swapchain, PSO or GPU execution work.

## Review correction supplement, 7 December 2026

The independent focused and affected-owner review of `frozen-review-01` required
R1 (P1) and R2-R4 (P2). The original package and archived record remain immutable:
index SHA-256 `f9388b4cb8aa2e1bccbf973a21fca91e8c9f6ce36ac8d18ed7b6c0a5fdf22065`,
record SHA-256 `cc356966fc85e6bb9ac8f9d4e0ec9bb07a7948ac19584df858e2b04da324ab39`.
The obsolete status/encoding at the top of this maintained record is corrected
here; it does not rewrite the original frozen submission.
The preceding sections retain that submission's history; this supplement governs
the corrected source, subsequent external document changes and new qualification.

The bounded correction window was acquired after checking HEAD, index, all 54
dirty paths and active processes. HEAD remains `d64af496b6f8b06b37823345c225141bde0959d9`;
the index is empty. Correction evidence is separate under
`build/rendering_baseline_stage1a4_correction1_20261207/`. Its `initial/` directory
preserves every dirty file's raw bytes and hash, and 352 current output identities
with immutable prior-archive references or separate copies before reuse.

Two subsequent coordinator-only plan updates remain outside implementation:
`5e8f0fd63ab4be5bf3cfae6e4306a733a09ce72c889bf786b3f9de060f2dfa25`
to `d1902c53b7b8506ebbd82883ff080f4c5ce81d7dcf2b3b43c966877753c61090`
recorded the frozen submission/released window, then to
`97700a97300a840e6c36ba5746765c0be085174b5de3739c4e0523599633f3bc`
recorded the four review findings. Prior snapshots and the current plan are
preserved, not absorbed into the implementation boundary.

### Corrections and targeted qualification

- R1: baseline load/retained-save cleanup and shared capture-output cleanup now
  retain the asset on an exactly authenticated terminal `allocation_failed`,
  as on terminal `busy`. Host confirms neither refusal creates a disposal
  operation. A serviced retry gets a fresh slot; transport submission pressure
  retains the original unsent request/slot. Source/slot/asset rejection is unchanged.
- R2: global layer and instance-extension records use their successful complete
  bootstrap enumeration evidence independently of physical-device UUID matching.
  Missing, failed or duplicate bootstrap evidence cannot establish absence.
  Per-device scopes retain their independent inventory/correspondence rules.
- R3: the Platform owner's API-specific required masks and known topology/annotation
  facts now govern usability. Required unknowns remain unresolved and veto adoption;
  legitimate optional omissions and explicit unspecified values remain distinct.
  State values compare separately from their coverage, preserving independent known
  changes and driver/environment impact. Mode tuples retain multiset/multiplicity
  comparison, with a separate mask-coverage multiset and incomplete catalogue guard.
- R4: only the two DXGI description kinds can qualify subsidiary unsupported results,
  with exact adapter/API provenance and `hresult/DXGI_ERROR_UNSUPPORTED` evidence.
  The other four unsupported kinds, missing native evidence, contradictory errors
  and copied whole-backend evidence are non-usable. Valid success/not-applicable
  cases retain the reviewed rules; the producer and canonical validator are unchanged.

The correction source boundary remains within the original 27 maintained paths,
including the shared capture cleanup branch. No Host or Platform producer/schema
change is made. Each build has an exact archived source snapshot; passing builds
have separately archived current outputs, without claiming every archived output
was rebuilt by that command.

| Attempt | Concrete result |
| --- | --- |
| `reproduce-r1-r2-debug-01` | x64 Debug test consumer built against the original production implementation. Disposal cases 0, 1, 2 and 5 and global cases 0 and 2 failed as expected, without timeout; their exact failures remain archived. |
| `correct-r1-r2-reproduce-r3-r4-debug-02` | Compilation failed on an unqualified namespace in the new R3/R4 test. No runtime qualification is attributed to this build. |
| `correct-r1-r2-reproduce-r3-r4-debug-03` | x64 Debug test consumer built. All nine disposal groups and all six global groups passed. Required cases 0-2 deliberately failed against the still-uncorrected R3/R4 implementation. |
| `disposal-worker-debug-04` | Built; the extended worker-lifecycle fixture failed before baseline admission because its participation acknowledgement omitted correlation 0. All three failed fixture runs are retained. |
| `disposal-scope-debug-05` | Built; corrected participation/preparation/retirement cases 3-5 passed. All six expanded global groups, CPU and device regressions passed. |
| `platform-facts-debug-06` | Compilation failed because the new private field-coverage declarations lacked the Platform layout include. No runtime result is attributed to this build. |
| `platform-facts-debug-07` | Built; required groups 0-7, all six provenance groups, all seven retained-baseline groups, four Platform groups, five change groups, selected owner/reload/usability regressions and 1,024-mode equality passed. Required groups 8/9 each retained a failed inactive-display fixture that removed an active source's only path; it was corrected by adding a separately identified inactive display. |
| `final-x64-debug-08` | Full solution built. Repaired required groups 8/9, required groups 0/7 and comparison allocation checks passed. The fuller 1,024-mode changed fixture exhausted the fixed records limit; this is a retained failed schedule, not a pass. |
| `limit-diagnostic-debug-09` | Test consumer built with exactly the build-08 comparison implementation and diagnostic-only assertion output. Reproduced `limit_exceeded/records` (262,144 allowance), 4,119,293 work credits, 19,019,584 peak working bytes, 2,626 serviced steps and 1,897 retained differences. Changes and prior-environment impact survived exhaustion. The attempted record count was not printed; no exact requested-count claim is made. |
| `mask-histogram-debug-10` | Full x64 Debug solution built. Four focused mask groups passed, including canonical duplicate rejection; 1,024-mode equality used 3,043,213 credits. Full-size changed comparison completed with 2,049 differences, 3,181,130 credits, 15,464,512 peak working bytes and 2,403 serviced steps. Late cancellation retained established changes and environment impact. Remaining targeted checks are recorded with this same binary identity. |
| `final-x64-release-11` | Full x64 Release solution built; current 1,024-mode equality/change artifact pairs regenerated, with required Platform facts and full independent validation. Targeted disposal, required-fact, DXGI provenance and mask regressions passed. Existing LNK4020 Core PDB symbol warnings remain qualified. |
| `final-win32-debug-12` | Full Win32 Debug solution built using solution platform `x86`. The separately loaded 1,024-mode reports use the same comparison/cancellation/limit assertion helper, without an increased watchdog or input-validation bypass. |
| `final-linux-gcc-13`, `final-linux-clang-14` | Both affected Linux consumers built; targeted correction and current-fixture comparison checks passed. Linux native file replacement uses a controlled valid report, not native combined discovery. |

Disposal groups cover load asset 401, unexpected retained save asset 402 and
capture-output asset 201, each with three admitted allocation refusals followed
by successful cleanup, separate submission pressure, cancellation/preparation,
wrong source/slot/asset rejection and once-only terminal ownership. Global groups
cross layer/global-extension/selected-validation-layer-extension additions and
removals with zero and duplicate device UUIDs. Independent failed physical-device
enumeration retains confirmed global changes and environment invalidation;
failed/missing/duplicate global enumeration remains unresolved without claiming absence.

The corrected global proof also requires a nonzero bounded attempt for the relevant
list. Diagnostics-off deliberately skips selected-validation-layer enumeration;
it cannot establish absence there. Zero/over-limit evidence tests modify same-key
revisions, exercising record knowledge as well as the unmatched addition/removal
branch. Counts remain observation evidence, not compared capability values.

R3/R4's exact design clarification has Platform and overarching design clearance.
The external handoff is now SHA-256
`a032e7db03d973026388553fefa2b9e7e4a446cc94f4b6f6e651f280b0fb4270`,
and the focused record is
`36c1a02fbb61e91f066a792f9eeb97769096a06ea1d3999fc6b5217cdeebd0d9`.
Their prior reviewed identities remain in the original freeze and correction
initial snapshot. `external-design-clarification/` separately captures the cleared
documents, owner confirmations and coordinator plan
`7d67319b813c91f1fcf19b5b5a6268f14246ac8f4b8dfe479da577a1f9165344`.
The reported intermediate plan hash
`407a8e58df867a9a348d938d00561c4672c0ae47043f1ffb90fc4896c5c505fa`
changed during the preservation check; its identity is recorded, without claiming
that this chat captured its raw bytes. None of these external changes is implementation.

Required-fact rules follow the unchanged producer: CCD desktop rectangle/format
and depth for native formats 1-4; CCD active-path signal extent/physical and reported
refresh/scan/rotation/scaling, with virtual refresh only for its profile/path flag;
an image supplies either no fields or all three. GDI current settings require
rectangle/depth/refresh/rotation/scaling, GDI modes extent/depth/refresh/scan/rotation,
and DXGI modes extent/refresh/scan/scaling. CCD display active/available/connection
must be known, without requiring active=yes. Successful source annotation requires
known primary and desktop-attached truths; allowed not-applicable annotation does
not independently veto usability. Optional identities/labels are not new requirements.

Standalone usability uses a bounded sorted query index. Comparison checks required
facts in its existing serviced row/mode steps; the query-only predicate cannot
grant usable adoption. Scratch and work stay under the existing limits and sticky
comparison accounting. The final cross-configuration/native/limit qualification
and separate correction freeze are bound below.

The full-fact fixture exposed redundant per-mode mask coverage records. The private
comparison refinement accumulates a fixed 64-entry typed mask histogram per
catalogue while servicing each mode. It emits mask-to-multiplicity coverage once
per catalogue and retains every complete typed mode tuple and its catalogue/API/
filter scope independently. Construction, counters, sorting and result publication
remain metered under unchanged limits; overflow fails rather than wraps. Histogram
equality alone establishes no mode equality. Required-unknown tuples remain
unresolved and disqualify complete catalogue evidence. Targeted tests distinguish
repeated masks, optional omission, known-to-unknown coverage, physical placement
permutations, equal histograms with different tuple values or mask associations,
and known driver impact alongside uncertainty. Exact duplicate tuples remain
canonically rejected before comparison, without weakening validation.

The corrected replay producer records its actual tagged process-specific artifact
names in `results.json`. Two first Linux replay setup attempts requested untagged
names and failed before launching a comparison process. Their commands and failures
remain in `selected-*-replay-*.json` and `replay-setup-failures.json`; separate retries
use the exact producer manifest paths. `replay-fixtures/manifest.json` binds the four
copied artifacts to their producer source/build/results and exact hashes. Consumers
read aligned owned bytes, perform current full container/layout/semantic validation,
verify 1,025 rows (1,024 GDI plus one DXGI), poison/release raw input and compare only
the retained owned reports. The runner records before/after hashes of each input
copy and producer artifact. Setup, validation and comparison all remain inside the
unchanged 30-second process allowance. No Win32 author/export/merge performance is
inferred from this boundary qualification.

Native file checks passed on Windows ReFS and WSL's reported `ext2/ext3` filesystem.
The Windows CIM `Get-Volume` query was unavailable; the separate successful
`System.IO.DriveInfo.DriveFormat` result records ReFS without relabelling that failed
tool query. Linux file evidence was copied from its isolated `/tmp` directory and
retains the actual commands and paths. No universal replacement durability or Linux
native display/Vulkan acceptance is claimed. Historical LNK4075 remains historical;
the corrected Release build reports the retained LNK4020 symbol limitation.

### Correction case mapping

The concrete controlled runner remains
`python tests/vulkan_audit/run_tests.py --suite audit-controlled --binary <binary>
--case <case> --output-directory <isolated-directory>`. Each retained `results.json`
contains the exact command, binary SHA-256, watchdog, elapsed time and outcome.
`run-index.json` joins those records to archived source/build/binary identities;
`selected-*.json` records the sequential selections, including failed runner setup.
The table adds the correction obligations to the original handoff-row mapping above.

| Finding / boundary | Concrete cases and assertions |
| --- | --- |
| R1 exact cleanup refusal | `baseline-disposal-0` through `-8`: load, unexpected save asset and capture output; three authenticated terminal allocation refusals, then recovery; separate transport pressure; cancellation/preparation; wrong source/slot/asset rejected; retained ownership/pending, once-only terminal. Groups 3-5 drive real RenderPrep participation/preparation/retirement against the simulated sibling; groups 6-8 add Host-source authentication negatives without starting that lifecycle. Native two-worker preparations/stops/joins are checked separately. |
| R2 global scope | `baseline-global-0` through `-5`: each of layer, instance-extension and selected-validation-layer-extension scopes with zero/duplicate UUID; add/remove both directions, failed physical inventory with known global impact, failed/missing/duplicate bootstrap, zero/excess attempts, skipped validation enumeration, and same-key value knowledge. |
| R3 required observations | `baseline-required-0`, `-3` through `-9`: strict-valid equal unknown and known-to-unknown state; every required desktop/current/signal/mode mask; partial image; conditional virtual refresh; topology/annotation truths and wrapper unknowns; legitimate raw-format, optional omission, unspecified refresh, full-image and inactive-available positives. `baseline-required-7` checks each GDI required mode field. |
| R4 native provenance | `baseline-required-1`, `-2` and `baseline-provenance-0` through `-5`: both exact DXGI positives; four unsupported negatives; missing/contradictory/wrong-domain/copied-root evidence; all six success/not-applicable positives. |
| Retained adoption/disk authority | `baseline-retained-0` through `-6`: required unknown, all four unsupported kinds and both DXGI evidence negatives preserve exact adopted/disk bytes, revision and saved-equivalence; no extra save/capture, exact retry behavior. |
| Mask representation | `baseline-mask-0` through `-3`: mixed/repeated mask multiplicity, catalogue physical permutation, unchanged histogram with different tuples or mask associations, optional versus required omissions, uncertainty plus known environment impact, canonical duplicate-tuple rejection. |
| Scale / limits / cancellation | `baseline-bounds-0`, `-1`, `-2` on x64 Debug and `-0`, `-1` as Release producers; Win32 `baseline-bounds-loaded-0`, `-1`, `-3` through `-6`; GCC loaded `-2`, Clang loaded `-0`. The shared helper checks full comparison, late cancellation, working-storage/output/work/record limits and preserved impact. `baseline-alloc-compare` exercises allocation failures. |
| Required/current regressions | `baseline-changes-0`, `-1`, `baseline-usability-0`, `-1`, CPU/device and selected owner checks retain semantic equality, exact rational/filter behavior, canonical whole-unsupported versus zero inventory and provider snapshot distinctions. Earlier unchanged checks retain their original identities. |
| Native files | `baseline-files` with corrected Debug Windows and GCC consumers: two exact native save/read/replacements of controlled valid reports, alignment, strict validation and confirmed driver impact. |

The native runner is `python tests/vulkan_audit/baseline_native.py --host <host>
--workers <1-or-2> --validation required --output-directory <isolated-directory>`;
`--save-preparation` selects admitted-save terminal scheduling through close. Its
120-second default is unchanged. Startup dormancy, unchanged Host failure/outcome
matrices and 1A.2/1A.3 native-grant/W1/semantic-close evidence are reused under their
original archived identities, not rerun or relabelled as corrected-source results.

### Corrected native outcomes and frozen submission

| Corrected native run | Actual process durations / outcome |
| --- | --- |
| `native-w1-debug-10` | First use 20.777 s, restart 25.409 s; pass. |
| `native-w2-debug-10` | First use 20.699 s, restart 25.566 s; pass. |
| `native-w2-release-11` | First use 6.596 s, restart 6.835 s; pass. |
| `native-save-preparation-w1-debug-10` | 20.808 s; admitted native save drains through controlled preparation scheduling, actual successful outcome retained; pass. |
| `native-save-preparation-w2-debug-10` | 20.483 s; same admitted-save boundary with two Host workers; pass. |

All eight processes used required validation and retained the 120-second watchdog.
The three restart pairs prove exact previous disk bytes and facts loaded before
Vulkan, without restored live authority, canonical Platform preservation and a real
new save. Both preparation runs use native operations with controlled terminal
scheduling. Every run verifies both child preparations before stop and actual joins;
the normal baseline file remained absent and unchanged. No process timeout is
treated as successful cleanup or quiescence.

The separate review entry point is
[`frozen-correction-01/index.json`](../../build/rendering_baseline_stage1a4_correction1_20261207/frozen-correction-01/index.json).
It preserves all 27 maintained implementation paths and identifies the 11 corrected
paths in `correction-boundary.json`: this record; shared audit capture cleanup;
baseline owner, comparison and report helpers/header; audit case dispatch, baseline
tests, Platform fixture, ownership fixture and controlled runner. No additional
maintained path, Host/Platform producer, schema, serialized layout, opcode or public
module contract was changed. Current version-1 checks remain explicit; current
fixtures/replay reports were regenerated with the rebuilt consumers. No legacy
compatibility path or production budget increase was introduced.

`qualification-links.json`, `build-index.json` and `run-index.json` bind the exact
commands, configurations, source and binary identities. Fourteen correction build
attempts include the two retained compilation failures. There are 172 run records:
156 passing and 16 failing historical/reproduction records, plus two separately
recorded replay setup failures before process launch. These are evidence-record
counts, not unique-case coverage counts. An early navigation draft omitted the six
root-level before-correction reproductions; its exact bytes remain separately in
`qualification-draft-01/`, and the final index includes all six. No failed schedule
has been overwritten or relabelled.

The final five configuration snapshots share the same 904 selected source/build
inputs; the frozen source manifest adds AGENTS/attributes/submodule pins for 907.
Binary archives retain actual current outputs with explicit build identities,
without claiming every archived file was rebuilt. Generated configuration and
runtime inputs are separately bound. Release LNK4020 and all external toolchain,
filesystem and non-Windows backend limits remain as stated above.

`original-evidence-preservation.json` verifies 39,730 original evidence, maintained
and source entries (13,248,123,483 bytes) against the immutable original index and
manifests. The correction's initial 54-path snapshot remains preserved; its 352
prior-output archives are rechecked before freezing. The three approved external
document deltas remain outside implementation. HEAD stays
`d64af496b6f8b06b37823345c225141bde0959d9`, the index is empty, and no unrelated path
was restored or absorbed. Text/newline/header/field-coverage checks pass. All owned
build/test commands have exited; the final process check reports no matching
engine/test/build process.

All original Win32 1,024-mode author/export/merge schedule timeouts remain
**unsatisfied**. Corrected full-size comparison replay does not qualify that
end-to-end performance. Historical replay and other reused results retain their
original source/binary/input identities.

The exclusive source/build/output correction window is released with this frozen
submission. Independent focused Rendering and affected Host/Foundation/Platform
re-review, then overarching reconciliation, remain required. This is not acceptance
or permission to commit. No commit, push, branch/worktree or later-stage work was
performed.

### Subsequent evidence wording correction, 7 December 2026

This metadata-only correction supersedes the R1 case mapping's former groups 3-8
lifecycle claim and the same overbroad wording in the correction-submission
summaries. Groups 3-5 drive real RenderPrep participation/preparation/retirement
against the simulated sibling. Groups 6-8 add Host-source authentication negatives
without starting that lifecycle. The controlled allocation-refusal cases and native
admitted-save preparation schedules remain distinct; the native runs use a
controlled terminal hold, not injected native allocation-refusal timing.

The original frozen correction record and package remain unchanged. Only this
maintained evidence description changed: production/test bytes, actual evidence,
qualification limits and the eventual 27-path implementation boundary are unchanged.
No build/runtime rerun, staging, commit or push accompanies this metadata correction.
Focused/Host wording verification and overarching reconciliation remain required.
