
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_pipeline_native.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    09 Dec 26
//
//  One ordinary render pass, empty layout and monolithic triangle pipeline.

#include "runtime/vulkan_pipeline_native.hpp"

namespace rendering::vulkan
{

bool SPipelineRecipe::valid() const noexcept
{
    return (version == 1u) && ((colour == VK_FORMAT_B8G8R8A8_SRGB) || (colour == VK_FORMAT_R8G8B8A8_SRGB) ||
        (colour == VK_FORMAT_B8G8R8A8_UNORM) || (colour == VK_FORMAT_R8G8B8A8_UNORM)) &&
        (samples == VK_SAMPLE_COUNT_1_BIT) && !subpass && !flags &&
        (topology == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST) && (polygon == VK_POLYGON_MODE_FILL) && !cull &&
        (front == VK_FRONT_FACE_COUNTER_CLOCKWISE) && (viewports == 1u) && (scissors == 1u) &&
        (sample_mask == 1u) && (colour_mask == 15u) && (line_width == 1.0f);
}

bool SPipelineRecipe::operator==(const SPipelineRecipe& other) const noexcept
{
    return valid() && other.valid() && (colour == other.colour);
}

bool CPipelineNativeJob::prepare(const SDeviceAccess& access, const SPipelineRecipe recipe,
    const CByteConstView vertex, const CByteConstView fragment) noexcept
{
    if (m_prepared || m_started || !handles.empty() || !recipe.valid() ||
        (access.size != sizeof(SDeviceAccess)) || (access.version != 1u) || access.reserved || !access.device ||
        !access.resolve || !access.instance || !access.generation || !enabled_device_valid(access.enabled) ||
        (access.enabled.api < VK_API_VERSION_1_1))
    {
        result.outcome = EPipelineNative::invalid_input;
        return false;
    }
    const CByteConstView code[]{ vertex, fragment };
    for (const CByteConstView& bytes : code)
    {
        if (!bytes.data() || (bytes.size() < 20u) || (bytes.size() > k_pipeline_artifact_bytes) ||
            (bytes.size() & 3u) || (reinterpret_cast<std::uintptr_t>(bytes.data()) & 3u))
        {
            result.outcome = EPipelineNative::invalid_input;
            return false;
        }
    }
    m_access = access;
    m_recipe = recipe;
    m_kind = EPipelineKind::graphics_triangle;
    m_code[0] = vertex;
    m_code[1] = fragment;
    m_create_module = reinterpret_cast<PFN_vkCreateShaderModule>(access.resolve(access.device, "vkCreateShaderModule"));
    m_destroy_module = reinterpret_cast<PFN_vkDestroyShaderModule>(access.resolve(access.device, "vkDestroyShaderModule"));
    m_create_pass = reinterpret_cast<PFN_vkCreateRenderPass>(access.resolve(access.device, "vkCreateRenderPass"));
    m_destroy_pass = reinterpret_cast<PFN_vkDestroyRenderPass>(access.resolve(access.device, "vkDestroyRenderPass"));
    m_create_layout = reinterpret_cast<PFN_vkCreatePipelineLayout>(access.resolve(access.device, "vkCreatePipelineLayout"));
    m_destroy_layout = reinterpret_cast<PFN_vkDestroyPipelineLayout>(access.resolve(access.device, "vkDestroyPipelineLayout"));
    m_create_pipeline = reinterpret_cast<PFN_vkCreateGraphicsPipelines>(access.resolve(access.device, "vkCreateGraphicsPipelines"));
    m_destroy_pipeline = reinterpret_cast<PFN_vkDestroyPipeline>(access.resolve(access.device, "vkDestroyPipeline"));
    if (!m_create_module || !m_destroy_module || !m_create_pass || !m_destroy_pass || !m_create_layout ||
        !m_destroy_layout || !m_create_pipeline || !m_destroy_pipeline)
    {
        result.outcome = EPipelineNative::missing_entry;
        return false;
    }
    m_prepared = true;
    return true;
}

bool CPipelineNativeJob::prepare_compute(const SDeviceAccess& access, const CByteConstView code) noexcept
{
    if (m_prepared || m_started || !handles.empty() ||
        (access.size != sizeof(SDeviceAccess)) || (access.version != 1u) || access.reserved || !access.device ||
        !access.resolve || !access.instance || !access.generation || !enabled_device_valid(access.enabled) ||
        (access.enabled.api < VK_API_VERSION_1_1) || !code.data() || (code.size() < 20u) ||
        (code.size() > k_pipeline_artifact_bytes) || (code.size() & 3u) ||
        (reinterpret_cast<std::uintptr_t>(code.data()) & 3u))
    {
        result.outcome = EPipelineNative::invalid_input;
        return false;
    }
    m_access = access;
    m_kind = EPipelineKind::compute_u32;
    m_code[0] = code;
    m_create_module = reinterpret_cast<PFN_vkCreateShaderModule>(access.resolve(access.device, "vkCreateShaderModule"));
    m_destroy_module = reinterpret_cast<PFN_vkDestroyShaderModule>(access.resolve(access.device, "vkDestroyShaderModule"));
    m_create_set_layout = reinterpret_cast<PFN_vkCreateDescriptorSetLayout>(access.resolve(access.device, "vkCreateDescriptorSetLayout"));
    m_destroy_set_layout = reinterpret_cast<PFN_vkDestroyDescriptorSetLayout>(access.resolve(access.device, "vkDestroyDescriptorSetLayout"));
    m_create_layout = reinterpret_cast<PFN_vkCreatePipelineLayout>(access.resolve(access.device, "vkCreatePipelineLayout"));
    m_destroy_layout = reinterpret_cast<PFN_vkDestroyPipelineLayout>(access.resolve(access.device, "vkDestroyPipelineLayout"));
    m_create_compute_pipeline = reinterpret_cast<PFN_vkCreateComputePipelines>(access.resolve(access.device, "vkCreateComputePipelines"));
    m_destroy_pipeline = reinterpret_cast<PFN_vkDestroyPipeline>(access.resolve(access.device, "vkDestroyPipeline"));
    if (!m_create_module || !m_destroy_module || !m_create_set_layout || !m_destroy_set_layout ||
        !m_create_layout || !m_destroy_layout || !m_create_compute_pipeline || !m_destroy_pipeline)
    {
        result.outcome = EPipelineNative::missing_entry;
        return false;
    }
    m_prepared = true;
    return true;
}

bool CPipelineNativeJob::record(const VkResult value, const EPipelineCall operation, const bool nonnull) noexcept
{
    result.operation = operation;
    result.result = value;
    result.has_result = true;
    ++result.calls;
    if ((value == VK_SUCCESS) && nonnull)
    {
        return true;
    }
    result.outcome = EPipelineNative::creation_failed;
    return false;
}

void CPipelineNativeJob::run() noexcept
{
    if (!m_prepared || m_started)
    {
        return;
    }
    m_started = true;
    const std::uint32_t stage_count = (m_kind == EPipelineKind::compute_u32) ? 1u : 2u;
    for (std::uint32_t i = 0u; i < stage_count; ++i)
    {
        VkShaderModuleCreateInfo module{};
        module.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        module.codeSize = m_code[i].size();
        module.pCode = reinterpret_cast<const std::uint32_t*>(m_code[i].data());
        const VkResult value = m_create_module(m_access.device, &module, nullptr, &handles.modules[i]);
        if (!record(value, (i ? EPipelineCall::fragment_module : EPipelineCall::vertex_module), handles.modules[i] != VK_NULL_HANDLE))
        {
            return;
        }
    }
    if (m_kind == EPipelineKind::compute_u32)
    {
        VkDescriptorSetLayoutBinding binding{};
        binding.binding = 0u;
        binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        binding.descriptorCount = 1u;
        binding.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        VkDescriptorSetLayoutCreateInfo set{};
        set.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        set.bindingCount = 1u;
        set.pBindings = &binding;
        VkResult value = m_create_set_layout(m_access.device, &set, nullptr, &handles.descriptor_set_layout);
        if (!record(value, EPipelineCall::descriptor_set_layout, handles.descriptor_set_layout != VK_NULL_HANDLE))
        {
            return;
        }
        VkPipelineLayoutCreateInfo layout{};
        layout.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        layout.setLayoutCount = 1u;
        layout.pSetLayouts = &handles.descriptor_set_layout;
        value = m_create_layout(m_access.device, &layout, nullptr, &handles.layout);
        if (!record(value, EPipelineCall::layout, handles.layout != VK_NULL_HANDLE))
        {
            return;
        }
        VkComputePipelineCreateInfo pipeline{};
        pipeline.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        pipeline.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        pipeline.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        pipeline.stage.module = handles.modules[0];
        pipeline.stage.pName = "compute_u32";
        pipeline.layout = handles.layout;
        pipeline.basePipelineIndex = -1;
        value = m_create_compute_pipeline(m_access.device, VK_NULL_HANDLE, 1u, &pipeline, nullptr, &handles.pipeline);
        if (!record(value, EPipelineCall::compute_pipeline, handles.pipeline != VK_NULL_HANDLE))
        {
            return;
        }
        result.outcome = EPipelineNative::success;
        return;
    }
    VkAttachmentDescription attachment{};
    attachment.format = m_recipe.colour;
    attachment.samples = m_recipe.samples;
    attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachment.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    const VkAttachmentReference colour{ 0u, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1u;
    subpass.pColorAttachments = &colour;
    VkSubpassDependency dependency{};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0u;
    dependency.srcStageMask = dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    VkRenderPassCreateInfo pass{};
    pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    pass.attachmentCount = pass.subpassCount = pass.dependencyCount = 1u;
    pass.pAttachments = &attachment;
    pass.pSubpasses = &subpass;
    pass.pDependencies = &dependency;
    VkResult value = m_create_pass(m_access.device, &pass, nullptr, &handles.render_pass);
    if (!record(value, EPipelineCall::render_pass, handles.render_pass != VK_NULL_HANDLE))
    {
        return;
    }
    VkPipelineLayoutCreateInfo layout{};
    layout.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    value = m_create_layout(m_access.device, &layout, nullptr, &handles.layout);
    if (!record(value, EPipelineCall::layout, handles.layout != VK_NULL_HANDLE))
    {
        return;
    }
    VkPipelineShaderStageCreateInfo stages[2]{};
    for (std::uint32_t i = 0u; i < 2u; ++i)
    {
        stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[i].stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
        stages[i].module = handles.modules[i];
        stages[i].pName = i ? "triangle_ps" : "triangle_vs";
    }
    VkPipelineVertexInputStateCreateInfo vertices{};
    vertices.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    VkPipelineInputAssemblyStateCreateInfo assembly{};
    assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    assembly.topology = m_recipe.topology;
    VkPipelineViewportStateCreateInfo viewport{};
    viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewport.viewportCount = m_recipe.viewports;
    viewport.scissorCount = m_recipe.scissors;
    VkPipelineRasterizationStateCreateInfo raster{};
    raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    raster.polygonMode = m_recipe.polygon;
    raster.cullMode = m_recipe.cull;
    raster.frontFace = m_recipe.front;
    raster.lineWidth = m_recipe.line_width;
    VkPipelineMultisampleStateCreateInfo sampling{};
    sampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    sampling.rasterizationSamples = m_recipe.samples;
    sampling.pSampleMask = &m_recipe.sample_mask;
    VkPipelineDepthStencilStateCreateInfo depth{};
    depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    VkPipelineColorBlendAttachmentState blend_attachment{};
    blend_attachment.colorWriteMask = m_recipe.colour_mask;
    VkPipelineColorBlendStateCreateInfo blend{};
    blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blend.attachmentCount = 1u;
    blend.pAttachments = &blend_attachment;
    const VkDynamicState dynamic_states[]{ VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dynamic{};
    dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic.dynamicStateCount = 2u;
    dynamic.pDynamicStates = dynamic_states;
    VkGraphicsPipelineCreateInfo pipeline{};
    pipeline.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipeline.stageCount = 2u;
    pipeline.pStages = stages;
    pipeline.pVertexInputState = &vertices;
    pipeline.pInputAssemblyState = &assembly;
    pipeline.pViewportState = &viewport;
    pipeline.pRasterizationState = &raster;
    pipeline.pMultisampleState = &sampling;
    pipeline.pDepthStencilState = &depth;
    pipeline.pColorBlendState = &blend;
    pipeline.pDynamicState = &dynamic;
    pipeline.layout = handles.layout;
    pipeline.renderPass = handles.render_pass;
    pipeline.subpass = m_recipe.subpass;
    pipeline.basePipelineIndex = -1;
    value = m_create_pipeline(m_access.device, VK_NULL_HANDLE, 1u, &pipeline, nullptr, &handles.pipeline);
    if (!record(value, EPipelineCall::pipeline, handles.pipeline != VK_NULL_HANDLE))
    {
        return;
    }
    result.outcome = EPipelineNative::success;
}

void CPipelineNativeJob::destroy_modules() noexcept
{
    m_code[0] = {};
    m_code[1] = {};
    for (VkShaderModule& module : handles.modules)
    {
        if (!module) continue;
        m_destroy_module(m_access.device, module, nullptr);
        module = VK_NULL_HANDLE;
    }
}

void CPipelineNativeJob::destroy() noexcept
{
    if (handles.pipeline) m_destroy_pipeline(m_access.device, handles.pipeline, nullptr);
    handles.pipeline = VK_NULL_HANDLE;
    if (handles.layout) m_destroy_layout(m_access.device, handles.layout, nullptr);
    handles.layout = VK_NULL_HANDLE;
    if (handles.descriptor_set_layout) m_destroy_set_layout(m_access.device, handles.descriptor_set_layout, nullptr);
    handles.descriptor_set_layout = VK_NULL_HANDLE;
    if (handles.render_pass) m_destroy_pass(m_access.device, handles.render_pass, nullptr);
    handles.render_pass = VK_NULL_HANDLE;
    destroy_modules();
}

}   // namespace rendering::vulkan
