
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    Audio_test_suite.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    31 Oct 26
//
//  Hardware-free generation, native delivery, timing and execution exercises.

#include "executive/runtime/audio_generator.hpp"
#include "framework/system/system_ids.hpp"
#include "framework/communications/module_tests.hpp"
#include "framework/module/module_messages.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <thread>
#include <atomic>
#include "audio/runtime/audio_execution.hpp"
#if MV_PLATFORM_WINDOWS
#include "tests/test_suites/Wasapi_test_device.hpp"
#include "platform/threading/awake_clock.hpp"
#endif
#include "framework/threading/messages/message_helpers.hpp"
#include "tests/support/test_allocator.hpp"
#include "tests/support/test_context.hpp"
#include "tests/support/test_scopes.hpp"
#include "tests/test_suites/Audio_test_suite.hpp"


namespace
{
using tests::TTestContext;
using namespace platform::threading;

void signal_tests(TTestContext& ctx)
{
    for (const std::uint32_t rate : { 44100u, 48000u, 96000u })
    {
        executive::CAudioGenerator whole, split;
        TEST_EXPECT(ctx, (whole.reset(rate) && split.reset(rate)));
        const auto end = rate * 5u;
        const auto padded = end + (rate / 4u);
        std::vector<float> reference(((padded + 33u) * 2u), 9.0f), chunks(reference.size(), 9.0f);
        whole.fill(reference.data(), (padded + 33u));
        std::uint32_t cursor = 0u;
        while (cursor < (padded + 33u))
        {
            const auto remaining = padded + 33u - cursor;
            const auto count = (remaining < 127u) ? remaining : 127u;
            split.fill((chunks.data() + (cursor * 2u)), count);
            cursor += count;
        }
        TEST_EXPECT(ctx, (reference == chunks));
        TEST_EXPECT(ctx, ((whole.position() == padded) && (whole.end() == padded)));
        TEST_EXPECT(ctx, ((reference[0] == 0.0f) && (reference[(end - 1u) * 2u] == 0.0f)));
        bool stereo = true, bounded = true, silent = true;
        double energy_up = 0.0, energy_plateau = 0.0, energy_down = 0.0;
        unsigned crossings = 0u;
        for (std::uint32_t i = 0; i < (padded + 33u); ++i)
        {
            const float value = reference[i * 2u];
            stereo = stereo && (value == reference[(i * 2u) + 1u]);
            bounded = bounded && std::isfinite(value) && (std::abs(value) <= 0.1f);
            if (i >= end)
            {
                silent = silent && (value == 0.0f);
            }
            if (i < rate) energy_up += value * value;
            if ((i >= (rate * 2u)) && (i < (rate * 3u)))
            {
                energy_plateau += value * value;
                if ((value > 0.0f) && (reference[(i - 1u) * 2u] <= 0.0f))
                {
                    ++crossings;
                }
            }
            if ((i >= (rate * 4u)) && (i < end))
            {
                energy_down += value * value;
            }
        }
        TEST_EXPECT(ctx, (stereo && bounded && silent));
        TEST_EXPECT(ctx, ((crossings == 261u) || (crossings == 262u)));
        TEST_EXPECT(ctx, ((energy_plateau > (9.0 * energy_up)) && (energy_plateau > (9.0 * energy_down))));
        TEST_EXPECT(ctx, whole.reset(rate));
        whole.fill(reference.data(), end);
        TEST_EXPECT(ctx, (whole.position() == end));
        whole.fill(reference.data(), ((rate >> 2u) - 1u));
        TEST_EXPECT(ctx, (whole.position() < whole.end()));
        whole.fill(reference.data(), 1u);
        TEST_EXPECT(ctx, (whole.position() == whole.end()));
    }
    executive::CAudioGenerator invalid;
    TEST_EXPECT(ctx, (!invalid.reset(0u) && !invalid.reset(~0u)));
}

//  A single-owner output with independently advanced device consumption.
//  Save only the last write for comparisons against uninterrupted generation.
struct FakeOutput final : audio::IAudioOutput
{
    static constexpr std::uint32_t k_capacity = 8192u;
    std::array<float, audio::CAudioRun::k_block << 1u> last{};
    audio::SPcmProgress current{};
    std::uint32_t rate{ 1000u }, written{}, capacity{ k_capacity };
    std::uint64_t submitted{};
    std::uint64_t* expire_during_start{ nullptr };
    modules::ETestRunStatus opening{ modules::ETestRunStatus::success };
    bool start_ok{ true }, close_ok{ true }, lost{ false };
    unsigned opens{}, starts{}, closes{};

