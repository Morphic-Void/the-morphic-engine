
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    controllers.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    09 Nov 26
//
//  Private, injectable controller acquisition interface; no vendor types escape.

#pragma once

#include "native/controller_types.hpp"
#include "containers/TInstance.hpp"
#include "platform/threading/awake_clock.hpp"
#if MV_PLATFORM_WINDOWS
#include "native/windows/gameinput_state.hpp"
#endif

namespace platform::runtime { class CPlatformRuntime; }

namespace platform::native
{

#if MV_PLATFORM_LINUX
struct SEvdev;
#endif

//  Request identity remains meaningful while successive baselines are pending.
//  Connection tokens span pipe reuse, generations span reassignment and context
//  changes, and loss can advance even behind an existing ingress barrier.
struct SControllerRequest
{
    std::uint64_t connection{}, generation{}, loss{};
    bool blocked{};
};

struct SControllers
{
    runtime::CPlatformRuntime* runtime{};
    platform::threading::SAwakeClock clock;
    void* state{}; //  Non-owning adapter context; synthetic adapters may borrow it.
    SControllerRequest request;
    std::uint64_t slice_start{}, slice_budget{};
#if MV_PLATFORM_WINDOWS
    TInstance<SGameInput> gameinput;
#elif MV_PLATFORM_LINUX
    SControllers() noexcept;
    ~SControllers() noexcept;
    TInstance<SEvdev> evdev;
#endif
    std::uint32_t error{};
    bool work_pending{};
};

struct SControllerAdapter
{
    bool (*initialise)(SControllers&) noexcept{};
    void (*dispatch)(SControllers&, const std::uint64_t) noexcept{};
    EControllerRead (*read)(SControllers&, const std::uint64_t, const bool, SControllerReading&) noexcept{};
    bool (*destroy)(SControllers&) noexcept{};
    //  Synchronous aggregate eligibility changes, including loss and return
    //  between pumps. An absent hook needs no native recovery fence.
    void (*eligibility)(SControllers&, const bool) noexcept{};
    //  A reading can leave more reports buffered without a new wake.
    bool recheck_after_mapping{};
};

[[nodiscard]] const SControllerAdapter& controller_adapter() noexcept;

}   //  namespace platform::native
