
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_selection_peer.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    08 Dec 26
//
//  Reciprocal selection pins use the existing exact-link native retirement barrier.

#include "framework/system/system_ids.hpp"
#include <local_type_ids.hpp>
#include "runtime/vulkan_peer.hpp"
#include "framework/threading/messages/message_helpers.hpp"

namespace rendering::vulkan
{

EDeviceOutcome COwnerPeer::request_selection(const std::uint64_t instance, const std::uint64_t owner,
    const std::uint64_t capture) noexcept
{
    if (m_closed || !m_link.token.value)
    {
        return EDeviceOutcome::cancelled;
    }
    if (selection_pending() || m_committed)
    {
        return EDeviceOutcome::busy;
    }
    if (!instance || (instance != m_generation) || !m_active || (static_cast<bool>(owner) != static_cast<bool>(capture)))
    {
        return EDeviceOutcome::stale;
    }
    if (m_next_selection_slot > INT32_MAX)
    {
        return EDeviceOutcome::exhausted;
    }
    m_selection_slot = static_cast<std::int32_t>(m_next_selection_slot++);
    m_selection_request = {};
    m_selection_request.instance = instance;
    m_selection_request.owner = owner;
    m_selection_request.capture = capture;
    m_selection_close = m_selection_closing = false;
    m_selection_outcome = EDeviceOutcome::success;
    //  This state protects our parent instance before the request can expose a map.
    m_selection_phase = ESelectionPhase::send;
    return EDeviceOutcome::success;
}

void COwnerPeer::return_selection() noexcept
{
    m_selection_close = true;
    m_selection_view = nullptr;
    if (m_selection_phase == ESelectionPhase::send) m_selection_phase = ESelectionPhase::idle;
    if (m_selection_phase == ESelectionPhase::held) m_selection_phase = ESelectionPhase::returning;
}

bool COwnerPeer::local_quiescent(const SWorkerLink& link) const noexcept
{
    //  Never wait for our exposed instance backing to retire before reporting
    //  completion of local reads of the peer's selection backing.
    return m_lost && m_link.matches(link) && !m_selection_view && !m_devices.reading();
}

bool COwnerPeer::receive_selection(const threading::CErasedPodMsg& pod, const bool) noexcept
{
    SSelectionMessage message;
    const std::int32_t slot = pod.query_async_slot();
    if (m_lost || (slot < 0) || !pod.copy_payload_to(message) || !message.valid_layout() ||
        (message.outcome > static_cast<std::uint32_t>(EDeviceOutcome::exhausted)))
    {
        return false;
    }
    if ((message.kind == ESelectionMessage::closing) && m_selection_late_closing &&
        (slot == m_selection_returned_slot) && (message.instance == m_selection_returned.instance) &&
        (message.owner == m_selection_returned.owner) && (message.capture == m_selection_returned.capture) &&
        !message.view && !message.view_size && !message.outcome)
    {
        m_selection_late_closing = false;
        return true;
    }
    if ((slot != m_selection_slot) || (message.instance != m_selection_request.instance))
    {
        return false;
    }
    if (message.kind == ESelectionMessage::closing)
    {
        if (m_selection_closing || ((m_selection_phase != ESelectionPhase::held) &&
            (m_selection_phase != ESelectionPhase::returning)) || (message.owner != m_selection_request.owner) ||
            (message.capture != m_selection_request.capture) || message.view || message.view_size || message.outcome)
        {
            return false;
        }
        m_selection_closing = true;
        return_selection();
        return true;
    }
    if ((message.kind != ESelectionMessage::grant) || (m_selection_phase != ESelectionPhase::waiting) ||
        (m_selection_request.owner && (message.owner != m_selection_request.owner)) ||
        (m_selection_request.capture && (message.capture != m_selection_request.capture)))
    {
        return false;
    }
    m_selection_outcome = static_cast<EDeviceOutcome>(message.outcome);
    if (m_selection_outcome != EDeviceOutcome::success)
    {
        if (message.view || message.view_size)
        {
            return false;
        }
        m_selection_phase = ESelectionPhase::idle;
        return true;
    }
    if (!message.owner || !message.capture || !message.view || (message.view_size != sizeof(SSelectionView)))
    {
        return false;
    }
    m_selection_request.owner = message.owner;
    m_selection_request.capture = message.capture;
    m_selection_phase = ESelectionPhase::held;
    //  A late grant is returned without touching its descriptor after closure.
    if (m_closed || m_selection_close)
    {
        return_selection();
        return true;
    }
    const SSelectionView& view = *message.view;
    if ((view.size != sizeof(SSelectionView)) || (view.version != 1u) || view.reserved ||
        (view.link.token.value != m_link.token.value) || (view.link.local.value != m_link.remote.value) ||
        (view.link.remote.value != m_link.local.value) || (view.instance != message.instance) ||
        (view.owner != message.owner) || (view.capture != message.capture) || !view.facts ||
        (view.count > 64u) || (view.count && !view.devices))
    {
        return false;
    }
    m_selection_view = &view;
    return true;
}

bool COwnerPeer::service_selection(const modules::CCommunication& communication, const connections::SToken token) noexcept
{
    if ((m_selection_phase != ESelectionPhase::send) && (m_selection_phase != ESelectionPhase::returning))
    {
        return true;
    }
    const bool returning = m_selection_phase == ESelectionPhase::returning;
    SSelectionMessage message = m_selection_request;
    message.kind = returning ? ESelectionMessage::returned : ESelectionMessage::request;
    const modules::ESubmission sent = communication.submit({ modules::SDestination::EKind::connection, {}, token },
        threading::make_pod_message(m_selection_slot, message));
    if (modules::accepted(sent))
    {
        m_selection_phase = returning ? ESelectionPhase::idle : ESelectionPhase::waiting;
        if (returning)
        {
            m_selection_returned = message;
            m_selection_returned_slot = m_selection_slot;
            m_selection_late_closing = !m_selection_closing;
            MV_LOG(info, "Vulkan selection published return token {} slot {} instance {} owner {} capture {}", token.value,
                m_selection_slot, message.instance, message.owner, message.capture);
        }
    }
    return (sent == modules::ESubmission::accepted) || (sent == modules::ESubmission::busy);
}

bool CPrepPeer::settle_selection() noexcept
{
    if (m_selection_reply.view && !m_audit.return_selection(m_link, m_selection_reply.capture, m_selection_reply.instance))
    {
        return false;
    }
    if (m_selection_reply.view)
    {
        MV_LOG(info, "Vulkan selection settled token {} slot {} instance {} owner {} capture {} exposed {}", m_link.token.value,
            m_selection_slot, m_selection_reply.instance, m_selection_reply.owner, m_selection_reply.capture, m_selection_exposed);
    }
    m_selection_reply = {};
    m_selection_slot = -1;
    m_selection_exposed = m_selection_output = m_selection_closing = false;
    return true;
}

bool CPrepPeer::receive_selection(const threading::CErasedPodMsg& pod, const bool peer_closed) noexcept
{
    SSelectionMessage message;
    const std::int32_t slot = pod.query_async_slot();
    if (m_lost || (slot < 0) || !pod.copy_payload_to(message) || !message.valid_layout() ||
        message.view || message.view_size || message.outcome)
    {
        return false;
    }
    if (message.kind == ESelectionMessage::returned)
    {
        if (!m_selection_exposed || (slot != m_selection_slot) || (message.instance != m_selection_reply.instance) ||
            (message.owner != m_selection_reply.owner) || (message.capture != m_selection_reply.capture))
        {
            return false;
        }
        return settle_selection();
    }
    if (peer_closed || (message.kind != ESelectionMessage::request) || (slot <= m_last_selection_slot) ||
        (m_selection_slot >= 0) || !message.instance || (static_cast<bool>(message.owner) != static_cast<bool>(message.capture)))
    {
        return false;
    }
    m_last_selection_slot = m_selection_slot = slot;
    m_selection_reply = message;
    m_selection_reply.kind = ESelectionMessage::grant;
    const SSelectionView* view{};
    EDeviceOutcome outcome = m_closed ? EDeviceOutcome::cancelled : EDeviceOutcome::stale;
    if (!m_closed && !m_close_access && m_view && (m_generation == message.instance))
    {
        outcome = m_audit.pin_selection(m_link, message.instance, message.owner, message.capture, view);
    }
    m_selection_reply.outcome = static_cast<std::uint32_t>(outcome);
    if (view)
    {
        m_selection_reply.owner = view->owner;
        m_selection_reply.capture = view->capture;
        m_selection_reply.view = view;
        m_selection_reply.view_size = sizeof(SSelectionView);
    }
    m_selection_output = true;
    m_selection_closing = false;
    return true;
}

bool CPrepPeer::service_selection(const modules::CCommunication& communication, const connections::SToken token) noexcept
{
    const modules::SDestination destination{ modules::SDestination::EKind::connection, {}, token };
    if (m_selection_output)
    {
        const modules::ESubmission sent = communication.submit(destination, threading::make_pod_message(m_selection_slot, m_selection_reply));
        if (sent == modules::ESubmission::busy) return true;
        if (modules::accepted(sent))
        {
            m_selection_output = false;
            m_selection_exposed = m_selection_reply.view != nullptr;
            if (m_selection_exposed)
            {
                MV_LOG(info, "Vulkan selection published grant token {} slot {} instance {} owner {} capture {}", token.value,
                    m_selection_slot, m_selection_reply.instance, m_selection_reply.owner, m_selection_reply.capture);
            }
            if (!m_selection_exposed) m_selection_slot = -1;
        }
        if (sent != modules::ESubmission::accepted)
        {
            return false;
        }
    }
    if (m_selection_exposed && (m_closed || m_close_access) && !m_selection_closing)
    {
        SSelectionMessage message = m_selection_reply;
        message.kind = ESelectionMessage::closing;
        message.view = nullptr;
        message.view_size = 0u;
        const modules::ESubmission sent = communication.submit(destination, threading::make_pod_message(m_selection_slot, message));
        m_selection_closing = modules::accepted(sent);
        return (sent == modules::ESubmission::accepted) || (sent == modules::ESubmission::busy);
    }
    return true;
}

}   //  namespace rendering::vulkan