    modules::ETestRunStatus open(std::uint32_t& sample_rate) noexcept override
    {
        ++opens;
        lost = false;
        current = { capacity, 0u };
        submitted = written = 0u;
        sample_rate = rate;
        return opening;
    }
    audio::SPcmProgress progress() const noexcept override { return current; }
    std::int32_t write(const float* const samples, const std::uint32_t frames) noexcept override
    {
        if (!frames || (frames > current.writable) || (frames > audio::CAudioRun::k_block))
        {
            return -1;
        }
        std::copy_n(samples, (frames << 1u), last.begin());
        written = frames;
        submitted += frames;
        current.writable -= frames;
        return static_cast<std::int32_t>(frames);
    }
    void consume(const std::uint32_t frames) noexcept
    {
        const std::uint32_t count = std::min(frames, (capacity - current.writable));
        current.consumed += count;
        current.writable += count;
    }
    bool start(const std::uint64_t) noexcept override
    {
        ++starts;
        if (expire_during_start) *expire_during_start += 15000u;
        return start_ok;
    }
    bool close() noexcept override
    {
        ++closes;
        return close_ok;
    }
    bool refresh() noexcept override { return !lost; }
};

struct FakeClock
{
    struct Entry { const platform::threading::CWaitDeadline* key{}; std::uint64_t end{}; unsigned sets{}; };
    std::array<Entry, 3> entries{};
    std::uint64_t awake_ms{ 0u };
    bool fail_set{ false }, fail_query{ false };
    FakeOutput* complete_on_query{ nullptr };
    audio::SRunClock clock() noexcept
    {
        return { this,
            [](void* const data, platform::threading::CWaitDeadline& deadline, const std::uint64_t ms) noexcept -> WaitError {
                auto& self = *static_cast<FakeClock*>(data);
                if (self.fail_set)
                {
                    return { EWaitError::unsupported, 71u };
                }
                for (auto& entry : self.entries)
                {
                    if (!entry.key || (entry.key == &deadline))
                    {
                        entry.key = &deadline;
                        entry.end = self.awake_ms + ms;
                        ++entry.sets;
                        return {};
                    }
                }
                return { EWaitError::invalid_argument, 0u };
            },
            [](void* const data, const platform::threading::CWaitDeadline& deadline, std::uint64_t& ns) noexcept -> WaitError {
                auto& self = *static_cast<FakeClock*>(data);
                ns = 0u;
                if (self.complete_on_query)
                {
                    self.complete_on_query->consume(5250u);
                    self.complete_on_query = nullptr;
                }
                if (self.fail_query)
                {
                    return { EWaitError::native_failure, 72u };
                }
                for (auto& entry : self.entries)
                {
                    if (entry.key == &deadline)
                    {
                        ns = (entry.end > self.awake_ms) ? (entry.end - self.awake_ms) * 1000000u : 0u;
                        return {};
                    }
                }
                return { EWaitError::invalid_argument, 0u };
            } };
    }
};

#if MV_PLATFORM_WINDOWS
void wasapi_tests(TTestContext& ctx)
{
    using modules::ETestRunStatus;
    using modules::EIdleResult;
    using EFault = tests::SWasapiDevice::EFault;
    const modules::SExecutionV1 descriptor = audio::audio_execution();
    TEST_EXPECT(ctx, (descriptor.is_valid() && descriptor.wait && !descriptor.flags));
    COwnerWait owner;
    TEST_EXPECT(ctx, (owner.initialise().code == EWaitError::none));
    if (!owner.borrow().valid()) return;

    tests::SWasapiDevice device;
    audio::CWasapiOutput output{ owner.borrow(), device.system() };
    FakeClock clock;
    executive::CAudioGenerator generator;
    audio::CAudioRun run{ output, clock.clock() };
    SOwnerWaitDiagnostic diagnostic{};
    const auto wait = [&]() {
        std::uint64_t now{};
        TEST_EXPECT(ctx, (query_awake_nanoseconds(now).code == EWaitError::none));
        return output.wait((now + 50000000u), diagnostic);
    };
    TEST_EXPECT(ctx, (wait() == EIdleResult::engine_only));
    for (const EFault fault : { EFault::apartment, EFault::enumeration, EFault::absent, EFault::lookup,
        EFault::activate, EFault::format, EFault::rate, EFault::initialise, EFault::capacity, EFault::empty,
        EFault::event, EFault::bind, EFault::service, EFault::acquire, EFault::null_buffer, EFault::release,
        EFault::start, EFault::padding, EFault::excess })
    {
        device.fault = fault;
        run.begin(generator.request());
        const ETestRunStatus expected = (fault == EFault::absent) ? ETestRunStatus::unavailable : ETestRunStatus::failed;
        TEST_EXPECT(ctx, (!run.active() && (run.result() == expected) && device.clean() && output.close()));
    }
    TEST_EXPECT(ctx, ((device.gets == (device.releases + 1u)) && (device.starts == 2u)));
    device.fault = EFault::none;
    run.begin(generator.request());
    TEST_EXPECT(ctx, (run.active() && (device.prime == 3001u) && (run.accepted() == device.prime)));
    if (!run.active()) return;
    const unsigned polls = device.reads;
    std::uint64_t delay{};
    TEST_EXPECT(ctx, (run.remaining_wait(delay) && (delay == 2000000000u) && (device.reads == polls)));
    //  A consumed device wake with no capacity must not advance generation.
    TEST_EXPECT(ctx, (SetEvent(device.event) && (wait() == EIdleResult::resume) &&
        (WaitForSingleObject(device.event, 0u) == WAIT_TIMEOUT)));
    run.check();
    TEST_EXPECT(ctx, ((run.committed() == device.prime) && (device.reads == (polls + 1u))));
    //  Engine wins simultaneous readiness. Only its owner acknowledges it.
    device.padding -= 29u;
    TEST_EXPECT(ctx, (owner.endpoint().signal() && SetEvent(device.event) && (wait() == EIdleResult::resume) &&
        (WaitForSingleObject(owner.borrow().handle, 0u) == WAIT_OBJECT_0) &&
        (WaitForSingleObject(device.event, 0u) == WAIT_OBJECT_0)));
    TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::none));
    run.check();
    TEST_EXPECT(ctx, ((run.accepted() == 3030u) && (output.progress().consumed == 29u)));

    //  One rejected acquisition retains the same samples through busy turns.
    device.padding -= 137u;
    device.fault = EFault::retry;
    run.check();
    const unsigned gets = device.gets;
    run.update(3u);
    clock.awake_ms += 4u;
    run.check();
    TEST_EXPECT(ctx, ((device.gets == gets) && (run.committed() == 3167u) && (run.accepted() == 3030u) &&
        run.remaining_wait(delay) && (delay == 1000000u)));
    device.fault = EFault::none;
    ++clock.awake_ms;
    run.check();
    TEST_EXPECT(ctx, (device.valid && (run.accepted() == 3167u) && (device.gets == (gets + 1u))));
    device.reference.set_harmonics(3u);
    //  Busy turns need no native wake. Variable demand includes a completely
    //  drained queue, with a deficit greater than one generation block.
    device.padding = 0u;
    run.check();
    TEST_EXPECT(ctx, ((device.padding == audio::CAudioRun::k_block) && run.remaining_wait(delay) && !delay &&
        (output.depletions() == 1u)));
    const std::uint64_t end = device.reference.end();
    for (unsigned i = 0u; (i < 1000u) && run.active() && (run.accepted() < end); ++i)
    {
        device.padding -= std::min(device.padding, ((i & 1u) ? 79u : 1091u));
        run.check();
    }
    TEST_EXPECT(ctx, (run.active() && (run.accepted() == end) && (device.submitted == end) && device.valid &&
        (output.depletions() == 1u)));
    device.padding = 1u;
    run.check();
    TEST_EXPECT(ctx, (run.active() && (output.progress().consumed == (end - 1u))));
    device.padding = 0u;
    run.check();
    TEST_EXPECT(ctx, (!run.active() && (run.result() == ETestRunStatus::success) && device.clean()));

    device.rate = 96000u;
    device.capacity = 9600u;
    run.begin(generator.request());
    TEST_EXPECT(ctx, (run.active() && (device.prime == 8192u) && (run.accepted() == 9600u) && !output.depletions()));
    TEST_EXPECT(ctx, (SetEvent(device.event) && (wait() == EIdleResult::resume)));
    run.cancel();
    run.check();
    TEST_EXPECT(ctx, (device.clean() && (run.result() == ETestRunStatus::cancelled) && (wait() == EIdleResult::engine_only)));

    device.capacity = 511u;
    run.begin(generator.request());
    device.padding = 0u;
    device.fault = EFault::retry;
    run.check();
    clock.awake_ms += 5u;
    run.check();
    TEST_EXPECT(ctx, (!run.active() && (run.result() == ETestRunStatus::failed) && device.clean()));
    device.fault = EFault::none;
    run.begin(generator.request());
    clock.awake_ms += 2000u;
    run.check();
    TEST_EXPECT(ctx, (!run.active() && (run.result() == ETestRunStatus::failed) && device.clean()));
    for (const EFault fault : { EFault::stop, EFault::close })
    {
        device.fault = fault;
        run.begin(generator.request());
        run.cancel();
        TEST_EXPECT(ctx, ((run.result() == ETestRunStatus::failed) && device.clean()));
    }

    //  Withhold SYNCHRONIZE to exercise an aggregate wait failure on a live handle.
    HANDLE restricted{};
    TEST_EXPECT(ctx, DuplicateHandle(GetCurrentProcess(), owner.borrow().handle, GetCurrentProcess(),
        &restricted, EVENT_MODIFY_STATE, FALSE, 0u));
    if (!restricted) return;
    device.fault = EFault::none;
    {
        audio::CWasapiOutput other{ { restricted }, device.system() };
        audio::CAudioRun active{ other };
        active.begin(generator.request());
        std::uint64_t now{};
        TEST_EXPECT(ctx, (query_awake_nanoseconds(now).code == EWaitError::none));
        TEST_EXPECT(ctx, (active.active() && (other.wait((now + 250000000u), diagnostic) == EIdleResult::failed) &&
            (diagnostic.operation == EOwnerWaitOperation::wait) && (diagnostic.domain == EOwnerWaitDomain::win32) &&
            (diagnostic.native_error == ERROR_ACCESS_DENIED)));
    }
    TEST_EXPECT(ctx, (CloseHandle(restricted) && device.clean()));
}
#endif

