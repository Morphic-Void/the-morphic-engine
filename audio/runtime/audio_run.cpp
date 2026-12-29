
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    audio_run.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    31 Oct 26
//
//  Awake-time budgets persist through message wakeups and periodic checks.

#include "framework/communications/module_tests.hpp"
#include "framework/module/module_messages.hpp"
#include "audio_run.hpp"
#include "debug/macros.hpp"

namespace audio
{
//  Provisional for the 48 kHz output. Check more often than a refill block
//  drains. Busy servicing can replenish earlier without moving this deadline.
static constexpr std::uint64_t k_check_ms = 5u;

SRunClock native_run_clock() noexcept
{
    return { nullptr,
        [](void* const, threading::CWaitDeadline& deadline, const std::uint64_t ms) noexcept { return deadline.set_after_milliseconds(ms); },
        [](void* const, const threading::CWaitDeadline& deadline, std::uint64_t& ns) noexcept { return deadline.remaining_nanoseconds(ns); } };
}

CAudioRun::~CAudioRun() noexcept
{
    if (m_active) cancel();
}

bool CAudioRun::set(threading::CWaitDeadline& deadline, const std::uint64_t milliseconds) noexcept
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

bool CAudioRun::remaining(const threading::CWaitDeadline& deadline, std::uint64_t& value) noexcept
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

bool CAudioRun::budgets(std::uint64_t& overall, std::uint64_t& progress, std::uint64_t& check_time) noexcept
{
    //  Both modes bound device preparation and stalled playback. Only the
    //  finite acceptance exercise has a deadline for the entire performance.
    overall = UINT64_MAX;
    return (m_output.stream().continuous() || remaining(m_overall, overall)) &&
        remaining(m_progress, progress) && remaining(m_check, check_time);
}

void CAudioRun::finish(modules::ETestRunStatus status) noexcept
{
    if (!m_output.close())
    {
        status = modules::ETestRunStatus::failed;
    }
    m_result = status;
    m_active = false;
}

void CAudioRun::begin() noexcept
{
    if (m_active) return;
    m_active = true;
    m_frames = 0u;
    if (!set(m_overall, 15000u)) return;
    const auto opened = m_output.open();
    std::uint64_t overall;
    if (!remaining(m_overall, overall)) return;
    if (overall == 0u)
    {
        MV_LOG(error, "Audio: Overall deadline expired during device preparation");
        finish(modules::ETestRunStatus::failed);
        return;
    }
    if (opened != modules::ETestRunStatus::success)
    {
        finish(opened);
        return;
    }
    m_output.stream().produce(CToneStream::k_capacity);
    if (!m_output.start())
    {
        finish(modules::ETestRunStatus::failed);
        return;
    }
    //  Continuous playback drops the overall budget only after the blocking
    //  start has returned. The finite path checks completion first in check().
    if (m_output.stream().continuous())
    {
        if (!remaining(m_overall, overall)) return;
        if (!overall)
        {
            MV_LOG(error, "Audio: Overall deadline expired during device start");
            finish(modules::ETestRunStatus::failed);
            return;
        }
    }
    if (!set(m_progress, 2000u) || !set(m_check, k_check_ms))
    {
        return;
    }
    check();
}

void CAudioRun::check() noexcept
{
    if (!m_active) return;
    std::uint64_t overall, progress, check_time;
    if (!budgets(overall, progress, check_time)) return;

    //  Observe again after querying the clocks: a completed callback wins over
    //  expiry, but interruption still fails even if all frames were submitted.
    CToneStream& stream = m_output.stream();
    if (m_output.interrupted())
    {
        MV_LOG(error, "Audio: Output interrupted");
        finish(modules::ETestRunStatus::failed);
        return;
    }
    if (stream.complete())
    {
        const std::uint64_t missing = stream.missing();
        if (missing) MV_LOG(error, "Audio: Starvation inserted {} silent frames", missing);
        finish(missing ? modules::ETestRunStatus::failed : modules::ETestRunStatus::success);
        return;
    }
    if (overall == 0u)
    {
        MV_LOG(error, "Audio: Overall deadline expired");
        finish(modules::ETestRunStatus::failed);
        return;
    }
    const std::uint64_t consumed = stream.consumed();
    if (consumed > m_frames)
    {
        m_frames = consumed;
        if (!set(m_progress, 2000u) || !remaining(m_progress, progress))
        {
            return;
        }
    }
    if (progress == 0u)
    {
        MV_LOG(error, "Audio: Callback progress deadline expired");
        finish(modules::ETestRunStatus::failed);
        return;
    }
    const std::uint32_t deficit = stream.deficit();
    if (deficit)
    {
        stream.produce((deficit < CToneStream::k_block) ? deficit : CToneStream::k_block);
    }
    if (!check_time) (void)set(m_check, k_check_ms);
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
    std::uint64_t overall = 0u, progress = 0u, check_time = 0u;
    if (!budgets(overall, progress, check_time))
    {
        return false;
    }
    nanoseconds = (overall < progress) ? overall : progress;
    if (check_time < nanoseconds) nanoseconds = check_time;
    //  A burst during start or a late wake may need another bounded turn.
    if (m_output.stream().deficit()) nanoseconds = 0u;
    return true;
}

void CAudioRun::wait_failed(const threading::WaitResult& result) noexcept
{
    MV_LOG(error, "Audio: Epoch wait failed ({}, native {})", static_cast<unsigned>(result.status), result.native_error);
    if (m_active) finish(modules::ETestRunStatus::failed);
}
}   //  namespace audio
