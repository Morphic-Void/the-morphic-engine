
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    report_candidate.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    18 Nov 26
//
//  Authors typed report values and passes logical text and named spans to the schema baker.

#include "runtime/report_candidate.hpp"
#include <algorithm>

#include <cstring>


namespace platform::runtime
{

using reports::k_collections;

static CNodeKey child(CLiveDocument& doc, const CNodeKey parent, const CNodeKey value) noexcept
{
    return (parent.is_valid() && value.is_valid() && doc.append_child(parent, value).succeeded()) ? value : CNodeKey{};
}

static CNodeKey object(CLiveDocument& doc, const CNodeKey parent, const char* const name) noexcept
{
    return child(doc, parent, doc.create_object(CStringView{ name }));
}

template<typename T>
static T read_scalar(const std::uint8_t* const bytes) noexcept
{
    T value;
    std::memcpy(&value, bytes, sizeof(value));
    return value;
}

//  Staging descriptors contain capture-local text IDs and logical ranges.
//  The baker independently assigns document string and collection IDs.
static CNodeKey logical_value(CLiveDocument& doc, const schema::CResolvedTypes& types,
    const schema::CTypesIndex type, const std::uint8_t* const bytes, const CStableStrings& text,
    const CStringView name = {}) noexcept
{
    schema::SType layout;
    if (!types.type(type, layout)) return {};
    switch (layout.category)
    {
        case schema::ECategory::primitive:
        {
            switch (layout.primitive)
            {
                case schema::EPrimitive::u8:
                {
                    return doc.create_unsigned_integer(*bytes, name);
                }
                case schema::EPrimitive::u32:
                {
                    return doc.create_unsigned_integer(read_scalar<std::uint32_t>(bytes), name);
                }
                case schema::EPrimitive::u64:
                {
                    return doc.create_unsigned_integer(read_scalar<std::uint64_t>(bytes), name);
                }
                case schema::EPrimitive::i32:
                {
                    return doc.create_signed_integer(read_scalar<std::int32_t>(bytes), name);
                }
                default:
                {
                    return {};
                }
            }
        }
        case schema::ECategory::enumeration:
        {
            schema::SScalar scalar;
            scalar.value.unsigned_value = read_scalar<std::uint32_t>(bytes);
            schema::SLabel label;
            if (!types.label(types.first_label_for_value(type, scalar), label))
            {
                return {};
            }
            return doc.create_string(types.name(label.name), name);
        }
        case schema::ECategory::structure:
        {
            const CNodeKey value = doc.create_array(name);
            for (std::uint32_t n = 0u; n < layout.count; ++n)
            {
                schema::SMember member;
                if (!types.member(types.member_at(type, n), member) ||
                    !child(doc, value, logical_value(doc, types, member.type, (bytes + member.offset), text)).is_valid())
                {
                    return {};
                }
            }
            return value;
        }
        case schema::ECategory::bit_structure:
        {
            const std::uint32_t bits = read_scalar<std::uint32_t>(bytes);
            const CNodeKey value = doc.create_array(name);
            for (std::uint32_t n = 0u; n < layout.count; ++n)
            {
                schema::SField field;
                if (!types.field(types.field_at(type, n), field) ||
                    !child(doc, value, doc.create_boolean((bits & field.mask) != 0u)).is_valid())
                {
                    return {};
                }
            }
            return value;
        }
        case schema::ECategory::text:
        {
            const std::int32_t id = read_scalar<schema::STextReference>(bytes).string_value_id;
            if (id < 0)
            {
                const CNodeKey value = doc.create_object(name);
                return child(doc, value, doc.create_boolean(true, CStringView{ "absent" })).is_valid() ? value : CNodeKey{};
            }
            if (id && !text.is_valid_id(id))
            {
                return {};
            }
            return doc.create_string(id ? text.view(id) : CStringView{ "" }, name);
        }
        case schema::ECategory::span:
        {
            const schema::SSpanReference range = read_scalar<schema::SSpanReference>(bytes);
            const CNodeKey value = doc.create_object(name);
            if (!range.count)
            {
                const CStringView marker{ (range.collection_id < 0) ? "absent" : "empty" };
                return child(doc, value, doc.create_boolean(true, marker)).is_valid() ? value : CNodeKey{};
            }
            schema::SType element;
            if (!types.type(layout.element_or_storage, element))
            {
                return {};
            }
            for (const reports::SCollectionName& collection : k_collections)
            {
                if (!(types.name(element.name) == CStringView{ collection.type }))
                {
                    continue;
                }
                if (!child(doc, value, doc.create_string(CStringView{ collection.name }, CStringView{ "collection" })).is_valid() ||
                    !child(doc, value, doc.create_signed_integer(range.first, CStringView{ "first" })).is_valid() ||
                    !child(doc, value, doc.create_unsigned_integer(range.count, CStringView{ "count" })).is_valid())
                {
                    return {};
                }
                return value;
            }
            return {};
        }
        default:
        {
            return {};
        }
    }
}

struct SRows
{
    template<typename T>
    explicit SRows(const TPodVector<T>& rows) noexcept :
        bytes{ reinterpret_cast<const std::uint8_t*>(rows.data()) }, count{ rows.size() }, stride{ sizeof(T) } {}