//  A single-owner sink. Demand and actual acceptance vary independently.
//  Keep a recording for comparison after close, with no callback or ring.
struct ScriptedOutput final : audio::IAudioOutput
{
    static constexpr std::uint32_t k_rate = 1601u;
    static constexpr std::uint32_t k_tail = (k_rate * 5u) + ((k_rate + 3u) >> 2u);
    std::array<float, k_tail << 1u> recording{};
    std::uint32_t demand{ 0u }, limit{ 0u }, taken{ 0u }, consumed{ 0u };
    unsigned writes{ 0u }, closes{ 0u };
    bool fail_write{ false }, over_report{ false };

    modules::ETestRunStatus open(std::uint32_t& rate) noexcept override
    {
        rate = k_rate;
        taken = consumed = writes = 0u;
        return modules::ETestRunStatus::success;
    }
    audio::SPcmProgress progress() const noexcept override { return { demand, consumed }; }
    std::int32_t write(const float* const samples, const std::uint32_t frames) noexcept override
    {
        ++writes;
        if (fail_write || !frames || (frames > demand) || (frames > audio::CAudioRun::k_block) ||
            (frames > (k_tail - taken)))
        {
            return -1;
        }
        if (over_report)
        {
            return static_cast<std::int32_t>(frames + 1u);
        }
        const std::uint32_t count = std::min(frames, limit);
        std::copy_n(samples, (count << 1u), (recording.data() + (taken << 1u)));
        taken += count;
        return static_cast<std::int32_t>(count);
    }
    bool start(const std::uint64_t end) noexcept override { return (end == k_tail) || (end == UINT64_MAX); }
    bool close() noexcept override { ++closes; return true; }
    bool refresh() noexcept override { return true; }
};

void delivery_tests(TTestContext& ctx)
{
    using audio::CAudioRun;
    using modules::ETestRunStatus;
    ScriptedOutput output;
    FakeClock clock;
    executive::CAudioGenerator generator;
    CAudioRun run{ output, clock.clock() };
    output.demand = UINT32_MAX;
    output.limit = 257u;
    run.begin(generator.request());
    TEST_EXPECT(ctx, (run.active() && (output.writes == 1u) && (run.committed() == CAudioRun::k_block) &&
        (run.accepted() == 257u)));

    //  A workload change cannot affect any part of the already committed block.
    run.update(7u);
    std::uint64_t wait = 0u;
    clock.awake_ms += 3u;
    run.check();
    TEST_EXPECT(ctx, ((output.writes == 1u) && run.remaining_wait(wait) && (wait == 2000000u)));
    output.limit = 0u;
    clock.awake_ms += 2u;
    run.check();
    TEST_EXPECT(ctx, ((output.writes == 2u) && (run.accepted() == 257u) &&
        (run.committed() == CAudioRun::k_block) && run.remaining_wait(wait) && (wait == 5000000u)));
    output.demand = 0u;
    clock.awake_ms += 5u;
    run.check();
    TEST_EXPECT(ctx, ((output.writes == 2u) && (run.accepted() == 257u) && (run.committed() == CAudioRun::k_block)));

    bool bounded = true;
    for (unsigned turn = 0u; (turn < 100u) && run.active() && (output.taken < output.k_tail); ++turn)
    {
        output.consumed = output.taken;
        output.demand = (turn & 1u) ? 3072u : 131u;
        output.limit = (turn & 2u) ? 503u : 97u;
        const unsigned before = output.writes;
        clock.awake_ms += 5u;
        run.check();
        bounded = bounded && (output.writes == (before + 1u)) && (run.accepted() == output.taken) &&
            (run.committed() >= run.accepted()) && ((run.committed() - run.accepted()) <= CAudioRun::k_block);
    }
    executive::CAudioGenerator reference;
    TEST_EXPECT(ctx, reference.reset(output.k_rate));
    std::array<float, ScriptedOutput::k_tail << 1u> expected{};
    reference.fill(expected.data(), CAudioRun::k_block);
    reference.set_harmonics(7u);
    reference.fill((expected.data() + (CAudioRun::k_block << 1u)), (output.k_tail - CAudioRun::k_block));
    TEST_EXPECT(ctx, (bounded && (output.taken == output.k_tail) && (expected == output.recording) &&
        (expected[CAudioRun::k_block << 1u] != expected[(CAudioRun::k_block << 1u) + 1u])));
    output.consumed = output.k_tail - 1u;
    run.check();
    TEST_EXPECT(ctx, (run.active() && !output.closes));
    ++output.consumed;
    run.check();
    TEST_EXPECT(ctx, (!run.active() && (run.result() == ETestRunStatus::success) && (output.closes == 1u)));

    //  Cancel with a suffix outstanding, then reject writes during prime and retry.
    output.demand = 31u;
    output.limit = 3u;
    run.begin(generator.request());
    TEST_EXPECT(ctx, ((run.committed() == 31u) && (run.accepted() == 3u) &&
        std::equal(output.recording.begin(), (output.recording.begin() + 6u), expected.begin())));
    run.cancel();
    run.check();
    TEST_EXPECT(ctx, ((run.result() == ETestRunStatus::cancelled) && (output.writes == 1u) && (output.closes == 2u)));
    output.fail_write = true;
    run.begin(generator.request());
    TEST_EXPECT(ctx, (!run.active() && (run.result() == ETestRunStatus::failed) && !run.accepted() && (output.closes == 3u)));
    output.fail_write = false;
    run.begin(generator.request());
    output.over_report = true;
    clock.awake_ms += 5u;
    run.check();
    TEST_EXPECT(ctx, (!run.active() && (run.result() == ETestRunStatus::failed) && (run.accepted() == 3u) &&
        (output.closes == 4u)));
    output.over_report = false;
    output.demand = 0u;
    run.begin(generator.request());
    TEST_EXPECT(ctx, (run.active() && !output.writes && !run.committed() && !run.accepted()));
    clock.awake_ms += 2000u;
    run.check();
    TEST_EXPECT(ctx, (!run.active() && (run.result() == ETestRunStatus::failed) && (output.closes == 5u)));
}

