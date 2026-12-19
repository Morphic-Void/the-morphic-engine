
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
#include "runtime/vulkan/vulkan_peer.hpp"
#include "framework/threading/messages/message_helpers.hpp"

namespace rendering::vulkan
{

EDeviceOutcome CDevicePrep::control(const EControl operation, const SDeviceRequest& request) noexcept
{
    if (m_closed || !m_prep.m_link.token.value)
    {
        return EDeviceOutcome::cancelled;
    }
    if ((m_control_phase != EControlPhase::idle) || (m_prep.m_control_phase != CPrepPeer::EControlPhase::idle))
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
    m_result = {};
    m_control = {};
    m_control.kind = EDeviceMessage::control;
    m_control.control = operation;
    m_control.instance = request.instance;
    m_control.generation = request.device;
    m_setup = {};
    m_setup.request = request;
    m_setup.fixture = m_prep.m_qualification.device_fixture();
    m_setup.session_fixture = m_prep.m_qualification.session_fixture();
    m_control.descriptor = &m_setup;
    m_control.descriptor_size = sizeof(m_setup);
    m_cancelled = m_cancel_sent = m_result_consumed = false;
    const bool setup = (operation == EControl::ensure) || (operation == EControl::transition);
    m_control_phase = setup ? EControlPhase::instance_access : EControlPhase::send;
    if (setup && !request.valid())
    {
        finish(EDeviceOutcome::invalid_request);
        return EDeviceOutcome::success;
    }
    if (setup && (request.selection == EDeviceSelection::current))
    {
        if ((request.instance == m_selection.instance) && (request.owner == m_selection.owner) &&
            (request.capture == m_selection.capture) && m_prep.m_view && !m_prep.m_close_access)
        {
            m_setup.selection = m_selection;
        }
        else
        {
            const SSelectionView* view{};
            const EDeviceOutcome outcome = m_prep.m_audit.pin_selection(m_prep.m_link, request.instance,
                request.owner, request.capture, view);
            if (outcome != EDeviceOutcome::success)
            {
                finish(outcome);
                return EDeviceOutcome::success;
            }
            m_snapshot = true;
            m_setup.selection = *view;
        }
        m_control_phase = EControlPhase::send;
    }
    return EDeviceOutcome::success;
}

void CDevicePrep::finish(const EDeviceOutcome outcome) noexcept
{
    // A reentrant close is settled by discover_step after the native call returns.
    if (!m_prep.m_in_call && !m_discovery.finished())
    {
        m_discovery.invalidate();
    }
    release_snapshot();
    m_result = {};
    m_result.instance = m_setup.request.instance;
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
    if (m_control_phase != EControlPhase::waiting) finish(EDeviceOutcome::cancelled);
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
            if (m_prep.m_view && !m_prep.m_close_access && (m_prep.m_generation == m_setup.request.instance)) m_control_phase = EControlPhase::discover;
            else
            {
                const EOutcome access = m_prep.request_access(m_setup.request.instance);
                if (access != EOutcome::success) finish((access == EOutcome::busy) ? EDeviceOutcome::busy : EDeviceOutcome::stale);
                else m_control_phase = EControlPhase::acquiring;
            }
            continuation = true;
            break;
        }
        case EControlPhase::acquiring:
        {
            if (m_prep.m_view && !m_prep.m_close_access) m_control_phase = EControlPhase::discover;
            else if (m_prep.m_access_phase == CPrepPeer::EAccessPhase::idle) finish(EDeviceOutcome::stale);
            else break;
            continuation = true;
            break;
        }
        case EControlPhase::discover:
        case EControlPhase::discovering:
        {
            discover_step();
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
        if (m_setup.selection.capture)
        {
            MV_LOG(info, "Vulkan selection used token {} slot {} instance {} owner {} capture {}",
                m_prep.m_link.token.value, slot, m_setup.request.instance, m_setup.selection.owner, m_setup.selection.capture);
        }
        if (result->old_retired || !result->generation) m_selected = {};
        if ((result->failure.outcome == EDeviceOutcome::success) && m_setup.selection.capture)
        {
            m_selected = result->selected;
            m_prep.m_qualification.observe_selection(slot, m_setup.selection, *result);
        }
        release_snapshot();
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
        (view->generation != m_generation) || !view->children || !view->device || !view->resolve || !enabled_device_valid(view->enabled))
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
