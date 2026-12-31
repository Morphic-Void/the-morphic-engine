
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    Pulse_test_cases.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    30 Dec 26
//
//  Non-threaded Pulse wait regressions and opt-in private server checks.

#include "executive/runtime/audio_generator.hpp"
#include "tests/test_suites/Audio_test_suite.hpp"

#if MV_PLATFORM_LINUX
#include "audio/runtime/audio_execution.hpp"
#include "audio/runtime/pulse_output.hpp"
#include "platform/threading/awake_clock.hpp"
#include "tests/support/test_context.hpp"
#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <poll.h>
#include <string>
#include <unistd.h>

namespace audio
{
struct SPulseTestAccess
{
    using Phase = CPulseOutput::EPhase;

    static pa_mainloop_api* loop(CPulseOutput& output) noexcept
    {
        return output.make_loop() ? pa_mainloop_get_api(output.m_session.loop) : nullptr;
    }

    static bool busy(CPulseOutput& output) noexcept { return output.step(0u); }
    static std::uint64_t underflows(const CPulseOutput& output) noexcept { return output.m_session.underflows; }
    static const pa_buffer_attr* buffer(const CPulseOutput& output) noexcept
    {
        return pa_stream_get_buffer_attr(output.m_session.stream);
    }
    static Phase phase(const CPulseOutput& output) noexcept { return output.m_session.phase; }
    static bool creating(const CPulseOutput& output) noexcept
    {
        return output.m_session.stream && (pa_stream_get_state(output.m_session.stream) == PA_STREAM_CREATING);
    }
    static bool closed(const CPulseOutput& output) noexcept
    {
        const auto& s = output.m_session;
        return !s.loop && !s.context && !s.stream && !s.operation && !s.wake;
    }
};
}

namespace
{
using namespace platform::threading;
using audio::CPulseOutput;
using Access = audio::SPulseTestAccess;
using modules::EIdleResult;
using modules::ETestRunStatus;
using tests::TTestContext;

std::uint64_t limit()
{
    std::uint64_t now{};
    if (query_awake_nanoseconds(now).code != EWaitError::none)
    {
        return 0u;
    }
    return now + 250000000u;
}

//  Stop at observable boundaries in the production operation. Use busy
//  service during initial connection, then alternate service and idle waits.
bool advance(audio::CAudioRun& run, CPulseOutput& output, const Access::Phase target)
{
    for (unsigned i = 0; run.active() && (i < 100000u); ++i)
    {
        if (Access::phase(output) == target) return true;
        std::uint64_t delay{}, now{};
        if (!run.remaining_wait(delay) || (query_awake_nanoseconds(now).code != EWaitError::none))
        {
            return false;
        }
        if (delay && (i >= 8u))
        {
            SOwnerWaitDiagnostic diagnostic{};
            const auto due = now + std::min<std::uint64_t>(delay, 250000000u);
            if (output.wait(due, diagnostic) != EIdleResult::resume)
            {
                return false;
            }
        }
        run.check();
    }
    return !run.active() && (target == Access::Phase::drained);
}

//  Pace busy service calls without entering Audio's idle hook. Require
//  both server consumption and new credit beyond the starting snapshot.
bool busy_playback(audio::CAudioRun& run, const CPulseOutput& output)
{
    const audio::SPcmProgress initial = output.progress();
    const std::uint64_t credit = run.accepted() + initial.writable;
    for (unsigned i = 0; run.active() && (i < 750u); ++i)
    {
        if ((run.accepted() > credit) && (output.progress().consumed > initial.consumed))
        {
            return true;
        }
        (void)poll(nullptr, 0u, 2);
        run.check();
    }
    return false;
}
}

std::uint64_t pulse_underflows(const audio::CPulseOutput& output)
{
    return Access::underflows(output);
}

void pulse_buffer(const audio::CPulseOutput& output, unsigned& target, unsigned& request)
{
    if (const pa_buffer_attr* const attr = Access::buffer(output))
    {
        target = attr->tlength >> 3u;
        request = attr->minreq >> 3u;
    }
}