    const std::uint8_t* bytes;
    std::size_t count, stride;
};

bool SReportCandidate::compact_list(const std::size_t index,
    TPodVector<platform_report_v1::PlatformDisplayModeValue>& values) noexcept
{
    using namespace platform_report_v1;
    auto& list = catalogues[index];
    if (!list.modes.count) return true;
    if ((list.modes.first < 0) || (static_cast<std::size_t>(list.modes.first) > modes.size()) ||
        (list.modes.count > (modes.size() - static_cast<std::size_t>(list.modes.first))))
    {
        return false;
    }
    PlatformDisplayModeValue* const begin = modes.data() + list.modes.first;
    PlatformDisplayModeValue* const end = begin + list.modes.count;
    std::sort(begin, end, [](const auto& a, const auto& b) noexcept { return reports::compare_modes(a, b) < 0; });
    const auto* const unique = std::unique(begin, end,
        [](const auto& a, const auto& b) noexcept { return reports::compare_modes(a, b) == 0; });
    list.modes.count = static_cast<std::uint32_t>(unique - begin);
    for (std::size_t previous = 0u; previous < index; ++previous)
    {
        const PlatformModeCatalogue& prior = catalogues[previous];
        if ((prior.modes.count == list.modes.count) && reports::same_mode_context(prior, list) &&
            (std::memcmp((values.data() + prior.modes.first), begin, (list.modes.count * sizeof(*begin))) == 0))
        {
            list.modes = prior.modes;
            return true;
        }
    }
    list.modes.first = static_cast<std::int32_t>(values.size());
    return values.push_back(begin, list.modes.count);
}

bool CReportAuthor::begin(const SReportCandidate& candidate, const schema::CResolvedTypes& types) noexcept
{
    CLiveDocument& doc = m_document;
    if (!doc.initialise()) return false;
    const CNodeKey instances = object(doc, doc.root(), "instances");
    const CNodeKey group = object(doc, instances, "PlatformReportHeader");
    const CNodeKey report = object(doc, group, "report");
    const auto header_type = types.find_type(CStringView{ "PlatformReportHeader" });
    if (!child(doc, report, logical_value(doc, types, header_type, reinterpret_cast<const std::uint8_t*>(&candidate.header),
        candidate.text, CStringView{ "declaration" })).is_valid())
    {
        return false;
    }
    m_data = object(doc, doc.root(), "data");
    return m_data.is_valid();
}

bool CReportAuthor::append_batch(const SReportCandidate& candidate, const schema::CResolvedTypes& types) noexcept
{
    const SRows tables[]{ SRows{ candidate.adapters }, SRows{ candidate.sources }, SRows{ candidate.displays },
        SRows{ candidate.paths }, SRows{ candidate.catalogues }, SRows{ candidate.modes }, SRows{ candidate.identities },
        SRows{ candidate.bytes }, SRows{ candidate.queries } };
    static_assert(std::extent_v<decltype(tables)> == std::extent_v<decltype(k_collections)>);
    if (finished()) return true;
    const SRows& rows = tables[m_table];
    if (rows.count)
    {
        const auto type = types.find_type(CStringView{ k_collections[m_table].type });
        if (!m_ordinal)
        {
            schema::SType layout;
            if (!types.type(type, layout) || (layout.size != rows.stride))
            {
                return false;
            }
            const CNodeKey group = object(m_document, m_data, k_collections[m_table].type);
            const CNodeKey entry = object(m_document, group, k_collections[m_table].name);
            m_array = child(m_document, entry, m_document.create_array(CStringView{ "data" }));
            if (!m_array.is_valid()) return false;
        }
        const std::size_t limit = std::min(rows.count, (m_ordinal + 8u));
        while (m_ordinal < limit)
        {
            const CNodeKey value = logical_value(m_document, types, type,
                (rows.bytes + (m_ordinal * rows.stride)), candidate.text);
            if (!child(m_document, m_array, value).is_valid())
            {
                return false;
            }
            ++m_ordinal;
        }
    }
    if (m_ordinal == rows.count)
    {
        ++m_table;
        m_ordinal = 0u;
    }
    return true;
}

}   //  namespace platform::runtime
