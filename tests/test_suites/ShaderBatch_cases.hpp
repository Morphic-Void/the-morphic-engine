
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    ShaderBatch_cases.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    22 Oct 26
//
//  Rendering-local shader services using the controlled batch fixture.

#pragma once

#ifndef TESTS_TEST_SUITES_SHADERBATCH_CASES_HPP_INCLUDED
#define TESTS_TEST_SUITES_SHADERBATCH_CASES_HPP_INCLUDED

#include "framework/system/system_ids.hpp"
#include "assets/internal/bundle_builder_io.hpp"
#include "rendering/shader/shader_requests.hpp"
#include "rendering/runtime/shader/shader_compiler.hpp"
#include "rendering/runtime/shader/shader_requests.hpp"
#include "tests/support/document_helpers.hpp"
#include "tests/support/test_allocator.hpp"
#include "tests/support/test_scopes.hpp"
#include "tests/support/resource_service_fixture.hpp"
#include "platform/filesystem/file.hpp"
#include <filesystem>
#include <string>
#include <vector>

namespace shader_batch_tests
{

using shader::EStage;
using shader::EStatus;

template<typename T>
static void exact_members(tests::TTestContext& ctx, const std::uint32_t maximum)
{
    tests::TAllocationFailureFixture allocations;
    memory::CMemoryAllocator allocator{ &allocations, tests::allocate_with_failure, tests::deallocate_test_memory };
    memory::CMemoryContext context{ allocator };
    tests::TMemoryContextScope scope{ &context };
    for (const std::uint32_t count : { 1u, 2u, maximum })
    {
        allocations = {};
        allocations.fail_on = 0u;
        shader::TMembers<T> members;
        TEST_EXPECT(ctx, members.initialise(0u));
        TEST_EXPECT_EQ(ctx, allocations.attempts, 0u);
        TEST_EXPECT(ctx, !members.initialise(count));
        TEST_EXPECT(ctx, allocations.failed);
        TEST_EXPECT_EQ(ctx, members.count(), 0u);
        TEST_EXPECT(ctx, context.is_attribution_empty());

        allocations = {};
        TEST_EXPECT(ctx, members.initialise(count));
        TEST_EXPECT_EQ(ctx, members.count(), count);
        if (members.count() != count) return;
        T* const first = &members[0u];
        TEST_EXPECT_EQ(ctx, (reinterpret_cast<std::uintptr_t>(first) & (alignof(T) - 1u)), 0u);
        TEST_EXPECT(ctx, !members.initialise(0u));
        TEST_EXPECT(ctx, !members.initialise(count + 1u));
        shader::TMembers<T> moved{ std::move(members) };
        TEST_EXPECT_EQ(ctx, members.count(), 0u);
        members = std::move(moved);
        TEST_EXPECT_EQ(ctx, moved.count(), 0u);
        const shader::TMembers<T>& view = members;
        TEST_EXPECT_EQ(ctx, view.count(), count);
        if (view.count() != count) return;
        TEST_EXPECT_EQ(ctx, &view[0u], first);
        TEST_EXPECT_EQ(ctx, &view[count - 1u], (first + (count - 1u)));
        TEST_EXPECT_EQ(ctx, allocations.attempts, 1u);
        TEST_EXPECT_EQ(ctx, allocations.bytes, (sizeof(T) * count));
        TEST_EXPECT_EQ(ctx, view.memory_attribution().allocation_size, allocations.bytes);
        TEST_EXPECT(ctx, moved.initialise(1u));
    }
    TEST_EXPECT(ctx, context.is_attribution_empty());
}

static void fixed_members(tests::TTestContext& ctx)
{
    using namespace shader;
    const rendering::shader_compiler::SLimits limits;
    exact_members<CSimpleString>(ctx, limits.include_roots);
    exact_members<SDefinition>(ctx, limits.definitions);
    exact_members<SEntry>(ctx, limits.entries);
    exact_members<CShaderCompileReport>(ctx, limits.entries);

    memory::CMemoryAllocator allocator{ nullptr, tests::allocate_test_memory, tests::deallocate_test_memory };
    memory::CMemoryContext source{ allocator }, target{ allocator };
    {
        tests::TMemoryContextScope scope{ &source };
        CCompileRequest request;
        CCompileGroup group;
        TEST_EXPECT(ctx, request.entries.initialise(2u));
        TEST_EXPECT(ctx, group.reports.initialise(2u));
        if ((request.entries.count() != 2u) || (group.reports.count() != 2u))
        {
            return;
        }
        SEntry& entry = request.entries[1u];
        TEST_EXPECT(ctx, entry.source_path.set("main.hlsl"));
        TEST_EXPECT(ctx, entry.definitions.initialise(1u));
        if (entry.definitions.count() != 1u) return;
        TEST_EXPECT(ctx, entry.definitions[0u].name.set("VALUE"));
        CShaderCompileReport& report = group.reports[1u];
        report.member = 1u;
        TEST_EXPECT(ctx, report.diagnostics.set("warning"));
        TEST_EXPECT(ctx, report.shader.requirements.set("Shader"));
        TEST_EXPECT(ctx, report.shader.bytes.resize(16u, 16u));
        const std::uint64_t bytes = source.get_live_allocated_bytes();
        TEST_EXPECT(ctx, memory::reattribute(request, &target));
        TEST_EXPECT(ctx, memory::reattribute(group, &target));
        TEST_EXPECT(ctx, source.is_attribution_empty());
        TEST_EXPECT_EQ(ctx, target.get_live_allocated_bytes(), bytes);
        TEST_EXPECT(ctx, entry.definitions[0u].value.set("3"));
        TEST_EXPECT(ctx, report.provenance.set("test"));
        const CCompileGroup moved{ std::move(group) };
        TEST_EXPECT_EQ(ctx, &moved.reports[1u], &report);
        TEST_EXPECT_EQ(ctx, moved.reports[1u].member, 1u);
        TEST_EXPECT_EQ(ctx, moved.memory_attribution().source, &target);
        TEST_EXPECT_EQ(ctx, request.memory_attribution().source, &target);
        TEST_EXPECT(ctx, source.is_attribution_empty());
    }
    {
        tests::TMemoryContextScope backing{ &source };
        TMembers<SEntry> entries;
        tests::TMemoryContextScope nested{ &target };
        TEST_EXPECT(ctx, entries.initialise(1u));
        if (entries.count() != 1u) return;
        TEST_EXPECT(ctx, entries[0u].entry_point.set("cs"));
        TEST_EXPECT_EQ(ctx, entries[0u].memory_attribution().source, &target);
        TEST_EXPECT_EQ(ctx, entries.memory_attribution().source_state, memory::EMemorySourceState::mixed);
        TEST_EXPECT(ctx, !memory::reattribute(entries, &target));
    }
    TEST_EXPECT(ctx, source.is_attribution_empty());
    TEST_EXPECT(ctx, target.is_attribution_empty());
}

static const char* const k_shader = R"(
#ifdef USE_INCLUDE_ROOT
#include "a.hlsli"
#else
#include "inc/a.hlsli"
#endif
#include "morphic_shader.hlsli"
struct V { float4 p : SV_Position; };
V vs(uint id : SV_VertexID) { V o; o.p = float4(id, VALUE, 0, 1); return o; }
float4 ps(V i) : SV_Target { return i.p; }
RWStructuredBuffer<uint> output : MV_SHADER_RESOURCE(u, 0, 0);
[numthreads(1,1,1)] void cs(uint3 id : SV_DispatchThreadID) { output[id.x] = VALUE; }
[maxvertexcount(3)] void gs(triangle V input[3], inout TriangleStream<V> stream)
{ for (uint i = 0; i < 3; ++i) stream.Append(input[i]); }
struct Patch { float edges[3] : SV_TessFactor; float inside : SV_InsideTessFactor; };
Patch patch(InputPatch<V,3> input) { Patch p; p.edges[0]=1; p.edges[1]=1; p.edges[2]=1; p.inside=1; return p; }
[domain("tri")][partitioning("integer")][outputtopology("triangle_cw")]
[outputcontrolpoints(3)][patchconstantfunc("patch")]
V hs(InputPatch<V,3> input, uint id : SV_OutputControlPointID) { return input[id]; }
[domain("tri")]
V ds(Patch p, float3 location : SV_DomainLocation, const OutputPatch<V,3> input)
{ V o; o.p = input[0].p * location.x + input[1].p * location.y + input[2].p * location.z; return o; }
)";

