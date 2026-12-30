
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    miniaudio_adapter.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    31 Oct 26
//
//  Pinned miniaudio implementation, compiled once into Audio only.

#include "platform/platform_defines.hpp"
#if !MV_PLATFORM_WINDOWS
#include "framework/communications/module_tests.hpp"
#include "framework/module/module_messages.hpp"
#include "miniaudio_adapter.hpp"
#include "vendor_allocator.hpp"

#define MA_NO_NULL
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#define MA_NO_GENERATION
#define MINIAUDIO_IMPLEMENTATION
#include "external/miniaudio/miniaudio.h"

namespace audio
{
#include "miniaudio_context.inl"

struct CMiniaudioOutput::SState
{
    explicit SState(memory::CMemoryContext& context_memory) noexcept : memory{ context_memory } {}

    memory::CMemoryContext& memory;
    CPcmQueue queue;
    ma_log log{};
    ma_context context{};
    SContextLifetime context_lifetime;
    ma_device device{};
    bool log_ready{ false };
    decltype(ma_backend_callbacks::onDeviceInit) backend_init{ nullptr };
    bool backend_device_ready{ false };
    bool device_ready{ false };
    bool started{ false };
    std::atomic<std::uint32_t> stopping{ 0u };
    std::atomic<std::uint32_t> allocation_failed{ 0u };
    std::atomic<std::uint32_t> terminal_notification{ 0u };
    void* probe_allocation{ nullptr };

    static void* allocate(const std::size_t bytes, void* const context) noexcept
    {
        SState& state = *static_cast<SState*>(context);
        void* const result = vendor_allocate(bytes, state.memory);
        if (!result && (bytes != 0u))
        {
            state.allocation_failed.store(1u, std::memory_order_release);
        }
        return result;
    }
    static void* reallocate(void* const block, const std::size_t bytes, void* const context) noexcept
    {
        SState& state = *static_cast<SState*>(context);
        void* const result = vendor_reallocate(block, bytes, state.memory);
        if (!result && (bytes != 0u))
        {
            state.allocation_failed.store(1u, std::memory_order_release);
        }
        return result;
    }
    static void free(void* const block, void* const context) noexcept
    {
        vendor_free(block, static_cast<SState*>(context)->memory);
    }

    //  miniaudio 0.11.25 (David Reid, MIT No Attribution). The pinned
    //  ma_device_init has acquired its lock and all three events here.
    //  See tests/audio/check_vendor.py before changing this playback path.
    static ma_result initialise_backend(ma_device* const output, const ma_device_config* const config,
        ma_device_descriptor* const playback, ma_device_descriptor* const capture) noexcept
    {
        SState& state = *static_cast<SState*>(output->pUserData);
        const ma_result result = state.backend_init(output, config, playback, capture);
        if (result == MA_SUCCESS)
        {
            state.backend_device_ready = true;
        }
        else
        {
            //  On backend rejection the caller releases only start, wake and lock.
            ma_event_uninit(&output->stopEvent);
            if (state.context_lifetime.probe) ++state.context_lifetime.probe->rejected_stop_releases;
        }
        return result;
    }

    //  After backend success, failed playback setup has no worker to join.
    //  ma_device_uninit returns early while the device is still uninitialized.
    ma_result release_incomplete_device() noexcept
    {
        ma_result result = MA_SUCCESS;
        if (context.callbacks.onDeviceUninit)
        {
            result = context.callbacks.onDeviceUninit(&device);
        }
        ma_event_uninit(&device.stopEvent);
        ma_event_uninit(&device.startEvent);
        ma_event_uninit(&device.wakeupEvent);
        ma_mutex_uninit(&device.startStopLock);
        //  ma_data_converter_init frees its own heap on failure and sets
        //  _ownsHeap only after successful construction, even for zero bytes.
        if (device.playback.converter._ownsHeap)
        {
            ma_data_converter_uninit(&device.playback.converter, &context.allocationCallbacks);
        }
        ma_free(device.playback.pInputCache, &context.allocationCallbacks);
        ma_free(device.playback.pIntermediaryBuffer, &context.allocationCallbacks);
        return result;
    }

