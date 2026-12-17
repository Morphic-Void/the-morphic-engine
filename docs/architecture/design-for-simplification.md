Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

File:   design-for-simplification.md
Authors: Ritchie Brannan / OpenAI Codex
Date:   14 Dec 26

# Designing for simplification

A useful starting point for a design review is to pick an ordinary operation
and ask **why the caller has to make each decision**. If every caller must
handle a resource disappearing halfway through use, first ask who needs to
be able to replace it at that moment.

These lessons from the [Rendering consolidation](../backlog/rendering_consolidation.md#completed-work)
apply the [architectural principles](architectural-principles.md) to design
and review. The examples illustrate choices that depend on the workload.

## Remove the opportunity for failure

For each defensive check, describe a sequence of events that would make it
fail. Can the interface, construction order or lifetime rules prevent that
sequence? If so, change the design first. Keep the check wherever the cause
of failure remains possible.

For example, withdrawing a pipeline before acceptance could leave preparation
waiting for a reply that would never come. [Restricting withdrawal to accepted
resources](../backlog/rendering_consolidation.md#memory-and-object-lifetime)
removed that transition. Callers cancel pending requests by request identity.
The implementation still has to handle cancellation crossing acceptance.

## Identify what is actually in contention

Name the operations and the state each reads or changes. Two threads using
the same resource may have quite different relationships to it.

| Relationship | Design response |
| --- | --- |
| One operation needs another's result. | Schedule the dependent work after publication of the result. |
| Both can safely use stable state. | Establish access and protect the lifetime across both uses. |
| Responsibility passes from one participant to another. | Define the event that transfers responsibility and what each side may do afterwards. |
| Simultaneous operations would conflict. | Give the conflicting operation one owner or serialise access to the affected state. |

Creation before use is an ordering requirement. Two independent users do
not have to compete for the right to go first. In Rendering, both workers
can use the [established device context](../modules/rendering_vulkan.md#workers-and-ownership)
while only one submits work to the queues. Choosing a lock, flag or message
comes after identifying the relationship.

## Decide what can change during use

Establish facts when the information needed to check them becomes available.
Keep the result with the object it describes, and identify what would make
it stale. If planned replacement is rare and a pause is acceptable, stop
admitting work, settle existing use and then replace the object.

Observation also needs a clear limit on its authority. A new report can
change what we know. Adopting it as a comparison baseline changes what we
compare against. Neither action needs to reconfigure a running system.
[Actual loss of a device or surface](../modules/rendering_vulkan.md#device-and-surface-authority)
can still invalidate use independently of our plans.

## Make responsibility clear at the handoff

Walk through a busy receiver, cancellation and shutdown. At each point, who
can still read the data? Who can change it? Who must eventually release it?
What event proves that the last use has ended?

For a [pipeline](../modules/rendering_vulkan.md#shader-artifacts-and-prepared-pipelines),
the act of publishing acceptance transfers responsibility for destruction.
A busy reply channel leaves responsibility with the original owner. A failed
wake after publication cannot undo the transfer.

Different obligations can end at different times. For example,
[GPU completion](../modules/rendering_vulkan.md#compute-and-readback) allows
CPU readback to begin. The allocation must survive that readback.

## Share the operation and keep the decisions visible

Compare concrete callers before extracting common support. Which facts must
they all establish, and which decisions legitimately differ? Library users
can share native loading, symbol lookup and error capture while choosing
different search paths and unload times.

Apply the same reasoning to data. Borrow a validated view while its owner
can protect it. An independent copy can simplify the system when it lets a
producer release a resource before a slower consumer finishes. The
[Platform report snapshot](../backlog/rendering_schema_consolidation.md#independent-rendering-review)
allowed the acquisition to end before the next stage of report construction.

## Measure the cost that matters to the caller

Record the expected frequency, input sizes and competing work. Check both
the ordinary case and the case that motivated the change. Fewer allocations
can increase peak and retained memory. Faster completion can leave a worker
unavailable for longer between opportunities to service other work.

Report composition improved RenderPrep service intervals for a large display
inventory and worsened them for a small one. The accepted tradeoff depended
on [how infrequently reports are requested](../backlog/rendering_schema_consolidation.md#independent-rendering-review).
A proposal to run that work every frame would reopen the decision.

## Use the first implementation to learn

Early checks and diagnostics can expose assumptions while a design is taking
shape. Record design concerns as they arise. Correct known faults promptly.
Where the concern is complexity, a working example can make the later review
more useful than repeated speculative redesign.

Trace a successful operation and a difficult failure through the working
system. Identify which steps serve the caller, which protect a real boundary
and which exist only to observe a test. Keep the ability to reproduce the
failure as the implementation gets simpler. [Separate test orchestration](../backlog/rendering_consolidation.md#renderprep-qualification-follow-up)
so the test continues to exercise the same operational path.

Ask an independent reviewer to trace the same operation before sharing a
preferred solution. When several changes interact, review the combined result
as well. A mistaken assumption about who owns a resource can look reasonable
on either side of a handoff in isolation.

When deferring a proposal, record the requirement or observation that would
make it worth reconsidering. That gives the next review a reason to revisit
the decision and a reason to leave it alone.