//  The device takes 10 ms at a time. Changing a parameter halfway to its
//  next request has the same submission delay at all three queue depths.
//  A separate forced 50 ms service gap exposes the cost of a shallow queue.
void lead_tests(TTestContext& ctx)
{
    constexpr unsigned period = 480u;
    for (const unsigned periods : { 2u, 4u, 8u })
    {
        FakeOutput output;
        FakeClock clock;
        output.rate = 48000u;
        output.capacity = periods * period;
        executive::CAudioGenerator generator;
        audio::CAudioRun run{ output, clock.clock() };
        run.begin(generator.request(executive::EToneDuration::continuous));
        const std::uint64_t changed = run.committed();
        TEST_EXPECT(ctx, ((changed == output.capacity) && (run.accepted() == changed)));
        clock.awake_ms = 5u;
        run.update(16u);
        run.check();
        TEST_EXPECT(ctx, ((run.accepted() == changed) && (run.committed() == changed)));
        clock.awake_ms = 10u;
        output.consume(period);
        run.check();
        TEST_EXPECT(ctx, ((run.accepted() == (changed + period)) &&
            ((changed - output.current.consumed) == ((periods - 1u) * period))));

        clock.awake_ms += 50u;
        output.consume(5u * period);
        const std::uint64_t lead = run.accepted() - output.current.consumed;
        const std::uint64_t missing = (6u * period) - output.current.consumed;
        TEST_EXPECT(ctx, ((lead == ((periods == 8u) ? 1440u : 0u)) &&
            (missing == ((periods == 2u) ? 1440u : ((periods == 4u) ? 480u : 0u)))));
        run.check();
        if (output.current.writable) run.check();
        TEST_EXPECT(ctx, (run.active() && !output.current.writable &&
            (run.accepted() == (output.current.consumed + output.capacity))));
        run.cancel();
    }
}

void refill_tests(TTestContext& ctx)
{
    FakeOutput output;
    FakeClock clock;
    output.rate = 44100u;
    executive::CAudioGenerator generator;
    audio::CAudioRun run{ output, clock.clock() };
    constexpr std::uint32_t block = audio::CAudioRun::k_block;
    std::array<float, block << 1u> expected{};
    executive::CAudioGenerator reference;
    TEST_EXPECT(ctx, reference.reset(output.rate, executive::EToneDuration::continuous));
    tests::TAllocationFailureFixture fixture;
    memory::CMemoryAllocator allocator{ &fixture, &tests::allocate_with_failure, &tests::deallocate_test_memory };
    memory::CMemoryContext memory{ allocator };
    {
        const tests::TMemoryContextScope scope{ &memory };
        fixture.reject_all = true;
        run.begin(generator.request(executive::EToneDuration::continuous));
        for (unsigned i = 0; i < 4u; ++i) reference.fill(expected.data(), block);
        TEST_EXPECT(ctx, (run.active() && (output.last == expected) && (run.accepted() == output.k_capacity)));
        //  Exhaust the whole primed buffer. Recover in bounded passes, with
        //  immediate service until the outstanding device demand is filled.
        output.consume(output.k_capacity);
        for (const std::uint32_t harmonics : { 0u, UINT32_MAX, 3u, 0u })
        {
            run.update(harmonics);
            reference.set_harmonics(std::min(harmonics, 16u));
            reference.fill(expected.data(), block);
            run.check();
            std::uint64_t delay{};
            TEST_EXPECT(ctx, (run.active() && (run.accepted() == reference.position()) &&
                (output.written == block) && (output.last == expected) && run.remaining_wait(delay) &&
                (delay == (output.current.writable ? 0u : 2000000000u))));
        }
        run.cancel();
    }
    TEST_EXPECT(ctx, (!fixture.attempts && memory.is_attribution_empty() && (output.closes == 1u)));
}

struct SAudioCommunication
{
    std::vector<threading::CErasedPodMsg> replies;
    std::vector<modules::SExecutionIntent> intents;
    bool full{ false }, control_full{ false }, control_invalid{ false }, active{ true }, wake_failed{};
    FakeOutput* output{ nullptr };
    unsigned closes_at_quiescence{ 0u };
    connections::SToken token{ 31u };

