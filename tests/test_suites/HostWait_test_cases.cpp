
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File: HostWait_test_cases.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date: 06 Nov 26
//
//  Public wait state, adapters, cadence and native/portable Host wait behaviour.

#include "framework/system/system_ids.hpp"
#include <atomic>
#include "tests/test_suites/HostWait_test_cases.hpp"
#include "platform/threading/owner_wait.hpp"
#include "host/runtime/host_cadence.hpp"
#include "framework/threading/CThreadContext.hpp"
#include "framework/threading/messages/message_errors.hpp"
#include "debug/service.hpp"
#include "platform/platform_defines.hpp"

#if MV_PLATFORM_WINDOWS
#include "platform/windows_include.hpp"
#endif

namespace
{
using tests::TTestContext;
using namespace platform::threading;

CWaitDeadline limit(TTestContext& ctx, const std::uint64_t milliseconds)
{
    CWaitDeadline deadline;
    TEST_EXPECT(ctx, (deadline.set_after_milliseconds(milliseconds).code == EWaitError::none));
    return deadline;
}

void publication_boundaries(TTestContext& ctx)
{
    COwnerWait owner;
    const CWaitDeadline immediate = limit(ctx, 0u);
    TEST_EXPECT(ctx, !owner.endpoint().is_valid());
    TEST_EXPECT(ctx, !owner.endpoint().signal());
    TEST_EXPECT(ctx, (owner.error().code == EWaitError::invalid_argument));
    TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::invalid_argument));
    TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::invalid_argument));
    owner.release(); // Uninitialised release is harmless; it does not latch release.
    TEST_EXPECT(ctx, (owner.initialise().code == EWaitError::none));
    TEST_EXPECT(ctx, (owner.initialise().code == EWaitError::invalid_argument));
    TEST_EXPECT(ctx, owner.endpoint().is_valid());
    TEST_EXPECT(ctx, (owner.error().code == EWaitError::none));
    TEST_EXPECT(ctx, (owner.wait(CWaitDeadline{}).status == EOwnerWaitStatus::invalid_argument));
    TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::timed_out));
    const SWakeEndpoint wake = owner.endpoint();
    std::atomic<std::uint32_t> value{ 0u };

    //  Coalesced work preceding acknowledgement belongs to the durable pass.
    value.store(42u, std::memory_order_relaxed);
    TEST_EXPECT(ctx, wake.signal());
    TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::activity));
    TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::activity));
    value.store(42u, std::memory_order_relaxed);
    TEST_EXPECT(ctx, wake.signal());
    TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::none));
    TEST_EXPECT(ctx, (value.load(std::memory_order_relaxed) == 42u));
    TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::timed_out));

    //  A publication after the final check remains observable even at expiry.
    TEST_EXPECT(ctx, wake.signal());
    TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::activity));
    TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::none));

    TEST_EXPECT(ctx, wake.signal());
    owner.release(); // Release wins over already-pending activity.
    TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::released));
    TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::none));
    TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::released));
    TEST_EXPECT(ctx, wake.signal()); // Release is not producer quiescence.
    owner.release();
    TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::released));
}

void source_validation(TTestContext& ctx)
{
    COwnerWait owner;
    TEST_EXPECT(ctx, (owner.initialise().code == EWaitError::none));
    const CWaitDeadline immediate = limit(ctx, 0u);
    constexpr SOwnerWaitSource invalid[]{
        { static_cast<EOwnerWaitSourceKind>(99u), -1, 0u },
        { EOwnerWaitSourceKind::none, 0, 0u },
        { EOwnerWaitSourceKind::none, -1, 1u },
        { EOwnerWaitSourceKind::owner_queue, 0, 1u },
        { EOwnerWaitSourceKind::owner_queue, -1, 0u },
        { EOwnerWaitSourceKind::readable_descriptor, -1, 1u },
        { EOwnerWaitSourceKind::readable_descriptor, 0, 0u }
    };
    for (const SOwnerWaitSource source : invalid)
    {
        TEST_EXPECT(ctx, (source.validate() == EWaitError::invalid_argument));
        TEST_EXPECT(ctx, (owner.wait(immediate, source).status == EOwnerWaitStatus::invalid_argument));
    }
#if !MV_PLATFORM_WINDOWS
    constexpr SOwnerWaitSource queue{ EOwnerWaitSourceKind::owner_queue, -1, 1u };
    TEST_EXPECT(ctx, (owner.wait(immediate, queue).status == EOwnerWaitStatus::unsupported));
#endif
#if !MV_PLATFORM_LINUX
    constexpr SOwnerWaitSource descriptor{ EOwnerWaitSourceKind::readable_descriptor, 0, 1u };
    TEST_EXPECT(ctx, (owner.wait(immediate, descriptor).status == EOwnerWaitStatus::unsupported));
#endif
    TEST_EXPECT(ctx, (owner.error().code == EWaitError::none));
}

