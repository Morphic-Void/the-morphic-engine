
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    pipeline_artifact.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    09 Dec 26
//
//  Exact authored compiler inputs, retained-word equality and rejecting derivation.

#include "rendering/runtime/vulkan_pipeline_artifact.hpp"
#include "assets/internal/bundle_builder_io.hpp"
#include "tests/support/test_context.hpp"
#include "tests/support/document_helpers.hpp"
#include "tests/support/test_allocator.hpp"
#include "tests/support/test_scopes.hpp"
#include "tests/environment/test_paths.hpp"
#include <string>
#include <cstdio>
#include <vector>
#include <initializer_list>

namespace pipeline_tests
{

using namespace rendering::vulkan;

static bool source_text(std::string& text)
{
    std::FILE* file{};
#if defined(_WIN32)
    (void)fopen_s(&file, "tests/vulkan_audit/fixtures/triangle.hlsl", "rb");
#else
    file = std::fopen("tests/vulkan_audit/fixtures/triangle.hlsl", "rb");
#endif
    if (!file) return false;
    char buffer[4096]{};
    const std::size_t bytes = std::fread(buffer, 1u, sizeof(buffer), file);
    const bool read = !std::ferror(file) && std::feof(file);
    const bool closed = std::fclose(file) == 0;
    if (!read || !closed)
    {
        return false;
    }
    text.assign(buffer, bytes);
    return !text.empty();
}

static bool source_inputs(const std::string& text, CBakedDocumentBlock& backing,
    bundle::CBundleView& sources, shader::CCompileRequest& request)
{
    CLiveDocument inventory;
    if (!tests::parse_document(R"({"triangle.hlsl":{}})", inventory))
    {
        return false;
    }
    TPodVector<bundle::SBuildSource> files;
    if (!files.push_back({ inventory.object_child(inventory.root(), CStringView{ "triangle.hlsl" }), text.c_str() }))
    {
        return false;
    }
    const bundle::detail::SBuildIo io{ nullptr,
        [](void* const, const char* const value, std::size_t& size) noexcept { size = std::strlen(value); return true; },
        [](void* const, const char* const value, const CByteView& output) noexcept
        {
            std::memcpy(output.data(), value, output.size());
            return true;
        }
    };
    if (!bundle::detail::build(inventory, inventory.root(), files.const_view(), backing, sources, io).succeeded() ||
        !request.entries.initialise(2u))
    {
        return false;
    }
    for (std::uint32_t i = 0u; i < 2u; ++i)
    {
        shader::SEntry& entry = request.entries[i];
        if (!entry.source_path.set("triangle.hlsl") || !entry.entry_point.set(i ? "triangle_ps" : "triangle_vs"))
        {
            return false;
        }
        entry.stage = i ? shader::EStage::pixel : shader::EStage::vertex;
        entry.options.optimisation = shader::EOptimisation::level_3;
        entry.options.debug = shader::EDebug::none;
        entry.options.warnings_as_errors = true;
    }
    return true;
}

bool inputs(CBakedDocumentBlock& backing, bundle::CBundleView& sources, shader::CCompileRequest& request)
{
    std::string text;
    return source_text(text) && source_inputs(text, backing, sources, request);
}

void fixture_cases(tests::TTestContext& test)
{
    CBakedDocumentBlock backing;
    bundle::CBundleView sources;
    shader::CCompileRequest request;
    const bool ready = inputs(backing, sources, request);
    TEST_EXPECT(test, ready);
    if (!ready) return;
    const std::string path = test_environment::test_output_path("stage1b2-triangle.bundle");
    std::FILE* file{};
#if defined(_WIN32)
    (void)fopen_s(&file, path.c_str(), "wb");
#else
    file = std::fopen(path.c_str(), "wb");
#endif
    TEST_EXPECT(test, file != nullptr);
    if (!file) return;
    const CByteConstView bytes = backing.buffer_bytes().const_view();
    TEST_EXPECT(test, std::fwrite(bytes.data(), 1u, bytes.size(), file) == bytes.size());
    TEST_EXPECT(test, std::fclose(file) == 0);
}

bool runtime_inputs(tests::TTestContext& test, shader::CShaderCompileReport (&runtime)[2])
{
    CBakedDocumentBlock backing;
    bundle::CBundleView sources;
    shader::CCompileRequest request;
    if (!inputs(backing, sources, request)) return false;
    for (std::uint32_t i = 0u; i < 2u; ++i)
    {
        rendering::shader_conditioning::CCompileReflectJob job;
        if ((job.prepare(request, i, sources, CStringView{ "stage1b2-triangle" }) !=
            rendering::shader_conditioning::EPreparation::ready) || !job.run())
        {
            return false;
        }
        SPipelinePhysical original, derived;
        SPipelineDerivation derivation;
        SPipelineArtifactDiagnostic diagnostic;
        rendering::shader_reflection::CResult reflected;
        if ((check_pipeline_physical(job.report.compilation, job.report.reflection, original, diagnostic) != EPipelineArtifact::success) ||
            (derive_pipeline_runtime(job.report.compilation, runtime[i], derivation, diagnostic) != EPipelineArtifact::success) ||
            (rendering::shader_reflection::reflect({ &runtime[i], CStringView{ "stage1b2-runtime" } }, {}, reflected) !=
                rendering::shader_reflection::EStatus::success) ||
            (check_pipeline_physical(runtime[i], reflected, derived, diagnostic) != EPipelineArtifact::success) || !(original == derived))
        {
            return false;
        }
        TEST_EXPECT(test, derivation.original_hash != derivation.runtime_hash);
        std::printf("Runtime stage %u original %016llx runtime %016llx words %u/%u removed %u/%u\n", i,
            static_cast<unsigned long long>(derivation.original_hash), static_cast<unsigned long long>(derivation.runtime_hash),
            derivation.original_words, derivation.runtime_words, derivation.removed_annotations, derivation.removed_extensions);
    }
    return true;
}

static void retained_words(tests::TTestContext& test, const shader::CShaderCompileReport& original,
    const shader::CShaderCompileReport& runtime, const SPipelineDerivation& derivation)
{
    const auto* const source = reinterpret_cast<const std::uint32_t*>(original.shader.bytes.data());
    const auto* const target = reinterpret_cast<const std::uint32_t*>(runtime.shader.bytes.data());
    TEST_EXPECT(test, std::memcmp(source, target, 20u) == 0);
    std::uint32_t j = 5u, annotations{}, extensions{};
    for (std::uint32_t i = 5u; i < derivation.original_words;)
    {
        const std::uint32_t count = source[i] >> 16u;
        const std::uint32_t op = source[i] & 0xffffu;
        if ((op == 5632u) || (op == 5633u)) ++annotations;
        else if (op == 10u) ++extensions;
        else
        {
            TEST_EXPECT(test, ((j + count) <= derivation.runtime_words));
            TEST_EXPECT(test, std::memcmp((source + i), (target + j), (static_cast<std::size_t>(count) << 2u)) == 0);
            j += count;
        }
        i += count;
    }
    TEST_EXPECT(test, j == derivation.runtime_words);
    TEST_EXPECT(test, annotations == derivation.removed_annotations);
    TEST_EXPECT(test, extensions == derivation.removed_extensions);
    TEST_EXPECT(test, derivation.original_hash != derivation.runtime_hash);
}

static void allocation_cases(tests::TTestContext& test, const shader::CShaderCompileReport& original,
    const rendering::shader_reflection::CResult& reflection)
{
    bool derived_all{}, checked_all{};
    for (std::size_t index = 0u; (index < 256u) && (!derived_all || !checked_all); ++index)
    {
        for (const bool derive : { true, false })
        {
            if (derive ? derived_all : checked_all)
            {
                continue;
            }
            tests::TAllocationFailureFixture failure;
            failure.fail_on = index;
            memory::CMemoryAllocator allocator{ &failure, &tests::allocate_with_failure, &tests::deallocate_test_memory };
            memory::CMemoryContext context{ allocator };
            {
                tests::TMemoryContextScope scope{ &context };
                shader::CShaderCompileReport output;
                SPipelineDerivation derivation;
                SPipelinePhysical physical;
                SPipelineArtifactDiagnostic diagnostic;
                const EPipelineArtifact status = derive ? derive_pipeline_runtime(original, output, derivation, diagnostic) :
                    check_pipeline_physical(original, reflection, physical, diagnostic);
                TEST_EXPECT(test, status == (failure.failed ? EPipelineArtifact::allocation_failed : EPipelineArtifact::success));
                if (derive && failure.failed)
                {
                    TEST_EXPECT(test, !output.shader.bytes.is_ready() && (output.status == shader::EStatus::not_executed));
                }
                if (!failure.failed)
                {
                    if (derive) derived_all = true;
                    else checked_all = true;
                }
            }
            TEST_EXPECT(test, context.is_attribution_empty());
        }
    }
    TEST_EXPECT(test, derived_all && checked_all);
}

// These are controlled, compiler-derived inputs, never claimed as DXC outputs
// or submitted to a native driver. Only descriptive metadata and an unused,
// explicitly proven two-float struct are added to the original fixed recipe.
static void append_string_instruction(std::vector<std::uint32_t>& words, const std::uint32_t opcode,
    const std::initializer_list<std::uint32_t> prefix, const char* const text)
{
    const std::size_t length = std::strlen(text);
    const std::size_t strings = (length + 4u) >> 2u;
    const std::size_t first = words.size();
    words.push_back((static_cast<std::uint32_t>(1u + prefix.size() + strings) << 16u) | opcode);
    words.insert(words.end(), prefix);
    words.resize((words.size() + strings), 0u);
    std::memcpy((words.data() + first + 1u + prefix.size()), text, length);
}

static bool copy_variant(const shader::CShaderCompileReport& base, const std::vector<std::uint32_t>& words,
    shader::CShaderCompileReport& report)
{
    if (!report.shader.bytes.resize((words.size() << 2u), alignof(std::uint32_t)) ||
        !report.source_path.set(base.source_path.string(), base.source_path.length()) ||
        !report.entry_point.set(base.entry_point.string(), base.entry_point.length()) ||
        !report.shader.requirements.set(base.shader.requirements.string(), base.shader.requirements.length()) ||
        !report.provenance.set("Controlled compiler-derived stage1b2 metadata fixture; not an installed compiler output"))
    {
        return false;
    }
    std::memcpy(report.shader.bytes.data(), words.data(), (words.size() << 2u));
    report.member = base.member;
    report.status = shader::EStatus::success;
    report.stage = report.shader.stage = base.stage;
    report.options = base.options;
    report.shader.target = base.shader.target;
    return true;
}

static void export_variant(tests::TTestContext& test, const std::uint32_t stage, const std::uint32_t form,
    const char* const kind, const std::uint32_t number, const CByteConstView bytes)
{
    char name[128]{};
    std::snprintf(name, sizeof(name), "stage1b2-controlled-%u-%u-%s-%u.spv", stage, form, kind, number);
    const std::string path = test_environment::test_output_path(name);
    std::FILE* file{};
#if defined(_WIN32)
    (void)fopen_s(&file, path.c_str(), "wb");
#else
    file = std::fopen(path.c_str(), "wb");
#endif
    TEST_EXPECT(test, file != nullptr);
    if (!file) return;
    TEST_EXPECT(test, std::fwrite(bytes.data(), 1u, bytes.size(), file) == bytes.size());
    TEST_EXPECT(test, std::fclose(file) == 0);
}

static void metadata_variant_cases(tests::TTestContext& test, const shader::CShaderCompileReport& base,
    const SPipelinePhysical& base_physical, const std::uint32_t stage)
{
    const auto* const data = reinterpret_cast<const std::uint32_t*>(base.shader.bytes.data());
    const std::vector<std::uint32_t> original(data, (data + (base.shader.bytes.size() >> 2u)));
    std::uint32_t variable{}, float_type{}, original_annotations{}, original_extensions{};
    for (std::size_t at = 5u; at < original.size(); at += original[at] >> 16u)
    {
        const std::uint32_t op = original[at] & 0xffffu;
        if ((op == 22u) && (original[at + 2u] == 32u)) float_type = original[at + 1u];
        if (op == 5632u)
        {
            if (!variable) variable = original[at + 1u];
            ++original_annotations;
        }
        if (op == 10u) ++original_extensions;
    }
    bool variable_defined{};
    for (std::size_t at = 5u; at < original.size(); at += original[at] >> 16u)
    {
        variable_defined |= ((original[at] & 0xffffu) == 59u) && (original[at + 2u] == variable);
    }
    TEST_EXPECT(test, variable_defined && float_type && (float_type < original[3]) && original_annotations);
    if (!variable_defined || !float_type)
    {
        return;
    }
    for (std::uint32_t form = 0u; form < 4u; ++form)
    {
        const bool member = (form & 2u) != 0u;
        const bool user_type = (form & 1u) != 0u;
        // UserType may decorate a type. Keep it on this unused declared type:
        // the existing live-interface reflector accepts semantic strings only.
        const bool typed = member || user_type;
        const std::uint32_t structure = original[3];
        const std::uint32_t member_index = user_type ? 1u : 0u;
        std::vector<std::uint32_t> words(original.begin(), (original.begin() + 5u));
        if (typed) ++words[3];
        bool added_extensions{}, added_annotation{}, added_structure{}, replaced{};
        std::size_t annotation{}, structure_at{};
        std::uint32_t added_extension_count{};
        for (std::size_t at = 5u; at < original.size();)
        {
            const std::uint32_t count = original[at] >> 16u;
            const std::uint32_t op = original[at] & 0xffffu;
            if (!added_extensions && (op != 17u) && (op != 10u))
            {
                if (user_type)
                {
                    append_string_instruction(words, 10u, {}, "SPV_GOOGLE_user_type");
                    ++added_extension_count;
                }
                if (!user_type || member)
                {
                    append_string_instruction(words, 10u, {}, "SPV_GOOGLE_decorate_string");
                    ++added_extension_count;
                }
                added_extensions = true;
            }
            if (!added_annotation && (op >= 19u) && (op <= 39u))
            {
                annotation = words.size();
                const std::uint32_t decoration = user_type ? 5636u : 5635u;
                if (member) append_string_instruction(words, 5633u, { structure, member_index, decoration }, "F1Type");
                else append_string_instruction(words, 5632u, { user_type ? structure : variable, decoration }, "F1Type");
                added_annotation = true;
            }
            if (typed && !added_structure && (op == 54u))
            {
                structure_at = words.size();
                words.insert(words.end(), { (4u << 16u) | 30u, structure, float_type, float_type });
                added_structure = true;
            }
            // Replace the existing semantic on this target, rather than making
            // an invalid duplicate semantic. UserType is a distinct decoration.
            if (!member && !user_type && !replaced && (op == 5632u) && (original[at + 1u] == variable))
            {
                replaced = true;
            }
            else words.insert(words.end(), (original.begin() + at), (original.begin() + at + count));
            at += count;
        }
        TEST_EXPECT(test, added_extensions && added_annotation && (!typed || added_structure));
        if (typed)
        {
            TEST_EXPECT(test, (structure < words[3]) && (words[structure_at + 1u] == structure) &&
                (member_index < ((words[structure_at] >> 16u) - 2u)) && (words[structure_at + 2u + member_index] == float_type));
        }
        shader::CShaderCompileReport variant;
        TEST_EXPECT(test, copy_variant(base, words, variant));
        std::string requirements{ base.shader.requirements.cstring() };
        if (user_type) requirements += "SPV_GOOGLE_user_type\n";
        if (!user_type || member) requirements += "SPV_GOOGLE_decorate_string\n";
        TEST_EXPECT(test, variant.shader.requirements.set(requirements.c_str()));
        export_variant(test, stage, form, "input", 0u, variant.shader.view());
        rendering::shader_reflection::CResult before, after;
        SPipelinePhysical before_physical, after_physical;
        SPipelineArtifactDiagnostic diagnostic;
        TEST_EXPECT(test, rendering::shader_reflection::reflect({ &variant, CStringView{ "controlled-metadata-original" } }, {}, before) ==
            rendering::shader_reflection::EStatus::success);
        TEST_EXPECT(test, check_pipeline_physical(variant, before, before_physical, diagnostic) == EPipelineArtifact::success);
        TEST_EXPECT(test, before_physical == base_physical);
        shader::CShaderCompileReport runtime;
        SPipelineDerivation derivation;
        TEST_EXPECT(test, derive_pipeline_runtime(variant, runtime, derivation, diagnostic) == EPipelineArtifact::success);
        if (runtime.status != shader::EStatus::success)
        {
            continue;
        }
        TEST_EXPECT(test, derivation.removed_annotations == (original_annotations + (replaced ? 0u : 1u)));
        TEST_EXPECT(test, derivation.removed_extensions == (original_extensions + added_extension_count));
        retained_words(test, variant, runtime, derivation);
        TEST_EXPECT(test, rendering::shader_reflection::reflect({ &runtime, CStringView{ "controlled-metadata-runtime" } }, {}, after) ==
            rendering::shader_reflection::EStatus::success);
        TEST_EXPECT(test, check_pipeline_physical(runtime, after, after_physical, diagnostic) == EPipelineArtifact::success);
        TEST_EXPECT(test, before_physical == after_physical);
        export_variant(test, stage, form, "runtime", 0u, runtime.shader.view());
        allocation_cases(test, variant, before);
        std::printf("Controlled metadata stage %u form %u opcode %u decoration %u target %u member %u struct %u float32 %u removed %u/%u words %u/%u physical equal %u\n",
            stage, form, (member ? 5633u : 5632u), (user_type ? 5636u : 5635u), (typed ? structure : variable),
            member_index, (typed ? structure : 0u), float_type, derivation.removed_annotations, derivation.removed_extensions,
            derivation.original_words, derivation.runtime_words, static_cast<unsigned>(before_physical == after_physical));
        std::uint32_t negative{};
        const auto reject = [&](const std::vector<std::uint32_t>& altered, const EPipelineArtifact expected, const bool partial_byte = false)
        {
            shader::CShaderCompileReport input, rejected;
            TEST_EXPECT(test, copy_variant(variant, altered, input));
            if (partial_byte) TEST_EXPECT(test, input.shader.bytes.set_size(input.shader.bytes.size() - 1u));
            export_variant(test, stage, form, "negative", negative, input.shader.view());
            SPipelineDerivation rejected_derivation;
            SPipelineArtifactDiagnostic failure;
            const EPipelineArtifact outcome = derive_pipeline_runtime(input, rejected, rejected_derivation, failure);
            std::printf("Controlled metadata negative stage %u form %u case %u expected %u actual %u word %u\n", stage, form,
                negative, static_cast<unsigned>(expected), static_cast<unsigned>(outcome), failure.word);
            ++negative;
            TEST_EXPECT(test, outcome == expected);
            TEST_EXPECT(test, (rejected.status == shader::EStatus::not_executed) && !rejected.shader.bytes.is_ready());
        };
        const auto reject_word = [&](const std::size_t at, const std::uint32_t value, const EPipelineArtifact expected)
        {
            std::vector<std::uint32_t> altered = words;
            altered[at] = value;
            reject(altered, expected);
        };
        const std::uint32_t decoration_at = member ? 3u : 2u;
        const std::size_t string_at = annotation + decoration_at + 1u;
        reject_word(annotation, (member ? 5633u : 5632u), EPipelineArtifact::malformed);
        reject_word(annotation, (((decoration_at + 1u) << 16u) | (member ? 5633u : 5632u)), EPipelineArtifact::malformed);
        reject_word(annotation, (0xffff0000u | (member ? 5633u : 5632u)), EPipelineArtifact::malformed);
        reject_word((annotation + 1u), 0u, EPipelineArtifact::malformed);
        reject_word((annotation + 1u), words[3], EPipelineArtifact::malformed);
        reject_word((string_at + 1u), 0x41414141u, EPipelineArtifact::malformed);
        reject_word((string_at + 1u), (words[string_at + 1u] | 0x01000000u), EPipelineArtifact::malformed);
        reject_word((annotation + decoration_at), 5634u, EPipelineArtifact::unsupported);
        reject_word((annotation + decoration_at), UINT32_MAX, EPipelineArtifact::unsupported);
        reject(words, EPipelineArtifact::malformed, true);
        for (std::size_t at = 5u; at < words.size(); at += words[at] >> 16u)
        {
            if ((words[at] & 0xffffu) != 10u) continue;
            const std::uint32_t count = words[at] >> 16u;
            reject_word((at + count - 1u), 0x41414141u, EPipelineArtifact::malformed);
            reject_word(at, (((count - 1u) << 16u) | 10u), EPipelineArtifact::malformed);
        }
        // Functional GOOGLE decorations are retained requirements, not string
        // metadata. Both literal and ID forms must reject the entire output.
        for (const std::uint32_t opcode : { 71u, 332u })
        {
            std::vector<std::uint32_t> altered = words;
            altered.insert((altered.begin() + annotation), { (4u << 16u) | opcode, variable, 5634u, variable });
            reject(altered, EPipelineArtifact::unsupported);
        }
        if (member)
        {
            std::vector<std::uint32_t> altered = words;
            altered.insert((altered.begin() + annotation), { (5u << 16u) | 72u, structure, member_index, 5634u, variable });
            reject(altered, EPipelineArtifact::unsupported);
        }
        std::vector<std::uint32_t> unknown;
        append_string_instruction(unknown, 10u, {}, "SPV_GOOGLE_unsupported");
        std::vector<std::uint32_t> altered = words;
        altered.insert((altered.begin() + annotation), unknown.begin(), unknown.end());
        reject(altered, EPipelineArtifact::unsupported);
        TEST_EXPECT(test, std::memcmp(base.shader.bytes.data(), original.data(), base.shader.bytes.size()) == 0);
    }
}

static void physical_negative_cases(tests::TTestContext& test)
{
    struct SChange { const char* before; const char* after; std::uint32_t stage; };
    const SChange changes[]{
        { "location(0)", "location(1)", 0u },
        { "float value : TEXCOORD0", "float2 value : TEXCOORD0", 0u },
        { "float value : TEXCOORD0", "nointerpolation float value : TEXCOORD0", 0u },
        { "const float value : TEXCOORD0", "noperspective const float value : TEXCOORD0", 1u },
        { "const float value : TEXCOORD0", "centroid const float value : TEXCOORD0", 1u },
        { "const uint id : SV_VertexID", "const uint id : SV_InstanceID", 0u },
        { "float4 triangle_ps", "float3 triangle_ps", 1u },
        { "return float4(value, (1.0 - value), 0.25, 1.0);", "return float4(value, (1.0 - value), 0.25, 1.0) * tint;", 1u }
    };
    for (std::uint32_t index = 0u; index < (sizeof(changes) / sizeof(changes[0])); ++index)
    {
        const SChange& change = changes[index];
        std::string text;
        TEST_EXPECT(test, source_text(text));
        const std::size_t position = text.find(change.before);
        TEST_EXPECT(test, position != std::string::npos);
        if (position == std::string::npos) continue;
        text.replace(position, std::strlen(change.before), change.after);
        if (index == 6u)
        {
            const std::size_t output = text.find("return float4(value, (1.0 - value), 0.25, 1.0);");
            text.replace(output, std::strlen("return float4(value, (1.0 - value), 0.25, 1.0);"), "return float3(value, (1.0 - value), 0.25);");
        }
        if (index == 7u) text.insert(0u, "cbuffer Colour { float4 tint; };\n");
        CBakedDocumentBlock backing;
        bundle::CBundleView sources;
        shader::CCompileRequest request;
        TEST_EXPECT(test, source_inputs(text, backing, sources, request));
        rendering::shader_conditioning::CCompileReflectJob job;
        TEST_EXPECT(test, job.prepare(request, change.stage, sources, CStringView{ "stage1b2-physical-negative" }) ==
            rendering::shader_conditioning::EPreparation::ready);
        TEST_EXPECT(test, job.run());
        SPipelinePhysical physical;
        SPipelineArtifactDiagnostic diagnostic;
        const EPipelineArtifact result = check_pipeline_physical(job.report.compilation, job.report.reflection, physical, diagnostic);
        std::printf("Physical negative %u compile %u reflection %u result %u\n", index,
            static_cast<unsigned>(job.report.compilation.status), static_cast<unsigned>(job.report.reflection.status()),
            static_cast<unsigned>(result));
        TEST_EXPECT(test, job.report.compilation.status == shader::EStatus::success);
        TEST_EXPECT(test, result == EPipelineArtifact::physical_mismatch);
    }
}

void artifact_cases(tests::TTestContext& test)
{
    CBakedDocumentBlock backing;
    bundle::CBundleView sources;
    shader::CCompileRequest request;
    TEST_EXPECT(test, inputs(backing, sources, request));
    if (!backing.is_ready()) return;
    for (std::uint32_t i = 0u; i < 2u; ++i)
    {
        rendering::shader_conditioning::CCompileReflectJob job;
        TEST_EXPECT(test, job.prepare(request, i, sources, CStringView{ "stage1b2-triangle" }) ==
            rendering::shader_conditioning::EPreparation::ready);
        TEST_EXPECT(test, job.run());
        std::printf("Pipeline stage %u compile %u reflect %u: %s\n", i,
            static_cast<unsigned>(job.report.compilation.status), static_cast<unsigned>(job.report.reflection.status()),
            job.report.compilation.diagnostics.cstring());
        SPipelinePhysical original_physical, runtime_physical;
        SPipelineArtifactDiagnostic diagnostic;
        TEST_EXPECT(test, check_pipeline_physical(job.report.compilation, job.report.reflection, original_physical, diagnostic) ==
            EPipelineArtifact::success);
        if ((diagnostic.outcome != EPipelineArtifact::success) && job.report.reflection.schema())
        {
            schema::CResolvedTypes types;
            schema::SDiagnostic reason;
            if (types.resolve(job.report.reflection.schema()->types_query(), reason))
            {
                for (std::uint32_t n = 0u; n < types.declaration_count(); ++n)
                {
                    const schema::CTypesIndex id = types.declaration_at(n);
                    schema::SDeclaration declaration;
                    (void)types.declaration(id, declaration);
                    std::printf("Declaration %s\n", types.name(declaration.name).cstring());
                    schema::SDecoration decoration;
                    for (bool more = types.first_decoration(id, decoration); more; more = types.next_decoration(decoration.source, decoration))
                    {
                        std::printf("  %s=%s\n", decoration.key.cstring(), decoration.value.cstring());
                    }
                    schema::SInterface info;
                    if (!types.interface_info(id, info))
                    {
                        continue;
                    }
                    for (std::uint32_t m = 0u; m < info.count; ++m)
                    {
                        const schema::CTypesIndex mid = types.interface_member_at(id, m);
                        schema::SInterfaceMember member;
                        (void)types.interface_member(mid, member);
                        std::printf("  member %u count %u\n", m, member.count);
                        for (bool more = types.first_decoration(mid, decoration); more; more = types.next_decoration(decoration.source, decoration))
                        {
                            std::printf("    %s=%s\n", decoration.key.cstring(), decoration.value.cstring());
                        }
                    }
                }
            }
        }
        shader::CShaderCompileReport runtime;
        SPipelineDerivation derivation;
        TEST_EXPECT(test, derive_pipeline_runtime(job.report.compilation, runtime, derivation, diagnostic) == EPipelineArtifact::success);
        if (runtime.status != shader::EStatus::success)
        {
            continue;
        }
        rendering::shader_reflection::CResult reflected;
        TEST_EXPECT(test, rendering::shader_reflection::reflect({ &runtime, CStringView{ "stage1b2-triangle-runtime" } }, {}, reflected) ==
            rendering::shader_reflection::EStatus::success);
        TEST_EXPECT(test, check_pipeline_physical(runtime, reflected, runtime_physical, diagnostic) == EPipelineArtifact::success);
        TEST_EXPECT(test, original_physical == runtime_physical);
        retained_words(test, job.report.compilation, runtime, derivation);
        allocation_cases(test, job.report.compilation, job.report.reflection);
        metadata_variant_cases(test, job.report.compilation, original_physical, i);
        // Mutations stay on this independently owned diagnostic artifact and are
        // restored before each next check; none becomes a native input.
        auto* const words = reinterpret_cast<std::uint32_t*>(job.report.compilation.shader.bytes.data());
        const std::uint32_t first = words[5];
        words[5] = first & 0xffffu;
        shader::CShaderCompileReport rejected;
        TEST_EXPECT(test, derive_pipeline_runtime(job.report.compilation, rejected, derivation, diagnostic) == EPipelineArtifact::malformed);
        TEST_EXPECT(test, !rejected.shader.bytes.is_ready());
        words[5] = first;
        const auto reject_word = [&](const std::uint32_t at, const std::uint32_t value, const EPipelineArtifact outcome)
        {
            const std::uint32_t saved = words[at];
            words[at] = value;
            TEST_EXPECT(test, derive_pipeline_runtime(job.report.compilation, rejected, derivation, diagnostic) == outcome);
            TEST_EXPECT(test, !rejected.shader.bytes.is_ready());
            words[at] = saved;
        };
        reject_word(0u, 0u, EPipelineArtifact::malformed);
        reject_word(1u, 0x00010400u, EPipelineArtifact::malformed);
        reject_word(3u, 0u, EPipelineArtifact::malformed);
        reject_word(3u, 262145u, EPipelineArtifact::malformed);
        reject_word(4u, 1u, EPipelineArtifact::malformed);
        reject_word(5u, 0xffff0011u, EPipelineArtifact::malformed);
        reject_word(5u, (first & 0xffff0000u) | 65535u, EPipelineArtifact::unsupported);
        // The recipe's capability is the first instruction in this pinned output.
        TEST_EXPECT(test, (first & 0xffffu) == 17u);
        reject_word(6u, 10u, EPipelineArtifact::unsupported);
        for (std::uint32_t at = 5u; at < (job.report.compilation.shader.bytes.size() >> 2u);)
        {
            if ((words[at] & 0xffffu) == 5632u)
            {
                const std::uint32_t decoration = words[at + 2u];
                for (const std::uint32_t bad : { 5634u, 65535u })
                {
                    words[at + 2u] = bad;
                    TEST_EXPECT(test, derive_pipeline_runtime(job.report.compilation, rejected, derivation, diagnostic) == EPipelineArtifact::unsupported);
                    TEST_EXPECT(test, !rejected.shader.bytes.is_ready());
                }
                words[at + 2u] = decoration;
                reject_word((at + 1u), words[3], EPipelineArtifact::malformed);
                reject_word((at + (words[at] >> 16u) - 1u), 0x41414141u, EPipelineArtifact::malformed);
                break;
            }
            at += words[at] >> 16u;
        }
        const shader::ETarget target = job.report.compilation.options.target;
        job.report.compilation.options.target = static_cast<shader::ETarget>(UINT32_MAX);
        TEST_EXPECT(test, derive_pipeline_runtime(job.report.compilation, rejected, derivation, diagnostic) == EPipelineArtifact::invalid_report);
        job.report.compilation.options.target = target;
        const shader::EStage stage = job.report.compilation.stage;
        job.report.compilation.stage = shader::EStage::compute;
        TEST_EXPECT(test, derive_pipeline_runtime(job.report.compilation, rejected, derivation, diagnostic) == EPipelineArtifact::invalid_report);
        job.report.compilation.stage = stage;
        const shader::EFeatures features = job.report.compilation.options.features;
        job.report.compilation.options.features = static_cast<shader::EFeatures>(UINT32_MAX);
        TEST_EXPECT(test, derive_pipeline_runtime(job.report.compilation, rejected, derivation, diagnostic) == EPipelineArtifact::invalid_report);
        job.report.compilation.options.features = features;
        TEST_EXPECT(test, job.report.compilation.entry_point.set("wrong_entry"));
        TEST_EXPECT(test, derive_pipeline_runtime(job.report.compilation, rejected, derivation, diagnostic) == EPipelineArtifact::invalid_report);
        TEST_EXPECT(test, job.report.compilation.entry_point.set(i ? "triangle_ps" : "triangle_vs"));
        const std::size_t original_size = job.report.compilation.shader.bytes.size();
        TEST_EXPECT(test, job.report.compilation.shader.bytes.resize((k_pipeline_artifact_bytes + 4u), alignof(std::uint32_t)));
        TEST_EXPECT(test, derive_pipeline_runtime(job.report.compilation, rejected, derivation, diagnostic) == EPipelineArtifact::limit);
        TEST_EXPECT(test, job.report.compilation.shader.bytes.set_size(original_size));
        // Controlled mutation of a non-const, independently owned reflection
        // result exercises the source traversal bounds before type resolution.
        CLiveDocument& document = const_cast<schema::CSchema*>(reflected.schema())->edit();
        CNodeKey parent = document.create_array(CStringView{ "pipeline_bound_probe" });
        TEST_EXPECT(test, document.append_child(document.root(), parent).succeeded());
        bool bounded = true;
        const std::uint32_t count = i ? k_pipeline_schema_visits : (k_pipeline_schema_depth + 1u);
        for (std::uint32_t node = 0u; bounded && (node < count); ++node)
        {
            const CNodeKey child = i ? document.create_null() : document.create_array();
            bounded = document.append_child(parent, child).succeeded();
            if (!i) parent = child;
        }
        TEST_EXPECT(test, bounded);
        TEST_EXPECT(test, check_pipeline_physical(runtime, reflected, runtime_physical, diagnostic) == EPipelineArtifact::limit);
    }
    physical_negative_cases(test);
}

}   // namespace pipeline_tests
