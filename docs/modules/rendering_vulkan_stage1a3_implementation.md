# Stage 1A.3 implementation evidence

Status, 7 December 2026: combined native construction and complete inspection now
pass under the unchanged default limits. The resumed qualification below supersedes
the historical export blocker. Independent, Platform-owner and applicable Host
implementation review and overarching reconciliation remain required. Nothing in
this record authorises a commit, push, persistence or later GPU work.

## Post-review EOF correction, 7 December 2026

The corrected close-settlement package subsequently received focused Rendering,
Platform-owner, Host-owner and overarching scoped clearance with no remaining
actionable implementation findings; the complete-export integration gate is closed.
Earlier pending-review statements below retain their submission-time meaning.
Separate user authority selected the five-path schema commit first, then the
33-path audit commit. The verified schema parent is
`3853b24252efb2b2a0519fca2a8431d6a976346f`.

The audit's first staged `git diff --cached --check` found one extra blank line at
`tests/vulkan_audit/ownership.cpp:889`. Its bytes matched the reviewed package.
Earlier passing working-tree diff checks did not include this then-untracked file
and therefore did not establish a clean staged EOF check. The failed staged check
is preserved in `build/validation/stage1a3/commit-20261207/staged-whitespace-failure.log`.

The coordinator selected an exact one-byte correction rather than a whitespace
waiver: remove only the final LF, retaining the required final newline and every
other byte. The file changes from 46,873 to 46,872 bytes, from raw SHA256
`979b9bdd884e02b03d4604eb9f1021f3f4bd65d846f8ccfc8539c0e773a30552` to
`aab7faef238234caef0ac385cac85121bf99b8cd47a7d1287b326b158a720a2b`.
The other 31 source inputs are unchanged. This section is the only record change.

The supplementary descriptor, complete source manifest, one-byte proof and source/
record archives are in `build/validation/stage1a3/eof-correction-20261207`. They
reference the unchanged close-correction package and its saved evidence. Its
original record remains archived under `correction-close-20261207/final-source`.
No original package, archive, binary or evidence is rewritten. The earlier test
binaries used the original EOF bytes; they are not described as builds from this
new source hash. No rebuild or runtime rerun is required for this EOF-only change.
The supplementary boundary requires narrow independent/coordinator review before
the held commit proceeds; no push or later-stage authority follows.

## Reviewed close-settlement correction, 7 December 2026

Host and Platform implementation review of the initial frozen resumed package
found one P1: a legitimate terminal busy or stale service-close result stranded
the audit in `closing_route`. The correction package is
`build/validation/stage1a3/correction-close-20261207/package.json`; its manifests
and exact source/binary archives supersede the initial submission for the changed
paths. The initial package SHA256
`3f057f6dd36a96d2e92eaa5a687e1a8fa568e9e728b5de2e7d3d3058fd9c2cc0`
and all 1,023 evidence entries remain intact. Its record is preserved as
`correction-close-20261207/submission-record.md`, SHA256
`bac387118b0012b800250ef455d5ee3d3939e5e67636c1459b2e98eb83239cf2`.
Independent and affected-owner re-review of the correction remains required.

Production handling still authenticates Host source, slot, request, route,
completed notice and zero opcode. A terminal busy result retains the owned route
and returns to a serviced close attempt. Exact stale means Host already removed
that previously owned route and settles it like success. Other statuses and
malformed identities reject. Only one accepted close is outstanding: a submitted
request enters `closing_route`, and only its exact terminal permits another
submission. Transport backpressure retains the same request/slot. There is no
blocking retry loop, timeout-based quiescence, new backoff policy or Host/Platform
interface change.

The new controlled `close` case failed the old handler with eight assertions and
passes the correction with 1,694. Its deliberately held provider master outlives
the cancelled consumer terminal, returns three semantic busy closes, then remains
held through transport pressure before completion permits closure. It proves no
new ordinary requests after preparation, no premature terminal, exactly one
cancelled result and byte-identical retained current. A separate acquired-snapshot
case loses the provider/idle route, finishes copy/release, receives stale close
and publishes useful retained facts without disposing Platform current. Exact
wrong request/route/notice/opcode/slot/status and four production-worker Host-source
variants reject. The red source and executable are archived in `red-inputs`.

All affected Rendering and Tests consumers rebuild for Debug x64, Release x64,
Win32 Debug, GCC and Clang. Each configuration passes the six targeted cases
`close`, `ownership`, `status`, `admission`, `prepare-0` and `prepare-23`, using
30 seconds per process. The complete initial controlled matrices and 95 preparation
boundaries remain separately bound evidence; they are not relabelled as newly
executed on the correction. Query, schema, generated layout and export logic are
unchanged, so their passing initial evidence and exact immutable-report budget
probes are reused.

The new native `--shutdown cancelled-refresh` fixture yields normal serviced
turns for 250 ms after refresh acknowledgement, then cancels. The delay is only a
scheduling aid: strict acceptance requires measured provider native admission
before cancellation, a cancelled consumer terminal, at least one semantic busy
close, subsequent provider work and eventual exact closure/actual retirement.
The immediate-cancel first attempt exited 0 but did not reach provider admission
or busy closure and remains a failed/unhit qualification. No check was relaxed.

Required-validation W1/W2 corrected runs pass in 17.29/17.12 seconds. Actual
provider capture 2 makes 66 native calls and observes 790 modes, then continues
compact/author, schema processing, validation and publication while close retries
are serviced. It publishes revision 2 with cancelled-consumer disposition before
route closure. There are 14,612/13,847 terminal busy replies with contiguous,
strictly increasing request identities on the exact owned route.

| Event | W1 sequence | W2 sequence |
| --- | ---: | ---: |
| Provider native capture logged | 607 | 605 |
| Cancelled consumer terminal | 621 | 619 |
| Provider publication after continued work | 73,634 | 69,816 |
| Exact successful close | 73,651 | 69,832 |
| Cancelled audit terminal, cleanup complete | 73,652 | 69,833 |
| Both child preparations complete | 74,393 | 70,752 |
| First stop | 74,403 | 70,762 |
| Final actual Rendering child join | 74,418 | 70,777 |

The retry interval has no per-close absolute timestamps. The provider's measured
schema phase is entirely enclosed by first/last busy events and gives lower
bounds of 1.8432314/1.8251704 seconds. Whole-process durations
17.2931195/17.1174244 seconds give loose upper bounds; no exact retry timing is
claimed. Source state transitions, unique request sequences and interleaved
provider milestones establish one outstanding request and serviced progress.