    static modules::ESubmission MV_STD_ABI_CALL pod(void* const context, const modules::SDestination& destination,
        const threading::CErasedPodMsg& message) noexcept
    {
        SAudioCommunication& self = *static_cast<SAudioCommunication*>(context);
        if ((destination.kind != modules::SDestination::EKind::connection) || (destination.token.value != self.token.value))
        {
            return modules::ESubmission::invalid;
        }
        if (!self.active) return modules::ESubmission::closed;
        if (self.full) return modules::ESubmission::busy;
        self.replies.push_back(message);
        return self.wake_failed ? modules::ESubmission::published_wake_failed : modules::ESubmission::accepted;
    }
    static modules::ESubmission MV_STD_ABI_CALL intent(void* const context, const modules::SExecutionIntent& intent) noexcept
    {
        SAudioCommunication& self = *static_cast<SAudioCommunication*>(context);
        if (self.control_invalid) return modules::ESubmission::invalid;
        if (self.control_full) return modules::ESubmission::busy;
        self.intents.push_back(intent);
        if ((intent.kind == modules::SExecutionIntent::EKind::connection_quiescent) && self.output)
        {
            self.closes_at_quiescence = self.output->closes;
        }
        return modules::ESubmission::accepted;
    }
    static modules::SConnectionQuery MV_STD_ABI_CALL query(void* const context, const modules::SDestination& destination) noexcept
    {
        const SAudioCommunication& self = *static_cast<SAudioCommunication*>(context);
        return { destination.token, system_ids::executive, self.active ? 1u : 0u, self.active ? 0u : 1u };
    }
    static const modules::SCommunicationV1 functions;
};
const modules::SCommunicationV1 SAudioCommunication::functions{
    &SAudioCommunication::pod, nullptr, &SAudioCommunication::intent, &SAudioCommunication::query };

void generator_tests(TTestContext& ctx)
{
    using modules::EAudioOperation;
    using modules::EExecutionEvent;
    using modules::ETestRunStatus;
    constexpr executive::EToneDuration continuous = executive::EToneDuration::continuous;
    executive::CAudioGenerator first, next;
    ScriptedOutput output;
    FakeClock clock;
    SAudioCommunication transport;
    const modules::CCommunication communication{ SAudioCommunication::functions, &transport };
    modules::SExecutionContext context;
    context.communication = &communication;
    audio::CAudioExecution execution{ context, output, clock.clock() };
    modules::SExecutionProgress progress;
    const auto invoke = [&](const EExecutionEvent event, const int slot = 0,
        const modules::SAudioGenerator binding = {}, const bool failed = false)
    {
        const threading::CErasedPodMsg message = threading::make_pod_message(slot, binding);
        modules::SInvocation call;
        call.event = event;
        call.source.kind = connections::SSource::EKind::direct;
        call.source.address = system_ids::executive;
        call.source.connection = transport.token;
        call.notification.connection = transport.token;
        if (event == EExecutionEvent::message) call.message = &message;
        const modules::EExecutionStatus result = execution.handle(call, progress);
        TEST_EXPECT(ctx, (result == (failed ? modules::EExecutionStatus::failed : modules::EExecutionStatus::success)));
    };
    const auto sent = [&](const int slot, const ETestRunStatus status)
    {
        modules::RunTestsResult reply;
        return !transport.replies.empty() && transport.replies.back().copy_payload_to(reply) &&
            (transport.replies.back().query_async_slot() == slot) && (reply.status == status);
    };
    invoke(EExecutionEvent::start);
    output.demand = 2048u;
    output.limit = 17u;
    invoke(EExecutionEvent::message, 1, first.request(continuous));
    TEST_EXPECT(ctx, ((first.position() == 2048u) && (output.taken == 17u)));
    modules::SAudioGenerator replacement = next.request(continuous);
    replacement.operation = EAudioOperation::replace;
    replacement.previous = 99;
    invoke(EExecutionEvent::message, 2, replacement);
    invoke(EExecutionEvent::service_async);
    TEST_EXPECT(ctx, sent(2, ETestRunStatus::invalid_request));
    replacement.previous = 1;
    transport.full = true;
    invoke(EExecutionEvent::message, 3, replacement);
    invoke(EExecutionEvent::service_async);
    TEST_EXPECT(ctx, (!progress.direct_input && (transport.replies.size() == 1u)));
    transport.full = false;
    invoke(EExecutionEvent::service_async);
    TEST_EXPECT(ctx, (progress.direct_input && sent(1, ETestRunStatus::cancelled)));
    //  Retire the old state now, even though only 17 frames reached the sink.
    first = {};
    modules::SAudioGenerator update;
    update.operation = EAudioOperation::update;
    update.parameter = 4u;
    invoke(EExecutionEvent::message, 3, update);
    update.parameter = 16u;
    invoke(EExecutionEvent::message, 1, update);
    clock.awake_ms = 5u;
    output.limit = 2048u;
    invoke(EExecutionEvent::service_async);
    TEST_EXPECT(ctx, ((output.taken == 2048u) && !next.position()));
    invoke(EExecutionEvent::service_async);
    executive::CAudioGenerator reference;
    std::array<float, 8192> expected{};
    TEST_EXPECT(ctx, reference.reset(output.k_rate, continuous));
    reference.fill(expected.data(), 2048u);
    TEST_EXPECT(ctx, reference.reset(output.k_rate, continuous));
    reference.set_harmonics(4u);
    reference.fill((expected.data() + 4096u), 2048u);
    TEST_EXPECT(ctx, (!first.position() && (next.position() == 2048u) &&
        std::equal(expected.begin(), expected.end(), output.recording.begin())));
    invoke(EExecutionEvent::connection_closing);
    invoke(EExecutionEvent::connection_retired);

    transport.token = { 32u };
    modules::SAudioGenerator failure = first.request();
    failure.fill = [](void* const, const std::uint32_t, const std::uint64_t, const std::uint32_t,
        float* const, const std::uint32_t) noexcept { return false; };
    invoke(EExecutionEvent::message, 1, failure);
    invoke(EExecutionEvent::service_async);
    TEST_EXPECT(ctx, (!output.taken && (output.closes == 2u) && sent(1, ETestRunStatus::failed)));
    output.demand = 128u;
    invoke(EExecutionEvent::message, 2, first.request(continuous));
    replacement.previous = 2;
    invoke(EExecutionEvent::message, 3, replacement);
    transport.wake_failed = true;
    invoke(EExecutionEvent::service_async, 0, {}, true);
    TEST_EXPECT(ctx, sent(2, ETestRunStatus::cancelled));
    invoke(EExecutionEvent::stop);
    invoke(EExecutionEvent::connection_closing);
    TEST_EXPECT(ctx, (execution.complete() && (output.closes == 3u) && (transport.replies.size() == 4u)));

    transport = {};
    audio::CAudioExecution duplicate{ context, output, clock.clock() };
    modules::SInvocation call;
    call.event = EExecutionEvent::start;
    TEST_EXPECT(ctx, (duplicate.handle(call, progress) == modules::EExecutionStatus::success));
    call.event = EExecutionEvent::message;
    call.source.kind = connections::SSource::EKind::direct;
    call.source.address = system_ids::executive;
    call.source.connection = transport.token;
    const threading::CErasedPodMsg same = threading::make_pod_message(7, first.request(continuous));
    call.message = &same;
    TEST_EXPECT(ctx, (duplicate.handle(call, progress) == modules::EExecutionStatus::success));
    TEST_EXPECT(ctx, (duplicate.handle(call, progress) == modules::EExecutionStatus::failed));
    call.event = EExecutionEvent::stop;
    call.message = nullptr;
    TEST_EXPECT(ctx, ((duplicate.handle(call, progress) == modules::EExecutionStatus::success) &&
        duplicate.complete() && transport.replies.empty()));
}

