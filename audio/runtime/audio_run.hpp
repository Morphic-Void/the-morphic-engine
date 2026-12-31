
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    audio_run.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    31 Oct 26
//
//  Service-owned playback, with device and clock seams for hardware-free tests.

#pragma once
#include "framework/communications/module_tests.hpp"
#include "framework/module/module_messages.hpp"
#include "framework/communications/audio_generator.hpp"
#include "platform/threading/wait_deadline.hpp"

namespace audio
{

struct SPcmProgress
{
    std::uint32_t writable{};
    std::uint64_t consumed{};
};

class IAudioOutput
{
public:
    virtual ~IAudioOutput() noexcept = default;
    //  Busy keeps this open attempt alive. Advance it once per service
    //  turn under the original preparation deadline. Only success sets rate.
    virtual modules::ETestRunStatus open(std::uint32_t& sample_rate) noexcept = 0;
    //  Refresh demand on a service pass. Scheduling reads the snapshot only.
    virtual bool refresh() noexcept = 0;
    virtual SPcmProgress progress() const noexcept = 0;
    //  Borrow only during this call. Return accepted frames, zero for
    //  backpressure, or a negative result for failure.
    virtual std::int32_t write(const float* const samples, const std::uint32_t frames) noexcept = 0;
    virtual bool start(const std::uint64_t end) noexcept = 0;
    //  Ends all device access, including after a partial open/start failure.
    virtual bool close() noexcept = 0;
};

struct SRunClock
{
    void* context{ nullptr };
    platform::threading::WaitError (*set)(void* const, platform::threading::CWaitDeadline&, std::uint64_t) noexcept;
    platform::threading::WaitError (*remaining)(void* const, const platform::threading::CWaitDeadline&, std::uint64_t&) noexcept;
};

SRunClock native_run_clock() noexcept;

class CAudioRun
{
public:
    static constexpr std::uint32_t k_block = 2048u;
    explicit CAudioRun(IAudioOutput& output, const SRunClock clock = native_run_clock()) noexcept
        : m_output{ output }, m_clock{ clock } {}
    ~CAudioRun() noexcept;
    CAudioRun(const CAudioRun&) = delete;
    CAudioRun& operator=(const CAudioRun&) = delete;
    void begin(const modules::SAudioGenerator& generator) noexcept;
    [[nodiscard]] bool replace(const modules::SAudioGenerator& generator) noexcept;
    void update(const std::uint32_t parameter) noexcept { m_generator.parameter = parameter; }
    void check() noexcept;
    void cancel() noexcept;
    [[nodiscard]] bool active() const noexcept { return m_active; }
    [[nodiscard]] modules::ETestRunStatus result() const noexcept { return m_result; }
    [[nodiscard]] bool remaining_wait(std::uint64_t& nanoseconds) noexcept;
    [[nodiscard]] std::uint64_t committed() const noexcept { return m_committed; }
    [[nodiscard]] std::uint64_t accepted() const noexcept { return m_accepted; }

private:
    bool set(platform::threading::CWaitDeadline& deadline, const std::uint64_t milliseconds) noexcept;
    bool remaining(const platform::threading::CWaitDeadline& deadline, std::uint64_t& value) noexcept;
    bool budgets(std::uint64_t& overall, std::uint64_t& progress, std::uint64_t& retry_time) noexcept;
    void prepare() noexcept;
    void deliver(const std::uint32_t demand) noexcept;
    void finish(modules::ETestRunStatus status) noexcept;
    IAudioOutput& m_output;
    SRunClock m_clock;
    modules::SAudioGenerator m_generator;
    std::uint64_t m_committed{}, m_origin{}, m_end{};
    std::uint32_t m_rate{};
    float m_block[k_block << 1u];
    std::uint64_t m_accepted{ 0u }, m_consumed{ 0u };
    std::uint32_t m_offset{ 0u };
    bool m_backpressure{ false };
    platform::threading::CWaitDeadline m_overall, m_progress, m_retry;
    bool m_active{ false }, m_preparing{ false };
    modules::ETestRunStatus m_result{ modules::ETestRunStatus::invalid_request };
};

}   //  namespace audio