These native traces settle the audit before global Host preparation reaches
Rendering. They prove real cancellation/busy/drain followed by actual preparation,
stops and joins. Closed admission while semantic busy remains pending is proved
by the controlled production-capture fixture, not claimed as the same native
global-preparation interleaving. Existing late-success shutdown evidence remains
separate. No watchdog is used as cleanup or retirement proof.

Complete corrected Debug W1 current/refresh production inspection and full
canonical Platform equality after source release pass again in 31.65 seconds;
Release complete smoke passes in 7.08 seconds, both within 120 seconds. Native
report samples, exact binaries, commands and ordered traces are in the correction
package. Linux native coverage remains unselected.

The Release Tests incremental link initially hit C1001 in unchanged external
zstd.c. Exact target-local `.iobj`, `.ipdb` and the failed partial executable were
backed up and hashed before removal. The unchanged link configuration then fully
compiled 39,154 functions and succeeded in 18.04 seconds with no warnings/errors.
Release Rendering still reports 68 LNK4020 warnings; the initial 348/60 full-build
history remains explicit. No compiler option, dependency or source was changed
for recovery. The first Win32 test launch preceded its rebuild because that build
sequence had stopped at Release; its unknown-new-case failure and interrupted run
are preserved as stale-binary nonqualification. The later checked Win32 rebuild
and targeted tests pass, with the new close case taking 13.27 seconds including
its inventory process.

Only six existing audit files change from the initial submission: capture reply
handling, the native fixture and its private scheduling field, controlled case
dispatch/ownership fixtures and the runner. All five frozen schema-owner inputs,
canonical Platform definitions and coordinator documents remain protected. Full
schema/layout and budget evidence above the old blocker remains valid within its
explicit identity boundary. `commands-and-results.md` and
`qualification-summary.json` in the correction root record all failed, unhit and
successful attempts separately. No commit or push was performed.

## Resumed qualification, 7 December 2026

The resumed evidence root is `build/validation/stage1a3/resume-20261207`.
Its `package.json` binds the final audit source, binary, checkout and evidence
manifests and this record separately. Source/binary/checkout paths are repository
relative; evidence paths are relative to that evidence root. `final-source` and
`final-binaries` preserve the reviewed bytes before any later build reuse.
`commands-and-results.md`, individual `results.json` files and
`qualification-summary.json` retain commands, process exits, watchdogs, source
provenance, complete report samples and ordered lifetime events.

The schema owner supplied the frozen private canonical-selection optimization:
`build/validation/schema-canonical-selection/package.json`, SHA256
`0318a7dc569121d2f9a4fe27b8a092011b5a1d382a00da03f672664338da3e91`.
Its five-source manifest is
`c4d534abe8bf3a3b5cff298413bb60b457a0c71b34d7566bd00447c7b33f2a38`.
All five source files, 136 archived binary entries and 103 evidence entries remain
byte-identical. The design coordinator returned scoped clearance for that exact
schema package. This is a separate implementation boundary: the audit work made
no generic schema changes and did not increase the 4,194,304-credit limit.

Only three audit inputs changed after package 105: `vulkan_prep.cpp` writes an
explicit native-test artifact after successful normal inspection;
`schema_reference_fixture.cpp` adds one bounded `audit-export-budget` fixture
operation; and `run_tests.py` binds those artifacts and runs independent probes.
The artifact is the exact independently owned immutable combined runtime report
used by production inspection, copied directly from the current report storage.
It is not reconstructed from JSON. This test-only path supplies no engine load,
adopt, compare, save or baseline-replacement operation and is not stage 1A.4.

The original package-105 record is preserved in `starting-source`, SHA256
`b30087bbe569038d9f57af8ba733776d97d08cd733e09cdcec38dffbb6a95760`.
All 1,833 prior evidence entries and 40 prior archived binaries still match their
original manifests. `frozen-input-verification.json` identifies the 376 binary
and runtime files protected before resumed builds. Ten coordinator documents
still match dispatch. The coordinator-owned stage plan changed externally again;
its exact observed hashes are recorded without editing or restoring it.

### Complete native production inspection

Before fixture changes, `native-default-w1` and `native-default-w2` passed in
32.51 and 32.22 seconds on the schema owner's uninstrumented binaries. Both use
the full production `schema::export_data` path with default limits for current
and refresh. These initial successes remain separately fingerprinted.

On the final audit binaries, `native-artifact-w1` and `native-artifact-w2` passed
in 34.72 and 34.84 seconds with required validation. The x64 Release smoke
`native-release` passed in 7.11 seconds with validation off. Every process exited
0 without reaching its 120-second watchdog. Each final run balances two Platform
and four schema acquisitions, releases each schema acquisition before temporary
asset disposal, and proves actual retirement/join of both Rendering children.
Two earlier startup captures legitimately publish Vulkan-only data while the
Platform provider is starting; the retained complete current sample is capture 3,
provider 3 / Platform capture 1 / revision 1. Explicit refresh uses capture 4,
the same provider, and its exact returned Platform capture 2 / revision 2.

The runner compares every canonical Platform definition and all Platform
instance/collection values against the protected standalone export. Comparison
occurs on the complete combined production inspection after source acquisition
release, schema acquisition release, independent repack and temporary disposal.
The comparison is typed JSON content, including every row and reference; the
named-to-positional working representation is not compared as raw authoring text.
Standalone comparison exports are fixture work, separate from production export.

Inspectable final W1 samples are under `native-artifact-w1/native-g6clxfgo`:

| Sample | Runtime bytes / raw SHA256 | Complete JSON bytes / raw SHA256 |
| --- | --- | --- |
| Current | 155,216 / `dd8120652662942131bbd428b0c2145eb6c93b9768f79ceedd53a583c257d067` | 881,032 / `24510fec4cda7a99919cf20b3d4f67b8a0abd3527722d945a7098b02184eee30` |
| Refresh | 155,216 / `be8f2ae104794010d66ab598bfb768bc105db81b37b09e3e9e50f95c323d7ffd` | 881,031 / `cb4381cc3ef5283555b6d106adf9c9505eca7d92fb2e6ed8d47873a281ff8087` |

