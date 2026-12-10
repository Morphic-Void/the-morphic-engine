
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_pipeline_consumer.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    09 Dec 26
//
//  Rendering's two protected pipeline records and independent native-child fence.

#include "framework/system/system_ids.hpp"
#include <local_type_ids.hpp>
#include "runtime/vulkan_peer.hpp"
#include "framework/threading/messages/message_helpers.hpp"

namespace rendering::vulkan
{

bool SPipelineMessage::valid() const noexcept
{
    if ((size != sizeof(SPipelineMessage)) || (version != 1u) || (kind > EPipelineMessage::child_cleaned) || reserved ||
        !instance || !device || !identity || (status > static_cast<std::uint32_t>(EPipelineOutcome::not_pending)) ||
        ((kind != EPipelineMessage::withdraw) && flags) || (flags > 1u))
    {
        return false;
    }
#if UINTPTR_MAX == UINT32_MAX
    if (pointer_padding) return false;
#endif
    if (kind == EPipelineMessage::offer)
    {
        return !status && descriptor && (descriptor_size == sizeof(SPipelineDescriptor));
    }
    if (descriptor || descriptor_size)
    {
        return false;
    }
    if (kind == EPipelineMessage::rejected)
    {
        return status == static_cast<std::uint32_t>(EPipelineOutcome::rejected);
    }
    if (kind == EPipelineMessage::child_opened)
    {
        return !status || (status == static_cast<std::uint32_t>(EPipelineOutcome::busy)) ||
            (status == static_cast<std::uint32_t>(EPipelineOutcome::closing));
    }
    return !status;
}

static bool same_tuple(const SPipelineMessage& left, const SPipelineMessage& right) noexcept
{
    return (left.instance == right.instance) && (left.device == right.device) && (left.identity == right.identity);
}

bool CPipelineConsumer::eligible(const SPipelineDescriptor& descriptor) noexcept
{
    const SWorkerLink& link = m_owner.m_owner.m_link;
    const SDevicePlan& selected = m_owner.m_plan;
    if (m_closed || m_lost || m_owner.device_draining() || !m_owner.m_device.live() || !m_child_open ||
        !m_owner.m_grant_exposed || (m_owner.m_grant != m_child.identity) || (descriptor.device != m_owner.m_generation) ||
        (m_owner.m_result.failure.outcome != EDeviceOutcome::success) ||
        !enabled_device_satisfies(m_owner.m_device.access().enabled, selected.enabled) ||
        (descriptor.size != sizeof(SPipelineDescriptor)) || (descriptor.version != 1u) || descriptor.reserved ||
        (descriptor.kind > EPipelineKind::compute_u32) || (descriptor.presentation > 1u) ||
        !descriptor.correlation || !descriptor.epoch || !descriptor.source_hash ||
        (descriptor.link.token.value != link.token.value) || (descriptor.link.local.value != link.remote.value) ||
        (descriptor.link.remote.value != link.local.value) || (descriptor.instance != m_child.instance) ||
        (descriptor.device != m_child.device) || (descriptor.device_grant != m_child.identity) ||
        !descriptor.pipeline || !descriptor.layout ||
        (descriptor.selected.owner != selected.owner) || (descriptor.selected.capture != selected.capture) ||
        (descriptor.selected.local != selected.local) ||
        (std::memcmp(descriptor.selected.uuid, selected.identity.deviceUUID, VK_UUID_SIZE) != 0))
    {
        return false;
    }
    if (descriptor.kind == EPipelineKind::compute_u32)
    {
        SPipelineRecipe empty;
        std::memset(&empty, 0, sizeof(empty));
        return (descriptor.stage_count == 1u) && !descriptor.presentation && !descriptor.render_pass &&
            descriptor.descriptor_set_layout && !std::memcmp(&descriptor.recipe, &empty, sizeof(empty)) &&
            !descriptor.surface.provider && !descriptor.surface.window && !descriptor.surface.surface &&
            !descriptor.surface.revision && (selected.enabled.queues.compute != k_no_queue);
    }
    if ((descriptor.stage_count != 2u) || descriptor.descriptor_set_layout || !descriptor.render_pass ||
        !descriptor.recipe.valid())
    {
        return false;
    }
    if (!descriptor.presentation)
    {
        return !descriptor.surface.provider && !descriptor.surface.window && !descriptor.surface.surface &&
            !descriptor.surface.revision && ((m_owner.m_request.purposes & k_purpose_presentation) == 0u) &&
            ((m_owner.m_request.purposes & k_purpose_graphics) != 0u);
    }
    SSurfaceBinding current;
    return m_owner.m_window.current_binding(current) && (current.provider == descriptor.surface.provider) &&
        (current.window == descriptor.surface.window) && (current.surface == descriptor.surface.surface) &&
        (current.revision == descriptor.surface.revision) && (selected.binding.provider == current.provider) &&
        (selected.binding.window == current.window) && (selected.binding.surface == current.surface) &&
        (selected.binding.revision == current.revision) && (selected.surface.format.format == descriptor.recipe.colour);
}

const SPipelineDescriptor* CPipelineConsumer::acquire(const std::uint64_t resource) noexcept
{
    if (m_closed || m_lost || m_owner.device_draining())
    {
        return nullptr;
    }
    for (SRecord& record : m_records)
    {
        if ((record.tuple.identity == resource) && record.accepted && record.reply_sent && !record.closing &&
            record.view && (record.reads != UINT32_MAX))
        {
            ++record.reads;
            return record.view;
        }
    }
    return nullptr;
}

bool CPipelineConsumer::release(const std::uint64_t resource) noexcept
{
    for (SRecord& record : m_records)
    {
        if ((record.tuple.identity == resource) && record.reads)
        {
            --record.reads;
            return true;
        }
    }
    return false;
}

void CPipelineConsumer::close() noexcept
{
    m_closed = true;
    drain();
}

void CPipelineConsumer::drain() noexcept
{
    m_owner.session().close(ESessionOutcome::invalidated);
    m_current[0] = m_current[1] = 0u;
    for (SRecord& record : m_records)
    {
        if (record.slot >= 0) record.closing = true;
    }
}

void CPipelineConsumer::lost() noexcept
{
    m_lost = true;
    close();
    // Existing host readers must release; no new peer descriptor read is legal.
    // Records/backing and the independent parent fence remain unresolved.
    for (SRecord& record : m_records) record.view = nullptr;
}

bool CPipelineConsumer::reading() const noexcept
{
    for (const SRecord& record : m_records)
    {
        if (record.reads || record.view)
        {
            return true;
        }
    }
    return false;
}

bool CPipelineConsumer::pending() const noexcept
{
    if (m_child_open || m_child_reply || m_clean_reply || (m_refused_slot >= 0))
    {
        return true;
    }
    for (const SRecord& record : m_records)
    {
        if (record.slot >= 0) return true;
    }
    return false;
}

bool CPipelineConsumer::receive(const threading::CErasedPodMsg& pod) noexcept
{
    SPipelineMessage message;
    const std::int32_t slot = pod.query_async_slot();
    if (m_lost || (slot < 0) || !pod.copy_payload_to(message) || !message.valid())
    {
        return false;
    }
    if (message.kind == EPipelineMessage::child_open)
    {
        if ((slot == m_child_slot) && same_tuple(message, m_child))
        {
            return true;
        }
        if ((slot == m_refused_slot) && same_tuple(message, m_refused))
        {
            return true;
        }
        if ((slot <= m_last_slot) || (m_refused_slot >= 0) ||
            (message.instance != m_owner.m_grant_reply.instance) || (message.device != m_owner.m_generation) ||
            (message.identity != m_owner.m_grant) || !m_owner.m_grant_exposed)
        {
            return false;
        }
        if (m_child_open || m_child_reply || m_clean_reply)
        {
            m_last_slot = m_refused_slot = slot;
            m_refused = message;
            m_refused.kind = EPipelineMessage::child_opened;
            m_refused.status = static_cast<std::uint32_t>(EPipelineOutcome::busy);
            return true;
        }
        m_last_slot = slot;
        m_child_slot = slot;
        m_child = message;
        m_child.kind = EPipelineMessage::child_opened;
        m_child_reply = true;
        if (m_opened_grant == message.identity) m_child.status = static_cast<std::uint32_t>(EPipelineOutcome::busy);
        else if (m_closed || m_owner.device_draining()) m_child.status = static_cast<std::uint32_t>(EPipelineOutcome::closing);
        else
        {
            m_child_open = true;
            m_opened_grant = message.identity;
        }
        return true;
    }
    if (message.kind == EPipelineMessage::child_clean)
    {
        if ((slot != m_child_slot) || !same_tuple(message, m_child) || !m_child_open || m_child_reply)
        {
            return false;
        }
        for (const SRecord& record : m_records)
        {
            if (record.slot >= 0) return false;
        }
        m_child_open = false;
        m_clean_reply = true;
        return true;
    }
    SRecord* record{};
    for (SRecord& candidate : m_records)
    {
        if ((candidate.slot == slot) && same_tuple(candidate.tuple, message)) record = &candidate;
    }
    if (message.kind == EPipelineMessage::offer)
    {
        if (record)
        {
            return true; // Exact duplicate: do not read historical descriptor backing.
        }
        if ((slot <= m_last_slot) || (message.identity <= m_last_resource))
        {
            return false;
        }
        for (SRecord& candidate : m_records)
        {
            if (candidate.slot < 0)
            {
                record = &candidate;
                break;
            }
        }
        if (!record)
        {
            return false; // Authenticated sender cannot exceed its two records.
        }
        *record = {};
        m_last_slot = slot;
        m_last_resource = message.identity;
        record->slot = slot;
        record->tuple = message;
        record->tuple.descriptor = nullptr;
        record->tuple.descriptor_size = 0u;
        const SPipelineDescriptor* const view = message.descriptor;
        // The envelope exact-size check precedes even reading the descriptor prefix.
            record->accepted = m_child_open && (message.instance == m_child.instance) && (message.device == m_child.device) &&
            (message.instance == m_owner.m_grant_reply.instance) && (message.device == m_owner.m_generation) &&
            (view->size == sizeof(SPipelineDescriptor)) && (view->version == 1u) &&
            (view->resource == message.identity) && (view->instance == message.instance) &&
            (view->device == message.device) && eligible(*view);
        bool previously_exposed{};
        for (const SRecord& previous : m_records)
        {
            previously_exposed |= (&previous != record) && previous.accepted && previous.view &&
                (previous.view->kind == view->kind);
        }
        if (record->accepted && !previously_exposed)
        {
            if (view->kind == EPipelineKind::compute_u32) m_owner.compute().unexposed_epoch(view->epoch);
            else m_owner.session().unexposed_epoch(view->epoch);
        }
        if (record->accepted) record->view = view;
        return true;
    }
    if (!record) return false;
    if (message.kind == EPipelineMessage::withdraw)
    {
        if (m_owner.session().uses(message.identity)) m_owner.session().close(ESessionOutcome::invalidated);
        record->closing = true;
        const std::uint32_t kind = static_cast<std::uint32_t>(record->view ? record->view->kind : EPipelineKind::graphics_triangle);
        if (m_current[kind] == message.identity) m_current[kind] = 0u;
        return true;
    }
    if (message.kind != EPipelineMessage::retired)
    {
        return false;
    }
    if (!record->reply_sent || record->reads || record->view || (record->accepted && !record->returned_sent))
    {
        return false;
    }
    if (m_last_retired < message.identity) m_last_retired = message.identity;
    *record = {};
    return true;
}

bool CPipelineConsumer::service(const modules::CCommunication& communication, const connections::SToken token) noexcept
{
    if (m_lost) return true;
    const modules::SDestination destination{ modules::SDestination::EKind::connection, {}, token };
    if (m_child_reply || m_clean_reply)
    {
        SPipelineMessage message = m_child;
        message.kind = m_child_reply ? EPipelineMessage::child_opened : EPipelineMessage::child_cleaned;
        const modules::ESubmission sent = communication.submit(destination, threading::make_pod_message(m_child_slot, message));
        if (modules::accepted(sent))
        {
            MV_LOG(info, "Vulkan pipeline published child kind {} instance {} device {} grant {}", static_cast<unsigned>(message.kind),
                message.instance, message.device, message.identity);
            m_child_reply = m_clean_reply = false;
        }
        if ((sent != modules::ESubmission::accepted) && (sent != modules::ESubmission::busy))
        {
            return false;
        }
        if (sent == modules::ESubmission::busy) return true;
    }
    if (m_refused_slot >= 0)
    {
        const modules::ESubmission sent = communication.submit(destination, threading::make_pod_message(m_refused_slot, m_refused));
        if (modules::accepted(sent)) m_refused_slot = -1;
        if ((sent != modules::ESubmission::accepted) && (sent != modules::ESubmission::busy))
        {
            return false;
        }
        if (sent == modules::ESubmission::busy) return true;
    }
    for (SRecord& record : m_records)
    {
        if (record.slot < 0) continue;
        record.closing |= m_closed || m_owner.device_draining();
        if (record.closing && m_owner.session().uses(record.tuple.identity)) m_owner.session().close(ESessionOutcome::invalidated);
        SPipelineMessage message = record.tuple;
        if (!record.reply_sent)
        {
            if (record.accepted && (record.closing || !eligible(*record.view)))
            {
                record.accepted = false;
                record.view = nullptr;
            }
            message.kind = record.accepted ? EPipelineMessage::accepted : EPipelineMessage::rejected;
            message.status = record.accepted ? 0u : static_cast<std::uint32_t>(EPipelineOutcome::rejected);
        }
        else if (record.accepted && record.closing && !record.closed_sent) message.kind = EPipelineMessage::closed;
        else if (record.accepted && record.closed_sent && !record.reads && !record.returned_sent) message.kind = EPipelineMessage::returned;
        else continue;
        const modules::ESubmission sent = communication.submit(destination, threading::make_pod_message(record.slot, message));
        if (modules::accepted(sent))
        {
            MV_LOG(info, "Vulkan pipeline replied resource kind {} instance {} device {} resource {}", static_cast<unsigned>(message.kind),
                message.instance, message.device, message.identity);
            if (!record.reply_sent)
            {
                record.reply_sent = true;
                if (record.accepted)
                {
                    for (SRecord& previous : m_records)
                    {
                        if ((&previous != &record) && previous.view && record.view &&
                            (previous.view->kind == record.view->kind)) previous.closing = true;
                    }
                    m_current[static_cast<std::uint32_t>(record.view->kind)] = record.tuple.identity;
                }
            }
            else if (message.kind == EPipelineMessage::closed) record.closed_sent = true;
            else
            {
                record.returned_sent = true;
                record.view = nullptr;
            }
        }
        if ((sent != modules::ESubmission::accepted) && (sent != modules::ESubmission::busy))
        {
            return false;
        }
        if (sent == modules::ESubmission::busy) return true;
    }
    return true;
}

}   // namespace rendering::vulkan
