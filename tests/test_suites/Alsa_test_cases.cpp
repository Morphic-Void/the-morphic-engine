
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    Alsa_test_cases.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    30 Dec 26
//
//  Real nonblocking null PCM with controlled faults at libasound calls.

#include "executive/runtime/audio_generator.hpp"
#include "tests/test_suites/Audio_test_suite.hpp"

#if MV_PLATFORM_LINUX
#include "audio/runtime/alsa_output.hpp"
#include "platform/threading/awake_clock.hpp"
#include "tests/support/test_allocator.hpp"
#include "tests/support/test_context.hpp"
#include <alsa/asoundlib.h>
#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <poll.h>
#include <unistd.h>

namespace
{
using audio::CAlsaOutput;
using audio::CAudioRun;
using modules::ETestRunStatus;
using modules::EIdleResult;
using tests::TTestContext;
using namespace platform::threading;

struct SProbe
{
    static inline thread_local SProbe* active{};
    int reader{ -1 }, writer{ -1 };
    unsigned short events{ POLLOUT };
    unsigned starts{}, writes{}, decodes{}, resumes{}, drains{}, states{};
    int next_write{}, count{ 2 };
    const std::int16_t* conversion{};
    bool integer{}, valid{ true }, delayed_drain{}, fail_drain{}, fail_resume{};
    executive::CAudioGenerator reference;

    SProbe() noexcept
    {
        valid = reference.reset(48000u);
        active = this;
    }

    ~SProbe() noexcept { active = nullptr; }

    void compare(const void* const data, const unsigned frames)
    {
        if (conversion)
        {
            valid &= (frames == 5u) && !std::memcmp(data, conversion, ((frames << 1u) * sizeof(std::int16_t)));
            return;
        }
        float samples[CAudioRun::k_block << 1u];
        reference.fill(samples, frames);
        for (unsigned i = 0; i < (frames << 1u); ++i)
        {
            if (integer)
            {
                const auto expected = static_cast<std::int16_t>(samples[i] * 32768.0f);
                valid &= static_cast<const std::int16_t*>(data)[i] == expected;
            }
            else valid &= static_cast<const float*>(data)[i] == samples[i];
        }
    }
};
}

static thread_local unsigned preparation_count{};
static thread_local unsigned period_frames{};

unsigned alsa_period()
{
    return period_frames;
}

unsigned alsa_preparations()
{
    return preparation_count;
}