void execution_tests(TTestContext& ctx)
{
    FakeOutput output;
    FakeClock clock;
    SAudioCommunication transport;
    transport.output = &output;
    const modules::CCommunication communication{ SAudioCommunication::functions, &transport };
    modules::SExecutionContext context;
    context.communication = &communication;
    audio::CAudioExecution execution{ context, output, clock.clock() };
    audio::CAudioExecution* current = &execution;
    modules::SExecutionProgress progress;
    auto invoke = [&](const modules::EExecutionEvent event, const threading::CErasedPodMsg* const message = nullptr)
    {
        modules::SInvocation invocation;
        invocation.event = event;
        invocation.message = message;
        invocation.source.kind = connections::SSource::EKind::direct;
        invocation.source.address = system_ids::executive;
        invocation.source.connection.value = 31u;
        invocation.notification.connection.value = 31u;
        TEST_EXPECT(ctx, (current->handle(invocation, progress) == modules::EExecutionStatus::success));
    };
    executive::CAudioGenerator accepted, other;
    auto request = [&](const int correlation, const bool invalid = false)
    {
        const bool continuous = (correlation >= 13) && (correlation <= 15);
        modules::SAudioGenerator binding = ((correlation == 11) ? other : accepted).request(
            continuous ? executive::EToneDuration::continuous : executive::EToneDuration::finite);
        if (invalid) ++binding.version;
        const threading::CErasedPodMsg message = threading::make_pod_message(correlation, binding);
        invoke(modules::EExecutionEvent::message, &message);
    };
    auto check_reply = [&](const std::size_t index, const int correlation, const modules::ETestRunStatus status)
    {
        TEST_EXPECT(ctx, (transport.replies.size() > index));
        if (transport.replies.size() <= index) return;
        modules::RunTestsResult result;
        TEST_EXPECT(ctx, (transport.replies[index].copy_payload_to(result) &&
            (transport.replies[index].query_async_slot() == correlation) && (result.status == status)));
    };

    transport.control_full = true;
    invoke(modules::EExecutionEvent::start);
    TEST_EXPECT(ctx, ((progress.ready == 0u) && (progress.work_pending == 0u) && (output.opens == 0u)));
    transport.control_full = false;
    invoke(modules::EExecutionEvent::service_async);
    TEST_EXPECT(ctx, ((progress.ready == 1u) && (transport.intents.size() == 1u) && (output.opens == 0u)));
    request(10);
    TEST_EXPECT(ctx, ((output.starts == 1u) && (progress.next_wake_ns == 2000000000u)));
    //  Repeated input does not renew the existing overall/progress budgets.
    clock.awake_ms = 3u;
    transport.full = true;
    request(11);
    TEST_EXPECT(ctx, (progress.next_wake_ns == 1997000000u));
    invoke(modules::EExecutionEvent::service_async);
    TEST_EXPECT(ctx, ((progress.direct_input == 0u) && (progress.work_pending == 0u) &&
        (progress.next_wake_ns == 1997000000u) && transport.replies.empty()));
    TEST_EXPECT(ctx, ((clock.entries[0].sets == 1u) && (clock.entries[1].sets == 1u)));
    transport.full = false;
    invoke(modules::EExecutionEvent::service_async);
    check_reply(0u, 11, modules::ETestRunStatus::busy);
    TEST_EXPECT(ctx, (progress.direct_input == 1u));
    output.consume(5250u);
    transport.full = true;
    invoke(modules::EExecutionEvent::service_async);
    TEST_EXPECT(ctx, ((output.closes == 1u) && (transport.replies.size() == 1u) &&
        (progress.next_wake_ns == UINT64_MAX) && (progress.work_pending == 0u)));
    transport.full = false;
    invoke(modules::EExecutionEvent::service_async);
    check_reply(1u, 10, modules::ETestRunStatus::success);
    invoke(modules::EExecutionEvent::service_async);
    TEST_EXPECT(ctx, (transport.replies.size() == 2u));
    request(12, true);
    invoke(modules::EExecutionEvent::service_async);
    check_reply(2u, 12, modules::ETestRunStatus::invalid_request);
    //  The fixture selects continuous output privately. Drive the production
    //  execution path past both the tone tail and the finite overall timeout.
    invoke(modules::EExecutionEvent::stop);
    TEST_EXPECT(ctx, execution.complete());
    audio::CAudioExecution sustained{ context, output, clock.clock() };
    current = &sustained;
    clock = {};
    invoke(modules::EExecutionEvent::start);
    output.rate = 48000u;
    request(13);
    TEST_EXPECT(ctx, ((progress.next_wake_ns == 2000000000u) && !output.current.writable &&
        (output.submitted == output.k_capacity)));
    executive::CAudioGenerator reference;
    TEST_EXPECT(ctx, reference.reset(output.rate, executive::EToneDuration::continuous));
    std::array<float, audio::CAudioRun::k_block << 1u> expected{};
    for (unsigned i = 0; i < 4u; ++i) reference.fill(expected.data(), audio::CAudioRun::k_block);
    bool continuous = output.last == expected;
    //  Simulate 15.5 seconds of device demand. Interleave busy service
    //  with no new credit, then service solely on the device's cadence.
    for (unsigned i = 0u; i < 5100u; ++i)
    {
        const std::uint32_t elapsed = (i < 4000u) ? ((i & 1u) ? 3u : 2u) : 5u;
        const std::uint32_t frames = elapsed * 48u;
        clock.awake_ms += elapsed;
        if (i < 4000u)
        {
            invoke(modules::EExecutionEvent::service_async);
            continuous = continuous && (output.submitted == reference.position()) &&
                (progress.next_wake_ns == ((2000u - elapsed) * 1000000u));
        }
        output.consume(frames);
        reference.fill(expected.data(), frames);
        invoke(modules::EExecutionEvent::service_async);
        continuous = continuous && (output.written == frames) && (output.submitted == reference.position()) &&
            std::equal(expected.begin(), (expected.begin() + (frames << 1u)), output.last.begin()) &&
            !output.current.writable && (progress.next_wake_ns == 2000000000u);
    }
    const float peak = *std::max_element(output.last.begin(), (output.last.begin() + (output.written << 1u)));
    TEST_EXPECT(ctx, (continuous && (peak > 0.09f) && (output.current.consumed == 744000u) &&
        (transport.replies.size() == 3u) && (output.closes == 1u)));
    transport.active = false;
    invoke(modules::EExecutionEvent::connection_closing);
    TEST_EXPECT(ctx, ((output.closes == 2u) && (transport.closes_at_quiescence == 2u) &&
        (transport.replies.size() == 3u)));
    transport.active = true;
    request(14);
    clock.awake_ms += 2000u;
    invoke(modules::EExecutionEvent::service_async);
    check_reply(3u, 14, modules::ETestRunStatus::failed);
    TEST_EXPECT(ctx, (output.closes == 3u));
    request(15);
    modules::SInvocation invalid;
    invalid.event = modules::EExecutionEvent::message;
    TEST_EXPECT(ctx, (sustained.handle(invalid, progress) == modules::EExecutionStatus::failed));
    invoke(modules::EExecutionEvent::stop);
    TEST_EXPECT(ctx, (sustained.complete() && (progress.work_complete == 1u) && (output.closes == 4u)));
    FakeOutput rejected_output;
    SAudioCommunication rejected_transport;
    rejected_transport.control_invalid = true;
    const modules::CCommunication rejected_communication{ SAudioCommunication::functions, &rejected_transport };
    context.communication = &rejected_communication;
    audio::CAudioExecution rejected{ context, rejected_output, clock.clock() };
    modules::SInvocation start;
    start.event = modules::EExecutionEvent::start;
    TEST_EXPECT(ctx, ((rejected.handle(start, progress) == modules::EExecutionStatus::failed) && !rejected_output.opens));
    start.event = modules::EExecutionEvent::stop;
    TEST_EXPECT(ctx, ((rejected.handle(start, progress) == modules::EExecutionStatus::success) && progress.work_complete));

#if MV_PLATFORM_WINDOWS
    //  An idle device wake can precede a close control in the very next
    //  invocation. The subsequent service call must leave the device alone.
    COwnerWait owner;
    TEST_EXPECT(ctx, (owner.initialise().code == EWaitError::none));
    if (!owner.borrow().valid()) return;
    tests::SWasapiDevice device;
    audio::CWasapiOutput native{ owner.borrow(), device.system() };
    transport = {};
    context.communication = &communication;
    context.engine_wake = owner.borrow();
    FakeClock native_clock;
    audio::CAudioExecution windows{ context, native, native_clock.clock() };
    current = &windows;
    invoke(modules::EExecutionEvent::start);
    TEST_EXPECT(ctx, (!device.apartments && (progress.next_wake_ns == UINT64_MAX)));
    request(24);
    TEST_EXPECT(ctx, (device.running && (progress.next_wake_ns == 2000000000u)));
    if (!device.running) return;
    const unsigned reads = device.reads;
    SOwnerWaitDiagnostic diagnostic{};
    std::uint64_t now{};
    TEST_EXPECT(ctx, (query_awake_nanoseconds(now).code == EWaitError::none));
    TEST_EXPECT(ctx, (SetEvent(device.event) &&
        (native.wait((now + 50000000u), diagnostic) == modules::EIdleResult::resume)));
    invoke(modules::EExecutionEvent::connection_closing);
    TEST_EXPECT(ctx, (device.clean() && (progress.next_wake_ns == UINT64_MAX)));
    invoke(modules::EExecutionEvent::service_async);
    invoke(modules::EExecutionEvent::stop);
    TEST_EXPECT(ctx, (windows.complete() && device.clean() && (device.reads == reads) && transport.replies.empty()));
#endif
}

