
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    miniaudio_adapter.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    31 Oct 26
//
//  Private output owner. Vendor declarations never cross this boundary.

#pragma once
#include "framework/communications/module_tests.hpp"
#include "framework/module/module_messages.hpp"
#include "audio_run.hpp"
#include "containers/TInstance.hpp"
#include "memory/memory_context.hpp"

namespace audio
{
//  Private adapter failure-injection seam. Normal output supplies no probe.
//  Counts describe real acquisition/unwind operations, not simulated teardown.
struct SContextProbe
{
    unsigned fail_mutex{ 0u };
    unsigned mutex_attempts{ 0u };
    unsigned mutex_acquisitions{ 0u };
    unsigned mutex_releases{ 0u };
    unsigned api_attempts{ 0u };
    unsigned api_releases{ 0u };
    unsigned backend_acquisitions{ 0u };
    unsigned backend_releases{ 0u };
    bool reject_device{ false };
    bool require_worker{ false };
    unsigned device_attempts{ 0u };
    unsigned device_releases{ 0u };
    unsigned rejected_stop_releases{ 0u };
    bool stopped_silently{ false };
};

class CMiniaudioOutput final : public IAudioOutput
{
public:
    explicit CMiniaudioOutput(memory::CMemoryContext& memory) noexcept;
    ~CMiniaudioOutput() noexcept override;
    modules::ETestRunStatus open(std::uint32_t& sample_rate) noexcept override;
    SPcmProgress progress() const noexcept override;
    std::int32_t write(const float* const samples, const std::uint32_t frames) noexcept override;
    bool start(const std::uint64_t end) noexcept override;
    bool close() noexcept override;
    bool interrupted() const noexcept override;
    CMiniaudioOutput(const CMiniaudioOutput&) = delete;
    CMiniaudioOutput& operator=(const CMiniaudioOutput&) = delete;
private:
    friend struct SMiniaudioTestAccess;
    modules::ETestRunStatus open(std::uint32_t& sample_rate, SContextProbe* const probe) noexcept;
    struct SState;
    memory::CMemoryContext& m_memory;
    TInstance<SState> m_state;
};
}   //  namespace audio
