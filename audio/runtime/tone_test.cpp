
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    tone_test.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    31 Oct 26
//
//  Sample-count envelope and bounded publication of interleaved stereo frames.

#include "tone_test.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace audio
{

bool CToneTest::reset(const std::uint32_t sample_rate, const EToneDuration duration) noexcept
{
    if ((sample_rate < 4u) || (sample_rate > 768000u))
    {
        return false;
    }
    m_rate = sample_rate;
    m_cursor = 0u;
    m_end = (duration == EToneDuration::finite) ? ((m_rate * 5u) + ((m_rate + 3u) >> 2u)) : UINT64_MAX;
    m_phase = 0.0;
    return true;
}

void CToneTest::fill(float* const output, const std::uint32_t frames) noexcept
{
    static constexpr double tau = 6.283185307179586476925286766559;
    const double step = tau * 261.6255653005986 / m_rate;
    const std::uint32_t ramp = m_rate << 1u;
    const std::uint32_t end = m_rate * 5u;
    const bool continuous = m_end == UINT64_MAX;
    for (std::uint32_t i = 0u; i < frames; ++i)
    {
        float sample = 0.0f;
        if (continuous || (m_cursor < end))
        {
            double gain = 0.1;
            if (m_cursor < ramp) gain *= static_cast<double>(m_cursor) / (ramp - 1u);
            else if (!continuous && (m_cursor >= (m_rate * 3u)))
            {
                gain *= static_cast<double>((end - 1u) - m_cursor) / (ramp - 1u);
            }
            sample = static_cast<float>(std::sin(m_phase) * gain);
            m_phase += step;
            if (m_phase >= tau) m_phase -= tau;
        }
        output[i << 1u] = sample;
        output[(i << 1u) + 1u] = sample;
        if (m_cursor < m_end) ++m_cursor;
    }
}

bool CToneStream::reset(const std::uint32_t sample_rate, const EToneDuration duration) noexcept
{
    if (!m_tone.reset(sample_rate, duration)) return false;
    m_written.store(0u, std::memory_order_relaxed);
    m_read.store(0u, std::memory_order_relaxed);
    m_missing.store(0u, std::memory_order_relaxed);
    return true;
}

std::uint32_t CToneStream::deficit() const noexcept
{
    const std::uint64_t queued = published() - consumed();
    if (queued >= k_target) return 0u;
    return static_cast<std::uint32_t>(std::min((k_target - queued), (m_tone.end() - published())));
}

void CToneStream::produce(const std::uint32_t limit) noexcept
{
    //  Acquire the consumer's release before reusing either span. Generation
    //  starts only after reserving room for the entire publication.
    const std::uint64_t cursor = published();
    const std::uint64_t free_frames = k_capacity - (cursor - consumed());
    const std::uint32_t count = static_cast<std::uint32_t>(
        std::min<std::uint64_t>(limit, std::min(free_frames, (m_tone.end() - cursor))));
    if (!count) return;
    const std::uint32_t offset = static_cast<std::uint32_t>(cursor & k_mask);
    const std::uint32_t first = std::min(count, (k_capacity - offset));
    m_tone.fill((m_samples + (offset << 1u)), first);
    if (count > first) m_tone.fill(m_samples, (count - first));
    m_written.store(published(), std::memory_order_release);
}

void CToneStream::consume(float* const output, const std::uint32_t frames) noexcept
{
    if (!frames) return;
    const std::uint64_t cursor = m_read.load(std::memory_order_relaxed);
    const std::uint64_t available = m_written.load(std::memory_order_acquire) - cursor;
    const std::uint32_t count = static_cast<std::uint32_t>(std::min<std::uint64_t>(frames, available));
    const std::uint32_t offset = static_cast<std::uint32_t>(cursor & k_mask);
    const std::uint32_t first = std::min(count, (k_capacity - offset));
    constexpr std::size_t frame_bytes = sizeof(float) << 1u;
    std::memcpy(output, (m_samples + (offset << 1u)), (first * frame_bytes));
    if (count > first)
    {
        std::memcpy((output + (first << 1u)), m_samples, ((count - first) * frame_bytes));
    }
    if (frames > count)
    {
        std::memset((output + (count << 1u)), 0, ((frames - count) * frame_bytes));
        //  Output after the finite tail is intentional silence.
        if ((cursor + count) < m_tone.end())
        {
            m_missing.fetch_add((frames - count), std::memory_order_relaxed);
        }
    }
    m_read.store((cursor + count), std::memory_order_release);
}

}   //  namespace audio