static const char* const k_unicode_shader =
    "#include \"\xc3\xa9\xf0\x9f\x98\x80.hlsli\"\n"
    "#include \"./\xc3\xa9\xf0\x9f\x98\x80.hlsli\"\n"
    "#warning retained Unicode source warning\n"
    "RWStructuredBuffer<uint> output:register(u0); [numthreads(1,1,1)] void main(){output[0]=UNICODE_VALUE;}";
static const char* const k_unicode_include = "#pragma once\n#define UNICODE_VALUE 7\n";

static bool make_bundle(CBakedDocumentBlock& block, bundle::CBundleView& view)
{
    CLiveDocument inventory;
    if (!tests::parse_document(
            R"({"main.hlsl":{},"inc":{"content":{"a.hlsli":{}}},"shared.hlsli":{},"bad.hlsl":{},"double.hlsl":{},"missing.hlsl":{},"escape.hlsl":{},"warning.hlsl":{},"morphic_shader.hlsli":{},"counter.hlsl":{},"push.hlsl":{},"wave.hlsl":{},"unicode.hlsl":{},"\u00e9\ud83d\ude00.hlsli":{}})",
            inventory))
    {
        return false;
    }
    const auto support = platform::filesystem::loadFile(
        test_environment::repository_path("rendering/shaders/morphic_shader.hlsli").c_str(), 1u);
    if (!support.is_ready())
    {
        return false;
    }
    const std::string support_text{ reinterpret_cast<const char*>(support.data()), support.size() };
    const char* const contents[]{
        k_shader, "#include \"../shared.hlsli\"\n", "#ifndef VALUE\n#define VALUE 3\n#endif\n", "this is not HLSL",
        "double value; float4 main() : SV_Target { return (float)value; }",
        "#include \"absent.hlsli\"\nfloat4 main():SV_Target{return 0;}",
        "#include \"../../outside.hlsli\"\nfloat4 main():SV_Target{return 0;}",
        "#warning development diagnostic\nfloat4 main():SV_Target{return 0;}", support_text.c_str(),
        "AppendStructuredBuffer<uint> output:register(u0); [numthreads(1,1,1)] void main(){output.Append(1);}",
        "struct P{uint x;}; [[vk::push_constant]] P p; RWStructuredBuffer<uint> output:register(u0); "
        "[numthreads(1,1,1)] void main(){output[0]=p.x;}",
        "RWStructuredBuffer<uint> output:register(u0); [numthreads(1,1,1)] void main(){output[0]=WaveGetLaneIndex();}",
        k_unicode_shader, k_unicode_include
    };
    const char* const names[]{ "main.hlsl", "a.hlsli", "shared.hlsli", "bad.hlsl", "double.hlsl", "missing.hlsl",
        "escape.hlsl", "warning.hlsl", "morphic_shader.hlsli", "counter.hlsl", "push.hlsl", "wave.hlsl",
        "unicode.hlsl", "\xc3\xa9\xf0\x9f\x98\x80.hlsli" };
    TPodVector<bundle::SBuildSource> sources;
    for (std::uint32_t i = 0u; i < 14u; ++i)
    {
        CNodeKey parent = inventory.root();
        if (i == 1u)
        {
            parent =
                inventory.object_child(inventory.object_child(parent, CStringView{ "inc" }), CStringView{ "content" });
        }
        if (!sources.push_back({ inventory.object_child(parent, CStringView{ names[i] }), contents[i] }))
        {
            return false;
        }
    }
    const bundle::detail::SBuildIo io{ nullptr,
        [](void*, const char* const source, std::size_t& size) noexcept {
            size = std::strlen(source);
            return true;
        },
        [](void*, const char* const source, const CByteView& output) noexcept {
            std::memcpy(output.data(), source, output.size());
            return true;
        } };
    return bundle::detail::build(inventory, inventory.root(), sources.const_view(), block, view, io).succeeded();
}

