
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_device_prep.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    08 Dec 26
//
//  Fresh discovery, retained control descriptors and long-lived preparation access.

#include "framework/system/system_ids.hpp"
#include <local_type_ids.hpp>
#include "runtime/vulkan_peer.hpp"
#include "framework/threading/messages/message_helpers.hpp"

namespace rendering::vulkan
{

EDeviceOutcome CDevicePrep::control(const EControl operation, const SDeviceRequest& request) noexcept
{
    if (m_closed || !m_prep.m_link.token.value)
    {
        return EDeviceOutcome::cancelled;
    }
    if ((m_control_phase != EControlPhase::idle) || m_prep.m_audit.pending() || m_prep.m_baseline.pending() ||
        (m_prep.m_control_phase != CPrepPeer::EControlPhase::idle))
    {
        return EDeviceOutcome::busy;
    }
    if ((request.size != sizeof(SDeviceRequest)) || (request.version != 1u) || (operation > EControl::status))
    {
        return EDeviceOutcome::invalid_request;
    }
    if (m_next_slot > INT32_MAX)
    {
        return EDeviceOutcome::exhausted;
    }
    m_control_slot = static_cast<std::int32_t>(m_next_slot++);
    m_request = request;
    m_result = {};
    m_control = {};
    m_control.kind = EDeviceMessage::control;
    m_control.control = operation;
    m_control.instance = request.instance;
    m_control.generation = request.device;
    m_control.descriptor = &m_request;
    m_control.descriptor_size = sizeof(SDeviceRequest);
    m_cancelled = m_cancel_sent = m_result_consumed = false;
    const bool setup = (operation == EControl::ensure) || (operation == EControl::transition);
    m_control_phase = (setup && (request.selection != EDeviceSelection::current)) ?
        EControlPhase::instance_access : EControlPhase::send;
    return EDeviceOutcome::success;
}

void CDevicePrep::finish(const EDeviceOutcome outcome) noexcept
{
    m_result = {};
    m_result.instance = m_request.instance;
    m_result.generation = m_generation;
    m_result.operation = m_control.control;
    m_result.failure.outcome = outcome;
    m_control_phase = EControlPhase::local_result;
}

bool CDevicePrep::cancel() noexcept
{
    if ((m_control_phase == EControlPhase::idle) || (m_control_phase == EControlPhase::result) ||
        (m_control_phase == EControlPhase::local_result) || m_cancelled)
    {
        return false;
    }
    m_cancelled = true;
    if (m_control_phase == EControlPhase::auditing) (void)m_prep.m_audit.cancel(m_audit_correlation);
    else if (m_control_phase != EControlPhase::waiting) finish(EDeviceOutcome::cancelled);
    return true;
}

bool CDevicePrep::take_result(SDeviceResult& result) noexcept
{
    if (((m_control_phase != EControlPhase::result) && (m_control_phase != EControlPhase::local_result)) || m_result_consumed)
    {
        return false;
    }
    result = m_result;
    m_result_consumed = true;
    if (m_control_phase == EControlPhase::local_result) m_control_phase = EControlPhase::idle;
    return true;
}

EDeviceOutcome CDevicePrep::request_access(const std::uint64_t instance, const std::uint64_t generation) noexcept
{
    if (m_closed || !m_prep.m_link.token.value)
    {
        return EDeviceOutcome::cancelled;
    }
    if (m_access_phase != EAccessPhase::idle)
    {
        return EDeviceOutcome::busy;
    }
    if (!instance || !generation)
    {
        return EDeviceOutcome::stale;
    }
    if (m_next_slot > INT32_MAX)
    {
        return EDeviceOutcome::exhausted;
    }
    m_access_slot = static_cast<std::int32_t>(m_next_slot++);
    m_instance = instance;
    m_generation = generation;
    m_grant = 0u;
    m_returning = m_closing = false;
    m_access_phase = EAccessPhase::send;
    return EDeviceOutcome::success;
}

bool CDevicePrep::query(const FQuery call, void* const user) noexcept
{
    if (!call || !m_view || m_in_call || m_closed || m_returning || (m_access_phase != EAccessPhase::held))
    {
        return false;
    }
    m_in_call = true;
    const bool result = call(user, *m_view);
    m_in_call = false;
    if (m_returning) return_access();
    return result;
}

void CDevicePrep::return_access() noexcept
{
    m_returning = true;
    if (m_in_call || m_child_hold)
    {
        return;
    }
    m_view = nullptr;
    if (m_access_phase == EAccessPhase::send) m_access_phase = EAccessPhase::idle;
    if (m_access_phase == EAccessPhase::held) m_access_phase = EAccessPhase::returning;
}

void CDevicePrep::close() noexcept
{
    m_closed = true;
    (void)cancel();
    return_access();
}

void CDevicePrep::lost() noexcept
{
    m_lost = true;
    close();
    if (!m_in_call) m_view = nullptr;
}

bool CDevicePrep::retired() noexcept
{
    if (!m_lost || reading() || m_child_hold)
    {
        return false;
    }
    m_access_phase = EAccessPhase::idle;
    if (m_control_phase == EControlPhase::waiting) finish(EDeviceOutcome::cancelled);
    else if (m_control_phase == EControlPhase::result)
    {
        m_control_phase = m_result_consumed ? EControlPhase::idle : EControlPhase::local_result;
    }
    return true;
}

bool CDevicePrep::pending() const noexcept
{
    return (m_control_phase != EControlPhase::idle) || (m_access_phase != EAccessPhase::idle);
}

bool CDevicePrep::progress(bool& continuation) noexcept
{
    switch (m_control_phase)
    {
        case EControlPhase::instance_access:
        {
            if (!m_request.valid())
            {
                finish(EDeviceOutcome::invalid_request);
                break;
            }
            if (m_prep.m_view && !m_prep.m_close_access && (m_prep.m_generation == m_request.instance)) m_control_phase = EControlPhase::audit;
            else
            {
                const EOutcome access = m_prep.request_access(m_request.instance);
                if (access != EOutcome::success) finish((access == EOutcome::busy) ? EDeviceOutcome::busy : EDeviceOutcome::stale);
                else m_control_phase = EControlPhase::acquiring;
            }
            continuation = true;
            break;
        }
        case EControlPhase::acquiring:
        {
            if (m_prep.m_view && !m_prep.m_close_access) m_control_phase = EControlPhase::audit;
            else if (m_prep.m_access_phase == CPrepPeer::EAccessPhase::idle) finish(EDeviceOutcome::stale);
            else break;
            continuation = true;
            break;
        }
        case EControlPhase::audit:
        {
            if (!m_prep.m_view || m_prep.m_close_access)
            {
                finish(EDeviceOutcome::stale);
                break;
            }
            if (m_prep.m_audit.m_request.correlation == UINT64_MAX)
            {
                finish(EDeviceOutcome::exhausted);
                break;
            }
            SAuditRequest request;
            request.correlation = m_prep.m_audit.m_request.correlation + 1u;
            request.config = m_prep.m_view->config;
            request.display = EDisplayMode::none;
            request.limits.attempts = m_request.limits.attempts;
            request.limits.devices = m_request.limits.devices;
            request.limits.queues = m_request.limits.queues;
            request.limits.calls = m_request.limits.calls;
            const EAuditOutcome outcome = m_prep.m_audit.capture(request);
            if (outcome != EAuditOutcome::success) finish((outcome == EAuditOutcome::busy) ? EDeviceOutcome::busy : EDeviceOutcome::query_failed);
            else
            {
                m_audit_correlation = request.correlation;
                m_control_phase = EControlPhase::auditing;
            }
            continuation = true;
            break;
        }
        case EControlPhase::auditing:
        {
            SAuditResult result;
            if (!m_prep.m_audit.take_result(result)) break;
            if (m_prep.compute().pending())
            {
                MV_LOG_IMMEDIATE(info, "Vulkan compute prerequisite audit correlation {} outcome {} published {} cleanup {}",
                    result.correlation, static_cast<unsigned>(result.outcome), result.published, result.cleanup_complete);
            }
            if (result.correlation != m_audit_correlation)
            {
                return false;
            }
            if (m_cancelled || m_closed) finish(EDeviceOutcome::cancelled);
            else if ((result.outcome != EAuditOutcome::success) || !result.published || !result.cleanup_complete)
            {
                finish((result.native_failure.status == EQueryStatus::limited) ? EDeviceOutcome::limit : EDeviceOutcome::query_failed);
                m_result.failure.native = result.native_failure.result;
                m_result.failure.has_native = result.native_failure.has_result;
                m_result.failure.requested = result.native_failure.requested;
                m_result.failure.allowed = result.native_failure.allowed;
                m_result.failure.operation = "fresh Vulkan audit";
            }
            else m_control_phase = EControlPhase::send;
            continuation = true;
            break;
        }
        case EControlPhase::idle:
        case EControlPhase::send:
        case EControlPhase::waiting:
        case EControlPhase::result:
        case EControlPhase::local_result:
        {
            break;
        }
    }
    if (m_closed && (m_prep.m_test == CPrepPeer::ETest::idle))
    {
        SDeviceResult discarded;
        (void)take_result(discarded);
    }
    return true;
}

bool CDevicePrep::receive(const threading::CErasedPodMsg& pod) noexcept
{
    SDeviceMessage message;
    const std::int32_t slot = pod.query_async_slot();
    if (m_lost || (slot < 0) || !pod.copy_payload_to(message) || !message.valid_layout() ||
        (message.outcome > static_cast<std::uint32_t>(EDeviceOutcome::exhausted)))
    {
        return false;
    }
    if (message.kind == EDeviceMessage::result)
    {
        if ((m_control_phase != EControlPhase::waiting) || (slot != m_control_slot) ||
            (message.control != m_control.control) || message.grant)
        {
            return false;
        }
        if (!message.descriptor)
        {
            if (message.descriptor_size || (message.outcome != static_cast<std::uint32_t>(EDeviceOutcome::busy)))
            {
                return false;
            }
            finish(EDeviceOutcome::busy);
            return true;
        }
        if (message.descriptor_size != sizeof(SDeviceResult))
        {
            return false;
        }
        const auto* const result = static_cast<const SDeviceResult*>(message.descriptor);
        if ((result->size != sizeof(SDeviceResult)) || (result->version != 1u))
        {
            return false;
        }
        if (!device_result_valid(*result) || (result->operation != message.control) ||
            (result->instance != message.instance) || (result->generation != message.generation) ||
            (static_cast<std::uint32_t>(result->failure.outcome) != message.outcome))
        {
            return false;
        }
        m_result = *result;
        m_control_phase = EControlPhase::result;
        return true;
    }
    if ((message.kind == EDeviceMessage::closing) && m_late_closing && (slot == m_returned_slot) &&
        (message.instance == m_returned_instance) && (message.generation == m_returned_generation) &&
        (message.grant == m_returned_grant) && !message.descriptor && !message.descriptor_size && !message.outcome)
    {
        m_late_closing = false;
        return true;
    }
    if ((slot != m_access_slot) || (message.instance != m_instance) || (message.generation != m_generation))
    {
        return false;
    }
    if (message.kind == EDeviceMessage::closing)
    {
        if (m_closing || !m_grant || (message.grant != m_grant) || message.descriptor || message.descriptor_size || message.outcome ||
            ((m_access_phase != EAccessPhase::held) && (m_access_phase != EAccessPhase::returning)))
        {
            return false;
        }
        m_closing = true;
        return_access();
        return true;
    }
    if ((message.kind != EDeviceMessage::grant) || (m_access_phase != EAccessPhase::waiting))
    {
        return false;
    }
    if (message.outcome)
    {
        if (message.grant || message.descriptor || message.descriptor_size)
        {
            return false;
        }
        m_access_phase = EAccessPhase::idle;
        return true;
    }
    if (!message.grant || !message.descriptor || (message.descriptor_size != sizeof(SDeviceAccess)))
    {
        return false;
    }
    m_grant = message.grant;
    m_access_phase = EAccessPhase::held;
    if (m_closed || m_returning)
    {
        return_access();
        return true;
    }
    const auto* const view = static_cast<const SDeviceAccess*>(message.descriptor);
    if ((view->size != sizeof(SDeviceAccess)) || (view->version != 1u) || view->reserved || (view->instance != m_instance) ||
        (view->generation != m_generation) || !view->device || !view->resolve || !enabled_device_valid(view->enabled))
    {
        return false;
    }
    m_view = view;
    MV_LOG(info, "Vulkan device consumed grant token {} instance {} device {} grant {}", m_prep.m_link.token.value,
        m_instance, m_generation, m_grant);
    return true;
}

bool CDevicePrep::service(const modules::CCommunication& communication, const connections::SToken token) noexcept
{
    const modules::SDestination destination{ modules::SDestination::EKind::connection, {}, token };
    if ((m_control_phase == EControlPhase::waiting) && m_cancelled && !m_cancel_sent)
    {
        SDeviceMessage message;
        message.kind = EDeviceMessage::cancel;
        const modules::ESubmission sent = communication.submit(destination, threading::make_pod_message(m_control_slot, message));
        if (sent == modules::ESubmission::busy) return true;
        m_cancel_sent = modules::accepted(sent);
        if (sent != modules::ESubmission::accepted)
        {
            return false;
        }
    }
    if (m_control_phase == EControlPhase::send)
    {
        const modules::ESubmission sent = communication.submit(destination, threading::make_pod_message(m_control_slot, m_control));
        if (sent == modules::ESubmission::busy) return true;
        if (modules::accepted(sent)) m_control_phase = EControlPhase::waiting;
        if (sent != modules::ESubmission::accepted)
        {
            return false;
        }
    }
    if (m_control_phase == EControlPhase::result)
    {
        SDeviceMessage message;
        message.kind = EDeviceMessage::result_returned;
        message.control = m_control.control;
        message.instance = m_result.instance;
        message.generation = m_result.generation;
        const modules::ESubmission sent = communication.submit(destination, threading::make_pod_message(m_control_slot, message));
        if (sent == modules::ESubmission::busy) return true;
        if (modules::accepted(sent)) m_control_phase = m_result_consumed ? EControlPhase::idle : EControlPhase::local_result;
        if (sent != modules::ESubmission::accepted)
        {
            return false;
        }
    }
    if ((m_access_phase == EAccessPhase::send) || (m_access_phase == EAccessPhase::returning))
    {
        const bool returning = m_access_phase == EAccessPhase::returning;
        SDeviceMessage message;
        message.kind = returning ? EDeviceMessage::returned : EDeviceMessage::access;
        message.instance = m_instance;
        message.generation = m_generation;
        message.grant = m_grant;
        const modules::ESubmission sent = communication.submit(destination, threading::make_pod_message(m_access_slot, message));
        if (modules::accepted(sent))
        {
            m_access_phase = returning ? EAccessPhase::idle : EAccessPhase::waiting;
            if (returning)
            {
                MV_LOG(info, "Vulkan device published return token {} instance {} device {} grant {}", token.value,
                    m_instance, m_generation, m_grant);
                m_returned_slot = m_access_slot;
                m_returned_instance = m_instance;
                m_returned_generation = m_generation;
                m_returned_grant = m_grant;
                m_late_closing = !m_closing;
            }
        }
        if ((sent != modules::ESubmission::accepted) && (sent != modules::ESubmission::busy))
        {
            return false;
        }
    }
    return true;
}

}   //  namespace rendering::vulkan
