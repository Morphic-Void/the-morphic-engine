
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_compute_buffer.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    10 Dec 26
//
//  RenderPrep-owned dedicated compute buffer, host mapping and fixed readback.

#pragma once

#include "runtime/vulkan_compute.hpp"

namespace rendering::vulkan
{

enum class EComputePrepCall : std::uint32_t
{
    none, resolve, buffer_create, requirements, memory_select, memory_allocate,
    memory_bind, memory_map, flush, invalidate, memory_unmap, buffer_destroy, memory_free
};

struct SComputeReport
{
    SComputeExecutionResult execution;
    SDeviceResult::SIdentity selected;
    std::uint64_t operation{}, resource{}, device_grant{}, allocation_bytes{}, alignment{}, atom_bytes{};
    std::uint32_t memory_type_bits{}, memory_type{ UINT32_MAX }, memory_flags{}, memory_heap{ UINT32_MAX };
    EComputeOutcome outcome{ EComputeOutcome::not_pending };
    EComputePrepCall first_call{ EComputePrepCall::none }, cleanup_call{ EComputePrepCall::none };
    VkResult first_native{ VK_SUCCESS }, cleanup_native{ VK_SUCCESS };
    std::uint32_t values[256]{};
    std::uint32_t values_valid{}, checked{}, mismatches{}, first_mismatch{ UINT32_MAX },
        first_expected{}, first_actual{}, readback_attempted{}, readback_succeeded{},
        verification_performed{}, verification_passed{}, cancelled{}, buffer_returned{},
        cleanup_complete{}, memory_coherent{}, dedicated_required{}, dedicated_preferred{};
};

class CComputeBuffer final
{
    friend struct SComputeTestAccess;
public:
    [[nodiscard]] bool begin(const SDeviceAccess& access, const VkPhysicalDeviceMemoryProperties& memory,
        const std::uint64_t atom_bytes, SComputeReport& report) noexcept;
    [[nodiscard]] bool advance(const std::uint64_t deadline, bool& continuation) noexcept;
    void request_readback() noexcept;
    void request_cleanup() noexcept;
    [[nodiscard]] bool ready() const noexcept { return m_step == EStep::ready; }
    [[nodiscard]] bool empty() const noexcept { return m_step == EStep::empty; }
    [[nodiscard]] bool finished() const noexcept { return m_step == EStep::done; }
    [[nodiscard]] bool retained() const noexcept { return m_step == EStep::retained; }
    [[nodiscard]] bool pending() const noexcept { return m_step != EStep::empty && m_step != EStep::done; }
    [[nodiscard]] VkBuffer handle() const noexcept { return m_buffer; }
private:
    enum class EStep : std::uint8_t
    {
        empty, resolve, create, requirements, select, allocate, bind, map, sentinel,
        flush, ready, invalidate, verify, unmap, destroy, free, done, retained
    };
    void fail(const EComputePrepCall call, const VkResult native, const EComputeOutcome outcome) noexcept;
    SDeviceAccess m_access;
    VkPhysicalDeviceMemoryProperties m_memory_facts{};
    SComputeReport* m_report{};
    PFN_vkCreateBuffer m_create{};
    PFN_vkDestroyBuffer m_destroy{};
    PFN_vkGetBufferMemoryRequirements2 m_requirements{};
    PFN_vkAllocateMemory m_allocate{};
    PFN_vkFreeMemory m_free{};
    PFN_vkBindBufferMemory m_bind{};
    PFN_vkMapMemory m_map{};
    PFN_vkUnmapMemory m_unmap{};
    PFN_vkFlushMappedMemoryRanges m_flush{};
    PFN_vkInvalidateMappedMemoryRanges m_invalidate{};
    VkBuffer m_buffer{};
    VkDeviceMemory m_allocation{};
    void* m_mapped{};
    VkMemoryRequirements2 m_requirement{};
    VkMemoryDedicatedRequirements m_dedicated{};
    EStep m_step{};
    std::uint32_t m_resolve{};
    bool m_resolved{};
    std::uint64_t m_progress_time{}, m_diagnostic_time{};
    bool m_bound{};
};

}   // namespace rendering::vulkan
