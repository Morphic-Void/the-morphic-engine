
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    Audio_test_suite.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    31 Oct 26
//
//  Hardware-free signal, allocation, budget and real service-thread exercises.

#include "framework/system/system_ids.hpp"
#include "framework/communications/module_tests.hpp"
#include "framework/module/module_messages.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <thread>
#include <vector>
#include "audio/runtime/audio_execution.hpp"
#include "containers/TInstance.hpp"
#include "platform/threading/thread_lifetime.hpp"
#include "audio/runtime/miniaudio_adapter.hpp"
#include "audio/runtime/vendor_allocator.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "tests/support/test_allocator.hpp"
#include "tests/support/test_context.hpp"
#include "tests/support/test_scopes.hpp"
#include "tests/test_suites/Audio_test_suite.hpp"


namespace audio
{
struct SMiniaudioTestAccess
{
    static modules::ETestRunStatus open(CMiniaudioOutput& output, SContextProbe& probe) noexcept
    {
        return output.open(&probe);
    }
};
}

namespace
{
using tests::TTestContext;
using namespace platform::threading;

void signal_tests(TTestContext& ctx)
{
    for (const std::uint32_t rate : { 44100u, 48000u, 96000u })
    {
        audio::CToneTest whole, split;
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
    audio::CToneTest invalid;
    TEST_EXPECT(ctx, (!invalid.reset(0u) && !invalid.reset(~0u)));
}

void stream_tests(TTestContext& ctx)
{
    using audio::CToneStream;
    CToneStream stream;
    audio::CToneTest reference;
    constexpr std::uint32_t rate = 44101u;
    TEST_EXPECT(ctx, (stream.reset(rate) && reference.reset(rate)));
    const std::uint32_t tail = (rate * 5u) + ((rate + 3u) >> 2u);
    std::vector<float> expected(tail << 1u);
    reference.fill(expected.data(), tail);
    std::vector<float> output(((CToneStream::k_capacity + 37u) << 1u), 1.0f);
    stream.produce(UINT32_MAX);
    stream.produce(1u);
    TEST_EXPECT(ctx, ((stream.published() == CToneStream::k_capacity) && !stream.consumed()));
    stream.consume(output.data(), (CToneStream::k_capacity + 37u));
    TEST_EXPECT(ctx, ((stream.missing() == 37u) && (stream.consumed() == CToneStream::k_capacity)));
    //  Both producer and consumer cross the physical wrap at different offsets.
    //  Missing output never skips content, including the final 250 ms of silence.
    bool correct = true;
    const auto verify = [&](const std::uint32_t offset, const std::uint32_t count, const std::uint32_t requested)
    {
        correct = correct && (std::memcmp(output.data(), (expected.data() + (offset << 1u)),
            ((count << 1u) * sizeof(float))) == 0);
        for (std::uint32_t i = count << 1u; i < (requested << 1u); ++i)
        {
            correct = correct && (output[i] == 0.0f);
        }
    };
    verify(0u, CToneStream::k_capacity, (CToneStream::k_capacity + 37u));
    std::uint32_t cursor = CToneStream::k_capacity;
    for (std::uint32_t turn = 0u; cursor < (tail - 1u); ++turn)
    {
        stream.produce((turn & 1u) ? 917u : 1023u);
        const std::uint32_t requested = (turn & 1u) ? 431u : 877u;
        const std::uint32_t left = (tail - 1u) - cursor;
        const std::uint32_t count = (requested < left) ? requested : left;
        stream.consume(output.data(), count);
        verify(cursor, count, count);
        cursor += count;
    }
    TEST_EXPECT(ctx, (correct && (stream.published() == tail) && !stream.complete() && !stream.deficit()));
    std::fill(output.begin(), output.end(), 1.0f);
    stream.consume(output.data(), 13u);
    verify(cursor, 1u, 13u);
    stream.consume(output.data(), 19u);
    verify(tail, 0u, 19u);
    TEST_EXPECT(ctx, (correct && stream.complete() && (stream.consumed() == tail) && (stream.missing() == 37u)));
    TEST_EXPECT(ctx, (stream.reset(rate) && !stream.consumed() && !stream.published() && !stream.missing()));
}

void concurrent_stream_test(TTestContext& ctx)
{
    audio::CToneStream stream;
    audio::CToneTest reference;
    constexpr std::uint32_t rate = 48000u;
    TEST_EXPECT(ctx, (stream.reset(rate) && reference.reset(rate)));
    stream.produce(audio::CToneStream::k_capacity);
    bool matches = true;
    threading::CWaitDeadline deadline;
    TEST_EXPECT(ctx, (deadline.set_after_milliseconds(10000u).code == EWaitError::none));
    const auto running = [&] {
        std::uint64_t ns = 0u;
        return !stream.complete() && (deadline.remaining_nanoseconds(ns).code == EWaitError::none) && (ns != 0u);
    };
    std::thread device([&] {
        std::array<float, 762u> samples{}, expected{};
        std::uint64_t missing = 0u;
        while (running())
        {
            const std::uint64_t before = stream.consumed();
            stream.consume(samples.data(), 381u);
            const std::uint32_t copied = static_cast<std::uint32_t>(stream.consumed() - before);
            expected.fill(0.0f);
            reference.fill(expected.data(), copied);
            matches = matches && (samples == expected);
            if (!stream.complete()) missing += 381u - copied;
            if (!copied) std::this_thread::yield();
        }
        matches = matches && (missing == stream.missing());
    });
    while (running())
    {
        if (stream.deficit()) stream.produce(509u);
        else std::this_thread::yield();
    }
    device.join();
    TEST_EXPECT(ctx, (matches && stream.complete() && (reference.position() == reference.end())));
}

void allocator_tests(TTestContext& ctx)
{
    tests::TAllocatorFixture fixture;
    memory::CMemoryAllocator allocator{ &fixture, &tests::allocate_test_memory, &tests::deallocate_test_memory };
    memory::CMemoryContext memory{ allocator };
    TEST_EXPECT(ctx, (audio::vendor_allocate(0u, memory) == nullptr));
    TEST_EXPECT(ctx, (audio::vendor_allocate(memory::k_byte_size_ceiling, memory) == nullptr));
    TEST_EXPECT(ctx, (audio::vendor_allocate(std::numeric_limits<std::size_t>::max(), memory) == nullptr));
    void* block = audio::vendor_reallocate(nullptr, 37u, memory);
    TEST_EXPECT(ctx, (block != nullptr));
    if (!block) return;
    TEST_EXPECT(ctx, ((reinterpret_cast<std::uintptr_t>(block) & (alignof(std::max_align_t) - 1u)) == 0u));
    std::memset(block, 0x5a, 37u);
    fixture.reject_allocation = true;
    TEST_EXPECT(ctx, (audio::vendor_reallocate(block, 100u, memory) == nullptr));
    TEST_EXPECT(ctx, ((static_cast<unsigned char*>(block)[36] == 0x5a) && (memory.get_live_allocation_count() == 1u)));
    fixture.reject_allocation = false;
    block = audio::vendor_reallocate(block, 100u, memory);
    TEST_EXPECT(ctx, ((block != nullptr) && (static_cast<unsigned char*>(block)[36] == 0x5a)));
    block = audio::vendor_reallocate(block, 11u, memory);
    TEST_EXPECT(ctx, ((block != nullptr) && (static_cast<unsigned char*>(block)[10] == 0x5a)));
    //  Free/reallocate on a vendor-like thread with no engine TLS installation.
    std::thread vendor([&] {
        block = audio::vendor_reallocate(block, 64u, memory);
        audio::vendor_free(block, memory);
    });
    vendor.join();
    TEST_EXPECT(ctx, memory.is_attribution_empty());
    block = audio::vendor_allocate(13u, memory);
    TEST_EXPECT(ctx, (audio::vendor_reallocate(block, 0u, memory) == nullptr));
    audio::vendor_free(nullptr, memory);
    TEST_EXPECT(ctx, memory.is_attribution_empty());
}

void output_ownership_tests(TTestContext& ctx)
{
    using audio::SMiniaudioTestAccess;
    using modules::ETestRunStatus;
    tests::TAllocationFailureFixture fixture;
    memory::CMemoryAllocator allocator{ &fixture, &tests::allocate_with_failure, &tests::deallocate_test_memory };
    memory::CMemoryContext memory{ allocator };
    audio::CMiniaudioOutput output{ memory };
    TEST_EXPECT(ctx, (memory.is_attribution_empty() && output.close()));

    for (const unsigned failure : { 1u, 2u })
    {
        audio::SContextProbe probe;
        probe.fail_mutex = failure;
        TEST_EXPECT(ctx, (SMiniaudioTestAccess::open(output, probe) == ETestRunStatus::failed));
        TEST_EXPECT(ctx, (output.close() && output.close() && memory.is_attribution_empty()));
        TEST_EXPECT(ctx, ((probe.mutex_attempts == failure) && (probe.mutex_acquisitions == (failure - 1u)) &&
            (probe.mutex_releases == probe.mutex_acquisitions) && (probe.api_attempts == 1u) &&
            (probe.api_releases == 1u) && (probe.backend_acquisitions == 1u) && (probe.backend_releases == 1u)));
    }
    {
        audio::SContextProbe probe;
        probe.reject_device = true;
        TEST_EXPECT(ctx, (SMiniaudioTestAccess::open(output, probe) == ETestRunStatus::unavailable));
        TEST_EXPECT(ctx, (output.close() && memory.is_attribution_empty() &&
            (probe.device_attempts == 1u) && !probe.device_releases && (probe.rejected_stop_releases == 1u) &&
            (probe.backend_releases == 1u)));
    }

    //  State, backend block, enumeration, converter, intermediary buffer and
    //  finally the synchronous backend's thread proxy. No thread need start.
    for (std::size_t failure = 0u; failure < 6u; ++failure)
    {
        fixture = {};
        fixture.fail_on = failure;
        audio::SContextProbe probe;
        probe.require_worker = true;
        TEST_EXPECT(ctx, (SMiniaudioTestAccess::open(output, probe) == ETestRunStatus::failed));
        TEST_EXPECT(ctx, (fixture.failed && (fixture.attempts == (failure + 1u))));
        const bool closed = output.close();
        TEST_EXPECT(ctx, ((closed == (failure == 0u)) && output.close()));
        TEST_EXPECT(ctx, ((probe.backend_releases == probe.backend_acquisitions) &&
            (probe.mutex_releases == probe.mutex_acquisitions) && (probe.api_releases == probe.api_attempts)));
        TEST_EXPECT(ctx, (probe.device_attempts == ((failure >= 3u) ? 1u : 0u)));
        TEST_EXPECT(ctx, (probe.device_releases == probe.device_attempts));
        TEST_EXPECT(ctx, memory.is_attribution_empty());
    }

    for (unsigned pass = 0u; pass < 2u; ++pass)
    {
        fixture = {};
        audio::SContextProbe probe;
        const ETestRunStatus opened = SMiniaudioTestAccess::open(output, probe);
        TEST_EXPECT(ctx, (opened == ETestRunStatus::success));
        if (opened == ETestRunStatus::success)
        {
            TEST_EXPECT(ctx, ((memory.get_live_allocation_count() == 5u) && (fixture.attempts == 5u)));
            audio::CToneStream& stream = output.stream();
            TEST_EXPECT(ctx, (!stream.published() && !stream.consumed()));
            fixture.reject_all = true;
            stream.produce(17u);
            TEST_EXPECT(ctx, (SMiniaudioTestAccess::open(output, probe) == ETestRunStatus::failed));
            TEST_EXPECT(ctx, ((&output.stream() == &stream) && output.start() && (stream.consumed() == 1u)));
        }
        TEST_EXPECT(ctx, (output.close() && output.close() && memory.is_attribution_empty()));
        TEST_EXPECT(ctx, (!fixture.failed && probe.stopped_silently && (probe.device_releases == 1u) &&
            (probe.backend_releases == 1u) && (probe.mutex_releases == 2u) && (probe.api_releases == 1u)));
    }

    audio::SContextProbe probe;
    fixture = {};
    {
        audio::CMiniaudioOutput scoped{ memory };
        TEST_EXPECT(ctx, (SMiniaudioTestAccess::open(scoped, probe) == ETestRunStatus::success));
    }
    TEST_EXPECT(ctx, (memory.is_attribution_empty() && (probe.device_releases == 1u) && (probe.backend_releases == 1u)));
}

struct FakeOutput : audio::IAudioOutput
{
    audio::CToneStream pcm;
    //  The default short fixture fits the entire finite exercise in the prime.
    std::uint32_t rate{ 1000u }, startup_frames{ 0u };
    std::uint64_t* expire_during_start{ nullptr };
    audio::EToneDuration duration{ audio::EToneDuration::finite };
    modules::ETestRunStatus opening{ modules::ETestRunStatus::success };
    bool start_ok{ true }, close_ok{ true }, lost{ false };
    std::atomic<unsigned> opens{ 0u }, starts{ 0u }, closes{ 0u };
    modules::ETestRunStatus open() noexcept override
    {
        ++opens;
        lost = false;
        if (!pcm.reset(rate, duration))
        {
            return modules::ETestRunStatus::failed;
        }
        return opening;
    }
    audio::CToneStream& stream() noexcept override { return pcm; }
    void consume(const std::uint32_t frames) noexcept
    {
        std::vector<float> buffer(static_cast<std::size_t>(frames) << 1u);
        pcm.consume(buffer.data(), frames);
    }
    bool start() noexcept override
    {
        ++starts;
        if (startup_frames) consume(startup_frames);
        if (expire_during_start) *expire_during_start += 15000u;
        return start_ok;
    }
    bool close() noexcept override
    {
        ++closes;
        return close_ok;
    }
    bool interrupted() const noexcept override { return lost; }
};

struct FakeClock
{
    struct Entry { const threading::CWaitDeadline* key{}; std::uint64_t end{}; unsigned sets{}; };
    std::array<Entry, 3> entries{};
    std::uint64_t awake_ms{ 0u };
    bool fail_set{ false }, fail_query{ false };
    FakeOutput* complete_on_query{ nullptr };
    audio::SRunClock clock() noexcept
    {
        return { this,
            [](void* const data, threading::CWaitDeadline& deadline, const std::uint64_t ms) noexcept -> WaitError {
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
            [](void* const data, const threading::CWaitDeadline& deadline, std::uint64_t& ns) noexcept -> WaitError {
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

struct SAudioCommunication
{
    std::vector<threading::CErasedPodMsg> replies;
    std::vector<modules::SExecutionIntent> intents;
    bool full{ false }, control_full{ false }, control_invalid{ false }, active{ true };
    FakeOutput* output{ nullptr };
    unsigned closes_at_quiescence{ 0u };

    static modules::ESubmission MV_STD_ABI_CALL pod(void* const context, const modules::SDestination& destination,
        const threading::CErasedPodMsg& message) noexcept
    {
        SAudioCommunication& self = *static_cast<SAudioCommunication*>(context);
        if ((destination.kind != modules::SDestination::EKind::connection) || (destination.token.value != 31u))
        {
            return modules::ESubmission::invalid;
        }
        if (!self.active) return modules::ESubmission::closed;
        if (self.full) return modules::ESubmission::busy;
        self.replies.push_back(message);
        return modules::ESubmission::accepted;
    }
    static modules::ESubmission MV_STD_ABI_CALL intent(void* const context, const modules::SExecutionIntent& intent) noexcept
    {
        SAudioCommunication& self = *static_cast<SAudioCommunication*>(context);
        if (self.control_invalid) return modules::ESubmission::invalid;
        if (self.control_full) return modules::ESubmission::busy;
        self.intents.push_back(intent);
        if ((intent.kind == modules::SExecutionIntent::EKind::connection_quiescent) && self.output)
        {
            self.closes_at_quiescence = self.output->closes.load();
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
        TEST_EXPECT(ctx, (execution.handle(invocation, progress) == modules::EExecutionStatus::success));
    };
    auto request = [&](const int correlation, const module_ids::id_type module = module_ids::audio)
    {
        const threading::CErasedPodMsg message = threading::make_pod_message(correlation, modules::RunTestsRequest{ module });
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
    TEST_EXPECT(ctx, ((output.starts == 1u) && (progress.next_wake_ns == 5000000u)));
    //  Repeated input does not renew the existing overall/progress budgets.
    clock.awake_ms = 3u;
    transport.full = true;
    request(11);
    TEST_EXPECT(ctx, (progress.next_wake_ns == 2000000u));
    invoke(modules::EExecutionEvent::service_async);
    TEST_EXPECT(ctx, ((progress.direct_input == 0u) && (progress.work_pending == 0u) &&
        (progress.next_wake_ns == 2000000u) && transport.replies.empty()));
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
    request(12, module_ids::rendering);
    invoke(modules::EExecutionEvent::service_async);
    check_reply(2u, 12, modules::ETestRunStatus::invalid_request);
    //  The fixture selects continuous output privately. Drive the production
    //  execution path past both the tone tail and the finite overall timeout.
    output.duration = audio::EToneDuration::continuous;
    output.rate = 48000u;
    output.startup_frames = audio::CToneStream::k_capacity;
    request(13);
    TEST_EXPECT(ctx, ((progress.next_wake_ns == 0u) && !output.pcm.missing() &&
        (output.pcm.consumed() == output.startup_frames) &&
        (output.pcm.published() == (output.startup_frames + audio::CToneStream::k_block))));
    invoke(modules::EExecutionEvent::service_async);
    TEST_EXPECT(ctx, ((progress.next_wake_ns == 5000000u) && !output.pcm.deficit()));
    audio::CToneTest reference;
    TEST_EXPECT(ctx, reference.reset(output.rate, output.duration));
    std::vector<float> prime(output.startup_frames << 1u);
    reference.fill(prime.data(), output.startup_frames);
    std::array<float, 480u> expected{}, actual{};
    bool continuous = true;
    for (unsigned i = 0u; i < 4000u; ++i)
    {
        //  Alternate busy servicing before the deadline with a timed wake.
        const bool busy = (i & 1u) == 0u;
        const std::uint32_t frames = busy ? 96u : 144u;
        clock.awake_ms += busy ? 2u : 3u;
        reference.fill(expected.data(), frames);
        output.pcm.consume(actual.data(), frames);
        invoke(modules::EExecutionEvent::service_async);
        continuous = continuous && (expected == actual) && !output.pcm.deficit() &&
            (progress.next_wake_ns == (busy ? 3000000u : 5000000u)) && (output.closes == 1u);
    }
    TEST_EXPECT(ctx, (continuous && !output.pcm.missing() && (output.pcm.consumed() == reference.position()) &&
        (transport.replies.size() == 3u)));
    //  Cross 15 seconds with a further 5.5 seconds of deadline-only refills.
    for (unsigned i = 0u; i < 1100u; ++i)
    {
        clock.awake_ms += 5u;
        reference.fill(expected.data(), 240u);
        output.pcm.consume(actual.data(), 240u);
        invoke(modules::EExecutionEvent::service_async);
        continuous = continuous && (expected == actual) && (progress.next_wake_ns == 5000000u);
    }
    const float peak = *std::max_element(actual.begin(), actual.end());
    TEST_EXPECT(ctx, (continuous && (peak > 0.09f) && !output.pcm.missing() &&
        (output.pcm.consumed() == reference.position()) && (transport.replies.size() == 3u) && (output.closes == 1u)));
    transport.active = false;
    invoke(modules::EExecutionEvent::connection_closing);
    TEST_EXPECT(ctx, ((output.closes == 2u) && (transport.closes_at_quiescence == 2u) &&
        (transport.replies.size() == 3u)));
    transport.active = true;
    output.startup_frames = 0u;
    request(14);
    clock.awake_ms += 2000u;
    invoke(modules::EExecutionEvent::service_async);
    check_reply(3u, 14, modules::ETestRunStatus::failed);
    TEST_EXPECT(ctx, (output.closes == 3u));
    output.duration = audio::EToneDuration::finite;
    request(15);
    modules::SInvocation invalid;
    invalid.event = modules::EExecutionEvent::message;
    TEST_EXPECT(ctx, (execution.handle(invalid, progress) == modules::EExecutionStatus::failed));
    invoke(modules::EExecutionEvent::stop);
    TEST_EXPECT(ctx, (execution.complete() && (progress.work_complete == 1u) && (output.closes == 4u)));
    FakeOutput rejected_output;
    SAudioCommunication rejected_transport;
    rejected_transport.control_invalid = true;
    const modules::CCommunication rejected_communication{ SAudioCommunication::functions, &rejected_transport };
    context.communication = &rejected_communication;
    audio::CAudioExecution rejected{ context, rejected_output, clock.clock() };
    modules::SInvocation start;
    start.event = modules::EExecutionEvent::start;
    TEST_EXPECT(ctx, ((rejected.handle(start, progress) == modules::EExecutionStatus::failed) && !rejected_output.opens.load()));
    start.event = modules::EExecutionEvent::stop;
    TEST_EXPECT(ctx, ((rejected.handle(start, progress) == modules::EExecutionStatus::success) && progress.work_complete));
}

void run_tests(TTestContext& ctx)
{
    {
        FakeOutput output;
        FakeClock clock;
        audio::CAudioRun run{ output, clock.clock() };
        output.duration = audio::EToneDuration::continuous;
        output.expire_during_start = &clock.awake_ms;
        output.startup_frames = 512u;
        run.begin();
        TEST_EXPECT(ctx, (!run.active() && (run.result() == modules::ETestRunStatus::failed) &&
            (output.pcm.consumed() == 512u) && (output.closes == 1u)));
    }
    {
        FakeOutput output;
        FakeClock clock;
        audio::CAudioRun run{ output, clock.clock() };
        output.rate = 48000u;
        run.begin();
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
        TEST_EXPECT(ctx, (run.active() && !output.closes && (output.pcm.published() == tail) &&
            (output.pcm.consumed() == (tail - 1u))));
        output.consume(41u);
        run.check();
        TEST_EXPECT(ctx, (!run.active() && (run.result() == modules::ETestRunStatus::success) &&
            !output.pcm.missing() && (output.closes == 1u)));

        //  Even a failed start can have consumed PCM. A later run starts fresh.
        output.startup_frames = audio::CToneStream::k_capacity + 47u;
        output.start_ok = false;
        run.begin();
        TEST_EXPECT(ctx, (!run.active() && (run.result() == modules::ETestRunStatus::failed) &&
            (output.pcm.missing() == 47u) && (output.closes == 2u)));
        output.start_ok = true;
        output.rate = 1600u;
        run.begin();
        TEST_EXPECT(ctx, (run.active() && (output.pcm.missing() == 47u)));
        output.consume(208u);
        run.check();
        TEST_EXPECT(ctx, (output.pcm.complete() && !run.active() &&
            (run.result() == modules::ETestRunStatus::failed) && (output.closes == 3u)));
    }
    for (const auto failure : { modules::ETestRunStatus::unavailable, modules::ETestRunStatus::failed })
    {
        FakeOutput output; output.opening = failure;
        FakeClock clock;
        audio::CAudioRun run{ output, clock.clock() };
        run.begin();
        TEST_EXPECT(ctx, (!run.active() && (run.result() == failure) && (output.closes == 1u) && (output.starts == 0u)));
    }
    for (unsigned scenario = 0; scenario < 10u; ++scenario)
    {
        FakeOutput output;
        FakeClock clock;
        audio::CAudioRun run{ output, clock.clock() };
        if (scenario == 0u) output.start_ok = false;
        if (scenario == 1u) clock.fail_set = true;
        run.begin();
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
        if (scenario == 6u)
        {
            run.wait_failed({ EWaitStatus::native_failure, 0u, 73u });
        }
        if (scenario == 7u)
        {
            run.wait_failed({ EWaitStatus::control_released, (~0u), 0u });
        }
        if (scenario == 8u)
        {
            run.wait_failed({ EWaitStatus::unsupported, 0u, 0u });
        }
        if (scenario == 9u)
        {
            run.wait_failed({ EWaitStatus::invalid_argument, 0u, 0u });
        }
        TEST_EXPECT(ctx, (!run.active() && (run.result() == modules::ETestRunStatus::failed) && (output.closes == 1u)));
    }
    {
        FakeOutput output; FakeClock clock;
        audio::CAudioRun run{ output, clock.clock() };
        run.begin();
        //  A flood of ordinary wakeups never renews either budget.
        for (unsigned i = 0; i < 5000u; ++i) run.check();
        TEST_EXPECT(ctx, ((clock.entries[0].sets == 1u) && (clock.entries[1].sets == 1u) && (clock.entries[2].sets == 1u)));
        clock.awake_ms = 1999u; output.consume(1u); run.check();
        TEST_EXPECT(ctx, (run.active() && (clock.entries[1].sets == 2u)));
        clock.awake_ms = 3998u; run.check();
        TEST_EXPECT(ctx, run.active());
        clock.awake_ms = 3999u; run.check();
        TEST_EXPECT(ctx, (!run.active() && (run.result() == modules::ETestRunStatus::failed)));
    }
    {
        FakeOutput output; FakeClock clock;
        audio::CAudioRun run{ output, clock.clock() };
        run.begin();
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
        audio::CAudioRun run{ output, clock.clock() };
        run.begin(); clock.awake_ms = 2000u; clock.complete_on_query = &output; run.check();
        TEST_EXPECT(ctx, (!run.active() && (run.result() == modules::ETestRunStatus::success)));
        clock.complete_on_query = nullptr;
        run.begin(); run.cancel(); run.cancel();
        TEST_EXPECT(ctx, ((run.result() == modules::ETestRunStatus::cancelled) && (output.closes == 2u) && (output.opens == 2u)));
    }
}

}   //  namespace

int run_audio_tests()
{
    TTestContext ctx;
    signal_tests(ctx);
    stream_tests(ctx);
    concurrent_stream_test(ctx);
    allocator_tests(ctx);
    output_ownership_tests(ctx);
    run_tests(ctx);
    execution_tests(ctx);
    return ctx.report("Audio");
}
