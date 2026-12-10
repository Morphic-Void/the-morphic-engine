
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_session_prep.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    09 Dec 26
//
//  Retained session requests/results and exact execution-admission barriers.

#include "framework/system/system_ids.hpp"
#include <local_type_ids.hpp>
#include "runtime/vulkan_peer.hpp"
#include "framework/threading/messages/message_helpers.hpp"

namespace rendering::vulkan
{

ESessionOutcome CSessionPrep::start(const std::uint64_t resource, const SDeviceRequest& request,
    const std::uint64_t frame_budget) noexcept
{
    if (m_closed || m_lost || !m_prep.m_link.token.value)
    {
        return ESessionOutcome::closing;
    }
    if ((m_phase != EPhase::idle) || m_return_pending || graphics_gate_pending() || m_prep.compute().pending() ||
        m_prep.pipelines().status().operation_pending || m_prep.pipelines().status().effects_pending)
    {
        return ESessionOutcome::busy;
    }
    if (!resource || !request.valid() || !(request.purposes & k_purpose_presentation) ||
        (request.selection == EDeviceSelection::current))
    {
        return ESessionOutcome::invalid_request;
    }
    if ((m_next_slot > INT32_MAX) || (m_next_session == UINT64_MAX) || (m_epoch == UINT64_MAX))
    {
        return ESessionOutcome::exhausted;
    }
    // Automatic/UUID ensure takes a new audit capture. Current-selection/status
    // replay cannot authorise execution across an acknowledged effect boundary.
    const EDeviceOutcome ensured = m_prep.devices().control(EControl::ensure, request);
    if (ensured != EDeviceOutcome::success)
    {
        return (ensured == EDeviceOutcome::busy) ? ESessionOutcome::busy : ESessionOutcome::needs_setup;
    }
    m_slot = static_cast<std::int32_t>(m_next_slot++);
    m_ensure_slot = m_prep.devices().m_control_slot;
    m_request = {};
    m_request.resource = resource;
    m_request.frame_budget = frame_budget;
    m_request.effect_epoch = m_epoch;
    m_tuple = {};
    m_tuple.instance = request.instance;
    m_tuple.device = request.device;
    m_tuple.session = ++m_next_session;
    m_result = {};
    m_consumed = m_stop = m_cancel = m_stop_sent = false;
    m_phase = EPhase::ensuring;
    return ESessionOutcome::success;
}

void CSessionPrep::local_result(const ESessionOutcome outcome) noexcept
{
    m_result = {};
    m_result.instance = m_tuple.instance;
    m_result.device = m_tuple.device;
    m_result.session = m_tuple.session;
    m_result.resource = m_request.resource;
    m_result.effect_epoch = m_request.effect_epoch;
    m_result.outcome = outcome;
    m_result.session_cleanup_complete = 1u;
    m_last_copied = m_result;
    m_phase = EPhase::result;
    if (m_closed) m_consumed = true;
}

bool CSessionPrep::stop(const bool cancel) noexcept
{
    if ((m_phase == EPhase::idle) || (m_phase == EPhase::result))
    {
        return false;
    }
    m_stop = true;
    m_cancel |= cancel;
    if (m_phase == EPhase::send) local_result(cancel ? ESessionOutcome::cancelled : ESessionOutcome::success);
    if (m_phase == EPhase::ensuring)
    {
        if (m_ensure_slot == m_prep.devices().m_control_slot) (void)m_prep.devices().cancel();
        // Keep the exact prerequisite terminal consumer until settlement.
        // Its published return remains independently owned by device control.
    }
    return true;
}

bool CSessionPrep::take_result(SSessionResult& result) noexcept
{
    if ((m_phase != EPhase::result) || m_consumed)
    {
        return false;
    }
    result = m_result;
    m_consumed = true;
    if (!m_return_pending) m_phase = EPhase::idle;
    return true;
}

SSessionStatus CSessionPrep::status() const noexcept
{
    return { pending(), (m_closed || m_stop), ((m_phase == EPhase::result) && !m_consumed), m_last_copied };
}

void CSessionPrep::close() noexcept
{
    m_closed = true;
    (void)stop(true);
    // H1B3/P2: only local application bookkeeping is discarded. A busy exact
    // result return and every exposed request retain their independent state.
    if (m_phase == EPhase::result) m_consumed = true;
}

void CSessionPrep::lost() noexcept
{
    m_lost = true;
    close();
}

void CSessionPrep::retired() noexcept
{
    if (!m_lost) return;
    m_return_pending = m_gate_pending = m_latest_pending = false;
    if ((m_phase == EPhase::waiting) || (m_phase == EPhase::send)) local_result(ESessionOutcome::closing);
}

bool CSessionPrep::pending() const noexcept
{
    return (m_phase != EPhase::idle) || m_return_pending || m_gate_pending || m_latest_pending;
}

bool CSessionPrep::progress(bool& continuation) noexcept
{
    if (m_phase == EPhase::ensuring)
    {
        SDeviceResult result;
        CDevicePrep& devices = m_prep.devices();
        if (m_closed && devices.m_closed)
        {
            // Global closure transfers local disposal to device control. It
            // may already have discarded the terminal later in the prior turn.
            local_result(ESessionOutcome::cancelled);
        }
        else if (m_ensure_slot != devices.m_control_slot) local_result(ESessionOutcome::stale);
        else if (!devices.take_result(result)) return true;
        else if (m_closed || m_stop) local_result(ESessionOutcome::cancelled);
        else if ((m_request.effect_epoch != m_epoch) || graphics_gate_pending())
        {
            local_result(ESessionOutcome::inhibited);
        }
        else if ((result.failure.outcome != EDeviceOutcome::success) || !result.generation || !result.surface)
        {
            local_result(ESessionOutcome::needs_setup);
        }
        else
        {
            m_tuple.instance = result.instance;
            m_tuple.device = result.generation;
            m_request.binding = { result.provider, result.window, result.surface, result.observation };
            m_request.owner = result.selected.owner;
            m_request.capture = result.selected.capture;
            m_request.local = result.selected.local;
            m_phase = EPhase::send;
        }
        m_ensure_slot = -1;
        continuation = true;
    }
    if ((m_phase == EPhase::result) && m_closed) m_consumed = true;
    if ((m_phase == EPhase::result) && m_consumed && !m_return_pending)
    {
        m_phase = EPhase::idle;
        continuation = true;
    }
    return true;
}

bool CSessionPrep::receive(const threading::CErasedPodMsg& pod) noexcept
{
    SSessionMessage message;
    if (m_lost || (m_phase != EPhase::waiting) || (pod.query_async_slot() != m_slot) ||
        !pod.copy_payload_to(message) || !message.valid() || (message.kind != ESessionMessage::result) ||
        (message.instance != m_tuple.instance) || (message.device != m_tuple.device) || (message.session != m_tuple.session))
    {
        return false;
    }
    const SSessionResult* const result = static_cast<const SSessionResult*>(message.descriptor);
    if ((result->size != sizeof(SSessionResult)) || (result->version != 1u))
    {
        return false;
    }
    if ((result->instance != message.instance) || (result->device != message.device) || (result->session != message.session) ||
        (static_cast<std::uint32_t>(result->outcome) != message.outcome) || (result->session_cleanup_complete != 1u) || result->reserved ||
        (result->first_failure.operation > ESessionCall::cleanup_submit) || (result->cleanup_failure.operation > ESessionCall::cleanup_submit) ||
        (result->maintenance > EMaintenance::ext) || (result->accepted_presents > result->acquired) ||
        (result->presentation_released > result->acquired) || (result->graphics_completed > result->submitted) ||
        ((result->outcome != ESessionOutcome::busy) && ((result->resource != m_request.resource) ||
            (result->effect_epoch != m_request.effect_epoch) || (result->binding.provider != m_request.binding.provider) ||
            (result->binding.window != m_request.binding.window) || (result->binding.surface != m_request.binding.surface))))
    {
        return false;
    }
    m_result = *result;
    m_last_copied = m_result;
    m_phase = EPhase::result;
    m_return_pending = true;
    m_consumed = m_closed;
    return true;
}

bool CSessionPrep::inhibit(const std::uint64_t serial, const std::uint32_t scope,
    const EExecutionReason reason, const std::uint64_t instance, const std::uint64_t device) noexcept
{
    if (!serial || !scope || (scope & ~(k_execution_graphics | k_execution_compute)) ||
        (serial < m_epoch) || (serial < m_compute_epoch))
    {
        return false;
    }
    std::uint64_t target_instance = instance, target_device = device;
    if ((!target_instance || !target_device) && m_gate_pending)
    {
        target_instance = m_gate.instance;
        target_device = m_gate.device;
    }
    if (!target_instance || !target_device)
    {
        // The caller must prove no included kind has exposed backing or use.
        if (((scope & k_execution_graphics) &&
                ((m_phase == EPhase::waiting) || m_return_pending)) ||
            ((scope & k_execution_compute) && m_prep.compute().reading()))
        {
            return false;
        }
        if (m_gate_pending || m_latest_pending)
        {
            return false;
        }
        if (scope & k_execution_graphics)
        {
            m_epoch = serial;
            (void)stop(true);
        }
        if (scope & k_execution_compute)
        {
            m_compute_epoch = serial;
            m_prep.compute().inhibit(serial, reason);
        }
        m_acknowledged = serial;
        return true;
    }
    SExecutionGate gate;
    gate.instance = target_instance;
    gate.device = target_device;
    gate.effect_epoch = serial;
    gate.scope = scope;
    gate.reason = reason;
    if (m_gate_pending &&
        ((m_gate.instance != target_instance) || (m_gate.device != target_device)))
    {
        return false;
    }
    if (m_gate_pending && m_gate_published)
    {
        if (m_latest_pending)
        {
            if ((m_latest.instance != target_instance) || (m_latest.device != target_device))
            {
                return false;
            }
            gate.scope |= m_latest.scope;
            if (m_latest.reason == EExecutionReason::affected_change) gate.reason = m_latest.reason;
        }
    }
    else if (m_gate_pending)
    {
        gate.scope |= m_gate.scope;
        if (m_gate.reason == EExecutionReason::affected_change) gate.reason = m_gate.reason;
    }
    if (!m_gate_pending && (m_next_slot > INT32_MAX))
    {
        return false;
    }
    // A merged gate applies its newest serial to every included kind on both
    // peers. The published gate remains immutable until its own exact ACK.
    if (gate.scope & k_execution_graphics)
    {
        m_epoch = serial;
        (void)stop(true);
    }
    if (gate.scope & k_execution_compute)
    {
        m_compute_epoch = serial;
        m_prep.compute().inhibit(serial, gate.reason);
    }
    if (m_gate_pending && m_gate_published)
    {
        m_latest = gate;
        m_latest_pending = true;
        return true;
    }
    if (m_gate_pending)
    {
        m_gate = gate;
        return true;
    }
    m_gate = gate;
    m_gate_slot = static_cast<std::int32_t>(m_next_slot++);
    m_gate_pending = true;
    m_gate_published = false;
    return true;
}

bool CSessionPrep::effects_complete(const std::uint64_t epoch) const noexcept
{
    return !m_lost && (m_acknowledged >= epoch) && !m_gate_pending && !m_latest_pending;
}

bool CSessionPrep::gate_reply(const threading::CErasedPodMsg& pod) noexcept
{
    SExecutionGate reply;
    if (m_lost || !m_gate_pending || !m_gate_published || (pod.query_async_slot() != m_gate_slot) ||
        !pod.copy_payload_to(reply) || !reply.valid() || (reply.kind != EExecutionGate::closed))
    {
        return false;
    }
    reply.kind = EExecutionGate::close;
    if (std::memcmp(&reply, &m_gate, sizeof(reply)))
    {
        return false;
    }
    m_acknowledged = reply.effect_epoch;
    m_gate_pending = m_gate_published = false;
    if (m_latest_pending)
    {
        if (m_next_slot > INT32_MAX) return false;
        m_gate = m_latest;
        m_gate_slot = static_cast<std::int32_t>(m_next_slot++);
        m_gate_pending = true;
        m_latest_pending = false;
    }
    return true;
}

bool CSessionPrep::service(const modules::CCommunication& communication, const connections::SToken token) noexcept
{
    if (m_lost) return true;
    const modules::SDestination destination{ modules::SDestination::EKind::connection, {}, token };
    if (m_gate_pending && !m_gate_published)
    {
        const modules::ESubmission sent = communication.submit(destination, threading::make_pod_message(m_gate_slot, m_gate));
        m_gate_published = modules::accepted(sent);
        if (sent == modules::ESubmission::busy) return true;
        if (sent != modules::ESubmission::accepted)
        {
            return false;
        }
    }
    SSessionMessage message = m_tuple;
    if (m_return_pending) message.kind = ESessionMessage::result_returned;
    else if ((m_phase == EPhase::waiting) && m_stop && !m_stop_sent)
    {
        message.kind = m_cancel ? ESessionMessage::cancel : ESessionMessage::stop;
    }
    else if (m_phase == EPhase::send)
    {
        if (m_closed || (m_request.effect_epoch != m_epoch) || graphics_gate_pending())
        {
            local_result(ESessionOutcome::inhibited);
            return true;
        }
        message.kind = ESessionMessage::start;
        message.descriptor = &m_request;
        message.descriptor_size = sizeof(m_request);
    }
    else return true;
    const modules::ESubmission sent = communication.submit(destination, threading::make_pod_message(m_slot, message));
    if (modules::accepted(sent))
    {
        if (message.kind == ESessionMessage::result_returned) m_return_pending = false;
        else if (message.kind == ESessionMessage::start) m_phase = EPhase::waiting;
        else m_stop_sent = true;
    }
    return (sent == modules::ESubmission::accepted) || (sent == modules::ESubmission::busy);
}

}   // namespace rendering::vulkan
