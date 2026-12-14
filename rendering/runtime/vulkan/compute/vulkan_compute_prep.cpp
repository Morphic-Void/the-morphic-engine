
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_compute_prep.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    10 Dec 26
//
//  Prepare and read back a fresh buffer for an installed compute pipeline.

#include "framework/system/system_ids.hpp"
#include <local_type_ids.hpp>
#include "runtime/vulkan/vulkan_peer.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include <cstring>

namespace rendering::vulkan
{

EComputeOutcome CComputePrep::start(const std::uint64_t resource, const SDeviceRequest& request) noexcept
{
    if (m_closed || m_lost || !m_prep.m_link.token.value)
    {
        return EComputeOutcome::closing;
    }
    if ((m_phase != EPhase::idle) || m_return_pending || m_prep.pipelines().status().operation_pending ||
        m_prep.session().operation_pending())
    {
        return EComputeOutcome::busy;
    }
    if (!resource || !request.valid() || (request.purposes != k_purpose_compute) ||
        (request.selection == EDeviceSelection::current))
    {
        return EComputeOutcome::invalid_request;
    }
    if ((m_next_slot > INT32_MAX) || (m_next_operation == UINT64_MAX))
    {
        return EComputeOutcome::exhausted;
    }
    CPipelinePrep& pipelines = m_prep.pipelines();
    const SPipelineDescriptor* const pipeline = pipelines.compute_pipeline(resource, m_memory, m_memory_atom);
    if (!pipeline) return EComputeOutcome::needs_prepare;
    if ((request.instance != pipeline->instance) || (request.device != pipeline->device) ||
        ((request.selection == EDeviceSelection::uuid) &&
         (std::memcmp(request.uuid, pipeline->selected.uuid, VK_UUID_SIZE) != 0)))
    {
        return EComputeOutcome::needs_setup;
    }
    m_slot = static_cast<std::int32_t>(m_next_slot++);
    m_resource = resource;
    m_tuple = {};
    m_tuple.instance = request.instance;
    m_tuple.device = request.device;
    m_tuple.operation = ++m_next_operation;
    m_start = {};
    m_start.resource = resource;
    m_start.buffer_grant = m_tuple.operation;
    m_start.device_grant = pipeline->device_grant;
    m_start.owner = pipeline->selected.owner;
    m_start.capture = pipeline->selected.capture;
    m_start.local = pipeline->selected.local;
    m_report = {};
    m_report.selected = pipeline->selected;
    m_report.operation = m_tuple.operation;
    m_report.resource = resource;
    m_report.device_grant = m_start.device_grant;
    m_report.outcome = EComputeOutcome::success;
    m_cancelled = m_cancel_sent = m_return_pending = m_consumed = m_exposed = m_buffer_started = false;
    m_phase = EPhase::buffer;
    return EComputeOutcome::success;
}

void CComputePrep::finish(const EComputeOutcome outcome) noexcept
{
    if ((m_report.outcome == EComputeOutcome::success) || (outcome == EComputeOutcome::retained))
    {
        m_report.outcome = outcome;
    }
    if (m_exposed && !m_report.execution.buffer_use_quiescent)
    {
        m_phase = EPhase::retained;
        m_report.outcome = EComputeOutcome::retained;
        return;
    }
    m_buffer.request_cleanup();
    m_phase = EPhase::cleanup;
}

bool CComputePrep::cancel() noexcept
{
    if ((m_phase == EPhase::idle) || (m_phase == EPhase::result) || (m_phase == EPhase::retained))
    {
        return false;
    }
    m_cancelled = true;
    m_report.cancelled = 1u;
    if ((m_phase == EPhase::cleanup) && ((m_report.outcome == EComputeOutcome::success) ||
        (m_report.outcome == EComputeOutcome::verification_failed)))
    {
        m_report.outcome = EComputeOutcome::cancelled;
    }
    if ((m_phase != EPhase::waiting) && (m_phase != EPhase::cleanup))
    {
        finish(EComputeOutcome::cancelled);
    }
    return true;
}

bool CComputePrep::progress(bool& continuation) noexcept
{
    if (m_phase == EPhase::buffer)
    {
        CDevicePrep& device = m_prep.devices();
        if (!m_buffer_started)
        {
            if (!device.m_view || device.m_returning || (device.m_instance != m_tuple.instance) ||
                (device.m_generation != m_tuple.device) ||
                (device.m_grant != m_start.device_grant))
            {
                finish(EComputeOutcome::needs_setup);
                continuation = true;
                return true;
            }
            if (!m_buffer.begin(*device.m_view, m_memory, m_memory_atom, m_report))
            {
                finish(EComputeOutcome::needs_setup);
                continuation = true;
                return true;
            }
            m_buffer_started = true;
        }
        if (m_buffer.finished())
        {
            finish(m_report.outcome);
            continuation = true;
            return true;
        }
        if (!m_buffer.advance(m_prep.m_invocation_deadline, continuation))
        {
            return false;
        }
        if (m_buffer.retained())
        {
            m_phase = EPhase::retained;
            m_report.outcome = EComputeOutcome::retained;
        }
        else if (m_buffer.finished()) finish(m_report.outcome);
        else if (m_buffer.ready())
        {
            m_start.buffer = m_buffer.handle();
            if (!m_start.valid()) finish(EComputeOutcome::invalid_request);
            else m_phase = EPhase::send;
        }
    }
    if (m_phase == EPhase::cleanup)
    {
        if (!m_buffer.empty() && !m_buffer.finished() && !m_buffer.retained() &&
            !m_buffer.advance(m_prep.m_invocation_deadline, continuation))
        {
            return false;
        }
        if (m_buffer.retained())
        {
            m_report.outcome = EComputeOutcome::retained;
            m_phase = EPhase::retained;
        }
        else if (m_buffer.empty() || m_buffer.finished())
        {
            m_report.cleanup_complete = (!m_exposed || m_report.execution.execution_cleanup_complete) &&
                (!m_exposed || m_report.execution.buffer_use_quiescent);
            m_phase = EPhase::result;
            m_consumed = m_closed;
            continuation = true;
        }
    }
    if ((m_phase == EPhase::result) && m_closed) m_consumed = true;
    if ((m_phase == EPhase::result) && m_consumed && !m_return_pending)
    {
        m_phase = EPhase::idle;
        continuation = true;
    }
    return true;
}

bool CComputePrep::receive(const threading::CErasedPodMsg& pod) noexcept
{
    SComputeMessage message;
    const std::int32_t slot = pod.query_async_slot();
    if (m_lost || (slot < 0) || !pod.copy_payload_to(message) || !message.valid() ||
        (message.kind != EComputeMessage::result))
    {
        return false;
    }
    if ((slot == m_last_result_slot) && (message.instance == m_last_result.instance) &&
        (message.device == m_last_result.device) && (message.operation == m_last_result.operation) &&
        (message.outcome == m_last_result.outcome))
    {
        return true;
    }
    if ((m_phase != EPhase::waiting) || (slot != m_slot) ||
        (message.instance != m_tuple.instance) || (message.device != m_tuple.device) ||
        (message.operation != m_tuple.operation))
    {
        return false;
    }
    const SComputeExecutionResult* const result = static_cast<const SComputeExecutionResult*>(message.descriptor);
    if ((result->size != sizeof(SComputeExecutionResult)) || (result->version != 1u))
    {
        return false;
    }
    if (!result->valid() || (result->instance != message.instance) || (result->device != message.device) ||
        (result->operation != message.operation) || (result->outcome != static_cast<EComputeOutcome>(message.outcome)) ||
        ((result->outcome != EComputeOutcome::busy) &&
            (result->resource != m_start.resource)) ||
        ((result->outcome == EComputeOutcome::busy) && (result->resource ||
            (result->family != UINT32_MAX) || !result->buffer_use_quiescent || !result->execution_cleanup_complete)))
    {
        return false;
    }
    m_report.execution = *result;
    m_last_result = message;
    m_last_result.descriptor = nullptr;
    m_last_result.descriptor_size = 0u;
    m_last_result_slot = slot;
    m_return_pending = true;
    if (!result->buffer_use_quiescent || !result->execution_cleanup_complete)
    {
        m_report.outcome = EComputeOutcome::retained;
        m_phase = EPhase::retained;
        return true;
    }
    if ((result->submissions == 1u) && (result->completions == 1u) &&
        ((result->outcome == EComputeOutcome::success) || (result->outcome == EComputeOutcome::cancelled)))
    {
        m_buffer.request_readback();
    }
    else m_buffer.request_cleanup();
    m_report.outcome = ((result->outcome == EComputeOutcome::success) && m_cancelled) ?
        EComputeOutcome::cancelled : result->outcome;
    m_phase = EPhase::cleanup;
    return true;
}

bool CComputePrep::service(const modules::CCommunication& communication, const connections::SToken token) noexcept
{
    if (m_lost) return true;
    SComputeMessage message = m_tuple;
    if (m_return_pending) message.kind = EComputeMessage::result_returned;
    else if ((m_phase == EPhase::waiting) && m_cancelled && !m_cancel_sent)
    {
        message.kind = EComputeMessage::cancel;
    }
    else if (m_phase == EPhase::send)
    {
        if (m_cancelled || m_closed ||
            !m_prep.pipelines().prepared(m_resource, EPipelineKind::compute_u32))
        {
            finish(EComputeOutcome::inhibited);
            return true;
        }
        message.kind = EComputeMessage::start;
        message.descriptor = &m_start;
        message.descriptor_size = sizeof(m_start);
    }
    else return true;
    const modules::ESubmission sent = communication.submit(
        { modules::SDestination::EKind::connection, {}, token },
        threading::make_pod_message(m_slot, message));
    if (modules::accepted(sent))
    {
        if (message.kind == EComputeMessage::result_returned) m_return_pending = false;
        else if (message.kind == EComputeMessage::start)
        {
            m_exposed = true;
            m_phase = EPhase::waiting;
        }
        else m_cancel_sent = true;
    }
    return (sent == modules::ESubmission::accepted) || (sent == modules::ESubmission::busy);
}

bool CComputePrep::take_result(SComputeReport& report) noexcept
{
    if (((m_phase != EPhase::result) && (m_phase != EPhase::retained)) || m_consumed)
    {
        return false;
    }
    report = m_report;
    m_consumed = true;
    if ((m_phase == EPhase::result) && !m_return_pending) m_phase = EPhase::idle;
    return true;
}

void CComputePrep::close() noexcept
{
    m_closed = true;
    (void)cancel();
    if (m_phase == EPhase::result) m_consumed = true;
}

void CComputePrep::lost() noexcept
{
    m_lost = true;
    close();
}

void CComputePrep::retired() noexcept
{
    if (!m_lost) return;
    m_exposed = m_return_pending = false;
    if (m_phase == EPhase::waiting)
    {
        m_report.outcome = EComputeOutcome::retained;
        m_phase = EPhase::retained;
    }
}

bool CComputePrep::pending() const noexcept
{
    return (m_phase != EPhase::idle) || m_return_pending || m_buffer.pending();
}

}   // namespace rendering::vulkan
