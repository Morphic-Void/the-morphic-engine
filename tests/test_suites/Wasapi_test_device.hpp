
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    Wasapi_test_device.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    30 Dec 26
//
//  Scripted SDK interfaces with a real auto-reset event and no endpoint access.

#pragma once
#include "executive/runtime/audio_generator.hpp"
#include "audio/runtime/wasapi_output.hpp"
#include <algorithm>
#include <array>

namespace tests
{

struct SWasapiDevice final : IMMDeviceEnumerator, IMMDevice, IAudioClient, IAudioRenderClient
{
    enum class EFault
    {
        none, apartment, enumeration, absent, lookup, activate, format, rate, initialise,
        capacity, empty, event, bind, service, acquire, null_buffer, release, start, padding,
        excess, retry, stop, close
    };

    static inline thread_local SWasapiDevice* current{};
    ~SWasapiDevice() { if (current == this) current = nullptr; }
    EFault fault{};
    UINT32 rate{ 44100u }, capacity{ 3001u }, padding{}, borrowed{}, prime{};
    unsigned refs{}, apartments{}, uninitialised{}, starts{}, stops{}, gets{}, releases{}, reads{};
    bool valid{ true }, running{}, verify_samples{ true };
    HANDLE event{};
    std::uint64_t submitted{};
    executive::CAudioGenerator reference;
    std::array<float, audio::CAudioRun::k_block << 1u> packet{}, expected{};

    [[nodiscard]] audio::SWasapiSystem system() noexcept
    {
        current = this;
        return { &initialise, &uninitialise, &create, &make_event, &close_event };
    }

    [[nodiscard]] bool clean() const noexcept
    {
        return valid && !refs && !running && !borrowed && (apartments == uninitialised) && (starts == stops);
    }

    static HRESULT WINAPI initialise(void* const, const DWORD model) noexcept
    {
        SWasapiDevice& s = *current;
        if (s.fault == EFault::apartment)
        {
            return RPC_E_CHANGED_MODE;
        }
        s.valid = s.clean() && (model == COINIT_MULTITHREADED);
        ++s.apartments;
        s.event = nullptr;
        s.padding = 0u;
        s.submitted = 0u;
        return (s.apartments == 1u) ? S_OK : S_FALSE;
    }

    static void WINAPI uninitialise() noexcept
    {
        SWasapiDevice& s = *current;
        s.valid = s.valid && !s.refs && !s.event;
        ++s.uninitialised;
    }

    static BOOL WINAPI close_event(const HANDLE handle) noexcept
    {
        SWasapiDevice& s = *current;
        s.valid = s.valid && !s.refs && s.event && (s.event == handle);
        s.event = nullptr;
        if (!CloseHandle(handle)) return FALSE;
        if (s.fault == EFault::close)
        {
            SetLastError(ERROR_GEN_FAILURE);
            return FALSE;
        }
        return TRUE;
    }

    static HRESULT WINAPI create(REFCLSID cls, LPUNKNOWN const outer, const DWORD, REFIID id, void** const result) noexcept
    {
        SWasapiDevice& s = *current;
        s.valid = s.valid && (cls == __uuidof(MMDeviceEnumerator)) && !outer && (id == __uuidof(IMMDeviceEnumerator));
        if (s.fault == EFault::enumeration)
        {
            return E_NOTFOUND; // Only endpoint lookup may classify absence.
        }
        *result = static_cast<IMMDeviceEnumerator*>(&s);
        s.AddRef();
        return S_OK;
    }

    static HANDLE WINAPI make_event(LPSECURITY_ATTRIBUTES const, const BOOL manual, const BOOL set, LPCWSTR const name) noexcept
    {
        SWasapiDevice& s = *current;
        if (s.fault == EFault::event)
        {
            SetLastError(ERROR_NOT_ENOUGH_MEMORY);
            return nullptr;
        }
        s.valid = s.valid && !manual && !set && !name;
        s.event = CreateEventW(nullptr, manual, set, name);
        return s.event;
    }

    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        valid = valid && refs && !running && !borrowed;
        return --refs;
    }

