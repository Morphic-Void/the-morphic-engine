
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    pipeline_native.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    09 Dec 26
//
//  Installed-driver creation and controlled partial native-child cleanup.

#include "rendering/runtime/vulkan/pipeline/vulkan_pipeline_native.hpp"
#include "tests/support/test_context.hpp"
#include <algorithm>
#include <cstdio>
#include <atomic>
#include <thread>
#include <vector>

namespace pipeline_tests
{

using namespace rendering::vulkan;
bool runtime_inputs(tests::TTestContext& test, shader::CShaderCompileReport (&runtime)[2]);

struct SFaultDriver
{
    tests::TTestContext* test{};
    unsigned fail{}, calls{}, destroyed{};
    bool failed_handle{};
    const char* missing{};
    std::vector<unsigned> live;
};
static SFaultDriver* driver{};
static std::atomic<bool> hold_native{}, entered_native{}, release_native{};

template<typename Handle> static Handle handle(const std::uintptr_t value) noexcept
{
    if constexpr (std::is_pointer_v<Handle>) return reinterpret_cast<Handle>(value);
    else return static_cast<Handle>(value);
}

template<typename Handle> static VkResult create_handle(Handle* const output) noexcept
{
    ++driver->calls;
    const bool failed = driver->calls == driver->fail;
    if (!failed || driver->failed_handle)
    {
        *output = handle<Handle>(driver->calls);
        driver->live.push_back(driver->calls);
    }
    return failed ? VK_ERROR_OUT_OF_DEVICE_MEMORY : VK_SUCCESS;
}

static VKAPI_ATTR VkResult VKAPI_CALL module(VkDevice, const VkShaderModuleCreateInfo* const info,
    const VkAllocationCallbacks* const allocator, VkShaderModule* const output)
{
    TEST_EXPECT(*driver->test, (!allocator && !info->pNext && !info->flags && info->codeSize && info->pCode));
    return create_handle(output);
}
static VKAPI_ATTR VkResult VKAPI_CALL pass(VkDevice, const VkRenderPassCreateInfo* const info,
    const VkAllocationCallbacks* const allocator, VkRenderPass* const output)
{
    TEST_EXPECT(*driver->test, (!allocator && !info->pNext && !info->flags && (info->attachmentCount == 1u) &&
        (info->subpassCount == 1u) && (info->pAttachments[0].samples == VK_SAMPLE_COUNT_1_BIT) &&
        (info->pSubpasses[0].colorAttachmentCount == 1u) && !info->pSubpasses[0].pDepthStencilAttachment));
    return create_handle(output);
}
static VKAPI_ATTR VkResult VKAPI_CALL layout(VkDevice, const VkPipelineLayoutCreateInfo* const info,
    const VkAllocationCallbacks* const allocator, VkPipelineLayout* const output)
{
    TEST_EXPECT(*driver->test, (!allocator && !info->pNext && !info->flags && !info->setLayoutCount && !info->pushConstantRangeCount));
    return create_handle(output);
}
static VKAPI_ATTR VkResult VKAPI_CALL pipeline(VkDevice, const VkPipelineCache cache, const std::uint32_t count,
    const VkGraphicsPipelineCreateInfo* const info, const VkAllocationCallbacks* const allocator, VkPipeline* const output)
{
    TEST_EXPECT(*driver->test, (!cache && (count == 1u) && !allocator && !info->pNext && !info->flags &&
        (info->stageCount == 2u) && !info->subpass && !info->basePipelineHandle && (info->basePipelineIndex == -1)));
    TEST_EXPECT(*driver->test, ((info->pStages[0].stage == VK_SHADER_STAGE_VERTEX_BIT) &&
        (info->pStages[1].stage == VK_SHADER_STAGE_FRAGMENT_BIT) && !info->pStages[0].pSpecializationInfo &&
        !info->pStages[1].pSpecializationInfo && !std::strcmp(info->pStages[0].pName, "triangle_vs") &&
        !std::strcmp(info->pStages[1].pName, "triangle_ps")));
    TEST_EXPECT(*driver->test, (!info->pVertexInputState->vertexBindingDescriptionCount &&
        !info->pVertexInputState->vertexAttributeDescriptionCount &&
        (info->pInputAssemblyState->topology == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST) && !info->pInputAssemblyState->primitiveRestartEnable));
    TEST_EXPECT(*driver->test, (!info->pRasterizationState->depthClampEnable && !info->pRasterizationState->rasterizerDiscardEnable &&
        !info->pRasterizationState->depthBiasEnable && !info->pRasterizationState->cullMode &&
        (info->pRasterizationState->polygonMode == VK_POLYGON_MODE_FILL) && (info->pRasterizationState->lineWidth == 1.0f)));
    TEST_EXPECT(*driver->test, (!info->pMultisampleState->sampleShadingEnable && !info->pMultisampleState->alphaToCoverageEnable &&
        !info->pMultisampleState->alphaToOneEnable && !info->pDepthStencilState->depthTestEnable &&
        !info->pDepthStencilState->depthWriteEnable && !info->pDepthStencilState->stencilTestEnable));
    TEST_EXPECT(*driver->test, (!info->pColorBlendState->logicOpEnable && (info->pColorBlendState->attachmentCount == 1u) &&
        !info->pColorBlendState->pAttachments[0].blendEnable && (info->pColorBlendState->pAttachments[0].colorWriteMask == 15u) &&
        (info->pDynamicState->dynamicStateCount == 2u) && (info->pDynamicState->pDynamicStates[0] == VK_DYNAMIC_STATE_VIEWPORT) &&
        (info->pDynamicState->pDynamicStates[1] == VK_DYNAMIC_STATE_SCISSOR)));
    if (hold_native.load(std::memory_order_acquire))
    {
        entered_native.store(true, std::memory_order_release);
        while (!release_native.load(std::memory_order_acquire)) std::this_thread::yield();
    }
    return create_handle(output);
}
template<typename Handle> static void destroyed(const Handle value) noexcept
{
    // A duplicate destruction must not mask a different leaked handle.
    const auto found = std::find_if(driver->live.begin(), driver->live.end(),
        [value](const unsigned id) { return handle<Handle>(id) == value; });
    TEST_EXPECT(*driver->test, found != driver->live.end());
    if (found == driver->live.end()) return;
    driver->live.erase(found);
    ++driver->destroyed;
}
static VKAPI_ATTR void VKAPI_CALL destroy_module(VkDevice, const VkShaderModule value, const VkAllocationCallbacks*) { destroyed(value); }
static VKAPI_ATTR void VKAPI_CALL destroy_pass(VkDevice, const VkRenderPass value, const VkAllocationCallbacks*) { destroyed(value); }
static VKAPI_ATTR void VKAPI_CALL destroy_layout(VkDevice, const VkPipelineLayout value, const VkAllocationCallbacks*) { destroyed(value); }
static VKAPI_ATTR void VKAPI_CALL destroy_pipeline(VkDevice, const VkPipeline value, const VkAllocationCallbacks*) { destroyed(value); }
static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL resolve(VkDevice, const char* const name)
{
    if (driver->missing && !std::strcmp(driver->missing, name))
    {
        return nullptr;
    }
    if (!std::strcmp(name, "vkCreateShaderModule"))
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&module);
    }
    if (!std::strcmp(name, "vkDestroyShaderModule"))
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&destroy_module);
    }
    if (!std::strcmp(name, "vkCreateRenderPass"))
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&pass);
    }
    if (!std::strcmp(name, "vkDestroyRenderPass"))
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&destroy_pass);
    }
    if (!std::strcmp(name, "vkCreatePipelineLayout"))
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&layout);
    }
    if (!std::strcmp(name, "vkDestroyPipelineLayout"))
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&destroy_layout);
    }
    if (!std::strcmp(name, "vkCreateGraphicsPipelines"))
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&pipeline);
    }
    if (!std::strcmp(name, "vkDestroyPipeline"))
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&destroy_pipeline);
    }
    return nullptr;
}