static bool populate(shader::CCompileRequest& request)
{
    if (!request.entries.initialise(10u))
    {
        return false;
    }
    const char* const entries[]{ "vs", "hs", "ds", "gs", "ps", "cs", "main", "main", "main", "main" };
    const char* const paths[]{ "main.hlsl", "main.hlsl", "main.hlsl", "main.hlsl", "main.hlsl", "main.hlsl", "bad.hlsl",
        "double.hlsl", "missing.hlsl", "escape.hlsl" };
    for (std::uint32_t i = 0u; i < 10u; ++i)
    {
        auto& entry = request.entries[i];
        if (!entry.source_path.set(paths[i]) || !entry.entry_point.set(entries[i]))
        {
            return false;
        }
        entry.stage = (i < 6u) ? static_cast<EStage>(i) : EStage::pixel;
    }
    return true;
}

static void check_reports(tests::TTestContext& ctx, const shader::CCompileGroup& group, const bool discarded)
{
    TEST_EXPECT(ctx, group.reports.count() == 10u);
    if (group.reports.count() != 10u)
    {
        return;
    }
    TEST_EXPECT(ctx, group.summary.succeeded == 6u);
    TEST_EXPECT(ctx, group.summary.failed == (discarded ? 3u : 4u));
    TEST_EXPECT(ctx, group.summary.not_executed == (discarded ? 1u : 0u));
    for (std::uint32_t i = 0u; i < 10u; ++i)
    {
        const auto& report = group.reports[i];
        if (discarded && (i == 9u))
        {
            TEST_EXPECT(ctx, report.member == i);
            TEST_EXPECT(ctx, report.status == EStatus::not_executed);
            TEST_EXPECT(ctx, group.summary.outcome == shader::EOutcome::interrupted);
            continue;
        }
        if (report.status !=
            ((i < 6u) ? EStatus::success : ((i == 7u) ? EStatus::unsupported_feature : EStatus::compilation_failed)))
        {
            std::cerr << "Shader member " << i << " status " << static_cast<unsigned int>(report.status) << ": "
                      << ((report.diagnostics.cstring() != nullptr) ? report.diagnostics.cstring() : "") << '\n';
        }
        TEST_EXPECT(ctx, report.member == i);
        TEST_EXPECT(ctx, (i < 6u) ? (report.status == EStatus::success) : (report.status != EStatus::success));
        TEST_EXPECT(ctx, (i < 6u) ? report.shader.view().is_ready() : !report.shader.view().is_ready());
        if (i == 7u)
        {
            TEST_EXPECT(ctx, report.status == EStatus::unsupported_feature);
        }
        if (i >= 6u)
        {
            TEST_EXPECT(ctx, report.diagnostics.length() != 0u);
        }
        TEST_EXPECT(ctx, report.source_path.length() != 0u);
    }
}

static void resource_groups(tests::TTestContext& ctx, texture_batch_tests::SFixture& rendering)
{
    filesystem_image::CImage image;
    texture_batch_tests::SResourceFixture fixture{ rendering };
    CLiveDocument document;
    TEST_EXPECT(ctx, tests::parse_document(R"({"roots":{}})", document) && image.adopt(std::move(document)));
    TEST_EXPECT(ctx, fixture.initialise());
    fixture.assets.set_filesystem(image);
    BundlePreparation prepared;
    TEST_EXPECT(ctx, make_bundle(prepared.block, prepared.view) && prepared.directory.prepare(prepared.view));
    std::uint64_t binding = 0u;
    TEST_EXPECT(ctx, image.reserve_bundle("shader:", binding));
    const auto source = fixture.assets.publish_bundle(prepared, binding, *fixture.client);
    TEST_EXPECT(ctx, source.status == EAssetStatus::success);
    for (int group = 0; group < 2; ++group)
    {
        ShaderCompileRequest request;
        request.bundle = source.asset;
        TEST_EXPECT(ctx, request.input.entries.initialise(2u));
        for (std::uint32_t i = 0; i < 2u; ++i)
        {
            auto& entry = request.input.entries[i];
            TEST_EXPECT(ctx, entry.source_path.set(i ? "bad.hlsl" : "main.hlsl"));
            TEST_EXPECT(ctx, entry.entry_point.set(i ? "main" : "cs"));
            entry.stage = EStage::compute;
        }
        TEST_EXPECT(ctx, fixture.submit(std::move(request), 600 + group));
    }
    TEST_EXPECT(ctx, tests::wait_until(rendering.conversion, [&]() noexcept {
        fixture.pump(); return rendering.package->batch_client()->outstanding() == 4u;
    }));
    texture_batch_tests::SConcurrentJobs workers{ rendering };
    TEST_EXPECT(ctx, workers.acquire());
    fixture.dispose(ctx, source.asset, 602);
    fixture.assets.complete_disposals();
    TEST_EXPECT(ctx, fixture.messages.empty());
    TEST_EXPECT(ctx, workers.start(4u));
    workers.join();
    for (auto& worker : workers.workers) TEST_EXPECT(ctx, workers.complete(worker, threading::EBatchCompletion::executed));
    rendering::SResourceResult groups[2];
    bool seen[2]{};
    for (int i = 0; i < 2; ++i)
    {
        rendering::SResourceResult result;
        std::int32_t slot = -1;
        const bool received = tests::wait_until(rendering.conversion, [&]() noexcept { return fixture.receive(result, slot); });
        TEST_EXPECT(ctx, received && slot >= 600 && slot < 602);
        if (!received || slot < 600 || slot >= 602) return;
        TEST_EXPECT(ctx, !seen[slot - 600] && result.status == EAssetStatus::success);
        seen[slot - 600] = true;
        groups[slot - 600] = std::move(result);
    }
    BundleDisposedNotification notification;
    std::int32_t slot;
    TEST_EXPECT(ctx, tests::wait_until(rendering.conversion, [&]() noexcept { return fixture.receive_host(notification, slot); }));
    TEST_EXPECT(ctx, notification.asset == source.asset);
    TEST_EXPECT(ctx, (slot == threading::k_uncorrelated_slot));
    TEST_EXPECT(ctx, (fixture.messages.empty() && (fixture.client->reserved_replies == 0u)));
    // Source bundle is gone; successful artifacts and failed-member reports survive.
    for (const auto& result : groups)
    {
        const auto& group = result.shaders;
        TEST_EXPECT(ctx, group.summary.succeeded == 1u && group.summary.failed == 1u);
        TEST_EXPECT(ctx, group.reports[0u].shader.view().is_ready() && group.reports[1u].diagnostics.length() != 0u);
    }
    TEST_EXPECT(ctx, fixture.valid && fixture.assets.is_idle() && !fixture.requests->pending());
}

