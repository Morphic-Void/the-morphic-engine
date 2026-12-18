
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    report_candidate.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    18 Nov 26
//
//  Authors typed report values and passes logical text and named spans to the schema baker.

#include "runtime/report_candidate.hpp"
#include "schema/document/data_reconstruction.hpp"
#include "schema/values/reference_value.hpp"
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

//  Only the capture knows the local strings, sentinels and span targets.
//  The synchronous decoder creates a new detached literal on every call.
struct SReportReferences
{
    const schema::CResolvedTypes& types;
    const CStableStrings& text;

    static CNodeKey decode(void* const context, CLiveDocument& doc, const schema::CTypesIndex type,
        const std::uint8_t* const bytes, const CStringView& name, schema::EReason& reason) noexcept
    {
        const SReportReferences& source = *static_cast<const SReportReferences*>(context);
        schema::SType layout;
        reason = schema::EReason::invalid_input;
        if (!source.types.type(type, layout)) return {};
        CNodeKey result;
        if (layout.category == schema::ECategory::text)
        {
            schema::STextReference value;
            std::memcpy(&value, bytes, sizeof(value));
            const std::int32_t id = value.string_value_id;
            if ((id > 0) && !source.text.is_valid_id(id))
            {
                return {};
            }
            result = (id < 0) ? schema::write_reference(doc, schema::EReferenceMarker::absent, name) :
                schema::write_reference(doc, (id ? source.text.view(id) : CStringView{ "" }), name);
        }
        else if (layout.category == schema::ECategory::span)
        {
            schema::SSpanReference range;
            std::memcpy(&range, bytes, sizeof(range));
            if (!range.count)
            {
                const schema::EReferenceMarker marker = (range.collection_id < 0) ?
                    schema::EReferenceMarker::absent : schema::EReferenceMarker::empty;
                result = schema::write_reference(doc, marker, name);
            }
            else
            {
                schema::SType element;
                if (!source.types.type(layout.element_or_storage, element))
                {
                    return {};
                }
                const CStringView target = source.types.name(element.name);
                const char* collection = nullptr;
                for (const reports::SCollection& entry : k_collections)
                {
                    if (target == CStringView{ entry.type })
                    {
                        collection = entry.name;
                        break;
                    }
                }
                if (!collection) return {};
                result = schema::write_reference(doc, CStringView{ collection }, range.first, range.count, name);
            }
        }
        else return {};
        reason = result ? schema::EReason::none : schema::EReason::allocation_failed;
        return result;
    }
};

struct SRows
{
    template<typename T>
    SRows(const reports::TCollection<T>& target, const TPodVector<T>& rows) noexcept :
        collection{ target }, bytes{ reinterpret_cast<const std::uint8_t*>(rows.data()) },
        count{ rows.size() }, stride{ sizeof(T) }, alignment{ alignof(T) }
    {
        static_assert(std::is_standard_layout_v<T> && std::is_trivially_copyable_v<T>);
    }

    const reports::SCollection& collection;
    const std::uint8_t* bytes;
    std::size_t count, stride, alignment;
};

