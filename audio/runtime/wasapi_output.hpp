
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    wasapi_output.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    30 Dec 26
//
//  Private shared-mode render stream. All operations run on the serviced owner.

#pragma once
#include "platform/platform_defines.hpp"

#if MV_PLATFORM_WINDOWS
#include "audio_run.hpp"
#include "framework/module/module_execution.hpp"
#include "platform/windows_include.hpp"
#include <audioclient.h>
#include <mmdeviceapi.h>

namespace audio
{

//  System entry points for resource ownership. Tests supply SDK interfaces
//  here and exercise the same stream, event wait and teardown as the module.
struct SWasapiSystem
{
    decltype(&CoInitializeEx) initialise{ &CoInitializeEx };
    decltype(&CoUninitialize) uninitialise{ &CoUninitialize };
    decltype(&CoCreateInstance) create{ &CoCreateInstance };
    decltype(&CreateEventW) event{ &CreateEventW };
    decltype(&CloseHandle) close_event{ &CloseHandle };
};

class CWasapiOutput final : public IAudioOutput
{
public:
    explicit CWasapiOutput(const platform::threading::SNativeWakeView engine,
        const SWasapiSystem system = {}) noexcept : m_engine{ engine }, m_system{ system } {}
    ~CWasapiOutput() noexcept override { (void)close(); }
    CWasapiOutput(const CWasapiOutput&) = delete;
    CWasapiOutput& operator=(const CWasapiOutput&) = delete;
    modules::ETestRunStatus open(std::uint32_t& sample_rate) noexcept override;
    bool refresh() noexcept override;
    bool event_driven() const noexcept override { return true; }
    SPcmProgress progress() const noexcept override;
    std::int32_t write(const float* const samples, const std::uint32_t frames) noexcept override;
    bool start(const std::uint64_t end) noexcept override;
    bool close() noexcept override;
    [[nodiscard]] std::uint64_t depletions() const noexcept { return m_depletions; }
    [[nodiscard]] modules::EIdleResult wait(const std::uint64_t latest_awake_ns,
        platform::threading::SOwnerWaitDiagnostic& diagnostic) const noexcept;

private:
    const platform::threading::SNativeWakeView m_engine;
    const SWasapiSystem m_system;
    IAudioClient* m_client{};
    IAudioRenderClient* m_render{};
    HANDLE m_event{};
    UINT32 m_capacity{}, m_padding{};
    std::uint64_t m_submitted{}, m_end{}, m_depletions{};
    bool m_com{}, m_started{}, m_retry{};
};

}   //  namespace audio
#endif