static void saturated_group_reuse(tests::TTestContext& ctx, texture_batch_tests::SFixture& fixture)
{
    constexpr std::uint32_t queued = threading::k_batch_channel_capacity;
    constexpr std::uint32_t count = queued + 1u;
    CBakedDocumentBlock block;
    bundle::CBundleView sources;
    shader::CCompileRequest request;
    const bool ready = make_bundle(block, sources) && request.entries.initialise(count);
    TEST_EXPECT(ctx, ready);
    if (!ready) return;
    for (std::uint32_t i = 0u; i < count; ++i)
    {
        shader::SEntry& entry = request.entries[i];
        TEST_EXPECT(ctx, entry.source_path.set("main.hlsl") && entry.entry_point.set("cs"));
        entry.stage = EStage::compute;
    }

    //  Drain callbacks before releasing either borrowed input, including on early return.
    texture_batch_tests::SStopRendering stop{ fixture };
    const bool started = fixture.start(true);
    TEST_EXPECT(ctx, started);
    if (!started) return;
    threading::SBatchResponse stale;
    for (std::int32_t pass = 0; pass < 2; ++pass)
    {
        texture_batch_tests::SLocalWork message;
        message.set_async_slot(510 + pass);
        message.assign_payload(ShaderCompileWork{ &request, sources });
        TEST_EXPECT(ctx, fixture.package->post(message));
        TEST_EXPECT_EQ(ctx, fixture.package->batch.outstanding(), queued);
        //  The final member ran inline. A previous occupant's terminal cannot retire a new job.
        if (pass)
        {
            const bool accepted = fixture.package->shaders.complete(stale);
            TEST_EXPECT(ctx, !accepted);
            if (accepted) return;
        }
        texture_batch_tests::SLocalReply reply;
        for (std::uint32_t i = 0u; i < queued; ++i)
        {
            TEST_EXPECT(ctx, !fixture.package->read(reply));
            const bool acquired = fixture.acquire();
            TEST_EXPECT(ctx, acquired);
            if (!acquired) return;
            if (!i)
            {
                //  Execute the earliest callback through the address published before growth.
                TEST_EXPECT_EQ(ctx, fixture.held.memory_context, test_environment::rendering_memory_context());
                tests::TMemoryContextScope memory{ fixture.held.memory_context };
                fixture.held.function(fixture.held.object);
                stale = { fixture.held.correlation, threading::EBatchCompletion::executed };
                TEST_EXPECT(ctx, fixture.complete(stale.completion));
            }
            else
            {
                TEST_EXPECT(ctx, fixture.complete(threading::EBatchCompletion::discarded_context_install_failed));
            }
        }
        TEST_EXPECT(ctx, fixture.package->read(reply));
        TEST_EXPECT_EQ(ctx, reply.query_async_slot(), (510 + pass));
        const ShaderCompileResult* const result = reply.owner().payload<ShaderCompileResult>();
        TEST_EXPECT(ctx, result && (result->group.reports.count() == count));
        if (!result || (result->group.reports.count() != count))
        {
            return;
        }
        TEST_EXPECT_EQ(ctx, result->status, EStatus::success);
        TEST_EXPECT_EQ(ctx, result->group.summary.outcome, shader::EOutcome::interrupted);
        TEST_EXPECT_EQ(ctx, result->group.summary.succeeded, 2u);
        TEST_EXPECT_EQ(ctx, result->group.summary.failed, 0u);
        TEST_EXPECT_EQ(ctx, result->group.summary.not_executed, (queued - 1u));
        for (std::uint32_t i = 0u; i < count; ++i)
        {
            const shader::CShaderCompileReport& report = result->group.reports[i];
            TEST_EXPECT_EQ(ctx, report.member, i);
            const bool executed = !i || (i == queued);
            TEST_EXPECT_EQ(ctx, report.status, (executed ? EStatus::success : EStatus::not_executed));
        }
        TEST_EXPECT(ctx, !fixture.package->read(reply));
        TEST_EXPECT(ctx, !fixture.package->shaders.pending() && !fixture.package->batch.outstanding());
    }
}

