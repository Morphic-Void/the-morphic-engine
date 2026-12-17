
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    window_record.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    04 Nov 26
//
//  Defines the owned window record and each borrowed use's descriptor,
//  notification registration, readiness budget and retirement state.

#pragma once

#include "framework/platform/window.hpp"
#include "native/window.hpp"
#include "framework/module/host_eligible_budget.hpp"

namespace platform::runtime
{

struct SWindowFailure
{
    native::EWindowDomain domain{};
    services::EServiceStatus reason{ services::EServiceStatus::success };
    std::uint32_t code{};
    native::EWindowOperation operation{};
};

struct SWindowRecord
{
    [[nodiscard]] bool request_close() noexcept;
    [[nodiscard]] services::EServiceStatus answer_close(const windows::SAnswerClose& answer) noexcept;
    void close(const std::uint32_t failure = 0u) noexcept;
    void observe(const windows::SWindowObservation& observation) noexcept;
    [[nodiscard]] std::uint32_t changes(const windows::SWindowSnapshot& previous) const noexcept;

    windows::SWindowToken token;
    native::SWindow native;
    windows::SWindowSnapshot snapshot, published;
    windows::CWindowPublication publication;
    SWindowFailure failure;
    threading::SOwnerWaitSource source;
    std::int32_t creator{ -1 };
    bool confirmed{}, result_pending{}, destruction_failed{};

    [[nodiscard]] bool dispatchable() const noexcept
    {
        return token.value && !result_pending && !destruction_failed && (failure.operation == native::EWindowOperation::none) &&
            (confirmed || (snapshot.phase != windows::EWindowPhase::closing));
    }
};

struct SWindowUse
{
    explicit SWindowUse(const platform::threading::SAwakeClock clock) noexcept : budget{ clock } {}
    windows::SWindowViewV1 view;
    std::uint32_t interests{ windows::k_all_interests };
    services::SDispatchedCommand acquisition;
    services::SServiceBorrow borrow;
    services::ServiceBorrowControl early_control;
    services::SNotificationRegistration registration;
    ::threading::SNotificationEndpoint notification;
    modules::CHostEligibleBudget budget;
    services::EServiceQuiescence quiescence{ services::EServiceQuiescence::none };
    std::int32_t completion{ -1 };
    std::uint64_t closing_awake{ 0u };
    bool ready{ false }, closing{ false }, retirement_started{ false };
    bool diagnosed{}, clock_failed{}, retry_budget{};
};

struct SWindowAvailabilityUse
{
    explicit SWindowAvailabilityUse(const platform::threading::SAwakeClock clock) noexcept : budget{ clock } {}
    windows::SWindowAvailabilityViewV1 view;
    services::SDispatchedCommand acquisition;
    services::SServiceBorrow borrow;
    services::SNotificationRegistration registration;
    ::threading::SNotificationEndpoint notification;
    modules::CHostEligibleBudget budget;
    services::EServiceQuiescence quiescence{ services::EServiceQuiescence::none };
    std::int32_t completion{ -1 };
    bool ready{}, closing{}, retirement_started{};
};

}   //  namespace platform::runtime