The samples report one NVIDIA GeForce RTX 4080 SUPER, physical API 1.4.341,
effective application/instance ceiling 1.3, NVIDIA driver 610.88 (driverID 4,
raw driverVersion 2,559,967,232), conformance 1.4.3.3, device UUID
`53dd59eafe67501fbb3c07d2cf43630d`. Each complete capture performs 22 native calls
and contains all 11 required format rows and every named query group. Validation
reports zero errors, invalid native text, dropped or truncated diagnostics.
Surface, image-resource and memory-budget work remains explicitly not requested;
no logical device, window, surface or GPU workload is created.

### Empirical export margin

The fixture starts a fresh process and a fresh complete `schema::export_data`
operation for every ceiling. Input binding and strict JSON writing are reported
separately from that operation's work allowance. Only `work_credits` varies;
source inspection/owned/result limits remain 64/64/16 MiB, node and record limits
262,144 each, and depth 256. Successful trials include full validation, baking
and publication, then produce byte-identical complete JSON to the corresponding
normal production export. Artifact/reference/binary identities are checked before
each trial and artifact/reference bytes again afterward.

| Exact artifact | Trials | Adjacent failure | Minimum successful ceiling | Empirical margin below 4,194,304 |
| --- | ---: | ---: | ---: | ---: |
| Current | 30 | 1,766,860 | 1,766,861 | 2,427,443 |
| Refresh | 30 | 1,766,860 | 1,766,861 | 2,427,443 |

Coarse probes and subsequent adjacent trials showed no nonmonotonic outcome.
Both boundaries were repeated in fresh processes, followed by success at
1,766,862. The failed boundary reports requested 1,766,861, allowed 1,766,860,
zero published bytes, no output file, and an empty unready output block. Success
publishes 853,769 logical-document bytes. Both paths return fixture tracked/live
allocations to zero. These are empirical complete-operation ceilings and margins,
not readings of an internal consumed/remaining counter; they include the
operation's completion-boundary checks. The prior arithmetic cost model remains
historical diagnostic evidence and supplies none of this success claim.

The same exact current artifact and adjacent failure/success/success boundaries
also pass on rebuilt Win32 Debug, x64 Release, GCC and Clang fixtures, with identical
complete output. All probe processes use 30-second watchdogs. The first runner
launch failed before a child started because its argument list contained an
integer; `budget-current/launch-failure.json` and the prior runner copy preserve
that failure. Converting the ceiling argument to text fixed the fixture launch.

### Affected builds and controlled qualification

All affected consumers were rebuilt against final version-1 audit/schema inputs.
MSVC uses v143 / 14.44.35207, compiler 19.44.35230.0, from Visual Studio 18;
GCC is 13.3.0 and Clang is 18.1.3 under WSL Ubuntu, CMake 3.28.3. Headers remain
pinned to Vulkan SDK 1.4.321.0, commit
`2cd90f9d20df57eac214c148f3aed885372ddcfe`. Runtime loader and validation layer
are SDK 1.4.363.1 x64; their fresh raw fingerprints and compiler identity are in
`windows-runtime-toolchain.json`. No dependency was installed or updated.

| Configuration | Build / audit qualification |
| --- | --- |
| MSVC x64 Debug | Owner full solution plus affected audit rebuilds pass; all 32 controlled processes pass; required-validation W1/W2 complete current/refresh pass. |
| MSVC x64 Release | Full solution and fixture pass; complete native smoke passes; full schema regression passes, 1,172 model + 94,601 schema assertions. |
| MSVC Win32 Debug | Full solution and fixture pass; 31 controlled processes pass initially; section timeout retained and isolated same-binary recheck passes all 319 assertions in 27.73 seconds under the unchanged 30-second watchdog. Full schema regression passes 1,172 + 94,601 assertions in 171.24 seconds under an explicit 300-second watchdog, after a retained 120-second timeout. |
| GCC Debug x64 | All affected targets and all 32 controlled processes pass; reuse owner's unchanged passing full schema regression. |
| Clang Debug x64 | All affected targets and all 32 controlled processes pass; full schema regression passes 1,172 + 94,601 assertions in 42.28 seconds under an explicit 120-second watchdog, after a retained 30-second timeout. |

The complete controlled suites retain 95 preparation injection boundaries in
24 groups, independent pinned-member omission/type-change rejection, query and
section failures, normalization equality/rejection, ownership/status, selection
and admission checks. The Win32 section rerun qualifies that individual case;
the original whole-run timeout is not relabelled a pass. All ordinary controlled
audit and budget processes retain the 30-second watchdog. Supplemental general
schema regressions use separately recorded watchdogs and do not substitute for
the controlled audit schedule.

Release still reports LNK4020 debug-symbol warnings: 348 for the solution and
60 for the fixture, with zero build errors. The earlier fresh-PDB/Core rebuild
investigation is preserved below. No warning suppression, compiler or dependency
policy change was made; this is not a warning-free Release qualification.

All five current generators reproduce the same complete layout SHA256
`b83b4a17238d95b23b9e98bb25389cd32478bb0355309e1237a0fc9e8bbb641f`.
Regenerated declarations are byte-identical, SHA256
`4a4f8f82315f437f61d03546f48325c6c86d0ba409242cc4b2ffd083cee95cf8`.
The generated full artifacts and independent 206-member field inventory are
review deliverables. Final line-ending, source-header and diff checks are recorded.

### Ordered lifetime evidence and review boundary

For final W1 current, source acquisition 5 is received/released at events 485/491;
schema acquisition 6 at 508/514; temporary 5 is disposed at 527; terminal
publication is 528. Refresh source acquisition 7 is received/released at 626/641;
schema acquisition 9 at 658/664; temporary 7 is disposed at 677; terminal is 678.
Both workers are prepared by 1519 before the first stop at 1522; actual joins
complete at 1536. W2's corresponding final terminal is 688, both prepared by 1645,
first stop 1648, final actual join 1663.

New `native-pending-schema-w2` qualifies the changed schema integration: admitted
work is held at 230, late grant at 283, release at 1130, disposal at 1145, cancelled
terminal with cleanup at 1146, both prepared by 1160, first stop 1170 and final
actual join 1183. `native-pending-platform-w1` first proves current provenance at
533, acknowledged refresh pending at 593, exact later Platform capture/revision
at 672, release at 1434, cancelled terminal at 1439, both prepared by 1457, first
stop 1467 and final join 1480. Native driver operations are real; the pending-work
scheduling is fixture controlled. No watchdog result is used as quiescence proof.

