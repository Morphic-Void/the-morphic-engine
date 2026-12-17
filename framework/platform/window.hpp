
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    window.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    04 Nov 26
//
//  Defines Platform's window service commands, request payloads and immutable
//  borrowed descriptors, including native handles and access to published state.

#pragma once

#include "window_state.hpp"
#include "framework/services/service_notifications.hpp"

namespace platform::windows
{

//==============================================================================
//  Window commands and responses
//==============================================================================

inline constexpr services::SServiceContract k_window_contract{ 1u, 1u };
enum class EWindowCommand : std::uint16_t
{
    create_window = 16u, acquire_window = 17u, request_close = 19u,
    answer_close = 20u, window_ready = 22u,
    acquire_availability = 23u, availability_ready = 24u
};

struct SWindowToken { std::uint64_t value{ 0u }; };

struct SCreateWindowV1
{
    std::uint32_t size{ sizeof(SCreateWindowV1) }, version{ 1u };
    EWindowMode mode{ EWindowMode::windowed };
    std::uint32_t interests{ k_all_interests };

    [[nodiscard]] bool is_valid() const noexcept
    {
        return (size == sizeof(SCreateWindowV1)) && (version == 1u) && !(interests & ~k_all_interests) &&
            ((mode == EWindowMode::windowed) || (mode == EWindowMode::fullscreen_windowed));
    }
};
static_assert(sizeof(SCreateWindowV1) == 16u);

struct SAcquireWindowV1
{
    SWindowToken window;
    std::uint32_t size{ sizeof(SAcquireWindowV1) }, version{ 1u };
    std::uint32_t interests{ k_all_interests }, reserved{};

    [[nodiscard]] bool is_valid() const noexcept
    {
        return (size == sizeof(SAcquireWindowV1)) && (version == 1u) && !(interests & ~k_all_interests) && !reserved;
    }
};
static_assert(sizeof(SAcquireWindowV1) == 24u);

struct SWindowRequest { SWindowToken window; };

struct SAnswerClose
{
    SWindowToken window;
    std::uint64_t close_request{ 0u };
    std::uint32_t accept{ 0u }, reserved{ 0u };
};

struct SWindowReady
{
    SWindowToken window;
    services::SServiceBorrow borrow;
    services::SNotificationRegistration registration;
};

//==============================================================================
//  Window availability notifications and view
//==============================================================================

struct SWindowAvailabilityReady
{
    services::SServiceBorrow borrow;
    services::SNotificationRegistration registration;
    services::SServiceRequestId acquisition;
};

struct SWindowAvailabilityViewV1
{
    std::uint32_t size{ sizeof(SWindowAvailabilityViewV1) }, version{ 1u };
    modules::SModuleInstance provider, consumer;
    const CWindowAvailabilityPublication* state{};
#if UINTPTR_MAX == UINT32_MAX
    std::uint32_t reserved{};
#endif

    [[nodiscard]] bool is_valid() const noexcept
    {
        return (size == sizeof(SWindowAvailabilityViewV1)) && (version == 1u) &&
            provider.value && consumer.value && state
#if UINTPTR_MAX == UINT32_MAX
            && !reserved
#endif
            ;
    }
};

//==============================================================================
//  Native window access
//==============================================================================

enum class ENativeWindow : std::uint32_t { windows = 1u, x11 = 2u };

struct SCreationResult
{
    EWindowMode requested{ EWindowMode::windowed }, established{ EWindowMode::windowed };
    std::uint32_t fallback{};

    [[nodiscard]] bool is_valid() const noexcept
    {
        return ((requested == EWindowMode::windowed) || (requested == EWindowMode::fullscreen_windowed)) &&
            ((established == requested) || (established == EWindowMode::windowed)) &&
            (fallback == (requested != established));
    }
};

struct SX11Window
{
    const char* display{};
    std::uint32_t length{}, screen{}, root{}, client{}, visual{};
    std::uint32_t identity[4]{};

    [[nodiscard]] bool identified() const noexcept
    {
        return identity[0] || identity[1] || identity[2] || identity[3];
    }
};

struct SWindowViewV1
{
    [[nodiscard]] bool is_valid() const noexcept;
    std::uint32_t size{ sizeof(SWindowViewV1) }, version{ 1u };
    ENativeWindow kind{ ENativeWindow::windows };
    std::uint32_t controller{ 0u };
    modules::SModuleInstance provider;
    SWindowToken window;
    SCreationResult creation;
    SX11Window x11;
    std::uintptr_t native_window{ 0u }, native_instance{ 0u };
    const CWindowPublication* state{ nullptr };
};

inline bool SWindowViewV1::is_valid() const noexcept
{
    if ((size != sizeof(SWindowViewV1)) || (version != 1u) || (controller > 1u) ||
        !provider.value || !window.value || !state || !creation.is_valid())
    {
        return false;
    }
    if (kind == ENativeWindow::windows)
    {
        return native_window && native_instance && !x11.display && !x11.length && !x11.screen &&
            !x11.root && !x11.client && !x11.visual && !x11.identified();
    }
    return (kind == ENativeWindow::x11) && !native_window && !native_instance && x11.display &&
        x11.length && (std::strlen(x11.display) == x11.length) && (x11.screen <= INT32_MAX) &&
        x11.root && x11.client && (x11.root != x11.client) && x11.visual && x11.identified();
}
static_assert(sizeof(SWindowViewV1) == ((sizeof(void*) == 8u) ? 120u : 96u));

static_assert((sizeof(SAnswerClose) == 24u) && (sizeof(SWindowReady) == 24u));
static_assert(std::is_trivially_copyable_v<SWindowViewV1>);
static_assert(sizeof(SWindowAvailabilityReady) == 24u);
static_assert(sizeof(SWindowAvailabilityViewV1) == 32u);
static_assert(std::is_trivially_copyable_v<SWindowAvailabilityViewV1>);

}   //  namespace platform::windows
