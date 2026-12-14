
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_selection_peer.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    08 Dec 26
//
//  Typed device selection shares discovery with audit without producing a report.

#include "framework/system/system_ids.hpp"
#include <local_type_ids.hpp>
#include "runtime/vulkan/vulkan_peer.hpp"

namespace rendering::vulkan
{

bool COwnerPeer::local_quiescent(const SWorkerLink& link) const noexcept
{
    return m_lost && m_link.matches(link) && !m_devices.reading();
}

void CDevicePrep::release_snapshot() noexcept
{
    if (!m_snapshot) return;
    const bool released = m_prep.m_audit.return_selection(m_prep.m_link, m_setup.request.capture, m_setup.request.instance);
    MV_ASSERT(released);
    m_snapshot = false;
}

bool CDevicePrep::discover(void* const self, const SAccess& access) noexcept
{
    CDevicePrep& prep = *static_cast<CDevicePrep*>(self);
    if (prep.m_control_phase == EControlPhase::discovering)
    {
        return prep.m_discovery.advance(access);
    }
    SAuditLimits limits;
    limits.attempts = prep.m_setup.request.limits.attempts;
    limits.devices = prep.m_setup.request.limits.devices;
    limits.queues = prep.m_setup.request.limits.queues;
    limits.calls = prep.m_setup.request.limits.calls;
    prep.m_discovery = {};
    return prep.m_discovery.begin(access, limits);
}

void CDevicePrep::discover_step() noexcept
{
    if (!m_prep.m_view || m_prep.m_close_access || (m_setup.request.instance != m_prep.m_generation))
    {
        finish(EDeviceOutcome::stale);
        return;
    }
    if (m_control_phase == EControlPhase::discover) m_selection = {};
    const bool success = m_prep.query(&discover, this);
    if (m_cancelled || m_closed || m_prep.m_close_access)
    {
        finish(EDeviceOutcome::cancelled);
        return;
    }
    if (success && !m_discovery.finished())
    {
        m_control_phase = EControlPhase::discovering;
        return;
    }
    const SAuditFacts& facts = m_discovery.facts();
    if (!success || !facts.complete)
    {
        finish(EDeviceOutcome::query_failed);
        for (std::size_t i = 0u; i < facts.queries.size(); ++i)
        {
            const SAuditQuery& query = facts.queries[i];
            if ((query.status != EQueryStatus::failed) && (query.status != EQueryStatus::limited))
            {
                continue;
            }
            if (query.status == EQueryStatus::limited) m_result.failure.outcome = EDeviceOutcome::limit;
            m_result.failure.native = query.result;
            m_result.failure.has_native = query.has_result;
            m_result.failure.requested = query.requested;
            m_result.failure.allowed = query.allowed;
            m_result.failure.operation = "Vulkan device discovery";
            break;
        }
        return;
    }
    // Use one sequence for explicit audit selectors and typed discovery identities.
    if (m_prep.m_audit.m_next_capture == UINT64_MAX)
    {
        finish(EDeviceOutcome::exhausted);
        return;
    }
    m_physical = m_discovery.take_devices();
    m_selection.link = m_prep.m_link;
    m_selection.instance = m_setup.request.instance;
    m_selection.owner = m_prep.m_audit.m_owner;
    m_selection.capture = ++m_prep.m_audit.m_next_capture;
    m_selection.facts = &facts;
    m_selection.devices = m_physical.data();
    m_selection.count = static_cast<std::uint32_t>(m_physical.size());
    m_setup.selection = m_selection;
    m_control_phase = EControlPhase::send;
}
}   //  namespace rendering::vulkan
