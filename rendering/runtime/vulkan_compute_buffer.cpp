
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_compute_buffer.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    10 Dec 26
//
//  One-call preparation and retirement of the dedicated host-visible buffer.

#include "runtime/vulkan_compute_buffer.hpp"
#include "platform/threading/awake_clock.hpp"
#include <cstring>
#include <limits>

namespace rendering::vulkan
{

bool CComputeBuffer::begin(const SDeviceAccess& access, const VkPhysicalDeviceMemoryProperties& memory,
    const std::uint64_t atom_bytes, SComputeReport& report) noexcept
{
    if ((m_step != EStep::empty) && (m_step != EStep::done))
    {
        return false;
    }
    if ((access.size != sizeof(SDeviceAccess)) || (access.version != 1u) || !access.device || !access.resolve ||
        (access.enabled.api < VK_API_VERSION_1_1) || !atom_bytes ||
        !memory.memoryTypeCount || (memory.memoryTypeCount > VK_MAX_MEMORY_TYPES) ||
        !memory.memoryHeapCount || (memory.memoryHeapCount > VK_MAX_MEMORY_HEAPS))
    {
        return false;
    }
    m_resolved = m_resolved && access.same_dispatch(m_access);
    m_access = access;
    m_memory_facts = memory;
    m_report = &report;
    m_report->atom_bytes = atom_bytes;
    m_resolve = 0u;
    m_buffer = VK_NULL_HANDLE;
    m_allocation = VK_NULL_HANDLE;
    m_mapped = nullptr;
    m_requirement = {};
    m_dedicated = {};
    m_bound = false;
    m_progress_time = m_diagnostic_time = 0u;
    m_step = m_resolved ? EStep::create : EStep::resolve;
    return true;
}

void CComputeBuffer::fail(const EComputePrepCall call, const VkResult native, const EComputeOutcome outcome) noexcept
{
    if (m_report->first_call == EComputePrepCall::none)
    {
        m_report->first_call = call;
        m_report->first_native = native;
    }
    if ((outcome == EComputeOutcome::retained) || (m_report->outcome != EComputeOutcome::retained))
    {
        m_report->outcome = outcome;
    }
    m_step = (outcome == EComputeOutcome::retained) ? EStep::retained : EStep::unmap;
}

void CComputeBuffer::request_readback() noexcept
{
    if (m_step == EStep::ready)
    {
        m_report->readback_attempted = 1u;
        m_step = m_report->memory_coherent ? EStep::verify : EStep::invalidate;
    }
}

void CComputeBuffer::request_cleanup() noexcept
{
    if ((m_step != EStep::empty) && (m_step != EStep::done) && (m_step != EStep::retained) &&
        (m_step != EStep::unmap) && (m_step != EStep::destroy) && (m_step != EStep::free)) m_step = EStep::unmap;
}

bool CComputeBuffer::advance(const std::uint64_t deadline, bool& continuation) noexcept
{
    if ((m_step == EStep::empty) || (m_step == EStep::done) || (m_step == EStep::retained) ||
        (m_step == EStep::ready))
    {
        return true;
    }
    std::uint64_t now{};
    if (platform::threading::query_awake_nanoseconds(now).code != platform::threading::EWaitError::none)
    {
        return false;
    }
    if (!m_progress_time) m_progress_time = now;
    constexpr std::uint64_t diagnostic_interval = 5000000000u;
    if ((now >= m_progress_time) && ((now - m_progress_time) >= diagnostic_interval) &&
        (!m_diagnostic_time || ((now - m_diagnostic_time) >= diagnostic_interval)))
    {
        m_diagnostic_time = now;
        MV_LOG(error, "Vulkan compute buffer no progress operation {} step {}", m_report->operation,
            static_cast<unsigned>(m_step));
    }
    if (now >= deadline)
    {
        continuation = true;
        return true;
    }
    static const char* const names[]{
        "vkCreateBuffer", "vkDestroyBuffer", "vkGetBufferMemoryRequirements2", "vkAllocateMemory",
        "vkFreeMemory", "vkBindBufferMemory", "vkMapMemory", "vkUnmapMemory",
        "vkFlushMappedMemoryRanges", "vkInvalidateMappedMemoryRanges"
    };
    const EStep before = m_step;
    bool called{};
    switch (m_step)
    {
        case EStep::resolve:
        {
            called = true;
            const PFN_vkVoidFunction call = m_access.resolve(m_access.device, names[m_resolve]);
            if (!call)
            {
                fail(EComputePrepCall::resolve, VK_SUCCESS, EComputeOutcome::missing_entry);
                break;
            }
            switch (m_resolve)
            {
                case 0u:
                {
                    m_create = reinterpret_cast<PFN_vkCreateBuffer>(call);
                    break;
                }
                case 1u:
                {
                    m_destroy = reinterpret_cast<PFN_vkDestroyBuffer>(call);
                    break;
                }
                case 2u:
                {
                    m_requirements = reinterpret_cast<PFN_vkGetBufferMemoryRequirements2>(call);
                    break;
                }
                case 3u:
                {
                    m_allocate = reinterpret_cast<PFN_vkAllocateMemory>(call);
                    break;
                }
                case 4u:
                {
                    m_free = reinterpret_cast<PFN_vkFreeMemory>(call);
                    break;
                }
                case 5u:
                {
                    m_bind = reinterpret_cast<PFN_vkBindBufferMemory>(call);
                    break;
                }
                case 6u:
                {
                    m_map = reinterpret_cast<PFN_vkMapMemory>(call);
                    break;
                }
                case 7u:
                {
                    m_unmap = reinterpret_cast<PFN_vkUnmapMemory>(call);
                    break;
                }
                case 8u:
                {
                    m_flush = reinterpret_cast<PFN_vkFlushMappedMemoryRanges>(call);
                    break;
                }
                case 9u:
                {
                    m_invalidate = reinterpret_cast<PFN_vkInvalidateMappedMemoryRanges>(call);
                    break;
                }
                default:
                {
                    return false;
                }
            }
            ++m_resolve;
            if (m_resolve == std::extent_v<decltype(names)>)
            {
                m_resolved = true;
                m_step = EStep::create;
            }
            break;
        }
        case EStep::create:
        {
            called = true;
            VkBufferCreateInfo info{};
            info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
            info.size = 1024u;
            info.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
            info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
            const VkResult result = m_create(m_access.device, &info, nullptr, &m_buffer);
            if ((result != VK_SUCCESS) || !m_buffer)
            {
                fail(EComputePrepCall::buffer_create, result,
                    m_buffer ? EComputeOutcome::retained : EComputeOutcome::native_failed);
            }
            else m_step = EStep::requirements;
            break;
        }
        case EStep::requirements:
        {
            called = true;
            VkBufferMemoryRequirementsInfo2 info{};
            info.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_REQUIREMENTS_INFO_2;
            info.buffer = m_buffer;
            m_dedicated.sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_REQUIREMENTS;
            m_requirement.sType = VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2;
            m_requirement.pNext = &m_dedicated;
            m_requirements(m_access.device, &info, &m_requirement);
            m_report->allocation_bytes = m_requirement.memoryRequirements.size;
            m_report->alignment = m_requirement.memoryRequirements.alignment;
            m_report->memory_type_bits = m_requirement.memoryRequirements.memoryTypeBits;
            m_report->dedicated_required = m_dedicated.requiresDedicatedAllocation;
            m_report->dedicated_preferred = m_dedicated.prefersDedicatedAllocation;
            m_step = EStep::select;
            break;
        }
        case EStep::select:
        {
            const VkMemoryRequirements& required = m_requirement.memoryRequirements;
            if ((required.size < 1024u) || !required.alignment || !required.memoryTypeBits ||
                (required.size > std::numeric_limits<std::size_t>::max()) ||
                (required.size > std::numeric_limits<VkDeviceSize>::max()))
            {
                fail(EComputePrepCall::requirements, VK_SUCCESS, EComputeOutcome::limit);
                break;
            }
            for (std::uint32_t i = 0u; i < m_memory_facts.memoryTypeCount; ++i)
            {
                const VkMemoryType& candidate = m_memory_facts.memoryTypes[i];
                if (((required.memoryTypeBits & (1u << i)) == 0u) ||
                    ((candidate.propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) == 0u) ||
                    (candidate.heapIndex >= m_memory_facts.memoryHeapCount) ||
                    (m_memory_facts.memoryHeaps[candidate.heapIndex].size < required.size))
                {
                    continue;
                }
                if ((m_report->memory_type == UINT32_MAX) ||
                    (((candidate.propertyFlags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) != 0u) &&
                        !m_report->memory_coherent))
                {
                    m_report->memory_type = i;
                    m_report->memory_heap = candidate.heapIndex;
                    m_report->memory_flags = candidate.propertyFlags;
                    m_report->memory_coherent =
                        (candidate.propertyFlags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) != 0u;
                }
            }
            if (m_report->memory_type == UINT32_MAX) fail(EComputePrepCall::memory_select, VK_SUCCESS, EComputeOutcome::unsupported);
            else m_step = EStep::allocate;
            break;
        }
        case EStep::allocate:
        {
            called = true;
            VkMemoryDedicatedAllocateInfo dedicated{};
            dedicated.sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO;
            dedicated.buffer = m_buffer;
            VkMemoryAllocateInfo info{};
            info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
            info.allocationSize = m_requirement.memoryRequirements.size;
            info.memoryTypeIndex = m_report->memory_type;
            info.pNext = (m_report->dedicated_required || m_report->dedicated_preferred) ? &dedicated : nullptr;
            const VkResult result = m_allocate(m_access.device, &info, nullptr, &m_allocation);
            if ((result != VK_SUCCESS) || !m_allocation)
            {
                fail(EComputePrepCall::memory_allocate, result,
                    m_allocation ? EComputeOutcome::retained : EComputeOutcome::native_failed);
            }
            else m_step = EStep::bind;
            break;
        }
        case EStep::bind:
        {
            called = true;
            const VkResult result = m_bind(m_access.device, m_buffer, m_allocation, 0u);
            if (result != VK_SUCCESS) fail(EComputePrepCall::memory_bind, result, EComputeOutcome::native_failed);
            else
            {
                m_bound = true;
                m_step = EStep::map;
            }
            break;
        }
        case EStep::map:
        {
            called = true;
            const VkResult result = m_map(m_access.device, m_allocation, 0u,
                m_requirement.memoryRequirements.size, 0u, &m_mapped);
            if ((result != VK_SUCCESS) || !m_mapped)
            {
                fail(EComputePrepCall::memory_map, result,
                    m_mapped ? EComputeOutcome::retained : EComputeOutcome::native_failed);
            }
            else m_step = EStep::sentinel;
            break;
        }
        case EStep::sentinel:
        {
            const std::uint32_t sentinel = UINT32_MAX;
            for (std::uint32_t i = 0u; i < 256u; ++i)
            {
                std::memcpy(static_cast<std::uint8_t*>(m_mapped) + (i << 2u), &sentinel, sizeof(sentinel));
            }
            m_step = m_report->memory_coherent ? EStep::ready : EStep::flush;
            break;
        }
        case EStep::flush:
        case EStep::invalidate:
        {
            called = true;
            const bool readback = m_step == EStep::invalidate;
            VkMappedMemoryRange range{};
            range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
            range.memory = m_allocation;
            range.offset = 0u;
            range.size = VK_WHOLE_SIZE;
            const VkResult result = readback ? m_invalidate(m_access.device, 1u, &range) :
                m_flush(m_access.device, 1u, &range);
            if (result != VK_SUCCESS) fail(readback ? EComputePrepCall::invalidate : EComputePrepCall::flush,
                result, EComputeOutcome::native_failed);
            else m_step = readback ? EStep::verify : EStep::ready;
            break;
        }
        case EStep::verify:
        {
            m_report->values_valid = m_report->readback_succeeded = m_report->verification_performed = 1u;
            m_report->checked = 256u;
            for (std::uint32_t i = 0u; i < 256u; ++i)
            {
                std::uint32_t actual{};
                std::memcpy(&actual, static_cast<const std::uint8_t*>(m_mapped) + (i << 2u), sizeof(actual));
                m_report->values[i] = actual;
                const std::uint32_t expected = (3u * i) + 7u;
                if (actual != expected)
                {
                    ++m_report->mismatches;
                    if (m_report->first_mismatch == UINT32_MAX)
                    {
                        m_report->first_mismatch = i;
                        m_report->first_expected = expected;
                        m_report->first_actual = actual;
                    }
                }
            }
            m_report->verification_passed = m_report->mismatches == 0u;
            if (m_report->mismatches && (m_report->outcome == EComputeOutcome::success))
            {
                m_report->outcome = EComputeOutcome::verification_failed;
            }
            m_step = EStep::unmap;
            break;
        }
        case EStep::unmap:
        {
            called = m_mapped != nullptr;
            if (m_mapped)
            {
                m_unmap(m_access.device, m_allocation);
                m_mapped = nullptr;
            }
            m_step = EStep::destroy;
            break;
        }
        case EStep::destroy:
        {
            called = m_buffer != VK_NULL_HANDLE;
            if (m_buffer)
            {
                m_destroy(m_access.device, m_buffer, nullptr);
                m_buffer = VK_NULL_HANDLE;
            }
            m_step = EStep::free;
            break;
        }
        case EStep::free:
        {
            called = m_allocation != VK_NULL_HANDLE;
            if (m_allocation)
            {
                m_free(m_access.device, m_allocation, nullptr);
                m_allocation = VK_NULL_HANDLE;
            }
            m_report->buffer_returned = 1u;
            m_step = EStep::done;
            break;
        }
        case EStep::empty:
        case EStep::ready:
        case EStep::done:
        case EStep::retained:
        {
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
            MV_LOG_IMMEDIATE(error, "Vulkan compute buffer native call overran deadline operation {} step {} deadline {} finished {}",
                m_report->operation, static_cast<unsigned>(before), deadline, after);
        }
        if (before != m_step) m_progress_time = after;
    }
    continuation |= ((before == EStep::resolve) && (m_step == EStep::resolve)) ||
        ((before != m_step) && (m_step != EStep::ready) && (m_step != EStep::done));
    return true;
}

}   // namespace rendering::vulkan
