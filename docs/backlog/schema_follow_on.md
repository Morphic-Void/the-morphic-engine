Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

File:   schema_follow_on.md
Author: Ritchie Brannan
Drafting and editorial assistance: OpenAI Codex
Date:   20 Oct 2026

# Schema follow-on work

These notes preserve future direction separately from the implemented
[specification](../schema/specification.md) and [runtime API](../schema/runtime-api.md).
They are discussion inputs, not an implementation plan or authority to begin work.
Further work requires explicit selection of design, scope and sequencing.
Earlier proposals must be reassessed against current code and the user's more
recent direction.

Selection and priority will follow the progression and concrete needs of other
systems. The suggestions below are possible responses to those needs, not a
standalone schema completion programme.

Persistence, common blocks, type/declaration extensions, aggregate composition and
merging, binary-backed runtime editing and shared construction are complete.
The [delivery record](../project/completed_milestones.md#schema-delivery-status)
owns history and verification; the [persistence and aggregation contract](../schema/persistence-and-aggregation.md)
owns implemented behaviour. This backlog does not repeat those completed plans.

## Operation ownership follow-on

The completed consolidation retains operation-owned allocation contexts and
ambient metering. A separate allocator-lifetime abstraction, or explicit operation
parameters throughout shared helpers, remains unselected future work. Neither is
required to use the current ownership contract; any proposal must preserve shared
budgets, allocator lifetimes and the direct reference-free paths.

## Direction discussed on 4 October 2026

### Typed serialisation

The caller supplies a C++ object by reference and an instance name. A simple
trait can supply the schema type name as a string; portable automatic extraction
is not required. Writing should update the named instance or extend the document
with a new instance. The intended interface also reads values back into C++ objects.
The caller and other systems are responsible for matching the C++ representation
to the schema: this facility is not to inspect members or validate layout equality.
Exact signatures, name scope, failure behaviour and specialisation interaction
remain for design. Generation and ingestion may supply traits later, but are not
prerequisites for the simple interface.

### Related C++ and shader representations

The user wants to mark a relationship between structures representing the same
logical data with different layouts or primitive types. Their example relates
`C_Sample { CVec3 position; CQuat orientation; }` to
`Shader_Sample { float3 position; half4 orientation; }`:

| C++ side | Shader-facing side | Correspondence to design |
| --- | --- | --- |
| `CVec3`: float `x, y, z` | `float3`: float `x, y, z, unused` | Three coordinates and additional destination storage. |
| `CQuat`: float `i, j, k, r` | `half4`: `fp16data_t x, y, z, w` | Four components requiring float-to-fp16 conversion. |

These are the user's illustrative structures, not a claim about a shader ABI.
Union or alias syntax was suggested, but the mechanism is unsettled. Positional
versus explicit member correspondence, nested relationships, extra fields,
conversion direction and target layout rules need discussion. No shared-storage
union or binary-compatible alias contract has been selected.

### Float-to-fp16 conversion

Consider schema-assisted remapping/conversion alongside external utilities.
Existing routes are explicit `fp16data_t` conversion into application buffers,
construction from numeric document values under an `f16` schema, and capture of
already converted buffers. Assess strided fields and arrays, rounding and
exceptional values, and whether the representation relationship should select
conversion. This does not change `CDataRemapPlan`'s current exact-type,
binary-copy-only contract or select a new conversion API.

### Selectable declaration generation

The user wants more customisable structure output, likely selecting definitions
one at a time and appending declarations to a string buffer for later export or
use as an include in shader compilation. C++, HLSL and GLSL output, dependency
selection/order, duplicate handling and the boundary between generation options
and representation metadata remain to be designed. Existing generation emits a
complete C++17 buffer; the more selective interface is not implemented.

## Optional extensions to completed aggregation and persistence

The separate preparation, merge, composition and binary-construction APIs are
implemented. A combined convenience operation could stage several of them as one
transaction, but no interface is selected. Such a design must settle diagnostic
locations when intermediate prepared documents are private, the lifetime of
original schemas, and whether later construction failure discards the whole
operation. Standalone calls need no persistent provenance map.

Live baking already copies records directly into final payload storage.
Description materialisation still uses temporary payload storage; direct final
storage there is an optional optimisation. Selected type-definition subsets may
also help some consumers, but require a concrete need and dependency/ordering
policy. Persisted document size, resolved metadata and lookup costs are distinct.

Compatibility signatures, persisted resolved lookups, automatic bundle
persistence and bundle-entry writes were excluded from the delivered scope.
They are not outstanding completion requirements or authorised follow-up tasks.
Bundles already package separate files for combined loading; composition does
not impose a mandatory combined schema/data persistence unit.

### Shared-container growth during document construction

The separately requested buffer investigation is complete in `78fcfaf`: the
temporary 4 KiB cap is restored to 64 KiB, and reserve avoids growth when capacity
already satisfies the request and 4 KiB floor. Lazy initialisation is preserved.
That correction left vector growth unchanged. The later
[Rendering consolidation](rendering_consolidation.md#memory-and-object-lifetime)
lowered the automatic vector minimum to 16 elements and preserved queue
admission. The
[buffer milestone](../project/completed_milestones.md#buffer-growth-and-reservation)
records tests and single-buffer allocation measurements; the
[preparation milestone](../project/completed_milestones.md#document-preparation-and-composition)
records pre-allocation improvements and aggregate document-construction measurements.

Remaining investigation, if selected, is whether geometric growth suits transient
vectors or document slot storage. `vector_growth_policy` caps capacity increments
at 1,024 elements; buffers retain a 64 KiB cap. Repeated unreserved incremental
growth of contiguous storage can still accumulate quadratic copying at large sizes.
Bulk reservation can jump directly to a known capacity, and schema operations
already reserve distinct string storage, copied/known structural nodes and
preparation sibling batches. Reconstruction beyond known capacity still grows.

Compare individual and bulk operations, existing reserve/exact-allocation paths,
cumulative copied bytes and peak retained capacity. Preserve resource ceilings,
allocation-failure guarantees and stable identities. Container policy changes
need separate agreement; do not add schema-depth or reconstruction preflights
solely to predict exact node counts.

## Earlier source-ingestion direction

This preserves the earlier proposed workflow for the forthcoming design discussion;
ingestion is not implemented and the user has further requirements to discuss.
Import would propose definitions from selected source declarations. Validation
would compare existing canonical definitions under a stated target ABI/profile
without silently changing them. A manifest could record an explicit projection
and deliberately excluded members. These modes are distinct from data documents
that consume an already resolved schema.

### Constrained direct-file workflow

Source-code ingestion is proposed as a development tool, now that the schema model
and its supported features are established.  It is a development task whose
performance needs to be workable on a fast development machine; it does not
need runtime-path optimisation or a full C/C++ parser.

Ingestion is expected to be configured infrequently, initially by the project's
developer.  Keeping the implementation small limits code and maintenance cost
and allows the operating instructions to remain short: identify each file and
structure, list prerequisites first, run ingestion, and address diagnostics.
Manual configuration is an intentional tradeoff.  Additional automation should
be justified by a demonstrated recurring need rather than convenience alone.

A JSON ingestion manifest contains an ordered list of requests, each naming
the exact source file containing a definition and the structure to extract.
The author orders requests so prerequisite member structures are ingested
before structures which depend on them.  Dependencies may also refer to types
already available in the schema.  The first implementation does not discover
or reorder dependencies automatically; unavailable prerequisites produce a
descriptive diagnostic.

Ingestion can recognise a structure whose members are all non-array base
members of the same type as a named-component form, retaining the declared
component names, order, and layout.  For example, an ordinary structure with
`f32` members `x`, `y`, and `z` supplies named components as well as positional
construction.  This recognition is based on the declared member types, not
on naming conventions alone. Named bitfields support analogous
selected-field overrides through their explicit bitfield definitions, preserving
unselected fields and unused bits in an existing value.

The initial pass reads the explicitly selected files without following
`#include` directives or searching other files for definitions.  Include
handling should be considered only if practical use demonstrates a need.
Extraction handles a deliberately limited declaration subset and reports
unsupported or ambiguous constructs rather than requiring a general parser
or silently guessing their meaning.  A preprocessed header view is not a
prerequisite for this initial direct-file workflow.  Physical layout claims
still require known layout rules and, where source ABI details matter, an
explicit target profile.

The manifest's exact field names and the initial supported declaration subset
remain to be specified.

The [header survey](../schema/header-survey.md) retains source examples and
target-ABI considerations. It is historical research, not a current SDK inventory
or a requirement to ingest whole graphics APIs. A previously contemplated
zero-length trailing source array could be discarded during extraction; it would
not become a schema array. The current schema rejects zero-length arrays.

## Earlier editor direction

Editor construction is not implemented. These intentions remain separate from
the schema's physical representation and should be selected only for a concrete
consumer workflow.

The resolved schema configuration is also the technical type system for editor
data entry.  It supplies the durable facts needed to inspect and edit an
instance: primitive type, enum labels, fixed-array extent, nested structure
shape, defaults and validation constraints.  Packed data is normally presented
through its logical members rather than solely as a raw storage word; raw
storage visibility remains useful for diagnosis.

The private development editor begins as a functional, schema-driven technical
inspector, not an attempt to reproduce the scope of Unreal, Unity or Godot.
Its default presentation is deliberately utilitarian:

- structures are expandable member groups;
- fixed arrays are indexed lists;
- enums are labelled selections;
- primitives are direct typed inputs;
- bit structures expose their logical fields; and
- validation failures identify the affected member path.

Richer controls, visual editing, custom layouts, or workflow-specific helpers
are added only where a real repeated workflow demonstrates a material
development-speed or error-reduction benefit.

Presentation and access policy remain separate from physical representation.
Type-schema string decorations now provide generic metadata on named types,
members/bit fields and array descriptors; see the
[decoration contract](../schema/specification.md#declaration-decorations).
Core preserves and exposes them without interpreting editor vocabularies.
Generic non-storage associations and interfaces now provide checked declaration
relationships, including interface-member multiplicity and decorations. Rendering
resource semantics, section decorations and per-instance annotations remain
deferred. Richer structured metadata can still use separate schema-defined data.
Schema-adjacent editor manifests may target resolved type and member paths to
provide labels, help text, grouping, ordering, specialised controls, or
visibility/read-only policy.  The private editor may expose technical fields,
layouts, packed members, formats and diagnostics.  A user-facing editor can
instead present curated higher-level choices while constructing and validating
the same schema instances.  Hiding a field in a presentation manifest is not
itself an authority or data-security boundary.

The schema inspection interface should be considered as a future reflection
source for constructing editor panes.  Editor-specific representation or
helpers may be separate if including them would substantially enlarge the
schema implementation. Editor pane construction remains separate consumer work.

## Earlier typed-override proposal

The earlier design proposed accepting a typed enum value in a destination of its
exact underlying integer type, while rejecting the reverse and distinct enum
types. The destination would keep its original declared type through later
overrides. There is no public typed-value override API implementing that proposal.
It is separate from document literals (enum labels), the current exact-type remap
predicate, and the simple serialisation interface described above. Earlier notes
also proposed separate public raw-code and normalised-float setters; current
document construction distinguishes those inputs by value kind instead. Reconsider
these helpers only if a consumer needs typed scalar overrides.

## Other boundaries

Unions, pointers, variable-sized fields, opaque handles/blobs, packed structure
layout and generated C output remain unsupported.
They are not automatically selected by ingestion or the shader-representation
discussion. A convenience catalogue of graphics formats, CSV review export and
a general instance-reference path language are also unselected ideas.
Independent fixed-array stride/alignment and rounded array tail padding are
covered by the [fixed-array contract](../schema/specification.md#fixed-arrays).
Resolved schema name lookup is indexed; callers can retain resolved indices for
repeated access. Combining the distinct
subtree-copy and whole-document-promotion traversals is not selected; their
shared value construction is already implemented.

The document-model delivery does not select automatic edit completion/cancellation,
snapshot rollback, concurrent editing, layout migration, indexed sparse-selection
syntax, zero-count bulk import/baking or persistent cross-document references.
Current scoped edits require explicit completion; sparse selections use positional
null holes. Revisit these boundaries only for a concrete consumer requirement.

## Remaining construction and editing costs

The [role/construction milestone](../project/completed_milestones.md#schema-role-attachment-and-construction)
records earlier controlled attachment and string-preload work. Its global
reconciliation and preparation APIs have been superseded by the
[document model](../schema/runtime-api.md#aggregate-authoring). Aggregate merging
and composition preload selected/generated strings and reserve cheaply known
storage; materialisation and baking share an operation-local construction plan.

Distinct strings inserted in arbitrary order through ordinary editing can still
shift a quadratic total of sorted-index entries. General selected-copy paths use
only relevant string IDs; broader preloading there would need to justify its
temporary planning cost for small copies. This is separate from the completed
schema-operation preload.

Live instance edits stage by scanning the record tail even when only a small
descendant subtree is affected. That scan is linear per edit and could be limited
to the affected subtree. Neither potential optimisation requires changes to schema
attachment or switching. General document object-child indexing and persistent
live cursors remain separate [data-model follow-ons](engine_backlog.md#data-model-follow-ons).
