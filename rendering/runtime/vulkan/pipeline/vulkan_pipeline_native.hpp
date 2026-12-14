
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_pipeline_native.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    09 Dec 26
//
//  Immutable fixed graphics state and creation-only children of a retained device.

#pragma once

#include "runtime/vulkan/device/vulkan_device.hpp"
#include "runtime/vulkan/pipeline/vulkan_pipeline_artifact.hpp"

namespace rendering::vulkan
{

//==============================================================================
//  Pipeline recipes and native creation results
//==============================================================================

enum class EPipelineKind : std::uint32_t { graphics_triangle, compute_u32 };

struct SPipelineRecipe
{
    std::uint32_t version{ 1u };
    VkFormat colour{ VK_FORMAT_UNDEFINED };
    VkSampleCountFlagBits samples{ VK_SAMPLE_COUNT_1_BIT };
    std::uint32_t subpass{}, flags{};
    VkPrimitiveTopology topology{ VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST };
    VkPolygonMode polygon{ VK_POLYGON_MODE_FILL };
    VkCullModeFlags cull{ VK_CULL_MODE_NONE };
    VkFrontFace front{ VK_FRONT_FACE_COUNTER_CLOCKWISE };
    std::uint32_t viewports{ 1u }, scissors{ 1u }, sample_mask{ 1u };
    VkColorComponentFlags colour_mask{ VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
        VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT };
    float line_width{ 1.0f };
    [[nodiscard]] bool valid() const noexcept;
    [[nodiscard]] bool operator==(const SPipelineRecipe& other) const noexcept;
};

enum class EPipelineNative : std::uint32_t { not_executed, success, invalid_input, missing_entry, creation_failed };

enum class EPipelineCall : std::uint32_t
{
    none, vertex_module, fragment_module, render_pass, layout, pipeline, descriptor_set_layout, compute_pipeline
};

struct SPipelineNativeResult
{
    EPipelineNative outcome{ EPipelineNative::not_executed };
    EPipelineCall operation{};
    VkResult result{ VK_SUCCESS };
    std::uint32_t calls{};
    bool has_result{};
};

//==============================================================================
//  Pipeline handles and native creation jobs
//==============================================================================

struct SPipelineObjects
{
    VkPipeline pipeline{};
    VkPipelineLayout layout{};
    VkRenderPass render_pass{};
    VkDescriptorSetLayout descriptor_set_layout{};
    PFN_vkDestroyRenderPass destroy_pass{};
    PFN_vkDestroyPipelineLayout destroy_layout{};
    PFN_vkDestroyDescriptorSetLayout destroy_set_layout{};
    PFN_vkDestroyPipeline destroy_pipeline{};
    void destroy(const VkDevice device) noexcept;
};

struct SPipelineHandles : SPipelineObjects
{
    VkShaderModule modules[2]{};
    [[nodiscard]] bool empty() const noexcept
    {
        return !pipeline && !layout && !render_pass && !descriptor_set_layout && !modules[0] && !modules[1];
    }
};

// Stable Prep storage until batch completion. Only the finished objects transfer.
class CPipelineNativeJob final
{
public:
    [[nodiscard]] bool prepare(const SDeviceAccess& access, const SPipelineRecipe recipe,
        const CByteConstView vertex, const CByteConstView fragment) noexcept;
    [[nodiscard]] bool prepare_compute(const SDeviceAccess& access, const CByteConstView code) noexcept;
    void run() noexcept;
    static void MV_STD_ABI_CALL execute(void* const object) noexcept { static_cast<CPipelineNativeJob*>(object)->run(); }
    void destroy_modules() noexcept;
    void destroy() noexcept;
    SPipelineHandles handles;
    SPipelineNativeResult result;
private:
    bool record(const VkResult value, const EPipelineCall operation, const bool nonnull) noexcept;
    SDeviceAccess m_access;
    SPipelineRecipe m_recipe;
    CByteConstView m_code[2];
    PFN_vkCreateShaderModule m_create_module{};
    PFN_vkDestroyShaderModule m_destroy_module{};
    PFN_vkCreateRenderPass m_create_pass{};
    PFN_vkCreatePipelineLayout m_create_layout{};
    PFN_vkCreateGraphicsPipelines m_create_pipeline{};
    PFN_vkCreateComputePipelines m_create_compute_pipeline{};
    PFN_vkCreateDescriptorSetLayout m_create_set_layout{};
    EPipelineKind m_kind{};
    bool m_prepared{}, m_started{};
};

}   // namespace rendering::vulkan