void pulse_wait_tests(TTestContext& ctx)
{
    const modules::SExecutionV1 descriptor = audio::audio_execution();
    TEST_EXPECT(ctx, (descriptor.is_valid() && descriptor.wait && !descriptor.flags));
    COwnerWait owner;
    TEST_EXPECT(ctx, (owner.initialise().code == EWaitError::none));
    if (!owner.borrow().valid()) return;
    CPulseOutput output{ owner.borrow() };
    SOwnerWaitDiagnostic diagnostic{};
    TEST_EXPECT(ctx, (output.wait(limit(), diagnostic) == EIdleResult::engine_only));
    pa_mainloop_api* const api = Access::loop(output);
    TEST_EXPECT(ctx, api);
    if (!api) return;
    unsigned calls{};
    pa_defer_event* const deferred = api->defer_new(api,
        [](pa_mainloop_api* const, pa_defer_event* const, void* const state) {
            ++*static_cast<unsigned*>(state);
        }, &calls);
    TEST_EXPECT(ctx, deferred);
    if (!deferred) return;
    TEST_EXPECT(ctx, owner.endpoint().signal());
    for (unsigned i = 0; i < 8u; ++i)
    {
        TEST_EXPECT(ctx, ((output.wait(limit(), diagnostic) == EIdleResult::resume) && (calls == (i + 1u))));
    }
    api->defer_free(deferred);
    TEST_EXPECT(ctx, (Access::busy(output) && (output.wait(limit(), diagnostic) == EIdleResult::resume)));
    pollfd engine{ owner.borrow().descriptor, POLLIN, 0 };
    TEST_EXPECT(ctx, ((poll(&engine, 1u, 0) == 1) && (engine.revents == POLLIN)));
    TEST_EXPECT(ctx, ((owner.begin_cycle().code == EWaitError::none) && (poll(&engine, 1u, 0) == 0)));
    TEST_EXPECT(ctx, (output.wait(1u, diagnostic) == EIdleResult::resume));
    TEST_EXPECT(ctx, (output.close() && Access::closed(output)));

    //  A readable pipe with a closed writer yields both bits. Capture them
    //  before libpulse's event translation, including on a busy service turn.
    for (const bool busy : { false, true })
    {
        int ends[2]{};
        const int result = pipe(ends);
        TEST_EXPECT(ctx, (result == 0));
        if (result != 0) return;
        CPulseOutput broken{ { ends[0] } };
        TEST_EXPECT(ctx, Access::loop(broken));
        TEST_EXPECT(ctx, (write(ends[1], "x", 1u) == 1));
        TEST_EXPECT(ctx, (close(ends[1]) == 0));
        const std::uint64_t due = limit();
        errno = EINTR;
        if (busy)
        {
            TEST_EXPECT(ctx, !Access::busy(broken));
            TEST_EXPECT(ctx, broken.close());
        }
        TEST_EXPECT(ctx, ((broken.wait(due, diagnostic) == EIdleResult::failed) &&
            (diagnostic.domain == EOwnerWaitDomain::poll_events) &&
            (diagnostic.operation == EOwnerWaitOperation::poll_wake) &&
            (diagnostic.native_error == (POLLIN | POLLHUP))));
        TEST_EXPECT(ctx, broken.close());
        TEST_EXPECT(ctx, (close(ends[0]) == 0));
    }
}

int run_private_pulse_tests()
{
    //  The ordinary suite never connects. The Python fixture creates this
    //  private socket, with no hardware discovery modules in the server.
    const char* const mode = std::getenv("MORPHIC_PRIVATE_PULSE");
    const char* const server = std::getenv("PULSE_SERVER");
    const char* const directory = std::getenv("PULSE_RUNTIME_PATH");
    const char* const sink = std::getenv("PULSE_SINK");
    if (!mode || !server || !directory || (std::string{ "unix:" } + directory + "/native" != server))
    {
        return 1;
    }
    const bool playback = std::strcmp(mode, "playback") == 0;
    const bool empty = std::strcmp(mode, "empty") == 0;
    if (playback ? (!sink || std::strcmp(sink, "morphic_private")) : (!empty && std::strcmp(mode, "absent")))
    {
        return 1;
    }
    TTestContext ctx;
    COwnerWait owner;
    if (owner.initialise().code != EWaitError::none)
    {
        return 1;
    }
    CPulseOutput output{ owner.borrow() };
    executive::CAudioGenerator generator;
    audio::CAudioRun run{ output };
    if (playback)
    {
        for (const auto phase : { Access::Phase::connecting, Access::Phase::enumerating, Access::Phase::creating,
            Access::Phase::playing })
        {
            run.begin(generator.request());
            TEST_EXPECT(ctx, advance(run, output, phase));
            if (phase == Access::Phase::creating)
            {
                TEST_EXPECT(ctx, Access::creating(output));
            }
            if (phase == Access::Phase::playing)
            {
                TEST_EXPECT(ctx, busy_playback(run, output));
            }
            run.cancel();
            TEST_EXPECT(ctx, ((run.result() == ETestRunStatus::cancelled) && Access::closed(output)));
        }
    }
    run.begin(generator.request());
    if (playback)
    {
        constexpr std::uint64_t tail = 44100u * 5u + 11025u;
        TEST_EXPECT(ctx, (advance(run, output, Access::Phase::draining) && run.active() &&
            (run.committed() == tail) && (run.accepted() == tail) && (output.progress().consumed < tail)));
    }
    TEST_EXPECT(ctx, (advance(run, output, Access::Phase::drained) && !run.active() && Access::closed(output)));
    const ETestRunStatus expected = playback ? ETestRunStatus::success :
        (empty ? ETestRunStatus::unavailable : ETestRunStatus::failed);
    TEST_EXPECT(ctx, (run.result() == expected));
    return ctx.report("Private PulseAudio");
}
#endif