PFN_vkGetDeviceProcAddr controlled_native(tests::TTestContext& test) noexcept
{
    static SFaultDriver controlled;
    controlled = { &test };
    driver = &controlled;
    return &resolve;
}
unsigned live_native_children() noexcept { return static_cast<unsigned>(driver->live.size()); }
unsigned native_calls() noexcept { return driver->calls; }
void fail_next_native() noexcept { driver->fail = driver->calls + 5u; driver->failed_handle = true; }
void hold_native_callback() noexcept
{
    entered_native.store(false, std::memory_order_relaxed);
    release_native.store(false, std::memory_order_relaxed);
    hold_native.store(true, std::memory_order_release);
}
bool native_callback_entered() noexcept { return entered_native.load(std::memory_order_acquire); }
void release_native_callback() noexcept
{
    release_native.store(true, std::memory_order_release);
    hold_native.store(false, std::memory_order_release);
}

void native_fault_cases(tests::TTestContext& test)
{
    shader::CShaderCompileReport runtime[2];
    TEST_EXPECT(test, runtime_inputs(test, runtime));
    SFaultDriver controlled;
    driver = &controlled;
    SDeviceAccess access;
    access.instance = access.generation = 1u;
    access.device = handle<VkDevice>(1u);
    access.resolve = &resolve;
    access.enabled.api = VK_API_VERSION_1_1;
    // Actual family sufficiency is checked before this job. The creation-purpose
    // label is deliberately compute, proving this native stage adds no label gate.
    access.enabled.purposes = k_purpose_compute;
    access.enabled.queues.compute = access.enabled.queues.families[0] = 0u;
    access.enabled.queues.count = 1u;
    SPipelineRecipe recipe;
    recipe.colour = VK_FORMAT_B8G8R8A8_SRGB;
    for (unsigned fail = 0u; fail <= 5u; ++fail)
    {
        for (const bool failed_handle : { false, true })
        {
            controlled = { &test, fail, 0u, 0u, failed_handle };
            CPipelineNativeJob job;
            TEST_EXPECT(test, job.prepare(access, recipe, runtime[0].shader.view(), runtime[1].shader.view()));
            job.run();
            TEST_EXPECT(test, controlled.calls == (fail ? fail : 5u));
            TEST_EXPECT(test, job.result.outcome == (fail ? EPipelineNative::creation_failed : EPipelineNative::success));
            if (fail) TEST_EXPECT(test, job.result.result == VK_ERROR_OUT_OF_DEVICE_MEMORY);
            const unsigned created = live_native_children();
            job.destroy();
            TEST_EXPECT(test, (job.handles.empty() && controlled.live.empty() && (controlled.destroyed == created)));
            job.destroy();
            TEST_EXPECT(test, controlled.destroyed == created);
        }
    }
    for (const char* const missing : { "vkCreateShaderModule", "vkDestroyShaderModule", "vkCreateRenderPass", "vkDestroyRenderPass",
        "vkCreatePipelineLayout", "vkDestroyPipelineLayout", "vkCreateGraphicsPipelines", "vkDestroyPipeline" })
    {
        controlled = { &test };
        controlled.missing = missing;
        CPipelineNativeJob job;
        TEST_EXPECT(test, !job.prepare(access, recipe, runtime[0].shader.view(), runtime[1].shader.view()));
        job.run();
        job.destroy();
        TEST_EXPECT(test, ((job.result.outcome == EPipelineNative::missing_entry) && !controlled.calls && controlled.live.empty()));
    }
    for (unsigned invalid = 0u; invalid < 18u; ++invalid)
    {
        controlled = { &test };
        SPipelineRecipe changed = recipe;
        SDeviceAccess device = access;
        CByteConstView vertex = runtime[0].shader.view();
        switch (invalid)
        {
            case 0u:
            {
                changed.version = 2u;
                break;
            }
            case 1u:
            {
                changed.colour = VK_FORMAT_D32_SFLOAT;
                break;
            }
            case 2u:
            {
                changed.samples = VK_SAMPLE_COUNT_2_BIT;
                break;
            }
            case 3u:
            {
                changed.subpass = 1u;
                break;
            }
            case 4u:
            {
                changed.topology = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
                break;
            }
            case 5u:
            {
                changed.polygon = VK_POLYGON_MODE_LINE;
                break;
            }
            case 6u:
            {
                changed.cull = VK_CULL_MODE_BACK_BIT;
                break;
            }
            case 7u:
            {
                changed.front = VK_FRONT_FACE_CLOCKWISE;
                break;
            }
            case 8u:
            {
                changed.viewports = 2u;
                break;
            }
            case 9u:
            {
                changed.scissors = 2u;
                break;
            }
            case 10u:
            {
                changed.sample_mask = 0u;
                break;
            }
            case 11u:
            {
                changed.colour_mask = 7u;
                break;
            }
            case 12u:
            {
                changed.line_width = 2.0f;
                break;
            }
            case 13u:
            {
                device.enabled.api = VK_API_VERSION_1_0;
                break;
            }
            case 14u:
            {
                device.version = 2u;
                break;
            }
            case 15u:
            {
                device.reserved = 1u;
                break;
            }
            case 16u:
            {
                vertex = {};
                break;
            }
            case 17u:
            {
                changed.flags = 1u;
                break;
            }
        }
        CPipelineNativeJob job;
        TEST_EXPECT(test, !job.prepare(device, changed, vertex, runtime[1].shader.view()));
        job.run();
        job.destroy();
        TEST_EXPECT(test, (job.result.outcome == EPipelineNative::invalid_input) && !controlled.calls && controlled.live.empty());
    }
    driver = nullptr;
}