void run_tests(TTestContext& ctx)
{
    {
        FakeOutput output;
        FakeClock clock;
        executive::CAudioGenerator generator;
        audio::CAudioRun run{ output, clock.clock() };
        output.opening = modules::ETestRunStatus::busy;
        run.begin(generator.request(executive::EToneDuration::continuous));
        std::uint64_t remaining{};
        clock.awake_ms = 14999u;
        run.check();
        TEST_EXPECT(ctx, (run.active() && !run.committed() && !output.starts && run.remaining_wait(remaining) &&
            (remaining == 1000000u) && (clock.entries[0].sets == 1u)));
        ++clock.awake_ms;
        run.check();
        TEST_EXPECT(ctx, (!run.active() && (run.result() == modules::ETestRunStatus::failed) && (output.closes == 1u)));
        run.begin(generator.request(executive::EToneDuration::continuous));
        run.cancel();
        TEST_EXPECT(ctx, (!run.active() && (run.result() == modules::ETestRunStatus::cancelled) && (output.closes == 2u)));
        run.begin(generator.request(executive::EToneDuration::continuous));
        output.opening = modules::ETestRunStatus::success;
        run.check();
        TEST_EXPECT(ctx, (run.active() && (output.starts == 1u) && run.accepted()));
        run.cancel();
    }
    {
        FakeOutput output;
        FakeClock clock;
        executive::CAudioGenerator generator;
        audio::CAudioRun run{ output, clock.clock() };
        output.expire_during_start = &clock.awake_ms;
        run.begin(generator.request(executive::EToneDuration::continuous));
        TEST_EXPECT(ctx, (!run.active() && (run.result() == modules::ETestRunStatus::failed) &&
            (output.submitted == output.k_capacity) && (output.closes == 1u)));
    }
    {
        FakeOutput output;
        FakeClock clock;
        executive::CAudioGenerator generator;
        audio::CAudioRun run{ output, clock.clock() };
        output.rate = 48000u;
        run.begin(generator.request());
        //  Simulate bursty device demand until only the final silent frame remains.
        constexpr std::uint32_t tail = 252000u;
        for (std::uint32_t cursor = 0u; cursor < (tail - 1u);)
        {
            const std::uint32_t left = (tail - 1u) - cursor;
            const std::uint32_t frames = (left > 1200u) ? 1200u : left;
            output.consume(frames);
            cursor += frames;
            clock.awake_ms += 25u;
            run.check();
        }
        TEST_EXPECT(ctx, (run.active() && !output.closes && (output.submitted == tail) &&
            (output.current.consumed == (tail - 1u))));
        output.consume(41u);
        run.check();
        TEST_EXPECT(ctx, (!run.active() && (run.result() == modules::ETestRunStatus::success) &&
            (output.closes == 1u)));

        //  Fail after priming, then reopen and consume a fresh finite tail.
        output.start_ok = false;
        run.begin(generator.request());
        TEST_EXPECT(ctx, (!run.active() && (run.result() == modules::ETestRunStatus::failed) &&
            (output.submitted == output.k_capacity) && (output.closes == 2u)));
        output.start_ok = true;
        output.rate = 1600u;
        run.begin(generator.request());
        TEST_EXPECT(ctx, (run.active() && !output.current.consumed));
        output.consume(output.k_capacity);
        run.check();
        output.consume(208u);
        run.check();
        TEST_EXPECT(ctx, ((output.current.consumed == 8400u) && !run.active() &&
            (run.result() == modules::ETestRunStatus::success) && (output.closes == 3u)));
    }
    for (const auto failure : { modules::ETestRunStatus::unavailable, modules::ETestRunStatus::failed })
    {
        FakeOutput output; output.opening = failure;
        FakeClock clock;
        executive::CAudioGenerator generator;
        audio::CAudioRun run{ output, clock.clock() };
        run.begin(generator.request());
        TEST_EXPECT(ctx, (!run.active() && (run.result() == failure) && (output.closes == 1u) && (output.starts == 0u)));
    }
    for (unsigned scenario = 0; scenario < 6u; ++scenario)
    {
        FakeOutput output;
        FakeClock clock;
        executive::CAudioGenerator generator;
        audio::CAudioRun run{ output, clock.clock() };
        if (scenario == 0u) output.start_ok = false;
        if (scenario == 1u) clock.fail_set = true;
        run.begin(generator.request());
        if (scenario == 2u)
        {
            clock.fail_query = true;
            run.check();
        }
        if (scenario == 3u)
        {
            clock.awake_ms = 2000u;
            run.check();
        }
        if (scenario == 4u)
        {
            output.lost = true;
            run.check();
        }
        if (scenario == 5u)
        {
            output.consume(5250u);
            output.close_ok = false;
            run.check();
        }
        TEST_EXPECT(ctx, (!run.active() && (run.result() == modules::ETestRunStatus::failed) && (output.closes == 1u)));
    }
    {
        FakeOutput output; FakeClock clock;
        executive::CAudioGenerator generator;
        audio::CAudioRun run{ output, clock.clock() };
        run.begin(generator.request());
        //  A flood of ordinary wakeups never renews either budget.
        for (unsigned i = 0; i < 5000u; ++i) run.check();
        TEST_EXPECT(ctx, ((clock.entries[0].sets == 1u) && (clock.entries[1].sets == 1u) && !clock.entries[2].sets));
        clock.awake_ms = 1999u; output.consume(1u); run.check();
        TEST_EXPECT(ctx, (run.active() && (clock.entries[1].sets == 2u)));
        clock.awake_ms = 3998u; run.check();
        TEST_EXPECT(ctx, run.active());
        clock.awake_ms = 3999u; run.check();
        TEST_EXPECT(ctx, (!run.active() && (run.result() == modules::ETestRunStatus::failed)));
    }
    {
        FakeOutput output; FakeClock clock;
        executive::CAudioGenerator generator;
        audio::CAudioRun run{ output, clock.clock() };
        run.begin(generator.request());
        for (unsigned i = 1u; i <= 15u; ++i)
        {
            clock.awake_ms = i * 1000u;
            output.consume(1u);
            run.check();
        }
        TEST_EXPECT(ctx, (!run.active() && (run.result() == modules::ETestRunStatus::failed) && (clock.entries[0].sets == 1u)));
    }
    {
        FakeOutput output; FakeClock clock;
        executive::CAudioGenerator generator;
        audio::CAudioRun run{ output, clock.clock() };
        run.begin(generator.request()); clock.awake_ms = 2000u; clock.complete_on_query = &output; run.check();
        TEST_EXPECT(ctx, (!run.active() && (run.result() == modules::ETestRunStatus::success)));
        clock.complete_on_query = nullptr;
        run.begin(generator.request()); run.cancel(); run.cancel();
        TEST_EXPECT(ctx, ((run.result() == modules::ETestRunStatus::cancelled) && (output.closes == 2u) && (output.opens == 2u)));
    }
}

}   //  namespace

