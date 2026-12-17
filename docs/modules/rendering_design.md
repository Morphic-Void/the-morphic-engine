Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

File:    rendering_design.md
Authors: Ritchie Brannan / OpenAI Codex
Date:    14 Dec 26

# Rendering design

**Living design document.** The [design direction](#design-direction) guides
one bounded work item at a time. Agree what the caller should be able to do,
how to observe success or failure and where to stop. Design only what that
item needs. The [first work item](#first-work-item-for-review) is a proposal
for discussion. This document does not authorise implementation.

After implementing each item, review the working code and the caller's
experience. Record what proved useful, remove unnecessary machinery and
retire alternatives the evidence rules out. Choose the next item from what
that review reveals. Revise this document in place as the choices narrow.

The [Rendering and Vulkan reference](rendering_vulkan.md) describes the
implementation reviewed at `08439823`, including the RenderPrep separation in
`e4cf377f`. The [roadmap](../backlog/shader_system_stages.md) identifies the
remaining work. The [shader system design](shader_reflection_design.md#status-and-boundaries)
distinguishes earlier decisions from detailed review proposals.

## Design direction

Rendering should let an application express what to render and how to control
it through a small set of documented operations and a shared contract with
the shaders. Rendering manages the graphics API and SDK. A shader or pipeline
configuration may need backend knowledge. Ordinary application code should
need very little, if any.

### Who supplies intent?

| Participant | Responsibility |
| --- | --- |
| Shader author | Define the effect or computation, its inputs and outputs, and its relationships to other stages and passes. Choose representations and calculations with both GPU work and the cost of supplying data in mind. |
| Application developer, through the Executive | Own the world model, behaviour and physics. Supply geometry where needed, choose materials, resources and instances, and configure how model data satisfies the shader contract. Supply specialised rendering behaviour. |
| Rendering module | Condition and validate the configured work, expose its requirements and controls, arrange data supply, and manage native resources, execution, synchronisation and retirement. |

Infer what the shader, declared conventions and selected configuration establish
unambiguously. Ask for the missing choice where they leave alternatives.
Recognising a material contract still leaves the application free to choose the
material, its variation and the particular item to use. A matrix shape alone
cannot identify the transform or its direction.

### Example — an animated doorway

Consider a doorway drawn in mask, fill and trim passes. All three may use the
same object and view data. Only the trim needs the plasma effect. The shader
author can express its calculation in the shader and request time. The
application can select an appearance for the door without knowing the offsets
of the effect parameters. A bespoke CPU calculation should also be able to
supply a declared input.

The same room may be visible through two portals with different transforms
and clipping. A controller can determine visibility, accumulate visible
regions and specify views, scissors, stencil operations and pass order.
Rendering supplies the controls to express those decisions and handles their
native execution. This illustrates two distinct extension needs. A provider
supplies values. A controller can determine which work exists and its order.

**Sharing and frequency are independent.** Time may change every frame and
serve many draws. An instance's texture may remain unchanged for its lifetime.
A view-dependent transform may need two values in one frame. Group updates
according to what changes and which uses share the result. A shader buffer
can contain fields with different dependencies.

### Establish the contract once

Conditioning should establish as much of the contract as the available
information allows. Registration connects the remaining requirements to
particular supplies. Subsequent updates should ordinarily place current values
at known destinations without traversing reflection data again. Changing a
value leaves the established correspondence intact. When replacing a shader,
representation or supply, revisit the facts that depended on it.

| When | What can be established |
| --- | --- |
| Shader conditioning | Reflected declarations, access, scalar representations, offsets, strides and stage interfaces. Retain authored expectations separately from active physical requirements. |
| Pipeline preparation | Stage connections, fixed state, combined resource requirements and exposed controls. Once the device is known, check its capabilities and report whether native pipeline creation succeeded. |
| Binding preparation or registration | Which sources satisfy which uses, their compatibility, any agreed conversion, and how to prepare the destination. Check the selected resource's range and access when known. |
| Update and execution | Adopt coherent changes, obtain values due for update and handle remaining variable conditions such as a changed range, availability, cancellation or device loss. Respect outstanding uses of the storage. |

Distinguish a valid requirement awaiting a supplier from an incompatible
supply. Diagnostics should identify the pipeline, affected input or member,
the expected and supplied facts, and the decision needed. For example, a
direct binding could fail before submission with this explanation.

> Pipeline `preview` requires `samples` at a stride of 32 bytes. The selected
> buffer supplies records 28 bytes apart. Select a compatible buffer or
> specify how to repack the records.

Keep native creation, execution and verification of the result distinct.

### Servicing an installed object

At installation the object tells Rendering when to service it and what data
it supplies or accepts. An explicit request can trigger one operation on a
reusable installation. Repeated servicing can proceed without a request for
every invocation. The Executive may update configuration or data through
the object's own transports. Rendering still decides when the plug-in runs.

Keep the plug-in's internal choices private. Two objects supplying a view
transform at a given time could expose the same operation. One could use
[triple buffering](../../foundation/threading/transports/TBulkTransport.hpp)
to select the latest state. The other could interpolate between timed
samples. Rendering needs to know when the supplied value is valid and how
long it may use it. Neither object needs a return path to the Executive.

### Notifications to the Executive

A plug-in could notify the Executive of completion or an important state
change through an operation available during servicing. The plug-in knows
which changes matter. Rendering can handle delivery without interpreting
the application's state.

Where confirmation is required, agree who sends it and publish the outcome
and any result first. Rendering can report a request that failed before the
plug-in ran. The Executive may instead poll the object or require no feedback.

Use the [direct connection](direct_pod_connections.md#data-and-pressure)
between RenderPrep and the Executive for the first computation. RenderPrep
owns CPU readback and can report its outcome. Today the [worker](../../rendering/runtime/render_worker.hpp)
admits this connection and the [Executive](../../executive/runtime/executive_execution.cpp)
handles direct replies during module tests. The new exchange needs explicit
handling at both ends.

**Defer the second connection** until the Rendering worker itself has a
reason to notify the Executive. At that point favour a direct connection
from that worker over forwarding through RenderPrep. Each worker would own
its connection. Ordering applies within each connection and retirement must
account for both. Rendering retains control of plug-in invocation.

### Presentation can progress independently

For initial non-VR use the Executive supplies application intent. It might
select an animation and ask it to repeat. Rendering can advance that animation
on its own clock, using the latest coherent state, while the Executive is busy.
Other elements may simply be presented again. A frame should ordinarily be
able to proceed without waiting for the next Executive update.

Rendering supplies intrinsic information such as frame timing. Initially the
Executive supplies other providers and controllers. Adopt one into Rendering
when experience demonstrates general usefulness. The planned vector font
editor should provide an early example in this public repository. More
specialised needs will emerge from *Locality*. Neither dictates a universal
scene model.

Executive-owned code may run in the Executive's module and memory context
on a RenderPrep or Rendering thread. The [batch runners](batch_runners.md)
illustrate this separation of code ownership from execution. Their inline
fallback would be unsuitable where a particular rendering thread is required.
An object serviced by one thread can retain state between calls. Publishing a
coherent change to it requires coordination. Contention arises if concurrent
accesses conflict. Access to mutable Executive state needs an explicit
arrangement.

### Executive retirement

An Executive stall leaves registrations active. Explicit retirement starts a
handshake with the outgoing Executive instance. The intended outcome is that
Rendering can survive [Executive replacement](asynchronous_module_lifecycle.md)
without retaining any dependency on the old code or state.

1. Close admission for that instance and prevent new plug-in calls. Switch
   to independent presentation, initially a black display where a usable
   surface remains.
2. Cancel queued invocations and let running calls finish on both workers.
   Release borrowed state and destroy plug-in objects while their defining
   module and required context are still available.
3. Acknowledge retirement once no callback, queued job, destructor or outstanding
   use can reach the retiring Executive. The Host can then account for this
   dependency in deciding when unloading is safe.

Rendering-owned work with no remaining Executive dependency can finish under
its ordinary GPU and presentation lifetime rules. If an allocation or cleanup
path still depends on the Executive, settle that dependency before acknowledging.
Presenting black cannot by itself prove quiescence.

### Later VR considerations

Future VR support may introduce late head pose input directly into Rendering.
An Executive-supplied constraint might limit the resulting view and return a
correction to the Executive as input. Authority to apply such corrections and
the feedback mechanism remain future work.

## Proposals for review

### Start the PSO library during conditioning

Develop a reusable pipeline state object (PSO) description alongside explicit
binding. A named configuration would select shader components and fixed state.
Its conditioned description would expose the active requirements and remaining
controls. A caller could select it and supply resources without constructing a
native layout. Keep three things distinguishable even if packaged together.

- Compiled components and their reflection, reusable across configurations.
- Recipes, dependencies and validated descriptions sufficient to explain and
  recreate the pipelines for a compatible target.
- Backend cache data that can accelerate device-specific pipeline creation.
  Check compatibility with the current compilation environment on loading.
  If the cache is unusable, recreate from intact, compatible recipes and
  components. Live pipeline handles belong to the device and stay out of
  the file.

This brings the generic interface forward. Persisting the library early would
exercise loading and regeneration independently of any application. Waiting
for component reuse and a concrete semantic mapping would reduce the risk of
committing to a changing representation. The [persistence proposal](shader_reflection_design.md#compiled-pso-library-persistence)
remains open on timing and packaging.

### Derive layout and binding from the same facts

The fixed compute path checks set 0, binding 0 and a four-byte stride in
[artifact validation](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_artifact.cpp).
[Layout creation](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_native.cpp)
specifies one storage buffer at binding 0. The [descriptor write](../../rendering/runtime/vulkan/compute/vulkan_compute_native.cpp)
relies on binding 0 and fixes the range at 1,024 bytes.

Retain the [independent original and runtime checks](rendering_vulkan.md#shader-artifacts-and-prepared-pipelines),
including the raw SPIR-V checks. Once those agree, retain one validated
description of the physical requirements. Use it for layout creation and
binding preparation. Derive the range from the selected data and checked
layout. Keep the particular buffer and dispatch outside the reusable PSO.

### Worked example — structure correspondence

The [schema example](../backlog/schema_follow_on.md#related-c-and-shader-representations)
relates `C_Sample` containing `CVec3 position` and `CQuat orientation` to
`Shader_Sample` containing `float3 position` and `half4 orientation`.
Consider this illustrative comparison in bytes. The exact pair has no
measured layout here. Use the actual C++ representation and compiled shader
reflection when assessing a binding.

| Assumed representation | Position offsets | Orientation offsets | Record stride |
| --- | --- | --- | ---: |
| Seven contiguous 32-bit floats | 0, 4, 8 | 12, 16, 20, 24 | 28 |
| Structured element with a 16-byte aligned four-float orientation | 0, 4, 8 | 16, 20, 24, 28 | 32 |
| Possible native 16-bit orientation with the same start and aggregate alignment | 0, 4, 8 | 16, 18, 20, 22 | 32 |

The second row requires repacking from the first. The last also requires
numerical conversion and may save no space because of tail padding. The
[current compiler configuration](shader_compilation_design.md) uses Shader
Model 6.0 without native 16-bit types. The [reflection importer](../../rendering/runtime/shader/shader_reflection.cpp)
accepts 32-bit physical scalars here. Spelling a field `half4` is insufficient
evidence for an eight-byte write.

Confirm the component mapping, for example `i,j,k,r` to `x,y,z,w`, and the
quaternion convention separately. A three-component vector gives no licence
to overwrite a fourth component's worth of storage.
The [reflection fixtures](../../tests/test_suites/ShaderReflection_test_suite.cpp)
include a `float3` at byte 16 followed by a live scalar at 28, and a separate
case with a 32-byte element and a 64-byte sequence stride.

Direct physical compatibility can be established between distinct types.
Sharing a type identity, agreeing on meaning, converting values and actually
having a supplier for the selected use are separate decisions.

## First work item for review

**Install one Executive plug-in, request the computation twice and retrieve
the results through the plug-in.** Evaluate both the common binding code
and what it takes to write and use the plug-in without Vulkan knowledge.
The small computation makes both sides easy to inspect.

### Example and agreed constraints

The plug-in owns a fixed rectangle of two rows of three 32-bit floats and
an array of two row sums. The Executive selects the shader and initiates
each computation. The Executive–RenderPrep POD connection carries control
and notification only. Neither array travels in a message or depends on
message capacity. Rendering may stage or copy data internally.

| Request | First row | Second row | Expected sums |
| --- | --- | --- | --- |
| A | 1, 2, 3 | 4, 5, 6 | 6, 15 |
| B | 0.5, −1, 2 | 4, −4, 0 | 1.5, 0 |

The values and sums are exactly representable in binary floating point.
The shader performs the arithmetic. The Executive checks the answers.
The plug-in prevents the Executive from overwriting outstanding input.
A live data supplier could use a different transport for coherent updates.

### Proposed interaction

1. **Install once.** Resolve the selected computation to a source bundle
   and compute entry point. Prepare the pipeline and check the dimensions,
   input source and output destination. Report readiness or explain why
   installation failed.
2. **Fill and request.** Unlocking the filled input makes it ready. An
   explicit request moves it from ready to requested before publication.
   A definitive refusal with no retry pending restores the ready state.
   The Executive can do other work while waiting.
3. **Compute and notify.** RenderPrep reads the published input. Rendering
   submits the work. After GPU completion RenderPrep writes the row sums to
   the plug-in's output and publishes them before notifying the Executive.
   Establish visibility at both handoffs. Only a successful outcome makes
   the corresponding results readable.
4. **Collect or discard.** Keep one request outstanding through collection
   or discard. Reject further edits and requests as busy during that time.
   The Executive can then reuse the installation or retire it.

Use the [direct connection's publication rules](direct_pod_connections.md#data-and-pressure).
Retain a busy send for retry. A failed wake after publication still transfers
custody. Cancellation alone cannot establish that access has ended.

On [closure](direct_pod_connections.md#closure-and-lifetime), stop admission
and settle all access to Executive storage, callbacks and code before
acknowledging quiescence. An unread message can be cancelled, so retirement
cannot depend on receipt of a final reply. Rendering retains independent
GPU cleanup duties. Installation must establish how RenderPrep obtains
bounded access to the object and what ends its last use.

### Proposed view access

For this plug-in, lock atomically claims the requested access. A failed
claim returns an invalid view and leaves the state unchanged. The matching
unlock ends the borrow and advances the state. A state query is informative
only. The plug-in owns these transitions.

| Caller and purpose | Required state | While locked | Linear view | After successful unlock |
| --- | --- | --- | --- | --- |
| Executive fills input | Available | Filling | Writable input | Ready |
| RenderPrep stages input after receiving the request | Requested | Reading input | Const input | Processing |
| RenderPrep returns completed results | Processing | Writing output | Writable output | Result ready |
| Executive collects after notification | Result ready | Collecting | Const output | Available |

This illustrates the successful path. Neither view needs to span GPU execution.
Input stays protected after RenderPrep releases its read view. Discarding a
completed result can skip collection. A failed write must release access
without publishing a partial result.

Describe element types and dimensions at installation, preferably from the
typed arrays. The [linear byte views](../../foundation/containers/ByteBuffers.hpp)
are copyable. Unlock cannot revoke a copy or a saved pointer. To enforce the
overwrite restriction, the plug-in could keep its writable input view inside
its fill operation and expose only checked edits to application code.

### Rendering work

- Use [one validated description](#derive-layout-and-binding-from-the-same-facts)
  for the read-only input and writable output in one descriptor set. Retain
  the facts agreed by the independent original and runtime checks in
  [pipeline preparation](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_prep.cpp).
  One invocation per row is a rule of this computation. Reflection supplies
  the local size but cannot infer the rule.
- Keep [device selection](../../rendering/runtime/vulkan/device/vulkan_device.cpp)
  separate from checking the conditioned requirements. The current
  [compute requirements](../../rendering/runtime/vulkan/device/vulkan_audit_selection.hpp)
  default to one storage descriptor. Check the required count of two, the
  ranges and workgroup limits against the selected device before native
  creation. An incompatible computation can fail on a healthy device.
- Preserve [exclusive execution and handback](rendering_vulkan.md#compute-and-readback)
  for both buffers. Account for shader reads of host-written input, host reads
  of shader output and any required noncoherent memory maintenance.

### Acceptance and stopping point

- Run A and B with the same pipeline and prepared correspondence. Verify
  every sum and one correlated outcome per accepted request on a live link.
  Delay collection and try to overwrite input or submit again. Confirm the
  plug-in prevents both, including writes through any earlier access. Check
  that a second lock fails and an unmatched unlock cannot advance the state.
- Recondition with input/output bindings moved from 0/1 to 5/2. The caller
  and common code should remain unchanged. Reject a 32-bit unsigned integer
  in place of a float, insufficient storage and contradictory original/runtime
  facts before submission with useful diagnostics.
- Exercise refused requests, cancellation, delayed GPU completion and closure
  during preparation and execution. Check for stale results and premature
  release. Preserve the existing Stage 1 behaviour.

Stop and inspect what the plug-in author had to specify, what validation
repeated and what would have to change for a second computation. Defer
variable dimensions, concurrent installations, persistent allocation reuse,
conversions, repeated servicing, triple buffering, general plug-in machinery,
the second connection and PSO library persistence.