static void run(tests::TTestContext& ctx, texture_batch_tests::SFixture& fixture)
{
    saturated_group_reuse(ctx, fixture);
    for (std::uint32_t pass = 0u; pass < 3u; ++pass)
    {
        const bool queued = (pass != 0u);
        const bool discarded = (pass == 2u);
        CBakedDocumentBlock block;
        bundle::CBundleView sources;
        shader::CCompileRequest request;
        TEST_EXPECT(ctx, make_bundle(block, sources));
        TEST_EXPECT(ctx, populate(request));
        if (!sources.is_ready() || (request.entries.count() != 10u))
        {
            return;
        }
        const bool started = fixture.start(queued);
        TEST_EXPECT(ctx, started);
        if (!started)
        {
            return;
        }
        texture_batch_tests::SStopRendering stop{ fixture };
        texture_batch_tests::SLocalWork message;
        message.set_async_slot(501);
        message.assign_payload(ShaderCompileWork{ &request, sources });
        TEST_EXPECT(ctx, fixture.package->post(message));
        if (queued)
        {
            threading::SBatchWork jobs[10];
            for (std::uint32_t i = 0u; i < 10u; ++i)
            {
                const bool acquired =
                    tests::wait_until(fixture.conversion, [&]() noexcept { return fixture.acquire(); });
                TEST_EXPECT(ctx, acquired);
                if (!acquired)
                {
                    return;
                }
                jobs[i] = fixture.held;
                fixture.held = {};
            }
            fixture.package->request_exit();
            // Complete in reverse order; all accepted jobs still run before drain.
            for (std::uint32_t i = 10u; i != 0u; --i)
            {
                auto& job = jobs[i - 1u];
                if (discarded && (i == 10u))
                {
                    TEST_EXPECT(ctx, job.requester->complete({ job.correlation,
                                         threading::EBatchCompletion::discarded_requester_exiting }));
                    continue;
                }
                TEST_EXPECT(ctx, fixture.module.prepare_batch_thread(thread_ids::batch_runner_00, job.memory_context));
                tests::TMemoryContextScope memory{ job.memory_context };
                job.function(job.object);
                TEST_EXPECT(ctx, job.requester->complete({ job.correlation, threading::EBatchCompletion::executed }));
            }
        }
        texture_batch_tests::SLocalReply response;
        const bool received =
            tests::wait_until(fixture.conversion, [&]() noexcept { return fixture.package->read(response); });
        TEST_EXPECT(ctx, received);
        if (!received)
        {
            return;
        }
        block = {};   // Reports must be independent of bundle storage.
        request = {};
        const auto* const result = response.owner().payload<ShaderCompileResult>();
        TEST_EXPECT(ctx, result != nullptr);
        if (result != nullptr)
        {
            TEST_EXPECT(ctx, result->status == EStatus::success);
            check_reports(ctx, result->group, discarded);
        }
        response = {};
        fixture.stop();
        TEST_EXPECT(ctx, test_environment::rendering_memory_context()->is_attribution_empty());
    }
}

static void options_and_admission(tests::TTestContext& ctx, texture_batch_tests::SFixture& fixture)
{
    CBakedDocumentBlock block;
    bundle::CBundleView sources;
    shader::CCompileRequest request;
    TEST_EXPECT(ctx, make_bundle(block, sources));
    TEST_EXPECT(ctx, request.entries.initialise(1u));
    auto& entry = request.entries[0u];
    TEST_EXPECT(ctx, entry.source_path.set("warning.hlsl") && entry.entry_point.set("main"));
    entry.stage = EStage::pixel;
    const bool started = fixture.start(false);
    TEST_EXPECT(ctx, started);
    if (!started)
    {
        return;
    }
    texture_batch_tests::SStopRendering stop{ fixture };
    for (std::uint32_t mode = 0u; mode < 3u; ++mode)
    {
        entry.options.debug = static_cast<shader::EDebug>(mode);
        entry.options.target = static_cast<shader::ETarget>(mode);
        entry.options.optimisation = shader::EOptimisation::level_3;
        entry.options.warnings_as_errors = (mode == 2u);
        auto response = fixture.operation<ShaderCompileWork, ShaderCompileResult>(
            ctx, { &request, sources }, 701, false, threading::EBatchCompletion::executed, false);
        const auto* const result = response.payload<ShaderCompileResult>();
        TEST_EXPECT(ctx, (result != nullptr) && (result->status == EStatus::success));
        if ((result == nullptr) || (result->group.reports.count() != 1u))
        {
            return;
        }
        const auto& report = result->group.reports[0u];
        TEST_EXPECT(ctx, report.status == ((mode == 2u) ? EStatus::compilation_failed : EStatus::success));
        TEST_EXPECT(ctx, report.diagnostics.length() != 0u);
    }
    TEST_EXPECT(ctx, entry.source_path.set("main.hlsl") && entry.entry_point.set("cs"));
    entry.stage = EStage::compute;
    entry.options = {};
    entry.options.target = shader::ETarget::vulkan_1_3;
    TEST_EXPECT(ctx, request.definitions.initialise(1u) && entry.definitions.initialise(1u));
    TEST_EXPECT(ctx, request.definitions[0u].name.set("VALUE") && request.definitions[0u].value.set("0"));
    TEST_EXPECT(ctx, entry.definitions[0u].name.set("VALUE") && entry.definitions[0u].value.set("3"));
    {
        auto response = fixture.operation<ShaderCompileWork, ShaderCompileResult>(
            ctx, { &request, sources }, 702, false, threading::EBatchCompletion::executed, false);
        const auto* const result = response.payload<ShaderCompileResult>();
        TEST_EXPECT(ctx, (result != nullptr) && (result->group.summary.succeeded == 1u));
        if ((result != nullptr) && (result->group.reports.count() == 1u))
        {
            const char* const provenance = result->group.reports[0u].provenance.cstring();
            TEST_EXPECT(ctx, (provenance != nullptr) && (std::strstr(provenance, "define=VALUE=3") != nullptr) &&
                                 (std::strstr(provenance, "define=VALUE=0") == nullptr));
        }
    }
    TEST_EXPECT(ctx, request.include_roots.initialise(2u));
    TEST_EXPECT(ctx, request.include_roots[0u].set("absent") && request.include_roots[1u].set("inc"));
    TEST_EXPECT(ctx, request.definitions[0u].name.set("USE_INCLUDE_ROOT") && request.definitions[0u].value.set("1"));
    {
        auto response = fixture.operation<ShaderCompileWork, ShaderCompileResult>(
            ctx, { &request, sources }, 705, false, threading::EBatchCompletion::executed, false);
        const auto* const result = response.payload<ShaderCompileResult>();
        TEST_EXPECT(ctx, (result != nullptr) && (result->group.summary.succeeded == 1u));
    }
    TEST_EXPECT(ctx, entry.definitions[0u].name.set("MV_SHADER_SPIRV"));
    {
        auto response = fixture.operation<ShaderCompileWork, ShaderCompileResult>(
            ctx, { &request, sources }, 703, false, threading::EBatchCompletion::executed, false);
        const auto* const result = response.payload<ShaderCompileResult>();
        TEST_EXPECT(ctx, (result != nullptr) && (result->status == EStatus::invalid_input));
    }
    shader::CCompileRequest oversized;
    TEST_EXPECT(ctx, oversized.entries.initialise(257u));
    auto response = fixture.operation<ShaderCompileWork, ShaderCompileResult>(
        ctx, { &oversized, sources }, 704, false, threading::EBatchCompletion::executed, false);
    const auto* const result = response.payload<ShaderCompileResult>();
    TEST_EXPECT(ctx, (result != nullptr) && (result->status == EStatus::limit_exceeded));
}

