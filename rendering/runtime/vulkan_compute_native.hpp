
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_compute_native.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    10 Dec 26
//
//  Rendering-owned one-shot descriptor, command, submission and fence work.

#pragma once

#include "runtime/vulkan_compute.hpp"

namespace rendering::vulkan
{

struct SComputeSetup
{
    SDeviceAccess access;
    VkQueue queue{};
    std::uint32_t family{ UINT32_MAX };
    VkPipeline pipeline{};
    VkPipelineLayout layout{};
    VkDescriptorSetLayout descriptor_set_layout{};
    VkBuffer buffer{};
};

class CComputeNative final
{
public:
    [[nodiscard]] bool begin(const SComputeSetup& setup, SComputeExecutionResult& result) noexcept;
    void cancel() noexcept;
    [[nodiscard]] bool advance(const std::uint64_t now, const std::uint64_t deadline,
        bool& continuation) noexcept;
    [[nodiscard]] bool pending() const noexcept { return m_active; }
    [[nodiscard]] bool retained() const noexcept { return m_retained; }
    [[nodiscard]] bool admission_failed() const noexcept { return m_close_admission; }
    [[nodiscard]] std::uint64_t next_wake(const std::uint64_t now) const noexcept;
private:
    enum class EStep : std::uint8_t
    {
        resolve, descriptor_pool, descriptor_allocate, descriptor_write, command_pool,
        command_allocate, fence_create, command_begin, host_barrier, bind_pipeline,
        bind_descriptor, dispatch, host_read_barrier, command_end, submit, poll,
        destroy_commands, destroy_descriptors, destroy_fence, done
    };
    [[nodiscard]] bool resolve_one() noexcept;
    void failure(const EComputeCall call, const VkResult value, const EComputeOutcome outcome) noexcept;
    void wait_until(const std::uint64_t now) noexcept;
    void diagnose(const std::uint64_t now) noexcept;
    SComputeSetup m_setup;
    SComputeExecutionResult* m_result{};
    PFN_vkCreateDescriptorPool m_create_descriptors{};
    PFN_vkDestroyDescriptorPool m_destroy_descriptors{};
    PFN_vkAllocateDescriptorSets m_allocate_descriptor{};
    PFN_vkUpdateDescriptorSets m_write_descriptor{};
    PFN_vkCreateCommandPool m_create_commands{};
    PFN_vkDestroyCommandPool m_destroy_commands{};
    PFN_vkAllocateCommandBuffers m_allocate_commands{};
    PFN_vkCreateFence m_create_fence{};
    PFN_vkDestroyFence m_destroy_fence{};
    PFN_vkBeginCommandBuffer m_begin_commands{};
    PFN_vkEndCommandBuffer m_end_commands{};
    PFN_vkCmdPipelineBarrier m_barrier{};
    PFN_vkCmdBindPipeline m_bind_pipeline{};
    PFN_vkCmdBindDescriptorSets m_bind_descriptor{};
    PFN_vkCmdDispatch m_dispatch{};
    PFN_vkQueueSubmit m_submit{};
    PFN_vkGetFenceStatus m_fence_status{};
    VkDescriptorPool m_descriptors{};
    VkDescriptorSet m_descriptor{};
    VkCommandPool m_commands{};
    VkCommandBuffer m_command{};
    VkFence m_fence{};
    EStep m_step{};
    std::uint32_t m_resolve{};
    std::uint64_t m_poll_deadline{ UINT64_MAX }, m_progress_time{}, m_diagnostic_time{};
    bool m_active{}, m_pending_fence{}, m_cancelled{}, m_retained{}, m_lost{}, m_close_admission{};
};

}   // namespace rendering::vulkan
