
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    type_compatibility.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    03 Oct 26
//
//  Operation-local comparison of resolved type graphs.

//  Internal schema compatibility checks and their operation-local cache.
//  Included by role and remap implementations, not required for role queries.

#pragma once

#ifndef TYPE_COMPATIBILITY_HPP_INCLUDED
#define TYPE_COMPATIBILITY_HPP_INCLUDED

#include "schema/resolved_types.hpp"
#include "schema/data_block_view.hpp"
#include "schema/operations/operation_meter.hpp"
#include "containers/TPodVector.hpp"
#include "memory/memory_policies.hpp"

#include <algorithm>
#include <utility>

namespace schema
{

//==============================================================================
//  Operation-local ordinal hash index
//==============================================================================

//  Caller-owned record ordinals at at most half occupancy. Reserve may rehash;
//  insert/find/erase never allocate. No pointers into the record table survive.
class COrdinalHashIndex
{
public:
    static constexpr std::uint32_t k_missing_record = UINT32_MAX;

    [[nodiscard]] static std::uint32_t hash_key(std::uint64_t value) noexcept
    {
        value ^= value >> 30u;
        value *= 0xbf58476d1ce4e5b9ull;
        value ^= value >> 27u;
        value *= 0x94d049bb133111ebull;
        return static_cast<std::uint32_t>(value ^ (value >> 31u));
    }

    template<class THash>
    [[nodiscard]] bool reserve(const std::size_t count, const std::size_t existing, const THash& hash) noexcept
    {
        if (count <= (m_slots.size() / 2u))
        {
            return true;
        }
        std::size_t capacity = m_slots.size() ? m_slots.size() : 8u;
        while (count > (capacity / 2u))
        {
            if (capacity > (memory::k_byte_size_ceiling / (2u * sizeof(std::uint32_t))))
            {
                return false;
            }
            capacity *= 2u;
        }
        COrdinalHashIndex staged;
        if (!staged.m_slots.allocate(capacity) || !staged.m_slots.set_size(capacity))
        {
            return false;
        }
        if (!staged.rebuild(existing, hash)) return false;
        m_slots = std::move(staged.m_slots);
        return true;
    }

    [[nodiscard]] bool insert(const std::uint32_t ordinal, const std::uint32_t hash) noexcept
    {
        const std::size_t mask = m_slots.size() - 1u;
        std::size_t slot = static_cast<std::size_t>(hash) & mask;
        while (m_slots[slot] != k_missing_record)
        {
            if (detail::schema_processing() && !detail::data_work())
            {
                return false;
            }
            slot = (slot + 1u) & mask;
        }
        m_slots[slot] = ordinal;
        return true;
    }

    template<class THash>
    void erase(const std::uint32_t ordinal, const THash& hash) noexcept
    {
        const std::size_t mask = m_slots.size() - 1u;
        std::size_t hole = static_cast<std::size_t>(hash(ordinal)) & mask;
        while (m_slots[hole] != ordinal)
        {
            hole = (hole + 1u) & mask;
        }
        std::size_t slot = (hole + 1u) & mask;
        while (m_slots[slot] != k_missing_record)
        {
            const std::size_t home = static_cast<std::size_t>(hash(m_slots[slot])) & mask;
            if (((slot - home) & mask) >= ((slot - hole) & mask))
            {
                m_slots[hole] = m_slots[slot];
                hole = slot;
            }
            slot = (slot + 1u) & mask;
        }
        m_slots[hole] = k_missing_record;
    }

