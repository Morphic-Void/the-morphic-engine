
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    HostRuntime_test_cases.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    02 Nov 26
//
//  Context installation failure preserves dependent storage and ambient state.

#include "host/runtime/host.hpp"
#include "host/system/host_context.hpp"
#include "debug/service.hpp"
#include "tests/support/test_context.hpp"

namespace
{
using host::CHost;
using host::CHostContext;

void context_installation_failure(tests::TTestContext& ctx)
{
    auto* const previous_memory = memory::get_ambient_memory_context();
    const auto previous_module = system_context::get_ambient_module_id();
    const auto previous_thread = system_context::get_ambient_thread_id();
    {
        CHostContext context;
        auto* const host_memory = memory::get_ambient_memory_context();
        //  The test executable already installed its registries. A second
        //  installation must fail while leaving dependent storage usable
        //  until the rejected process state has been destroyed.
        TEST_EXPECT(ctx, !context.is_installed() && host_memory != previous_memory);
        TEST_EXPECT(ctx, &host_memory->get_allocator() == &context.allocator());
        TEST_EXPECT(ctx, system_context::get_ambient_module_id() == module_ids::executable);
        TEST_EXPECT(ctx, system_context::get_ambient_thread_id() == thread_ids::host);
        {
            CHost runtime{ context.allocator() };
            auto owner = TInstance<int>::create(7);
            TEST_EXPECT(ctx, owner.is_ready() && *owner == 7);
            TEST_EXPECT(ctx, !host_memory->is_attribution_empty());
        }
        TEST_EXPECT(ctx, host_memory->is_attribution_empty());
        TEST_EXPECT(ctx, debug_system::get_service() == nullptr);
    }
    TEST_EXPECT(ctx, memory::get_ambient_memory_context() == previous_memory);
    TEST_EXPECT(ctx, system_context::get_ambient_module_id() == previous_module);
    TEST_EXPECT(ctx, system_context::get_ambient_thread_id() == previous_thread);
}
}   //  namespace

void run_host_runtime_tests(tests::TTestContext& ctx)
{
    context_installation_failure(ctx);
}