extern "C"
{
int __real_snd_pcm_prepare(snd_pcm_t*);
int __real_snd_pcm_get_params(snd_pcm_t*, snd_pcm_uframes_t*, snd_pcm_uframes_t*);

int __wrap_snd_pcm_get_params(snd_pcm_t* const pcm, snd_pcm_uframes_t* const capacity, snd_pcm_uframes_t* const period)
{
    const int result = __real_snd_pcm_get_params(pcm, capacity, period);
    period_frames = result ? 0u : static_cast<unsigned>(*period);
    return result;
}

int __wrap_snd_pcm_prepare(snd_pcm_t* const pcm)
{
    ++preparation_count;
    return __real_snd_pcm_prepare(pcm);
}

int __real_snd_pcm_hw_params_test_format(snd_pcm_t*, snd_pcm_hw_params_t*, snd_pcm_format_t);
int __real_snd_pcm_poll_descriptors_count(snd_pcm_t*);
int __real_snd_pcm_poll_descriptors(snd_pcm_t*, pollfd*, unsigned);
int __real_snd_pcm_poll_descriptors_revents(snd_pcm_t*, pollfd*, unsigned, unsigned short*);
int __real_snd_pcm_start(snd_pcm_t*);
snd_pcm_sframes_t __real_snd_pcm_writei(snd_pcm_t*, const void*, snd_pcm_uframes_t);
int __real_snd_pcm_resume(snd_pcm_t*);
int __real_snd_pcm_drain(snd_pcm_t*);
snd_pcm_state_t __real_snd_pcm_state(snd_pcm_t*);

int __wrap_snd_pcm_hw_params_test_format(snd_pcm_t* const pcm, snd_pcm_hw_params_t* const params,
    const snd_pcm_format_t format)
{
    if (SProbe::active && SProbe::active->integer && (format == SND_PCM_FORMAT_FLOAT))
    {
        return -EINVAL;
    }
    return __real_snd_pcm_hw_params_test_format(pcm, params, format);
}

int __wrap_snd_pcm_poll_descriptors_count(snd_pcm_t* const pcm)
{
    const SProbe* const p = SProbe::active;
    if (p && (p->reader >= 0)) return p->count;
    return __real_snd_pcm_poll_descriptors_count(pcm);
}

int __wrap_snd_pcm_poll_descriptors(snd_pcm_t* const pcm, pollfd* const fds, const unsigned count)
{
    const SProbe* const p = SProbe::active;
    if (!p || (p->reader < 0))
    {
        return __real_snd_pcm_poll_descriptors(pcm, fds, count);
    }
    if (count != 2u) return -EINVAL;
    fds[0] = { p->reader, POLLIN, 0 };
    fds[1] = { p->writer, POLLOUT, 0 };
    return 2;
}

int __wrap_snd_pcm_poll_descriptors_revents(snd_pcm_t* const pcm, pollfd* const fds, const unsigned count,
    unsigned short* const events)
{
    SProbe* const p = SProbe::active;
    if (!p || (p->reader < 0))
    {
        return __real_snd_pcm_poll_descriptors_revents(pcm, fds, count, events);
    }
    ++p->decodes;
    p->valid &= (count == 2u) && (fds[0].fd == p->reader) && (fds[0].events == POLLIN) &&
        (fds[1].fd == p->writer) && (fds[1].events == POLLOUT) &&
        (fds[0].revents == POLLIN) && (fds[1].revents == POLLOUT);
    *events = p->events;
    return 0;
}

int __wrap_snd_pcm_start(snd_pcm_t* const pcm)
{
    if (SProbe::active) ++SProbe::active->starts;
    return __real_snd_pcm_start(pcm);
}

snd_pcm_sframes_t __wrap_snd_pcm_writei(snd_pcm_t* const pcm, const void* const data, const snd_pcm_uframes_t frames)
{
    SProbe* const p = SProbe::active;
    if (!p) return __real_snd_pcm_writei(pcm, data, frames);
    ++p->writes;
    const int next = p->next_write;
    p->next_write = 0;
    if (next < 0) return next;
    const snd_pcm_uframes_t count = next ? std::min(frames, static_cast<snd_pcm_uframes_t>(next)) : frames;
    const snd_pcm_sframes_t written = __real_snd_pcm_writei(pcm, data, count);
    if (written > 0) p->compare(data, static_cast<unsigned>(written));
    return written;
}

int __wrap_snd_pcm_resume(snd_pcm_t* const pcm)
{
    SProbe* const p = SProbe::active;
    if (!p) return __real_snd_pcm_resume(pcm);
    ++p->resumes;
    if (p->fail_resume) return -ENOSYS;
    return (p->resumes == 1u) ? -EAGAIN : 0;
}

int __wrap_snd_pcm_drain(snd_pcm_t* const pcm)
{
    SProbe* const p = SProbe::active;
    if (p)
    {
        ++p->drains;
        if (p->fail_drain) return -ENODEV;
        if (p->delayed_drain) return -EAGAIN;
    }
    return __real_snd_pcm_drain(pcm);
}

snd_pcm_state_t __wrap_snd_pcm_state(snd_pcm_t* const pcm)
{
    SProbe* const p = SProbe::active;
    if (p && p->delayed_drain && p->drains)
    {
        ++p->states;
        return SND_PCM_STATE_SETUP;
    }
    return __real_snd_pcm_state(pcm);
}
}

