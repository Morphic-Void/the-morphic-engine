
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    pipeline_artifact.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    09 Dec 26
//
//  Exact authored compiler inputs, retained-word equality and rejecting derivation.

#include "rendering/runtime/vulkan/pipeline/vulkan_pipeline_artifact.hpp"
#include "rendering/runtime/shader/shader_reflection_spirv.hpp"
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
#include <algorithm>

namespace pipeline_tests
{

using namespace rendering::vulkan;

static bool source_text(std::string& text, const bool compute = false)
{
    std::FILE* file{};
    const char* const path = compute ? "tests/vulkan_audit/fixtures/compute_u32.hlsl" :
        "tests/vulkan_audit/fixtures/triangle.hlsl";
#if defined(_WIN32)
    (void)fopen_s(&file, path, "rb");
#else
    file = std::fopen(path, "rb");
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
    bundle::CBundleView& sources, shader::CCompileRequest& request, const bool compute = false)
{
    CLiveDocument inventory;
    if (!tests::parse_document(compute ? R"({"compute_u32.hlsl":{}})" : R"({"triangle.hlsl":{}})", inventory))
    {
        return false;
    }
    TPodVector<bundle::SBuildSource> files;
    const char* const name = compute ? "compute_u32.hlsl" : "triangle.hlsl";
    if (!files.push_back({ inventory.object_child(inventory.root(), CStringView{ name }), text.c_str() }))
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
        !request.entries.initialise(compute ? 1u : 2u))
    {
        return false;
    }
    for (std::uint32_t i = 0u; i < (compute ? 1u : 2u); ++i)
    {
        shader::SEntry& entry = request.entries[i];
        if (!entry.source_path.set(name) ||
            !entry.entry_point.set(compute ? "compute_u32" : (i ? "triangle_ps" : "triangle_vs")))
        {
            return false;
        }
        entry.stage = compute ? shader::EStage::compute : (i ? shader::EStage::pixel : shader::EStage::vertex);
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

bool compute_inputs(CBakedDocumentBlock& backing, bundle::CBundleView& sources, shader::CCompileRequest& request)
{
    std::string text;
    return source_text(text, true) && source_inputs(text, backing, sources, request, true);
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
    std::string compute_text;
    CBakedDocumentBlock compute_backing;
    bundle::CBundleView compute_sources;
    shader::CCompileRequest compute_request;
    const bool compute_ready = source_text(compute_text, true) &&
        source_inputs(compute_text, compute_backing, compute_sources, compute_request, true);
    TEST_EXPECT(test, compute_ready);
    if (!compute_ready) return;
    const std::string compute_path = test_environment::test_output_path("stage1c1-compute.bundle");
#if defined(_WIN32)
    (void)fopen_s(&file, compute_path.c_str(), "wb");
#else
    file = std::fopen(compute_path.c_str(), "wb");
#endif
    TEST_EXPECT(test, file != nullptr);
    if (!file) return;
    const CByteConstView compute_bytes = compute_backing.buffer_bytes().const_view();
    TEST_EXPECT(test, std::fwrite(compute_bytes.data(), 1u, compute_bytes.size(), file) == compute_bytes.size());
    TEST_EXPECT(test, std::fclose(file) == 0);
}

bool runtime_inputs(tests::TTestContext& test, shader::CShaderCompileReport (&runtime)[2])
{
    if (!rendering::shader_compiler::initialise_compiler())
    {
        return false;
    }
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
    const CByteBuffer& bytes = runtime.shader.bytes;
    TEST_EXPECT(test, ((bytes.capacity() == original.shader.bytes.size()) &&
        (bytes.size() == (static_cast<std::size_t>(derivation.runtime_words) << 2u)) &&
        (bytes.align() >= 16u) && ((reinterpret_cast<std::uintptr_t>(bytes.data()) & 15u) == 0u)));
    std::printf("Pipeline artifact original %zu runtime %zu capacity %zu alignment %zu\n",
        original.shader.bytes.size(), bytes.size(), bytes.capacity(), bytes.align());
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

static void short_execution_mode_cases(tests::TTestContext& test, const shader::CShaderCompileReport& base)
{
    const auto* const input = reinterpret_cast<const std::uint32_t*>(base.shader.view().data());
    const std::size_t count = base.shader.view().size() >> 2u;
    std::vector<std::uint32_t> words(input, input + count);
    for (const std::uint32_t length : { 1u, 6u })
    {
        words.push_back((length << 16u) | static_cast<std::uint32_t>(SpvOpExecutionMode));
        shader::CShaderCompileReport altered, runtime;
        SPipelineDerivation derivation;
        SPipelineArtifactDiagnostic diagnostic;
        TEST_EXPECT(test, copy_variant(base, words, altered));
        TEST_EXPECT(test, derive_pipeline_runtime(altered, runtime, derivation, diagnostic) ==
            EPipelineArtifact::malformed);
        TEST_EXPECT(test, (runtime.status == shader::EStatus::not_executed) && !runtime.shader.bytes.is_ready());
        words.pop_back();
    }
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

static void compute_fallback_negative_cases(tests::TTestContext& test,
    const shader::CShaderCompileReport& original, const shader::CShaderCompileReport& runtime)
{
    const auto* const source = reinterpret_cast<const std::uint32_t*>(runtime.shader.view().data());
    const std::size_t total = runtime.shader.view().size() >> 2u;
    std::vector<std::uint32_t> words(source, source + total);
    std::uint32_t structure{}, array{}, unsigned_type{}, signed_type{}, zero{}, output{};
    for (std::size_t at = 5u; at < total; at += words[at] >> 16u)
    {
        const std::uint32_t opcode = words[at] & 0xffffu;
        const std::uint32_t count = words[at] >> 16u;
        if ((opcode == SpvOpTypeRuntimeArray) && (count == 3u)) array = words[at + 1u];
        if ((opcode == SpvOpTypeInt) && (count == 4u) && (words[at + 2u] == 32u))
        {
            if (words[at + 3u]) signed_type = words[at + 1u];
            else unsigned_type = words[at + 1u];
        }
        if ((opcode == SpvOpDecorate) && (count == 4u) &&
            (words[at + 2u] == SpvDecorationBinding) && !words[at + 3u]) output = words[at + 1u];
    }
    for (std::size_t at = 5u; at < total; at += words[at] >> 16u)
    {
        const std::uint32_t opcode = words[at] & 0xffffu;
        const std::uint32_t count = words[at] >> 16u;
        if ((opcode == SpvOpTypeStruct) && (count == 3u) && (words[at + 2u] == array))
            structure = words[at + 1u];
        if ((opcode == SpvOpConstant) && (count == 4u) && (words[at + 1u] == signed_type) &&
            !words[at + 3u]) zero = words[at + 2u];
    }
    TEST_EXPECT(test, structure && array && unsigned_type && signed_type && zero && output);
    if (!structure || !array || !unsigned_type || !signed_type || !zero || !output)
    {
        return;
    }
    const auto rejected = [&](const std::vector<std::uint32_t>& variant,
        const shader::CShaderCompileReport& base, const char* const label)
    {
        shader::CShaderCompileReport report;
        TEST_EXPECT(test, copy_variant(base, variant, report));
        rendering::shader_reflection::CResult reflection;
        const rendering::shader_reflection::EStatus status = rendering::shader_reflection::reflect(
            { &report, CStringView{ label } }, {}, reflection);
        std::printf("Compute fallback negative %s status %u reason %u\n", label,
            static_cast<unsigned>(status), static_cast<unsigned>(reflection.diagnostic().reason));
        TEST_EXPECT(test, (status != rendering::shader_reflection::EStatus::success) && !reflection.schema());
    };

    // The same unannotated one-member shape is not a storage buffer when its
    // Block decoration denotes a uniform descriptor.
    std::vector<std::uint32_t> uniform = words;
    bool changed{};
    for (std::size_t at = 5u; at < uniform.size(); at += uniform[at] >> 16u)
    {
        if (((uniform[at] & 0xffffu) == SpvOpDecorate) && (uniform[at + 1u] == structure) &&
            (uniform[at + 2u] == SpvDecorationBufferBlock))
        {
            uniform[at + 2u] = SpvDecorationBlock;
            changed = true;
            break;
        }
    }
    TEST_EXPECT(test, changed);
    if (changed) rejected(uniform, runtime, "untagged-uniform");

    // Add a real uint prefix, update member offsets and the access index, and
    // retain a valid runtime array as member one. The fallback is one-member only.
    std::vector<std::uint32_t> prefix(words.begin(), words.begin() + 5u);
    const std::uint32_t one = prefix[3u]++;
    bool annotation{}, member{}, constant{}, access{};
    for (std::size_t at = 5u; at < total; at += words[at] >> 16u)
    {
        const std::uint32_t opcode = words[at] & 0xffffu;
        const std::uint32_t count = words[at] >> 16u;
        if (!annotation && (opcode >= SpvOpTypeVoid) && (opcode <= SpvOpTypeForwardPointer))
        {
            prefix.insert(prefix.end(), { (5u << 16u) | SpvOpMemberDecorate,
                structure, 0u, SpvDecorationOffset, 0u });
            annotation = true;
        }
        const std::size_t start = prefix.size();
        prefix.insert(prefix.end(), words.begin() + at, words.begin() + at + count);
        if ((opcode == SpvOpMemberDecorate) && (count == 5u) && (words[at + 1u] == structure) &&
            !words[at + 2u] && (words[at + 3u] == SpvDecorationOffset))
        {
            prefix[start + 2u] = 1u;
            prefix[start + 4u] = 4u;
            member = true;
        }
        if ((opcode == SpvOpConstant) && (count == 4u) && (words[at + 2u] == zero))
        {
            prefix.insert(prefix.end(), { (4u << 16u) | SpvOpConstant, signed_type, one, 1u });
            constant = true;
        }
        if ((opcode == SpvOpTypeStruct) && (words[at + 1u] == structure))
        {
            prefix[start] = (4u << 16u) | SpvOpTypeStruct;
            prefix.insert(prefix.begin() + start + 2u, unsigned_type);
        }
        if ((opcode == SpvOpAccessChain) && (count >= 6u) &&
            (words[at + 3u] == output) && (words[at + 4u] == zero))
        {
            prefix[start + 4u] = one;
            access = true;
        }
    }
    TEST_EXPECT(test, annotation && member && constant && access);
    if (annotation && member && constant && access)
    {
        rejected(prefix, runtime, "untagged-fixed-prefix");
    }

    const auto* const rich = reinterpret_cast<const std::uint32_t*>(original.shader.view().data());
    std::vector<std::uint32_t> wrong(rich, rich + (original.shader.view().size() >> 2u));
    std::uint32_t input{};
    for (std::size_t at = 5u; at < wrong.size(); at += wrong[at] >> 16u)
    {
        if (((wrong[at] & 0xffffu) == SpvOpDecorate) &&
            (wrong[at + 2u] == SpvDecorationBuiltIn)) input = wrong[at + 1u];
    }
    changed = false;
    std::size_t annotation_at{};
    for (std::size_t at = 5u; at < wrong.size(); at += wrong[at] >> 16u)
    {
        if (((wrong[at] & 0xffffu) == SpvOpDecorateStringGOOGLE) &&
            (wrong[at + 2u] == SpvDecorationUserTypeGOOGLE))
        {
            wrong[at + 1u] = input;
            annotation_at = at;
            changed = true;
            break;
        }
    }
    TEST_EXPECT(test, input && changed);
    if (input && changed)
    {
        rejected(wrong, original, "wrong-target-user-type");
    }
    if (annotation_at)
    {
        std::vector<std::uint32_t> malformed(rich,
            rich + (original.shader.view().size() >> 2u));
        malformed[annotation_at] = (3u << 16u) | SpvOpDecorateStringGOOGLE;
        shader::CShaderCompileReport input, output;
        SPipelineDerivation derivation;
        SPipelineArtifactDiagnostic diagnostic;
        TEST_EXPECT(test, copy_variant(original, malformed, input));
        TEST_EXPECT(test, derive_pipeline_runtime(input, output, derivation, diagnostic) !=
            EPipelineArtifact::success);
        TEST_EXPECT(test, (output.status == shader::EStatus::not_executed) &&
            !output.shader.bytes.is_ready());
    }
}

static void compute_artifact_cases(tests::TTestContext& test)
{
    std::string source;
    CBakedDocumentBlock backing;
    bundle::CBundleView sources;
    shader::CCompileRequest request;
    const bool ready = source_text(source, true) && source_inputs(source, backing, sources, request, true);
    TEST_EXPECT(test, ready);
    if (!ready) return;
    rendering::shader_conditioning::CCompileReflectJob job;
    TEST_EXPECT(test, job.prepare(request, 0u, sources, CStringView{ "stage1c1-compute" }) ==
        rendering::shader_conditioning::EPreparation::ready);
    TEST_EXPECT(test, job.run());
    SPipelinePhysical original, derived;
    SPipelineArtifactDiagnostic diagnostic;
    TEST_EXPECT(test, check_pipeline_physical(job.report.compilation, job.report.reflection, original, diagnostic) ==
        EPipelineArtifact::success);
    shader::CShaderCompileReport runtime;
    SPipelineDerivation derivation;
    TEST_EXPECT(test, derive_pipeline_runtime(job.report.compilation, runtime, derivation, diagnostic) ==
        EPipelineArtifact::success);
    short_execution_mode_cases(test, job.report.compilation);
    rendering::shader_reflection::CResult reflected;
    TEST_EXPECT(test, rendering::shader_reflection::reflect({ &runtime, CStringView{ "stage1c1-runtime" } }, {}, reflected) ==
        rendering::shader_reflection::EStatus::success);
    if (!reflected.schema() || !job.report.reflection.schema())
    {
        return;
    }
    TEST_EXPECT(test, check_pipeline_physical(runtime, reflected, derived, diagnostic) == EPipelineArtifact::success);
    TEST_EXPECT(test, original == derived);
    compute_fallback_negative_cases(test, job.report.compilation, runtime);
    for (std::uint32_t alteration = 0u; alteration < 10u; ++alteration)
    {
        rendering::shader_reflection::CResult changed;
        TEST_EXPECT(test, rendering::shader_reflection::reflect(
            { &runtime, CStringView{ "stage1c1-schema-negative" } }, {}, changed) ==
            rendering::shader_reflection::EStatus::success);
        if (!changed.schema()) continue;
        CLiveDocument& document = const_cast<schema::CSchema*>(changed.schema())->edit();
        const CNodeKey types = document.object_child(document.root(), CStringView{ "types" });
        const CNodeKey interfaces = document.object_child(types, CStringView{ "interfaces" });
        const CNodeKey associations = document.object_child(types, CStringView{ "associations" });
        const CNodeKey component = document.object_child(interfaces, CStringView{ "component" });
        const CNodeKey resources = document.object_child(interfaces, CStringView{ "resources" });
        const CNodeKey occurrence = document.first_child(document.object_child(resources, CStringView{ "members" }));
        const CStringView resource_name = document.name(occurrence);
        const CNodeKey resource = document.object_child(associations, resource_name);
        const CStringView layout_name = document.string_value(document.object_child(resource, CStringView{ "target" }));
        const CNodeKey layout = document.object_child(interfaces, layout_name);
        const CNodeKey region = document.first_child(document.object_child(layout, CStringView{ "members" }));
        const CStringView sequence_name = document.string_value(document.object_child(region, CStringView{ "type" }));
        const CNodeKey sequence = document.object_child(associations, sequence_name);
        CNodeKey target;
        const char* replacement = nullptr;
        switch (alteration)
        {
            case 0u:
            {
                target = document.object_child(document.object_child(component, CStringView{ "decorations" }),
                    CStringView{ "rendering.spirv.execution.LocalSize.x" });
                replacement = "32";
                break;
            }
            case 1u:
            {
                target = document.object_child(document.object_child(occurrence, CStringView{ "decorations" }),
                    CStringView{ "rendering.vulkan.binding" });
                replacement = "1";
                break;
            }
            case 2u:
            {
                target = document.object_child(document.object_child(resource, CStringView{ "decorations" }),
                    CStringView{ "rendering.resource.kind" });
                replacement = "uniform_buffer";
                break;
            }
            case 3u:
            {
                target = document.object_child(document.object_child(region, CStringView{ "decorations" }),
                    CStringView{ "rendering.buffer.offset" });
                replacement = "4";
                break;
            }
            case 4u:
            {
                target = document.object_child(document.object_child(sequence, CStringView{ "decorations" }),
                    CStringView{ "rendering.sequence.stride" });
                replacement = "8";
                break;
            }
            case 5u:
            {
                target = document.object_child(sequence, CStringView{ "target" });
                replacement = "i32";
                break;
            }
            case 6u:
            {
                target = document.object_child(occurrence, CStringView{ "count" });
                break;
            }
            case 7u:
            {
                const CNodeKey members = document.object_child(resources, CStringView{ "members" });
                TEST_EXPECT(test, document.append_child(members,
                    document.create_object(CStringView{ "additional_resource" })).succeeded());
                break;
            }
            case 8u:
            {
                TEST_EXPECT(test, document.append_child(document.object_child(resource, CStringView{ "decorations" }),
                    document.create_string(CStringView{ "true" },
                        CStringView{ "rendering.spirv.decoration.NonWritable" })).succeeded());
                break;
            }
            case 9u:
            {
                const CNodeKey outputs = document.object_child(interfaces, CStringView{ "outputs" });
                TEST_EXPECT(test, document.append_child(document.object_child(outputs, CStringView{ "members" }),
                    document.create_object(CStringView{ "additional_output" })).succeeded());
                break;
            }
        }
        if (target.is_valid())
        {
            TEST_EXPECT(test, document.erase_payload(target));
            const CNodeKey value = replacement ? document.create_string(CStringView{ replacement }) :
                document.create_unsigned_integer(2u);
            TEST_EXPECT(test, document.attach_payload(target, value).is_valid());
        }
        TEST_EXPECT(test, check_pipeline_physical(runtime, changed, derived, diagnostic) ==
            EPipelineArtifact::physical_mismatch);
        std::printf("Compute reflected-schema mismatch case %u word %u\n", alteration, diagnostic.word);
    }
    const CLiveDocument& source_document = job.report.reflection.schema()->document();
    const CLiveDocument& runtime_document = reflected.schema()->document();
    const auto interpretation = [](const CLiveDocument& document)
    {
        const CNodeKey types = document.object_child(document.root(), CStringView{ "types" });
        const CNodeKey resources = document.object_child(types, CStringView{ "associations" });
        const CNodeKey binding = document.object_child(resources, CStringView{ "r_0" });
        return document.object_child(document.object_child(binding, CStringView{ "decorations" }),
            CStringView{ "rendering.buffer.interpretation" });
    };
    TEST_EXPECT(test, source_document.string_value(interpretation(source_document)) == CStringView{ "structured" });
    TEST_EXPECT(test, !interpretation(runtime_document).is_valid());
    TEST_EXPECT(test, (derivation.removed_annotations == 2u) && (derivation.removed_extensions == 2u));

    CLiveDocument& altered = const_cast<schema::CSchema*>(reflected.schema())->edit();
    const CNodeKey types = altered.object_child(altered.root(), CStringView{ "types" });
    const CNodeKey associations = altered.object_child(types, CStringView{ "associations" });
    const CNodeKey binding = altered.object_child(associations, CStringView{ "r_0" });
    const CNodeKey decorations = altered.object_child(binding, CStringView{ "decorations" });
    TEST_EXPECT(test, altered.append_child(decorations,
        altered.create_string(CStringView{ "true" }, CStringView{ "rendering.spirv.decoration.NonWritable" })).succeeded());
    TEST_EXPECT(test, check_pipeline_physical(runtime, reflected, derived, diagnostic) ==
        EPipelineArtifact::physical_mismatch);

    auto* const words = reinterpret_cast<std::uint32_t*>(job.report.compilation.shader.bytes.data());
    const std::size_t count = job.report.compilation.shader.view().size() >> 2u;
    for (const std::uint32_t decoration : { static_cast<std::uint32_t>(SpvDecorationArrayStride),
        static_cast<std::uint32_t>(SpvDecorationBinding),
        static_cast<std::uint32_t>(SpvDecorationDescriptorSet),
        static_cast<std::uint32_t>(SpvDecorationOffset) })
    {
        bool mutated{};
        for (std::size_t offset = 5u; (offset < count) && !mutated; offset += words[offset] >> 16u)
        {
            const bool member = decoration == SpvDecorationOffset;
            const std::uint32_t opcode = member ? SpvOpMemberDecorate : SpvOpDecorate;
            const std::uint32_t argument = member ? 3u : 2u;
            if (((words[offset] & 0xffffu) == opcode) && (words[offset + argument] == decoration))
            {
                const std::uint32_t saved = words[offset + argument + 1u];
                words[offset + argument + 1u] = saved + 1u;
                TEST_EXPECT(test, check_pipeline_physical(job.report.compilation, job.report.reflection,
                    derived, diagnostic) == EPipelineArtifact::physical_mismatch);
                words[offset + argument + 1u] = saved;
                mutated = true;
            }
        }
        TEST_EXPECT(test, mutated);
    }
    struct SVariant { const char* before; const char* after; };
    static constexpr SVariant variants[]{
        { "RWStructuredBuffer<uint>", "RWStructuredBuffer<int>" },
        { "[numthreads(64, 1, 1)]", "[numthreads(32, 1, 1)]" },
        { "[[vk::binding(0, 0)]]", "[[vk::binding(1, 0)]]" }
    };
    for (const SVariant& variant : variants)
    {
        std::string changed = source;
        const std::size_t position = changed.find(variant.before);
        TEST_EXPECT(test, position != std::string::npos);
        if (position == std::string::npos) continue;
        changed.replace(position, std::strlen(variant.before), variant.after);
        CBakedDocumentBlock input;
        bundle::CBundleView view;
        shader::CCompileRequest altered_request;
        TEST_EXPECT(test, source_inputs(changed, input, view, altered_request, true));
        rendering::shader_conditioning::CCompileReflectJob negative;
        TEST_EXPECT(test, negative.prepare(altered_request, 0u, view, CStringView{ "stage1c1-negative" }) ==
            rendering::shader_conditioning::EPreparation::ready);
        TEST_EXPECT(test, negative.run());
        TEST_EXPECT(test, check_pipeline_physical(negative.report.compilation, negative.report.reflection,
            derived, diagnostic) == EPipelineArtifact::physical_mismatch);
    }
    std::vector<std::uint32_t> qualifier(words, words + count);
    std::uint32_t output_id{};
    for (std::size_t at = 5u; at < count; at += words[at] >> 16u)
    {
        if (((words[at] & 0xffffu) == SpvOpDecorate) &&
            (words[at + 2u] == SpvDecorationBinding)) output_id = words[at + 1u];
    }
    bool inserted{};
    for (std::size_t at = 5u; at < qualifier.size(); at += qualifier[at] >> 16u)
    {
        const std::uint32_t opcode = qualifier[at] & 0xffffu;
        if ((opcode >= SpvOpTypeVoid) && (opcode <= SpvOpTypeForwardPointer))
        {
            qualifier.insert(qualifier.begin() + at,
                { (3u << 16u) | SpvOpDecorate, output_id, SpvDecorationNonWritable });
            inserted = true;
            break;
        }
    }
    TEST_EXPECT(test, output_id && inserted);
    if (output_id && inserted)
    {
        shader::CShaderCompileReport qualified;
        TEST_EXPECT(test, copy_variant(job.report.compilation, qualifier, qualified));
        TEST_EXPECT(test, check_pipeline_physical(qualified, job.report.reflection,
            derived, diagnostic) == EPipelineArtifact::physical_mismatch);
    }
    std::string extra = "[[vk::binding(1, 0)]] RWStructuredBuffer<uint> extra;\n" + source;
    const char* const statement = "output[thread_id.x] = (3u * thread_id.x) + 7u;";
    const std::size_t statement_at = extra.find(statement);
    TEST_EXPECT(test, statement_at != std::string::npos);
    if (statement_at != std::string::npos)
    {
        extra.insert(statement_at + std::strlen(statement), " extra[thread_id.x] = 17u;");
        CBakedDocumentBlock extra_backing;
        bundle::CBundleView extra_sources;
        shader::CCompileRequest extra_request;
        TEST_EXPECT(test, source_inputs(extra, extra_backing, extra_sources, extra_request, true));
        rendering::shader_conditioning::CCompileReflectJob extra_job;
        TEST_EXPECT(test, extra_job.prepare(extra_request, 0u, extra_sources,
            CStringView{ "stage1c1-extra-resource" }) == rendering::shader_conditioning::EPreparation::ready);
        TEST_EXPECT(test, extra_job.run());
        TEST_EXPECT(test, (extra_job.report.compilation.status == shader::EStatus::success) &&
            (check_pipeline_physical(extra_job.report.compilation, extra_job.report.reflection,
                derived, diagnostic) == EPipelineArtifact::physical_mismatch));
    }

    // Present source interpretation remains distinct even when derivation will
    // later discard that descriptive annotation.
    std::string raw = source;
    const std::string structured_name{ "RWStructuredBuffer<uint>" };
    const std::string structured_store{ "output[thread_id.x] = (3u * thread_id.x) + 7u;" };
    const std::size_t name_at = raw.find(structured_name);
    const std::size_t store_at = raw.find(structured_store);
    TEST_EXPECT(test, (name_at != std::string::npos) && (store_at != std::string::npos));
    if ((name_at != std::string::npos) && (store_at != std::string::npos))
    {
        raw.replace(store_at, structured_store.size(),
            "output.Store((thread_id.x << 2u), (3u * thread_id.x) + 7u);");
        raw.replace(name_at, structured_name.size(), "RWByteAddressBuffer");
        CBakedDocumentBlock raw_backing;
        bundle::CBundleView raw_sources;
        shader::CCompileRequest raw_request;
        TEST_EXPECT(test, source_inputs(raw, raw_backing, raw_sources, raw_request, true));
        rendering::shader_conditioning::CCompileReflectJob raw_job;
        TEST_EXPECT(test, raw_job.prepare(raw_request, 0u, raw_sources, CStringView{ "stage1c1-raw" }) ==
            rendering::shader_conditioning::EPreparation::ready);
        TEST_EXPECT(test, raw_job.run());
        TEST_EXPECT(test, raw_job.report.reflection.schema() != nullptr);
        if (raw_job.report.reflection.schema())
        {
            TEST_EXPECT(test, raw_job.report.reflection.schema()->document().string_value(
                interpretation(raw_job.report.reflection.schema()->document())) == CStringView{ "raw" });
            shader::CShaderCompileReport raw_runtime;
            SPipelineDerivation raw_derivation;
            SPipelineArtifactDiagnostic raw_diagnostic;
            TEST_EXPECT(test, derive_pipeline_runtime(raw_job.report.compilation, raw_runtime,
                raw_derivation, raw_diagnostic) == EPipelineArtifact::success);
            rendering::shader_reflection::CResult raw_reflected;
            TEST_EXPECT(test, rendering::shader_reflection::reflect(
                { &raw_runtime, CStringView{ "stage1c1-raw-runtime" } }, {}, raw_reflected) ==
                rendering::shader_reflection::EStatus::success);
            if (raw_reflected.schema())
            {
                TEST_EXPECT(test, !interpretation(raw_reflected.schema()->document()).is_valid());
                retained_words(test, raw_job.report.compilation, raw_runtime, raw_derivation);
                rendering::shader_reflection::CResult raw_source_physical;
                TEST_EXPECT(test, rendering::shader_reflection::reflect(
                    { &raw_job.report.compilation, CStringView{ "stage1c1-raw-physical" } },
                    {}, raw_source_physical) == rendering::shader_reflection::EStatus::success);
                if (raw_source_physical.schema())
                {
                    CLiveDocument& physical_document =
                        const_cast<schema::CSchema*>(raw_source_physical.schema())->edit();
                    const CNodeKey descriptive = interpretation(physical_document);
                    TEST_EXPECT(test, physical_document.string_value(descriptive) == CStringView{ "raw" });
                    TEST_EXPECT(test, physical_document.erase(descriptive));
                    TEST_EXPECT(test, !interpretation(physical_document).is_valid());
                    TEST_EXPECT(test, raw_job.report.reflection.schema()->document().string_value(
                        interpretation(raw_job.report.reflection.schema()->document())) == CStringView{ "raw" });
                    SPipelinePhysical raw_original_physical, raw_runtime_physical;
                    TEST_EXPECT(test, check_pipeline_physical(raw_job.report.compilation,
                        raw_source_physical, raw_original_physical, raw_diagnostic) == EPipelineArtifact::success);
                    TEST_EXPECT(test, check_pipeline_physical(raw_runtime, raw_reflected,
                        raw_runtime_physical, raw_diagnostic) == EPipelineArtifact::success);
                    TEST_EXPECT(test, raw_original_physical == raw_runtime_physical);
                }
            }
        }
    }
    // Remove the only Offset decoration from the otherwise valid stripped
    // artifact. Reflection or the independent physical check must reject it.
    const auto* const runtime_words = reinterpret_cast<const std::uint32_t*>(runtime.shader.view().data());
    const std::size_t runtime_count = runtime.shader.view().size() >> 2u;
    std::vector<std::uint32_t> without_offset(runtime_words, runtime_words + runtime_count);
    bool removed_offset{};
    for (std::size_t at = 5u; at < without_offset.size(); at += without_offset[at] >> 16u)
    {
        const std::uint32_t opcode = without_offset[at] & 0xffffu;
        const std::uint32_t length = without_offset[at] >> 16u;
        if ((opcode == SpvOpMemberDecorate) && (length == 5u) &&
            (without_offset[at + 3u] == SpvDecorationOffset))
        {
            without_offset.erase(without_offset.begin() + at, without_offset.begin() + at + length);
            removed_offset = true;
            break;
        }
    }
    TEST_EXPECT(test, removed_offset);
    if (removed_offset)
    {
        shader::CShaderCompileReport missing;
        TEST_EXPECT(test, copy_variant(runtime, without_offset, missing));
        rendering::shader_reflection::CResult missing_reflection;
        const rendering::shader_reflection::EStatus status = rendering::shader_reflection::reflect(
            { &missing, CStringView{ "stage1c1-missing-offset" } }, {}, missing_reflection);
        if (status == rendering::shader_reflection::EStatus::success)
        {
            SPipelinePhysical rejected;
            TEST_EXPECT(test, check_pipeline_physical(missing, missing_reflection,
                rejected, diagnostic) == EPipelineArtifact::physical_mismatch);
        }
        else
        {
            TEST_EXPECT(test, !missing_reflection.schema());
        }
        std::printf("Compute missing Offset reflection status %u\n", static_cast<unsigned>(status));
    }

    // SPIRV-Reflect's INVALID user-type enum also represents an unsupported
    // present string. A retained UserType instruction must never take the
    // annotation-free fallback merely because the convenience enum is zero.
    std::uint8_t* const artifact = job.report.compilation.shader.bytes.data();
    const std::size_t artifact_bytes = job.report.compilation.shader.bytes.size();
    static constexpr char known_type[] = "rwstructuredbuffer:";
    const char* const found = std::search(reinterpret_cast<const char*>(artifact),
        reinterpret_cast<const char*>(artifact) + artifact_bytes,
        known_type, known_type + sizeof(known_type) - 1u);
    TEST_EXPECT(test, found != reinterpret_cast<const char*>(artifact) + artifact_bytes);
    if (found != reinterpret_cast<const char*>(artifact) + artifact_bytes)
    {
        const std::size_t position = static_cast<std::size_t>(found - reinterpret_cast<const char*>(artifact));
        const std::uint8_t saved = artifact[position];
        artifact[position] = static_cast<std::uint8_t>('x');
        rendering::shader_reflection::CResult unsupported;
        TEST_EXPECT(test, rendering::shader_reflection::reflect(
            { &job.report.compilation, CStringView{ "stage1c1-present-unsupported" } }, {}, unsupported) !=
            rendering::shader_reflection::EStatus::success);
        TEST_EXPECT(test, unsupported.diagnostic().reason ==
            rendering::shader_reflection::EReason::unsupported_resource);
        artifact[position] = saved;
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
    //  A fresh process has a deployed compiler but no startup decision yet.
    //  Conditioning must never load it on behalf of an individual job.
    rendering::shader_conditioning::CCompileReflectJob uninitialised;
    TEST_EXPECT(test, uninitialised.prepare(request, 0u, sources, CStringView{ "stage1b2-triangle" }) ==
        rendering::shader_conditioning::EPreparation::compiler_unavailable);
    TEST_EXPECT(test, !uninitialised.run() && !rendering::shader_compiler::compiler_available());
    TEST_EXPECT(test, rendering::shader_compiler::initialise_compiler());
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
        short_execution_mode_cases(test, job.report.compilation);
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
    compute_artifact_cases(test);
}

}   // namespace pipeline_tests
