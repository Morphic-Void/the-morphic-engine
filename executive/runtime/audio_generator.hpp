
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    audio_generator.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    31 Oct 26
//
//  Executive-owned tone. Only Audio touches oscillator state during a loan.

#pragma once

#include "framework/communications/audio_generator.hpp"
#include <algorithm>
#include <cmath>

namespace executive
{

enum class EToneDuration
{
    finite, continuous
};

class CAudioGenerator
{
public:
    [[nodiscard]] modules::SAudioGenerator request(const EToneDuration duration = EToneDuration::finite) noexcept
    {
        modules::SAudioGenerator value;
        value.state = this;
        value.duration_ms = (duration == EToneDuration::finite) ? 5250u : 0u;
        value.fill = (duration == EToneDuration::finite) ? &generate<EToneDuration::finite> : &generate<EToneDuration::continuous>;
        return value;
    }

    [[nodiscard]] bool reset(const std::uint32_t sample_rate, const EToneDuration duration = EToneDuration::finite) noexcept;
    //  Optional workload for sustained tests. Changes preserve phase and position.
    void set_harmonics(const std::uint32_t count) noexcept;
    void fill(float* const output, const std::uint32_t frames) noexcept;
    [[nodiscard]] std::uint64_t position() const noexcept { return m_cursor; }
    [[nodiscard]] std::uint64_t end() const noexcept { return m_end; }

private:
    template<EToneDuration Duration>
    static bool MV_STD_ABI_CALL generate(void* const state, const std::uint32_t rate,
        const std::uint64_t first, const std::uint32_t parameter, float* const stereo,
        const std::uint32_t frames) noexcept
    {
        CAudioGenerator& self = *static_cast<CAudioGenerator*>(state);
        if (!first && !self.reset(rate, Duration))
        {
            return false;
        }
        if ((first != self.m_cursor) || (rate != self.m_rate) || (frames > (self.m_end - first)))
        {
            return false;
        }
        self.set_harmonics(parameter);
        self.fill(stereo, frames);
        return true;
    }

    std::uint32_t m_rate{ 48000u };
    std::uint64_t m_cursor{ 0u }, m_end{ 0u };
    double m_phase{ 0.0 };
    std::uint32_t m_harmonics{ 0u };
};

inline bool CAudioGenerator::reset(const std::uint32_t sample_rate, const EToneDuration duration) noexcept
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

inline void CAudioGenerator::set_harmonics(const std::uint32_t count) noexcept
{
    m_harmonics = std::min(count, 16u);
}

inline void CAudioGenerator::fill(float* const output, const std::uint32_t frames) noexcept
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

}   //  namespace executive
