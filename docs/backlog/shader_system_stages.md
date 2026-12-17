Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

File:   shader_system_stages.md
Author: Ritchie Brannan
Drafting and editorial assistance: OpenAI Codex
Date:   16 Nov 26

# Shader system roadmap

## Current implementation

Stage 1 initial implementation is complete through deterministic compute/readback
in `5c78a692` (10 December 2026). It includes the Host/Platform prerequisites,
Rendering workers, live capability audit, persisted-baseline comparison, device
and surface setup, fixed graphics/compute pipelines, presented triangle and
verified compute output. The [current implementation reference](../modules/rendering_vulkan.md)
describes ownership, behaviour, source entry points and qualification limits.

The [Rendering consolidation](rendering_consolidation.md#completed-work)
closed on 14 December 2026 at `c89e6a6e`. It retained RenderPrep and Rendering,
stabilised the device during operation and separated baseline adoption from
changes to running work. The [RenderPrep follow-up](rendering_consolidation.md#renderprep-qualification-follow-up)
isolated explicit qualification scenarios in `e4cf377f`. The roadmap below
remains separate future work.

## Remaining work areas

The [living Rendering design](../modules/rendering_design.md) records the
shared contract, the roles of Rendering and the Executive, and proposals
for exercising explicit binding alongside pipeline preparation.

Numbers identify a proposed progression, not a mandatory dependency chain. Refine
one concrete consumer/increment at a time; avoid designing unused architecture.

| Area | Initial direction | Boundary still to resolve |
| --- | --- | --- |
| 2. Explicit resource and structure binding | Caller-selected resources/data with a small, precise physical compatibility model. | General structure correspondence, supported packing/conversion and user configuration. The fixed compute buffer does not settle these choices. |
| 3. Component catalogues and libraries | Identify, retain and reuse compiled components and reflection results. | Authoring, packing, identity and explicit shared-type consolidation. Catalogue work need not wait for a general native PSO library. |
| 4. PSO library persistence | Save/load compiled PSO libraries through Host file services; check their compilation environment and regenerate as required. | Library recipes, components and cache/package policy. This is distinct from the implemented discovery-audit baseline. |
| 5. Semantic contracts and mappings | Explicit contracts and mappings over established physical interfaces. | Vocabulary, equivalence, coverage and conflict rules through worked uses. Physical validation alone is not semantic validation; inactivity-proof capabilities remain empty until qualified. |
| 6. Rendering-local providers | Register singular/selectable supplies locally and resolve concrete bindings. | Composition, shared preparation, coherence and freshness where needed. No general cross-module provider protocol is selected. |
| 7. Executive application/data and shared lifetime integration | Connect a demonstrated external application/data need using existing facilities. | Schema acknowledgements, independent bulk acquisitions and observation support where actual lifetimes require them. Host/Framework mechanisms remain generic. |

## Design distinctions to preserve

Physical type consolidation, data-to-shader correspondence and semantic selection
are different operations. Explicit annotations, registered conventions and user
configuration can remove repetitive binding work without guessing that an arbitrary
matrix represents a transform. Users still choose materials, resources and items.
Detailed transform/interpolation conventions and the user's further structure-binding
ideas remain open; no general numerical-proof framework is selected.

Physical validation, semantic coverage, provider satisfaction and device execution
are separate claims. An explained requirement awaiting a provider may be valid
but not ready to bind; unexplained relationships or conflicts must not silently
pass semantic validation. A source reflection annotation is not proof of a native
feature, and native creation is not proof of execution or verified output.

Initially keep domain work within Rendering and reuse existing Host assets/files,
schema, batch and lifecycle services. Introduce broader observation, bulk or
scheduling mechanisms only for concrete needs. Existing module inventory and safe
replacement do not imply completed Executive application-data integration.

The [shader-system design](../modules/shader_reflection_design.md) retains the
broader intent and draft proposals; the [compiler reference](../modules/shader_compilation_design.md)
describes the implemented conditioning boundary. Those proposals require refinement
against current code when selected. They do not authorize future implementation.