void exercise_executive_generator(tests::TTestContext& ctx, const modules::SAudioGenerator& generator,
    const void* const context, void (*const close)(const void* const))
{
    std::atomic<unsigned> stage{};
    bool ok{};
    std::thread owner{ [&] {
        FakeOutput output;
        output.capacity = 1024u;
        FakeClock clock;
        audio::CAudioRun run{ output, clock.clock() };
        run.begin(generator);
        //  Pause the fixture between service turns, outside generation.
        stage.store(1u);
        while (stage.load() == 1u) std::this_thread::yield();
        for (unsigned i = 0; run.active() && (i < 6u); ++i)
        {
            output.consume(output.capacity);
            run.check();
        }
        ok = (run.result() == modules::ETestRunStatus::success) && (run.accepted() == 5250u);
    } };
    while (!stage.load()) std::this_thread::yield();
    close(context);
    stage.store(2u);
    owner.join();
    TEST_EXPECT(ctx, ok);
}

int run_audio_tests()
{
    TTestContext ctx;
    signal_tests(ctx);
#if MV_PLATFORM_WINDOWS
    wasapi_tests(ctx);
#elif MV_PLATFORM_LINUX
    pulse_wait_tests(ctx);
#endif
    delivery_tests(ctx);
    lead_tests(ctx);
    audio_response_tests(ctx);
    refill_tests(ctx);
    run_tests(ctx);
    execution_tests(ctx);
    generator_tests(ctx);
    return ctx.report("Audio");
}
