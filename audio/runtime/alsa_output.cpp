
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    alsa_output.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    30 Dec 26
//
//  One playback PCM, with explicit priming, restart and nonblocking drain.
//
//  Provenance: adapted from David Reid's miniaudio 0.11.25, miniaudio.h
//  (ALSA hardware/software parameter order, poll descriptor grouping,
//  interleaved write and explicit restart), commit
//  9634bedb5b5a2ca38c1ee7108a9358a4e233f14d, MIT No Attribution
//  (external/miniaudio-LICENSE.txt). Uses libasound directly, Morphic's serviced
//  wait and typed workspace. Omits mmap, enumeration, blocking recovery,
//  the vendor allocator, callback worker and implicit device selection.

#include "alsa_output.hpp"

#if MV_PLATFORM_LINUX
#include "debug/macros.hpp"
#include "platform/threading/awake_clock.hpp"
#include <alsa/asoundlib.h>
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <poll.h>

namespace audio
{
using namespace platform::threading;

static bool alsa_ok(const int result, const char* const operation) noexcept
{
    if (result >= 0) return true;
    MV_LOG_RICH(error, "Audio: ALSA %s failed (%d, %s)", operation, result, snd_strerror(result));
    return false;
}

struct SAlsaParameters
{
    snd_pcm_hw_params_t* hw{};
    snd_pcm_sw_params_t* sw{};

    ~SAlsaParameters() noexcept
    {
        if (sw) snd_pcm_sw_params_free(sw);
        if (hw) snd_pcm_hw_params_free(hw);
    }
};

struct CAlsaOutput::SState
{
    static constexpr unsigned k_max_descriptors = 16u;
    snd_pcm_t* pcm{};
    pollfd descriptors[1u + k_max_descriptors]{};
    unsigned count{};
    snd_pcm_uframes_t capacity{}, period{}, primed{};
    SPcmProgress progress{};
    std::uint64_t submitted{}, end{}, retry_at{};
    bool integer{}, prepared{}, running{}, suspended{}, draining{}, drained{};
    bool captured{}, short_write{}, underrun{};
    std::int16_t converted[CAudioRun::k_block << 1u];