The six previous pending query/schema/Platform W1/W2 runs retain their exact
package-105 identity boundary. Unchanged Bootstrap lifetime and standalone
Platform semantic regressions are reused as detailed below, not represented as
newly executed on changed binaries. Linux native Core was not opted in; no Linux
native display backend or native Linux coverage is claimed.

Platform-owner review must cover the narrow shared section validator, strict
whole-report behavior, exact current/refresh provenance including failed-latest
status with retained current, canonical mode normalization and source-release
equivalence. Applicable Host review must cover admission closure, late cleanup,
exact native-grant retirement, both-marker settlement and actual terminal-peer
join fallback. Focused review and overarching reconciliation remain pending.

## Historical development record, through package 105

The remaining sections preserve the earlier investigation and qualifications.
Statements below calling complete inspection blocked or generic authority pending
describe the 6 December package, not the resumed results above. Their old source,
binary and diagnostic identities remain separate from the final manifests.

## Input boundary

The authorised work is the live combined Vulkan/Platform audit, directly in shared
main at prerequisite HEAD `2f1774c800802243dcb0936979a32e2643ef9f4a`. No branch,
worktree, commit or push was created. Persistence, logical devices, surfaces,
windows, GPU resources and execution remain outside this task.

The dispatch inputs were:

| Input | Raw SHA256 |
| --- | --- |
| `rendering_vulkan_audit_handoff.md` | `362d9a29f1707880e0d80a773b4220cd5f319e512220bd4f1ef1fc70d93da6ae` |
| `rendering_vulkan_stage1.md` | `41338834605441a0130b54584e58eda2d3bfc2f325f7ab2678a8c91fd3635add` |
| `pso_creation_stage1.md` | `35493dab7725f89239318b66a5c051e3d607f5dcf5d3bc3ff98a1d8591360413` |

All eleven initial coordinator documents are excluded from implementation edits.
Their initial raw hashes are recorded in
`build/validation/stage1a3/initial-coordinator-documents.json`. The initial status
was modified for the seven tracked documents and untracked for the four handoffs.
The later comparison is in `coordinator-documents-progress.json`: ten hashes match;
the coordinator-owned stage plan changed externally and has been preserved.

## Development evidence, not final qualification

The evidence directory is `build/validation/stage1a3`. Development logs are retained
even when a later correction supersedes them. A successful earlier binary does not
qualify subsequent source changes.

- The independent pinned-member inventory checks 206 native members against the
  explicit mapper/schema and normalized memory counts/ranges. Six deliberate
  mapper/schema omissions or type changes are rejected. Current output:
  `field-inventory-current.json`; older inventories remain development evidence.
- `development-controlled-8` passes query (295 assertions), ownership (16,454
  assertions), and selection cases. Ownership uses a 120-second development
  watchdog; the final controlled runner must split preparation boundaries to fit
  the required default 30-second watchdog per process.
- `development-native-3` completed real Vulkan queries and ordered cleanup, but
  its Platform sections were unavailable during provider startup. Its earlier
  runner success is **not** combined native acceptance.
- `development-native-6` acquired and validated Windows Platform revision 1,
  exported and released it, then received a schema work-limit failure during
  `merge_two`/`runtime_data_block`. Requested 4,194,311 credits exceeded the existing
  4,194,304 limit. That requested value is the first rejected charge, not a measured
  total necessary for completion. Prior current remained installed; cleanup
  settled and the process exited 1. The cause is under investigation, with no
  increase to the adopted limits.
- The temporary schema work-counter instrumentation was diagnostic only. Its
  original file is preserved at `schema_runtime.before-trace.cpp`, SHA256
  `64b999774d64569bf2efe9712fe6fad4d80b07dcbcce4b3a6ec32ba589429488`.
  Both traced Foundation files were restored under exact hash guards, with no
  intervening owner edits. The final builds must use those restored production
  bytes; traced binaries remain explicitly diagnostic.
- `/m:4` development build 18 stalled before compilation and was interrupted;
  it supplies no build or runtime qualification. Build 19 returns to `/m:1`.

## Mode authoring and work-budget investigation

The measured Windows source contains 790 `PlatformDisplayModeValue` rows at a
52-byte native schema stride, three adapters/sources/displays/paths/catalogues,
22 identities, 96 identity bytes and 40 queries. Its runtime block is 83,712 bytes.
No collection duplication was found. Exported named mode objects incur repeated
name resolution during merge and complete-value validation. The Platform producer
already uses the schema's complete positional representation.

The design coordinator explicitly cleared a consumer-local normalization of this
one canonical collection. `prepare_platform_modes` checks exact member counts,
names and kinds against canonical declaration order before moving any payload.
It moves owned payloads without rewriting scalar values or presentation metadata,
preserves row keys/order and all external definitions/collections/references, and
uses the normal complete schema process and independent section validation.
This is an implementation-review item for the Platform owner; it changes neither
Platform publication nor generic export/merge semantics.

| Combined schema stage | Named export, remaining credits | Positional modes, remaining credits |
| --- | ---: | ---: |
| After assembly | 1,966,846 | 3,118,998 |
| Construction entry | 1,806,775 | 2,958,927 |
| Type resolution | 1,508,944 | 2,661,096 |
| Bulk validation entry | 1,498,364 | 2,650,516 |
| Complete validation | Exhausted | 2,030,342 |
| Description | Not reached | 1,907,340 |

The Vulkan authoring input is 384,000 allocated bytes. The exported Platform
working input changes from 1,859,712 to 1,935,872 allocated bytes after payload
moves; retained live-document capacity is included. No memory or work limit was
increased. `development-native-9-positional` and `development-native-10-inspection`
successfully bind, semantically validate, independently repack and publish the
combined result after acquisition release and temporary asset disposal.

Inspection remains a separate unmet gate: `schema::export_data` rejects its first
over-budget charge at 4,194,306 against 4,194,304. Native process exit remains 1;
successful construction is not native acceptance. Exporter costs are being
measured under unchanged defaults. The additional temporary instrumented file
has an exact backup `data_export.before-trace.cpp`, original SHA256
`fe80ca1306edbf12833f91ae495c3b10e5b8ae3f60a5718529876551e7b9d8da`.

