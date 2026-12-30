
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    host_execution_context.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    03 Nov 26
//
//  Immutable borrowed execution facilities installed before exact-client startup.

#pragma once

#include "foundation/platform/platform_defines.hpp"
#include "framework/module/host_restriction.hpp"
#include "framework/services/service_protocol.hpp"
#include "foundation/threading/CNotification.hpp"
#include "foundation/threading/CThreadControlState.hpp"

namespace modules
{

struct SHostRestrictionSubscription { std::uint64_t value{ 0u }; };

struct SHostStopEndpoint
{
    std::atomic<std::uint32_t>* requested{ nullptr };
    platform::threading::SWakeEndpoint wake;
    const threading::CThreadControlState* control{ nullptr };
    [[nodiscard]] bool request() const noexcept
    {
        if (!requested || (control && control->in_idle_callback()))
        {
            return false;
        }
        requested->store(1u, std::memory_order_release);
        return !wake.is_valid() || wake.signal();
    }
};

enum class EMaintenanceStatus : std::uint32_t { success, invalid_context, reentrant, failed };

struct SHostMaintenanceResult
{
    EMaintenanceStatus status{ EMaintenanceStatus::invalid_context };
    std::uint32_t operations{ 0u };
    std::uint32_t continuation{ 0u };
    std::uint32_t capacity_pressure{ 0u };
    std::uint32_t shutdown_requested{ 0u };
    std::uint32_t cancel_native{ 0u };
};

struct SHostExecutionContext
{
    SModuleInstance instance;
    services::SClientToken client;
    SHostRestrictionSubscription subscription;
    SHostRestrictionReader restriction;
    threading::SNotificationReader notification;
    SHostStopEndpoint stop;
    void* native_context{ nullptr };
    SRestrictionEnterResult(MV_STD_ABI_CALL* enter_restriction)(void* const, const SRestrictionReason) noexcept{ nullptr };
    ERestrictionStatus(MV_STD_ABI_CALL* leave_restriction)(void* const, const SRestrictionScope) noexcept{ nullptr };
    SHostMaintenanceResult(MV_STD_ABI_CALL* maintain_host)(void* const) noexcept{ nullptr };
};


}   //  namespace modules
