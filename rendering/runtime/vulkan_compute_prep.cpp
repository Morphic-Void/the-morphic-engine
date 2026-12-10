
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_compute_prep.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    10 Dec 26
//
//  RenderPrep's fresh compute prerequisite, sole buffer and owned value report.

#include "framework/system/system_ids.hpp"
#include <local_type_ids.hpp>
#include "runtime/vulkan_peer.hpp"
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
        m_prep.pipelines().status().effects_pending || m_prep.session().operation_pending())
    {
        return EComputeOutcome::busy;
    }
    if (!resource || !request.valid() || (request.purposes != k_purpose_compute) ||
        (request.selection == EDeviceSelection::current))
    {
        return EComputeOutcome::invalid_request;
    }
    if (m_prep.session().compute_gate_pending())
    {
        return EComputeOutcome::inhibited;
    }
    if ((m_next_slot > INT32_MAX) || (m_next_operation == UINT64_MAX) || (m_epoch == UINT64_MAX))
    {
        return EComputeOutcome::exhausted;
    }
    m_pipeline = m_prep.pipelines().hold_compute(resource);
    if (!m_pipeline) return EComputeOutcome::needs_prepare;
    if ((request.instance != m_pipeline->instance) || (request.device != m_pipeline->device))
    {
        m_prep.pipelines().release_compute(resource);
        m_pipeline = nullptr;
        return EComputeOutcome::needs_setup;
    }
    const EDeviceOutcome ensured = m_prep.devices().control(EControl::ensure, request);
    if (ensured != EDeviceOutcome::success)
    {
        m_prep.pipelines().release_compute(resource);
        m_pipeline = nullptr;
        return (ensured == EDeviceOutcome::busy) ? EComputeOutcome::busy : EComputeOutcome::needs_setup;
    }
    m_pin = true;
    m_inhibited = false;
    m_slot = static_cast<std::int32_t>(m_next_slot++);
    m_ensure_slot = m_prep.devices().m_control_slot;
    m_resource = resource;
    m_request = request;
    m_tuple = {};
    m_tuple.instance = request.instance;
    m_tuple.device = request.device;
    m_tuple.operation = ++m_next_operation;
    m_start = {};
    m_start.resource = resource;
    m_start.buffer_grant = m_tuple.operation;
    m_start.device_grant = m_pipeline->device_grant;
    m_start.epoch = m_epoch;
    m_report = {};
    m_report.operation = m_tuple.operation;
    m_report.resource = resource;
    m_report.device_grant = m_start.device_grant;
    m_report.outcome = EComputeOutcome::success;
    m_cancelled = m_cancel_sent = m_return_pending = m_consumed = m_exposed = m_buffer_started = false;
    m_phase = EPhase::ensuring;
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
    if (m_phase == EPhase::ensuring)
    {
        if (m_ensure_slot == m_prep.devices().m_control_slot) (void)m_prep.devices().cancel();
    }
    else if (m_phase != EPhase::waiting && m_phase != EPhase::cleanup)
    {
        finish(EComputeOutcome::cancelled);
    }
    return true;
}

void CComputePrep::inhibit(const std::uint64_t epoch, const EExecutionReason reason) noexcept
{
    if (epoch <= m_epoch) return;
    m_epoch = epoch;
    m_inhibited = true;
    if ((m_phase != EPhase::idle) && (m_phase != EPhase::result))
    {
        if (m_phase != EPhase::waiting) (void)cancel();
        if ((m_phase != EPhase::waiting) && (reason == EExecutionReason::affected_change))
        {
            m_report.outcome = EComputeOutcome::invalidated;
        }
    }
}

