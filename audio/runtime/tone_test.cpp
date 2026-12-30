
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    tone_test.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    31 Oct 26
//
//  Sample-count envelope and generation of interleaved stereo frames.

#include "tone_test.hpp"
#include <algorithm>
#include <cmath>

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
    m_harmonics = 0u;
    return true;
}

void CToneTest::set_harmonics(const std::uint32_t count) noexcept
{
    m_harmonics = std::min(count, 16u);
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
        float left = 0.0f, right = 0.0f;
        if (continuous || (m_cursor < end))
        {
            double gain = 0.1;
            if (m_cursor < ramp) gain *= static_cast<double>(m_cursor) / (ramp - 1u);
            else if (!continuous && (m_cursor >= (m_rate * 3u)))
            {
                gain *= static_cast<double>((end - 1u) - m_cursor) / (ramp - 1u);
            }
            const double tone = std::sin(m_phase);
            double side = 0.0;
            for (std::uint32_t harmonic = 2u; harmonic <= (m_harmonics + 1u); ++harmonic)
            {
                side += std::sin(m_phase * harmonic);
            }
            gain /= (m_harmonics + 1u);
            left = static_cast<float>((tone + side) * gain);
            right = static_cast<float>((tone - side) * gain);
            m_phase += step;
            if (m_phase >= tau) m_phase -= tau;
        }
        output[i << 1u] = left;
        output[(i << 1u) + 1u] = right;
        if (m_cursor < m_end) ++m_cursor;
    }
}

}   //  namespace audio
