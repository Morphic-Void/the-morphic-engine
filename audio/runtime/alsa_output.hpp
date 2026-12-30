
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    alsa_output.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    30 Dec 26
//
//  Named nonblocking ALSA playback on the serviced Audio owner.

#pragma once
#include "platform/platform_defines.hpp"

#if MV_PLATFORM_LINUX
#include "audio_run.hpp"
#include "containers/TInstance.hpp"
#include "framework/module/module_execution.hpp"

namespace audio
{

class CAlsaOutput final : public IAudioOutput
{
public:
    CAlsaOutput(const platform::threading::SNativeWakeView engine, memory::CMemoryContext& memory,
        const char* const name) noexcept;
    ~CAlsaOutput() noexcept override;
    CAlsaOutput(const CAlsaOutput&) = delete;
    CAlsaOutput& operator=(const CAlsaOutput&) = delete;
    [[nodiscard]] bool selected() const noexcept { return m_selected; }
    modules::ETestRunStatus open(std::uint32_t& sample_rate) noexcept override;
    bool refresh() noexcept override;
    bool event_driven() const noexcept override { return true; }
    SPcmProgress progress() const noexcept override;
    std::int32_t write(const float* const samples, const std::uint32_t frames) noexcept override;
    bool start(const std::uint64_t end) noexcept override;
    bool close() noexcept override;
    [[nodiscard]] modules::EIdleResult wait(const std::uint64_t latest_awake_ns,
        platform::threading::SOwnerWaitDiagnostic& diagnostic) noexcept;

private:
    struct SState;
    bool poll_once(const std::uint64_t latest) noexcept;
    bool clock(std::uint64_t& now) noexcept;
    bool retry() noexcept;
    bool recover(const int error, const char* const operation) noexcept;
    bool begin_playback() noexcept;
    bool drain() noexcept;

    const platform::threading::SNativeWakeView m_engine;
    const bool m_selected;
    char m_name[256]{};
    platform::threading::SOwnerWaitDiagnostic m_failure{};
    TInstance<SState> m_state;
};

}   //  namespace audio
#endif