void adapters(TTestContext& ctx)
{
    COwnerWait owner;
    TEST_EXPECT(ctx, (owner.initialise().code == EWaitError::none));
    const CWaitDeadline immediate = limit(ctx, 0u);
    std::atomic<std::uint32_t> pending{ 0u }, stop{ 0u };
    threading::CNotification notification;
    TEST_EXPECT(ctx, notification.initialise(pending, owner.endpoint()));
    TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::none));
    TEST_EXPECT(ctx, notification.endpoint().signal());
    TEST_EXPECT(ctx, notification.endpoint().signal());
    TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::activity));
    TEST_EXPECT(ctx, (pending.load(std::memory_order_acquire) == 1u));
    TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::none));
    notification.reader().clear_pending();
    TEST_EXPECT(ctx, notification.endpoint().signal());
    TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::activity));

    TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::none));
    const modules::SHostStopEndpoint endpoint{ &stop, owner.endpoint() };
    TEST_EXPECT(ctx, endpoint.request());
    TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::activity));
    TEST_EXPECT(ctx, (stop.load(std::memory_order_acquire) == 1u));

    threading::CThreadControlState control;
    control.install_owner_wake(owner.endpoint());
    control.mark_startup();
    TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::none));
    control.mark_running();
    TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::activity));
    TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::none));
    control.mark_waiting();
    control.mark_running();
    TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::timed_out));
    control.mark_exited();
    TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::activity));

    platform::system::CPerfCountConversion conversion;
    TEST_EXPECT(ctx, conversion.init());
    threading::CThreadResources resources(module_ids::executable, module_ids::executable,
        thread_ids::executive, conversion);
    resources.owner_wake = owner.endpoint();
    TEST_EXPECT(ctx, resources.worker_to_host_msgs.initialise(0u));
    TEST_EXPECT(ctx, resources.host_to_worker_msgs.initialise(0u));
    threading::CThreadContext context(resources);
    threading::CErasedPodMsg message;
    message.assign_payload(threading::UnrecognisedMsg{});
    TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::none));
    TEST_EXPECT(ctx, context.post(message));
    TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::activity));
    TEST_EXPECT(ctx, resources.worker_to_host_msgs.read(message));
    TEST_EXPECT(ctx, resources.host_to_worker_msgs.post(message));
    TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::none));
    TEST_EXPECT(ctx, context.read(message));
    TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::activity));

    debug_system::CDebugServiceState debug;
    debug.install_shutdown_wake(owner.endpoint());
    TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::none));
    debug.request_shutdown(debug_system::EShutdownReason::fatal_incident);
    TEST_EXPECT(ctx, (owner.wait(immediate).status == EOwnerWaitStatus::activity));
}

struct SClock
{
    std::uint64_t now{ 0u };
    bool failed{ false };
    static WaitError read(void* const context, std::uint64_t& value) noexcept
    {
        SClock& self = *static_cast<SClock*>(context);
        value = self.now;
        return self.failed ? WaitError{ EWaitError::native_failure, 71u } : WaitError{};
    }
};

void cadence(TTestContext& ctx)
{
    SClock clock;
    host::CHostCadence schedule({ &clock, &SClock::read });
    std::uint64_t remaining = 0u;
    TEST_EXPECT(ctx, (schedule.remaining(remaining).code == EWaitError::none));
    TEST_EXPECT(ctx, (remaining == 8333334u));
    clock.now = 2000000u;
    TEST_EXPECT(ctx, (schedule.remaining(remaining).code == EWaitError::none));
    TEST_EXPECT(ctx, (remaining == 6333334u));
    clock.now = 8333334u;
    TEST_EXPECT(ctx, (schedule.remaining(remaining).code == EWaitError::none));
    TEST_EXPECT(ctx, (remaining == 8333333u));
    clock.now = 50000000u;
    TEST_EXPECT(ctx, (schedule.remaining(remaining).code == EWaitError::none));
    TEST_EXPECT(ctx, (remaining == 8333334u));
    clock.now = 1000000000u;
    TEST_EXPECT(ctx, (schedule.remaining(remaining).code == EWaitError::none));
    TEST_EXPECT(ctx, (remaining == 8333334u));
    --clock.now;
    TEST_EXPECT(ctx, (schedule.remaining(remaining).code == EWaitError::native_failure));
    clock.failed = true;
    TEST_EXPECT(ctx, (schedule.remaining(remaining).native_error == 71u));
    clock = { UINT64_MAX - 4u, false };
    host::CHostCadence overflow({ &clock, &SClock::read });
    TEST_EXPECT(ctx, (overflow.remaining(remaining).code == EWaitError::overflow));
}

#if MV_PLATFORM_WINDOWS
void native_queue(TTestContext& ctx)
{
    COwnerWait owner;
    TEST_EXPECT(ctx, (owner.initialise().code == EWaitError::none));
    MSG message{};
    constexpr UINT wake_message = WM_APP + 170u;
    (void)PeekMessageW(&message, nullptr, wake_message, wake_message, PM_NOREMOVE);
    TEST_EXPECT(ctx, PostThreadMessageW(GetCurrentThreadId(), wake_message, 0u, 0));
    TEST_EXPECT(ctx, PeekMessageW(&message, nullptr, wake_message, wake_message, PM_NOREMOVE));
    TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::none));
    TEST_EXPECT(ctx, (owner.wait(limit(ctx, 1u)).status == EOwnerWaitStatus::timed_out));
    constexpr SOwnerWaitSource queue{ EOwnerWaitSourceKind::owner_queue, -1, 1u };
    TEST_EXPECT(ctx, (owner.wait(limit(ctx, 1000u), queue).status == EOwnerWaitStatus::native_activity));
    TEST_EXPECT(ctx, PeekMessageW(&message, nullptr, wake_message, wake_message, PM_REMOVE));
    TEST_EXPECT(ctx, (message.message == wake_message));
}
#endif
}

void run_host_wait_tests(TTestContext& ctx)
{
    publication_boundaries(ctx);
    source_validation(ctx);
    adapters(ctx);
    cadence(ctx);
#if MV_PLATFORM_WINDOWS
    native_queue(ctx);
#endif
}
