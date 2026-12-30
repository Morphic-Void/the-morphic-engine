
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    pulse_output.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    30 Dec 26
//
//  One asynchronous PulseAudio session driven by the serviced Audio owner.

#pragma once
#include "platform/platform_defines.hpp"

#if MV_PLATFORM_LINUX
#include "audio_run.hpp"
#include "framework/module/module_execution.hpp"
#include <pulse/pulseaudio.h>

namespace audio
{

class CPulseOutput final : public IAudioOutput
{
public:
    explicit CPulseOutput(const platform::threading::SNativeWakeView engine) noexcept : m_engine{ engine } {}
    ~CPulseOutput() noexcept override { (void)close(); }
    CPulseOutput(const CPulseOutput&) = delete;
    CPulseOutput& operator=(const CPulseOutput&) = delete;
    modules::ETestRunStatus open(std::uint32_t& sample_rate) noexcept override;
    bool refresh() noexcept override;
    bool event_driven() const noexcept override { return true; }
    SPcmProgress progress() const noexcept override { return m_session.progress; }
    std::int32_t write(const float* const samples, const std::uint32_t frames) noexcept override;
    bool start(const std::uint64_t end) noexcept override;
    bool close() noexcept override;
    [[nodiscard]] modules::EIdleResult wait(const std::uint64_t latest_awake_ns,
        platform::threading::SOwnerWaitDiagnostic& diagnostic) noexcept;

private:
    friend struct SPulseTestAccess;
    enum class EPhase { connecting, enumerating, creating, priming, uncorking, playing, draining, drained };

    struct SSession
    {
        pa_mainloop* loop{};
        pa_io_event* wake{};
        pa_context* context{};
        pa_stream* stream{};
        pa_operation* operation{};
        EPhase phase{};
        int response{};
        bool has_sink{};
        SPcmProgress progress{};
        std::uint64_t submitted{}, end{}, underflows{}, limit{};
        bool loop_failed{};
    };

    static int poll(pollfd* const descriptors, const unsigned long count, const int timeout, void* const cookie) noexcept;
    static void sink(pa_context* const, const pa_sink_info* const info, const int eol, void* const cookie) noexcept;
    static void completed(pa_stream* const, const int success, void* const cookie) noexcept;
    static void underflow(pa_stream* const stream, void* const cookie) noexcept;
    bool make_loop() noexcept;
    bool step(const std::uint64_t latest) noexcept;
    bool healthy() const noexcept;
    bool demand() noexcept;
    bool operation_done() noexcept;
    void report(const char* const operation) const noexcept;

    const platform::threading::SNativeWakeView m_engine;
    platform::threading::SOwnerWaitDiagnostic m_failure{};
    SSession m_session;
};

}   //  namespace audio
#endif