static void poc(tests::TTestContext& ctx, texture_batch_tests::SFixture& fixture)
{
    namespace fs = std::filesystem;
    const fs::path root = test_environment::repository_path("tests/shader/fixtures/poc/hlsl");
    std::vector<std::string> paths;
    for (const auto& entry : fs::recursive_directory_iterator(root))
    {
        if (entry.is_regular_file())
        {
            paths.push_back(entry.path().u8string());
        }
    }
    CLiveDocument inventory;
    TEST_EXPECT(ctx, inventory.initialise());
    TPodVector<bundle::SBuildSource> files;
    for (const auto& path : paths)
    {
        const auto relative = fs::relative(fs::u8path(path), root);
        auto parent = inventory.root();
        for (auto part = relative.begin(); part != relative.end(); ++part)
        {
            const auto name = part->u8string();
            auto node = inventory.object_child(parent, CStringView{ name.c_str() });
            if (!node.is_valid())
            {
                node = tests::add_document_child(
                    ctx, inventory, parent, inventory.create_object(CStringView{ name.c_str() }));
            }
            auto next = part;
            if (++next == relative.end())
            {
                TEST_EXPECT(ctx, files.push_back({ node, path.c_str() }));
                break;
            }
            parent = inventory.object_child(node, CStringView{ "content" });
            if (!parent.is_valid())
            {
                parent =
                    tests::add_document_child(ctx, inventory, node, inventory.create_object(CStringView{ "content" }));
            }
        }
    }
    CBakedDocumentBlock block;
    bundle::CBundleView sources;
    TEST_EXPECT(ctx, bundle::build(inventory, inventory.root(), files.const_view(), block, sources).succeeded());
    if (!sources.is_ready())
    {
        return;
    }
    shader::CCompileRequest request;
    TEST_EXPECT(ctx, request.entries.initialise(1u));
    auto& entry = request.entries[0u];
    TEST_EXPECT(ctx, entry.source_path.set("shaders/simple.hlsl"));
    const bool started = fixture.start(false);
    TEST_EXPECT(ctx, started);
    if (!started)
    {
        return;
    }
    texture_batch_tests::SStopRendering stop{ fixture };
    for (const bool pixel : { false, true })
    {
        entry.stage = pixel ? EStage::pixel : EStage::vertex;
        TEST_EXPECT(ctx, entry.entry_point.set(pixel ? "ps" : "vs"));
        auto response = fixture.operation<ShaderCompileWork, ShaderCompileResult>(
            ctx, { &request, sources }, 801, false, threading::EBatchCompletion::executed, false);
        const auto* const result = response.payload<ShaderCompileResult>();
        TEST_EXPECT(ctx, (result != nullptr) && (result->group.reports.count() == 1u));
        if ((result != nullptr) && (result->group.reports.count() == 1u))
        {
            const auto& report = result->group.reports[0u];
            if (report.status != EStatus::success)
            {
                std::cerr << "PoC simple shader: "
                          << ((report.diagnostics.cstring() != nullptr) ? report.diagnostics.cstring()
                                                                        : "no diagnostics")
                          << '\n';
            }
            TEST_EXPECT(ctx, report.status == EStatus::success);
        }
    }
}

