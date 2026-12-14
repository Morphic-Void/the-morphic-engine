
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_pipeline_artifact.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    09 Dec 26
//
//  Exact fixed interfaces and a bounded copy that removes only GOOGLE metadata.

#include "runtime/vulkan/pipeline/vulkan_pipeline_artifact.hpp"
#define SPV_ENABLE_UTILITY_CODE
#include "runtime/shader/shader_reflection_spirv.hpp"
#include <charconv>
#include <cstring>
#include <initializer_list>

namespace rendering::vulkan
{

bool SPipelinePhysical::operator==(const SPipelinePhysical& other) const noexcept
{
    return (stage == other.stage) && (inputs == other.inputs) && (outputs == other.outputs) &&
        (vertex_signed == other.vertex_signed) && (position_invariant == other.position_invariant) &&
        (resources == other.resources) && (set == other.set) && (binding == other.binding) &&
        (scalar_width == other.scalar_width) && (scalar_signed == other.scalar_signed) &&
        (offset == other.offset) && (stride == other.stride) &&
        (local_x == other.local_x) && (local_y == other.local_y) && (local_z == other.local_z);
}

static bool equal(const CStringView value, const char* const text) noexcept
{
    return value == CStringView{ text };
}

static std::uint32_t text_identity(const CStringView value) noexcept
{
    std::uint32_t result = 2166136261u;
    for (std::size_t i = 0u; i < value.length(); ++i) result = (result ^ static_cast<std::uint8_t>(value.string()[i])) * 16777619u;
    return result;
}

static bool report_valid(const shader::CShaderCompileReport& report) noexcept
{
    const bool vertex = report.stage == shader::EStage::vertex;
    const bool compute = report.stage == shader::EStage::compute;
    return (report.status == shader::EStatus::success) && (vertex || (report.stage == shader::EStage::pixel) || compute) &&
        (report.stage == report.shader.stage) && (report.options.target == shader::ETarget::vulkan_1_1) &&
        (report.shader.target == report.options.target) && (report.options.features == shader::EFeatures::conventional_32_bit) &&
        (report.options.optimisation == shader::EOptimisation::level_3) && (report.options.debug == shader::EDebug::none) &&
        report.options.warnings_as_errors && equal(report.entry_point.view(),
            compute ? "compute_u32" : (vertex ? "triangle_vs" : "triangle_ps"));
}

static EPipelineArtifact check_compute_physical(const shader::CShaderCompileReport& compilation,
    SPipelinePhysical& physical, SPipelineArtifactDiagnostic& diagnostic) noexcept;

static std::uint32_t child_count(const CLiveDocument& document, const CNodeKey node) noexcept
{
    std::uint32_t count{};
    for (CNodeKey child = document.first_child(node); child.is_valid(); child = document.next_sibling(child))
    {
        if (++count > k_pipeline_schema_visits)
        {
            return UINT32_MAX;
        }
    }
    return count;
}

static bool only_keys(const CLiveDocument& document, const CNodeKey node,
    const std::initializer_list<const char*> allowed) noexcept
{
    if (!node.is_valid()) return false;
    for (CNodeKey child = document.first_child(node); child.is_valid(); child = document.next_sibling(child))
    {
        bool found{};
        for (const char* const key : allowed) found |= document.name(child) == CStringView{ key };
        if (!found) return false;
    }
    return true;
}

static bool text_is(const CLiveDocument& document, const CNodeKey node,
    const char* const key, const char* const expected) noexcept
{
    return document.string_value(document.object_child(node, CStringView{ key })) == CStringView{ expected };
}

static bool decimal(const CLiveDocument& document, const CNodeKey node,
    const char* const key, std::uint32_t& value) noexcept
{
    const CStringView source = document.string_value(document.object_child(node, CStringView{ key }));
    if (!source.length()) return false;
    const char* const end = source.cstring() + source.length();
    const std::from_chars_result parsed = std::from_chars(source.cstring(), end, value);
    return (parsed.ec == std::errc{}) && (parsed.ptr == end);
}

static bool compute_schema_physical(const shader_reflection::CResult& reflection,
    SPipelinePhysical& physical, SPipelineArtifactDiagnostic& diagnostic) noexcept
{
    diagnostic.word = 1u;
    const CLiveDocument& document = reflection.schema()->document();
    const CNodeKey types = document.object_child(document.root(), CStringView{ "types" });
    const CNodeKey interfaces = document.object_child(types, CStringView{ "interfaces" });
    const CNodeKey associations = document.object_child(types, CStringView{ "associations" });
    const CNodeKey component = document.object_child(interfaces, CStringView{ "component" });
    const CNodeKey resources = document.object_child(interfaces, CStringView{ "resources" });
    const CNodeKey inputs = document.object_child(interfaces, CStringView{ "inputs" });
    const CNodeKey outputs = document.object_child(interfaces, CStringView{ "outputs" });
    const CNodeKey root_details = document.object_child(component, CStringView{ "decorations" });
    if ((child_count(document, document.root()) != 1u) || (child_count(document, types) != 2u) ||
        (child_count(document, interfaces) != 7u) || (child_count(document, associations) != 2u) ||
        !only_keys(document, document.root(), { "types" }) ||
        !only_keys(document, types, { "interfaces", "associations" }) ||
        !only_keys(document, component, { "members", "decorations" }) ||
        !only_keys(document, root_details, { "rendering.schema.version", "rendering.interface.kind",
            "rendering.shader.stage", "rendering.shader.entry_point", "rendering.shader.target",
            "rendering.spirv.execution.LocalSize.x", "rendering.spirv.execution.LocalSize.y",
            "rendering.spirv.execution.LocalSize.z" }) || (child_count(document, root_details) != 8u) ||
        !text_is(document, root_details, "rendering.schema.version", "1") ||
        !text_is(document, root_details, "rendering.interface.kind", "component") ||
        !text_is(document, root_details, "rendering.shader.stage", "compute") ||
        !text_is(document, root_details, "rendering.shader.entry_point", "compute_u32") ||
        !text_is(document, root_details, "rendering.shader.target", "vulkan_1_1") ||
        !decimal(document, root_details, "rendering.spirv.execution.LocalSize.x", physical.local_x) ||
        !decimal(document, root_details, "rendering.spirv.execution.LocalSize.y", physical.local_y) ||
        !decimal(document, root_details, "rendering.spirv.execution.LocalSize.z", physical.local_z))
    {
        return false;
    }
    physical.stage = static_cast<std::uint32_t>(shader::EStage::compute);

    diagnostic.word = 2u;
    const CNodeKey component_members = document.object_child(component, CStringView{ "members" });
    if (child_count(document, component_members) != 3u)
    {
        return false;
    }
    CNodeKey component_member = document.first_child(component_members);
    std::uint32_t component_ordinal{};
    for (const char* const name : { "resources", "inputs", "outputs" })
    {
        diagnostic.word = 20u + component_ordinal;
        if (!(document.name(component_member) == CStringView{ name }) ||
            !only_keys(document, component_member, { "type" }) ||
            !text_is(document, component_member, "type", name))
        {
            return false;
        }
        component_member = document.next_sibling(component_member);
        ++component_ordinal;
    }
    diagnostic.word = 3u;
    if (!only_keys(document, resources, { "members", "decorations" }) ||
        !only_keys(document, inputs, { "members", "decorations" }) ||
        !only_keys(document, outputs, { "members", "decorations" }) ||
        !text_is(document, document.object_child(resources, CStringView{ "decorations" }), "rendering.interface.kind", "resources") ||
        !text_is(document, document.object_child(inputs, CStringView{ "decorations" }), "rendering.interface.kind", "inputs") ||
        !text_is(document, document.object_child(outputs, CStringView{ "decorations" }), "rendering.interface.kind", "outputs") ||
        (child_count(document, document.object_child(resources, CStringView{ "decorations" })) != 1u) ||
        (child_count(document, document.object_child(inputs, CStringView{ "decorations" })) != 1u) ||
        (child_count(document, document.object_child(outputs, CStringView{ "decorations" })) != 1u))
    {
        return false;
    }

    diagnostic.word = 4u;
    const CNodeKey resource_members = document.object_child(resources, CStringView{ "members" });
    const CNodeKey input_members = document.object_child(inputs, CStringView{ "members" });
    if ((child_count(document, resource_members) != 1u) ||
        (child_count(document, input_members) != 1u) ||
        child_count(document, document.object_child(outputs, CStringView{ "members" })))
    {
        return false;
    }
    const CNodeKey resource_occurrence = document.first_child(resource_members);
    const CStringView resource_name = document.name(resource_occurrence);
    const CNodeKey resource_details = document.object_child(resource_occurrence, CStringView{ "decorations" });
    std::uint64_t descriptor_count{};
    if (!resource_name.length() ||
        !only_keys(document, resource_occurrence, { "decorations", "type", "count" }) ||
        !(document.string_value(document.object_child(resource_occurrence, CStringView{ "type" })) == resource_name) ||
        !document.unsigned_integer_value(document.object_child(resource_occurrence, CStringView{ "count" }), descriptor_count) ||
        (descriptor_count != 1u) ||
        !only_keys(document, resource_details, { "rendering.vulkan.set", "rendering.vulkan.binding",
            "rendering.source.name" }) ||
        !decimal(document, resource_details, "rendering.vulkan.set", physical.set) ||
        !decimal(document, resource_details, "rendering.vulkan.binding", physical.binding))
    {
        return false;
    }
    diagnostic.word = 5u;
    const CNodeKey resource = document.object_child(associations, resource_name);
    const CNodeKey association_details = document.object_child(resource, CStringView{ "decorations" });
    if (!only_keys(document, resource, { "decorations", "target" }) ||
        !only_keys(document, association_details, { "rendering.resource.kind", "rendering.buffer.interpretation" }) ||
        !text_is(document, association_details, "rendering.resource.kind", "storage_buffer"))
    {
        return false;
    }
    const CNodeKey interpretation = document.object_child(association_details,
        CStringView{ "rendering.buffer.interpretation" });
    if (interpretation.is_valid() &&
        !(document.string_value(interpretation) == CStringView{ "structured" }))
    {
        return false;
    }
    diagnostic.word = 6u;
    const CStringView layout_name = document.string_value(document.object_child(resource, CStringView{ "target" }));
    const CNodeKey layout = document.object_child(interfaces, layout_name);
    const CNodeKey layout_details = document.object_child(layout, CStringView{ "decorations" });
    const CNodeKey layout_members = document.object_child(layout, CStringView{ "members" });
    if (!layout_name.length() || !only_keys(document, layout, { "members", "decorations" }) ||
        !only_keys(document, layout_details, { "rendering.interface.kind", "rendering.source.name" }) ||
        !text_is(document, layout_details, "rendering.interface.kind", "buffer_layout") ||
        (child_count(document, layout_members) != 1u))
    {
        return false;
    }
    diagnostic.word = 7u;
    const CNodeKey region = document.first_child(layout_members);
    const CNodeKey region_details = document.object_child(region, CStringView{ "decorations" });
    if (!(document.name(region) == CStringView{ "elements" }) ||
        !only_keys(document, region, { "type", "decorations" }) ||
        !only_keys(document, region_details, { "rendering.buffer.offset" }) ||
        !decimal(document, region_details, "rendering.buffer.offset", physical.offset))
    {
        return false;
    }
    diagnostic.word = 8u;
    const CStringView sequence_name = document.string_value(document.object_child(region, CStringView{ "type" }));
    const CNodeKey sequence = document.object_child(associations, sequence_name);
    const CNodeKey sequence_details = document.object_child(sequence, CStringView{ "decorations" });
    if (!sequence_name.length() || (sequence_name == resource_name) ||
        !only_keys(document, sequence, { "decorations", "target" }) ||
        !only_keys(document, sequence_details, { "rendering.sequence.kind", "rendering.sequence.stride" }) ||
        !text_is(document, sequence_details, "rendering.sequence.kind", "runtime") ||
        !text_is(document, sequence, "target", "u32") ||
        !decimal(document, sequence_details, "rendering.sequence.stride", physical.stride))
    {
        return false;
    }
    physical.resources = 1u;
    physical.scalar_width = 32u;

    diagnostic.word = 9u;
    const CNodeKey system = document.first_child(input_members);
    const CStringView group_name = document.string_value(document.object_child(system, CStringView{ "type" }));
    const CNodeKey group = document.object_child(interfaces, group_name);
    const CNodeKey group_details = document.object_child(group, CStringView{ "decorations" });
    const CNodeKey group_members = document.object_child(group, CStringView{ "members" });
    if (!(document.name(system) == CStringView{ "system_values" }) ||
        !only_keys(document, system, { "type" }) || !group_name.length() ||
        !only_keys(document, group, { "members", "decorations" }) ||
        !only_keys(document, group_details, { "rendering.interface.kind", "rendering.interface.domain" }) ||
        !text_is(document, group_details, "rendering.interface.kind", "value_group") ||
        !text_is(document, group_details, "rendering.interface.domain", "system") ||
        (child_count(document, group_members) != 1u))
    {
        return false;
    }
    diagnostic.word = 10u;
    const CNodeKey value = document.first_child(group_members);
    const CStringView value_name = document.name(value);
    const CNodeKey value_details = document.object_child(value, CStringView{ "decorations" });
    const CStringView vector_name = document.string_value(document.object_child(value, CStringView{ "type" }));
    const CNodeKey vector = document.object_child(interfaces, vector_name);
    const CNodeKey vector_members = document.object_child(vector, CStringView{ "members" });
    const CNodeKey vector_details = document.object_child(vector, CStringView{ "decorations" });
    if (!value_name.length() ||
        !only_keys(document, value, { "type", "decorations" }) ||
        !only_keys(document, value_details, { "rendering.spirv.builtin", "rendering.hlsl.semantic",
            "rendering.source.name" }) ||
        !text_is(document, value_details, "rendering.spirv.builtin", "GlobalInvocationId") ||
        !vector_name.length() || !only_keys(document, vector, { "members", "decorations" }) ||
        !only_keys(document, vector_details, { "rendering.shape.kind" }) ||
        !text_is(document, vector_details, "rendering.shape.kind", "vector") ||
        (child_count(document, vector_members) != 1u))
    {
        return false;
    }
    diagnostic.word = 11u;
    const CNodeKey element = document.first_child(vector_members);
    std::uint64_t element_count{};
    if (!(document.name(element) == CStringView{ "element" }) ||
        !only_keys(document, element, { "type", "count" }) ||
        !text_is(document, element, "type", "u32") ||
        !document.unsigned_integer_value(document.object_child(element, CStringView{ "count" }), element_count) ||
        (element_count != 3u) || (physical.set != 0u) || (physical.binding != 0u) ||
        (physical.offset != 0u) || (physical.stride != 4u) ||
        (physical.local_x != 64u) || (physical.local_y != 1u) || (physical.local_z != 1u))
    {
        return false;
    }
    physical.inputs = 1u;
    return true;
}

// Meter the source before resolution, then charge every repeated semantic visit.
// Reflection has already validated the schema; these are this recipe's smaller bounds.
static bool bounded_document(const schema::CSchemaDocumentQuery& query, const schema::CSchemaHandle node,
    const std::uint32_t depth, std::uint32_t& visits) noexcept
{
    if ((depth > k_pipeline_schema_depth) || (++visits > k_pipeline_schema_visits))
    {
        return false;
    }
    for (schema::CSchemaHandle child = query.first_child(node); child; child = query.next_sibling(child))
    {
        if (!bounded_document(query, child, (depth + 1u), visits))
        {
            return false;
        }
    }
    return true;
}

class CPhysical final
{
public:
    CPhysical(const schema::CResolvedTypes& types, SPipelineArtifactDiagnostic& diagnostic,
        const std::uint32_t visits) noexcept : m_types{ types }, m_diagnostic{ diagnostic }, m_visits{ visits } {}
    bool charge() noexcept
    {
        if (++m_visits <= k_pipeline_schema_visits)
        {
            return true;
        }
        m_diagnostic.outcome = EPipelineArtifact::limit;
        return false;
    }
    bool metadata(const schema::CTypesIndex owner, const char* const key, const char* const expected) noexcept
    {
        schema::SDecoration value;
        m_diagnostic.field = text_identity(CStringView{ key });
        m_diagnostic.expected = text_identity(CStringView{ expected });
        m_diagnostic.actual = 0u;
        if (!charge() || !m_types.find_decoration(owner, CStringView{ key }, value))
        {
            return false;
        }
        m_diagnostic.actual = text_identity(value.value);
        return equal(value.value, expected);
    }
    bool header(const schema::CTypesIndex owner, const std::uint32_t kind) noexcept
    {
        const bool root = (kind == 0u) || (kind == 4u);
        std::uint32_t bits{};
        schema::SDecoration value;
        for (bool present = m_types.first_decoration(owner, value); present; present = m_types.next_decoration(value.source, value))
        {
            if (!charge()) return false;
            std::uint32_t bit{};
            if (((kind <= 2u) || root) && equal(value.key, "rendering.interface.kind")) bit = 1u;
            else if ((kind == 2u) && equal(value.key, "rendering.interface.domain")) bit = 2u;
            else if (root && equal(value.key, "rendering.schema.version")) bit = 2u;
            else if (root && equal(value.key, "rendering.shader.stage")) bit = 4u;
            else if (root && equal(value.key, "rendering.shader.entry_point")) bit = 8u;
            else if (root && equal(value.key, "rendering.shader.target")) bit = 16u;
            else if ((kind == 4u) && equal(value.key, "rendering.spirv.execution.OriginUpperLeft") && equal(value.value, "true")) bit = 32u;
            if (!bit || (bits & bit))
            {
                m_diagnostic.field = text_identity(value.key);
                m_diagnostic.expected = 0u;
                m_diagnostic.actual = text_identity(value.value);
                return false;
            }
            bits |= bit;
        }
        return bits == (root ? ((kind == 4u) ? 63u : 31u) : ((kind == 1u) ? 1u : ((kind == 2u) ? 3u : 0u)));
    }
    bool decorations(const schema::CTypesIndex owner, const std::uint32_t kind, std::uint32_t& bits) noexcept
    {
        schema::SDecoration value;
        bool present = m_types.first_decoration(owner, value);
        while (present)
        {
            if (!charge()) return false;
            std::uint32_t bit{};
            if (equal(value.key, "rendering.source.name") || equal(value.key, "rendering.hlsl.semantic") ||
                equal(value.key, "rendering.hlsl.user_type"))
            {
                // Descriptive strings never select a physical identity.
            }
            else if ((kind == 0u) && equal(value.key, "rendering.spirv.builtin") && equal(value.value, "VertexIndex")) bit = 1u;
            else if ((kind == 1u) && equal(value.key, "rendering.spirv.builtin") && equal(value.value, "Position")) bit = 1u;
            else if ((kind == 1u) && equal(value.key, "rendering.spirv.decoration.Invariant") && equal(value.value, "true")) bit = 2u;
            else if ((kind >= 2u) && (kind <= 3u) && equal(value.key, "rendering.vulkan.location") && equal(value.value, "0")) bit = 1u;
            else if ((kind >= 2u) && (kind <= 3u) && equal(value.key, "rendering.vulkan.component") && equal(value.value, "0")) bit = 4u;
            else if ((kind == 3u) && equal(value.key, "rendering.vulkan.index") && equal(value.value, "0")) bit = 8u;
            else if ((kind == 4u) && equal(value.key, "rendering.shape.kind") && equal(value.value, "vector")) bit = 1u;
            else
            {
                m_diagnostic.field = text_identity(value.key);
                m_diagnostic.expected = 0u;
                m_diagnostic.actual = text_identity(value.value);
                return false;
            }
            if (bits & bit) return false;
            bits |= bit;
            present = m_types.next_decoration(value.source, value);
        }
        return true;
    }
    bool shape(const schema::CTypesIndex declaration, const std::uint32_t kind, SPipelinePhysical& physical) noexcept
    {
        if (!charge()) return false;
        schema::SType scalar;
        if ((kind == 0u) || (kind == 2u))
        {
            if (!m_types.type(declaration, scalar) || (scalar.category != schema::ECategory::primitive))
            {
                return false;
            }
            if (!header(declaration, 3u)) return false;
            m_diagnostic.field = text_identity(CStringView{ "scalar.primitive" });
            m_diagnostic.expected = static_cast<std::uint32_t>((kind == 2u) ? schema::EPrimitive::f32 : schema::EPrimitive::u32);
            m_diagnostic.actual = static_cast<std::uint32_t>(scalar.primitive);
            if (kind == 2u)
            {
                return scalar.primitive == schema::EPrimitive::f32;
            }
            physical.vertex_signed = scalar.primitive == schema::EPrimitive::i32;
            return physical.vertex_signed || (scalar.primitive == schema::EPrimitive::u32);
        }
        schema::SInterface vector;
        schema::SInterfaceMember element;
        std::uint32_t bits{};
        if (!m_types.interface_info(declaration, vector) || (vector.count != 1u) ||
            !decorations(declaration, 4u, bits) || (bits != 1u) ||
            !m_types.interface_member(m_types.interface_member_at(declaration, 0u), element) || (element.count != 4u) ||
            !m_types.type(element.declaration, scalar) || (scalar.category != schema::ECategory::primitive) ||
            (scalar.primitive != schema::EPrimitive::f32))
        {
            return false;
        }
        bits = 0u;
        return decorations(m_types.interface_member_at(declaration, 0u), 5u, bits);
    }
    bool direction(const schema::CTypesIndex declaration, const bool vertex, const bool output,
        SPipelinePhysical& physical) noexcept
    {
        schema::SInterface direction;
        const std::uint32_t expected_count = (vertex && output) ? 2u : 1u;
        if (!charge() || !m_types.interface_info(declaration, direction) || !direction.count ||
            (direction.count > expected_count))
        {
            return false;
        }
        std::uint32_t seen{}, total{};
        for (std::uint32_t group = 0u; group < direction.count; ++group)
        {
            m_diagnostic.group = group;
            schema::SInterfaceMember member;
            schema::SInterface values;
            if (!charge() || !m_types.interface_member(m_types.interface_member_at(declaration, group), member) ||
                (member.count != 1u) || !header(m_types.interface_member_at(declaration, group), 3u) ||
                !header(member.declaration, 2u) || !metadata(member.declaration, "rendering.interface.kind", "value_group") ||
                !m_types.interface_info(member.declaration, values) || !values.count ||
                (values.count > (expected_count - total)))
            {
                return false;
            }
            const schema::CTypesIndex group_id = member.declaration;
            for (std::uint32_t occurrence = 0u; occurrence < values.count; ++occurrence)
            {
                m_diagnostic.member = occurrence;
                const schema::CTypesIndex value_id = m_types.interface_member_at(group_id, occurrence);
                if (!charge() || !m_types.interface_member(value_id, member) || (member.count != 1u))
                {
                    return false;
                }
                schema::SDecoration builtin;
                const bool system = m_types.find_decoration(value_id, CStringView{ "rendering.spirv.builtin" }, builtin);
                const std::uint32_t kind = vertex ? (output ? (system ? 1u : 2u) : 0u) : (output ? 3u : 2u);
                const char* const domain = (kind == 0u) ? "system" : (vertex ? "vertex" : (output ? "target" : "fragment"));
                std::uint32_t bits{};
                if ((seen & (1u << kind)) || !metadata(group_id, "rendering.interface.domain", domain) ||
                    !decorations(value_id, kind, bits) || !(bits & 1u) || !shape(member.declaration, kind, physical))
                {
                    return false;
                }
                seen |= 1u << kind;
                if (kind == 1u) physical.position_invariant = (bits & 2u) != 0u;
                ++total;
            }
        }
        if (output) physical.outputs = seen;
        else physical.inputs = seen;
        return (total == expected_count) && (seen == (vertex ? (output ? 6u : 1u) : (output ? 8u : 4u)));
    }

private:
    const schema::CResolvedTypes& m_types;
    SPipelineArtifactDiagnostic& m_diagnostic;
    std::uint32_t m_visits{};
};

EPipelineArtifact check_pipeline_physical(const shader::CShaderCompileReport& compilation,
    const shader_reflection::CResult& reflection, SPipelinePhysical& physical,
    SPipelineArtifactDiagnostic& diagnostic) noexcept
{
    diagnostic = {};
    diagnostic.stage = static_cast<std::uint32_t>(compilation.stage);
    physical = {};
    if (!report_valid(compilation) || (reflection.status() != shader_reflection::EStatus::success) || !reflection.schema())
    {
        return diagnostic.outcome = EPipelineArtifact::invalid_report;
    }
    const schema::CSchema& document = *reflection.schema();
    std::uint32_t visits{};
    const schema::CSchemaDocumentQuery query = document.document_query();
    if (!bounded_document(query, query.root(), 0u, visits))
    {
        return diagnostic.outcome = EPipelineArtifact::limit;
    }
    if (compilation.stage == shader::EStage::compute)
    {
        SPipelinePhysical reflected, raw;
        if (!compute_schema_physical(reflection, reflected, diagnostic))
        {
            return diagnostic.outcome = EPipelineArtifact::physical_mismatch;
        }
        const EPipelineArtifact status = check_compute_physical(compilation, raw, diagnostic);
        if (status != EPipelineArtifact::success)
        {
            return status;
        }
        if (!(reflected == raw))
        {
            return diagnostic.outcome = EPipelineArtifact::physical_mismatch;
        }
        physical = reflected;
        return diagnostic.outcome = EPipelineArtifact::success;
    }
    schema::CResolvedTypes types;
    schema::SDiagnostic resolve;
    if (!types.resolve(document.types_query(), resolve))
    {
        return diagnostic.outcome = (resolve.reason == schema::EReason::allocation_failed) ?
            EPipelineArtifact::allocation_failed : EPipelineArtifact::physical_mismatch;
    }
    CPhysical check{ types, diagnostic, visits };
    const schema::CTypesIndex root = types.find_declaration(CStringView{ "component" });
    schema::SInterface component;
    const bool vertex = compilation.stage == shader::EStage::vertex;
    physical.stage = static_cast<std::uint32_t>(compilation.stage);
    diagnostic.outcome = EPipelineArtifact::physical_mismatch;
    if (!types.interface_info(root, component) || (component.count != 3u) ||
        !check.header(root, vertex ? 0u : 4u) ||
        !check.metadata(root, "rendering.schema.version", "1") ||
        !check.metadata(root, "rendering.interface.kind", "component") ||
        !check.metadata(root, "rendering.shader.stage", vertex ? "vertex" : "fragment") ||
        !check.metadata(root, "rendering.shader.entry_point", vertex ? "triangle_vs" : "triangle_ps") ||
        !check.metadata(root, "rendering.shader.target", "vulkan_1_1"))
    {
        return diagnostic.outcome;
    }
    std::uint32_t seen{};
    for (std::uint32_t i = 0u; i < component.count; ++i)
    {
        schema::SInterfaceMember member;
        schema::SDecoration kind;
        if (!types.interface_member(types.interface_member_at(root, i), member) || (member.count != 1u) ||
            !check.header(types.interface_member_at(root, i), 3u) || !check.header(member.declaration, 1u) ||
            !types.find_decoration(member.declaration, CStringView{ "rendering.interface.kind" }, kind))
        {
            return diagnostic.outcome;
        }
        std::uint32_t bit{};
        if (equal(kind.value, "resources"))
        {
            schema::SInterface resources;
            if (!types.interface_info(member.declaration, resources) || resources.count)
            {
                return diagnostic.outcome;
            }
            bit = 1u;
        }
        else if (equal(kind.value, "inputs") || equal(kind.value, "outputs"))
        {
            const bool output = equal(kind.value, "outputs");
            bit = output ? 4u : 2u;
            if (!check.direction(member.declaration, vertex, output, physical))
            {
                return diagnostic.outcome;
            }
        }
        else return diagnostic.outcome;
        if (seen & bit) return diagnostic.outcome;
        seen |= bit;
    }
    return diagnostic.outcome = (seen == 7u) ? EPipelineArtifact::success : EPipelineArtifact::physical_mismatch;
}

static bool string_operand(const std::uint32_t* const words, const std::uint32_t count,
    const std::uint32_t start, CStringView& value, std::uint32_t& following) noexcept
{
    if (start >= count) return false;
    const char* const text = reinterpret_cast<const char*>(words + start);
    const std::size_t bytes = static_cast<std::size_t>(count - start) << 2u;
    const char* const end = static_cast<const char*>(std::memchr(text, 0, bytes));
    if (!end) return false;
    const std::size_t length = static_cast<std::size_t>(end - text);
    following = start + static_cast<std::uint32_t>((length + 4u) >> 2u);
    for (std::size_t i = length + 1u; i < (static_cast<std::size_t>(following - start) << 2u); ++i)
    {
        if (text[i]) return false;
    }
    value = CStringView{ text, length };
    return true;
}

static const std::uint32_t* find_type(const std::uint32_t* const words, const std::uint32_t total,
    const std::uint32_t id, const SpvOp expected, const std::uint32_t length) noexcept
{
    for (std::uint32_t offset = 5u; offset < total;)
    {
        const std::uint32_t* const item = words + offset;
        const std::uint32_t count = item[0] >> 16u;
        if (!count || (count > (total - offset)))
        {
            return nullptr;
        }
        if (((item[0] & 0xffffu) == expected) && (count == length) && (item[1] == id))
        {
            return item;
        }
        offset += count;
    }
    return nullptr;
}

static EPipelineArtifact check_compute_physical(const shader::CShaderCompileReport& compilation,
    SPipelinePhysical& physical, SPipelineArtifactDiagnostic& diagnostic) noexcept
{
    const CByteConstView bytes = compilation.shader.view();
    diagnostic.outcome = EPipelineArtifact::physical_mismatch;
    if (!bytes.data() || (bytes.size() < 20u) || (bytes.size() > k_pipeline_artifact_bytes) ||
        (bytes.size() & 3u) || (reinterpret_cast<std::uintptr_t>(bytes.data()) & 3u))
    {
        return diagnostic.outcome = EPipelineArtifact::malformed;
    }
    const std::uint32_t* const words = reinterpret_cast<const std::uint32_t*>(bytes.data());
    const std::uint32_t total = static_cast<std::uint32_t>(bytes.size() >> 2u);
    if ((words[0] != SpvMagicNumber) || (words[1] < 0x00010000u) || (words[1] > 0x00010300u) ||
        !words[3] || (words[3] > 262144u) || words[4])
    {
        return diagnostic.outcome;
    }
    std::uint32_t entry{}, interface_id{}, input{}, resource{}, resource_pointer{}, input_pointer{};
    std::uint32_t set_id{}, binding_id{}, stride_id{}, block_id{}, offset_id{}, builtin_id{};
    std::uint32_t set{}, binding{}, stride{}, offset{}, local_x{}, local_y{}, local_z{};
    std::uint32_t entry_count{}, mode_count{}, input_count{}, resource_count{};
    for (std::uint32_t position = 5u; position < total;)
    {
        diagnostic.word = position;
        const std::uint32_t* const item = words + position;
        const std::uint32_t count = item[0] >> 16u;
        const std::uint32_t op = item[0] & 0xffffu;
        if (!count || (count > (total - position)))
        {
            return diagnostic.outcome = EPipelineArtifact::malformed;
        }
        if (op == SpvOpEntryPoint)
        {
            CStringView name;
            std::uint32_t after{};
            if ((count < 5u) || !string_operand(item, count, 3u, name, after) ||
                !equal(name, "compute_u32") || (item[1] != SpvExecutionModelGLCompute) ||
                (after + 1u != count) || (++entry_count != 1u))
            {
                return diagnostic.outcome;
            }
            entry = item[2];
            interface_id = item[after];
        }
        else if (op == SpvOpExecutionMode)
        {
            if ((count != 6u) || (item[2] != SpvExecutionModeLocalSize) ||
                (++mode_count != 1u))
            {
                return diagnostic.outcome;
            }
            local_x = item[3];
            local_y = item[4];
            local_z = item[5];
            if (entry && (item[1] != entry))
            {
                return diagnostic.outcome;
            }
        }
        else if (op == SpvOpExecutionModeId)
        {
            return diagnostic.outcome;
        }
        else if (op == SpvOpVariable)
        {
            if (count < 4u) return diagnostic.outcome;
            if (item[3] == SpvStorageClassInput)
            {
                if (++input_count != 1u)
                {
                    return diagnostic.outcome;
                }
                input = item[2];
                input_pointer = item[1];
            }
            else if (item[3] == SpvStorageClassUniform)
            {
                if (++resource_count != 1u)
                {
                    return diagnostic.outcome;
                }
                resource = item[2];
                resource_pointer = item[1];
            }
            else if (item[3] != SpvStorageClassFunction)
            {
                return diagnostic.outcome;
            }
        }
        else if (op == SpvOpDecorate)
        {
            if (count < 3u) return diagnostic.outcome;
            if (item[2] == SpvDecorationDescriptorSet)
            {
                if ((count != 4u) || set_id)
                {
                    return diagnostic.outcome;
                }
                set_id = item[1];
                set = item[3];
            }
            else if (item[2] == SpvDecorationBinding)
            {
                if ((count != 4u) || binding_id)
                {
                    return diagnostic.outcome;
                }
                binding_id = item[1];
                binding = item[3];
            }
            else if (item[2] == SpvDecorationArrayStride)
            {
                if ((count != 4u) || stride_id)
                {
                    return diagnostic.outcome;
                }
                stride_id = item[1];
                stride = item[3];
            }
            else if (item[2] == SpvDecorationBufferBlock)
            {
                if ((count != 3u) || block_id)
                {
                    return diagnostic.outcome;
                }
                block_id = item[1];
            }
            else if (item[2] == SpvDecorationBuiltIn)
            {
                if ((count != 4u) || builtin_id || (item[3] != SpvBuiltInGlobalInvocationId))
                {
                    return diagnostic.outcome;
                }
                builtin_id = item[1];
            }
            else return diagnostic.outcome;
        }
        else if (op == SpvOpMemberDecorate)
        {
            if ((count != 5u) || offset_id || item[2] || (item[3] != SpvDecorationOffset))
            {
                return diagnostic.outcome;
            }
            offset_id = item[1];
            offset = item[4];
        }
        position += count;
    }
    if ((entry_count != 1u) || (mode_count != 1u) || (input_count != 1u) || (resource_count != 1u) ||
        !entry || (interface_id != input) || (set_id != resource) || (binding_id != resource) ||
        (builtin_id != input) || !block_id || (block_id != offset_id) ||
        (local_x != 64u) || (local_y != 1u) || (local_z != 1u) || set || binding || offset || (stride != 4u))
    {
        return diagnostic.outcome;
    }
    const std::uint32_t* const pointer = find_type(words, total, resource_pointer, SpvOpTypePointer, 4u);
    if (!pointer || (pointer[2] != SpvStorageClassUniform) || (pointer[3] != block_id))
    {
        return diagnostic.outcome;
    }
    const std::uint32_t* const structure = find_type(words, total, block_id, SpvOpTypeStruct, 3u);
    if (!structure || (structure[2] != stride_id))
    {
        return diagnostic.outcome;
    }
    const std::uint32_t* const sequence = find_type(words, total, stride_id, SpvOpTypeRuntimeArray, 3u);
    if (!sequence) return diagnostic.outcome;
    const std::uint32_t* const scalar = find_type(words, total, sequence[2], SpvOpTypeInt, 4u);
    if (!scalar || (scalar[2] != 32u) || scalar[3])
    {
        return diagnostic.outcome;
    }
    const std::uint32_t* const input_type = find_type(words, total, input_pointer, SpvOpTypePointer, 4u);
    if (!input_type || (input_type[2] != SpvStorageClassInput))
    {
        return diagnostic.outcome;
    }
    const std::uint32_t* const vector = find_type(words, total, input_type[3], SpvOpTypeVector, 4u);
    if (!vector || (vector[2] != sequence[2]) || (vector[3] != 3u))
    {
        return diagnostic.outcome;
    }
    physical.stage = static_cast<std::uint32_t>(shader::EStage::compute);
    physical.inputs = physical.resources = 1u;
    physical.scalar_width = 32u;
    physical.stride = stride;
    physical.local_x = local_x;
    physical.local_y = local_y;
    physical.local_z = local_z;
    return diagnostic.outcome = EPipelineArtifact::success;
}

static std::uint64_t artifact_hash(const CByteConstView bytes) noexcept
{
    std::uint64_t hash = 14695981039346656037ull;
    for (std::size_t i = 0u; i < bytes.size(); ++i)
    {
        hash = (hash ^ bytes.data()[i]) * 1099511628211ull;
    }
    return hash;
}

EPipelineArtifact derive_pipeline_runtime(const shader::CShaderCompileReport& original,
    shader::CShaderCompileReport& runtime, SPipelineDerivation& derivation,
    SPipelineArtifactDiagnostic& diagnostic) noexcept
{
    diagnostic = {};
    derivation = {};
    const CByteConstView input = original.shader.view();
    if (!report_valid(original) || (runtime.status != shader::EStatus::not_executed) || runtime.shader.bytes.is_ready())
    {
        return diagnostic.outcome = EPipelineArtifact::invalid_report;
    }
    if (input.size() > k_pipeline_artifact_bytes)
    {
        return diagnostic.outcome = EPipelineArtifact::limit;
    }
    if (!input.data() || (input.size() < 20u) || (input.size() & 3u) ||
        (reinterpret_cast<std::uintptr_t>(input.data()) & 3u))
    {
        return diagnostic.outcome = EPipelineArtifact::malformed;
    }
    const auto* const words = reinterpret_cast<const std::uint32_t*>(input.data());
    const std::uint32_t total = static_cast<std::uint32_t>(input.size() >> 2u);
    if ((words[0] != SpvMagicNumber) || (words[1] < 0x00010000u) || (words[1] > 0x00010300u) ||
        (words[1] & 0xffu) || !words[3] || (words[3] > 262144u) || words[4])
    {
        return diagnostic.outcome = EPipelineArtifact::malformed;
    }
    // Filtering can only remove words. Allocate the input bound once and publish only retained words.
    CByteBuffer output;
    if (!output.allocate(input.size(), 16u))
    {
        return diagnostic.outcome = EPipelineArtifact::allocation_failed;
    }
    auto* const target = reinterpret_cast<std::uint32_t*>(output.data());
    std::memcpy(target, words, 20u);
    std::uint32_t written = 5u, entry{}, memory{}, shader{}, origin{}, local{};
    bool matrix{};
    for (std::uint32_t offset = 5u; offset < total;)
    {
        diagnostic.word = offset;
        const std::uint32_t* const item = words + offset;
        const std::uint32_t count = item[0] >> 16u;
        const std::uint32_t op = item[0] & 0xffffu;
        diagnostic.outcome = EPipelineArtifact::malformed;
        if (!count || (count > (total - offset)))
        {
            return diagnostic.outcome;
        }
        if (std::strcmp(SpvOpToString(static_cast<SpvOp>(op)), "Unknown") == 0)
        {
            return diagnostic.outcome = EPipelineArtifact::unsupported;
        }
        const bool string_decoration = (op == SpvOpDecorateStringGOOGLE) || (op == SpvOpMemberDecorateStringGOOGLE);
        bool remove{};
        bool has_result{}, has_type{};
        SpvHasResultAndType(static_cast<SpvOp>(op), &has_result, &has_type);
        if (has_result)
        {
            const std::uint32_t result = has_type ? 2u : 1u;
            if ((count <= result) || !item[result] || (item[result] >= words[3]) ||
                (has_type && (!item[1] || (item[1] >= words[3]))))
            {
                return diagnostic.outcome;
            }
        }
        CStringView text;
        std::uint32_t following{};
        if ((op == SpvOpName) || (op == SpvOpMemberName) || (op == SpvOpString) ||
            (op == SpvOpSourceExtension) || (op == SpvOpModuleProcessed))
        {
            const bool target_id = (op == SpvOpName) || (op == SpvOpMemberName) || (op == SpvOpString);
            const std::uint32_t start = (op == SpvOpMemberName) ? 3u : (target_id ? 2u : 1u);
            if ((target_id && ((count < 2u) || !item[1] || (item[1] >= words[3]))) ||
                !string_operand(item, count, start, text, following) || (following != count))
            {
                return diagnostic.outcome;
            }
        }
        else if (op == SpvOpTypeInt)
        {
            if (count != 4u) return diagnostic.outcome;
            if ((item[2] != 32u) || (item[3] > 1u))
            {
                return diagnostic.outcome = EPipelineArtifact::unsupported;
            }
        }
        else if (op == SpvOpTypeFloat)
        {
            if (count != 3u) return diagnostic.outcome;
            if (item[2] != 32u)
            {
                return diagnostic.outcome = EPipelineArtifact::unsupported;
            }
        }
        else if (op == SpvOpExtension)
        {
            if (!string_operand(item, count, 1u, text, following) || (following != count))
            {
                return diagnostic.outcome;
            }
            if (!equal(text, "SPV_GOOGLE_hlsl_functionality1") && !equal(text, "SPV_GOOGLE_user_type") &&
                !equal(text, "SPV_GOOGLE_decorate_string"))
            {
                return diagnostic.outcome = EPipelineArtifact::unsupported;
            }
            remove = true;
            ++derivation.removed_extensions;
        }
        else if (string_decoration)
        {
            const std::uint32_t decoration = (op == SpvOpMemberDecorateStringGOOGLE) ? 3u : 2u;
            if ((count <= decoration) || !item[1] || (item[1] >= words[3]) ||
                !string_operand(item, count, (decoration + 1u), text, following) || (following != count))
            {
                return diagnostic.outcome;
            }
            if ((item[decoration] != SpvDecorationHlslSemanticGOOGLE) && (item[decoration] != SpvDecorationUserTypeGOOGLE))
            {
                return diagnostic.outcome = EPipelineArtifact::unsupported;
            }
            remove = true;
            ++derivation.removed_annotations;
        }
        else if (op == SpvOpCapability)
        {
            if (count != 2u) return diagnostic.outcome;
            if ((item[1] != SpvCapabilityShader) && (item[1] != SpvCapabilityMatrix))
            {
                return diagnostic.outcome = EPipelineArtifact::unsupported;
            }
            if (item[1] == SpvCapabilityShader) ++shader;
            else matrix = true;
        }
        else if (op == SpvOpMemoryModel)
        {
            if ((count != 3u) || (item[1] != SpvAddressingModelLogical) || (item[2] != SpvMemoryModelGLSL450) || (++memory != 1u))
            {
                return diagnostic.outcome = EPipelineArtifact::unsupported;
            }
        }
        else if (op == SpvOpEntryPoint)
        {
            if ((count < 4u) || !item[2] || (item[2] >= words[3]) ||
                !string_operand(item, count, 3u, text, following) || !(text == original.entry_point.view()) || entry ||
                (item[1] != ((original.stage == shader::EStage::vertex) ? SpvExecutionModelVertex :
                    ((original.stage == shader::EStage::compute) ? SpvExecutionModelGLCompute : SpvExecutionModelFragment))))
            {
                return diagnostic.outcome;
            }
            entry = item[2];
            for (std::uint32_t i = following; i < count; ++i)
            {
                if (!item[i] || (item[i] >= words[3]))
                {
                    return diagnostic.outcome;
                }
            }
        }
        else if (op == SpvOpExecutionMode)
        {
            if (count < 2u) return diagnostic.outcome;
            const bool compute = original.stage == shader::EStage::compute;
            if ((item[1] != entry) || (compute ?
                ((count != 6u) || (item[2] != SpvExecutionModeLocalSize) ||
                    (item[3] != 64u) || (item[4] != 1u) || (item[5] != 1u) || (++local != 1u)) :
                ((count != 3u) || (original.stage != shader::EStage::pixel) ||
                    (item[2] != SpvExecutionModeOriginUpperLeft) || (++origin != 1u))))
            {
                return diagnostic.outcome = EPipelineArtifact::unsupported;
            }
        }
        else if (op == SpvOpExtInstImport)
        {
            if (!string_operand(item, count, 2u, text, following) || (following != count) || !equal(text, "GLSL.std.450"))
            {
                return diagnostic.outcome = EPipelineArtifact::unsupported;
            }
        }
        else if ((op == SpvOpDecorate) || (op == SpvOpMemberDecorate) || (op == SpvOpDecorateId))
        {
            const std::uint32_t argument = (op == SpvOpMemberDecorate) ? 3u : 2u;
            if ((count <= argument) || !item[1] || (item[1] >= words[3]))
            {
                return diagnostic.outcome;
            }
            if ((item[argument] >= 4096u) || (item[argument] == SpvDecorationSpecId))
            {
                return diagnostic.outcome = EPipelineArtifact::unsupported;
            }
        }
        else if ((op >= 4096u) || ((op >= SpvOpSpecConstantTrue) && (op <= SpvOpSpecConstantOp)) ||
            (op == SpvOpExecutionModeId))
        {
            return diagnostic.outcome = EPipelineArtifact::unsupported;
        }
        if (!remove)
        {
            std::memcpy((target + written), item, (static_cast<std::size_t>(count) << 2u));
            written += count;
        }
        offset += count;
    }
    if ((shader != 1u) || (memory != 1u) || !entry ||
        ((original.stage == shader::EStage::pixel) && (origin != 1u)) ||
        ((original.stage == shader::EStage::compute) && (local != 1u)))
    {
        return diagnostic.outcome = EPipelineArtifact::unsupported;
    }
    shader::CShaderCompileReport derived;
    if (!output.set_size(static_cast<std::size_t>(written) << 2u) ||
        !derived.source_path.set(original.source_path.string(), original.source_path.length()) ||
        !derived.entry_point.set(original.entry_point.string(), original.entry_point.length()) ||
        !derived.provenance.set((original.stage == shader::EStage::compute) ?
            "Rendering stage1c1 runtime derivation; original retained separately" :
            "Rendering stage1b2 runtime derivation; original retained separately") ||
        !derived.shader.requirements.set(matrix ? "capability=1\ncapability=0\n" : "capability=1\n"))
    {
        return diagnostic.outcome = EPipelineArtifact::allocation_failed;
    }
    derived.member = original.member;
    derived.status = shader::EStatus::success;
    derived.stage = derived.shader.stage = original.stage;
    derived.shader.target = original.shader.target;
    derived.options = original.options;
    derived.shader.bytes = std::move(output);
    derivation.original_words = total;
    derivation.runtime_words = written;
    derivation.original_hash = artifact_hash(input);
    derivation.runtime_hash = artifact_hash(derived.shader.view());
    derivation.matrix = matrix;
    runtime = std::move(derived);
    return diagnostic.outcome = EPipelineArtifact::success;
}

}   // namespace rendering::vulkan