void native_cases(tests::TTestContext& test, const bool validation)
{
    shader::CShaderCompileReport runtime[2];
    const bool compiled = runtime_inputs(test, runtime);
    TEST_EXPECT(test, compiled);
    if (!compiled) return;
    CInstance instance{ native_loader(), { EProfile::core, validation ? EDiagnostics::required : EDiagnostics::off } };
    bool ready{};
    EOutcome outcome{};
    for (unsigned step = 0u; (step < 128u) && !ready && (outcome == EOutcome::success); ++step) outcome = instance.probe(ready);
    if (ready) outcome = instance.create();
    std::printf("Native headless pipeline bootstrap %u validation %u ready %u\n", static_cast<unsigned>(outcome), validation, ready);
    TEST_EXPECT(test, ((outcome == EOutcome::success) && ready));
    if ((outcome != EOutcome::success) || !ready)
    {
        TEST_EXPECT(test, instance.retire());
        return;
    }
    CAuditQuery query;
    TEST_EXPECT(test, query.begin(instance.access()));
    for (unsigned step = 0u; (step < 16384u) && !query.finished(); ++step) TEST_EXPECT(test, query.advance(instance.access()));
    TEST_EXPECT(test, query.finished());
    const SAuditFacts& facts = query.facts();
    TPodVector<VkPhysicalDevice> devices = query.take_devices();
    const SAuditDevice* selected{};
    std::size_t index{};
    for (; index < facts.devices.size(); ++index)
    {
        if (device_eligibility(facts, facts.devices[index], k_purpose_graphics).status == EEligibility::eligible)
        {
            selected = &facts.devices[index];
            break;
        }
    }
    TEST_EXPECT(test, (selected && (index < devices.size())));
    if (!selected || (index >= devices.size()))
    {
        TEST_EXPECT(test, instance.retire());
        return;
    }
    SDevicePlan plan;
    plan.physical = devices[index];
    plan.instance = plan.owner = plan.capture = 1u;
    plan.local = selected->id;
    plan.identity = selected->identity;
    plan.enabled.purposes = k_purpose_graphics;
    plan.enabled.api = std::min(instance.access().api, selected->properties.apiVersion);
    TEST_EXPECT(test, choose_device_queues(facts, *selected, k_purpose_graphics, nullptr, plan.enabled.queues) == EDeviceOutcome::success);
    SPipelineRecipe recipe;
    for (std::uint32_t i = 0u; i < selected->format_count; ++i)
    {
        const SAuditFormat& format = facts.formats[selected->format_first + i];
        if (format.value.optimalTilingFeatures & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT)
        {
            recipe.colour = format.format;
            if (recipe.valid()) break;
        }
    }
    TEST_EXPECT(test, recipe.valid());
    CDevice device;
    const EDeviceOutcome created = device.create(instance.access(), plan, 1u);
    TEST_EXPECT(test, created == EDeviceOutcome::success);
    std::printf("Native headless device %u API %u format %u UUID ", static_cast<unsigned>(created), plan.enabled.api,
        static_cast<unsigned>(recipe.colour));
    for (const std::uint8_t byte : plan.identity.deviceUUID) std::printf("%02x", byte);
    std::printf("\n");
    if (created == EDeviceOutcome::success)
    {
        CPipelineNativeJob job;
        const bool prepared = job.prepare(device.access(), recipe, runtime[0].shader.view(), runtime[1].shader.view());
        TEST_EXPECT(test, prepared);
        if (prepared) job.run();
        std::printf("Native pipeline outcome %u call %u VkResult %d calls %u\n", static_cast<unsigned>(job.result.outcome),
            static_cast<unsigned>(job.result.operation), job.result.result, job.result.calls);
        TEST_EXPECT(test, job.result.outcome == EPipelineNative::success);
        TEST_EXPECT(test, (job.handles.pipeline && job.handles.layout && job.handles.render_pass));
        job.destroy_modules();
        TEST_EXPECT(test, (!job.handles.modules[0] && !job.handles.modules[1]));
        job.destroy();
        TEST_EXPECT(test, job.handles.empty());
        TEST_EXPECT(test, device.retire());
    }
    SDiagnosticSnapshot diagnostics;
    TEST_EXPECT(test, instance.access().diagnostics(instance.access().diagnostic_context, diagnostics));
    std::printf("Native diagnostics total %llu errors %llu dropped %llu\n", static_cast<unsigned long long>(diagnostics.total),
        static_cast<unsigned long long>(diagnostics.errors), static_cast<unsigned long long>(diagnostics.dropped));
    for (std::size_t i = 0u; i < diagnostics.records.size(); ++i) std::printf("%s: %s\n", diagnostics.records[i].name, diagnostics.records[i].text);
    TEST_EXPECT(test, (!diagnostics.errors && !diagnostics.dropped && !diagnostics.invalid_text));
    TEST_EXPECT(test, instance.retire());
    TEST_EXPECT(test, instance.diagnostics_complete());
}

}   // namespace pipeline_tests