`development-native-15-cost/native-qnbkdctc/ordered.log` records the complete
post-generation arithmetic model using the unchanged baker/publication formulas:
25,658 nodes, 617 names, 525 strings, 10,616 name bytes, 12,879 string bytes and
2,191,360 allocated live-document bytes. The derived baked size is 853,769 bytes.
Preparation requires a further 315,966 credits and publication 129,313, yielding
4,624,382 total: 430,078 above the default. This models required work without
executing beyond the cap; it is not a successful over-budget export. Mode-row
construction/recheck alone consumes 3,020,967 credits. The candidate metered
canonical-order name-resolution optimization received a read-only schema-owner
review on 6 December. The reviewer supports a private canonical-prefix path with
exact cross-domain name comparison, metered fallback at the same mismatching
child, sticky exhaustion and unchanged complete validation. A failed prefix probe
adds visible work to noncanonical fallback and may exhaust near-limit inputs
earlier. Implementation authority is still pending; no generic implementation or
policy change has been applied.

`development-controlled-11` passes all eleven cases with the normal 30-second
per-process watchdog, including 63 normalization and 268 section assertions.
`development-admission-13` additionally passes 1,263 assertions in 5.44 seconds:
Host admission closure at dependency/open/refresh/schema boundaries, busy
submission/release/disposal, prior-current retention after incomplete inventory,
new-generation stale-reference rejection, and retained CPU report export.

`development-controlled-22-bounds` passes 3,346 query assertions over 31 scenarios,
including imported bootstrap bounds, aggregate extension pressure, zero lists,
unstable enumerations and malformed native booleans/floats/text. The later
production rebuild adds both maintenance branches, advertised versus enabled
state and duplicate imported-list rejection; those additions require new evidence.

`development-native-23-current-refresh-stop/native-_yolr5b9` established a successful
current report from provider 3, capture 1, revision 1 before issuing refresh.
Rendering capture 4 held pending refresh at event 652; actual Platform capture 2
appeared at 692 and revision 2 publication at 731. Late acquisition 7 was released
at 1481, followed by cancelled terminal cleanup at 1486. Both children prepared at
1493/1504 before either stop at 1514/1515 and actual joins. This uses production
native calls with controlled fixture scheduling, not a naturally timed race.
Earlier Platform-stop attempts 18 and 20 encountered startup busy and do not prove
accepted refresh. Stronger exact-provenance assertions were subsequently added and
must be qualified on rebuilt production binaries.

GCC build 31 found a missing fixture `<climits>` include. Corrected affected build
32 succeeded with GCC 13.3.0, including the generated version-1 audit layout.
Logs: `development-gcc-31.log` and `development-gcc-32.log`. This is development
portability evidence, not final source qualification.

The current-snapshot consumer now distinguishes the acquired report's header
capture/revision from latest provider status. A later failed refresh can leave
older current bytes usable; status remains separately recorded. The checked
header must still match the authenticated acquired provider, and independent
standalone validation remains mandatory. Successful refresh must carry its exact
terminal snapshot and successful completed capture; it never performs a substitute
current read. Controlled current-after-failure, in-progress status and invalid
refresh cases are Platform-owner review items.

The explicit native fixture additionally exports standalone Platform before merge
while its acquisition is protected. The runner compares every canonical Platform
definition, root and collection with the full combined export after repacking and
source release. These additional exports are fixture work. They neither replace
the required complete combined `schema::export_data` inspection nor alter its
unchanged production limits.

## Current implementation boundary

`vulkan_audit_query` owns the fixed profile, independent audit bounds and legal
native dispatch. `vulkan_audit_members.def` is the explicit member mapping;
`field_inventory.py` independently reads the pinned native header and checks both
mapping and schema, including six deliberately defective variants.
`vulkan_audit_report` owns logical authoring, the one canonical mode normalization,
semantic validation, exact LUID association and strict schema export.
`vulkan_audit_capture` owns local admission, exact nonreused correlation, Platform
acquisition, schema requests and settled publication. It reserves native/bootstrap
failure diagnostics even when constructing a candidate fails. Capture generations
and private native maps retire separately from retained immutable CPU reports.
`vulkan_audit_selection` reports eligibility and explicit reasons without creating
native objects; graphics remains unresolved without a surface.

The only Framework contract addition is `CReportValidation::begin_section`. It
reuses the standalone semantic traversal over a protected checked view, exact
canonical declarations/header/capture and rooted named collections. Standalone
validation still rejects a combined report. Foreign declarations containing or
referencing Platform types, extra Platform types/roots, renamed collections,
unrooted records and invalid ranges reject. Rendering corruption is independently
rejected by the Rendering validator without changing valid Platform semantics.

All schema and affected contract markers remain version 1. The complete generated
layout is `rendering/runtime/vulkan_audit_layout.inl`, SHA256
`b83b4a17238d95b23b9e98bb25389cd32478bb0355309e1237a0fc9e8bbb641f`.
Rebuilt GCC, Clang and MSVC x64/Win32 Debug generators emit identical bytes
(`audit-layout-{gcc,clang,msvc-x64,msvc-win32}.inl` in the evidence directory).
The layout includes explicit size, alignment and every member-offset assertion
and compiles in Win32 Debug. `schema-artifact-regeneration-82.json` records these
hashes and the byte-identical regenerated declaration source, SHA256
`4a4f8f82315f437f61d03546f48325c6c86d0ba409242cc4b2ffd083cee95cf8`.

## Production-byte development qualification

The Windows compiler selected by the projects is MSVC v143, tools 14.44.35207,
compiler file version 19.44.35230.0. The installed 14.51 compiler is not the selected
compiler. `msvc-properties.json` records evaluated build properties;
`windows-runtime-toolchain.json` fingerprints the selected compiler, x64 Vulkan
loader 1.4.363.1 and validation layer DLL/manifest. The layer advertises API
1.4.363 and implementation 1. The engine header pin remains 1.4.321.0 at commit
`2cd90f9d20df57eac214c148f3aed885372ddcfe`. No dependency was installed or updated.
Windows reports build 10.0.26300. Linux uses Ubuntu GCC 13.3.0, Clang 18.1.3,
CMake 3.28.3 and WSL kernel 6.6.87.2; exact output is in `linux-toolchains.txt`.

| Runtime/tool input | Raw SHA256 |
| --- | --- |
| System32 x64 `vulkan-1.dll` | `f4740173f8706ee968cbf5611246877b55ce9ec1027bccd6aa3a632154378a5b` |
| SDK x64 `VkLayer_khronos_validation.dll` | `451ed11cbc799f858cbc0e843766d2990527c03f93f7a85f03bc1e67b605a435` |
| SDK validation manifest | `672a281330703083230ff02cabdd1afd524b600e0a11ae8610119e06e4183b02` |
| Selected HostX64/x64 `cl.exe` | `e87e78b3ef6580b75aebda843f8a22e874612d9f766344046551399f898eb226` |