    template<class TMatch>
    [[nodiscard]] std::uint32_t find(const std::uint32_t hash, const TMatch& match) const noexcept
    {
        if (!m_slots.size())
        {
            return k_missing_record;
        }
        const std::size_t mask = m_slots.size() - 1u;
        std::size_t slot = static_cast<std::size_t>(hash) & mask;
        while (m_slots[slot] != k_missing_record)
        {
            if (detail::schema_processing() && !detail::data_work())
            {
                return k_missing_record;
            }
            const std::uint32_t ordinal = m_slots[slot];
            if (match(ordinal))
            {
                return ordinal;
            }
            slot = (slot + 1u) & mask;
        }
        return k_missing_record;
    }

private:
    template<class THash>
    [[nodiscard]] bool rebuild(const std::size_t count, const THash& hash) noexcept
    {
        if (detail::schema_processing() && (!detail::data_work(count) || !detail::data_bytes(m_slots.size() * sizeof(std::uint32_t))))
        {
            return false;
        }
        if (m_slots.size())
        {
            std::fill_n(m_slots.data(), m_slots.size(), k_missing_record);
        }
        for (std::size_t i = 0u; i < count; ++i)
        {
            if (!insert(static_cast<std::uint32_t>(i), hash(i))) return false;
        }
        return true;
    }

    TPodVector<std::uint32_t> m_slots;
};

//==============================================================================
//  Comparison policy and result
//==============================================================================

//  Definition includes defaults, internal markers and local decorations.
//  Remapping retains default/internal checks but ignores decorations.
//  Representation ignores all three.
enum class ETypeMatch : std::uint8_t { representation = 0, definition, remapping };

enum class ETypeMatchResult : std::uint8_t { match = 0, mismatch, invalid_input, allocation_failed };

enum class EDeclarationMatch : std::uint8_t { compatibility = 0, definition };

//==============================================================================
//  Type-graph comparison
//==============================================================================

//  Reuse within one synchronous operation against two unchanged resolved owners.
//  Only complete successful traversals and proven root mismatches are cached.
class CTypeCompatibility
{
public:
    CTypeCompatibility(const CResolvedTypes& source, const CResolvedTypes& destination, const ETypeMatch rule) noexcept
        : m_source(source), m_destination(destination), m_rule(rule) {}

    [[nodiscard]] ETypeMatchResult compare(const CTypesIndex source, const CTypesIndex destination) noexcept;
    [[nodiscard]] std::size_t cached_pair_count() const noexcept { return m_pairs.size(); }

private:
    friend class CDeclarationCompatibility;
    struct SPair
    {
        CTypesIndex source, destination, source_default, destination_default;
        ETypeMatchResult result{ ETypeMatchResult::match };
    };

    [[nodiscard]] static std::uint32_t hash(const SPair& pair) noexcept;
    [[nodiscard]] ETypeMatchResult add(const SPair pair) noexcept;
    [[nodiscard]] bool same_header(const SType& source, const SType& destination) const noexcept;
    [[nodiscard]] bool same_decorations(const CTypesIndex source, const CTypesIndex destination) const noexcept;
    [[nodiscard]] ETypeMatchResult inspect(const SPair pair) noexcept;
    [[nodiscard]] ETypeMatchResult inspect_declaration(const SPair pair) noexcept;
    [[nodiscard]] ETypeMatchResult compare_declaration(const CTypesIndex source, const CTypesIndex destination) noexcept;
    [[nodiscard]] ETypeMatchResult compare_graph(const CTypesIndex source, const CTypesIndex destination) noexcept;

    const CResolvedTypes& m_source;
    const CResolvedTypes& m_destination;
    const ETypeMatch m_rule;
    TPodVector<SPair> m_pairs;
    COrdinalHashIndex m_index;
};

//  Checked declaration relationships, including non-storage declarations.
//  Compatibility ignores decorations/defaults/internal markers; definition
//  includes them. Both follow immediate identities and effective multiplicity.
class CDeclarationCompatibility
{
public:
    CDeclarationCompatibility(const CResolvedTypes& source, const CResolvedTypes& destination, const EDeclarationMatch rule) noexcept
        : m_graph(source, destination, (rule == EDeclarationMatch::definition) ? ETypeMatch::definition : ETypeMatch::representation) {}

    [[nodiscard]] ETypeMatchResult compare(const CTypesIndex source, const CTypesIndex destination) noexcept
    {
        return m_graph.compare_declaration(source, destination);
    }

