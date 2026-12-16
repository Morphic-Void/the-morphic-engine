
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    OwnerWait_native_test_cases.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    29 Nov 26
//
//  Public owner-wait regressions. Run through the bounded subprocess harness.

#include "tests/test_suites/HostWait_test_cases.hpp"
#include "platform/threading/owner_wait.hpp"
#include "platform/platform_defines.hpp"
#include <atomic>
#include <chrono>
#include <cstring>
#include <thread>

#if MV_PLATFORM_WINDOWS
#include "platform/windows_include.hpp"
#endif

namespace
{
using tests::TTestContext;
using namespace platform::threading;
using Clock = std::chrono::steady_clock;
constexpr auto k_response_limit = std::chrono::seconds(2);
constexpr auto k_ready_limit = std::chrono::seconds(5);
constexpr std::uint64_t k_wait_milliseconds = 10000u;
constexpr std::uint64_t k_deadline_reserve_ns = 1000000000u;

bool await_ready(const std::atomic<bool>& ready)
{
    const auto end = Clock::now() + k_ready_limit;
    while (!ready.load(std::memory_order_acquire))
    {
        if (Clock::now() >= end) return false;
        std::this_thread::yield();
    }
    return true;
}

//  Readiness is published before wait(), not from within the native backend.
//  The delay gives parking an opportunity; it does not prove the thread parked.
void wake_attempt(TTestContext& ctx, const bool releasing, const SOwnerWaitSource source,
    const bool message)
{
    COwnerWait owner;
    const WaitError initialised = owner.initialise();
    TEST_EXPECT(ctx, (initialised.code == EWaitError::none));
    if (initialised.code != EWaitError::none) return;
    const SWakeEndpoint endpoint = owner.endpoint();
    CWaitDeadline deadline;
    const WaitError timed = deadline.set_after_milliseconds(k_wait_milliseconds);
    TEST_EXPECT(ctx, (timed.code == EWaitError::none));
    if (timed.code != EWaitError::none) return;

#if MV_PLATFORM_WINDOWS
    constexpr UINT wake_message = WM_APP + 171u;
    MSG received{};
    (void)PeekMessageW(&received, nullptr, wake_message, wake_message, PM_NOREMOVE);
    const DWORD owner_thread = GetCurrentThreadId();
#else
    (void)message;
#endif
    std::atomic<bool> ready{ false }, work{ false };
    bool producer_ready = false, notified = false;
    Clock::time_point notification_entered{}, notification_returned{};
    std::thread producer([&] {
        producer_ready = await_ready(ready);
        if (!producer_ready) return;
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
        if (releasing)
        {
            notification_entered = Clock::now();
            owner.release();
            notification_returned = Clock::now();
            notified = true;
        }
#if MV_PLATFORM_WINDOWS
        else if (message)
        {
            notification_entered = Clock::now();
            notified = PostThreadMessageW(owner_thread, wake_message, 73u, 0) != FALSE;
            notification_returned = Clock::now();
        }
#endif
        else
        {
            work.store(true, std::memory_order_release);
            notification_entered = Clock::now();
            notified = endpoint.signal();
            notification_returned = Clock::now();
        }
    });

    bool completed = false;
    bool saw_native_activity = false;
    SOwnerWaitResult result;
    for (;;)
    {
        const WaitError acknowledged = owner.begin_cycle();
        TEST_EXPECT(ctx, (acknowledged.code == EWaitError::none));
        if (acknowledged.code != EWaitError::none) break;
        if (work.load(std::memory_order_acquire))
        {
            completed = true;
            break;
        }
#if MV_PLATFORM_WINDOWS
        if (message && PeekMessageW(&received, nullptr, wake_message, wake_message, PM_REMOVE))
        {
            TEST_EXPECT(ctx, (received.wParam == 73u));
            completed = true;
            break;
        }
#endif
        ready.store(true, std::memory_order_release);
        result = owner.wait(deadline, source);
        if (result.status == EOwnerWaitStatus::released)
        {
            completed = releasing;
            break;
        }
        if (result.status == EOwnerWaitStatus::native_activity)
        {
            saw_native_activity = true;
        }
        else if (result.status != EOwnerWaitStatus::activity)
        {
            break;
        }
        //  A hint is not work. Recheck the durable predicate, keeping the deadline.
        std::uint64_t remaining = 0u;
        if ((deadline.remaining_nanoseconds(remaining).code != EWaitError::none) || !remaining)
        {
            break;
        }
    }
    const auto observed = Clock::now(); // Capture before join supplies synchronization.
    //  Independently reject completion at or near deadline expiry, even if a
    //  delayed notifier returns shortly before (or after) that observation.
    //  Native timeouts can return slightly before the engine clock's deadline.
    std::uint64_t remaining_at_observation = 0u;
    const WaitError observed_deadline = deadline.remaining_nanoseconds(remaining_at_observation);
    producer.join(); // Even release does not permit early destruction of owner.
    TEST_EXPECT(ctx, producer_ready);
    TEST_EXPECT(ctx, notified);
    TEST_EXPECT(ctx, completed);
    TEST_EXPECT(ctx, (observed_deadline.code == EWaitError::none));
    TEST_EXPECT(ctx, (remaining_at_observation >= k_deadline_reserve_ns));
    if (producer_ready)
    {
        //  The owner may observe work before the notifying call returns. Zero
        //  then means no post-return delay; it is not a negative response time.
        //  Bracket the call for diagnostics, but exclude publisher scheduling
        //  and time inside the call from the post-return response requirement.
        const auto elapsed = (observed > notification_returned) ?
            observed - notification_returned : Clock::duration::zero();
        std::cout << "OwnerWait notification call us: " <<
            std::chrono::duration_cast<std::chrono::microseconds>(notification_returned - notification_entered).count() <<
            "; post-return response us: " <<
            std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count() <<
            "; deadline remaining ns: " << remaining_at_observation << '\n';
        TEST_EXPECT(ctx, (elapsed < k_response_limit));
    }
    if (message) TEST_EXPECT(ctx, saw_native_activity);
    TEST_EXPECT(ctx, (owner.error().code == EWaitError::none));
}

void publications(TTestContext& ctx)
{
    constexpr std::uint32_t producer_count = 2u, item_shift = 8u, item_count = 1u << item_shift;
    constexpr std::uint32_t burst_shift = 3u, burst_mask = (1u << burst_shift) - 1u;
    struct SProducer
    {
        std::uint32_t values[item_count]{};
        std::atomic<std::uint32_t> published{ 0u };
        std::atomic<std::uint32_t> drained{ 0u };
        bool ready{ false }, notified{ true }, drain_completed{ true };
    };
    SProducer sources[producer_count];
    std::thread producers[producer_count];
    std::uint32_t consumed[producer_count]{};
    std::atomic<bool> ready{ false };
    COwnerWait owner;
    const WaitError initialised = owner.initialise();
    TEST_EXPECT(ctx, (initialised.code == EWaitError::none));
    if (initialised.code != EWaitError::none) return;
    CWaitDeadline deadline;
    const WaitError timed = deadline.set_after_milliseconds(k_wait_milliseconds);
    TEST_EXPECT(ctx, (timed.code == EWaitError::none));
    if (timed.code != EWaitError::none) return;
    //  This is an overall completion watchdog, not a throughput or per-wake
    //  latency requirement. All participants share the same absolute budget.
    const auto completion_end = Clock::now() + std::chrono::milliseconds(k_wait_milliseconds);
    const SWakeEndpoint endpoint = owner.endpoint();
    for (std::uint32_t p = 0u; p < producer_count; ++p)
    {
        producers[p] = std::thread([&, p] {
            SProducer& source = sources[p];
            source.ready = await_ready(ready);
            if (!source.ready) return;
            for (std::uint32_t i = 0u; i < item_count; ++i)
            {
                source.values[i] = (p << item_shift) + i + 1u;
                source.published.store((i + 1u), std::memory_order_release);
                if (!endpoint.signal()) source.notified = false;
                if ((i & burst_mask) == 0u) std::this_thread::yield();
                //  Backpressure after each burst guarantees repeated owner
                //  cycles instead of allowing one drain after all producers exit.
                if ((i & burst_mask) == burst_mask)
                {
                    while (source.drained.load(std::memory_order_acquire) < (i + 1u))
                    {
                        if (Clock::now() >= completion_end)
                        {
                            source.drain_completed = false;
                            return;
                        }
                        std::this_thread::yield();
                    }
                }
            }
        });
    }
    bool completed = false;
    for (;;)
    {
        const WaitError acknowledged = owner.begin_cycle();
        TEST_EXPECT(ctx, (acknowledged.code == EWaitError::none));
        if (acknowledged.code != EWaitError::none) break;
        completed = true;
        for (std::uint32_t p = 0u; p < producer_count; ++p)
        {
            //  Publication storage has its own synchronization. This tests the
            //  owner/drain/wait protocol, not isolated owner-wait memory ordering.
            const std::uint32_t count = sources[p].published.load(std::memory_order_acquire);
            while (consumed[p] < count)
            {
                const std::uint32_t i = consumed[p]++;
                TEST_EXPECT(ctx, (sources[p].values[i] == ((p << item_shift) + i + 1u)));
            }
            sources[p].drained.store(consumed[p], std::memory_order_release);
            completed = completed && (consumed[p] == item_count);
        }
        if (completed) break;
        ready.store(true, std::memory_order_release);
        const SOwnerWaitResult result = owner.wait(deadline);
        if ((result.status != EOwnerWaitStatus::activity) || (Clock::now() >= completion_end))
        {
            break;
        }
    }
    const auto observed = Clock::now();
    for (std::thread& producer : producers) producer.join();
    TEST_EXPECT(ctx, completed);
    TEST_EXPECT(ctx, (observed < completion_end));
    for (const SProducer& source : sources)
    {
        TEST_EXPECT(ctx, source.ready);
        TEST_EXPECT(ctx, source.notified);
        TEST_EXPECT(ctx, source.drain_completed);
    }
    TEST_EXPECT(ctx, (owner.error().code == EWaitError::none));
}
}