Build commands use MSBuild `/m:1 /nodeReuse:false /p:PreferredToolArchitecture=x64`.
Solution platforms are `x64` and `x86`; the latter maps projects to `Win32`.
The invalid `Debug|Win32` solution invocation in build 44 failed before building
and is not qualification. Builds 46 (Win32 Debug), 49 (x64 Release) and 52
(x64 Debug) succeeded with no warnings. Linux commands are `cmake --build
build/linux-identity --parallel 4` and `cmake --build
build/linux-bundle-clang-debug --parallel 4`; builds 48/53 and 45/55 respectively
rebuilt all targets successfully. Subsequent fixture grouping changes require the
recorded incremental consumer rebuilds rather than relying on old test executables.

The final four-boundary fixture grouping is rebuilt by Win32 build 68, GCC 71,
Clang 72, x64 Debug 74 and x64 Release 75; each succeeds. Windows attempts 70/73
failed before compilation when `python` selected an unusable launcher (exit 9020).
The corrected commands prepend the existing Python 3.14 installation directory
to that process's PATH. No tool installation or source workaround was used.
Schema fixture builds 79/81 regenerate the x64/Win32 layouts successfully.

The runner records exact process commands, binary SHA256 values, watchdogs,
elapsed time, exit status and per-case logs in each `results.json`.
Controlled invocations use `--suite audit-controlled --binary <MorphicTests>`;
native invocations use `--suite audit-native --host <MorphicEngine> --profile core
--validation required --workers <1|2>`. Every native process has isolated runtime
roots. The normal watchdogs remain 30 and 120 seconds respectively.

- `development-controlled-34-production`: all controlled cases pass, including
  3,558 query, 2,232 ownership and 314 section assertions.
- `development-controlled-38-section`: 319 assertions include independent NaN and
  malformed native-text rejection in the Rendering section.
- `development-controlled-gcc-39` and `controlled-clang-47`: complete controlled
  suites pass under the default watchdog. Subsequent correlation/terminal changes
  have targeted current-code admission evidence in `controlled-gcc-51-admission`
  and `controlled-clang-57-admission`; the latter includes rejected correlation
  reuse. `controlled-clang-58-status` qualifies the separately grouped latest-status
  cases. Earlier evidence does not claim to test later source changes.
- `controlled-win32-50`: query, selection, section, modes, admission and early
  preparation groups pass. Ownership and preparation groups 4/5 hit the 30-second
  watchdog and fail. The same cases were subsequently divided into five-scenario
  ownership/status groups and twelve eight-boundary preparation groups (95 total
  boundaries). `controlled-win32-59-split` passes every group except preparation
  group 10 (boundaries 80–87), which still exceeds 30 seconds. Build 68 succeeds
  with the same 95 boundaries divided into 24 processes of at most four boundaries;
  `controlled-win32-69-final-groups` passes all 32 processes, including the
  independent inventory and every preparation group. The longest process is the
  section case at 23.89 seconds; total subprocess time is 221.49 seconds. No
  watchdog increase or dropped boundary is used.
- `controlled-gcc-76-final-group` and `controlled-clang-77-final-group` pass the
  rebuilt late-group selectors (`prepare-23` and `prepare-20`) plus the independent
  member inventory. The unchanged cases retain their earlier complete GCC/Clang
  suite evidence; this partition-only change does not repeat those matrices.
- `controlled-debug-78-lifetime` passes the affected held-loss, grant-lost,
  return-lost, both marker-order and terminal-peer cases on the rebuilt executable.
  `controlled-debug-80-platform-report` passes 1,478 existing standalone Platform
  assertions in 13.07 seconds, exit 0 under the 30-second watchdog.
- `development-native-35-production-platform`: strengthened exact current/refresh
  provenance, late acquisition release and real pair preparation/join pass with
  required validation and process exit 0.
- `development-native-43-equivalence-source`: the protected standalone Platform
  export succeeds (754,940 JSON bytes); full combined export still fails at the
  first rejected charge 4,194,311/4,194,304. Exit 1 and immediate failure shutdown
  are not graceful-preparation or combined-audit acceptance. This new first
  rejection is not a replacement total-cost estimate for the earlier diagnostic
  model, which belongs to its own source/binary identities.

`native-pending-56-w{1,2}-{query,schema,platform}` passes all six production-native
shutdown cases, each with required validation, zero reported validation errors,
exit 0 and no watchdog expiry. Observed held phases are query 6, acknowledged
schema 22 and acknowledged Platform refresh 12. The query fixture pauses between
real calls; it does not claim a forced driver-call stall. Scheduling and pressure
injection remain distinct from naturally occurring timing or FIFO saturation.

| Host workers / pending work | Elapsed seconds | Terminal cleanup event | Both prepared by | First stop | Final actual join |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 / query | 6.94 | 921 | 953 | 956 | 971 |
| 1 / schema | 7.44 | 1004 | 1011 | 1021 | 1034 |
| 1 / Platform | 17.03 | 1454 | 1472 | 1482 | 1497 |
| 2 / query | 6.94 | 1075 | 1103 | 1106 | 1121 |
| 2 / schema | 6.98 | 1144 | 1157 | 1167 | 1180 |
| 2 / Platform | 16.83 | 1662 | 1687 | 1690 | 1710 |

Both Platform cases first consume provider 3/capture 1/revision 1, then admit the
explicit refresh for Rendering capture 4. The held acknowledgement occurs at
643/641 respectively; the later grant at 733 carries acquisition 7 and exact
provider 3/capture 2/revision 2. It is released before terminal cleanup. Schema
output acquisitions are released before temporary disposal; Platform current is
never disposed. The unchanged accepted 1A.2 held-query and actual terminal-peer
join evidence remains separate from these new native audit cases.

`native-accounting-63-w{1,2}-{query,schema,platform}` repeats the six pending-work
cases after adding a schema-grant event and exact acquisition accounting. Each
received Platform/schema acquisition is matched by capture and acquisition ID to
one later release; every schema temporary is disposed after that release. All six
pass, with exit 0, zero reported validation errors and the 120-second watchdog.

| Host workers / pending work | Elapsed seconds | Platform acquisitions | Schema acquisitions |
| --- | ---: | ---: | ---: |
| 1 / query | 6.89 | 0 | 0 |
| 1 / schema | 7.38 | 0 | 1 |
| 1 / Platform | 16.68 | 2 | 3 |
| 2 / query | 6.97 | 0 | 0 |
| 2 / schema | 7.03 | 0 | 1 |
| 2 / Platform | 17.07 | 2 | 3 |

