
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    wasapi_output.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    30 Dec 26
//
//  Default Windows output with owner-thread event servicing and direct PCM delivery.
//
//  Provenance: adapted from David Reid's miniaudio 0.11.25, miniaudio.h
//  (WASAPI default endpoint, shared initialization, padding and render buffer
//  handling), commit 9634bedb5b5a2ca38c1ee7108a9358a4e233f14d,
//  MIT No Attribution (external/miniaudio/LICENSE). Uses Windows SDK interfaces,
//  Morphic's serviced wait and one synchronous write per delivery. No vendor
//  device thread, callback, converter, command queue or automatic rerouting.

#include "wasapi_output.hpp"

#if MV_PLATFORM_WINDOWS
#include "debug/macros.hpp"
#include "platform/threading/awake_clock.hpp"
#include "platform/threading/wait_deadline_math.hpp"
#include <cstring>

namespace audio
{
using modules::ETestRunStatus;

static constexpr unsigned k_frame_shift = 3u;
static_assert((sizeof(float) << 1u) == (1u << k_frame_shift));

static bool succeeded(const HRESULT result, const char* const operation) noexcept
{
    if (result == S_OK) return true;
    MV_LOG_RICH(error, "Audio: WASAPI %s failed (HRESULT 0x%08x)", operation, static_cast<unsigned>(result));
    return false;
}

ETestRunStatus CWasapiOutput::open(std::uint32_t& sample_rate) noexcept
{
    if (m_com || !m_engine.valid())
    {
        return ETestRunStatus::failed;
    }
    const HRESULT apartment = m_system.initialise(nullptr, COINIT_MULTITHREADED);
    if ((apartment != S_FALSE) && !succeeded(apartment, "CoInitializeEx"))
    {
        return ETestRunStatus::failed;
    }
    m_com = true; // S_FALSE also owns one CoUninitialize.

    IMMDeviceEnumerator* enumerator{};
    if (!succeeded(m_system.create(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
        IID_PPV_ARGS(&enumerator)), "CoCreateInstance") || !enumerator)
    {
        return ETestRunStatus::failed;
    }
    IMMDevice* endpoint{};
    const HRESULT found = enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &endpoint);
    enumerator->Release();
    if (found == E_NOTFOUND)
    {
        MV_LOG(info, "Audio: No default WASAPI render endpoint");
        return ETestRunStatus::unavailable;
    }
    if (!succeeded(found, "GetDefaultAudioEndpoint") || !endpoint)
    {
        return ETestRunStatus::failed;
    }
    const HRESULT activated = endpoint->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
        reinterpret_cast<void**>(&m_client));
    endpoint->Release();
    if (!succeeded(activated, "Activate") || !m_client)
    {
        return ETestRunStatus::failed;
    }

    //  Generate at the mix rate. Let shared-mode Initialize negotiate stereo
    //  float channel/sample conversion even for a non-stereo endpoint.
    WAVEFORMATEX* mix{};
    const HRESULT format_result = m_client->GetMixFormat(&mix);
    const DWORD rate = ((format_result == S_OK) && mix) ? mix->nSamplesPerSec : 0u;
    CoTaskMemFree(mix);
    if (!succeeded(format_result, "GetMixFormat") || !rate || (rate > 768000u))
    {
        return ETestRunStatus::failed;
    }
    const WAVEFORMATEX format{ WAVE_FORMAT_IEEE_FLOAT, 2u, rate, (rate << k_frame_shift),
        (1u << k_frame_shift), 32u, 0u };
    constexpr DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM;
    if (!succeeded(m_client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 0, 0, &format, nullptr), "Initialize") ||
        !succeeded(m_client->GetBufferSize(&m_capacity), "GetBufferSize") || !m_capacity)
    {
        return ETestRunStatus::failed;
    }
    m_event = m_system.event(nullptr, FALSE, FALSE, nullptr);
    if (!m_event)
    {
        MV_LOG(error, "Audio: WASAPI event creation failed ({})", static_cast<unsigned>(GetLastError()));
        return ETestRunStatus::failed;
    }
    if (!succeeded(m_client->SetEventHandle(m_event), "SetEventHandle") ||
        !succeeded(m_client->GetService(IID_PPV_ARGS(&m_render)), "GetService") || !m_render)
    {
        return ETestRunStatus::failed;
    }
    sample_rate = rate;
    MV_LOG(info, "Audio: WASAPI default shared stereo float, {} Hz, {} frames", sample_rate, m_capacity);
    return ETestRunStatus::success;
}

bool CWasapiOutput::start(const std::uint64_t end) noexcept
{
    if (!m_render || m_started || !m_submitted || (m_submitted > end))
    {
        return false;
    }
    m_end = end;
    m_started = succeeded(m_client->Start(), "Start");
    return m_started;
}