namespace
{
std::uint64_t deadline()
{
    std::uint64_t now{};
    if (query_awake_nanoseconds(now).code != EWaitError::none)
    {
        return 0u;
    }
    return now + 50000000u;
}

bool until(CAudioRun& run, CAlsaOutput& output, const bool stop_at_drain = false)
{
    for (unsigned i = 0; run.active() && (i < 512u); ++i)
    {
        if (stop_at_drain && SProbe::active->drains)
        {
            return true;
        }
        std::uint64_t delay{};
        if (!run.remaining_wait(delay)) return false;
        if (delay)
        {
            SOwnerWaitDiagnostic diagnostic{};
            const EIdleResult result = output.wait(deadline(), diagnostic);
            if (result == EIdleResult::failed) return false;
            if (result == EIdleResult::engine_only) (void)poll(nullptr, 0u, 6);
        }
        run.check();
    }
    return !run.active() && !stop_at_drain;
}

void transfer_tests(TTestContext& ctx, CAlsaOutput& output)
{
    executive::CAudioGenerator generator;
    CAudioRun run{ output };
    //  No scripted calls. Require the actual negotiated null PCM to drain.
    run.begin(generator.request());
    TEST_EXPECT(ctx, (until(run, output) && (run.result() == ETestRunStatus::success) &&
        (run.accepted() == 252000u)));

    {
        SProbe probe;
        probe.integer = true;
        constexpr float inf = std::numeric_limits<float>::infinity();
        constexpr float large = std::numeric_limits<float>::max();
        constexpr float samples[]{ -1.0f, 1.0f, -large, large, -0.5f, 0.5f, -inf, inf,
            std::numeric_limits<float>::quiet_NaN(), 0.0f };
        constexpr std::int16_t expected[]{ -32768, 32767, -32768, 32767, -16384, 16384, 0, 0, 0, 0 };
        probe.conversion = expected;
        std::uint32_t rate{};
        TEST_EXPECT(ctx, ((output.open(rate) == ETestRunStatus::success) && (output.write(samples, 5u) == 5) &&
            probe.valid && output.start(5u) && (probe.starts == 1u) && output.refresh() &&
            (output.progress().consumed == 5u)));
        TEST_EXPECT(ctx, output.close());
    }
    for (const bool integer : { false, true })
    {
        SProbe probe;
        probe.integer = integer;
        probe.next_write = 17;
        run.begin(generator.request());
        SOwnerWaitDiagnostic diagnostic{};
        TEST_EXPECT(ctx, (run.active() && (run.accepted() == 17u) && (run.committed() > 17u) &&
            !probe.starts && (output.wait(deadline(), diagnostic) == EIdleResult::engine_only)));
        const std::uint64_t committed = run.committed();
        for (const int error : { -EAGAIN, -EINTR, -ESTRPIPE })
        {
            probe.next_write = error;
            (void)poll(nullptr, 0u, 6);
            run.check();
            TEST_EXPECT(ctx, (run.active() && (run.committed() == committed) && (run.accepted() == 17u) && !probe.starts));
        }
        TEST_EXPECT(ctx, (until(run, output) && (run.result() == ETestRunStatus::success)));
        TEST_EXPECT(ctx, (probe.valid && (probe.reference.position() == 252000u) &&
            (probe.resumes == 2u) && (probe.starts == 1u) && (probe.drains == 1u)));
    }
    for (const int error : { -EPIPE, -ENODEV, -ESTRPIPE })
    {
        SProbe probe;
        probe.fail_resume = true;
        run.begin(generator.request());
        probe.next_write = error;
        if (error == -EPIPE)
        {
            run.check();
            probe.next_write = 17;
            (void)poll(nullptr, 0u, 6);
            run.check();
            SOwnerWaitDiagnostic diagnostic{};
            TEST_EXPECT(ctx, (run.active() && (probe.starts == 1u) && (run.accepted() < run.committed()) &&
                (output.wait(deadline(), diagnostic) == EIdleResult::engine_only)));
        }
        TEST_EXPECT(ctx, (until(run, output) && (run.result() == ETestRunStatus::failed)));
        if (error == -EPIPE)
        {
            TEST_EXPECT(ctx, (probe.valid && (probe.reference.position() == 252000u) &&
                (probe.starts == 2u) && (probe.drains == 1u)));
        }
        else
        {
            TEST_EXPECT(ctx, ((probe.starts == 1u) && !probe.drains && (run.accepted() < 252000u)));
        }
    }
    {
        SProbe probe;
        probe.fail_drain = true;
        run.begin(generator.request());
        TEST_EXPECT(ctx, (until(run, output) && (run.result() == ETestRunStatus::failed) &&
            (run.accepted() == 252000u) && (probe.drains == 1u)));
    }
    {
        SProbe probe;
        probe.delayed_drain = true;
        run.begin(generator.request());
        TEST_EXPECT(ctx, until(run, output, true));
        run.cancel();
        TEST_EXPECT(ctx, ((run.result() == ETestRunStatus::cancelled) && (probe.drains == 1u) && !probe.states));
    }
    {
        SProbe probe;
        run.begin(generator.request());
        probe.next_write = -EPIPE;
        run.check();
        (void)poll(nullptr, 0u, 6);
        run.check();
        probe.next_write = -EPIPE;
        TEST_EXPECT(ctx, (until(run, output) && (run.result() == ETestRunStatus::failed) &&
            (probe.starts == 2u) && !probe.drains && (run.accepted() < 252000u)));
    }
}

void descriptor_tests(TTestContext& ctx, CAlsaOutput& output, COwnerWait& owner)
{
    int ends[2]{};
    const int result = pipe(ends);
    TEST_EXPECT(ctx, (result == 0));
    if (result != 0) return;
    TEST_EXPECT(ctx, (write(ends[1], "x", 1u) == 1));
    executive::CAudioGenerator generator;
    CAudioRun run{ output };
    SOwnerWaitDiagnostic diagnostic{};
    {
        SProbe probe;
        probe.reader = ends[0];
        probe.writer = ends[1];
        for (const int count : { 0, 1, 17 })
        {
            probe.count = count;
            run.begin(generator.request());
            TEST_EXPECT(ctx, (!run.active() && (run.result() == ETestRunStatus::failed)));
        }
        probe.count = 2;
        run.begin(generator.request());
        TEST_EXPECT(ctx, (run.active() && probe.valid && probe.decodes));
        TEST_EXPECT(ctx, owner.endpoint().signal());
        TEST_EXPECT(ctx, (output.wait(deadline(), diagnostic) == EIdleResult::resume));
        const unsigned writes = probe.writes;
        probe.events = 0u;
        run.check();
        TEST_EXPECT(ctx, (run.active() && probe.valid && (probe.writes == writes)));
        pollfd wake{ owner.borrow().descriptor, POLLIN, 0 };
        TEST_EXPECT(ctx, ((poll(&wake, 1u, 0) == 1) && (wake.revents == POLLIN)));
        TEST_EXPECT(ctx, (owner.begin_cycle().code == EWaitError::none));
        run.cancel();
        TEST_EXPECT(ctx, ((run.result() == ETestRunStatus::cancelled) && !probe.drains));
    }
    {
        SProbe probe;
        probe.reader = ends[0];
        probe.writer = ends[1];
        run.begin(generator.request());
        TEST_EXPECT(ctx, (output.wait(deadline(), diagnostic) == EIdleResult::resume));
        const unsigned decoded = probe.decodes;
        run.cancel();
        TEST_EXPECT(ctx, (probe.valid && (probe.decodes == decoded) && !probe.drains));
    }
    {
        SProbe probe;
        probe.reader = ends[0];
        probe.writer = ends[1];
        probe.events = POLLHUP;
        run.begin(generator.request());
        TEST_EXPECT(ctx, (!run.active() && (run.result() == ETestRunStatus::failed) && probe.valid));
        TEST_EXPECT(ctx, (output.wait(deadline(), diagnostic) == EIdleResult::engine_only));
    }
    {
        SProbe probe;
        probe.reader = ends[0];
        probe.writer = ends[1];
        probe.delayed_drain = true;
        run.begin(generator.request());
        TEST_EXPECT(ctx, (until(run, output, true) && (run.accepted() == 252000u) &&
            (output.progress().consumed < 252000u) && probe.valid));
        //  Closing the reader leaves POLLERR on the write descriptor while
        //  ALSA has moved to SETUP. Drain completion takes precedence.
        TEST_EXPECT(ctx, (close(ends[0]) == 0));
        pollfd writer{ ends[1], POLLOUT, 0 };
        TEST_EXPECT(ctx, ((poll(&writer, 1u, 0) == 1) && (writer.revents & POLLERR)));
        TEST_EXPECT(ctx, (until(run, output) && (run.result() == ETestRunStatus::success) &&
            (probe.drains == 1u) && (probe.states == 1u) && probe.valid));
    }
    TEST_EXPECT(ctx, (close(ends[1]) == 0));
}

void wake_failure_tests(TTestContext& ctx, memory::CMemoryContext& memory, const char* const name)
{
    for (const bool busy : { true, false })
    {
        int ends[2]{};
        const int result = pipe(ends);
        TEST_EXPECT(ctx, (result == 0));
        if (result != 0) return;
        {
            CAlsaOutput output{ { ends[0] }, memory, name };
            executive::CAudioGenerator generator;
            CAudioRun run{ output };
            run.begin(generator.request());
            TEST_EXPECT(ctx, run.active());
            TEST_EXPECT(ctx, (write(ends[1], "x", 1u) == 1));
            TEST_EXPECT(ctx, (close(ends[1]) == 0));
            SOwnerWaitDiagnostic diagnostic{};
            if (busy)
            {
                run.check();
                TEST_EXPECT(ctx, (!run.active() && (run.result() == ETestRunStatus::failed)));
            }
            else
            {
                TEST_EXPECT(ctx, (output.wait(deadline(), diagnostic) == EIdleResult::failed));
                run.cancel();
            }
            TEST_EXPECT(ctx, (memory.is_attribution_empty() && (output.wait(deadline(), diagnostic) == EIdleResult::failed) &&
                (diagnostic.domain == EOwnerWaitDomain::poll_events) &&
                (diagnostic.operation == EOwnerWaitOperation::poll_wake) &&
                (diagnostic.native_error == (POLLIN | POLLHUP))));
        }
        TEST_EXPECT(ctx, (close(ends[0]) == 0));
    }
}
}