The Platform cases include a successful current observation before the admitted
refresh. Their extra schema results include earlier Vulkan-only startup attempts;
all obligations are counted, including those arriving after preparation.

`release-native-66-platform` passes the x64 Release validation-off pending-refresh
smoke in 6.17 seconds, with two Platform and three schema acquisitions balanced.
`release-native-67-full` fails full combined inspection in 0.85 seconds, exit 1,
at first rejected work charge 4,194,306. Its one Platform and three schema
acquisitions are balanced, but neither that cleanup nor the separate pending-work
pass qualifies the full Release audit. The earlier diagnostic total-cost model
does not describe this later binary without a new complete measurement.

## Outstanding acceptance

Complete combined native current and refresh inspection, full native Platform
before/after equivalence and device-identity samples remain blocked by export
work cost. Ritchie authorised the read-only schema-owner review on 6 December;
that review is complete and supports the bounded candidate described above.
Generic implementation or changed limits remain unauthorised. Affected consumer
builds, regenerated layouts and current source/binary fingerprints are recorded
below. Complete Release audit smoke and the full inspection gate must settle
before a frozen acceptance package. Independent,
Platform-owner and applicable Host implementation review and overarching
reconciliation have not yet occurred. No Linux native run or display backend,
GPU execution, persistence, commit or push is claimed.

## Current formatting and build follow-up

The final source check expanded long or compound conditional returns in the new
audit code and substantively changed sections to match `AGENTS.md`. No query,
schema, ownership or limit behavior was intentionally changed. GCC build 88 and
Clang build 89 rebuild all affected consumers; targeted query, independent-section
and admission/retention checks pass in `controlled-gcc-98-*` and
`controlled-clang-99-*`. Both include the independent member inventory.

The Release schema-fixture build 83 exposed LNK4020 warnings about type records
in `MorphicCore.pdb`. A Core rebuild (84) and consumer relink (86) did not clear
them. The generated PDB was preserved as
`MorphicCore.release-before-clean-87.pdb`; a fresh-PDB Core rebuild (87), solution
build (91) and schema-fixture build (92) still report the warnings. Builds exit 0;
91 reports 348 warnings and 92 reports 60. No compiler settings, dependency
versions or production behavior were changed to suppress the diagnostics. This
debug-symbol limitation remains explicit and is not a warning-free build claim.
`release-native-97-platform` passes the current rebuilt pending-refresh smoke,
with actual acquisition settlement and pair retirement. The complete Release
inspection gate remains separate and unmet.

Current x64 Debug build 93, Win32 Debug build 95 and schema-fixture builds 94/96
succeed without warnings. Current x64 Debug/Release, Win32 Debug and Linux
GCC/Clang generators reproduce the identical complete layout. The 40-entry
`binary-inputs-103.sha256` manifest has SHA256
`261bf1d42dbb206d21e4861479c8cb99674b9e592dec58b8961ac5d1ecead778`.
It includes Host, Rendering, Platform, Executive, Audio, tests, schema fixture and
Core library for each of the five build configurations.
`controlled-debug-100-{query,section,admission}` passes 3,558, 319 and 1,266
assertions respectively; `controlled-win32-102-*` passes the same targeted cases
under the default watchdog after the formatting-only rebuild. Earlier complete
Win32 preparation coverage remains separately identified above.
`native-current-101-w{1,2}-{query,schema,platform}`
passes all six pending-work cases on those exact current binaries, with required
validation, zero reported validation errors, balanced acquisitions, exit 0 and no
watchdog expiry. Source binding is the 32-file manifest below; the individual
`results.json` files bind the actual Host/module binaries and complete commands.

| Host workers / pending work | Elapsed seconds | Terminal cleanup event | Both prepared by | First stop | Final actual join |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 / query | 6.94 | 935 | 969 | 972 | 987 |
| 1 / schema | 7.40 | 1016 | 1024 | 1034 | 1047 |
| 1 / Platform | 20.33 | 1471 | 1489 | 1499 | 1512 |
| 2 / query | 6.93 | 1114 | 1149 | 1152 | 1167 |
| 2 / schema | 6.96 | 1176 | 1201 | 1204 | 1219 |
| 2 / Platform | 18.90 | 1663 | 1681 | 1691 | 1706 |

Each Platform case accounts for two source and three schema acquisitions; each
schema case accounts for one schema acquisition. Both Platform cases require
successful current provenance followed by acknowledged refresh and the later
exact returned capture/revision. Pending-query cases acquire no Host report or
schema output. This qualifies actual production queries and cleanup under the
explicit fixture schedule, not complete native inspection or GPU execution.

## Current implementation source manifest

The following 32-file manifest records the current bounded implementation inputs,
including control-flow formatting corrections. It excludes this evolving record
and all eleven coordinator documents. Its SHA256, including the final LF, is
`1309fb088f2f3723495283c5e42d4f3a162418ca74458a2c1ab97963d5878198`; the retained copy is
`build/validation/stage1a3/source-inputs-90.sha256`. This is an interim source
boundary, not final acceptance or authority to commit. The prior source boundary
remains in `source-inputs-through-51.sha256`.

