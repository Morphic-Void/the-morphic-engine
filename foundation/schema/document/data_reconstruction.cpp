
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    data_reconstruction.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    19 Oct 26
//
//  Complete value construction for generated records and section-only bulk import.

#include "schema/document/data_reconstruction.hpp"
#include "schema/reference_types.hpp"
#include "schema/values/reference_value.hpp"
#include "schema/values/value_codec.hpp"
#include "data_model/document_copy.hpp"

namespace schema::detail
{

enum class ECompoundShape { named, positional };

class CCompleteValueWriter
{
public:
    CCompleteValueWriter(CLiveDocument& document, const CResolvedTypes& schema, const ECompoundShape shape,
        const SReferenceDecoding* const references, const unsigned depth_limit) noexcept :
        m_document(document), m_schema(schema), m_shape(shape), m_references(references), m_depth_limit(depth_limit) {}

    [[nodiscard]] CNodeKey value(const CTypesIndex type, const std::uint8_t* const bytes, const std::size_t extent,
        const CStringView& name, const bool in_array, const unsigned depth, const std::size_t record_alignment = 0u) noexcept;
    [[nodiscard]] EReason reason() const noexcept { return m_reason; }

private:
    [[nodiscard]] CNodeKey scalar(const CTypesIndex type, const std::uint64_t bits,
        const unsigned width, const CStringView& name) noexcept;
    [[nodiscard]] CNodeKey fail(const EReason reason) noexcept
    {
        m_reason = reason;
        return {};
    }

