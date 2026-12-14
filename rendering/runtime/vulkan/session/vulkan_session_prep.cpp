
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_session_prep.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    09 Dec 26
//
//  Submit a prepared triangle against the active window and retain its result.

#include "framework/system/system_ids.hpp"
#include <local_type_ids.hpp>
#include "runtime/vulkan/vulkan_peer.hpp"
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
    if ((m_phase != EPhase::idle) || m_return_pending || m_prep.compute().pending() ||
        m_prep.pipelines().status().operation_pending)
    {
        return ESessionOutcome::busy;
    }
    if (!resource || !request.valid() || !(request.purposes & k_purpose_presentation) ||
        (request.selection == EDeviceSelection::current))
    {
        return ESessionOutcome::invalid_request;
    }
    if ((m_next_slot > INT32_MAX) || (m_next_session == UINT64_MAX))
    {
        return ESessionOutcome::exhausted;
    }
    const SPipelineDescriptor* const pipeline = m_prep.pipelines().prepared(resource, EPipelineKind::graphics_triangle);
    if (!pipeline || !pipeline->surface.surface)
    {
        return ESessionOutcome::needs_prepare;
    }
    if ((pipeline->instance != request.instance) || (request.device && (pipeline->device != request.device)) ||
        ((request.selection == EDeviceSelection::uuid) &&
         (std::memcmp(request.uuid, pipeline->selected.uuid, VK_UUID_SIZE) != 0)))
    {
        return ESessionOutcome::needs_setup;
    }
    m_slot = static_cast<std::int32_t>(m_next_slot++);
    m_request = {};
    m_request.resource = resource;
    m_request.frame_budget = frame_budget;
    m_request.binding = pipeline->surface;
    m_request.owner = pipeline->selected.owner;
    m_request.capture = pipeline->selected.capture;
    m_request.local = pipeline->selected.local;
    m_tuple = {};
    m_tuple.instance = request.instance;
    m_tuple.device = pipeline->device;
    m_tuple.session = ++m_next_session;
    m_result = {};
    m_consumed = m_stop = m_cancel = m_stop_sent = false;
    m_phase = EPhase::send;
    return ESessionOutcome::success;
}

void CSessionPrep::local_result(const ESessionOutcome outcome) noexcept
{
    m_result = {};
    m_result.instance = m_tuple.instance;
    m_result.device = m_tuple.device;
    m_result.session = m_tuple.session;
    m_result.resource = m_request.resource;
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
    m_return_pending = false;
    if ((m_phase == EPhase::waiting) || (m_phase == EPhase::send)) local_result(ESessionOutcome::closing);
}

bool CSessionPrep::pending() const noexcept
{
    return (m_phase != EPhase::idle) || m_return_pending;
}

bool CSessionPrep::progress(bool& continuation) noexcept
{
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
            (result->binding.provider != m_request.binding.provider) ||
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

bool CSessionPrep::service(const modules::CCommunication& communication, const connections::SToken token) noexcept
{
    if (m_lost) return true;
    const modules::SDestination destination{ modules::SDestination::EKind::connection, {}, token };
    SSessionMessage message = m_tuple;
    if (m_return_pending) message.kind = ESessionMessage::result_returned;
    else if ((m_phase == EPhase::waiting) && m_stop && !m_stop_sent)
    {
        message.kind = m_cancel ? ESessionMessage::cancel : ESessionMessage::stop;
    }
    else if (m_phase == EPhase::send)
    {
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