int run_private_alsa_tests()
{
    const char* const config = std::getenv("ALSA_CONFIG_PATH");
    const char* const name = std::getenv("MORPHIC_AUDIO_ALSA_PCM");
    if (!config || std::strcmp(config, "tests/audio/private-alsa.conf") || !name || std::strcmp(name, "morphic_private"))
    {
        return 1;
    }
    COwnerWait owner;
    if (owner.initialise().code != EWaitError::none)
    {
        return 1;
    }
    TTestContext ctx;
    tests::TAllocatorFixture fixture;
    memory::CMemoryAllocator allocator{ &fixture, &tests::allocate_test_memory, &tests::deallocate_test_memory };
    memory::CMemoryContext memory{ allocator };
    CAlsaOutput unselected{ owner.borrow(), memory, nullptr };
    TEST_EXPECT(ctx, !unselected.selected());
    for (const char* const invalid : { "", "morphic_missing" })
    {
        CAlsaOutput output{ owner.borrow(), memory, invalid };
        executive::CAudioGenerator generator;
        CAudioRun run{ output };
        run.begin(generator.request());
        TEST_EXPECT(ctx, (output.selected() && !run.active() && (run.result() == ETestRunStatus::failed) &&
            memory.is_attribution_empty()));
    }
    CAlsaOutput output{ owner.borrow(), memory, name };
    fixture.reject_allocation = true;
    std::uint32_t rate{};
    TEST_EXPECT(ctx, ((output.open(rate) == ETestRunStatus::failed) && output.close() && memory.is_attribution_empty()));
    fixture.reject_allocation = false;
    transfer_tests(ctx, output);
    TEST_EXPECT(ctx, memory.is_attribution_empty());
    descriptor_tests(ctx, output, owner);
    TEST_EXPECT(ctx, (memory.is_attribution_empty() && output.close()));
    wake_failure_tests(ctx, memory, name);
    return ctx.report("Private ALSA");
}
#endif