    //  Device-free backend for private ownership tests. Exercise miniaudio's
    //  real enumeration, conversion and buffering with no native output.
    static ma_result cleanup_guard_uninit(ma_context* const context) noexcept
    {
        SState& state = *static_cast<SState*>(context->pUserData);
        ma_free(state.probe_allocation, &context->allocationCallbacks);
        state.probe_allocation = nullptr;
        return MA_SUCCESS;
    }
    static ma_result cleanup_guard(ma_context* const context, const ma_context_config* const, ma_backend_callbacks* const callbacks) noexcept
    {
        SState& state = *static_cast<SState*>(context->pUserData);
        state.probe_allocation = ma_malloc(32u, &context->allocationCallbacks);
        if (!state.probe_allocation)
        {
            return MA_OUT_OF_MEMORY;
        }
        callbacks->onContextUninit = &cleanup_guard_uninit;
        callbacks->onContextEnumerateDevices = [](ma_context* const owner, const ma_enum_devices_callback_proc visit,
            void* const user) noexcept
        {
            const ma_device_info info{};
            visit(owner, ma_device_type_playback, &info, user);
            return MA_SUCCESS;
        };
        callbacks->onDeviceInit = [](ma_device* const output, const ma_device_config* const,
            ma_device_descriptor* const playback, ma_device_descriptor* const) noexcept
        {
            SContextProbe& probe = *static_cast<SState*>(output->pUserData)->context_lifetime.probe;
            ++probe.device_attempts;
            if (probe.reject_device) return MA_NO_DEVICE;
            playback->sampleRate = 44100u;
            playback->periodSizeInFrames = 256u;
            return MA_SUCCESS;
        };
        callbacks->onDeviceUninit = [](ma_device* const output) noexcept
        {
            ++static_cast<SState*>(output->pUserData)->context_lifetime.probe->device_releases;
            return MA_SUCCESS;
        };
        callbacks->onDeviceStart = [](ma_device* const output) noexcept
        {
            float frame[2];
            output->onData(output, frame, nullptr, 1u);
            return MA_SUCCESS;
        };
        callbacks->onDeviceStop = [](ma_device* const output) noexcept
        {
            SState& owner = *static_cast<SState*>(output->pUserData);
            float frame[2]{ 1.0f, 1.0f };
            output->onData(output, frame, nullptr, 1u);
            owner.context_lifetime.probe->stopped_silently =
                (frame[0] == 0.0f) && (frame[1] == 0.0f) && (owner.queue.consumed() == 1u);
            return MA_SUCCESS;
        };
        if (state.context_lifetime.probe->require_worker)
        {
            //  Select the synchronous setup path to fail its thread proxy allocation.
            callbacks->onDeviceDataLoop = [](ma_device* const) noexcept { return MA_SUCCESS; };
        }
        return MA_SUCCESS;
    }