    CLiveDocument& m_document;
    const CResolvedTypes& m_schema;
    const ECompoundShape m_shape;
    const SReferenceDecoding* const m_references;
    const unsigned m_depth_limit;
    EReason m_reason{};
};

CNodeKey CCompleteValueWriter::scalar(const CTypesIndex type, const std::uint64_t bits,
    const unsigned width, const CStringView& name) noexcept
{
    EScalarDecodeReason decoded;
    const CNodeKey result = decode_document_scalar(m_document, m_schema, type, bits, width, name, decoded);
    if (!result)
    {
        m_reason = (decoded == EScalarDecodeReason::invalid_type) ? EReason::invalid_layout :
            ((decoded == EScalarDecodeReason::unrepresentable_value) ? EReason::invalid_input : EReason::allocation_failed);
    }
    return result;
}

CNodeKey CCompleteValueWriter::value(const CTypesIndex type, const std::uint8_t* const bytes, const std::size_t extent,
    const CStringView& name, const bool in_array, const unsigned depth, const std::size_t record_alignment) noexcept
{
    if (depth >= m_depth_limit)
    {
        return fail(EReason::invalid_range);
    }
    SType layout;
    if ((depth >= document_limits::k_max_recursion_depth) || !m_schema.type(type, layout))
    {
        return fail(EReason::invalid_layout);
    }
    if ((layout.size > extent) || (layout.size && !bytes))
    {
        return fail(EReason::invalid_range);
    }
    if (record_alignment && ((layout.category != ECategory::structure) || (layout.size != extent) ||
        (layout.stride != extent) || (layout.alignment != record_alignment)))
    {
        return fail(EReason::invalid_layout);
    }
    const std::size_t size = static_cast<std::size_t>(layout.size);
    if ((layout.category == ECategory::text) || (layout.category == ECategory::span))
    {
        const std::size_t expected = (layout.category == ECategory::text) ? sizeof(STextReference) : sizeof(SSpanReference);
        if (!m_references || !m_references->decode || (size != expected))
        {
            return fail(EReason::invalid_layout);
        }
        return m_references->decode(m_references->context, m_document, type, bytes, name, m_reason);
    }
    if ((layout.category == ECategory::primitive) || (layout.category == ECategory::enumeration))
    {
        return scalar(type, read_scalar_bits(bytes, size), static_cast<unsigned>(size << 3u), name);
    }

    //  Named reconstruction keeps anonymous one-member compounds positional.
    const bool positional = ((m_shape == ECompoundShape::positional) || (in_array && (layout.count == 1u))) &&
        ((layout.category == ECategory::structure) || (layout.category == ECategory::bit_structure));
    const bool array = (layout.category == ECategory::array) || positional;
    const CNodeKey result = array ? m_document.create_array(name) : m_document.create_object(name);
    if (!result) return fail(EReason::allocation_failed);
    for (std::uint32_t index = 0u; index < layout.count; ++index)
    {
        CNodeKey child;
        if (layout.category == ECategory::structure)
        {
            SMember member;
            if (!m_schema.member(m_schema.member_at(type, index), member))
            {
                m_reason = EReason::invalid_layout;
            }
            else if ((member.offset > size) || (member.size > (size - member.offset)))
            {
                m_reason = EReason::invalid_range;
            }
            else
            {
                child = value(member.type, (bytes ? (bytes + member.offset) : nullptr), static_cast<std::size_t>(member.size),
                    (positional ? CStringView{} : m_schema.name(member.name)), positional, (depth + 1u));
            }
        }
        else if (layout.category == ECategory::array)
        {
            //  Resolved stride and count are each bounded to 32 bits.
            const std::uint64_t offset = layout.stride * index;
            if ((offset > size) || (layout.stride > (size - offset)))
            {
                m_reason = EReason::invalid_range;
            }
            else
            {
                child = value(layout.element_or_storage, (bytes ? (bytes + offset) : nullptr),
                    static_cast<std::size_t>(layout.stride), {}, true, (depth + 1u));
            }
        }
        else if (layout.category == ECategory::bit_structure)
        {
            SField field;
            if (!m_schema.field(m_schema.field_at(type, index), field))
            {
                m_reason = EReason::invalid_layout;
            }
            else if ((depth + 1u) >= m_depth_limit)
            {
                m_reason = EReason::invalid_range;
            }
            else
            {
                const std::uint64_t bits = (read_scalar_bits(bytes, size) & field.mask) >> field.shift;
                child = scalar(field.type, bits, field.width, (positional ? CStringView{} : m_schema.name(field.name)));
            }
        }
        else
        {
            m_reason = EReason::invalid_layout;
        }
        //  Every branch creates a fresh subtree. Construction append takes
        //  ownership, including disposal of a detached child on failure.
        if (!child || !document_translation::detail::CDocumentConstruction::append(m_document, result, child))
        {
            (void)m_document.erase(result);
            return fail((m_reason == EReason::none) ? EReason::allocation_failed : m_reason);
        }
    }
    return result;
}

CNodeKey write_positional_record(CLiveDocument& document, const CResolvedTypes& schema,
    const CTypesIndex type, const CByteConstView record, const SReferenceDecoding* const references,
    const CStringView& name, const unsigned depth_limit) noexcept
{
    if (!record.is_ready()) return {};
    CCompleteValueWriter writer{ document, schema, ECompoundShape::positional, references, depth_limit };
    return writer.value(type, record.data(), record.size(), name, false, 0u, record.align());
}

static EBulkDataLoadReason bulk_failure(const EReason reason) noexcept
{
    switch (reason)
    {
        case EReason::invalid_layout: return EBulkDataLoadReason::incompatible_schema;
        case EReason::invalid_range: return EBulkDataLoadReason::invalid_range;
        case EReason::invalid_input: return EBulkDataLoadReason::unrepresentable_value;
        default: return EBulkDataLoadReason::allocation_failed;
    }
}

bool reconstruct_bulk_records(CLiveDocument& document, const CResolvedTypes& schema,
    const CNodeKey entry, const CTypesIndex type, const std::uint8_t* const bytes,
    const std::uint32_t count, EBulkDataLoadReason& reason, const unsigned depth_limit) noexcept
{
    reason = EBulkDataLoadReason::none;
    SType layout;
    if (!schema.type(type, layout))
    {
        reason = EBulkDataLoadReason::incompatible_schema;
        return false;
    }

    //  Every explicit record needs at least one node; reject impossible expansions before traversal.
    if ((layout.size && (!bytes || (count > (SIZE_MAX / layout.size)))) ||
        (count > static_cast<std::uint32_t>(INT32_MAX)) ||
        (count > (memory::k_byte_size_ceiling / sizeof(CLiveNode))))
    {
        reason = EBulkDataLoadReason::invalid_range;
        return false;
    }
    const CNodeKey array = document.create_array(CStringView{ "data" });
    if (!document_translation::detail::CDocumentConstruction::append(document, entry, array))
    {
        reason = EBulkDataLoadReason::allocation_failed;
        return false;
    }
    CCompleteValueWriter writer{ document, schema, ECompoundShape::named, nullptr, depth_limit };
    for (std::uint32_t ordinal = 0u; ordinal < count; ++ordinal)
    {
        const std::uint8_t* const original = layout.size ? (bytes + (layout.size * ordinal)) : nullptr;
        const CNodeKey item = writer.value(type, original, static_cast<std::size_t>(layout.size), {}, true, 0u);
        if (!item || !document_translation::detail::CDocumentConstruction::append(document, array, item))
        {
            reason = bulk_failure(writer.reason());
            return false;
        }
        SValueDiagnostic error;
        bool matches{};
        CValueWorkBudget work_budget = CValueWorkBudget::unbounded();
        if (!check_value(work_budget, schema, CDocumentRead{ document }, type, SOccurrence{ item },
            original, static_cast<std::size_t>(layout.size), EConstructionMode::complete_bulk_data, matches, error) || !matches)
        {
            reason = value_failure(error, EBulkDataLoadReason::unrepresentable_value);
            return false;
        }
    }
    return true;
}

}   // namespace schema::detail