static void compiler_scratch(tests::TTestContext& ctx)
{
    using namespace shader;
    using rendering::shader_compiler::SLimits;
    using rendering::shader_compiler::compile;
    using rendering::shader_compiler::validate_request;
    CBakedDocumentBlock block;
    bundle::CBundleView sources;
    CCompileRequest request;
    TEST_EXPECT(ctx, make_bundle(block, sources));
    TEST_EXPECT(ctx, request.entries.initialise(1u));
    auto& entry = request.entries[0u];
    entry.stage = EStage::compute;
    {
        CShaderCompileReport report;
        compile(request, 0u, sources, {}, report);
        TEST_EXPECT(ctx, report.status == EStatus::invalid_input);
        TEST_EXPECT(ctx, !report.shader.view().is_ready());
        TEST_EXPECT(ctx, entry.source_path.set("main.hlsl"));
        compile(request, 0u, sources, {}, report);
        TEST_EXPECT(ctx, report.status == EStatus::invalid_input);
        TEST_EXPECT(ctx, !report.shader.view().is_ready());
    }
    TEST_EXPECT(ctx, entry.source_path.set("./INC/../MAIN.hlsl") && entry.entry_point.set("cs"));
    TEST_EXPECT(ctx, request.include_roots.initialise(1u) && request.include_roots[0u].set("inc"));
    TEST_EXPECT(ctx, request.definitions.initialise(2u));
    TEST_EXPECT(ctx, request.definitions[0u].name.set("VALUE") && request.definitions[0u].value.set("2"));
    TEST_EXPECT(ctx, request.definitions[1u].name.set("USE_INCLUDE_ROOT"));
    TEST_EXPECT(ctx, entry.definitions.initialise(1u));
    TEST_EXPECT(ctx, entry.definitions[0u].name.set("VALUE") && entry.definitions[0u].value.set("4"));

    //  Validation must neither allocate nor accept the document-specific
    //  modified NUL encoding, surrogate encodings, overlong or truncated UTF-8.
    for (const char* const invalid : { "bad\xc0\x80", "bad\xc1\x81", "bad\xed\xa0\x80", "bad\xf4\x90\x80\x80", "bad\xe2\x82" })
    {
        TEST_EXPECT(ctx, request.definitions[1u].value.set(invalid));
        TEST_EXPECT(ctx, validate_request(request, {}) == EStatus::invalid_input);
    }
    TEST_EXPECT(ctx, request.definitions[1u].value.set("x\0y", 3u));
    TEST_EXPECT(ctx, validate_request(request, {}) == EStatus::invalid_input);
    TEST_EXPECT(ctx, request.definitions[1u].value.set("\xc2\xa3\xf0\x9f\x98\x80"));
    tests::TAllocationFailureFixture validation_failure;
    validation_failure.reject_all = true;
    memory::CMemoryAllocator validation_allocator{ &validation_failure, tests::allocate_with_failure, tests::deallocate_test_memory };
    memory::CMemoryContext validation_context{ validation_allocator };
    auto* const previous = memory::set_thread_memory_context(&validation_context);
    const auto valid = validate_request(request, {});
    (void)memory::set_thread_memory_context(previous);
    TEST_EXPECT(ctx, valid == EStatus::success && validation_failure.attempts == 0u);
    TEST_EXPECT(ctx, validation_context.is_attribution_empty());
    TEST_EXPECT(ctx, request.definitions[1u].value.set("\"\xc2\xa3\xf0\x9f\x98\x80\""));
    for (const char* const invalid : { "../main.hlsl", "a/../../main.hlsl", "/main.hlsl", "C:\\main.hlsl", "a/..", "." })
    {
        TEST_EXPECT(ctx, entry.source_path.set(invalid));
        TEST_EXPECT(ctx, validate_request(request, {}) == EStatus::invalid_input);
    }
    TEST_EXPECT(ctx, entry.source_path.set("./INC\\../UNICODE.hlsl") && entry.entry_point.set("main"));

    for (const auto scenario : { 0u, 1u, 2u, 3u })
    {
        entry.options.debug = ((scenario & 1u) == 0u) ? EDebug::none : EDebug::source_debug;
        const bool include_limit = scenario >= 2u;
        SLimits limits;
        if (include_limit) limits.source_bytes = std::strlen(k_unicode_shader);
        tests::TAllocationFailureFixture baseline;
        memory::CMemoryAllocator allocator{ &baseline, tests::allocate_with_failure, tests::deallocate_test_memory };
        memory::CMemoryContext context{ allocator };
        auto* const saved = memory::set_thread_memory_context(&context);
        {
            CShaderCompileReport report;
            compile(request, 0u, sources, limits, report);
            TEST_EXPECT(ctx, report.status == (include_limit ? EStatus::limit_exceeded : EStatus::success));
            TEST_EXPECT(ctx, report.shader.view().is_ready() == !include_limit);
            if (!include_limit)
            {
                const CByteBuffer& bytes = report.shader.bytes;
                TEST_EXPECT(ctx, ((bytes.capacity() == bytes.size()) && (bytes.align() >= 16u) &&
                    ((reinterpret_cast<std::uintptr_t>(bytes.data()) & 15u) == 0u)));
            }
            const std::string provenance{ (report.provenance.cstring() != nullptr) ? report.provenance.cstring() : "" };
            TEST_EXPECT(ctx, (provenance.find("define=USE_INCLUDE_ROOT=\"\xc2\xa3\xf0\x9f\x98\x80\"\ndefine=VALUE=4\n") != std::string::npos));
            TEST_EXPECT(ctx, provenance.find("define=VALUE=2\n") == std::string::npos);
            const char* const dependency = "source=\xc3\xa9\xf0\x9f\x98\x80.hlsli;";
            const auto first = provenance.find(dependency);
            TEST_EXPECT(ctx, (first != std::string::npos) == !include_limit);
            if (!include_limit) TEST_EXPECT(ctx, provenance.find(dependency, first + 1u) == std::string::npos);
        }
        (void)memory::set_thread_memory_context(saved);
        TEST_EXPECT(ctx, context.is_attribution_empty());
        const auto attempts = baseline.attempts;
        TEST_EXPECT(ctx, attempts != 0u);
        //  Sweep successful compilation and include-limit reporting, including
        //  callbacks, diagnostics/provenance and the final retained artifact.
        for (std::size_t attempt = 0u; attempt < attempts; ++attempt)
        {
            baseline = {};
            baseline.fail_on = attempt;
            auto* const restored = memory::set_thread_memory_context(&context);
            {
                CShaderCompileReport report;
                compile(request, 0u, sources, limits, report);
                TEST_EXPECT(ctx, baseline.failed);
                TEST_EXPECT(ctx, report.status == EStatus::allocation_failed);
                TEST_EXPECT(ctx, !report.shader.view().is_ready());
            }
            (void)memory::set_thread_memory_context(restored);
            TEST_EXPECT(ctx, context.is_attribution_empty());
        }
    }
    TEST_EXPECT(ctx, entry.source_path.set("unicode.hlsl") && entry.entry_point.set("main"));
    //  A supplementary code point exercises both directions of DXC's wide
    //  interface. Repeated includes and the preprocessing pass share one budget.
    SLimits unicode_limits;
    unicode_limits.source_bytes = std::strlen(k_unicode_shader) + std::strlen(k_unicode_include);
    CShaderCompileReport report;
    compile(request, 0u, sources, unicode_limits, report);
    TEST_EXPECT(ctx, report.status == EStatus::success && report.shader.view().is_ready());
    const std::string provenance{ (report.provenance.cstring() != nullptr) ? report.provenance.cstring() : "" };
    const char* const dependency = "source=\xc3\xa9\xf0\x9f\x98\x80.hlsli;";
    const auto first = provenance.find(dependency);
    TEST_EXPECT(ctx, first != std::string::npos);
    TEST_EXPECT(ctx, provenance.find(dependency, first + 1u) == std::string::npos);
    TEST_EXPECT(ctx, report.diagnostics.length() != 0u);

    // Grow provenance while constructing the argument, then append another definition.
    const std::string large(unicode_limits.definition_bytes, 'x');
    TEST_EXPECT(ctx, request.definitions[1u].value.set(large.c_str()));
    compile(request, 0u, sources, unicode_limits, report);
    const std::string definitions = "define=USE_INCLUDE_ROOT=" + large + "\ndefine=VALUE=4\n";
    TEST_EXPECT(ctx, ((report.status == EStatus::success) && report.provenance.cstring() &&
        std::strstr(report.provenance.cstring(), definitions.c_str())));
}

