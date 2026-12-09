
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_pipeline_artifact.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    09 Dec 26
//
//  Exact fixed interfaces and a bounded copy that removes only GOOGLE metadata.

#include "runtime/vulkan_pipeline_artifact.hpp"
#define SPV_ENABLE_UTILITY_CODE
#include "runtime/shader_reflection_spirv.hpp"
#include <cstring>

namespace rendering::vulkan
{

bool SPipelinePhysical::operator==(const SPipelinePhysical& other) const noexcept
{
    return (stage == other.stage) && (inputs == other.inputs) && (outputs == other.outputs) &&
        (vertex_signed == other.vertex_signed) && (position_invariant == other.position_invariant);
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
    return (report.status == shader::EStatus::success) && (vertex || (report.stage == shader::EStage::pixel)) &&
        (report.stage == report.shader.stage) && (report.options.target == shader::ETarget::vulkan_1_1) &&
        (report.shader.target == report.options.target) && (report.options.features == shader::EFeatures::conventional_32_bit) &&
        (report.options.optimisation == shader::EOptimisation::level_3) && (report.options.debug == shader::EDebug::none) &&
        report.options.warnings_as_errors && equal(report.entry_point.view(), vertex ? "triangle_vs" : "triangle_ps");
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
    CByteBuffer output;
    if (!output.resize(input.size(), alignof(std::uint32_t)))
    {
        return diagnostic.outcome = EPipelineArtifact::allocation_failed;
    }
    auto* const target = reinterpret_cast<std::uint32_t*>(output.data());
    std::memcpy(target, words, 20u);
    std::uint32_t written = 5u, entry{}, memory{}, shader{}, origin{};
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
                (item[1] != ((original.stage == shader::EStage::vertex) ? SpvExecutionModelVertex : SpvExecutionModelFragment)))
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
            if ((count != 3u) || (original.stage != shader::EStage::pixel) || (item[1] != entry) ||
                (item[2] != SpvExecutionModeOriginUpperLeft) || (++origin != 1u))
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
    if ((shader != 1u) || (memory != 1u) || !entry || ((original.stage == shader::EStage::pixel) && (origin != 1u)))
    {
        return diagnostic.outcome = EPipelineArtifact::unsupported;
    }
    shader::CShaderCompileReport derived;
    if (!output.set_size(static_cast<std::size_t>(written) << 2u) ||
        !derived.source_path.set(original.source_path.string(), original.source_path.length()) ||
        !derived.entry_point.set(original.entry_point.string(), original.entry_point.length()) ||
        !derived.provenance.set("Rendering stage1b2 runtime derivation; original retained separately") ||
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
