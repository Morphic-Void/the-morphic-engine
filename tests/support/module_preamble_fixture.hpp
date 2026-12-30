
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    module_preamble_fixture.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    24 Nov 26
//
//  Binding setup and allocation observations shared by execution tests.

#pragma once

#include "host/module/bound_module.hpp"
#include "tests/support/test_allocator.hpp"
#include "platform/threading/native_thread_id.hpp"
#include <atomic>

namespace modules
{
struct SBoundModuleTestAccess
{
    static FPopulateCoreFunctions population_function(const CBoundModule& binding) noexcept
    {
        return binding.m_bootstrap.populate_core_functions;
    }

    static EBindingResult MV_STD_ABI_CALL thread(const thread_ids::id_type) noexcept { return EBindingResult::success; }
    static EBindingResult MV_STD_ABI_CALL provision(void* const) noexcept { return EBindingResult::success; }
    static EBindingResult MV_STD_ABI_CALL memory(memory::CMemoryContext* const) noexcept { return EBindingResult::success; }
    static void install(CBoundModule& binding, const decltype(&provision) provisioning = &provision,
        const decltype(&memory) install_memory = &memory) noexcept
    {
        binding.m_installed = true;
        binding.m_core.install_ambient_thread_id = &thread;
        binding.m_core.install_thread_provisioning = provisioning;
        binding.m_core.install_thread_memory_context = install_memory;
    }
};
}

namespace tests
{

struct SDllAllocation
{
    platform::threading::CPlatformThreadId allocated_on, freed_on;
    void* primary{ nullptr };
    bool track_primary{ true };
    std::atomic<unsigned> allocations{ 0u }, frees{ 0u };
    static void* MV_STD_ABI_CALL allocate(void* const cookie, const std::size_t alignment, const std::size_t bytes) noexcept
    {
        SDllAllocation& self = *static_cast<SDllAllocation*>(cookie);
        void* const pointer = tests::allocate_scalar_test_memory(nullptr, alignment, bytes);
        const unsigned index = self.allocations.fetch_add(1u);
        if (self.track_primary && (index == 0u))
        {
            self.allocated_on = platform::threading::query_current_thread_id();
            self.primary = pointer;
        }
        return pointer;
    }
    static bool MV_STD_ABI_CALL free(void* const cookie, const std::size_t alignment, void* const pointer) noexcept
    {
        SDllAllocation& self = *static_cast<SDllAllocation*>(cookie);
        if (self.track_primary && (pointer == self.primary)) self.freed_on = platform::threading::query_current_thread_id();
        ++self.frees;
        return tests::deallocate_scalar_test_memory(nullptr, alignment, pointer);
    }
};

}   // namespace tests