    bool configure(std::uint32_t& sample_rate) noexcept;
};

bool CAlsaOutput::SState::configure(std::uint32_t& sample_rate) noexcept
{
    SAlsaParameters params;
    if (!alsa_ok(snd_pcm_hw_params_malloc(&params.hw), "allocate hardware parameters") ||
        !alsa_ok(snd_pcm_sw_params_malloc(&params.sw), "allocate software parameters"))
    {
        return false;
    }
    snd_pcm_hw_params_t* const hw = params.hw;
    snd_pcm_sw_params_t* const sw = params.sw;
    if (!alsa_ok(snd_pcm_hw_params_any(pcm, hw), "hardware constraints") ||
        !alsa_ok(snd_pcm_hw_params_set_access(pcm, hw, SND_PCM_ACCESS_RW_INTERLEAVED), "interleaved access") ||
        !alsa_ok(snd_pcm_hw_params_set_channels(pcm, hw, 2u), "stereo"))
    {
        return false;
    }
    integer = snd_pcm_hw_params_test_format(pcm, hw, SND_PCM_FORMAT_FLOAT) < 0;
    const snd_pcm_format_t format = integer ? SND_PCM_FORMAT_S16 : SND_PCM_FORMAT_FLOAT;
    unsigned rate = 48000u;
    if (!alsa_ok(snd_pcm_hw_params_set_format(pcm, hw, format), "float or S16") ||
        !alsa_ok(snd_pcm_hw_params_set_rate_near(pcm, hw, &rate, nullptr), "rate"))
    {
        return false;
    }
    //  Provisional 10 ms period, four periods buffered. Use the installed
    //  values for service and never assume the request was granted exactly.
    period = rate / 100u;
    if (!alsa_ok(snd_pcm_hw_params_set_period_size_near(pcm, hw, &period, nullptr), "period"))
    {
        return false;
    }
    capacity = period << 2u;
    if (!alsa_ok(snd_pcm_hw_params_set_buffer_size_near(pcm, hw, &capacity), "buffer") ||
        !alsa_ok(snd_pcm_hw_params(pcm, hw), "install hardware parameters") ||
        !alsa_ok(snd_pcm_hw_params_get_rate(hw, &rate, nullptr), "installed rate") ||
        !alsa_ok(snd_pcm_get_params(pcm, &capacity, &period), "installed buffer"))
    {
        return false;
    }
    if (!rate || !period || (period > (capacity >> 1u)) || (capacity > UINT32_MAX))
    {
        MV_LOG(error, "Audio: ALSA unusable rate {}, period {}, capacity {}", rate, period, capacity);
        return false;
    }

    //  Keep playback prepared until Audio starts it explicitly. An empty
    //  running buffer must report XRUN, including on a late service turn.
    snd_pcm_uframes_t boundary{};
    if (!alsa_ok(snd_pcm_sw_params_current(pcm, sw), "software parameters") ||
        !alsa_ok(snd_pcm_sw_params_get_boundary(sw, &boundary), "boundary") ||
        !alsa_ok(snd_pcm_sw_params_set_avail_min(pcm, sw, period), "availability threshold") ||
        !alsa_ok(snd_pcm_sw_params_set_start_threshold(pcm, sw, boundary), "manual start") ||
        !alsa_ok(snd_pcm_sw_params_set_stop_threshold(pcm, sw, capacity), "stop threshold") ||
        !alsa_ok(snd_pcm_sw_params(pcm, sw), "install software parameters") ||
        !alsa_ok(snd_pcm_prepare(pcm), "prepare"))
    {
        return false;
    }
    prepared = true;
    const int total = snd_pcm_poll_descriptors_count(pcm);
    if ((total <= 0) || (total > static_cast<int>(k_max_descriptors)))
    {
        MV_LOG(error, "Audio: ALSA invalid poll descriptor count {}", total);
        return false;
    }
    count = static_cast<unsigned>(total);
    const int filled = snd_pcm_poll_descriptors(pcm, (descriptors + 1), count);
    if (filled != total)
    {
        MV_LOG(error, "Audio: ALSA returned {} of {} poll descriptors", filled, total);
        return false;
    }
    for (unsigned i = 1; i <= count; ++i)
    {
        if ((descriptors[i].fd < 0) || (descriptors[i].fd == descriptors[0].fd))
        {
            MV_LOG(error, "Audio: ALSA invalid poll descriptor {}", i);
            return false;
        }
    }
    sample_rate = rate;
    progress.writable = static_cast<std::uint32_t>(capacity);
    MV_LOG(info, "Audio: ALSA stereo {} Hz, S16 {}, period {}, capacity {}, descriptors {}",
        rate, integer, period, capacity, count);
    return true;
}

CAlsaOutput::CAlsaOutput(const SNativeWakeView engine, memory::CMemoryContext& memory, const char* const name) noexcept
    : m_engine{ engine }, m_selected{ name != nullptr }, m_state{ memory }
{
    if (name && (std::strlen(name) < sizeof(m_name))) std::strcpy(m_name, name);
}

CAlsaOutput::~CAlsaOutput() noexcept
{
    (void)close();
}

modules::ETestRunStatus CAlsaOutput::open(std::uint32_t& sample_rate) noexcept
{
    using modules::ETestRunStatus;
    if (!m_name[0])
    {
        MV_LOG(error, "Audio: ALSA selection requires a PCM name of 1 to 255 bytes");
        return ETestRunStatus::failed;
    }
    if (!m_engine.valid() || (m_failure.operation != EOwnerWaitOperation::none) || !m_state.is_empty() || !m_state.emplace())
    {
        MV_LOG(error, "Audio: ALSA session unavailable");
        return ETestRunStatus::failed;
    }
    SState& s = *m_state;
    s.descriptors[0] = { m_engine.descriptor, POLLIN, 0 };
    MV_LOG_RICH(info, "Audio: ALSA opening '%s'", m_name);
    if (!alsa_ok(snd_pcm_open(&s.pcm, m_name, SND_PCM_STREAM_PLAYBACK, SND_PCM_NONBLOCK), "open") ||
        !s.configure(sample_rate))
    {
        return ETestRunStatus::failed;
    }
    return ETestRunStatus::success;
}

SPcmProgress CAlsaOutput::progress() const noexcept
{
    return m_state ? m_state->progress : SPcmProgress{};
}

bool CAlsaOutput::clock(std::uint64_t& now) noexcept
{
    const WaitError error = query_awake_nanoseconds(now);
    if (error.code == EWaitError::none) return true;
    m_failure = SOwnerWaitDiagnostic::clock(error);
    MV_LOG(error, "Audio: ALSA awake clock failed ({})", error.native_error);
    return false;
}

bool CAlsaOutput::retry() noexcept
{
    std::uint64_t now{};
    if (!clock(now)) return false;
    m_state->progress.writable = 0;
    m_state->retry_at = now + 5000000u;
    return true;
}

//  No PCM calls while parked. Keep raw results until the next service pass
//  has checked controls. Closing the session discards any pending result.
bool CAlsaOutput::poll_once(const std::uint64_t latest) noexcept
{
    SState& s = *m_state;
    std::uint64_t ns{};
    if (latest)
    {
        std::uint64_t now{};
        if (!clock(now)) return false;
        const std::uint64_t due = s.retry_at ? std::min(s.retry_at, latest) : latest;
        if (due > now) ns = due - now;
    }
    const timespec duration{ static_cast<time_t>(ns / 1000000000u), static_cast<long>(ns % 1000000000u) };
    //  A suspended, writable or draining PCM can remain continuously ready.
    //  During a timed retry wait for the engine alone.
    const unsigned count = s.retry_at ? 1u : (1u + s.count);
    const int result = ppoll(s.descriptors, count, &duration, nullptr);
    if (result < 0)
    {
        const int error = errno;
        if (error == EINTR) return true;
        m_failure = { EOwnerWaitDomain::errno_value, EOwnerWaitOperation::wait, static_cast<std::uint32_t>(error) };
        MV_LOG(error, "Audio: ALSA owner poll failed ({})", error);
        return false;
    }
    const short mask = s.descriptors[0].revents;
    if (mask & (POLLHUP | POLLERR | POLLNVAL))
    {
        m_failure = { EOwnerWaitDomain::poll_events, EOwnerWaitOperation::poll_wake, static_cast<std::uint16_t>(mask) };
        MV_LOG(error, "Audio: ALSA engine wake failed (events {})", m_failure.native_error);
        return false;
    }
    s.captured = result > (mask ? 1 : 0);
    return true;
}

modules::EIdleResult CAlsaOutput::wait(const std::uint64_t latest_awake_ns, SOwnerWaitDiagnostic& diagnostic) noexcept
{
    using modules::EIdleResult;
    diagnostic = m_failure;
    if (diagnostic.operation != EOwnerWaitOperation::none)
    {
        return EIdleResult::failed;
    }
    if (!m_state) return EIdleResult::engine_only;
    const SState& s = *m_state;
    if (!s.retry_at)
    {
        //  Drain immediately after the final write. CAudioRun already has
        //  an absolute retry deadline for a short or refused write.
        if (s.short_write) return EIdleResult::engine_only;
        if (s.captured || (s.end && (s.submitted == s.end)) || !s.running)
        {
            return EIdleResult::resume;
        }
    }
    if (poll_once(latest_awake_ns)) return EIdleResult::resume;
    diagnostic = m_failure;
    return EIdleResult::failed;
}

bool CAlsaOutput::recover(const int error, const char* const operation) noexcept
{
    SState& s = *m_state;
    if ((error == -EAGAIN) || (error == -EINTR)) return retry();
    if (error == -ESTRPIPE)
    {
        s.suspended = true;
        return retry();
    }
    //  One restart before the tail. Never replay accepted frames or count
    //  an underrun as a successful finite acceptance run.
    if ((error == -EPIPE) && s.running && !s.underrun && (s.submitted < s.end))
    {
        s.underrun = true;
        MV_LOG(error, "Audio: ALSA underrun after {} frames, preparing restart", s.submitted);
        if (!alsa_ok(snd_pcm_prepare(s.pcm), "prepare restart"))
        {
            return false;
        }
        s.running = false;
        s.primed = 0;
        s.progress.writable = static_cast<std::uint32_t>(s.capacity);
        return true;
    }
    return alsa_ok(error, operation);
}

bool CAlsaOutput::begin_playback() noexcept
{
    SState& s = *m_state;
    //  A tiny prefix cannot bridge even the short-write retry delay.
    //  Build at least two periods across bounded turns, unless the entire
    //  remaining tail is already queued. Apply the same rule on restart.
    if ((s.primed < (s.period << 1u)) && (s.submitted < s.end))
    {
        s.progress.writable = static_cast<std::uint32_t>(s.capacity - s.primed);
        return true;
    }
    const int result = snd_pcm_start(s.pcm);
    if (result < 0) return recover(result, "start");
    s.running = true;
    return true;
}

bool CAlsaOutput::start(const std::uint64_t end) noexcept
{
    SState& s = *m_state;
    s.end = end;
    return s.retry_at || begin_playback();
}

std::int32_t CAlsaOutput::write(const float* const samples, const std::uint32_t frames) noexcept
{
    SState& s = *m_state;
    if (!samples || !frames || (frames > s.progress.writable) || (frames > CAudioRun::k_block))
    {
        return -1;
    }
    const void* data = samples;
    if (s.integer)
    {
        for (unsigned i = 0; i < (frames << 1u); ++i)
        {
            //  Nonfinite input becomes silence. Clip before scaling so
            //  even the largest finite input stays in conversion range.
            const float sample = std::isfinite(samples[i]) ? samples[i] : 0.0f;
            const float clipped = std::clamp(sample, -1.0f, (32767.0f / 32768.0f));
            s.converted[i] = static_cast<std::int16_t>(clipped * 32768.0f);
        }
        data = s.converted;
    }
    const snd_pcm_sframes_t written = snd_pcm_writei(s.pcm, data, frames);
    s.short_write = written < frames;
    if (written < 0)
    {
        if ((written == -EAGAIN) || (written == -EINTR))
        {
            return 0;
        }
        return recover(static_cast<int>(written), "write") ? 0 : -1;
    }
    if (written > frames) return -1;
    s.submitted += static_cast<std::uint64_t>(written);
    s.progress.writable -= static_cast<std::uint32_t>(written);
    if (!s.running) s.primed += static_cast<snd_pcm_uframes_t>(written);
    return static_cast<std::int32_t>(written);
}

bool CAlsaOutput::drain() noexcept
{
    SState& s = *m_state;
    s.progress.writable = 0;
    //  After nonblocking drain the kernel can signal POLLERR because
    //  playback has already reached SETUP. Check state before asking again.
    if (!s.draining || (snd_pcm_state(s.pcm) != SND_PCM_STATE_SETUP))
    {
        const int result = snd_pcm_drain(s.pcm);
        if (result == -EAGAIN) s.draining = true;
        if (result < 0) return recover(result, "drain");
    }
    s.drained = true;
    s.progress.consumed = s.submitted;
    return !s.underrun;
}

bool CAlsaOutput::refresh() noexcept
{
    SState& s = *m_state;
    if (m_failure.operation != EOwnerWaitOperation::none)
    {
        return false;
    }
    if (s.retry_at)
    {
        std::uint64_t now{};
        if (!clock(now)) return false;
        if (now < s.retry_at) return true;
        s.retry_at = 0;
    }
    if (s.suspended)
    {
        const int result = snd_pcm_resume(s.pcm);
        if ((result == -EAGAIN) || (result == -EINTR))
        {
            return retry();
        }
        //  Preparing on unsupported resume would silently discard queued
        //  frames. Fail this request instead and allow a clean reopen.
        if (!alsa_ok(result, "resume")) return false;
        s.suspended = false;
    }
    if (!s.running)
    {
        if (!begin_playback()) return false;
        if (!s.running) return true;
    }
    if (s.submitted == s.end) return drain();

    if (!s.captured && !poll_once(0u))
    {
        return false;
    }
    unsigned short events{};
    if (s.captured)
    {
        s.captured = false;
        if (!alsa_ok(snd_pcm_poll_descriptors_revents(s.pcm, (s.descriptors + 1), s.count, &events), "poll decode"))
        {
            return false;
        }
        for (unsigned i = 1; i <= s.count; ++i)
        {
            const short raw = s.descriptors[i].revents;
            if (raw & (POLLHUP | POLLNVAL))
            {
                MV_LOG(error, "Audio: ALSA descriptor {} lost (events {})", i, static_cast<int>(raw));
                return false;
            }
        }
        if (events & (POLLHUP | POLLNVAL))
        {
            MV_LOG(error, "Audio: ALSA PCM lost (events {})", static_cast<unsigned>(events));
            return false;
        }
        if (events & POLLERR)
        {
            const snd_pcm_state_t state = snd_pcm_state(s.pcm);
            if (state == SND_PCM_STATE_XRUN)
            {
                return recover(-EPIPE, "poll");
            }
            if (state == SND_PCM_STATE_SUSPENDED)
            {
                return recover(-ESTRPIPE, "poll");
            }
            MV_LOG(error, "Audio: ALSA poll error in state {}", static_cast<int>(state));
            return false;
        }
        if (!(events & POLLOUT)) return retry();
    }

    snd_pcm_sframes_t available{}, delay{};
    const int result = snd_pcm_avail_delay(s.pcm, &available, &delay);
    if (result < 0) return recover(result, "availability");
    if ((available < 0) || (delay < 0) || (static_cast<snd_pcm_uframes_t>(available) > s.capacity))
    {
        MV_LOG(error, "Audio: ALSA invalid availability {}, delay {}", available, delay);
        return false;
    }
    if (static_cast<std::uint64_t>(delay) <= s.submitted)
    {
        s.progress.consumed = std::max(s.progress.consumed, (s.submitted - static_cast<std::uint64_t>(delay)));
    }
    s.progress.writable = static_cast<std::uint32_t>(available);
    if (events && !available) return retry();
    return true;
}

bool CAlsaOutput::close() noexcept
{
    if (!m_state) return true;
    SState& s = *m_state;
    bool clean = true;
    if (s.pcm)
    {
        if (s.prepared && !s.drained) clean = alsa_ok(snd_pcm_drop(s.pcm), "drop");
        if (!alsa_ok(snd_pcm_close(s.pcm), "close")) clean = false;
    }
    if (s.end)
    {
        MV_LOG(info, "Audio: ALSA submitted {}, consumed {}, underrun {}, drained {}",
            s.submitted, s.progress.consumed, s.underrun, s.drained);
    }
    m_state.reset();
    return clean;
}

}   //  namespace audio
#endif