int run_owner_wait_native_tests(const char* const case_name)
{
    TTestContext ctx;
    const bool signal = std::strcmp(case_name, "signal") == 0;
    const bool release = std::strcmp(case_name, "release") == 0;
    const bool message = std::strcmp(case_name, "message") == 0;
    const bool signal_messages = std::strcmp(case_name, "signal-messages") == 0;
    if (std::strcmp(case_name, "publication") == 0)
    {
        publications(ctx);
    }
    else if (signal || release || message || signal_messages)
    {
#if !MV_PLATFORM_WINDOWS
        if (message || signal_messages)
        {
            std::cerr << "OwnerWait native message waits are unsupported on this platform.\n";
            return 1;
        }
#endif
        SOwnerWaitSource source;
        if (message || signal_messages)
        {
            source = { EOwnerWaitSourceKind::owner_queue, -1, 1u };
        }
        //  Every attempt must pass. These are opportunities to park, not retries.
        for (unsigned attempt = 0u; attempt < 4u; ++attempt)
        {
            wake_attempt(ctx, release, source, message);
            if (ctx.failed) break;
        }
    }
#if MV_PLATFORM_LINUX
    else if (run_owner_wait_linux_tests(ctx, case_name))
    {
        return ctx.report("OwnerWaitNative");
    }
#endif
    else
    {
        std::cerr << "Unknown owner-wait case: " << case_name << '\n';
        return 1;
    }
    return ctx.report("OwnerWaitNative");
}