bool CComputePrep::facts() noexcept
{
    const SSelectionView* view{};
    const SDeviceResult::SIdentity& selected = m_device_result.selected;
    const EDeviceOutcome pinned = m_prep.m_audit.pin_selection(m_prep.m_link, m_device_result.instance,
        selected.owner, selected.capture, view);
    if (pinned == EDeviceOutcome::busy) return true;
    if ((pinned != EDeviceOutcome::success) || !view || !view->facts)
    {
        finish(EComputeOutcome::stale);
        return true;
    }
    const SAuditFacts& facts = *view->facts;
    const SAuditDevice* device{};
    for (std::size_t i = 0u; i < facts.devices.size(); ++i)
    {
        if (facts.devices[i].id == selected.local) device = &facts.devices[i];
    }
    SComputeRequirements required;
    required.local[0] = 64u;
    required.groups[0] = 4u;
    required.storage_bytes = 1024u;
    const bool valid = (view->owner == selected.owner) && (view->capture == selected.capture) &&
        (view->instance == m_device_result.instance) && device &&
        (std::memcmp(device->identity.deviceUUID, selected.uuid, VK_UUID_SIZE) == 0) &&
        (compute_eligibility(facts, *device, required).status == EEligibility::eligible) &&
        device->properties.limits.nonCoherentAtomSize &&
        (device->memory.memoryTypeCount <= VK_MAX_MEMORY_TYPES) &&
        (device->memory.memoryHeapCount <= VK_MAX_MEMORY_HEAPS);
    if (valid)
    {
        m_memory = device->memory;
        m_memory_atom = device->properties.limits.nonCoherentAtomSize;
        m_report.selected = selected;
    }
    if (!m_prep.m_audit.return_selection(m_prep.m_link, selected.capture, m_device_result.instance))
    {
        return false;
    }
    if (!valid) finish(EComputeOutcome::unsupported);
    else m_phase = EPhase::buffer;
    return true;
}

bool CComputePrep::progress(bool& continuation) noexcept
{
    if (m_phase == EPhase::ensuring)
    {
        CDevicePrep& devices = m_prep.devices();
        if (m_closed && devices.m_closed)
        {
            finish(EComputeOutcome::cancelled);
        }
        else if (m_ensure_slot != devices.m_control_slot)
        {
            finish(EComputeOutcome::stale);
        }
        else if (!devices.take_result(m_device_result))
        {
            return true;
        }
        else
        {
            MV_LOG_IMMEDIATE(info, "Vulkan compute prerequisite terminal operation {} outcome {} instance {} device {} capture {}",
                m_tuple.operation, static_cast<unsigned>(m_device_result.failure.outcome), m_device_result.instance,
                m_device_result.generation, m_device_result.selected.capture);
            if (m_cancelled || m_closed) finish(EComputeOutcome::cancelled);
            else if ((m_start.epoch != m_epoch) || m_inhibited) finish(EComputeOutcome::inhibited);
            else if ((m_device_result.failure.outcome != EDeviceOutcome::success) ||
                (m_device_result.instance != m_pipeline->instance) ||
                (m_device_result.generation != m_pipeline->device) ||
                !m_device_result.selected.capture) finish(EComputeOutcome::needs_setup);
            else
            {
                m_start.owner = m_device_result.selected.owner;
                m_start.capture = m_device_result.selected.capture;
                m_start.local = m_device_result.selected.local;
                m_phase = EPhase::facts;
            }
        }
        m_ensure_slot = -1;
        continuation = true;
    }
    if (m_phase == EPhase::facts)
    {
        if (!facts()) return false;
        continuation = true;
    }
    if (m_phase == EPhase::buffer)
    {
        CDevicePrep& device = m_prep.devices();
        if (!m_buffer_started)
        {
            if (!device.m_view || device.m_returning || (device.m_instance != m_device_result.instance) ||
                (device.m_generation != m_device_result.generation) ||
                (device.m_grant != m_start.device_grant))
            {
                finish(EComputeOutcome::needs_setup);
                continuation = true;
                return true;
            }
            m_access = *device.m_view;
            if (!enabled_device_satisfies(m_access.enabled, m_device_result.enabled) ||
                !m_buffer.begin(m_access, m_memory, m_memory_atom, m_report))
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
            if (m_pin)
            {
                m_prep.pipelines().release_compute(m_resource);
                m_pin = false;
            }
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
            ((result->resource != m_start.resource) || (result->epoch != m_start.epoch))) ||
        ((result->outcome == EComputeOutcome::busy) && (result->resource || result->epoch ||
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
        if (m_cancelled || m_closed || m_inhibited || m_prep.session().compute_gate_pending() ||
            (m_start.epoch != m_epoch) ||
            !m_prep.pipelines().compute_available(m_resource))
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
    if (!m_return_pending) m_phase = EPhase::idle;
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
    return (m_phase != EPhase::idle) || m_return_pending || m_pin || m_buffer.pending();
}

}   // namespace rendering::vulkan
