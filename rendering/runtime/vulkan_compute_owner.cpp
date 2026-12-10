
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_compute_owner.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    10 Dec 26
//
//  Rendering's authenticated one-shot compute conversation and use retirement.

#include "framework/system/system_ids.hpp"
#include <local_type_ids.hpp>
#include "runtime/vulkan_peer.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "platform/threading/awake_clock.hpp"
#include <cstring>

namespace rendering::vulkan
{

static bool same_compute(const SComputeMessage& a, const SComputeMessage& b) noexcept
{
    return (a.instance == b.instance) && (a.device == b.device) && (a.operation == b.operation);
}

void CComputeOwner::ensured(const SDevicePlan& plan, const std::uint64_t epoch) noexcept
{
    m_ensure_epoch = 0u;
    if (!epoch || (epoch != m_epoch) || m_lost || m_owner.m_closed ||
        m_owner.m_instance_drain || m_owner.device_draining() ||
        (plan.enabled.queues.compute == k_no_queue) ||
        (plan.capture == m_boundary_capture))
    {
        return;
    }
    m_ensure = plan;
    m_ensure_epoch = epoch;
    m_inhibited = false;
    m_closed = false;
}

void CComputeOwner::inhibit(const std::uint64_t epoch, const EExecutionReason reason) noexcept
{
    if (epoch <= m_epoch) return;
    m_epoch = epoch;
    m_boundary_capture = m_ensure.capture;
    m_ensure_epoch = 0u;
    m_inhibited = true;
    if ((m_phase == EPhase::native) && !m_result.submissions)
    {
        m_native.cancel();
        if ((m_result.outcome == EComputeOutcome::success) || (m_result.outcome == EComputeOutcome::cancelled))
        {
            m_result.outcome = (reason == EExecutionReason::affected_change) ?
                EComputeOutcome::invalidated : EComputeOutcome::inhibited;
        }
    }
}

void CComputeOwner::unexposed_epoch(const std::uint64_t epoch) noexcept
{
    if (!pending() && (epoch > m_epoch) && !m_lost && !m_closed)
    {
        m_epoch = epoch;
        m_ensure_epoch = 0u;
        m_inhibited = true;
    }
}

void CComputeOwner::busy(const SComputeMessage& message, const std::int32_t slot) noexcept
{
    m_busy_slot = slot;
    m_busy_tuple = message;
    m_busy_tuple.descriptor = nullptr;
    m_busy_tuple.descriptor_size = 0u;
    m_busy_result = {};
    m_busy_result.instance = message.instance;
    m_busy_result.device = message.device;
    m_busy_result.operation = message.operation;
    m_busy_result.buffer_grant = message.operation;
    m_busy_result.outcome = EComputeOutcome::busy;
    m_busy_result.buffer_use_quiescent = 1u;
    m_busy_result.execution_cleanup_complete = 1u;
}

void CComputeOwner::finish(const EComputeOutcome outcome) noexcept
{
    if ((m_result.outcome == EComputeOutcome::success) || (outcome == EComputeOutcome::retained))
    {
        m_result.outcome = outcome;
    }
    if (m_native.pending())
    {
        m_native.cancel();
        m_phase = EPhase::native;
        return;
    }
    if (m_pin)
    {
        if (!m_owner.pipelines().release(m_start.resource))
        {
            m_result.outcome = EComputeOutcome::retained;
            m_phase = EPhase::retained;
            return;
        }
        m_pin = false;
    }
    if (m_reserved)
    {
        m_owner.release_workload(EPipelineKind::compute_u32);
        m_reserved = false;
    }
    m_result.buffer_use_quiescent = 1u;
    m_result.execution_cleanup_complete = 1u;
    m_phase = EPhase::result;
}

bool CComputeOwner::receive(const threading::CErasedPodMsg& pod, const bool peer_closed) noexcept
{
    SComputeMessage message;
    const std::int32_t slot = pod.query_async_slot();
    if (m_lost || (slot < 0) || !pod.copy_payload_to(message) || !message.valid())
    {
        return false;
    }
    if (message.kind == EComputeMessage::result_returned)
    {
        if (((slot == m_returned_slot) && same_compute(message, m_last_tuple)) ||
            ((slot == m_returned_busy_slot) && same_compute(message, m_last_busy_tuple)))
        {
            return true;
        }
        if ((slot == m_busy_slot) && same_compute(message, m_busy_tuple) && m_busy_exposed)
        {
            m_returned_busy_slot = m_busy_slot;
            m_last_busy_tuple = m_busy_tuple;
            m_busy_slot = -1;
            m_busy_exposed = false;
            return true;
        }
        if ((slot != m_slot) || !same_compute(message, m_tuple) || !m_exposed ||
            ((m_phase != EPhase::retained) && (m_native.pending() || m_pin)))
        {
            return false;
        }
        m_last_tuple = m_tuple;
        m_returned_slot = m_slot;
        m_exposed = false;
        m_slot = -1;
        if (m_phase != EPhase::retained) m_phase = EPhase::idle;
        return true;
    }
    if (message.kind == EComputeMessage::cancel)
    {
        if ((slot == m_slot) && same_compute(message, m_tuple))
        {
            cancel();
            return true;
        }
        if ((slot == m_busy_slot) && same_compute(message, m_busy_tuple))
        {
            return true;
        }
        if ((slot == m_returned_slot) && same_compute(message, m_last_tuple))
        {
            return true;
        }
        return (slot == m_returned_busy_slot) && same_compute(message, m_last_busy_tuple);
    }
    if (peer_closed || (message.kind != EComputeMessage::start) || (slot <= m_last_slot) ||
        (message.operation <= m_last_operation) || (m_busy_slot >= 0) ||
        !m_owner.m_device.live() || (message.instance != m_owner.m_device.access().instance) ||
        (message.device != m_owner.m_generation))
    {
        return false;
    }
    m_last_slot = slot;
    m_last_operation = message.operation;
    if ((m_phase != EPhase::idle) || m_owner.m_workload_reserved)
    {
        busy(message, slot); // No descriptor dereference on the fixed busy path.
        return true;
    }
    m_slot = slot;
    m_tuple = message;
    m_tuple.descriptor = nullptr;
    m_tuple.descriptor_size = 0u;
    const SComputeStart* const request = static_cast<const SComputeStart*>(message.descriptor);
    if ((request->size != sizeof(SComputeStart)) || (request->version != 1u))
    {
        return false;
    }
    m_start = *request;
    if (!m_start.valid() || (m_start.buffer_grant != message.operation))
    {
        return false;
    }
    m_result = {};
    m_result.instance = message.instance;
    m_result.device = message.device;
    m_result.operation = message.operation;
    m_result.resource = m_start.resource;
    m_result.buffer_grant = m_start.buffer_grant;
    m_result.epoch = m_start.epoch;
    m_result.outcome = EComputeOutcome::success;
    if (m_closed || m_owner.m_closed || m_owner.m_instance_drain || m_owner.device_draining())
    {
        finish(EComputeOutcome::closing);
        return true;
    }
    if (m_inhibited || (m_ensure_epoch != m_epoch) || (m_start.epoch != m_epoch) ||
        (m_start.owner != m_ensure.owner) || (m_start.capture != m_ensure.capture) ||
        (m_start.local != m_ensure.local) || (m_start.device_grant != m_owner.m_grant) ||
        !m_owner.m_grant_exposed ||
        !enabled_device_satisfies(m_owner.m_device.access().enabled, m_ensure.enabled) ||
        (m_ensure.physical != m_owner.m_device.plan().physical))
    {
        finish(EComputeOutcome::stale);
        return true;
    }
    const SPipelineDescriptor* const pipeline = m_owner.pipelines().acquire(m_start.resource);
    if (!pipeline)
    {
        finish(EComputeOutcome::needs_prepare);
        return true;
    }
    m_pin = true;
    if ((pipeline->kind != EPipelineKind::compute_u32) || !pipeline->pipeline || !pipeline->layout ||
        !pipeline->descriptor_set_layout || (pipeline->device_grant != m_start.device_grant) ||
        (pipeline->device != message.device) || (pipeline->instance != message.instance) ||
        (std::memcmp(pipeline->selected.uuid, m_ensure.identity.deviceUUID, VK_UUID_SIZE) != 0))
    {
        finish(EComputeOutcome::needs_prepare);
        return true;
    }
    const std::uint32_t family = m_ensure.enabled.queues.compute;
    const VkQueue queue = m_owner.m_device.queue(family);
    if ((family == k_no_queue) || !queue)
    {
        finish(EComputeOutcome::needs_setup);
        return true;
    }
    if (!m_owner.reserve_workload(EPipelineKind::compute_u32))
    {
        finish(EComputeOutcome::busy);
        return true;
    }
    m_reserved = true;
    SComputeSetup setup;
    setup.access = m_owner.m_device.access();
    setup.queue = queue;
    setup.family = family;
    setup.pipeline = pipeline->pipeline;
    setup.layout = pipeline->layout;
    setup.descriptor_set_layout = pipeline->descriptor_set_layout;
    setup.buffer = m_start.buffer;
    m_ensure_epoch = 0u;
    m_inhibited = false;
    if (!m_native.begin(setup, m_result))
    {
        finish(EComputeOutcome::needs_setup);
        return true;
    }
    m_phase = EPhase::native;
    return true;
}

bool CComputeOwner::progress(bool& continuation) noexcept
{
    if ((m_phase == EPhase::retained) && m_native.pending())
    {
        std::uint64_t now{};
        if (platform::threading::query_awake_nanoseconds(now).code != platform::threading::EWaitError::none)
        {
            return false;
        }
        return m_native.advance(now, m_owner.m_owner.m_invocation_deadline, continuation);
    }
    if (m_phase != EPhase::native) return true;
    std::uint64_t now{};
    if (platform::threading::query_awake_nanoseconds(now).code != platform::threading::EWaitError::none)
    {
        return false;
    }
    if (!m_native.advance(now, m_owner.m_owner.m_invocation_deadline, continuation))
    {
        return false;
    }
    if (m_native.admission_failed() && !m_owner.m_closed)
    {
        m_owner.close(true);
    }
    if (m_native.retained())
    {
        m_phase = EPhase::retained;
        return true;
    }
    if (!m_native.pending())
    {
        finish(m_result.outcome);
        continuation = true;
    }
    return true;
}

bool CComputeOwner::service(const modules::CCommunication& communication, const connections::SToken token) noexcept
{
    if (m_lost) return true;
    const bool busy = (m_busy_slot >= 0) && !m_busy_exposed;
    if (!busy && (((m_phase != EPhase::result) && (m_phase != EPhase::retained)) || m_exposed || (m_slot < 0)))
    {
        return true;
    }
    SComputeMessage reply = busy ? m_busy_tuple : m_tuple;
    const SComputeExecutionResult& result = busy ? m_busy_result : m_result;
    reply.kind = EComputeMessage::result;
    reply.outcome = static_cast<std::uint32_t>(result.outcome);
    reply.descriptor = &result;
    reply.descriptor_size = sizeof(result);
    const modules::ESubmission sent = communication.submit(
        { modules::SDestination::EKind::connection, {}, token },
        threading::make_pod_message((busy ? m_busy_slot : m_slot), reply));
    if (modules::accepted(sent)) (busy ? m_busy_exposed : m_exposed) = true;
    return sent == modules::ESubmission::accepted || sent == modules::ESubmission::busy;
}

void CComputeOwner::cancel() noexcept
{
    if (m_phase == EPhase::native)
    {
        m_native.cancel();
        if (m_result.outcome == EComputeOutcome::success) m_result.outcome = EComputeOutcome::cancelled;
    }
}

void CComputeOwner::close() noexcept
{
    m_closed = true;
    cancel();
}

void CComputeOwner::lost() noexcept
{
    m_lost = true;
    close();
}

bool CComputeOwner::retired() noexcept
{
    if (!m_lost || native_pending())
    {
        return false;
    }
    m_slot = m_busy_slot = -1;
    m_exposed = m_busy_exposed = false;
    m_phase = EPhase::idle;
    return true;
}

bool CComputeOwner::pending() const noexcept
{
    return (m_phase != EPhase::idle) || (m_busy_slot >= 0) || native_pending();
}

std::uint64_t CComputeOwner::next_wake() const noexcept
{
    if ((m_phase != EPhase::native) && ((m_phase != EPhase::retained) || !m_native.pending()))
    {
        return UINT64_MAX;
    }
    std::uint64_t now{};
    if (platform::threading::query_awake_nanoseconds(now).code != platform::threading::EWaitError::none)
    {
        return 0u;
    }
    return m_native.next_wake(now);
}

}   // namespace rendering::vulkan