SPcmProgress CWasapiOutput::progress() const noexcept
{
    return { (m_capacity - m_padding), (m_submitted - m_padding), 0u };
}

bool CWasapiOutput::refresh() noexcept
{
    //  Also service on busy turns and after simultaneous engine/device wakes.
    //  Between our own writes the device can only remove queued frames.
    UINT32 padding{};
    if (!m_started || !succeeded(m_client->GetCurrentPadding(&padding), "GetCurrentPadding"))
    {
        return false;
    }
    if (padding > m_padding)
    {
        MV_LOG(error, "Audio: WASAPI padding {} exceeds queued {}", padding, m_padding);
        return false;
    }
    //  A dry queue is evidence of depletion. It cannot tell us how many
    //  silent frames, if any, the engine presented before the next refill.
    if (!padding && m_padding && (m_submitted < m_end)) ++m_depletions;
    m_padding = padding;
    return true;
}

std::int32_t CWasapiOutput::write(const float* const samples, const std::uint32_t frames) noexcept
{
    if (!m_render || !samples || !frames || (frames > CAudioRun::k_block) || (frames > (m_capacity - m_padding)))
    {
        return -1;
    }
    BYTE* destination{};
    const HRESULT acquired = m_render->GetBuffer(frames, &destination);
    if (m_started && !m_retry && ((acquired == AUDCLNT_E_BUFFER_TOO_LARGE) || (acquired == AUDCLNT_E_BUFFER_ERROR)))
    {
        //  Leave the committed block intact. One delayed retry with new
        //  padding is allowed. A repeat error ends this run.
        m_retry = true;
        return 0;
    }
    if (!succeeded(acquired, "GetBuffer")) return -1;
    if (!destination)
    {
        (void)succeeded(m_render->ReleaseBuffer(0u, 0u), "Discard buffer");
        return -1;
    }
    std::memcpy(destination, samples, (static_cast<std::size_t>(frames) << k_frame_shift));
    if (!succeeded(m_render->ReleaseBuffer(frames, 0u), "ReleaseBuffer"))
    {
        return -1;
    }
    m_retry = false;
    m_submitted += frames;
    m_padding += frames;
    return static_cast<std::int32_t>(frames);
}

modules::EIdleResult CWasapiOutput::wait(const std::uint64_t latest_awake_ns,
    platform::threading::SOwnerWaitDiagnostic& diagnostic) const noexcept
{
    using namespace platform::threading;
    using modules::EIdleResult;
    diagnostic = {};
    if (!m_started) return EIdleResult::engine_only;
    std::uint64_t now{};
    const WaitError clock = query_awake_nanoseconds(now);
    if (clock.code != EWaitError::none)
    {
        diagnostic = SOwnerWaitDiagnostic::clock(clock);
        return EIdleResult::failed;
    }
    if (now >= latest_awake_ns) return EIdleResult::resume;
    const HANDLE handles[]{ m_engine.handle, m_event };
    const DWORD result = WaitForMultipleObjects(2u, handles, FALSE,
        internal::finite_wait_milliseconds(latest_awake_ns - now));
    if ((result == WAIT_OBJECT_0) || (result == (WAIT_OBJECT_0 + 1u)) || (result == WAIT_TIMEOUT))
    {
        //  No work survives this call. Controls may close or replace the
        //  stream before the next service pass inspects current padding.
        return EIdleResult::resume;
    }
    const DWORD error = (result == WAIT_FAILED) ? GetLastError() : ERROR_GEN_FAILURE;
    diagnostic = { EOwnerWaitDomain::win32, EOwnerWaitOperation::wait, (error ? error : ERROR_GEN_FAILURE) };
    return EIdleResult::failed;
}

bool CWasapiOutput::close() noexcept
{
    if (!m_com) return true;
    bool clean = !m_started || succeeded(m_client->Stop(), "Stop");
    if (m_render) m_render->Release();
    if (m_client) m_client->Release();
    if (m_event && !m_system.close_event(m_event))
    {
        MV_LOG(error, "Audio: WASAPI event close failed ({})", static_cast<unsigned>(GetLastError()));
        clean = false;
    }
    m_system.uninitialise();
    if (m_started)
    {
        MV_LOG(info, "Audio: WASAPI submitted {}, consumed {}, pre-tail depletions {}",
            m_submitted, (m_submitted - m_padding), m_depletions);
    }
    m_render = nullptr;
    m_client = nullptr;
    m_event = nullptr;
    m_capacity = m_padding = 0u;
    m_submitted = m_end = m_depletions = 0u;
    m_com = m_started = m_retry = false;
    return clean;
}

}   //  namespace audio
#endif
