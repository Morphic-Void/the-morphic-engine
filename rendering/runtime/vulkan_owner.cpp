
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_owner.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    06 Dec 26
//
//  Owner-thread context control, grant publication and exact retirement settlement.

#include "framework/system/system_ids.hpp"
#include <local_type_ids.hpp>
#include "runtime/vulkan_peer.hpp"
#include "framework/module/TExecutionInstance.hpp"
#include "framework/threading/messages/message_helpers.hpp"

namespace rendering::vulkan
{

using Instance = modules::TExecutionInstance<CInstance>;

COwnerPeer::~COwnerPeer() noexcept
{
    MV_ASSERT(!m_active && !m_candidate && !m_exposed && !selection_pending());
}

SMessage COwnerPeer::context_status() const noexcept
{
    SMessage status;
    status.kind = EMessage::result;
    status.generation = m_generation;
    if (m_active) status.config = Instance::get(m_active)->config();
    return status;
}

const SObservations* COwnerPeer::last_probe() const noexcept
{
    if (m_have_last_probe) return &m_last_probe;
    return m_active ? &Instance::get(m_active)->observations() : nullptr;
}

bool COwnerPeer::reclaim(void*& storage) noexcept
{
    if (!storage) return true;
    CInstance& instance = *Instance::get(storage);
    if (!instance.retire()) return false;
    if (!instance.diagnostics_complete()) m_result.outcome = EOutcome::cleanup_failed;
    instance.take_observations(m_last_probe);
    m_have_last_probe = true;
    Instance::destroy(storage);
    storage = nullptr;
    return true;
}

bool COwnerPeer::discard_candidate() noexcept
{
    return reclaim(m_candidate);
}

void COwnerPeer::finish(const EOutcome outcome) noexcept
{
    const bool diagnostics_failed = m_result.outcome == EOutcome::cleanup_failed;
    m_result = context_status();
    m_result.outcome = diagnostics_failed ? EOutcome::cleanup_failed : outcome;
    m_result.control = m_operation;
    m_result.previous = m_previous;
    m_result.old_retired = m_previous && (m_previous != m_generation);
    m_phase = EPhase::result;
    MV_LOG(info, "Vulkan control {} outcome {} previous {} active {} old retired {}", static_cast<unsigned>(m_operation),
        static_cast<unsigned>(m_result.outcome), m_previous, m_generation, (m_result.old_retired != 0u));
}

EOutcome COwnerPeer::begin(const EControl operation, const std::uint64_t expected, const SConfig config) noexcept
{
    if (m_phase != EPhase::idle) return EOutcome::busy;
    m_result = {};
    m_previous = m_generation;
    m_operation = operation;
    m_committed = m_cancelled = false;
    if (m_closed) finish(EOutcome::cancelled);
    else if ((operation > EControl::status) || (config.profile > EProfile::presentation) ||
        (config.diagnostics > EDiagnostics::synchronisation))
    {
        finish(EOutcome::invalid_configuration);
    }
    else if (operation == EControl::status) finish(EOutcome::success);
    else if ((operation != EControl::ensure) && (!m_active || (m_generation != expected)))
    {
        finish(EOutcome::stale_generation);
    }
    else if (operation == EControl::retire)
    {
        m_committed = true;
        m_phase = EPhase::drain;
    }
    else if ((operation == EControl::ensure) && m_active)
    {
        const SConfig actual = Instance::get(m_active)->config();
        const bool compatible = (actual.profile >= config.profile) && (actual.diagnostics == config.diagnostics);
        finish(compatible ? EOutcome::success : EOutcome::transition_required);
    }
    else if (m_next_generation == UINT64_MAX) finish(EOutcome::exhausted);
    else
    {
        m_candidate = Instance::create(m_loader, config);
        if (m_candidate) m_phase = EPhase::preflight;
        else finish(EOutcome::allocation_failed);
    }
    return EOutcome::success;
}

bool COwnerPeer::take_result(SMessage& result) noexcept
{
    if (m_phase != EPhase::result) return false;
    result = m_result;
    m_phase = EPhase::idle;
    m_committed = false;
    return true;
}

void COwnerPeer::cancel() noexcept
{
    if ((m_phase != EPhase::idle) && (m_phase != EPhase::result)) m_cancelled = true;
}

void COwnerPeer::close() noexcept
{
    m_closed = true;
    m_devices.close(true);
    return_selection();
    cancel();
}

void COwnerPeer::lost(const SWorkerLink& link) noexcept
{
    if (!m_link.token.value) m_link = link;
    if (!m_link.matches(link)) return;
    close();
    m_lost = true;
    m_devices.lost();
    m_grant_output = false;
    if (!m_exposed)
    {
        m_grant = 0u;
        m_grant_slot = -1;
        m_grant_reply = {};
    }
}

bool COwnerPeer::retired(const SWorkerLink& link) noexcept
{
    if (!local_quiescent(link)) return false;
    if (!m_devices.retired()) return false;
    MV_LOG(info, "Vulkan connection retired token {} owner {} peer {} generation {} exposed grant {}", link.token.value,
        link.local.value, link.remote.value, m_generation, m_grant);
    m_grant_slot = m_control_slot = m_busy_slot = -1;
    m_exposed = m_grant_output = false;
    m_grant_reply = {};
    m_grant = 0u;
    m_selection_phase = ESelectionPhase::idle;
    m_link = {};
    return true;
}

bool COwnerPeer::pending() const noexcept
{
    return (m_phase != EPhase::idle) || (m_grant_slot >= 0) || (m_busy_slot >= 0) || selection_pending() ||
        m_devices.pending() || (m_closed && m_active);
}

bool COwnerPeer::service_local(bool& continuation) noexcept
{
    if (!m_devices.progress(continuation)) return false;
    if (m_cancelled && ((m_phase == EPhase::preflight) || (m_phase == EPhase::create) || (m_phase == EPhase::created)))
    {
        if (!discard_candidate()) return false;
        finish(EOutcome::cancelled);
    }
    switch (m_phase)
    {
        case EPhase::preflight:
        {
            bool ready{};
            CInstance& candidate = *Instance::get(m_candidate);
            const EOutcome outcome = candidate.probe(ready);
            if (outcome != EOutcome::success)
            {
                const char* const missing = candidate.observations().missing;
                MV_LOG_RICH(info, "Vulkan preflight failed outcome %u missing %s", static_cast<unsigned>(outcome), (missing ? missing : ""));
                if (!discard_candidate()) return false;
                finish(outcome);
            }
            else if (ready)
            {
                m_committed = true;
                m_phase = EPhase::drain;
            }
            continuation = true;
            break;
        }
        case EPhase::drain:
        {
            if (!m_devices.drain_instance()) break;
            return_selection();
            if (selection_pending()) break;
            if (m_grant_slot >= 0) break;
            if (!reclaim(m_active)) return false;
            m_generation = 0u;
            if (m_cancelled || (m_operation == EControl::retire))
            {
                if (!discard_candidate()) return false;
                finish(m_cancelled ? EOutcome::cancelled : EOutcome::success);
            }
            else m_phase = EPhase::create;
            continuation = true;
            break;
        }
        case EPhase::create:
        {
            const EOutcome outcome = Instance::get(m_candidate)->create();
            if (outcome == EOutcome::success) m_phase = EPhase::created;
            else
            {
                if (!discard_candidate()) return false;
                finish(outcome);
            }
            // Observe intervening cancellation before installing a newly created instance.
            continuation = true;
            break;
        }
        case EPhase::created:
        {
            m_last_probe = {};
            m_have_last_probe = false;
            m_active = m_candidate;
            m_candidate = nullptr;
            m_generation = ++m_next_generation;
            finish(EOutcome::success);
            break;
        }
        case EPhase::result:
        {
            if (m_lost && !m_link.token.value)
            {
                SMessage cancelled;
                (void)take_result(cancelled);
            }
            break;
        }
        case EPhase::idle:
        {
            break;
        }
    }
    if (m_closed && !m_devices.retains_instance() && !selection_pending() && (m_grant_slot < 0) && m_active &&
        ((m_phase == EPhase::idle) || (m_phase == EPhase::result)))
    {
        if (!reclaim(m_active)) return false;
        m_generation = 0u;
    }
    return true;
}

bool COwnerPeer::accept_access(const std::int32_t slot, const std::uint64_t generation) noexcept
{
    if (m_grant_slot >= 0) return false;
    m_grant_slot = slot;
    m_grant_reply = {};
    m_grant_reply.kind = EMessage::grant;
    m_grant_reply.generation = generation;
    if (m_closed || m_committed) m_grant_reply.outcome = EOutcome::cancelled;
    else if (!m_active || (generation != m_generation)) m_grant_reply.outcome = EOutcome::stale_generation;
    else if (m_next_grant == UINT64_MAX) m_grant_reply.outcome = EOutcome::exhausted;
    else
    {
        m_grant = ++m_next_grant;
        m_grant_reply.grant = m_grant;
        m_grant_reply.view = &Instance::get(m_active)->access();
    }
    m_grant_output = true;
    m_closing_sent = false;
    return true;
}

bool COwnerPeer::receive(const threading::CErasedPodMsg& pod, const bool peer_closed) noexcept
{
    if (pod.is_payload_a<SSessionMessage>())
    {
        return m_devices.session().receive(pod, peer_closed);
    }
    if (pod.is_payload_a<SComputeMessage>())
    {
        return m_devices.compute().receive(pod, peer_closed);
    }
    if (pod.is_payload_a<SExecutionGate>())
    {
        return m_devices.execution_gate(pod);
    }
    if (pod.is_payload_a<SPipelineMessage>())
    {
        return m_devices.pipelines().receive(pod);
    }
    if (pod.is_payload_a<SDeviceMessage>())
    {
        return m_devices.receive(pod, peer_closed);
    }
    if (pod.is_payload_a<SSelectionMessage>())
    {
        return receive_selection(pod, peer_closed);
    }
    SMessage msg;
    const std::int32_t slot = pod.query_async_slot();
    if (m_lost || (slot < 0) || !pod.copy_payload_to(msg) || !msg.valid_layout())
    {
        return false;
    }
    if (msg.kind == EMessage::returned)
    {
        if (!m_exposed || (slot != m_grant_slot) || (msg.grant != m_grant) || (msg.generation != m_generation))
        {
            return false;
        }
        MV_LOG(info, "Vulkan consumed return token {} generation {} grant {}", m_link.token.value, m_generation, m_grant);
        m_grant_slot = -1;
        m_grant = 0u;
        m_exposed = false;
        m_grant_reply = {};
        return true;
    }
    if (msg.kind == EMessage::cancel)
    {
        if (slot == m_late_cancel_slot)
        {
            m_late_cancel_slot = -1;
            return true;
        }
        if (((slot != m_control_slot) && (slot != m_busy_slot)) || m_cancel_seen)
        {
            return false;
        }
        m_cancel_seen = true;
        if (slot == m_control_slot) cancel();
        return true;
    }
    if (peer_closed || (slot <= m_last_request))
    {
        return false;
    }
    m_last_request = slot;
    if (msg.kind == EMessage::access)
    {
        return accept_access(slot, msg.generation);
    }
    if ((msg.kind != EMessage::control) || (m_control_slot >= 0) || (m_busy_slot >= 0))
    {
        return false;
    }
    m_cancel_seen = false;
    if (m_phase != EPhase::idle)
    {
        // A local operation owns its result until its local caller consumes it.
        m_busy_reply = context_status();
        m_busy_reply.previous = m_generation;
        m_busy_reply.control = msg.control;
        m_busy_reply.outcome = EOutcome::busy;
        m_busy_slot = slot;
        return true;
    }
    m_control_slot = slot;
    return begin(msg.control, msg.generation, msg.config) == EOutcome::success;
}

bool COwnerPeer::service(const modules::CCommunication& communication, const connections::SToken token, const bool,
    CPlatformDependency& dependency) noexcept
{
    if (!m_devices.service(communication, token, dependency))
    {
        return false;
    }
    if (!service_selection(communication, token))
    {
        return false;
    }
    const modules::SDestination dest{ modules::SDestination::EKind::connection, {}, token };
    if (m_busy_slot >= 0)
    {
        const modules::ESubmission sent = communication.submit(dest, threading::make_pod_message(m_busy_slot, m_busy_reply));
        if (sent == modules::ESubmission::busy) return true;
        if (!modules::accepted(sent)) return false;
        m_late_cancel_slot = m_cancel_seen ? -1 : m_busy_slot;
        m_busy_slot = -1;
    }
    if ((m_phase == EPhase::result) && (m_control_slot >= 0))
    {
        const modules::ESubmission sent = communication.submit(dest, threading::make_pod_message(m_control_slot, m_result));
        if (sent == modules::ESubmission::busy) return true;
        if (modules::accepted(sent))
        {
            SMessage result;
            (void)take_result(result);
            m_late_cancel_slot = m_cancel_seen ? -1 : m_control_slot;
            m_control_slot = -1;
        }
        if (sent != modules::ESubmission::accepted)
        {
            return false;
        }
    }
    if (m_grant_output)
    {
        const modules::ESubmission sent = communication.submit(dest, threading::make_pod_message(m_grant_slot, m_grant_reply));
        if (sent == modules::ESubmission::busy) return true;
        if (modules::accepted(sent))
        {
            m_grant_output = false;
            m_exposed = m_grant != 0u;
            if (!m_exposed) m_grant_slot = -1;
            MV_LOG(info, "Vulkan published grant token {} generation {} grant {}", token.value, m_generation, m_grant);
        }
        if (sent != modules::ESubmission::accepted)
        {
            return false;
        }
    }
    if (m_exposed && (m_closed || m_committed) && !m_closing_sent)
    {
        SMessage closing;
        closing.kind = EMessage::closing;
        closing.generation = m_generation;
        closing.grant = m_grant;
        const modules::ESubmission sent = communication.submit(dest, threading::make_pod_message(m_grant_slot, closing));
        m_closing_sent = modules::accepted(sent);
        return (sent == modules::ESubmission::accepted) || (sent == modules::ESubmission::busy);
    }
    return true;
}

}   //  namespace rendering::vulkan
