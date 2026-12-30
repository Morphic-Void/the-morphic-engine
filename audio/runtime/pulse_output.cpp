
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    pulse_output.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    30 Dec 26
//
//  Event-driven default PulseAudio output with a single owner and no callback worker.
//
//  Provenance: adapted from David Reid's miniaudio 0.11.25, miniaudio.h
//  (PulseAudio playback negotiation, initial filling, writable demand and
//  drain), commit 9634bedb5b5a2ca38c1ee7108a9358a4e233f14d, MIT No Attribution
//  (external/miniaudio-LICENSE.txt). Uses public libpulse interfaces, a non-threaded
//  mainloop, Morphic's serviced wait and prepared PCM. Blocking operation loops
//  and the vendor thread, allocator, mapped writes and converter are omitted.

#include "pulse_output.hpp"

#if MV_PLATFORM_LINUX
#include "debug/macros.hpp"
#include "platform/threading/awake_clock.hpp"
#include <algorithm>
#include <cerrno>
#include <poll.h>

namespace audio
{
using modules::ETestRunStatus;

static constexpr unsigned k_frame_shift = 3u;
static_assert((sizeof(float) << 1u) == (1u << k_frame_shift));

void CPulseOutput::report(const char* const operation) const noexcept
{
    const int error = m_session.context ? pa_context_errno(m_session.context) : PA_ERR_INTERNAL;
    MV_LOG_RICH(error, "Audio: PulseAudio %s failed in phase %u (%d, %s)", operation,
        static_cast<unsigned>(m_session.phase), error, pa_strerror(error));
}

//  Pulse supplies its own descriptors and timer cap in milliseconds. Recheck
//  the absolute Morphic limit here, after preparation. Keep the original mask
//  and errno before Pulse translates events or logs an error.
int CPulseOutput::poll(pollfd* const descriptors, const unsigned long count, const int timeout, void* const cookie) noexcept
{
    using namespace platform::threading;
    CPulseOutput& self = *static_cast<CPulseOutput*>(cookie);
    const std::uint64_t limit = self.m_session.limit;
    std::uint64_t ns{};
    if (limit && timeout)
    {
        std::uint64_t now{};
        const WaitError clock = query_awake_nanoseconds(now);
        if (clock.code != EWaitError::none)
        {
            self.m_failure = SOwnerWaitDiagnostic::clock(clock);
            errno = EIO;
            return -1;
        }
        if (now < limit) ns = limit - now;
        if (timeout > 0) ns = std::min(ns, (static_cast<std::uint64_t>(timeout) * 1000000u));
    }
    const timespec duration{ static_cast<time_t>(ns / 1000000000u), static_cast<long>(ns % 1000000000u) };
    const int result = ppoll(descriptors, count, &duration, nullptr);
    if (result < 0)
    {
        const int error = errno;
        if (error == EINTR)
        {
            for (unsigned long i = 0; i < count; ++i) descriptors[i].revents = 0;
            return 0;
        }
        self.m_failure = { EOwnerWaitDomain::errno_value, EOwnerWaitOperation::wait, static_cast<std::uint32_t>(error) };
        return -1;
    }
    for (unsigned long i = 0; (result > 0) && (i < count); ++i)
    {
        const pollfd& fd = descriptors[i];
        if ((fd.fd == self.m_engine.descriptor) && (fd.revents & (POLLERR | POLLHUP | POLLNVAL)))
        {
            self.m_failure = { EOwnerWaitDomain::poll_events, EOwnerWaitOperation::poll_wake,
                static_cast<std::uint16_t>(fd.revents) };
            // A successful ppoll can leave EINTR from an earlier call.
            // Pulse interprets a negative poll with EINTR as a retry.
            errno = EIO;
            return -1;
        }
    }
    return result;
}

bool CPulseOutput::make_loop() noexcept
{
    SSession& s = m_session;
    s.loop = pa_mainloop_new();
    if (!s.loop) return false;
    pa_mainloop_set_poll_func(s.loop, poll, this);
    pa_mainloop_api* const api = pa_mainloop_get_api(s.loop);
    //  Readiness alone returns the owner to the preamble. Only the preamble
    //  acknowledges this registration's borrowed eventfd.
    s.wake = api->io_new(api, m_engine.descriptor, PA_IO_EVENT_INPUT,
        [](pa_mainloop_api* const, pa_io_event* const, const int, const pa_io_event_flags_t, void* const) {}, nullptr);
    return s.wake != nullptr;
}

bool CPulseOutput::step(const std::uint64_t latest) noexcept
{
    SSession& s = m_session;
    using platform::threading::EOwnerWaitOperation;
    if (s.loop_failed || (m_failure.operation != EOwnerWaitOperation::none))
    {
        return false;
    }
    s.limit = latest;
    //  Zero is a busy check. For idle, let Pulse choose its protocol timeout
    //  and impose the remaining worker deadline in the poll function.
    if ((pa_mainloop_prepare(s.loop, (latest ? -1 : 0)) < 0) ||
        (pa_mainloop_poll(s.loop) < 0) || (m_failure.operation != EOwnerWaitOperation::none) ||
        (pa_mainloop_dispatch(s.loop) < 0))
    {
        s.loop_failed = true;
        //  Shutdown may precede the next idle hook. Record the original
        //  failure now, even when detected on a busy service turn.
        if (m_failure.operation != EOwnerWaitOperation::none)
        {
            MV_LOG(error, "Audio: PulseAudio owner wait failed (domain {}, operation {}, native {})",
                static_cast<unsigned>(m_failure.domain), static_cast<unsigned>(m_failure.operation), m_failure.native_error);
        }
        else
        {
            report("mainloop");
        }
        return false;
    }
    return true;
}

modules::EIdleResult CPulseOutput::wait(const std::uint64_t latest_awake_ns,
    platform::threading::SOwnerWaitDiagnostic& diagnostic) noexcept
{
    using modules::EIdleResult;
    //  Retain an aggregate failure even if a busy service turn closed the
    //  stream. A protocol failure belongs to the next normal Audio turn.
    if ((m_failure.operation == platform::threading::EOwnerWaitOperation::none) && m_session.loop)
    {
        (void)step(latest_awake_ns);
    }
    diagnostic = m_failure;
    if (diagnostic.operation != platform::threading::EOwnerWaitOperation::none)
    {
        return EIdleResult::failed;
    }
    return m_session.loop ? EIdleResult::resume : EIdleResult::engine_only;
}

void CPulseOutput::sink(pa_context* const, const pa_sink_info* const info, const int eol, void* const cookie) noexcept
{
    SSession& s = *static_cast<SSession*>(cookie);
    if (info) s.has_sink = true;
    if (eol) s.response = eol;
}

void CPulseOutput::completed(pa_stream* const, const int success, void* const cookie) noexcept
{
    static_cast<SSession*>(cookie)->response = success ? 1 : -1;
}

void CPulseOutput::underflow(pa_stream* const stream, void* const cookie) noexcept
{
    SSession& s = *static_cast<SSession*>(cookie);
    if (!s.end || !s.submitted) return;
    //  A delayed notification can refer to a position before the last write.
    const std::int64_t index = pa_stream_get_underflow_index(stream);
    const std::uint64_t position = (index < 0) ? s.submitted : (static_cast<std::uint64_t>(index) >> k_frame_shift);
    if (position < s.end) ++s.underflows;
}

bool CPulseOutput::healthy() const noexcept
{
    const SSession& s = m_session;
    if (!PA_CONTEXT_IS_GOOD(pa_context_get_state(s.context)) ||
        (s.stream && !PA_STREAM_IS_GOOD(pa_stream_get_state(s.stream))))
    {
        report("connection or stream");
        return false;
    }
    return true;
}

bool CPulseOutput::operation_done() noexcept
{
    SSession& s = m_session;
    const pa_operation_state_t state = pa_operation_get_state(s.operation);
    if (state == PA_OPERATION_RUNNING) return false;
    pa_operation_unref(s.operation);
    s.operation = nullptr;
    if ((state != PA_OPERATION_DONE) || (s.response <= 0))
    {
        report("operation");
        s.response = -1;
    }
    return true;
}

bool CPulseOutput::demand() noexcept
{
    const std::size_t bytes = pa_stream_writable_size(m_session.stream);
    if ((bytes == static_cast<std::size_t>(-1)) || (bytes & ((1u << k_frame_shift) - 1u)))
    {
        report("writable size");
        return false;
    }
    m_session.progress.writable = static_cast<std::uint32_t>(std::min<std::size_t>((bytes >> k_frame_shift), UINT32_MAX));
    return true;
}

ETestRunStatus CPulseOutput::open(std::uint32_t& sample_rate) noexcept
{
    SSession& s = m_session;
    if (!m_engine.valid() || (m_failure.operation != platform::threading::EOwnerWaitOperation::none))
    {
        return ETestRunStatus::failed;
    }
    if (!s.loop)
    {
        if (!make_loop())
        {
            report("mainloop setup");
            return ETestRunStatus::failed;
        }
        s.context = pa_context_new(pa_mainloop_get_api(s.loop), "Morphic Audio");
        if (!s.context || (pa_context_connect(s.context, nullptr, PA_CONTEXT_NOAUTOSPAWN, nullptr) < 0))
        {
            report("connect");
            return ETestRunStatus::failed;
        }
        return ETestRunStatus::busy;
    }
    if (!step(0u) || !healthy())
    {
        return ETestRunStatus::failed;
    }
    switch (s.phase)
    {
        case EPhase::connecting:
        {
            if (pa_context_get_state(s.context) != PA_CONTEXT_READY)
            {
                return ETestRunStatus::busy;
            }
            s.operation = pa_context_get_sink_info_list(s.context, sink, &s);
            if (!s.operation)
            {
                report("enumerate sinks");
                return ETestRunStatus::failed;
            }
            s.phase = EPhase::enumerating;
            return ETestRunStatus::busy;
        }
        case EPhase::enumerating:
        {
            if (!operation_done()) return ETestRunStatus::busy;
            if (s.response < 0) return ETestRunStatus::failed;
            if (!s.has_sink)
            {
                MV_LOG(info, "Audio: PulseAudio server has no sinks");
                return ETestRunStatus::unavailable;
            }
            const pa_sample_spec requested{ PA_SAMPLE_FLOAT32NE, 48000u, 2u };
            pa_channel_map channels{};
            s.stream = pa_stream_new(s.context, "Morphic playback", &requested, pa_channel_map_init_stereo(&channels));
            if (!s.stream)
            {
                report("stream creation");
                return ETestRunStatus::failed;
            }
            pa_stream_set_underflow_callback(s.stream, underflow, &s);
            //  Provisional 80 ms target at the requested rate. Pulse may change
            //  the buffer and rate. Demand and generation use the returned values.
            const pa_buffer_attr buffer{ UINT32_MAX, (3840u << k_frame_shift), UINT32_MAX, UINT32_MAX, UINT32_MAX };
            constexpr auto flags = static_cast<pa_stream_flags_t>(PA_STREAM_START_CORKED | PA_STREAM_FIX_RATE |
                PA_STREAM_ADJUST_LATENCY | PA_STREAM_AUTO_TIMING_UPDATE | PA_STREAM_DONT_MOVE);
            if (pa_stream_connect_playback(s.stream, nullptr, &buffer, flags, nullptr, nullptr) < 0)
            {
                report("connect playback");
                return ETestRunStatus::failed;
            }
            s.phase = EPhase::creating;
            return ETestRunStatus::busy;
        }
        case EPhase::creating:
        {
            if (pa_stream_get_state(s.stream) != PA_STREAM_READY)
            {
                return ETestRunStatus::busy;
            }
            const pa_sample_spec* const spec = pa_stream_get_sample_spec(s.stream);
            const pa_buffer_attr* const attr = pa_stream_get_buffer_attr(s.stream);
            if (!spec || !pa_sample_spec_valid(spec) || (spec->format != PA_SAMPLE_FLOAT32NE) || (spec->channels != 2u) ||
                !attr || !attr->tlength || (attr->tlength > attr->maxlength) || !demand())
            {
                report("negotiated format or buffer");
                return ETestRunStatus::failed;
            }
            sample_rate = spec->rate;
            MV_LOG(info, "Audio: PulseAudio stereo float, {} Hz, target {} bytes, minreq {} bytes",
                sample_rate, attr->tlength, attr->minreq);
            s.phase = EPhase::priming;
            return ETestRunStatus::success;
        }
        default:
        {
            return ETestRunStatus::failed;
        }
    }
}

std::int32_t CPulseOutput::write(const float* const samples, const std::uint32_t frames) noexcept
{
    SSession& s = m_session;
    if (!samples || !frames || (frames > s.progress.writable) || (frames > CAudioRun::k_block))
    {
        return -1;
    }
    //  Null free callback requests a synchronous copy. Pulse never retains
    //  the generator's block and there is no mapped buffer to cancel.
    if (pa_stream_write(s.stream, samples, (frames << k_frame_shift), nullptr, 0, PA_SEEK_RELATIVE) < 0)
    {
        report("write");
        return -1;
    }
    s.progress.writable -= frames;
    s.submitted += frames;
    return static_cast<std::int32_t>(frames);
}

bool CPulseOutput::start(const std::uint64_t end) noexcept
{
    SSession& s = m_session;
    if ((s.phase != EPhase::priming) || !end || (s.submitted > end))
    {
        return false;
    }
    s.end = end;
    s.response = 0;
    s.operation = pa_stream_cork(s.stream, 0, completed, &s);
    if (!s.operation)
    {
        report("uncork");
        return false;
    }
    s.phase = EPhase::uncorking;
    return true;
}

bool CPulseOutput::refresh() noexcept
{
    SSession& s = m_session;
    if (!step(0u) || !healthy())
    {
        return false;
    }
    if (s.operation && operation_done())
    {
        if (s.response < 0) return false;
        if (s.phase == EPhase::draining)
        {
            s.phase = EPhase::drained;
            s.progress.consumed = s.submitted;
            return !s.underflows;
        }
        s.phase = EPhase::playing;
    }
    //  Demand is credit, not consumption. Only fresh, uncorrupted server
    //  observations advance the watchdog. Reserve the final frame for drain.
    const pa_timing_info* const timing = pa_stream_get_timing_info(s.stream);
    if (timing && !timing->read_index_corrupt && (timing->read_index > 0))
    {
        const std::uint64_t read = static_cast<std::uint64_t>(timing->read_index) >> k_frame_shift;
        const std::uint64_t limit = std::min(s.submitted, (s.end - 1u));
        s.progress.consumed = std::max(s.progress.consumed, std::min(read, limit));
    }
    if (s.submitted < s.end) return demand();
    s.progress.writable = 0u;
    if (s.phase == EPhase::playing)
    {
        s.response = 0;
        s.operation = pa_stream_drain(s.stream, completed, &s);
        if (!s.operation)
        {
            report("drain");
            return false;
        }
        s.phase = EPhase::draining;
    }
    return true;
}

bool CPulseOutput::close() noexcept
{
    SSession& s = m_session;
    if (!s.loop) return true;
    bool clean = true;
    if (s.operation)
    {
        pa_operation_cancel(s.operation);
        pa_operation_unref(s.operation);
    }
    if (s.stream)
    {
        pa_stream_set_underflow_callback(s.stream, nullptr, nullptr);
        //  A creating stream has no usable channel yet. Cancelling the
        //  context below also ends incomplete stream creation.
        if ((pa_context_get_state(s.context) == PA_CONTEXT_READY) &&
            (pa_stream_get_state(s.stream) == PA_STREAM_READY) && (pa_stream_disconnect(s.stream) < 0))
        {
            report("disconnect");
            clean = false;
        }
        pa_stream_unref(s.stream);
    }
    if (s.context)
    {
        pa_context_disconnect(s.context);
        pa_context_unref(s.context);
    }
    if (s.wake) pa_mainloop_get_api(s.loop)->io_free(s.wake);
    pa_mainloop_free(s.loop);
    if (s.end)
    {
        MV_LOG(info, "Audio: PulseAudio submitted {}, consumed {}, pre-tail underflows {}, drained {}",
            s.submitted, s.progress.consumed, s.underflows, (s.phase == EPhase::drained));
    }
    s = {};
    return clean;
}

}   //  namespace audio
#endif
