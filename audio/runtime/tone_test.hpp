
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    tone_test.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    31 Oct 26
//
//  Service-generated stereo tone and single-producer/single-consumer delivery.

#pragma once

#include <atomic>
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

struct SPcmProgress
{
    //  Content frames only. Missing output never advances consumption.
    std::uint32_t writable;
    std::uint64_t consumed;
    std::uint64_t missing;
};

//  The callback adapter needs its own copy of accepted frames until consumed.
class CPcmQueue
{
public:
    //  Provisional lead in frames. Start may consume several buffers before returning.
    static constexpr std::uint32_t k_capacity = 8192u;
    static constexpr std::uint32_t k_target = k_capacity >> 1u;

    //  Only reset while quiescent. Set the end before the first callback.
    void reset() noexcept;
    void start(const std::uint64_t end) noexcept { m_end = end; }
    [[nodiscard]] SPcmProgress progress() const noexcept;
    [[nodiscard]] std::uint32_t write(const float* const samples, const std::uint32_t frames) noexcept;
    [[nodiscard]] std::uint64_t published() const noexcept { return m_written.load(std::memory_order_relaxed); }
    [[nodiscard]] std::uint64_t consumed() const noexcept { return m_read.load(std::memory_order_acquire); }
    [[nodiscard]] std::uint64_t missing() const noexcept { return m_missing.load(std::memory_order_relaxed); }

    //  Device callback only. Always initialise the full output, even after the tail.
    void consume(float* const output, const std::uint32_t frames) noexcept;

private:
    static constexpr std::uint32_t k_mask = k_capacity - 1u;
    static_assert((k_capacity & k_mask) == 0u);
    std::uint64_t m_end{ 0u };
    float m_samples[k_capacity << 1u];
    std::atomic<std::uint64_t> m_written{ 0u }, m_read{ 0u }, m_missing{ 0u };
};
static_assert(std::atomic<std::uint64_t>::is_always_lock_free, "Audio callback publication must be lock-free");
static_assert(std::atomic<std::uint32_t>::is_always_lock_free, "Audio callback flags must be lock-free");

}   //  namespace audio
