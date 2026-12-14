
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_prep.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    06 Dec 26
//
//  RenderPrep control, borrowed access, settled returns and local service order.

#include "framework/system/system_ids.hpp"
#include <local_type_ids.hpp>
#include "runtime/vulkan/vulkan_peer.hpp"
#include "runtime/render_prep.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "platform/threading/awake_clock.hpp"

namespace rendering
{

void CRenderPrep::bind(vulkan::CPipelinePrep& pipelines) noexcept
{
    // One construction-time binding lasts through every admitted completion and
    // late publisher. An attempted second binding cannot replace that lifetime.
    MV_ASSERT(!m_pipelines);
    if (m_pipelines) return;
    m_pipelines = &pipelines;
    m_pipeline_complete = [](vulkan::CPipelinePrep& peer, const threading::SBatchResponse response) noexcept
    {
        return peer.complete(response);
    };
}

}   //  namespace rendering

namespace rendering::vulkan
{

void CPrepPeer::invocation_budget(const std::uint64_t duration) noexcept
{
    std::uint64_t now{};
    if (platform::threading::query_awake_nanoseconds(now).code != platform::threading::EWaitError::none)
    {
        m_invocation_deadline = 0u;
        return;
    }
    m_invocation_deadline = (duration > (UINT64_MAX - now)) ? UINT64_MAX : (now + duration);
}

EOutcome CPrepPeer::control(const EControl operation, const std::uint64_t expected, const SConfig config) noexcept
{
    if (m_closed || !m_link.token.value)
    {
        return EOutcome::cancelled;
    }
    if ((m_control_phase != EControlPhase::idle) || (m_access_phase == EAccessPhase::send))
    {
        return EOutcome::busy;
    }
    if (m_next_slot > INT32_MAX) return EOutcome::exhausted;
    m_control_slot = static_cast<std::int32_t>(m_next_slot++);
    m_control = {};
    m_control.kind = EMessage::control;
    m_control.control = operation;
    m_control.config = config;
    m_control.generation = expected;
    m_control_phase = EControlPhase::send;
    m_cancel_requested = m_cancel_published = false;
    return EOutcome::success;
}

bool CPrepPeer::take_result(SMessage& result) noexcept
{
    if (m_control_phase != EControlPhase::result)
    {
        return false;
    }
    result = m_result;
    m_control_phase = EControlPhase::idle;
    return true;
}

bool CPrepPeer::cancel_control() noexcept
{
    if (m_control_phase == EControlPhase::send)
    {
        m_result = {};
        m_result.kind = EMessage::result;
        m_result.control = m_control.control;
        m_result.outcome = EOutcome::cancelled;
        m_control_phase = EControlPhase::result;
        return true;
    }
    if ((m_control_phase != EControlPhase::waiting) || m_cancel_requested)
    {
        return false;
    }
    m_cancel_requested = true;
    return true;
}

EOutcome CPrepPeer::request_access(const std::uint64_t generation) noexcept
{
    if (m_closed || !generation || !m_link.token.value)
    {
        return EOutcome::cancelled;
    }
    if ((m_access_phase != EAccessPhase::idle) || (m_control_phase == EControlPhase::send))
    {
        return EOutcome::busy;
    }
    if (m_next_slot > INT32_MAX) return EOutcome::exhausted;
    m_access_slot = static_cast<std::int32_t>(m_next_slot++);
    m_generation = generation;
    m_grant = 0u;
    m_close_access = m_closing_seen = false;
    m_access_phase = EAccessPhase::send;
    return EOutcome::success;
}

bool CPrepPeer::query(const FQuery call, void* const user) noexcept
{
    if (!call || !m_view || m_in_call || m_closed || m_close_access || (m_access_phase != EAccessPhase::held))
    {
        return false;
    }
    m_in_call = true;
    const bool result = call(user, *m_view);
    m_in_call = false;
    if (m_close_access) return_access();
    return result;
}

void CPrepPeer::return_access() noexcept
{
    m_close_access = true;
    if (m_in_call) return;
    m_audit.invalidate();
    m_view = nullptr;
    if (m_access_phase == EAccessPhase::send) m_access_phase = EAccessPhase::idle;
    if (m_access_phase == EAccessPhase::held) m_access_phase = EAccessPhase::returning;
}

void CPrepPeer::bind(CRenderPrep& domain) noexcept
{
    domain.bind(m_pipelines);
}

void CPrepPeer::close() noexcept
{
    m_closed = true;
    m_session.close();
    m_compute.close();
    m_pipelines.close();
    m_devices.close();
    m_baseline.close();
    m_audit.close();
    return_access();
    if (m_control_phase == EControlPhase::send)
    {
        m_result = {};
        m_result.kind = EMessage::result;
        m_result.control = m_control.control;
        m_result.outcome = EOutcome::cancelled;
        m_control_phase = EControlPhase::result;
    }
}

void CPrepPeer::lost(const SWorkerLink& link) noexcept
{
    if (!m_link.token.value) m_link = link;
    if (!m_link.matches(link)) return;
    m_lost = true;
    m_session.lost();
    m_compute.lost();
    m_pipelines.lost();
    m_devices.lost();
    close();
}

bool CPrepPeer::local_quiescent(const SWorkerLink& link) const noexcept
{
    return m_lost && m_link.matches(link) && !m_in_call && !m_view && !m_devices.reading() &&
        !m_pipelines.reading() && !m_compute.reading();
}

bool CPrepPeer::retired(const SWorkerLink& link) noexcept
{
    if (!local_quiescent(link)) return false;
    m_compute.retired();
    if (!m_devices.retired()) return false;
    m_session.retired();
    m_access_phase = EAccessPhase::idle;
    if (m_control_phase == EControlPhase::waiting)
    {
        m_result = {};
        m_result.kind = EMessage::result;
        m_result.control = m_control.control;
        m_result.outcome = EOutcome::cancelled;
        m_control_phase = EControlPhase::result;
    }
    m_link = {};
    return true;
}

bool CPrepPeer::pending() const noexcept
{
    return (m_control_phase != EControlPhase::idle) || (m_access_phase != EAccessPhase::idle) ||
        m_qualification.pending() || m_devices.pending() ||
        m_audit.pending() || m_baseline.pending() || m_pipelines.pending() || m_session.pending() || m_compute.pending();
}

bool CPrepPeer::receive(const threading::CErasedPodMsg& pod, const bool peer_closed) noexcept
{
    if (pod.is_payload_a<SSessionMessage>())
    {
        return m_session.receive(pod);
    }
    if (pod.is_payload_a<SComputeMessage>())
    {
        return m_compute.receive(pod);
    }
    if (pod.is_payload_a<SPipelineMessage>())
    {
        return m_pipelines.receive(pod);
    }
    if (pod.is_payload_a<SDeviceMessage>())
    {
        return m_devices.receive(pod);
    }
    SMessage msg;
    const std::int32_t slot = pod.query_async_slot();
    if (m_lost || (slot < 0) || !pod.copy_payload_to(msg) || !msg.valid_layout())
    {
        return false;
    }
    if (msg.kind == EMessage::result)
    {
        if ((m_control_phase != EControlPhase::waiting) || (slot != m_control_slot) ||
            (msg.control != m_control.control) || (msg.outcome > EOutcome::cleanup_failed) || msg.view)
        {
            return false;
        }
        m_result = msg;
        m_control_phase = EControlPhase::result;
        return true;
    }
    if ((msg.kind == EMessage::closing) && m_late_closing && (slot == m_returned_slot) &&
        (msg.generation == m_returned_generation) && (msg.grant == m_returned_grant))
    {
        m_late_closing = false;
        return true;
    }
    if ((slot != m_access_slot) || (msg.generation != m_generation))
    {
        return false;
    }
    if (msg.kind == EMessage::closing)
    {
        if (m_closing_seen || !m_grant || (msg.grant != m_grant) ||
            ((m_access_phase != EAccessPhase::held) && (m_access_phase != EAccessPhase::returning)))
        {
            return false;
        }
        m_closing_seen = true;
        return_access();
        return true;
    }
    if ((msg.kind != EMessage::grant) || (m_access_phase != EAccessPhase::waiting))
    {
        return false;
    }
    if (msg.outcome != EOutcome::success)
    {
        if (msg.grant || msg.view || (msg.outcome > EOutcome::cleanup_failed))
        {
            return false;
        }
        m_access_phase = EAccessPhase::idle;
        return true;
    }
    if (!msg.grant || !msg.view)
    {
        return false;
    }
    m_grant = msg.grant;
    m_access_phase = EAccessPhase::held;
    if (m_closed || m_close_access) return_access();
    else m_view = msg.view;
    return true;
}

bool CPrepPeer::service(const modules::CCommunication& communication, const connections::SToken token, const bool,
    CPlatformDependency& dependency) noexcept
{
    m_dependency = &dependency;
    if (!m_devices.service(communication, token)) return false;
    if (!m_session.service(communication, token)) return false;
    if (!m_compute.service(communication, token))
    {
        return false;
    }
    if (!m_pipelines.service(communication, token))
    {
        return false;
    }
    const modules::SDestination dest{ modules::SDestination::EKind::connection, {}, token };
    if ((m_control_phase == EControlPhase::waiting) && m_cancel_requested && !m_cancel_published)
    {
        SMessage cancel;
        cancel.kind = EMessage::cancel;
        const modules::ESubmission sent = communication.submit(dest, threading::make_pod_message(m_control_slot, cancel));
        if (sent == modules::ESubmission::busy) return true;
        m_cancel_published = modules::accepted(sent);
        if (sent != modules::ESubmission::accepted)
        {
            return false;
        }
    }
    if (m_control_phase == EControlPhase::send)
    {
        const modules::ESubmission sent = communication.submit(dest, threading::make_pod_message(m_control_slot, m_control));
        if (sent == modules::ESubmission::busy) return true;
        if (modules::accepted(sent)) m_control_phase = EControlPhase::waiting;
        if (sent != modules::ESubmission::accepted)
        {
            return false;
        }
    }
    if ((m_access_phase == EAccessPhase::send) || (m_access_phase == EAccessPhase::returning))
    {
        SMessage msg;
        const bool returning = m_access_phase == EAccessPhase::returning;
        msg.kind = returning ? EMessage::returned : EMessage::access;
        msg.generation = m_generation;
        msg.grant = m_grant;
        const modules::ESubmission sent = communication.submit(dest, threading::make_pod_message(m_access_slot, msg));
        if (modules::accepted(sent))
        {
            m_access_phase = returning ? EAccessPhase::idle : EAccessPhase::waiting;
            if (returning)
            {
                m_returned_slot = m_access_slot;
                m_returned_generation = m_generation;
                m_returned_grant = m_grant;
                m_late_closing = !m_closing_seen;
                MV_LOG(info, "Vulkan published return token {} generation {} grant {}", token.value, m_generation, m_grant);
            }
        }
        return (sent == modules::ESubmission::accepted) || (sent == modules::ESubmission::busy);
    }
    return true;
}

bool CPrepPeer::service_local(bool& continuation) noexcept
{
    if (m_qualification.active()) m_qualification.observe_source();
    if ((m_closed || !m_qualification.holds_audit()) && !m_audit.progress(*this, m_dependency, continuation))
    {
        return false;
    }
    if (!m_session.progress(continuation)) return false;
    if (!m_devices.progress(continuation)) return false;
    if (!m_pipelines.progress(continuation)) return false;
    if (!m_compute.progress(continuation)) return false;
    if (m_closed && !m_qualification.release_save())
    {
        return false;
    }
    if ((m_closed || !m_qualification.holds_baseline()) && !m_baseline.progress(continuation))
    {
        return false;
    }
    if (m_qualification.pending())
    {
        if (!m_qualification.service_rejection()) return false;
        if (m_qualification.active())
        {
            return m_qualification.advance(continuation);
        }
    }
    if (m_closed && (m_control_phase == EControlPhase::result))
    {
        SMessage discarded;
        (void)take_result(discarded);
    }
    if (m_closed)
    {
        // Pipeline preparation has first claim on its cancelled ensure result.
        SDeviceResult device;
        (void)m_devices.take_result(device);
        SBaselineResult baseline;
        (void)m_baseline.take_result(baseline);
        SAuditResult discarded;
        if (!m_baseline.pending()) (void)m_audit.take_result(discarded);
    }
    return true;
}

}   //  namespace rendering::vulkan
