
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_compute_native.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    10 Dec 26
//
//  Bounded one-shot compute recording, submission, proof and native retirement.

#include "runtime/vulkan_compute_native.hpp"
#include "platform/threading/awake_clock.hpp"

namespace rendering::vulkan
{

bool CComputeNative::begin(const SComputeSetup& setup, SComputeExecutionResult& result) noexcept
{
    if (m_active || (setup.access.size != sizeof(SDeviceAccess)) || (setup.access.version != 1u) ||
        !setup.access.device || !setup.access.resolve || !setup.queue || (setup.family == UINT32_MAX) ||
        !setup.pipeline || !setup.layout || !setup.descriptor_set_layout || !setup.buffer ||
        (setup.access.enabled.api < VK_API_VERSION_1_1))
    {
        return false;
    }
    m_setup = setup;
    m_result = &result;
    m_result->outcome = EComputeOutcome::success;
    m_result->family = setup.family;
    m_step = EStep::resolve;
    m_resolve = 0u;
    m_poll_deadline = UINT64_MAX;
    m_progress_time = m_diagnostic_time = 0u;
    m_pending_fence = m_cancelled = m_retained = m_lost = m_close_admission = false;
    m_active = true;
    return true;
}

void CComputeNative::cancel() noexcept
{
    if (!m_active) return;
    m_cancelled = true;
    if (m_result->outcome == EComputeOutcome::success) m_result->outcome = EComputeOutcome::cancelled;
    if (!m_pending_fence && (m_step < EStep::destroy_commands)) m_step = EStep::destroy_commands;
}

void CComputeNative::failure(const EComputeCall call, const VkResult value, const EComputeOutcome outcome) noexcept
{
    if (m_result->first_call == EComputeCall::none)
    {
        m_result->first_call = call;
        m_result->first_native = value;
    }
    if ((outcome == EComputeOutcome::retained) ||
        ((m_result->outcome != EComputeOutcome::retained) &&
            ((outcome == EComputeOutcome::device_lost) || (m_result->outcome != EComputeOutcome::device_lost))))
    {
        m_result->outcome = outcome;
    }
    if (outcome == EComputeOutcome::retained) m_retained = true;
    if (outcome == EComputeOutcome::device_lost) m_lost = true;
    if (((call == EComputeCall::submit) &&
            ((outcome == EComputeOutcome::device_lost) || (outcome == EComputeOutcome::retained))) ||
        (call == EComputeCall::fence_status)) m_close_admission = true;
}

void CComputeNative::wait_until(const std::uint64_t now) noexcept
{
    constexpr std::uint64_t interval = 1000000u;
    m_poll_deadline = (now > (UINT64_MAX - interval)) ? UINT64_MAX : (now + interval);
}

void CComputeNative::diagnose(const std::uint64_t now) noexcept
{
    if (!m_progress_time) m_progress_time = now;
    constexpr std::uint64_t interval = 5000000000u;
    if ((now >= m_progress_time) && ((now - m_progress_time) >= interval) &&
        (!m_diagnostic_time || ((now - m_diagnostic_time) >= interval)))
    {
        m_diagnostic_time = now;
        MV_LOG(error, "Vulkan compute no progress operation {} step {} pending fence {} retained {}",
            m_result->operation, static_cast<unsigned>(m_step), m_pending_fence, m_retained);
    }
}

std::uint64_t CComputeNative::next_wake(const std::uint64_t now) const noexcept
{
    if (!m_active) return UINT64_MAX;
    if (m_retained)
    {
        constexpr std::uint64_t interval = 5000000000u;
        const std::uint64_t base = m_diagnostic_time ? m_diagnostic_time : m_progress_time;
        if (!base || (base > (UINT64_MAX - interval)) || (now >= (base + interval)))
        {
            return 0u;
        }
        return (base + interval) - now;
    }
    if (m_step != EStep::poll) return 0u;
    return (m_poll_deadline > now) ? (m_poll_deadline - now) : 0u;
}

bool CComputeNative::resolve_one() noexcept
{
    static const char* const names[] = {
        "vkCreateDescriptorPool", "vkDestroyDescriptorPool", "vkAllocateDescriptorSets", "vkUpdateDescriptorSets",
        "vkCreateCommandPool", "vkDestroyCommandPool", "vkAllocateCommandBuffers", "vkCreateFence",
        "vkDestroyFence", "vkBeginCommandBuffer", "vkEndCommandBuffer", "vkCmdPipelineBarrier",
        "vkCmdBindPipeline", "vkCmdBindDescriptorSets", "vkCmdDispatch", "vkQueueSubmit", "vkGetFenceStatus"
    };
    if (m_resolve >= (sizeof(names) / sizeof(names[0])))
    {
        m_step = EStep::descriptor_pool;
        return true;
    }
    const PFN_vkVoidFunction call = m_setup.access.resolve(m_setup.access.device, names[m_resolve]);
    if (!call)
    {
        failure(EComputeCall::resolve, VK_SUCCESS, EComputeOutcome::missing_entry);
        m_step = EStep::destroy_commands;
        return true;
    }
    switch (m_resolve)
    {
        case 0u:
        {
            m_create_descriptors = reinterpret_cast<PFN_vkCreateDescriptorPool>(call);
            break;
        }
        case 1u:
        {
            m_destroy_descriptors = reinterpret_cast<PFN_vkDestroyDescriptorPool>(call);
            break;
        }
        case 2u:
        {
            m_allocate_descriptor = reinterpret_cast<PFN_vkAllocateDescriptorSets>(call);
            break;
        }
        case 3u:
        {
            m_write_descriptor = reinterpret_cast<PFN_vkUpdateDescriptorSets>(call);
            break;
        }
        case 4u:
        {
            m_create_commands = reinterpret_cast<PFN_vkCreateCommandPool>(call);
            break;
        }
        case 5u:
        {
            m_destroy_commands = reinterpret_cast<PFN_vkDestroyCommandPool>(call);
            break;
        }
        case 6u:
        {
            m_allocate_commands = reinterpret_cast<PFN_vkAllocateCommandBuffers>(call);
            break;
        }
        case 7u:
        {
            m_create_fence = reinterpret_cast<PFN_vkCreateFence>(call);
            break;
        }
        case 8u:
        {
            m_destroy_fence = reinterpret_cast<PFN_vkDestroyFence>(call);
            break;
        }
        case 9u:
        {
            m_begin_commands = reinterpret_cast<PFN_vkBeginCommandBuffer>(call);
            break;
        }
        case 10u:
        {
            m_end_commands = reinterpret_cast<PFN_vkEndCommandBuffer>(call);
            break;
        }
        case 11u:
        {
            m_barrier = reinterpret_cast<PFN_vkCmdPipelineBarrier>(call);
            break;
        }
        case 12u:
        {
            m_bind_pipeline = reinterpret_cast<PFN_vkCmdBindPipeline>(call);
            break;
        }
        case 13u:
        {
            m_bind_descriptor = reinterpret_cast<PFN_vkCmdBindDescriptorSets>(call);
            break;
        }
        case 14u:
        {
            m_dispatch = reinterpret_cast<PFN_vkCmdDispatch>(call);
            break;
        }
        case 15u:
        {
            m_submit = reinterpret_cast<PFN_vkQueueSubmit>(call);
            break;
        }
        case 16u:
        {
            m_fence_status = reinterpret_cast<PFN_vkGetFenceStatus>(call);
            break;
        }
        default:
        {
            return false;
        }
    }
    ++m_resolve;
    if (m_resolve == (sizeof(names) / sizeof(names[0]))) m_step = EStep::descriptor_pool;
    return true;
}

bool CComputeNative::advance(const std::uint64_t now, const std::uint64_t deadline, bool& continuation) noexcept
{
    if (!m_active) return true;
    diagnose(now);
    if (m_retained) return true;
    if (now >= deadline)
    {
        continuation = true;
        return true;
    }
    if ((m_step == EStep::poll) && (now < m_poll_deadline))
    {
        return true;
    }
    const EStep before = m_step;
    bool called{};
    VkResult value{ VK_SUCCESS };
    switch (m_step)
    {
        case EStep::resolve:
        {
            called = m_resolve < 17u;
            if (!resolve_one()) return false;
            break;
        }
        case EStep::descriptor_pool:
        {
            VkDescriptorPoolSize size{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1u };
            VkDescriptorPoolCreateInfo info{};
            info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
            info.maxSets = 1u;
            info.poolSizeCount = 1u;
            info.pPoolSizes = &size;
            called = true;
            value = m_create_descriptors(m_setup.access.device, &info, nullptr, &m_descriptors);
            if ((value != VK_SUCCESS) || !m_descriptors) failure(EComputeCall::descriptor_pool, value,
                ((value != VK_SUCCESS) && m_descriptors) ? EComputeOutcome::retained : EComputeOutcome::native_failed);
            m_step = (value == VK_SUCCESS) && m_descriptors ? EStep::descriptor_allocate : EStep::destroy_commands;
            break;
        }
        case EStep::descriptor_allocate:
        {
            VkDescriptorSetAllocateInfo info{};
            info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
            info.descriptorPool = m_descriptors;
            info.descriptorSetCount = 1u;
            info.pSetLayouts = &m_setup.descriptor_set_layout;
            called = true;
            value = m_allocate_descriptor(m_setup.access.device, &info, &m_descriptor);
            if ((value != VK_SUCCESS) || !m_descriptor) failure(EComputeCall::descriptor_allocate, value,
                ((value != VK_SUCCESS) && m_descriptor) ? EComputeOutcome::retained : EComputeOutcome::native_failed);
            m_step = (value == VK_SUCCESS) && m_descriptor ? EStep::descriptor_write : EStep::destroy_commands;
            break;
        }
        case EStep::descriptor_write:
        {
            VkDescriptorBufferInfo buffer{ m_setup.buffer, 0u, 1024u };
            VkWriteDescriptorSet write{};
            write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            write.dstSet = m_descriptor;
            write.descriptorCount = 1u;
            write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            write.pBufferInfo = &buffer;
            called = true;
            m_write_descriptor(m_setup.access.device, 1u, &write, 0u, nullptr);
            m_step = EStep::command_pool;
            break;
        }
        case EStep::command_pool:
        {
            VkCommandPoolCreateInfo info{};
            info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
            info.queueFamilyIndex = m_setup.family;
            called = true;
            value = m_create_commands(m_setup.access.device, &info, nullptr, &m_commands);
            if ((value != VK_SUCCESS) || !m_commands) failure(EComputeCall::command_pool, value,
                ((value != VK_SUCCESS) && m_commands) ? EComputeOutcome::retained : EComputeOutcome::native_failed);
            m_step = (value == VK_SUCCESS) && m_commands ? EStep::command_allocate : EStep::destroy_commands;
            break;
        }
        case EStep::command_allocate:
        {
            VkCommandBufferAllocateInfo info{};
            info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
            info.commandPool = m_commands;
            info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            info.commandBufferCount = 1u;
            called = true;
            value = m_allocate_commands(m_setup.access.device, &info, &m_command);
            if ((value != VK_SUCCESS) || !m_command) failure(EComputeCall::command_allocate, value,
                ((value != VK_SUCCESS) && m_command) ? EComputeOutcome::retained : EComputeOutcome::native_failed);
            m_step = (value == VK_SUCCESS) && m_command ? EStep::fence_create : EStep::destroy_commands;
            break;
        }
        case EStep::fence_create:
        {
            VkFenceCreateInfo info{};
            info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
            called = true;
            value = m_create_fence(m_setup.access.device, &info, nullptr, &m_fence);
            if ((value != VK_SUCCESS) || !m_fence) failure(EComputeCall::fence_create, value,
                ((value != VK_SUCCESS) && m_fence) ? EComputeOutcome::retained : EComputeOutcome::native_failed);
            m_step = (value == VK_SUCCESS) && m_fence ? EStep::command_begin : EStep::destroy_commands;
            break;
        }
        case EStep::command_begin:
        {
            VkCommandBufferBeginInfo info{};
            info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
            info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
            called = true;
            value = m_begin_commands(m_command, &info);
            if (value != VK_SUCCESS) failure(EComputeCall::command_begin, value, EComputeOutcome::native_failed);
            m_step = (value == VK_SUCCESS) ? EStep::host_barrier : EStep::destroy_commands;
            break;
        }
        case EStep::host_barrier:
        case EStep::host_read_barrier:
        {
            const bool read = m_step == EStep::host_read_barrier;
            VkBufferMemoryBarrier barrier{};
            barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
            barrier.srcAccessMask = read ? VK_ACCESS_SHADER_WRITE_BIT : VK_ACCESS_HOST_WRITE_BIT;
            barrier.dstAccessMask = read ? VK_ACCESS_HOST_READ_BIT : VK_ACCESS_SHADER_WRITE_BIT;
            barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.buffer = m_setup.buffer;
            barrier.offset = 0u;
            barrier.size = 1024u;
            called = true;
            m_barrier(m_command, read ? VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT : VK_PIPELINE_STAGE_HOST_BIT,
                read ? VK_PIPELINE_STAGE_HOST_BIT : VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                0u, 0u, nullptr, 1u, &barrier, 0u, nullptr);
            m_step = read ? EStep::command_end : EStep::bind_pipeline;
            break;
        }
        case EStep::bind_pipeline:
        {
            called = true;
            m_bind_pipeline(m_command, VK_PIPELINE_BIND_POINT_COMPUTE, m_setup.pipeline);
            m_step = EStep::bind_descriptor;
            break;
        }
        case EStep::bind_descriptor:
        {
            called = true;
            m_bind_descriptor(m_command, VK_PIPELINE_BIND_POINT_COMPUTE, m_setup.layout,
                0u, 1u, &m_descriptor, 0u, nullptr);
            m_step = EStep::dispatch;
            break;
        }
        case EStep::dispatch:
        {
            called = true;
            m_dispatch(m_command, 4u, 1u, 1u);
            m_step = EStep::host_read_barrier;
            break;
        }
        case EStep::command_end:
        {
            called = true;
            value = m_end_commands(m_command);
            if (value != VK_SUCCESS) failure(EComputeCall::command_end, value, EComputeOutcome::native_failed);
            m_step = (value == VK_SUCCESS) ? EStep::submit : EStep::destroy_commands;
            break;
        }
        case EStep::submit:
        {
            VkSubmitInfo info{};
            info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
            info.commandBufferCount = 1u;
            info.pCommandBuffers = &m_command;
            called = true;
            value = m_submit(m_setup.queue, 1u, &info, m_fence);
            if (value == VK_SUCCESS)
            {
                m_result->submissions = 1u;
                m_pending_fence = true;
                wait_until(now);
                m_step = EStep::poll;
            }
            else if ((value == VK_ERROR_OUT_OF_HOST_MEMORY) || (value == VK_ERROR_OUT_OF_DEVICE_MEMORY))
            {
                failure(EComputeCall::submit, value, EComputeOutcome::native_failed);
                m_step = EStep::destroy_commands;
            }
            else if (value == VK_ERROR_DEVICE_LOST)
            {
                failure(EComputeCall::submit, value, EComputeOutcome::device_lost);
                m_pending_fence = true;
                wait_until(now);
                m_step = EStep::poll;
            }
            else
            {
                failure(EComputeCall::submit, value, EComputeOutcome::retained);
            }
            break;
        }
        case EStep::poll:
        {
            called = true;
            value = m_fence_status(m_setup.access.device, m_fence);
            if (value == VK_NOT_READY)
            {
                wait_until(now);
            }
            else if (value == VK_SUCCESS)
            {
                m_pending_fence = false;
                if (!m_lost) m_result->completions = 1u;
                m_step = EStep::destroy_commands;
                m_poll_deadline = UINT64_MAX;
            }
            else if (value == VK_ERROR_DEVICE_LOST)
            {
                failure(EComputeCall::fence_status, value, EComputeOutcome::device_lost);
                m_pending_fence = false;
                m_step = EStep::destroy_commands;
                m_poll_deadline = UINT64_MAX;
            }
            else if ((value == VK_ERROR_OUT_OF_HOST_MEMORY) || (value == VK_ERROR_OUT_OF_DEVICE_MEMORY))
            {
                failure(EComputeCall::fence_status, value, EComputeOutcome::native_failed);
                wait_until(now);
            }
            else
            {
                failure(EComputeCall::fence_status, value, EComputeOutcome::retained);
            }
            break;
        }
        case EStep::destroy_commands:
        {
            if (m_commands)
            {
                called = true;
                m_destroy_commands(m_setup.access.device, m_commands, nullptr);
                m_commands = VK_NULL_HANDLE;
                m_command = VK_NULL_HANDLE;
            }
            m_step = EStep::destroy_descriptors;
            break;
        }
        case EStep::destroy_descriptors:
        {
            if (m_descriptors)
            {
                called = true;
                m_destroy_descriptors(m_setup.access.device, m_descriptors, nullptr);
                m_descriptors = VK_NULL_HANDLE;
                m_descriptor = VK_NULL_HANDLE;
            }
            m_step = EStep::destroy_fence;
            break;
        }
        case EStep::destroy_fence:
        {
            if (m_fence)
            {
                called = true;
                m_destroy_fence(m_setup.access.device, m_fence, nullptr);
                m_fence = VK_NULL_HANDLE;
            }
            m_step = EStep::done;
            break;
        }
        case EStep::done:
        {
            if (m_pending_fence) return false;
            m_result->execution_cleanup_complete = 1u;
            m_active = false;
            break;
        }
    }
    if (called)
    {
        std::uint64_t after{};
        if (platform::threading::query_awake_nanoseconds(after).code != platform::threading::EWaitError::none)
        {
            return false;
        }
        if (after > deadline)
        {
            MV_LOG_IMMEDIATE(error, "Vulkan compute native call overran deadline operation {} step {} deadline {} finished {}",
                m_result->operation, static_cast<unsigned>(before), deadline, after);
        }
        if (m_step != before) m_progress_time = after;
    }
    continuation |= m_active && !m_retained && ((m_step != EStep::poll) || (m_poll_deadline <= now));
    return true;
}

}   // namespace rendering::vulkan
