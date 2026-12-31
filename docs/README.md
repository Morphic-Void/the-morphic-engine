# Documentation

System references describe implemented behaviour. Design documents preserve
future direction and alternatives without implying that implementation exists
or that work has been authorised.

## Implemented systems

Foundation's reusable mechanisms live in `foundation/`: abstract identity,
containers, memory, diagnostics, generic transports, documents, schemas, bundle
formats and native platform facilities. `framework/` contains the configured
catalogues, shared messages and common module/worker participation code. Host
owns native module/thread instances, repositories, mounts and scheduling.
The [build layout](project/building_and_testing.md#visual-studio-layout) and
[include policy](project/policy_validator.md#central-policy) preserve those
boundaries and each binary's separate runtime state.

The 11 November separation and approved rename reconcile all 272 original Core
inventory rows: retained mechanisms now use `foundation/` and `MorphicFoundation`,
participation contracts use `framework/`, and operational owners use `host/`.
The original [reconfiguration plan](backlog/core_foundation_reconfiguration.md)
retains its source paths as a historical inventory. ABI/export names and catalogue
ordering are unchanged by this source-layout reconfiguration.

- [Memory and attribution](memory/memory_subsystem.md), with individual
  [container references](containers/ByteBuffers.md) alongside it.
- [Container memory contexts](containers/memory_contexts.md): explicit construction,
  context retention through growth/reuse and shallow ownership transfer.
- [Message construction and ownership](system/erased_owner.md#message-construction-and-inspection),
  with the [messaging completion record](project/completed_milestones.md#message-and-ownership-consolidation).
- [Document model](data_model/README.md): semantic model, text grammar,
  parsing/reporting and baked storage format.
- [Schema system](schema/README.md): live/baked types and data roles, resolution,
  schema-independent persistence blocks, checked rebinding, generated declarations,
  explicit editing, remapping, unused-storage clearing, aggregate merging/composition
  and checked text/span reading, copy/export and private edit transactions.
- [Image view](image/image_view.md): drawing, copying, access and TGA metadata.
- [Asynchronous asset services](assets/asynchronous_asset_services.md): requests,
  ownership, conditioning, results, diagnostics and disposal.
- [Bundle specification](assets/bundle_specification.md): directory format,
  virtual bindings, asset references and disposal.
- [Development filesystem image](../development/README.md): logical roots,
  hierarchical inventory, DLL redirection, queued refresh and cache associations.
- [Host bootstrap configuration](project/bootstrap_configuration.md): the
  bounded startup file and checked-in flow-test presets.
- [Asynchronous module lifecycle](modules/asynchronous_module_lifecycle.md):
  Executive bootstrap, service startup, replacement, shutdown and lifecycle tests.
- [Host module execution foundation](modules/host_pump_foundation.md): Host-owned
  pumped/serviced preambles, authenticated facade, private lifecycle channels,
  fixed POD rings, service routing and safe retirement.
- [Module preamble design](modules/module_preamble_design.md),
  [implementation decisions](modules/module_preamble_proposal.md) and
  [qualification ledger](modules/module_preamble_validation.md): completed
  consolidation and the 24 November fixture correction, with explicit validation
  limits and physical observations. See the
  [completion record](project/completed_milestones.md#module-execution-preamble-consolidation).
- [Common endpoint first pass](modules/common_endpoint_first_pass.md): completed
  scope record for `ca8770d`; current APIs are in the Host foundation.
- [Borrowed services](modules/service_borrow_lifetimes.md) and
  [notifications](modules/service_notifications.md): publication, cancellation,
  exact-instance lifetime protection and two-sided retirement.
- [Host restriction and bounded maintenance](modules/host_restriction_maintenance.md):
  eligible budgets, modal bookkeeping and independent shutdown signalling.
- [Host cadence and timed waiting](modules/host_timed_wait.md): aggregated wake,
  anchored 120 Hz opportunities, Windows queue readiness and Linux descriptor waiting.
- [Platform shell and first Windows window](modules/platform_first_window.md):
  on-demand module, explicit window uses, durable state, close policy and native
  acceptance evidence.
- [Linux parity working list](backlog/linux_parity.md) tracks native coverage and
  outstanding work. The [Linux Host wait and X11 window design](modules/linux_host_wait_and_x11_window.md)
  records LP03 waiting and [LP04 native window qualification](modules/linux_host_wait_and_x11_window.md#native-qualification--17-december-2026).
- [Host-owned Platform report](modules/platform_report.md) covers current reads, whole-report updates, historical acquisition lifetime and native qualification.
- [Linux X11 display reporting](modules/linux_x11_display_reporting.md) records
  RandR capture, verified hardware identity and Vulkan correlation. The
  [qualification record](modules/platform_report_validation.md#lp05-integrated-qualification--18-december-2026)
  covers native reads, recovery, replay and remaining hardware limits.
- [Portable input connections](modules/input_connections.md): typed streams,
  readiness, ordered recovery, reader helpers and synthetic validation.
- [Input configuration installation](modules/input_configuration_installation.md):
  Host schema conditioning, incremental validation, owned installations and retirement.
- [Portable input mapper](modules/input_mapping.md): implemented evaluation, rearming,
  cancellation, bounded work and connection integration.
- [Desktop input acquisition](modules/desktop_input.md): bounded ingestion, Windows
  keyboard/text/mouse acquisition, native cutover, pointer packets and capture.
- [Linux X11 desktop input](modules/linux_x11_desktop_input.md) records the LP06
  decisions, native implementation and production Host evidence.
- [Controller acquisition](modules/controller_input.md): device catalogue, exclusive
  assignment, four independent pipes, source clocks and Windows GameInput acceptance.
- [Linux controller input](modules/linux_controller_input.md) records the LP07
  evdev implementation, first-press tradeoff, Host checks and
  [witnessed USB results and limits](modules/linux_controller_input.md#witnessed-usb-observations).
- [Audio implementation and validation](modules/audio_module_validation.md), with
  the completed [tone-service design](modules/audio_module_design.md): on-demand
  tone acceptance, callback/shutdown ownership and the
  [native Linux HDMI listening result](modules/audio_module_validation.md#native-linux-hdmi-listening-test).
- [Rendering/Vulkan implementation](modules/rendering_vulkan.md): current workers,
  audit/baseline, devices and surfaces, fixed pipelines, triangle presentation,
  compute/readback, source map and qualification limits.
- [Linux X11 Vulkan surfaces](modules/linux_x11_vulkan_surfaces.md) records
  the LP08 investigation, agreed decisions, [implementation](modules/linux_x11_vulkan_surfaces.md#implementation-and-validation)
  and [integrated qualification](modules/linux_x11_vulkan_surfaces.md#integrated-qualification).
- [Linux X11 Vulkan rendering](modules/linux_x11_vulkan_rendering.md) tracks
  the LP09 design discussion, hardware compute and triangle qualification,
  recovery and the evidence needed for safe retirement.
- [Module batch runners](modules/batch_runners.md): Host-owned execution of
  coarse module work, return channels and requester lifetime rules.
- [Direct POD connections](modules/direct_pod_connections.md): explicit pump/thread
  endpoint pairs, authenticated common receiving and two-sided retirement.
- [Direct POD endpoint increment](modules/direct_endpoint_increment.md): implemented
  scope and validation for endpoint pairs, common receiving and safe quiescence.
- [Opaque bulk connections](modules/direct_bulk_connections.md): Host-owned aligned
  fixed-capacity latest-state buffers sharing the direct-connection lifecycle;
  acquired views remain bounded by endpoint quiescence.
- [Module binding ABI](system/module_bootstrap.md), [type identity](system/type_identity.md)
  and [erased ownership](system/erased_owner.md).
- [Debug interface](debug/debug_system_interface.md) and
  [debug service substrate](debug/debug_service_substrate.md).
- Thread transports: [owning](threading/transports/TOwningTransport.md),
  [queue](threading/transports/TQueueTransport.md),
  [ring](threading/transports/TRingTransport.md) and
  [MPMC](threading/transports/TMpmcTransport.md).
- [Policy validator](project/policy_validator.md).
- [Allocators](allocators/README.md), including the [packed buddy index](allocators/buddy_index.md).
- [Hybrid allocator](allocators/THybridAllocator.md): lazy buddy/tracked ownership,
  explicit size/alignment routing and collective cleanup.
- [SPIRV-Reflect memory findings](allocators/reflection_memory_findings.md):
  request sizes, memory use and allocator configuration trade-offs.
- [Standalone buddy allocator](allocators/TBuddyAllocator.md):
  32-bit and 64-bit packed managers, checked individual frees, bulk reset and
  explicit-context ownership.
- [Buddy allocator chaining](allocators/TBuddyAllocatorChain.md):
  `TVector` ownership, transactional growth, pointer routing and retained-manager
  reuse with deep memory accounting.
- [Tracked allocator](allocators/CTrackedAllocator.md): independent memory tokens
  indexed by address in `TOrderedSlots`, exact-key frees and collective cleanup.

## Direction and future design

- [AI module design](modules/ai_module_design.md) covers shared engine operations,
  autonomous action, plug-ins and delegation to a particular AI as a human proxy.
- [Common endpoints and module lifecycle](modules/common_endpoint_lifecycle_design.md):
  broader design with implemented common/direct endpoints distinguished from
  deferred contracts. The [Host and endpoint backlog](backlog/host_endpoint_follow_on.md)
  consolidates remaining registration, availability/topology, asset-abandonment,
  work placement and capacity tuning beyond the completed preamble consolidation.
- [Current scope](backlog/current_scope_backlog.md) and
  [engine backlog](backlog/engine_backlog.md).
- [Deferred resource and lifecycle design](backlog/consolidation_deferred_design.md)
  and [filesystem limitations and future considerations](backlog/filesystem_asset_mapping.md).
- [Schema source-ingestion survey](schema/header-survey.md).
- [Platform module and host-pumped lifecycle](modules/platform_host_pumped_design.md):
  historical decisions and current references for delivered foundation/window,
  input, configuration, mapping and direct messaging; modes and later native
  backends/extensions remain separate work.
- [Shader compilation direction](modules/shader_compilation_design.md): DXC
  integration findings, source bundles, renderer-owned reports, publication,
  agreed defaults and configurable limits, the current compile/reflection boundary,
  deferred pipeline work and the decision not to plan stream output.
- [Shader-system roadmap](backlog/shader_system_stages.md): Stage 1 is complete;
  explicit resource/structure binding, libraries, semantic/provider facilities
  and application-data integration remain separate future work.
- [Combined shader-system reference](modules/shader_reflection_design.md): overall
  intent, implemented checkpoints, agreed policies and earlier draft proposals for
  reflection, libraries, semantic/provider binding and generic Host support. Focused
  stages establish implementation-ready contracts; detailed transform profiles remain
  deliberately deferred.
- [Schema follow-on work](backlog/schema_follow_on.md): conversion, related
  representations, typed serialisation, selectable generation, ingestion and
  optional orchestration beyond the completed aggregation APIs.
- [Future work notes](project/future_work_notes.md).

## Rationale and project record

- [Designing for simplification](architecture/design-for-simplification.md)
  uses lessons from Rendering to distinguish coordination from contention,
  prevent invalid transitions and decide which checks belong at each boundary.
- [Rendering consolidation](backlog/rendering_consolidation.md#completed-work)
  records all six completed areas, from Stage 1 simplification and shared report
  support through library loading, memory ownership, source layout and C++ style.
  The [RenderPrep follow-up](backlog/rendering_consolidation.md#renderprep-qualification-follow-up)
  separated Vulkan qualification scenarios from peer service.
  The [milestone record](project/completed_milestones.md#rendering-and-report-consolidation)
  links outcomes to validation checkpoints.
- [Platform and Vulkan report schemas](backlog/rendering_schema_consolidation.md#independent-rendering-review)
  records the independent review through set 7, including snapshot composition,
  shared record construction and the remaining scheduling tradeoffs.
- [Architectural principles](architecture/architectural-principles.md),
  [codebase model](architecture/codebase-model.md) and
  [engineering principles](architecture/engineering-principles.md).
- [Why Morphic Engine](architecture/why_morphic_engine.md): the project's
  position as a foundation for bespoke game technology and its relationship to
  *Locality*.
- [Data-model rationale](data_model/data_model_design_notes.md).
- [Building and testing](project/building_and_testing.md),
  [completed milestones](project/completed_milestones.md) and
  [attribution policy](project/attribution_policy.md).

Completed work is indexed in the milestone record. Retained design and checkpoint
documents are labelled as decisions or historical evidence, not outstanding tasks.
Current contracts live in the subsystem references; deferred ideas remain in the
backlog and do not authorise implementation.