```text
bf2ecf3847586802486fd82953de2d8212a4edef13b6f23dfdbed7e2f18117a1  framework/platform/report_validation.cpp
3069145c2fe4e56c5261a46138d6cc1fe3314f00418fff766466b01af487513c  framework/platform/report_validation.hpp
f1973b2b1ee93a5ea6c8095777ebe7328b92569d5d01537df541c07f477bac1e  policy/morphic_policy.cfg
71a2ce6cc1c1b04a0672552d170d98cf875a96985dddcef0de9e95592e259ef3  rendering/runtime/platform_dependency.hpp
d5666289c086503639fdf19bd5e3d7202ab07b83a44b0afc155b726f9808c2c2  rendering/runtime/render_worker.hpp
6fae40dfc410dadde3dd7029568816cc8f62054f28d2746fcdc2945f07c73bc7  rendering/runtime/vulkan_audit_capture.cpp
b7a9919f6c39ac388c91f3c41b9edfac22599cfa95cd2d0cb97e9267d2ae2ffa  rendering/runtime/vulkan_audit_capture.hpp
b83b4a17238d95b23b9e98bb25389cd32478bb0355309e1237a0fc9e8bbb641f  rendering/runtime/vulkan_audit_layout.inl
3cf1bd5f91cca61cdf80c0b8fc9a1e57d6167d33f8f8d16b0fd5e31a7346b9e9  rendering/runtime/vulkan_audit_members.def
4172fb3e8b032fcce4fd788a71e310f2b80957043bed23376614c2ef8091f487  rendering/runtime/vulkan_audit_query.cpp
aca7e78887add85dc4648258c68378af6ed1dc606012d37c8a7d959ff610f2bb  rendering/runtime/vulkan_audit_query.hpp
91b5bceb101687ea610df3199a268fe4201b11d4801ddf3b55311d03b19fb790  rendering/runtime/vulkan_audit_report.cpp
b326f1e8344e49291cfed894f383b557935277b3ac9890b8d80dd61084a0a4ff  rendering/runtime/vulkan_audit_report.hpp
63213be1e1c25aee8f4968a81fd2bb344b407f15a7654961dfe5c1c700b8704b  rendering/runtime/vulkan_audit_selection.hpp
4a4f8f82315f437f61d03546f48325c6c86d0ba409242cc4b2ffd083cee95cf8  rendering/runtime/vulkan_audit_types.inl
ae939ded611ea57f267bf4fadf5eb3b186e3b2cd2ebab3995464dbf11b20bd47  rendering/runtime/vulkan_instance.cpp
352a4fadb257d79a0a8eedb81d4457e3a5abc30ad67813db989542d4cd33eda9  rendering/runtime/vulkan_instance.hpp
e87b88ffb62bf25ec67d3eeb21514155bf59b37c492115f4e8ba0d8539721a91  rendering/runtime/vulkan_native_text.hpp
a3405158872aa0ce3a2ee673bf54018b7321c4fb5283a9e69328a20736c2b5e6  rendering/runtime/vulkan_peer.hpp
4c6f132bd87ca07569cae80195613b3341e78b440cfe320faeb3b864f78acace  rendering/runtime/vulkan_prep.cpp
694b374a6b204b7de46cc760f40eaac786696a3d665e1fbb9d1a932d09be4867  rendering/runtime/worker_link.hpp
90f3885596275943dd93a5461dbf0a907666ce21c89154e633fc8ed8fb3ff6fb  tests/main/MorphicTests.cpp
a3755837356869504e930553ca1cde7c96bd29fbceef3b6a9acb446d3da04411  tests/vulkan_audit/audit_cases.cpp
9c3f92867bff63fe06ab5a237be35c1fd1bcb315fd991926a1f6d70fe99ad117  tests/vulkan_audit/field_inventory.py
0079b96726447eb7e44862b1f905e4653e0542e93308ac3ce9e305a9bb18def1  tests/vulkan_audit/ownership.cpp
a803690bb302f11b6d547a58fea44762b131888ed14a1c9eff64288e97cbfae5  tests/vulkan_audit/run_tests.py
c3f83cee66cf1712f9418f81567cc95f84cc89d306e11fe212991145ca79ba7e  tools/generate_vulkan_audit_schema.py
dfbf6e0f5c66158a7e03005d84854d4c15c4ead7433efcd1e10ae9d9fb192327  tools/schema_reference_fixture.cpp
adf6b2a2171bdeedb0cb9ce0d4754daa45d8c9f9891bdd2563a2934b5a674e96  visual_studio/MorphicRendering.vcxproj
857e2c46dd44a1d56780f95aded47e12af8e776e349e155b73fe2cc3e81121da  visual_studio/MorphicRendering.vcxproj.filters
a27906ae1f9d4258ee65884c069a12c1860210101cf9ec9479d88ee9fb651176  visual_studio/MorphicTests.vcxproj
1c6cc39d3e0eb2da5f9d3289bf49ff6392c757a28ec9ccbd53575e0cfe359569  visual_studio/MorphicTests.vcxproj.filters
```

The latest preservation comparison is `coordinator-documents-85.json`: ten of
eleven raw hashes still match dispatch. The externally edited stage plan remains
untouched. Tracked line endings, raw final-newline/leading-header checks on all
33 implementation/record files and `git diff --check` pass.

## Preserved diagnostic identities

The two temporary instrumentation sources are retained only as diagnostic
evidence. Their corresponding Foundation production files match their original
starting bytes and have no working-tree changes.

| Evidence | Raw SHA256 |
| --- | --- |
| `data_export.cost-model-trace.cpp` | `71d87ae0876e4906977dca476bd4bdb45777eb2a07edd8188b487911167190cc` |
| `schema_runtime.work-trace.cpp` | `0d090e67c7de7c33c9e8e3979b04ba6229b5100197fae0f8e93f9eef4d607f2b` |

The native-15 cost-model binary identities are Rendering
`761611a0bed4f4d3fb72e99b3b40d61dcb19fd46d6dc08d1a355709830f009d3`
and Host `f6580f2ed497b23c9a1c4baf6fd5707a79dbe95ef5cf754e987a1df128a59ca4`.
These traced binaries do not qualify later production-byte runs.

## Interim handoff package

All commands and process exits are retained in the build logs and per-run
`results.json` files under `build/validation/stage1a3`. The current package is
recorded by `package-105.json`; it binds this record separately from its manifests
to avoid a self-referential digest. This is an inspectable blocked package, not
the final independent/affected-owner acceptance submission.

| Manifest | Entries | Raw SHA256 |
| --- | ---: | --- |
| `source-inputs-90.sha256` | 32 | `1309fb088f2f3723495283c5e42d4f3a162418ca74458a2c1ab97963d5878198` |
| `binary-inputs-103.sha256` | 40 | `261bf1d42dbb206d21e4861479c8cb99674b9e592dec58b8961ac5d1ecead778` |
| `evidence-inputs-104.sha256` | 1,833 | `82c0b5c61d12054e4fbdb70a169af478c8b03a793c5bc5abee5a8a5d70912b38` |

Source/binary paths are repository-relative; evidence paths are relative to the
evidence directory. The evidence manifest includes preserved failed and diagnostic
runs; it excludes itself and `package-105.json`. Inclusion is not a pass claim.
Current 97–102 runtime/controlled result identities were checked against the
actual current binaries. The unchanged source-manifest bytes were checked again
after the final runs. The latest coordinator comparison is
`coordinator-documents-current.json`; only the previously identified external
stage-plan edit differs from dispatch.
