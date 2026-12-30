
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    tone_test.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    31 Oct 26
//
//  Service-generated stereo tone with a content frame clock.

#pragma once

#include <cstdint>

namespace audio
{

enum class EToneDuration
{
    finite, continuous
};

class CToneTest
{
public:
    [[nodiscard]] bool reset(const std::uint32_t sample_rate, const EToneDuration duration = EToneDuration::finite) noexcept;
    //  Optional workload for sustained tests. Changes preserve phase and position.
    void set_harmonics(const std::uint32_t count) noexcept;
    void fill(float* const output, const std::uint32_t frames) noexcept;
    [[nodiscard]] std::uint64_t position() const noexcept { return m_cursor; }
    [[nodiscard]] std::uint64_t end() const noexcept { return m_end; }

private:
    std::uint32_t m_rate{ 48000u };
    std::uint64_t m_cursor{ 0u }, m_end{ 0u };
    double m_phase{ 0.0 };
    std::uint32_t m_harmonics{ 0u };
};

}   //  namespace audio
