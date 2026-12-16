
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    pumped_client.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    02 Nov 26
//
//  Host-thread lifecycle, common endpoint and authenticated native execution hooks.

#pragma once

#include "framework/system/system_ids.hpp"
#include "framework/services/service_protocol.hpp"
#include "host/module/bound_module.hpp"
#include "runtime/host_maintenance.hpp"
#include "framework/module/host_eligible_budget.hpp"
#include "threading/transports/TRingTransport.hpp"

namespace host
{

class CPumpedClient
{
public:
    CPumpedClient(SClientRecord& client, modules::CBoundModule& binding,
        const modules::SExecutionV1& execution, CHostMaintenance& maintenance) noexcept;
    [[nodiscard]] bool initialise() noexcept;
    void activate() noexcept;
    void pump() noexcept;
    void request_stop(const modules::EExecutionStop reason) noexcept;
    [[nodiscard]] bool ready() const noexcept { return m_client.phase == EClientPhase::ready; }
    [[nodiscard]] bool stopped() const noexcept { return m_client.phase == EClientPhase::stopped; }
    [[nodiscard]] bool deactivated() const noexcept { return m_deactivated; }
    [[nodiscard]] bool retained() const noexcept { return m_retained; }
    [[nodiscard]] bool failed() const noexcept { return m_failed; }
    [[nodiscard]] bool work_pending() const noexcept { return m_work_pending && !stopped() && !m_retained && !m_deactivated; }
    [[nodiscard]] SNativeWaitBorrow native_wait() const noexcept;
    void source_failed(const SNativeWaitBorrow& borrow, const platform::threading::SOwnerWaitDiagnostic diagnostic) noexcept;
    [[nodiscard]] bool native_stop_requested() const noexcept { return m_native_stop; }
    [[nodiscard]] bool owns_native_events() const noexcept
    {
        return (m_execution.flags & modules::k_execution_native_events) && !m_deactivated;
    }
    void limit_wait(std::uint64_t& remaining) noexcept;

private:
    [[nodiscard]] bool enter() noexcept;
    void leave() noexcept;
    void finish_frame() noexcept;
    void observe() noexcept;
    static modules::SRestrictionEnterResult MV_STD_ABI_CALL enter_restriction(void* const, const modules::SRestrictionReason) noexcept;
    static modules::ERestrictionStatus MV_STD_ABI_CALL leave_restriction(void* const, const modules::SRestrictionScope) noexcept;
    static modules::SHostMaintenanceResult MV_STD_ABI_CALL maintain_host(void* const) noexcept;

    SClientRecord& m_client;
    modules::CBoundModule& m_binding;
    const modules::SExecutionV1 m_execution;
    CHostMaintenance& m_maintenance;
    modules::EExecutionStop m_stop_reason{ modules::EExecutionStop::requested };
    bool m_activated{ false };
    bool m_stop_begun{ false };
    bool m_deactivated{ false };
    bool m_retained{ false };
    bool m_failed{ false };
    bool m_call_failed{ false };
    bool m_work_pending{ false }, m_native_stop{ false };
    modules::CHostEligibleBudget m_activation_budget;
};

}   //  namespace host
