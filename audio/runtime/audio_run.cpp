
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    audio_run.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    31 Oct 26
//
//  Awake-time budgets persist through device and message wakeups.

#include "framework/communications/module_tests.hpp"
#include "framework/module/module_messages.hpp"
#include "audio_run.hpp"
#include "debug/macros.hpp"
#include <algorithm>

namespace audio
{
//  Retry a short write on a deadline even if native readiness stays asserted.
static constexpr std::uint64_t k_retry_ms = 5u;

SRunClock native_run_clock() noexcept
{
    return { nullptr,
        [](void* const, platform::threading::CWaitDeadline& deadline, const std::uint64_t ms) noexcept { return deadline.set_after_milliseconds(ms); },
        [](void* const, const platform::threading::CWaitDeadline& deadline, std::uint64_t& ns) noexcept { return deadline.remaining_nanoseconds(ns); } };
}

CAudioRun::~CAudioRun() noexcept
{
    if (m_active) cancel();
}

bool CAudioRun::set(platform::threading::CWaitDeadline& deadline, const std::uint64_t milliseconds) noexcept
{
    const auto error = m_clock.set(m_clock.context, deadline, milliseconds);
    if (error.code == platform::threading::EWaitError::none)
    {
        return true;
    }
    MV_LOG(error, "Audio: Deadline construction failed ({}, native {})", static_cast<unsigned>(error.code), error.native_error);
    finish(modules::ETestRunStatus::failed);
    return false;
}

bool CAudioRun::remaining(const platform::threading::CWaitDeadline& deadline, std::uint64_t& value) noexcept
{
    const auto error = m_clock.remaining(m_clock.context, deadline, value);
    if (error.code == platform::threading::EWaitError::none)
    {
        return true;
    }
    MV_LOG(error, "Audio: Deadline query failed ({}, native {})", static_cast<unsigned>(error.code), error.native_error);
    finish(modules::ETestRunStatus::failed);
    return false;
}

bool CAudioRun::budgets(std::uint64_t& overall, std::uint64_t& progress, std::uint64_t& retry_time) noexcept
{
    //  Both modes bound device preparation and stalled playback. Only the
    //  finite acceptance exercise has a deadline for the entire performance.
    overall = UINT64_MAX;
    retry_time = UINT64_MAX;
    return (!m_generator.duration_ms || remaining(m_overall, overall)) &&
        remaining(m_progress, progress) &&
        (!m_backpressure || remaining(m_retry, retry_time));
}

void CAudioRun::finish(modules::ETestRunStatus status) noexcept
{
    m_generator = {};
    if (!m_output.close())
    {
        status = modules::ETestRunStatus::failed;
    }
    m_result = status;
    m_active = false;
}

void CAudioRun::deliver(const std::uint32_t demand) noexcept
{
    if (!demand || (m_accepted == m_end))
    {
        return;
    }

    //  Generation commits directly into Audio's block. Only an empty block
    //  can be reused. A short write leaves its exact suffix in place.
    if (m_accepted == committed())
    {
        const std::uint32_t count = static_cast<std::uint32_t>(
            std::min<std::uint64_t>(std::min(demand, k_block), (m_end - committed())));
        if (!m_generator.fill(m_generator.state, m_rate, (m_committed - m_origin),
            m_generator.parameter, m_block, count))
        {
            finish(modules::ETestRunStatus::failed);
            return;
        }
        m_committed += count;
        m_offset = 0u;
    }
    const std::uint32_t pending = static_cast<std::uint32_t>(committed() - m_accepted);
    const std::uint32_t offered = std::min(pending, demand);
    const std::int32_t written = m_output.write((m_block + (m_offset << 1u)), offered);
    if ((written < 0) || (static_cast<std::uint32_t>(written) > offered))
    {
        MV_LOG(error, "Audio: Output returned {} for {} offered frames", written, offered);
        finish(modules::ETestRunStatus::failed);
        return;
    }
    const std::uint32_t count = static_cast<std::uint32_t>(written);
    m_offset += count;
    m_accepted += count;
    m_backpressure = count < offered;
}

bool CAudioRun::replace(const modules::SAudioGenerator& generator) noexcept
{
    if (!m_active || m_generator.duration_ms || generator.duration_ms || (generator.state == m_generator.state))
    {
        return false;
    }
    //  No invocation can overlap this handoff. Keep the entire old suffix
    //  and native queue. The successor starts at its own frame zero.
    m_generator = generator;
    m_origin = m_committed;
    return true;
}

void CAudioRun::begin(const modules::SAudioGenerator& generator) noexcept
{
    if (m_active) return;
    m_active = true;
    m_consumed = 0u;
    m_generator = generator;
    m_committed = m_origin = 0u;
    m_accepted = 0u;
    m_backpressure = false;
    if (!set(m_overall, 15000u)) return;
    m_preparing = true;
    check();
}

void CAudioRun::prepare() noexcept
{
    std::uint32_t rate = 0u;
    const modules::ETestRunStatus opened = m_output.open(rate);
    std::uint64_t overall;
    if (!remaining(m_overall, overall)) return;
    if (overall == 0u)
    {
        MV_LOG(error, "Audio: Overall deadline expired during device preparation");
        finish(modules::ETestRunStatus::failed);
        return;
    }
    if (opened == modules::ETestRunStatus::busy) return;
    if (opened != modules::ETestRunStatus::success)
    {
        finish(opened);
        return;
    }
    if ((rate < 4u) || (rate > 768000u))
    {
        finish(modules::ETestRunStatus::failed);
        return;
    }
    m_rate = rate;
    m_end = m_generator.duration_ms ?
        ((static_cast<std::uint64_t>(rate) * m_generator.duration_ms) + 999u) / 1000u : UINT64_MAX;
    //  Bound priming to four blocks. A short write defers the exact suffix.
    for (unsigned block = 0u; block < 4u; ++block)
    {
        const std::uint32_t demand = m_output.progress().writable;
        if (!demand || (m_accepted == m_end))
        {
            break;
        }
        deliver(demand);
        if (!m_active) return;
        if (m_backpressure) break;
    }
    if (!m_output.start(m_end))
    {
        finish(modules::ETestRunStatus::failed);
        return;
    }
    //  Continuous playback drops the overall budget only after the blocking
    //  start has returned. The finite path checks completion first in check().
    if (!m_generator.duration_ms)
    {
        if (!remaining(m_overall, overall)) return;
        if (!overall)
        {
            MV_LOG(error, "Audio: Overall deadline expired during device start");
            finish(modules::ETestRunStatus::failed);
            return;
        }
    }
    if (!set(m_progress, 2000u) || (m_backpressure && !set(m_retry, k_retry_ms)))
    {
        return;
    }
    m_preparing = false;
}

void CAudioRun::check() noexcept
{
    if (!m_active) return;
    if (m_preparing)
    {
        prepare();
        if (!m_active || m_preparing)
        {
            return;
        }
    }
    std::uint64_t overall, progress, retry_time;
    if (!budgets(overall, progress, retry_time)) return;

    //  Observe consumption after querying the clocks. A drained tail wins
    //  over expiry, but interruption still fails after the last submission.
    if (!m_output.refresh())
    {
        MV_LOG(error, "Audio: Output interrupted");
        finish(modules::ETestRunStatus::failed);
        return;
    }
    const SPcmProgress output = m_output.progress();
    if ((m_accepted == m_end) && (output.consumed == m_accepted))
    {
        finish(modules::ETestRunStatus::success);
        return;
    }
    if (overall == 0u)
    {
        MV_LOG(error, "Audio: Overall deadline expired");
        finish(modules::ETestRunStatus::failed);
        return;
    }
    if (output.consumed > m_consumed)
    {
        m_consumed = output.consumed;
        if (!set(m_progress, 2000u) || !remaining(m_progress, progress))
        {
            return;
        }
    }
    if (progress == 0u)
    {
        MV_LOG(error, "Audio: Output progress deadline expired");
        finish(modules::ETestRunStatus::failed);
        return;
    }
    //  After backpressure keep the original retry deadline, even on busy turns.
    if (m_backpressure && retry_time)
    {
        return;
    }
    deliver(output.writable);
    if (m_active && m_backpressure)
    {
        (void)set(m_retry, k_retry_ms);
    }
}

void CAudioRun::cancel() noexcept
{
    if (m_active)
    {
        finish(modules::ETestRunStatus::cancelled);
    }
}

bool CAudioRun::remaining_wait(std::uint64_t& nanoseconds) noexcept
{
    nanoseconds = UINT64_MAX;
    if (!m_active) return true;
    if (m_preparing)
    {
        return remaining(m_overall, nanoseconds);
    }
    std::uint64_t overall = 0u, progress = 0u, retry_time = 0u;
    if (!budgets(overall, progress, retry_time))
    {
        return false;
    }
    nanoseconds = (overall < progress) ? overall : progress;
    if (retry_time < nanoseconds) nanoseconds = retry_time;
    //  A burst during start or a late wake may need another bounded turn.
    const SPcmProgress output = m_output.progress();
    if ((output.consumed == m_end) ||
        (!m_backpressure && output.writable && (m_accepted < m_end)))
    {
        nanoseconds = 0u;
    }
    return true;
}

}   //  namespace audio