static void group_limits(tests::TTestContext& ctx, const ShaderCompileWork& work,
    rendering::shader_compiler::SLimits policy, const shader::CShaderCompileReport& compiled)
{
    //  The group owns the report array, then takes on the compiler's retained allocations.
    constexpr std::size_t base = sizeof(shader::CCompileGroup) + sizeof(shader::CShaderCompileReport);
    const std::size_t total = base + static_cast<std::size_t>(compiled.memory_attribution().allocation_size);
    threading::SBatchShared shared;
    threading::CThreadControlState control;
    threading::CWaitPredicate wake;
    threading::CBatchClient batch{ shared, control, wake, module_ids::executable, &shared };
    for (const std::size_t budget : { (base - 1u), base, (total - 1u), total })
    {
        policy.group_bytes = budget;
        ShaderCompileResult result;
        rendering::CShaderRequests requests{ batch, &result,
            [](void* const client, const std::int32_t, ShaderCompileResult&& response) noexcept {
                *static_cast<ShaderCompileResult*>(client) = std::move(response);
            }, policy };
        TEST_EXPECT(ctx, requests.initialise());
        TEST_EXPECT(ctx, requests.submit(work, 0));
        TEST_EXPECT(ctx, !requests.pending());
        if (budget < base)
        {
            TEST_EXPECT_EQ(ctx, result.status, EStatus::limit_exceeded);
            TEST_EXPECT_EQ(ctx, result.group.reports.count(), 0u);
            continue;
        }
        TEST_EXPECT_EQ(ctx, result.status, EStatus::success);
        TEST_EXPECT_EQ(ctx, result.group.reports.count(), 1u);
        if (result.group.reports.count() != 1u) return;
        const shader::CShaderCompileReport& report = result.group.reports[0u];
        TEST_EXPECT_EQ(ctx, report.status, ((budget == total) ? EStatus::success : EStatus::limit_exceeded));
        TEST_EXPECT_EQ(ctx, report.shader.view().is_ready(), (budget == total));
        TEST_EXPECT_EQ(ctx, (sizeof(shader::CCompileGroup) + result.group.memory_attribution().allocation_size),
            ((budget == total) ? total : base));
    }
}

static void limits(tests::TTestContext& ctx)
{
    using namespace shader;
    using rendering::shader_compiler::SLimits;
    using rendering::shader_compiler::compile;
    using rendering::shader_compiler::initialise_compiler;
    using rendering::shader_compiler::validate_request;
    CBakedDocumentBlock block;
    bundle::CBundleView sources;
    CCompileRequest request;
    TEST_EXPECT(ctx, make_bundle(block, sources));
    TEST_EXPECT(ctx, request.entries.initialise(1u));
    auto& entry = request.entries[0u];
    TEST_EXPECT(ctx, entry.source_path.set("main.hlsl") && entry.entry_point.set("cs"));
    entry.stage = EStage::compute;
    TEST_EXPECT(ctx, initialise_compiler());
    for (std::uint32_t limit = 0u; limit < 3u; ++limit)
    {
        SLimits policy;
        if (limit == 0u)
        {
            policy.file_bytes = 16u;
        }
        if (limit == 1u)
        {
            policy.source_bytes = std::strlen(k_shader);
        }
        if (limit == 2u)
        {
            policy.artifact_bytes = 16u;
        }
        CShaderCompileReport report;
        compile(request, 0u, sources, policy, report);
        TEST_EXPECT(ctx, report.status == EStatus::limit_exceeded);
        TEST_EXPECT(ctx, !report.shader.view().is_ready());
    }
    TEST_EXPECT(ctx, entry.source_path.set("warning.hlsl") && entry.entry_point.set("main"));
    entry.stage = EStage::pixel;
    SLimits policy;
    policy.diagnostic_bytes = 20u;
    CShaderCompileReport report;
    compile(request, 0u, sources, policy, report);
    TEST_EXPECT(ctx, report.status == EStatus::success);
    TEST_EXPECT(ctx, report.diagnostics_truncated && (report.diagnostics.length() <= 20u));
    TEST_EXPECT(ctx, report.shader.view().is_ready());
    policy.request_bytes = sizeof(CCompileRequest) + sizeof(SEntry) + sizeof("warning.hlsl") + sizeof("main");
    TEST_EXPECT_EQ(ctx, validate_request(request, policy), EStatus::success);
    group_limits(ctx, { &request, sources }, policy, report);
    --policy.request_bytes;
    TEST_EXPECT_EQ(ctx, validate_request(request, policy), EStatus::limit_exceeded);
    entry.stage = EStage::compute;
    for (const char* const path : { "counter.hlsl", "push.hlsl", "wave.hlsl" })
    {
        TEST_EXPECT(ctx, entry.source_path.set(path));
        compile(request, 0u, sources, SLimits{}, report);
        TEST_EXPECT(ctx, report.status == EStatus::unsupported_feature);
        TEST_EXPECT(ctx, !report.shader.view().is_ready());
    }
}

}   //  namespace shader_batch_tests

#endif   //  TESTS_TEST_SUITES_SHADERBATCH_CASES_HPP_INCLUDED
