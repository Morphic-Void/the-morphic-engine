
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    HostMaintenance_test_cases.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    03 Nov 26
//
//  Native package startup rejects an already-installed notification.

#include "framework/system/system_ids.hpp"
#include "host/threading/CThreadPackage.hpp"
#include "host/runtime/host_restrictions.hpp"
#include "tests/support/test_context.hpp"

namespace
{
std::uint32_t MV_STD_ABI_CALL unexpected_entry(void* const) noexcept { return 1u; }

void startup_rollback(tests::TTestContext& ctx)
{
    platform::system::CPerfCountConversion conversion;
    TEST_EXPECT(ctx, conversion.init());
    host::CHostRestrictions restriction;
    const threading::ThreadConfig config{ thread_ids::executive, module_ids::executive,
        platform::threading::EThreadPriority::Normal, &unexpected_entry };
    threading::CThreadPackage package{ config, conversion };
    threading::CNotification notification;
    std::atomic<std::uint32_t> already_installed{ 0u };
    modules::SHostExecutionContext view;
    view.restriction = restriction.reader();
    view.subscription.value = 1u;
    TEST_EXPECT(ctx, notification.initialise(already_installed));
    TEST_EXPECT(ctx, (package.install_host_execution(view, notification) && !package.startup()));
}
}   //  namespace

void run_host_maintenance_tests(tests::TTestContext& ctx)
{
    startup_rollback(ctx);
}

void run_platform_preparation_test(tests::TTestContext& ctx);

int run_host_maintenance_focused()
{
    tests::TTestContext ctx;
    run_host_maintenance_tests(ctx);
    run_platform_preparation_test(ctx);
    return ctx.report("HostMaintenance");
}
