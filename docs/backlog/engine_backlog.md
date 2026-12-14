Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

File:   engine_backlog.md
Author: Ritchie Brannan
Drafting and editorial assistance: OpenAI Codex
Date:   12 Sep 2026

# Remaining engine backlog

Original consolidation, 13 October 2026; Host/endpoint status reconciled
7 December 2026. This consolidates unresolved scope from the interim
capture. The parser, image view, concrete asset services and Executive acceptance
are complete. The asynchronous module/disposal work is committed; the separate
rendering module completes Stage 1 through audit/baseline, triangle presentation
and verified compute/readback. The [development filesystem image](../../development/README.md) is
also complete and accepted, including the first-pass review corrections.
The [bundle system](../assets/bundle_specification.md) and its architectural
review corrections are complete through `8d57ef1`.
The [deferred design](consolidation_deferred_design.md) preserves useful future
ideas, not the superseded filesystem implementation proposal.
[Current scope](current_scope_backlog.md) sets priorities.
[Completed milestones](../project/completed_milestones.md) records delivered work.
The sections below are deferred scope, not an implementation schedule.

Platform/input status was reconciled on 10 November 2026 through `89ec227`.
HID/Input work is parked at the user's request pending target-platform setup and
a separately selected next step. Other sections retain their own checkpoint context.

## Host and endpoint follow-ons