    HRESULT STDMETHODCALLTYPE GetDefaultAudioEndpoint(const EDataFlow flow, const ERole role, IMMDevice** const result) override
    {
        valid = valid && (flow == eRender) && (role == eConsole);
        if (fault == EFault::absent) return E_NOTFOUND;
        if (fault == EFault::lookup) return E_ACCESSDENIED;
        *result = this;
        AddRef();
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Activate(REFIID id, const DWORD, PROPVARIANT* const, void** const result) override
    {
        if (fault == EFault::activate) return E_FAIL;
        valid = valid && (id == __uuidof(IAudioClient));
        *result = static_cast<IAudioClient*>(this);
        AddRef();
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetMixFormat(WAVEFORMATEX** const result) override
    {
        if (fault == EFault::format) return E_FAIL;
        *result = static_cast<WAVEFORMATEX*>(CoTaskMemAlloc(sizeof(WAVEFORMATEX)));
        if (!*result) return E_OUTOFMEMORY;
        **result = { WAVE_FORMAT_PCM, 6u, rate, (rate * 12u), 12u, 16u, 0u };
        if (fault == EFault::rate) (*result)->nSamplesPerSec = 0u;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Initialize(const AUDCLNT_SHAREMODE mode, const DWORD flags, const REFERENCE_TIME duration,
        const REFERENCE_TIME period, const WAVEFORMATEX* const format, LPCGUID const) override
    {
        valid = valid && (mode == AUDCLNT_SHAREMODE_SHARED) && !duration && !period &&
            (flags == (AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM)) &&
            (format->wFormatTag == WAVE_FORMAT_IEEE_FLOAT) && (format->nSamplesPerSec == rate) &&
            (format->nChannels == 2u) && (format->wBitsPerSample == 32u) && (format->nBlockAlign == 8u) &&
            (format->nAvgBytesPerSec == (rate << 3u)) && !format->cbSize && reference.reset(rate);
        return (fault == EFault::initialise) ? AUDCLNT_E_UNSUPPORTED_FORMAT : S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetBufferSize(UINT32* const result) override
    {
        *result = (fault == EFault::empty) ? 0u : capacity;
        return (fault == EFault::capacity) ? E_FAIL : S_OK;
    }

    HRESULT STDMETHODCALLTYPE SetEventHandle(const HANDLE handle) override
    {
        valid = valid && event && (handle == event);
        return (fault == EFault::bind) ? E_FAIL : S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetService(REFIID id, void** const result) override
    {
        if (fault == EFault::service) return E_FAIL;
        valid = valid && (id == __uuidof(IAudioRenderClient));
        *result = static_cast<IAudioRenderClient*>(this);
        AddRef();
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Start() override
    {
        if (fault == EFault::start) return E_FAIL;
        valid = valid && !running && !borrowed && padding && (refs == 2u);
        prime = padding;
        running = true;
        ++starts;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Stop() override
    {
        valid = valid && running && !borrowed && (refs == 2u);
        running = false;
        ++stops;
        return (fault == EFault::stop) ? E_FAIL : S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetCurrentPadding(UINT32* const result) override
    {
        ++reads;
        valid = valid && running && !borrowed;
        *result = (fault == EFault::excess) ? (capacity + 1u) : padding;
        return (fault == EFault::padding) ? AUDCLNT_E_DEVICE_INVALIDATED : S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetBuffer(const UINT32 count, BYTE** const data) override
    {
        ++gets;
        if (!count || borrowed || (count > audio::CAudioRun::k_block) || (count > (capacity - padding)))
        {
            valid = false;
            return E_INVALIDARG;
        }
        if (fault == EFault::acquire) return E_FAIL;
        if (fault == EFault::retry)
        {
            return AUDCLNT_E_BUFFER_TOO_LARGE;
        }
        borrowed = count;
        *data = (fault == EFault::null_buffer) ? nullptr : reinterpret_cast<BYTE*>(packet.data());
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE ReleaseBuffer(const UINT32 count, const DWORD flags) override
    {
        ++releases;
        valid = valid && borrowed && !flags && (count == ((fault == EFault::null_buffer) ? 0u : borrowed));
        borrowed = 0u;
        if (fault == EFault::release) return E_FAIL;
        if (!valid) return E_INVALIDARG;
        if (verify_samples)
        {
            reference.fill(expected.data(), count);
            valid = std::equal(packet.begin(), (packet.begin() + (count << 1u)), expected.begin());
        }
        padding += count;
        submitted += count;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** const) override { return E_NOINTERFACE; }
    HRESULT STDMETHODCALLTYPE EnumAudioEndpoints(const EDataFlow, const DWORD, IMMDeviceCollection** const) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetDevice(LPCWSTR const, IMMDevice** const) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE RegisterEndpointNotificationCallback(IMMNotificationClient* const) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE UnregisterEndpointNotificationCallback(IMMNotificationClient* const) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE OpenPropertyStore(const DWORD, IPropertyStore** const) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetId(LPWSTR* const) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetState(DWORD* const) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetStreamLatency(REFERENCE_TIME* const) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE IsFormatSupported(const AUDCLNT_SHAREMODE, const WAVEFORMATEX* const, WAVEFORMATEX** const) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetDevicePeriod(REFERENCE_TIME* const, REFERENCE_TIME* const) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Reset() override { return E_NOTIMPL; }
};

}   //  namespace tests
