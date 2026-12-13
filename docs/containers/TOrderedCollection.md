Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited  
License: MIT (see LICENSE file in repository root)  

File:   TOrderedCollection.md  
Author: Ritchie Brannan  
Date:   1 Apr 2026  

# TOrderedCollection<T, TKey>

Owning storage follows the [container memory-context contract](memory_contexts.md):
explicit-context construction allocates nothing, and growth, replacement and
reuse retain the selected context until ownership transfer or reattribution.

## Overview

TOrderedCollection<T, TKey> is a move-only ordered collection wrapper
over TOrderedSlotManager and stable CMemoryToken storage.

Slot metadata and ordering are managed by TOrderedSlotManager. Object storage
is provided by CMemoryToken in stable mode.

Public identity during the mutable phase is slot_index.

Constructed objects have stable addresses in the stable token.

sort_and_pack() remaps slot metadata, slot-side payload, and keys in
lock-step but does not relocate live T objects. Pointers and references
to constructed objects remain valid across sort_and_pack().

## Requirements and scope

Move assignment destroys all live destination objects and releases their backing
before taking the source's storage and slot metadata. Source object addresses,
slot identities, key ordering and allocation attribution are preserved. The
source becomes empty and can be initialised again. Self-move is a no-op; moving
requires no new container allocation. Element destructors still run normally.

- Requires C++17 or later.
- No exceptions are used.
- Indices, sizes, and capacities are expressed in elements.
- TKey must be trivially copyable.
- Live keys are unique.
- Read operations may share unchanged, safely published storage when the key's
  comparison and the object's own read operations support concurrent access.
  Each keyed lookup passes its query by reference without writing shared state.
  Mutation, compaction, attribution changes and destruction require exclusive
  access; borrowed objects and keys must remain alive throughout each read.

Scope:

- Provides slot-based identity, key-based ordering, and stable object
  storage.
- Does not expose storage_index as public identity.
- Does not define ordering beyond the provided key comparator.

## State model

Each slot is in one of the following states:

Unmapped:

- slot has a valid storage_index binding
- backing storage has not been mapped

Mapped:

- backing storage is mapped
- no constructed object exists

Constructed:

- a live T object exists at the bound storage_index
- a live key is present and participates in ordered lookup

Only constructed slots expose live objects or keys.

Empty slots may retain valid internal storage_index bindings.

## Identity model

slot_index:

- public identity during mutation
- not stable across sort_and_pack()
- provides O(1) const access to the paired key through key_at_slot()

key_at_slot() returns null unless the supplied index identifies a constructed
slot. It does not imply that adjacent physical slots are adjacent in key order.

storage_index:

- internal mapping to stable storage
- not exposed as public identity

## Storage and stability

Objects are placement-constructed in stable token storage.

- addresses are stable once constructed
- slot and key remapping does not relocate objects
- storage_index determines object location

Initial slot metadata has a minimum capacity of 16. Larger supported
initial counts are exact. Growing metadata leaves live objects in place.

The stable token uses `sizeof(T)` stride and `memory::t_default_align<T>()`
storage alignment. An omitted or zero `slots_per_buffer` selects 32 objects
per payload block. Positive hints have a minimum of 16 and round up to
a power of two. An explicit 16 saves space for small collections and
requires a second block and a directory when the 17th object is mapped
in sequential use.

First storage mapping uses `map_index()` and subsequent access uses
`index_ptr()`. The collection does not request a contiguous view of
object storage.

## Ordering model

Ordering is defined by TOrderedSlotManager.

- ordering applies to constructed slots with live keys
- ordered traversal follows comparator-defined order
- ordering is independent of storage layout

## Pack behaviour

sort_and_pack():

- reorders slot metadata, indexing, and keys
- produces packed canonical slot layout
- does not move constructed objects
- preserves object addresses

If external slot-index keyed state must survive sort_and_pack(), call
build_rank_map() before sort_and_pack() and apply the remap from that
pre-pack map.

The rank map must be produced before sort_and_pack() to be meaningful.
A rank map produced after sort_and_pack() is only the post-pack
identity mapping.

Remap semantics follow the underlying TOrderedSlotManager contract:

- mapping is defined over the full managed domain
- both ordered and empty slots participate

## Lifetime model

Pointers and references returned by the collection:

- are non-owning
- refer to placement-constructed objects
- must not be destroyed with delete

Object lifetime must be managed through the collection API.

A const owning collection controls both collection and pointee constness
at its public surface. Mutable non-owning access remains available only
through an explicitly mutable view.

## Behavioural notes

- slot_index remapping does not imply object relocation
- internal storage_index bindings may exist for non-constructed slots
- key uniqueness is required for constructed slots
- collection is intended as a higher-level wrapper over ordering,
  slot, and storage primitives