The Host communication refactor is complete through `ca8770d` and `84506a7`, with
common pump/thread endpoints, requested service threads and explicit direct POD
connections between arbitrary participating endpoints. The subsequent
[preamble consolidation](../project/completed_milestones.md#module-execution-preamble-consolidation)
and scoped fixture follow-up are complete; see their
[qualification ledger](../modules/module_preamble_validation.md). Generic facilities,
Platform report integration and 1A.1 lifecycle/inventory/module observation are
[accepted and committed](../project/completed_milestones.md#rendering-audit-and-host-prerequisites).
The [Host and endpoint backlog](host_endpoint_follow_on.md) retains Input/HID migration,
broader endpoint topology, orphan asset-result cleanup, work placement and optional
capacity/authority/bulk extensions. The 1A.4 bounded backing-file/read-diagnostic
prerequisite is [accepted and committed](../assets/asynchronous_asset_services.md#loads-and-conditioning)
as `d64af496`; that completed Host work is retired from the open backlog. The completed
RenderPrep baseline integration is described with the graphics work below.

## Diagnostics and developer tooling

- The bundle follow-up debug-macro audit identified five production
  `assert/condition` submissions with no breakpoint or shutdown effects. The
  agreed `MV_ASSERT_REPORT` addition preserves those semantics in all builds;
  implementation and migration are tested and reviewed. Direct substrate tests remain
  valid uses of `submit_event()`. See
  [current scope](current_scope_backlog.md#bundle-review-and-closeout).
- Expand debug reporting, fatal capture and controlled shutdown as concrete
  consumers require. Preserve early startup/late shutdown, bounded dedicated
  MPMC communication and the allocation-at-creation discipline documented in
  [the debug substrate](../debug/debug_service_substrate.md). Thread identity
  and provisioning must support worst-case reporting demand.
- Add in-engine overlays and rendered diagnostic UI when a suitable application
  rendering path exists. Consider a main-executable popup for early/fatal
  reporting without the platform module. Existing debug payloads, severity
  and output infrastructure
  are a starting point, not work to recreate.
- Add named test/test-group selection, a complete-suite default, listing,
  clear invalid-selection diagnostics and aggregate failure exit status.
- Add dedicated policy-validator regression fixtures for clean, error, warning,
  suppression, stale-suppression and project-configuration cases. Revisit
  SuiteUTF coverage only after its intended policy boundary is defined.
- Extend policy checks for dependency direction, Host service access and
  ownership/module boundaries as those contracts settle. Consider preprocessing,
  syntax or binary/import inspection where lexical checks are insufficient;
  preserve narrow explicit suppressions and component-specific policy.
- The attribution policy is documented. Audit remaining source headers and
  contributor guidance for consistent human authority and AI-assistance terms
  as they are maintained; do not repeat the initial policy-writing task.

## Bootstrap, threading and portability

- Finish allocator bootstrap ordering before removing the fallback allocator:
  install Host allocation routing before registries, module loads and thread
  creation, then make fallback use a reportable invariant and controlled shutdown.
- CMake Linux builds and GCC/Clang CI now preserve Core as per-consumer shared
  source and use native `.so` module filenames. Extend platform coverage as
  consumers require; final deployment bindings remain separate work. See
  [Linux CI](../project/linux_ci.md) for the implemented build boundary.
- Module-owned thread requests, common per-endpoint service access and exact
  identities are implemented. Additional identity/TLS requirements should be
  justified by a concrete consumer; broader provider registration belongs to the
  [Host follow-ons](host_endpoint_follow_on.md).
- Resume formal Windows/Linux primitive and lifecycle smoke/stress tests when
  both platforms are practical: hardware count, mutexes, single/all wait-wake,
  semaphore, parking gate, native create/start/exit, repeated initialisation,
  failures and cross-platform comparison. Add sanitizer-backed validation there.

## Platform integration

The [Platform shell and first Windows window](../modules/platform_first_window.md)
are implemented through `f55d514`, using generic Host pumping, borrows,
notifications and bounded modal maintenance. Linux currently has the portable
shell with unsupported native creation, not a native window backend.

The input and communication foundation is complete: [direct POD connections](../modules/direct_pod_connections.md)
use Host-owned growable TQueue transports, and [opaque bulk connections](../modules/direct_bulk_connections.md)
add fixed-capacity aligned latest-state exchange under the same retirement lifecycle.
[Host timed waiting](../modules/host_timed_wait.md)
provides aggregate wake and an anchored 120 Hz cadence on Windows and the Linux
shell. [Input connections](../modules/input_connections.md),
[Host schema conditioning and incremental configuration installation](../modules/input_configuration_installation.md),
explicit work budgets and [portable mapping](../modules/input_mapping.md) are implemented.
[Windows desktop acquisition](../modules/desktop_input.md) and
[GameInput acquisition](../modules/controller_input.md) provide the current V4
input service, desktop input and up to four independent controller pipes.

The [real Host/consumer pass](../modules/input_host_integration.md), committed in
`89ec227`, covers normal lifecycle, independently scheduled consumers, pressure,
recovery, retirement and software-path latency measurement. Windows x64 physical
acceptance includes desktop input and two Xbox controllers plus a PS5 over USB.
Linux coverage remains portable/synthetic; it does not qualify native acquisition.
Win32 limits, hardware qualifications and timing methodology remain in the linked
acceptance records.

HID/Input is parked. Remaining native coverage includes Linux/SteamOS, Android and
macOS and depends on additional setup and separately reviewed backend decisions.
Wireless, dead-key/AltGr text and mixed-DPI qualification remain untested; IME,
relative mouse mode and advanced controller features remain deferred. A real
Executive/game consumer's update/consumption policy is future application work,
not an unfinished transport mechanism. Its first integration is the milestone for
the [deferred observation cleanup review](../modules/input_host_integration.md#deferred-observation-cleanup);
retain current acceptance coverage until then.

Stage 1 supports a single presentation surface. Window modes and shortcuts,
multiple windows, output selection, dialogs and further surface support remain
separate work. Multiple simultaneously live windows for rendering across
multiple monitors are a confirmed future requirement. See the
[follow-up context](../project/future_work_notes.md#multiple-windows-across-monitors).
A broader threaded routed-service provider adapter is not selected. Native thread
primitives remain below these modules; Host now provisions module-requested threads
and common endpoints. Additional TLS/provider requirements remain separate.
Host ownership and worker authority are documented in the
[asset](../assets/asynchronous_asset_services.md) and
[module](../modules/asynchronous_module_lifecycle.md) references.

## Data-model follow-ons

The linter/live/baked/writer/parser implementation, both refactoring stages,
caller policy and shared-report/byte-view API consolidation are complete.
Fixed-layout baked value editing is implemented, including canonical integer
width updates. Subtree copying and promotion share value construction and
metadata handling while retaining their separate traversal policies. The
schema/data-model header guidance and style audit are also complete.
Later source, shader, localisation and tooling ingestion should reuse the
[documented boundary](../data_model/README.md).

Still deferred: live packing with slot-link remapping, live cursors/revisions,
object-name lookup acceleration including O(1) baked lookup, and additional
general naming/value-conversion APIs only when consumers demonstrate a need.
The completed schema-role entry indexes and resolved physical-member index
do not implement these general document lookup or cursor facilities.
Qualify numeric conversion on additional supported standard-library toolchains
using the existing boundary and round-trip corpus.

The [schema system](../schema/README.md) includes resolution, generation,
live/baked roles, persistence, binary-authoritative reconciliation, exact-type
remapping and explicit unused-storage clearing. Schema-independent blocks,
atomic attachment and checked/trusted switching are complete. Type-schema merging,
prepared instance/bulk merging, original-schema preparation and types-required
composition are user-reviewed and committed through `aa90b9a`. The separate
buffer cap/reserve correction is complete in `78fcfaf`. The later
[container changes](rendering_consolidation.md#memory-and-object-lifetime)
lowered the automatic vector minimum while preserving queue capacities.
The [delivery record](../project/completed_milestones.md#schema-delivery-status)
contains milestones and validation, with completed plans retired.

Remaining discussions cover conversion and related representations, wider
use of typed serialisation, selectable generation, convenience orchestration
and source ingestion. Remaining costs include arbitrary-order string insertion, record-tail
staging per edit and capped growth beyond reserved capacity. Scope and constraints
are in the [schema follow-on notes](schema_follow_on.md).
Configuration, localisation, state capture/reconstruction and graphics metadata
remain potential consumers, to be selected as separate work.

## Image and graphics work

The [current Rendering/Vulkan implementation](../modules/rendering_vulkan.md)
completes Stage 1: audit and persisted-baseline comparison, device/surface setup,
fixed pipelines, presented triangle and verified compute/readback, with explicit
qualification limits. The [roadmap](shader_system_stages.md) keeps the remaining
resource/structure binding, component/catalogue, PSO library, semantic/provider
and application-integration work distinct. All six parts of the
[Rendering consolidation](rendering_consolidation.md#completed-work) are
complete. The [RenderPrep follow-up](rendering_consolidation.md#renderprep-qualification-follow-up)
separated test scenarios from peer service in `e4cf377f`.
The two workers share a stable Vulkan context.
Operational changes use coordinated reconfiguration. Report adoption leaves
valid resources in place.

The [combined shader-system design](../modules/shader_reflection_design.md)
retains broader proposals. Its [scope inventory](../modules/shader_reflection_design.md#scope-inventory-and-remaining-specification-work)
and [ownership glossary](../modules/shader_reflection_design.md#ownership-and-lifecycle-glossary)
are design context, not evidence that the general library/provider system exists.

- Expand TGA validation across representative decode/encode, orientation,
  grayscale, 24/32-bit and RLE cases. The existing asynchronous TGA flow is a
  baseline; broader format coverage remains open. Prefer manual validation
  initially unless defects or tooling justify an automated suite.
- Extend [shader conditioning](../modules/shader_compilation_design.md) from the
  implemented six-stage compile-only and individual compile/reflect paths to
  production combined groups and component-library assembly. Rendering owns
  intermediate reports/results; Host retains only explicit generic exports.
  Generic schema composition/version-1 persistence exist; review the draft catalogue,
  logical APIs and multi-source payload packing/locator relocation. Follow the
  combined specification for component identities, contextual asset resolution,
  explicit type sharing and retained diagnostics. Existing defaults, limits and
  support-include macros remain applicable; platform qualification remains separate
  from the draft binding/layout design.
- Review the pipeline-conditioning draft: explicit reusable-component composition, vertex/
  stage validation, supported connection optimisation and PSO introspection. Use
  explicit semantic contracts/mappings, registered providers and user configuration
  to eliminate binding boilerplate. Provider preparation/lifecycle and generic
  Host observation/bulk support are distinct design areas, not automatic assembly
  prerequisites. Opaque Host bulk distribution is implemented; schema-aware and
  independent-acquisition extensions plus observation services remain future work.
  Runtime rendering must accept offline and on-demand conditioned data. General
  CPU readback remains deferred beyond the fixed compute workload. Stream output
  is not planned, with compute preferred for future GPU data generation.
- Persist compiled PSOs as [library files](../modules/shader_reflection_design.md#compiled-pso-library-persistence)
  with compilation-environment metadata, including hardware and driver identity.
  Validate against the loading system and regenerate incompatible/unusable libraries;
  the review draft selects embedded dependency snapshots and a shared Vulkan cache
  alongside portable recipes. This is specification, not delivered persistence.
- Shader variants use explicit compile-time named targets, defines and settings,
  without automatic permutation expansion. Specialization constants reject in
  reflection/conditioning; support is **not planned**, is not an assembly blocker
  or scheduled PSO feature, and leaves compile-only behaviour unchanged. Reconsider
  only through a separate decision justified by a concrete use case, covering
  metadata, selection, validation and shape/execution dependencies.
- Keep image conversion, compression/decompression and graphics asset
  conditioning separable from pipeline conditioning, for runtime and offline use.
- Build a swappable renderer/RHI with Vulkan as the primary first implementation.
  DirectX and other APIs are deferred. Host provisions module-requested threads.
  Stage 1 uses RenderPrep and Rendering for the fixed Vulkan workloads. Any
  additional RHI thread belongs to the future renderer design.

## Maths and geometry

Provide vector maths, rectangles, boxes, bounds/regions, circumspheres,
inspheres, frusta, standard transforms and joints. Add vector/ray intersection
with boxes, spheres, planes, triangles, quads and related primitives; useful
results include distance/parameter, point, normal and reflection. Penetration
queries may return depth and shortest-resolution direction/distance.

These are standalone geometry tools for physics, rendering, game logic and
editors. Physics adds simulation policy, constraints, broad/narrow phase and
gameplay integration rather than owning the primitive geometry library.

## Fonts, annotation and localisation

- Build the vector-glyph/Unicode mapping and shared user-facing text path for
  game, editor, debugging and prototyping. This is distinct from text ingestion.
- Extend the completed [image view](../image/image_view.md) only as consumers
  require. Clipped lines, filled/unfilled rectangles, transformed rectangle
  copies, fills and channel write masks already exist. Non-antialiased vector
  text, transparency blending and further blending operations remain deferred.
- Build JSON-backed localisation with offline conditioning, including external
  spreadsheet inputs where useful.
- Retain a small, rendering-independent Katakana UTF-8 conditioning facility
  as a specialised future consumer, separate from localisation itself.

## Resource and execution design

- [Filesystem limitations](filesystem_asset_mapping.md): deployment/platform
  bindings, UGC integration, explicit asset replacement/variants and additional
  consumer needs. Directory discovery, logical resolution, queued refresh,
  write updates, basic caching and read-only bundle roots already exist.
- [Deferred design](consolidation_deferred_design.md): general reference counting/cache
  eviction, document navigation, save-game integration using existing baked value
  editing, bundled outputs, module accounting periods, overlays, trust and later
  image transforms.

The [module batch runners](../modules/batch_runners.md) provide the selected
coarse-work execution path. General dependency orchestration, cancellation and
operation tracking remain questions for concrete consumers, as noted in
[deferred design](consolidation_deferred_design.md).

The backlog documents preserve design context and alternatives, not selected work.

### Host responsiveness and workload placement

Discussed 18 November 2026; deferred Host work, separate from the schema follow-ups
and not a prerequisite for them. Capture timing and backlog evidence to identify
specific work that may benefit from offloading. No implementation or automatic
work migration is selected by this entry.

The Host supplies asynchronous services without a general response-time guarantee.
The existing 2 ms module-pump allowance is a cooperative fairness target for the
Host thread, not a universal schema deadline or a conditioning-worker budget.
Occasional longer operations are acceptable, especially during startup,
user-requested actions and significant system events. Preserve progress of native
message processing and the wider engine, avoid spurious failures and soft-locks,
and prevent accumulated work from causing sustained poor responsiveness.

Start with timing at concrete operation/phase boundaries and capture:

- Host time occupied by each work category over a rolling observation window;
  average duration per request alone does not account for request frequency.
- Pending work and oldest-request age, including whether the backlog grows or
  drains between observation windows.
- Longest uninterrupted execution, so averages do not hide individual stalls.

Identify startup and significant-event periods separately from ordinary operation.
An expected temporary spike should not trigger an offloading decision by itself;
check that the backlog subsequently drains and normal pumping resumes. Consider
an advisory threshold for sustained occupancy/backlog pressure across multiple
windows. Select window lengths, thresholds and attribution from representative
usage; no numerical values are agreed yet. Crossing a threshold must not itself
fail a valid operation, introduce a timeout or imply cancellation/quiescence.

Before offloading, consider coalescing equivalent requests where semantics permit,
preventing redundant overlapping work and returning to pumping between expensive
phases. Use the evidence to review placement of the particular costly phase, with
its ownership and execution-context requirements preserved. Keep scheduling out
of the schema value/storage contract. Instrumentation should remain lightweight;
this entry does not select a general scheduling or telemetry framework.

The [Host pump contract](../modules/host_pump_foundation.md) and
[schema timing observations](../schema/consolidation-validation.md#resource-and-timing-observations)
provide context. Future validation should distinguish isolated long operations,
frequent short operations, temporary event bursts and sustained growing backlogs,
including recovery without spurious failures or loss of pumping progress.

## Higher-level consumers

Game/application, editor and physics remain placeholders. They consume the
platform, input, maths, rendering, text, threading, configuration, localisation
and Host asset services. Editors additionally need graphics/asset conditioning,
annotation and filesystem authority. Decompose these systems when their
infrastructure and first concrete workloads are ready.