    // Compare each canonical declaration by name as usual. Retain the
    // selected record's identity during that same admission pass.
    template<typename T, const char* Name>
    [[nodiscard]] ETypeMatchResult compare_named(const CTypesIndex source, const CDataBlockView& view,
        TDataRecordReader<T, Name>& reader) noexcept
    {
        SDeclaration declaration;
        if ((m_graph.m_rule != ETypeMatch::definition) || (view.types() != &m_graph.m_destination) ||
            !m_graph.m_source.declaration(source, declaration))
        {
            return ETypeMatchResult::invalid_input;
        }
        const CStringView name = m_graph.m_source.name(declaration.name);
        const CTypesIndex actual = m_graph.m_destination.find_declaration(name);
        const ETypeMatchResult result = compare(source, actual);
        if ((result != ETypeMatchResult::match) || !(name == CStringView{ Name }))
        {
            return result;
        }
        SType layout;
        if (!m_graph.m_destination.type(actual, layout) || (layout.category != ECategory::structure) ||
            layout.contains_references || (layout.size != sizeof(T)) || (layout.alignment != alignof(T)))
        {
            return ETypeMatchResult::mismatch;
        }
        reader.bind(view, actual);
        return ETypeMatchResult::match;
    }

private:
    CTypeCompatibility m_graph;
};

namespace detail
{

//  Document identities and record order survive a schema switch. Stage only
//  owner-local type indices; the caller publishes them with its new binding.
template<bool Instances, class TRecords>
[[nodiscard]] static ETypeMatchResult prepare_types_binding(const CDocumentRead& document, const SOccurrence section,
    const CResolvedTypes* const source, const CResolvedTypes& target, const bool checked,
    const TRecords& records, TPodVector<CTypesIndex>& types, SOccurrence& failure) noexcept
{
    if (checked && !source)
    {
        return ETypeMatchResult::invalid_input;
    }
    CTypeCompatibility compatibility{ source ? *source : target, target, ETypeMatch::representation };
    for (SOccurrence group = document.first_child(section); group.is_valid(); group = document.next_sibling(group))
    {
        failure = group;
        const CStringView name = document.name(group);
        const CTypesIndex proposed = target.find_type(name);
        if (!proposed)
        {
            return ETypeMatchResult::mismatch;
        }
        if (checked)
        {
            const auto result = compatibility.compare(source->find_type(name), proposed);
            if (result != ETypeMatchResult::match)
            {
                return result;
            }
        }
    }
    if (!types.reserve(records.size()))
    {
        return ETypeMatchResult::allocation_failed;
    }
    SOccurrence previous_group;
    CTypesIndex previous_type;
    const auto append_type = [&](const std::size_t i, const CTypesIndex proposed) noexcept
    {
        SType layout;
        if (!target.type(proposed, layout)) return ETypeMatchResult::mismatch;
        std::uint64_t extent = layout.size;
        if constexpr (!Instances) extent *= records[i].count;
        if (extent != records[i].extent || (records[i].offset & (layout.alignment - 1u))) return ETypeMatchResult::mismatch;
        return types.push_back(proposed) ? ETypeMatchResult::match : ETypeMatchResult::allocation_failed;
    };
    for (std::size_t i = 0u; i < records.size(); ++i)
    {
        failure = SOccurrence{ records[i].entry };
        if constexpr (Instances)
        {
            //  Records are parent-before-child, including interleaved groups.
            //  A specialisation inherits its parent's already resolved type.
            if (records[i].parent != UINT32_MAX)
            {
                if (records[i].parent >= i)
                {
                    return ETypeMatchResult::invalid_input;
                }
                const CTypesIndex inherited = types[records[i].parent];
                const auto added = append_type(i, inherited);
                if (added != ETypeMatchResult::match) return added;
                continue;
            }
        }
        const SOccurrence group = document.parent(failure);
        if (!group.is_valid() || (document.parent(group) != section))
        {
            return ETypeMatchResult::invalid_input;
        }
        if (group != previous_group)
        {
            previous_type = target.find_type(document.name(group));
            if (!previous_type)
            {
                return ETypeMatchResult::mismatch;
            }
            previous_group = group;
        }
        const auto added = append_type(i, previous_type);
        if (added != ETypeMatchResult::match) return added;
    }
    failure = {};
    return ETypeMatchResult::match;
}

}   // namespace detail

}   // namespace schema

#endif // TYPE_COMPATIBILITY_HPP_INCLUDED