bool SReportCandidate::compact_list(const std::size_t index,
    TPodVector<platform_report_v1::PlatformDisplayModeValue>& values) noexcept
{
    using namespace platform_report_v1;
    auto& list = catalogues[index];
    if (!list.modes.count)
    {
        return !list.active_ordinal && !list.preferred.count &&
            (((index + 1u) < catalogues.size()) || preferred.resize(compact_preferred));
    }
    if ((list.modes.first < 0) || (static_cast<std::size_t>(list.modes.first) > modes.size()) ||
        (list.modes.count > (modes.size() - static_cast<std::size_t>(list.modes.first))))
    {
        return false;
    }
    PlatformDisplayModeValue* const begin = modes.data() + list.modes.first;
    PlatformDisplayModeValue* const end = begin + list.modes.count;
    // Ordinals are one-based within this catalogue. Save the referenced
    // values before sorting so a duplicate maps to its surviving row.
    TPodVector<PlatformDisplayModeValue> references;
    if ((list.active_ordinal > list.modes.count) || (list.preferred.count > list.modes.count) ||
        (list.preferred.first < 0) || (static_cast<std::size_t>(list.preferred.first) > preferred.size()) ||
        (list.preferred.count > (preferred.size() - static_cast<std::size_t>(list.preferred.first))) ||
        (list.preferred.count && (static_cast<std::uint32_t>(list.preferred.first) < compact_preferred)))
    {
        return false;
    }
    const PlatformDisplayModeValue active = list.active_ordinal ? begin[list.active_ordinal - 1u] : PlatformDisplayModeValue{};
    for (std::uint32_t i = 0u; i < list.preferred.count; ++i)
    {
        const std::uint32_t ordinal = preferred[list.preferred.first + i].ordinal;
        if (!ordinal || (ordinal > list.modes.count) || !references.push_back(begin[ordinal - 1u]))
        {
            return false;
        }
    }
    std::sort(begin, end, [](const auto& a, const auto& b) noexcept { return reports::compare_modes(a, b) < 0; });
    const auto* const unique = std::unique(begin, end,
        [](const auto& a, const auto& b) noexcept { return reports::compare_modes(a, b) == 0; });
    list.modes.count = static_cast<std::uint32_t>(unique - begin);
    const auto ordinal_of = [&](const PlatformDisplayModeValue& value) noexcept
    {
        const auto* const match = std::lower_bound(begin, (begin + list.modes.count), value,
            [](const auto& a, const auto& b) noexcept { return reports::compare_modes(a, b) < 0; });
        return static_cast<std::uint32_t>(match - begin) + 1u;
    };
    if (list.active_ordinal) list.active_ordinal = ordinal_of(active);
    if (references.size())
    {
        PlatformModeReference* const first = preferred.data() + compact_preferred;
        for (std::size_t i = 0u; i < references.size(); ++i) first[i].ordinal = ordinal_of(references[i]);
        std::sort(first, (first + references.size()), [](const auto a, const auto b) noexcept { return a.ordinal < b.ordinal; });
        const auto* const last = std::unique(first, (first + references.size()),
            [](const auto a, const auto b) noexcept { return a.ordinal == b.ordinal; });
        list.preferred.first = static_cast<std::int32_t>(compact_preferred);
        list.preferred.count = static_cast<std::uint32_t>(last - first);
        compact_preferred += list.preferred.count;
    }
    if (((index + 1u) == catalogues.size()) && !preferred.resize(compact_preferred))
    {
        return false;
    }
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
    using Header = platform_report_v1::PlatformReportHeader;
    static_assert(std::is_standard_layout_v<Header> && std::is_trivially_copyable_v<Header>);
    const Header& header = candidate.header;
    static constexpr char header_name[] = "PlatformReportHeader";
    const CNodeKey group = object(doc, instances, header_name);
    const CNodeKey report = object(doc, group, "report");
    const schema::CTypesIndex type = types.find_type(CStringView{ header_name });
    SReportReferences source{ types, candidate.text };
    const schema::detail::SReferenceDecoding references{ &source, &SReportReferences::decode };
    const CByteConstView record{ reinterpret_cast<const std::uint8_t*>(&header), sizeof(Header), alignof(Header) };
    const CNodeKey value = schema::detail::write_positional_record(doc, types, type, record, &references, CStringView{ "declaration" });
    if (!child(doc, report, value).is_valid())
    {
        return false;
    }
    m_data = object(doc, doc.root(), "data");
    return m_data.is_valid();
}

bool CReportAuthor::append_batch(const SReportCandidate& candidate, const schema::CResolvedTypes& types) noexcept
{
    const SRows tables[]{
#define MV_PLATFORM_COLLECTION(field, record, name, policy) { reports::collections::field, candidate.field },
#include "framework/platform/report_collections.def"
#undef MV_PLATFORM_COLLECTION
    };
    if (finished()) return true;
    const SRows& rows = tables[m_table];
    if (rows.count)
    {
        const schema::CTypesIndex type = types.find_type(CStringView{ rows.collection.type });
        if (!m_ordinal)
        {
            const CNodeKey group = object(m_document, m_data, rows.collection.type);
            const CNodeKey entry = object(m_document, group, rows.collection.name);
            m_array = child(m_document, entry, m_document.create_array(CStringView{ "data" }));
            if (!m_array.is_valid()) return false;
        }
        SReportReferences source{ types, candidate.text };
        const schema::detail::SReferenceDecoding references{ &source, &SReportReferences::decode };
        const std::size_t limit = std::min(rows.count, (m_ordinal + 8u));
        while (m_ordinal < limit)
        {
            const CByteConstView record{ (rows.bytes + (m_ordinal * rows.stride)), rows.stride, rows.alignment };
            const CNodeKey value = schema::detail::write_positional_record(m_document, types, type, record, &references);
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
