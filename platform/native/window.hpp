
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    window.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    04 Nov 26
//
//  Defines native window storage and the private create/dispatch/destroy adapter
//  shared by the Platform runtime, native backends and deterministic tests.

#pragma once

#include "framework/platform/window.hpp"
#include "framework/services/service_protocol.hpp"
#include "native/desktop.hpp"
#include "containers/ByteBuffers.hpp"
#include "platform/threading/owner_wait.hpp"

namespace platform::runtime { class CPlatformRuntime; }

namespace platform::native
{

enum class EWindowDomain : std::uint32_t { platform, win32, connection, protocol, poll_events };

enum class EWindowOperation : std::uint32_t
{
    none, create, dispatch, destroy, wait_source, establish, budget, callback, connect, map, identity, geometry
};

enum class EDesktopAttachment { idle, preparing, complete, retiring };

enum class ECaptureOperation { idle, acquire, acquiring, held, release, releasing, failed };

struct SWindowBackend;

//  The adapter owns these native references. The runtime retains this record
//  through every native call, including partial creation and destruction failure.
struct SWindow
{
    runtime::CPlatformRuntime* runtime{ nullptr };
    SWindowBackend* backend{};
    CByteBuffer storage;
    windows::SCreationResult creation;
    windows::ENativeWindow kind{ windows::ENativeWindow::windows };
    windows::SX11Window x11;
    std::uintptr_t handle{ 0u }, instance{ 0u };
    std::uint32_t class_atom{ 0u }, error{ 0u };
    bool timer{ false }, cancelling{ false }, destroying{ false }, established{ false };
    //  A pending reply alone is not runnable. Optional deadlines are absolute
    //  awake times. The runtime supplies the remaining eligible acquisition time.
    bool work_pending{};
    std::uint64_t wake_at_ns{ UINT64_MAX }, remaining_ns{};
    EWindowDomain domain{ EWindowDomain::platform };
    EWindowOperation operation{};
    threading::SOwnerWaitSource wait_source;
    SDesktop desktop;
    EDesktopAttachment attachment{};
    ECaptureOperation capture{};
    bool desktop_waiting{};
    services::EServiceStatus desktop_status{};
    [[nodiscard]] bool live() const noexcept { return backend || handle || class_atom; }
};

struct SWindowAdapter
{
    //  Success starts the lifetime. Set established only after confirmation,
    //  either in create or in a later dispatch. Destroy owns partial state too.
    services::EServiceStatus(*create)(SWindow& window) noexcept{ nullptr };
    bool(*dispatch)(SWindow& window, const std::uint64_t budget_ns) noexcept{ nullptr };
    bool(*destroy)(SWindow& window) noexcept{ nullptr };
    //  Optional desktop backend. A false result never authorises capture.
    bool(*capture)(SWindow& window, const bool acquire) noexcept{ nullptr };
    //  Optional nonblocking readiness check. Entering an idle restriction
    //  would itself notify subscribers and wake Host for another turn.
    bool(*readable)(const SWindow& window) noexcept{ nullptr };
    //  Dispatch completes preparation and retirement on the window stream.
    bool deferred_desktop{}, deferred_capture{};
};

[[nodiscard]] const SWindowAdapter& window_adapter() noexcept;

}   //  namespace platform::native
