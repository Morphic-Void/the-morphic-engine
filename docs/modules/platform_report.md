# Host-owned Platform report

**LP05 · 18 December 2026.** The [portable report](linux_x11_display_reporting.md#portable-contract)
now records the discovery profile selected by the adapter. For qualification
see the [validation record](platform_report_validation.md). The earlier
worker and facility decisions remain in effect.

On Linux, activation and explicit refresh use a [private reporting connection](linux_x11_display_reporting.md#session-and-topology)
to the selected X11 screen. A missing or failed connection preserves the
prior publication and updates status. A reachable server without RandR
1.3 can publish an unsupported discovery result. Optional hardware
identification follows verified provider links. Window placement, scaling
and input routing remain independent of report availability.

**Scope A and B status on 3 December 2026.**
Scope A supplies generic Host facilities in `d46d496b`; scope B integrates the
Platform report in `83e40985`. The user accepted both coordinator clarifications,
R1 and R2, before implementation. Scope B's implementation and evidence were
[independently reviewed](platform_report_review.md#scope-b-independent-implementation-review-2-december-2026)
with no blocking or actionable findings.

The current sections below describe the delivered worker, compact report, generic
Host schema/facility handoff and independent reader lifetimes. Platform owns report
workflow and native semantics; Host owns generic routing, conditioning and immutable
retention. Input/HID migration remains a separate item in the
[Host backlog](../backlog/host_endpoint_follow_on.md#generic-provider-registration-for-input-and-reports).
The [November checkpoint](#historical-november-checkpoint) is retained as historical
context, not current API guidance. See the [scope B evidence](platform_report_validation.md#scope-b-implementation-evidence-2-december-2026).

## Agreed worker startup and division of work

Implemented; agreed 2 December 2026. Platform requests a report service
execution during module startup using the common child-creation mechanism. Creation
and worker initialisation/readiness must succeed before Platform advertises ready.
Failure fails Platform startup and unwinds partial resources through the normal
lifecycle. The worker remains until Platform unload and parks between captures,
including before the first report request; Host supplies the serviced wait loop.

The worker owns eligible native discovery, query-session resources, compaction,
authored-document construction and report-side validation. Generic schema
composition/baking and heavy schema reclamation use Host conditioning services.
The Host owner thread retains bounded generic routing, lifecycle and acquisition/
backing bookkeeping, plus generic lifecycle/deadline and publication checks.
Scope B removed checkpoint copying/adoption and report-specific Host validation;
independent report-semantic validation runs on the worker over the exact acquired
schema result, as described below.

No current Windows report query has an identified main/Host-thread requirement.
Scope B qualified native capture on the worker on the recorded Windows desktop;
no pump-side report-query protocol is used. Any future demonstrated affinity must
be handled on its required thread. Window message handling remains on its owner
thread, which must not synchronously wait for the DXGI capture worker. Optional
generic deadlines, capacity bounds and shutdown/quiescence obligations still apply.

The routing and ownership split below is implemented through exact worker-endpoint
registration and generic publication; the module coordinator no longer handles
report captures.

## Agreed request routing and ownership

Implemented; agreed 2 December 2026. Consumers request through Host.
Current-report reads acquire the Host-retained published snapshot; update requests
route to the report worker without relay through the Platform pump. The worker
owns each accepted capture, including admission, native discovery, construction,
schema-service requests, cancellation and completion. It uses its own authenticated
endpoint, correlations and acquisitions. The pump owns worker startup/readiness,
failure observation and shutdown coordination, without relaying report payloads
or sharing mutable capture state.

Host owns the published immutable result. Publication secures current retention
before the worker releases its temporary acquisition. Each reader receives an
independent acquisition, valid independently of worker/Platform retirement. Preserve
one active whole-report capture, decline overlapping updates and retain the prior
publication after a failed refresh. Requester departure does not abandon an
accepted master-report refresh. Shutdown closes admission, cancels outstanding
work and establishes actual quiescence through the asynchronous lifecycle.

The generic registration/publication contract below binds the facility to the
worker's exact endpoint and associates it with Host-retained current data. The
checkpoint's coordinator-bound report route and owning capture messages were removed
in scope B.

## Agreed generic facility contract

Implemented; agreed 2 December 2026. A facility has a request endpoint and
an optional Host-retained current immutable asset. Its public key combines the
provider module and Framework service-contract identifier, with an explicitly
checked contract version. The worker registers itself through its authenticated
endpoint; Host verifies the module declaration and returns an opaque token bound
to that exact installation and endpoint. Allow one registration per facility.
Reject duplicates; replacement requires withdrawal and a fresh registration.
Existing routes never silently redirect to a replacement.

Registration may occur during startup, but public availability requires both
worker and module readiness. Generic activation notification lets Platform initiate
its initial capture without a report-specific Host startup operation. An absent or
withdrawn facility is unavailable; an active facility without current data is not
ready for a current-data read. Reuse routed-service operations and their bounded,
endpoint-scoped correlation and retirement rules. Platform interprets operations
and decides semantic admission; current-data acquisition is a generic Host operation
that does not need to wake the worker.

To publish, the worker supplies its registration token, an immutable Host asset
acquisition belonging to its endpoint and the expected current publication revision.
Host checks authority, lifetime, asset suitability and revision, secures current
retention and atomically replaces the current reference. Success returns a new
revision; failure preserves the prior publication. The worker retains its acquisition
until the outcome establishes whether Host secured retention. Readers acquire
independent references. Replacement releases old current retention without
invalidating existing readers. Publication does not copy report bytes or interpret
native report facts; required independent semantic validation precedes publication.

A small bounded provider-defined status record may accompany publication or be
updated separately. Host stores/returns it without interpreting report fields,
preserving update history and failure diagnostics independently of current data.
Withdrawal or provider shutdown closes new requests/current acquisitions, removes
discoverability and releases current retention. Existing reader acquisitions remain
valid; outstanding operations settle through cancellation and quiescence, and late
publications using retired tokens are rejected. Begin with one current slot per
facility, explicit reads, no publication subscriptions and no automatic fallback.

The following sections specify the concrete messages, ownership and counter policy.

## Agreed facility messages and ownership

Implemented; agreed 2 December 2026. Endpoint-scoped request IDs are echoed
in results. Registration supplies contract identifier/version, current-data kind
or `none`, and initial opaque status; it returns status and a registration token.
Publication supplies registration, expected revision, the publishing endpoint's
source acquisition, original eligible-time anchor and status; it returns status,
registration and resulting/current revision. Status-only updates supply registration,
expected revision and status, returning status, registration and current revision.
Withdrawal supplies registration and returns status and registration after its
registration-bound obligations settle.

Status has a byte count and up to 20 opaque bytes, with unused bytes zero. All
requests except publication use POD transport; publication uses an owning bounded
record, without report bytes or borrowed worker storage. Results are POD. Host
derives identity from authenticated metadata and owns registration/current records.
The worker owns its source acquisition until the publication outcome; publication
adds independent Host retention rather than consuming that acquisition. Provider
source-handle disposal must not invalidate current data or later acquisitions.

`FacilityActivated { registration }` follows worker/module readiness. The worker
must finish startup and declare ready before awaiting activation. Publication swaps
data/status atomically; rejection changes neither. Status-only updates do not advance
publication revision. The worker serialises publication/status mutations until their
results. Withdrawal closes admission immediately and completes asynchronously after
registration-bound work settles, without waiting for independent readers. It does
not prove worker execution retirement. Retain result capacity before mutations;
transport acceptance is not semantic success and delayed replies do not justify
resubmitting accepted requests.

Use 64-bit registrations/revisions, reserve and skip zero, and assume colliding old
references have retired before a complete cycle. Add no exhaustion state or wrap
recovery protocol. Exact active lookup and endpoint/installation binding establish
validity; revision conflict checks use equality. A lowest-valid watermark is optional
where useful to existing retirement, not a required extra mechanism or proof that
every higher value remains valid. This replaces the earlier proposed lifetime-wide
non-reuse/fail-on-wrap rule. Unrelated services' counters are outside this agreement.

## Agreed facility admission and failures

Implemented; agreed 2 December 2026. Limit registrations (including retiring
records) to 64 across Host and 16 per module, with one registration/current slot
per facility and one outstanding publication/status mutation including result
delivery. Reserve one withdrawal operation in each registration record so ordinary
capacity pressure cannot block closure. Limit consumer snapshot acquisitions to
256 across Host, counting those surviving replacement/withdrawal, and publication
size to 16 MiB generically. The reference figures below add no Platform-specific
memory rejection. Reuse
existing 64-route/256-operation admission; worker source
acquisitions remain under existing asset/schema services.

Reserve operation/result/retention capacity before mutation and acquisition capacity
before exposing a reader view. Capacity returns `busy`; allocation failure returns
`allocation_failed`; neither changes prior state. Keep unaccepted requests for
capacity-driven retry, but do not resubmit accepted requests. Output pressure retains
results while lifecycle/cancellation progress continues. Platform declines overlapping
whole-report updates as `update_in_progress` without queueing.

Ordinary validation/authority/conflict errors leave current data intact and do not
fail the module. Capture/processing failure preserves current and records original
diagnostics through provider status. An optional deadline covers queueing through
publication without reset when supplied; the mandatory five-second default is
removed below. Requester departure does not
abandon an accepted master refresh. Provider departure withdraws availability and
retires work after actual quiescence, preserving earlier readers. Creation,
initialisation or registration failure prevents Platform readiness; unexpected worker
failure withdraws the facility and follows normal module-failure policy. Saturation
alone is nonfatal; accepted-obligation loss/uncertain publication follows existing
runtime failure policy. Timeout never proves safe retirement.

## Agreed declaration setup and authored payload

Implemented; agreed 2 December 2026. The worker prepares declarations once
per installation from the canonical Framework types source, shared with generated
layouts and fixtures and revised to the compact layout. During startup it submits
an owned parsed document through generic `SchemaProcessRequest` using `existing`
assembly and `schema_document` output. Retain the resulting declaration asset for
captures and release its acquisition after descriptor reads. Local authoring type
state is independently worker-owned; no aliases survive document transfer.
Declaration setup and facility registration must succeed before worker readiness.
Activation then starts initial capture; setup failure prevents Platform readiness.

Each capture authors one owned document containing only `instances` and `data`:
the `PlatformReportHeader` instance named `report`, plus adapters, sources, displays,
paths, catalogues, shared mode values, preferred references, logical monitors,
monitor members, native identities, identity bytes and query outcomes. Preserve
provenance and identical-complete-list sharing. Author
logical text/span values and absent/present-empty forms; include complete referenced
target collections without native pointers, temporary string IDs or external targets.

[Platform authoring](../../platform/runtime/report_candidate.cpp) pairs the generated
header and [twelve typed collections](../../framework/platform/report_collections.def)
with the installation's stationary, unedited canonical declarations. The
[Foundation traversal](../../foundation/schema/document/data_reconstruction.cpp)
checks the record extent, alignment and stride and emits positional values. Each
collection batch still visits at most eight rows. Platform resolves text IDs and
chooses span targets synchronously. Negative text IDs mean absent and zero means
empty. For a zero-length span, a negative collection ID means absent and any
other ID means present-empty. The baker assigns destination IDs.

The worker requests `compose_roles` to `runtime_data_block`: input 0 is the retained
declaration asset, input 1 the owned capture document, with `types_source = 0`,
`instances_source = 1` and `data_source = 1`. Carry original capture deadline/limits.
After owning transport acceptance Host owns document processing/retirement; retain
no aliases. The self-contained result proceeds through independent validation and
facility publication. Dispose declarations during shutdown after outstanding schema
uses settle; published reports/readers remain independent of that asset.

Apply the pre-release version-1/rebuild policy during implementation.

## Agreed independent semantic validation

Implemented; agreed 2 December 2026. A separate stage on the report worker
uses the reusable Framework validator to check the returned self-contained baked
report against the contract and expected capture identity, without consulting
native staging structures or relying on authoring conclusions.

After checking the schema result descriptor, attach a non-owning `CBakedDataBlock`
to the complete acquired byte range. Keep its acquisition throughout validation;
no extra full report copy is needed. Validate the compact layout, types/version,
installation/capture identity, relationships, references, query provenance,
known-field justification, qualifiers, limits, final text/spans and allowed sharing.
Start synchronously on the worker with bounded traversals/work, normal allocation
failure handling and loop-boundary checks. Use existing qualification measurements
without a bespoke Platform cross-phase memory budget.

Views and scratch remain worker-local. Associate success with the exact asset/
acquisition/capture, clear validator views/scratch and return through serviced
dispatch before publication. Hold the acquisition through the publication outcome;
replacing/modifying the candidate requires revalidation. Failure preserves current
data and records copied diagnostics. End all reads before acquisition release and
candidate disposal; cancellation still requires actual access completion.

Semantic validity is the Platform provider's obligation. Host performs generic
publication checks without report-specific validators or module callbacks. Published
reports and readers retain no validator-state dependency.

## Agreed capture timing policy

Agreed 2 December 2026: no mandatory capture completion deadline. Remove the earlier
five-second default for asynchronous service-thread creation. Platform normally
supplies an all-zero deadline anchor to schema processing/facility publication.
Retain generic optional deadlines; when supplied the same origin spans queueing,
retries, processing and publication. This adds no caller-timeout API and does not
change runtime shutdown policy. Keep finite retries/counts and generic work limits,
with elapsed-time measurements/diagnostics. Restriction handling and cooperative
cancellation/shutdown servicing below are also agreed.

## Agreed restriction and cancellation servicing

Implemented; agreed 2 December 2026. Ordinary worker discovery, authoring
and validation may continue while Host execution is restricted. Use the worker's
own authenticated context, submit Host services asynchronously and park while
waiting. Do not force Host maintenance or enter restriction for ordinary capture.
Remove the old restriction-based discovery gate.

Service a native operation or a bounded batch before yielding to the dispatcher.
Windows translation, mode rows, identity construction and comparison use
batches of eight, as does each resumable heap pass. This keeps the larger
supported inventories interruptible. Clock readings measure native calls and
worker turns. There is no separate half-millisecond slice or per-row clock
test. The dispatcher supplies the service cadence. Keep lifecycle, cancellation
and completion intake active and park on reply or capacity waits.
Cancellation is sticky: start no further capture/publication work and clean up.
For pending schema admission, send cancellation after `Accepted` and receive the
terminal result; safely retire a late success. Requester departure does not abandon
an accepted master refresh.

Withdrawal closes admission/availability; worker cleanup ends reads, retires native
resources on its thread and settles schema/publication obligations. Host destruction,
join and endpoint retirement prove quiescence; prior readers remain valid. Entered
native calls/synchronous schema phases can delay cancellation until return/checkpoint.
Qualify those delays, each phase, output pressure and one Host worker. Smaller owned
batches address excessive delays; native delays follow existing shutdown policy.
Elapsed time never authorises freeing live state.

## Agreed Platform memory policy

Revised agreement, 2 December 2026: remove the bespoke Platform transient-memory
budget and cross-phase accounting. Treat 2 MiB report size and 16 MiB transient
storage as reference/qualification figures, not additional failure thresholds.
Keep native count validation, checked allocation arithmetic, finite retries and
existing generic service limits. Allocation failure preserves current data and
records the failed stage. Measure size/peak memory during qualification using
existing instrumentation; introduce no permanent Platform tracker for these figures.
This supersedes the earlier agreement to enforce them as Platform limits.

The historical corrected sample was 148,912 bytes (145.42 KiB), with separate
Platform staging and Host import peaks of 6.67 MiB and 0.51 MiB. Scope B's compact
desktop report is 83,712 bytes. Its qualification measured a 19,013,632-byte Host
process working-set peak; this includes other engine activity and is not a
per-capture heap measurement. See the
[current size/memory evidence](platform_report_validation.md#size-and-memory-qualification).

## Implemented compaction and deferred optimisations

Windows retains one RGBA8-filtered DXGI catalogue per output and distinct CCD
desktop and GDI `current_settings` observations. LP05 adds a four-byte timing
qualifier to the former 52-byte mode. A reported refresh, a rate derived from
timings, absent timings and unusable timings are distinct. The catalogue sets
applicable and expected fields. Only absent timing removes the mode's refresh
expectation. Readers check the masks against the recorded discovery profile.

Sort and deduplicate by the complete 56-byte value. Remap active and preferred
references to one-based ordinals in the resulting catalogue. Zero denotes no
active reference. Each catalogue retains its own references even when two
catalogues share the same values. Sharing requires identical complete lists,
filters, scope and field masks. Document text uses existing interning.

On 3 December 2026 the user confirmed that partial mode-list overlap factoring
and binary identity-payload interning remain deferred optional optimisations.
The first would require an additional membership representation; the sample's
790 retained mode values are all distinct. The producer currently appends identity
byte payloads separately; the sample contains only 96 identity bytes. Neither is
unfinished scope B work. Revisit only under a separately selected follow-up,
with measurements justifying the additional representation/validation complexity.

## Agreed consumer reads and refresh completion

Implemented; agreed 2 December 2026. `FacilityReadRequest` supplies request
ID, an existing route bound to the exact registration, and `status_only` or
`current_data` mode. Host replies without waking the worker. Status reads return
availability/revision/copied provider status. Successful data reads grant a consumer
acquisition and immutable descriptor with size/version, data kind, installation,
revision, status and complete byte view. The acquisition protects descriptor and
backing; later publications/status changes never mutate that read. Return
`not_ready` without current data, `unavailable` without provider and `stale` for a
retired route. Failed reads grant no acquisition; reply envelopes remain POD-sized.

Routed refresh requests use a generic snapshot-on-success flag; Host reserves the
terminal reply and potential consumer acquisition before dispatch. Platform alone
interprets the opcode and declines overlaps. Publication may reference the existing
routed operation. Host authenticates that binding, secures the recipient's acquired
candidate and commits current plus the retained exact-revision success result
together. Output pressure may delay delivery. Replies carry the acquisition and
descriptor; startup captures omit the completion reference. Publication success and
consumer delivery disposition are separate outcomes.

Later refreshes do not change earlier pending results. Failure grants no acquisition
and leaves prior current available by explicit read. Requester departure retires its
delivery/reservation while master refresh continues; the routed operation remains
until provider completion. Definite non-delivery and uncertain exposure use existing
safe retirement rules. Withdrawal closes new reads/requests but preserves earlier
acquisitions. Platform's public helper wraps the generic operations/status decoding.

## Agreed report and provider-status metadata

Implemented; agreed 2 December 2026. The report retains kind/version,
backend/query profile, visibility scope, installation/capture IDs, attempt/call
counts and provenance. Capture timestamps bound the native observation interval,
including retries; processing/validation/publication timings remain diagnostic.
Rename header `limits` to `native_limits`, keep native count/retry limits and remove
`owned_bytes`, `report_bytes` and `eligible_duration_ns`. Retain actual generic
`schema_limits`; reference memory figures stay in qualification documentation.
Optional deadlines remain operation metadata; Host identities stay in descriptors.

The 20 defined provider-status bytes are: completed capture ID (8), native error
(4), outcome (1), failure stage (1), reason (1), domain (1), flags (1, bit 0 is
update-in-progress) and zero reserved bytes (3). Framework helpers avoid C++ padding
and reuse failure enums. Outcomes are none/succeeded/failed/cancelled; zero ID means
no completion. Admission sets the progress flag and preserves prior outcome/details.
Publication atomically clears it, records success/ID and clears failure fields.
Failure/cancellation updates status and preserves current bytes. Pre-admission
rejection leaves completed history unchanged. Delivery failure does not change
publication success. IDs are scoped to installation; detailed diagnostics stay in
correlated logs. Withdrawal never waits to publish final status after closure.

Descriptors retain the agreed frozen installation/revision/status/byte-view metadata.
Apply version-1 coordinated layout/consumer/data updates during implementation.

The initial design pass identified no further choices; coordinator review subsequently
identified R1/R2 below, both now accepted by the user and resolved on re-review.
The implementation scopes and lifecycle checklist consolidate the cleared handoff.
Implementation acceptance remains separate. See the
[lifecycle and ownership checklist](#lifecycle-and-ownership-checklist).

## Implementation handoff and order, 2 December 2026

The user initially authorised consolidation and coordinator review. After R1/R2
acceptance and re-review clearance, the user explicitly authorised starting the
dedicated scope A implementation chat using Astra at Extra-High. Scope B, commits
and pushes remain separately authorised. Work in the shared main checkout.
Coordinate edits with other chats and preserve unrelated changes.
Use the current common execution/transport contracts, not obsolete pump facades.

Scope A chat: "Implement generic Host facilities",
`01a2370f-ee2d-74d3-97f0-defa9f0ce550`, created 2 December 2026 using
`gpt-6.2-astra` at `xhigh`. It works in the shared main checkout from
`d5b3bccabafbfd05d77f6e6092035d06be8e72c7` plus the six existing uncommitted
design/review records. This Platform design chat is its implementation-review
coordinator and owns those records; the implementing chat owns production, focused
usage/validation evidence and affected fixtures. No commit/push or scope B is
authorised. Deliver review-ready evidence before claiming independent acceptance.

Independent implementation review, 2 December 2026: no blocking or actionable
findings in the manifest-matched Scope A source/evidence. The user-requested
whole-implementation assessment produced three simplifications, now implemented and
independently cleared in the delta re-review. Scope A is ready for closeout; commit
permission and Scope B remain separate. See the
[Scope A review](platform_report_review.md#scope-a-independent-implementation-review-2-december-2026).

Closeout and scope B authorisation, 2 December 2026: the simplification and
readability re-reviews, including the final documentation correction, cleared
scope A for commit. It is now committed and pushed as
`d46d496bbcbc4d6fd175fd25fcfe10f2f60e8033`; the shared checkout matched
`origin/main` and was clean before this handoff record. The user authorised
"scope 2", meaning the agreed increment B below. Resume the existing "Platform
report implementer", `01a1ee5c-4046-7da3-bf87-14bc68702fdd`, using
`gpt-6.2-astra` at `xhigh`. Its new handoff supersedes the earlier checkpoint
instructions. This Platform design chat remains the implementation-review
coordinator and owns the high-level design/review records; the implementer owns
production, affected fixtures and focused usage/validation evidence. Scope B
does not authorise a commit or push. Input/HID migration and Rendering remain
outside this scope.

Scope B review closeout, 2 December 2026: the 48-path source manifest matches the
working implementation, including the new report fixture and removed legacy paths.
Independent review clears this increment for commit, subject to separate user
permission. The [review record](platform_report_review.md#scope-b-independent-implementation-review-2-december-2026)
records the evidence and qualification limits. No commit or push was performed.

Separate implementation scopes are:

| Increment | Deliverables | Boundary |
| --- | --- | --- |
| A: generic Host facilities | Framework registration/read/publication/status/withdrawal and acquired-descriptor contracts; exact worker-endpoint registration and readiness activation; routed snapshot-on-success result reservation; atomic current/result retention; immutable asset retention independent of producer handles; limits, pressure, cancellation and retirement; portable fixtures and usage/validation records. | Host understands contracts, routes, assets and lifetimes. No Platform report types, native queries, report validator callbacks, report bootstrap or Input/HID migration. |
| B: Platform integration | Startup-created report child; worker-owned declaration bootstrap, capture and schema client; agreed Windows filter/compact payload; Framework semantic validation; provider status/report metadata; consumer helper; lifecycle integration; removal of superseded report-specific Host orchestration and owning checkpoint messages; generated layout/data regeneration and qualification. | Platform owns report policy and native work. Generic Host services supply routing, schema processing and retention. No Vulkan/Rendering implementation, additional native backend, HDR/VRR or unrelated Host refactoring. |

Increment A mainly touches `framework/services`, relevant `framework/module` and
asset contracts, `host/runtime/services`, endpoint activation/retirement and Host
asset retention. Its fixtures must use authenticated public module/service
interfaces and prove non-Platform reuse. Existing schema services are prerequisites;
do not replace them or introduce an arbitrary module-callback executor.

Increment B mainly touches `framework/platform`, `platform/runtime/report_*`, the
Windows report adapter, Platform runtime startup/lifecycle, consumers and report
fixtures. Retire the superseded report branches in Host asset/dispatch/installation
code as part of the final migration. Route/contract changes must rebuild affected
consumers; the separate generic increment must not leave transitional compatibility
paths within its completed scope. Existing independent services remain supported;
do not use coordinator fallback for a withdrawn registered facility.

Apply the repository pre-release policy before each scope's completion validation:
final affected contract markers are version 1, obsolete support is removed, affected
consumers are rebuilt and maintained data/fixtures/generators are current. Historical
logs are evidence, not maintained runtime inputs. Earlier successful CI is a
checkpoint, not validation of either new increment. Do not add private Host test
instrumentation to replace removed hooks.

## Lifecycle and ownership checklist

The names below describe responsibilities rather than prescribing private classes.

| Phase | Required ownership/progress | Exit or interruption |
| --- | --- | --- |
| Startup | Pump asynchronously requests the required child. Worker creates its own execution/context, prepares retained declarations through schema services and registers its declared facility. | Creation, setup or registration failure prevents Platform readiness and unwinds through normal lifecycle. Process stop/completions even while startup is pending. |
| Activation/idle | Worker readiness precedes public activation. Generic activation starts initial capture. Host owns registration/current; worker parks without polling when idle. | No installed provider is unavailable; active provider without publication is not ready. Retired identities never bind to a successor. |
| Capture admission | Worker admits one master refresh and sets progress status while preserving completed history. Host protects the routed reply and optional result-acquisition reservation. | Overlaps are declined without queueing or changing completed history. Requester departure does not cancel accepted master work. |
| Discovery/authoring | Worker owns native session, staging and complete authored instances/data. Yield between calls/batches under supplied invocation budget; Host restriction alone does not pause it. | Sticky cancellation starts no more capture/publication work. Retire native resources on worker. Finite retries/counts and checked allocations remain operative. |
| Schema submission/wait | Worker keeps untransferred owning envelope on definite transport busy. After acceptance Host owns the tree and protects code/allocation contexts; worker retains correlation state and declarations. | Await terminal result. Remember cancellation until Accepted, then send schema cancellation. Never reuse transferred trees; retire a raced success normally. |
| Semantic validation | Acquired returned bytes back worker-local views and Framework contract validation. No second whole-report copy or native-staging dependence. | Record success against exact asset/acquisition/capture. Clear all views before release, and yield to dispatch before publication. Failure preserves old current. |
| Publication/completion | Host authenticates exact registration/revision/source and optional operation. Secure current and exact-recipient result retention together. Hold worker acquisition until outcome. | Output pressure retains result. Requester abandonment affects delivery only. Later current replacement cannot mutate an earlier result. A rejection leaves previous data/status intact. |
| Capture retirement | End reads, release worker acquisitions, dispose its source identities through normal asset services, and record success/failure/cancellation status as applicable. | Source-handle disposal cannot prevent subsequent current reads. Final status delivery is not a prerequisite to withdrawal cleanup. |
| Withdrawal/stop | Close public admission/availability using reserved registration state. Continue lifecycle, cancellation and result intake until schema/publication obligations and accesses settle. | Stop is not proof of quiescence. Keep native/storage/code/context dependencies live; Host performs affine destruction and serviced return/join before endpoint/module retirement. |
| After withdrawal | Host current retention is released; existing reader acquisitions protect immutable descriptors/backing independently. | New reads/routes fail appropriately. Reload creates fresh registration; old routes and late publications cannot retarget it. |

An entered native call or synchronous schema phase can finish before cancellation
takes effect. Record measured service delays, split excessive owned loops, and use
existing runtime fatal/shutdown handling for unresolved execution; do not invent
timeout-based freeing, detached cleanup, or a mandatory report deadline.

The [acceptance checklist](platform_report_validation.md#revised-pipeline-acceptance-checklist-2-december-2026)
is required evidence for the two scopes. Coordinator review of this design/handoff
belongs in the [review record](platform_report_review.md); implementation acceptance
must separately cite the changes and evidence actually inspected.

## Coordinator findings and accepted resolutions, 2 December 2026

**User agreement and coordinator re-review complete: R1/R2 resolved; no blocking
handoff findings.** The A-then-B order is cleared. See findings and re-review in the
[coordinator review](platform_report_review.md#revised-platform-design-and-implementation-handoff-review-2-december-2026).

### R1: declared dispatch mode

Agreed: explicit per-contract mode `coordinator` or `registered_facility`.
Host selects solely by that declaration. Current window/Input services explicitly
declare coordinator mode; the new report facility declares registered-facility mode.
Retain existing `OpenServiceRequest` and the module/contract/version public key.
No key implicitly switches modes and no absent facility falls back to coordinator.

Keep declared contracts available for authenticated startup registration while the
module binding is pinned, before worker/module readiness. This private declaration
availability does not make the facility public. A registered-facility open is
unavailable before initial registration/readiness and after withdrawal; activation
requires both readiness gates. Fresh registration gets a fresh exact identity;
previous routes remain stale/closed and cannot retarget it. Scope A updates all
affected declarations/consumers and explicit layout checks to the final version-1
contract, without a legacy/default-mode compatibility path or Input migration.

### R2: cancel the consumer wait, preserve admitted master work

Agreed: explicit `CancelServiceRequest` and requester departure both abandon
the consumer delivery for a Platform refresh. If observed by the worker before
master admission, do not begin that refresh. After master admission it continues;
provider withdrawal/stop, worker capture failure/cancellation or an optional deadline
still stop master work. Use existing `ServiceRequestCancelled` for both consumer
abandonment cases; Platform's operation contract supplies its meaning, so no new
cancellation-cause field or change to independent-service semantics is required.

For snapshot-on-success requests, the new facility-publication transaction must
accept a matching retained operation whose consumer is cancelled, publish current
independently and retire its provider obligation with abandoned completion
disposition. Do not reuse the existing resource-commit rejection of cancelled
operations as the publication gate; that separate service path is unchanged.

Host serialises cancellation against publication/result commitment. Cancellation
winning first gives one cancelled consumer outcome, with no acquired view, while
admitted master work may publish. Publication/result commitment winning first
preserves the one committed success, even if output is blocked; the consumer drains
and releases any result it no longer wants. Cancellation never revokes an exposed
asset acquisition. Requester exit still uses definite-nondelivery/possible-exposure
retirement. Keep the routed record until the provider obligation settles.

The acceptance checklist includes these agreed cases. Coordinator re-review has
cleared the design/handoff for scope A implementation authorisation. It does not
accept an implementation or grant commit/push permission. The subsequent user
instruction explicitly authorises the dedicated scope A implementation chat.

Implementation-chat recommendation: use a focused Host-facility chat for A. Reuse
the existing "Platform report implementer" chat
`01a1ee5c-4046-7da3-bf87-14bc68702fdd` for B after A acceptance, with a superseding
handoff identifying the accepted Host APIs and current checkout. Its old checkpoint
instructions do not govern the revised worker/generic-facility integration.

## Reading the registered report facility

Use the helpers in `framework/platform/report_messages.hpp` with the caller's
authenticated `modules::CCommunication`.

1. Submit `platform::reports::open(request_id)` to Host. Retain the route and the
   provider installation from the matching successful `OpenServiceResult`.
2. Submit `platform::reports::read(route, request_id, mode)`. With
   `status_only`, decode the observation with `decode_status`. With
   `current_data`, success returns an `SFacilityGrant`. Check the read result's
   layout, request and mode, then call `snapshot(grant, provider, status)` and use
   `grant.descriptor->bytes`. The grant already acquires the full block.
3. For a fresh capture, submit `platform::reports::refresh(route, request_id)`.
   It sets `k_snapshot_on_success`. Wait for the correlated terminal
   `ServiceReply` after routing. On success, `refresh_grant` extracts the exact
   publication acquired for this operation. A concurrent refresh can complete
   with service status `busy` and report result `update_in_progress`.
4. Release every granted acquisition through `AssetReleaseRequest` on the
   acquiring endpoint after its last descriptor or byte access. An exposed
   grant remains the caller's responsibility even when the original waiter
   no longer needs it. Open a fresh route after Platform reload.

`not_ready` on a data read means this installation has no published snapshot.
A failed refresh preserves previous bytes. The next read can return those bytes
with a newer completed capture ID and failure details in its frozen status.
The baked header identifies the observation that actually produced the bytes.
Status-only and current reads leave an idle worker parked.

## Historical November checkpoint

The following usage and format describe the superseded November checkpoint.
Its report messages, pump-side bake, Host import/validation and mandatory deadline
are no longer current. Use the registered-facility instructions above. Scope B
delivered the compact layout and worker/conditioning split previously listed here
as follow-up work; retained checkpoint evidence does not describe the current API.

Platform activation schedules one whole desktop discovery after the installation handshake. The Host records availability and update history. Executive, Platform and other authenticated modules use the same Framework messages. The Platform window and input services have independent lifetimes.

### Reading and updating

Include `framework/platform/report_messages.hpp`. Post an empty `platform::reports::PlatformReportRequest` or `PlatformReportUpdateRequest` to Host with a reply slot. Both return `PlatformReportResult`. A current read observes the existing snapshot. An update requests one capture. Overlapping updates receive `update_in_progress`. With no Platform installed, the result is `unavailable`. With an installed provider and no published snapshot, a current read returns `not_ready`.

On success, the acquisition and complete immutable byte view arrive together. For typed offline inspection, copy the complete aligned range into a local `CBakedDocumentBlock`, adopt it with `schema::CBakedDataBlock::adopt_local`, then bind `schema::CDataBlockView`. The inspector demonstrates that sequence. Quiesce all users of that range before releasing the token through `AssetReleaseRequest` on the same authenticated client. The schema report header's `capture_id` and `platform_instance` identify the observations. The byte address and all capture-local IDs are scoped to that snapshot. An unsuccessful update returns no acquisition. Read current to acquire the previous publication. Host can distribute a new current snapshot or unload the producer while readers retain their earlier bytes.

### Format and provenance

`framework/platform/report_types.inl` is the schema source. `MorphicSchemaFixture platform-layout <output.inl>` resolves it using the shared schema generator and emits the layout and ABI assertions. `framework/platform/report.hpp` declares the version-1 limits and exposes the collection descriptions. The typed `PlatformReportHeader` instance is named `report`. Positive ranges identify records within named collections. Present-empty and absent have distinct meanings. Use the collection/query associations when interpreting labels, tagged identity payloads, catalogue filters, known-field masks and refresh precision.

[The collection list](../../framework/platform/report_collections.def) binds each
candidate vector and Framework table by member name to a generated record,
collection name and ID policy. Its order controls traversal. The writer requires
the vector element and collection record to agree at compile time, then checks
the resolved stride before writing up to eight rows per batch. The validator
checks the declaration and inventory independently of the candidate. It indexes
nonzero fact IDs in batches of 64 and uses ranges alone for mode values and
identity bytes. An indexed record starts with its unsigned 32-bit ID.

When adding a collection, add its candidate vector and validation table, declare
the binding and check its ownership, coverage and limits in the validator.
Keep the expected inventory in the tests independent. Capture-local string IDs
and zero-count sentinels are interpreted before
[logical reference writing](../schema/text-and-spans.md).

The Windows provider observes the calling session with CCD, GDI and DXGI. Modes belong to individual query catalogues. Active paths connect a source to a display. An available inactive target can be visible without an active path. A documented denial or unsupported CCD inventory can publish its limitation and absent topology. An unsupported native backend reports capture failure. Discovery does not require a window or a rendering device.

A malformed initial virtual-aware CCD inventory can restart once with plain `QDC_ALL_PATHS`. The provider discards its derived topology, retains the original query as `failed/profile_fallback` with a `capture/invalid_data` field/value diagnostic, and marks coverage limited. The fresh inventory and final consistency query both use the base profile. Native-call limits and the original eligible-time deadline continue across the retry. A base-profile failure or malformed final consistency query fails the capture.

Read each known optional fact alongside its supporting query. Host checks the query kind, subject and successful outcome for present labels, GDI current fields, primary/attachment annotations and native identity evidence. A successful query may supply a subset of its fields. A failed or blocked query can explain an absent label, unknown annotation or empty known-field mask. DXGI output description and output-interface acquisition have separate outcomes so a mode-list failure can coexist with an observed output name.

### Transport and retirement

The Host reserves a backing slot, outcome capacity, the producer request slot and two control slots before dispatching the installation-specific `PlatformReportCaptureRequest`. For a public update it also retains the reply obligation, delivery record and acquisition slot. Platform advances capture on its ordinary outer pump. An eligible-time anchor carries the Host admission instant across the boundary. Platform transfers a complete `CBakedDocumentBlock` in `PlatformReportCaptured` or posts a fixed `PlatformReportCaptureFailed`. The owning offer uses `buffer_bytes()`, including the appended schema payloads. A busy offer keeps the same frozen owner until transport accepts it.

Host authenticates the installation and capture ID, copies the complete range to its aligned storage and checks its schema, references, query outcomes, relationships and effective limits. Publication changes current on the Host owner thread after the lifecycle/deadline recheck. The update reply acquires that same backing. Host releases incoming ownership and sends `PlatformReportCaptureReceipt`. Definite receipt publication to a live endpoint or a proved quiescent final drain retires Host capture bookkeeping. Platform retains its private capture until it consumes the matching receipt. Request, cancel, receipt and later requests share one FIFO; Host may queue cancel before Platform consumes the request. Only an authenticated outcome proves request consumption. Maintenance replays receipt before the next request, and uncertain receipt publication remains retained during fatal shutdown. A departing requester leaves capture with Host. An ambiguous public delivery holds the exposed backing through recipient quiescence and drain.

### Qualification

This historical checkpoint used two-format, 68-byte mode rows and synchronous
Platform bake. Scope B (`83e40985`) replaced it with the single-RGBA8 profile,
52-byte values, identical-complete-list sharing and generic Host schema composition/
baking on conditioning. Worker placement was qualified within the recorded native
coverage; the mandatory five-second deadline was removed by agreement, rather than
retained as an open acceptance gate. See the
[current implementation evidence](platform_report_validation.md#scope-b-implementation-evidence-2-december-2026)
and [current Rendering reference](rendering_vulkan.md).