    static void data(ma_device* const device, void* const output, const void* const, const ma_uint32 frames) noexcept
    {
        SState& state = *static_cast<SState*>(device->pUserData);
        if (state.stopping.load(std::memory_order_acquire))
        {
            ma_silence_pcm_frames(output, frames, ma_format_f32, 2u);
            return;
        }
        state.queue.consume(static_cast<float*>(output), frames);
    }
    static void notification(const ma_device_notification* const notice) noexcept
    {
        auto& state = *static_cast<SState*>(notice->pDevice->pUserData);
        if ((notice->type == ma_device_notification_type_interruption_began) ||
            (notice->type == ma_device_notification_type_rerouted) ||
            ((notice->type == ma_device_notification_type_stopped) && (state.stopping.load(std::memory_order_acquire) == 0u)))
        {
            state.terminal_notification.store((static_cast<std::uint32_t>(notice->type) + 1u), std::memory_order_release);
        }
    }
};

CMiniaudioOutput::CMiniaudioOutput(memory::CMemoryContext& memory) noexcept
    : m_memory{ memory }, m_state{ memory }
{
}

CMiniaudioOutput::~CMiniaudioOutput() noexcept { (void)close(); }

modules::ETestRunStatus CMiniaudioOutput::open(std::uint32_t& sample_rate) noexcept
{
    return open(sample_rate, nullptr);
}

modules::ETestRunStatus CMiniaudioOutput::open(std::uint32_t& sample_rate, SContextProbe* const probe) noexcept
{
    //  Once published to miniaudio the state cannot be replaced until close().
    if (!m_state.is_empty() || !m_state.emplace(m_memory))
    {
        return modules::ETestRunStatus::failed;
    }
    SState& state = *m_state;
    state.context_lifetime.probe = probe;
    ma_context_config config = ma_context_config_init();
    config.pUserData = &state;
    config.allocationCallbacks = { &state, &SState::allocate, &SState::reallocate, &SState::free };
    if (ma_log_init(&config.allocationCallbacks, &state.log) != MA_SUCCESS)
    {
        return modules::ETestRunStatus::failed;
    }
    state.log_ready = true;
    config.pLog = &state.log;
    config.custom.onContextInit = probe ? &SState::cleanup_guard : nullptr;
    //  Default backend order, with the null backend compiled out. The owned
    //  log uses these allocation callbacks; no engine log hook runs
    //  on a vendor thread. Native OS/driver allocations retain native ownership.
    const ma_backend guard = ma_backend_custom;
    ma_result result = initialise_context((probe ? &guard : nullptr), (probe ? 1u : 0u),
        &config, &state.context, state.context_lifetime);
    if (result != MA_SUCCESS)
    {
        MV_LOG(info, "Audio: Context initialisation returned {}", static_cast<int>(result));
        return modules::ETestRunStatus::failed;
    }
    ma_uint32 playback_count = 0u;
    result = ma_context_get_devices(&state.context, nullptr, &playback_count, nullptr, nullptr);
    if ((result != MA_SUCCESS) || (state.allocation_failed.load(std::memory_order_acquire) != 0u))
    {
        MV_LOG(info, "Audio: Device enumeration failed ({})", static_cast<int>(result));
        return modules::ETestRunStatus::failed;
    }
    if (playback_count == 0u)
    {
        MV_LOG(info, "Audio: No real playback device enumerated");
        return modules::ETestRunStatus::unavailable;
    }
    ma_device_config device_config = ma_device_config_init(ma_device_type_playback);
    device_config.playback.format = ma_format_f32;
    device_config.playback.channels = 2u;
    device_config.sampleRate = 48000u;
    device_config.dataCallback = &SState::data;
    device_config.notificationCallback = &SState::notification;
    device_config.pUserData = &state;
    state.backend_init = state.context.callbacks.onDeviceInit;
    if (state.backend_init)
    {
        state.context.callbacks.onDeviceInit = &SState::initialise_backend;
    }
    result = ma_device_init(&state.context, &device_config, &state.device);
    state.context.callbacks.onDeviceInit = state.backend_init;
    if (result != MA_SUCCESS)
    {
        MV_LOG(info, "Audio: Device initialisation returned {}", static_cast<int>(result));
        return ((result == MA_NO_DEVICE) && (state.allocation_failed.load(std::memory_order_acquire) == 0u)) ?
            modules::ETestRunStatus::unavailable : modules::ETestRunStatus::failed;
    }
    state.device_ready = true;
    if (!refresh())
    {
        return modules::ETestRunStatus::failed;
    }
    sample_rate = state.device.sampleRate;
    if (!probe)
    {
        MV_LOG_RICH(info, "Audio: Real backend %s, output %s, callback rate %u", ma_get_backend_name(state.context.backend),
            state.device.playback.name, state.device.sampleRate);
    }
    return modules::ETestRunStatus::success;
}

SPcmProgress CMiniaudioOutput::progress() const noexcept
{
    return m_state->queue.progress();
}

std::int32_t CMiniaudioOutput::write(const float* const samples, const std::uint32_t frames) noexcept
{
    return static_cast<std::int32_t>(m_state->queue.write(samples, frames));
}

bool CMiniaudioOutput::start(const std::uint64_t end) noexcept
{
    m_state->queue.start(end);
    const ma_result result = ma_device_start(&m_state->device);
    m_state->started = (result == MA_SUCCESS);
    if (!m_state->started)
    {
        MV_LOG(error, "Audio: Device start failed ({})", static_cast<int>(result));
    }
    return m_state->started;
}

bool CMiniaudioOutput::close() noexcept
{
    if (m_state.is_empty()) return true;
    m_state->stopping.store(1u, std::memory_order_release);
    bool success = true;
    if (m_state->device_ready)
    {
        if (m_state->started)
        {
            const ma_result result = ma_device_stop(&m_state->device);
            success = result == MA_SUCCESS;
            if (!success)
            {
                MV_LOG(error, "Audio: Device stop failed ({})", static_cast<int>(result));
            }
        }
        //  uninit joins vendor execution even when start/stop failed.
        ma_device_uninit(&m_state->device);
    }
    else if (m_state->backend_device_ready)
    {
        const ma_result result = m_state->release_incomplete_device();
        if (result != MA_SUCCESS)
        {
            MV_LOG(error, "Audio: Partial device teardown failed ({})", static_cast<int>(result));
            success = false;
        }
    }
    const ma_result released = release_context(m_state->context, m_state->context_lifetime);
    if (released != MA_SUCCESS)
    {
        MV_LOG(error, "Audio: Context teardown failed ({})", static_cast<int>(released));
        success = false;
    }
    if (m_state->log_ready) ma_log_uninit(&m_state->log);
    if (m_state->allocation_failed.load(std::memory_order_acquire) != 0u)
    {
        MV_LOG(error, "Audio: Vendor allocation failed");
        success = false;
    }
    const auto terminal = m_state->terminal_notification.load(std::memory_order_acquire);
    if (terminal != 0u)
    {
        MV_LOG(error, "Audio: Unexpected device notification ({})", (terminal - 1u));
        success = false;
    }
    m_state.reset();
    return success;
}

bool CMiniaudioOutput::refresh() noexcept
{
    return (m_state->terminal_notification.load(std::memory_order_acquire) == 0u) &&
        (m_state->allocation_failed.load(std::memory_order_acquire) == 0u);
}
}   //  namespace audio
#endif
