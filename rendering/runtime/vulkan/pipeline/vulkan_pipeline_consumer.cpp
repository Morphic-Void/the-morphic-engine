
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_pipeline_consumer.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    09 Dec 26
//
// Rendering installs complete bundles and destroys them after last use.

#include "framework/system/system_ids.hpp"
#include <local_type_ids.hpp>
#include "runtime/vulkan/vulkan_peer.hpp"
#include "framework/threading/messages/message_helpers.hpp"

namespace rendering::vulkan
{

bool SPipelineMessage::valid() const noexcept
{
    if ((size != sizeof(SPipelineMessage)) || (version != 1u) || (kind > EPipelineMessage::retired) || reserved ||
        !instance || !device || !identity || (status > static_cast<std::uint32_t>(EPipelineOutcome::not_pending)) ||
        flags)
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
    if (m_closed || m_lost || m_owner.device_draining() || !m_owner.m_device.live() ||
        !m_owner.m_grant_exposed || (descriptor.device != m_owner.m_generation) ||
        (m_owner.m_result.failure.outcome != EDeviceOutcome::success) ||
        !enabled_device_satisfies(m_owner.m_device.access().enabled, selected.enabled) ||
        (descriptor.size != sizeof(SPipelineDescriptor)) || (descriptor.version != 1u) || descriptor.reserved ||
        (descriptor.kind > EPipelineKind::compute_u32) || (descriptor.presentation > 1u) ||
        !descriptor.correlation || !descriptor.source_hash ||
        (descriptor.link.token.value != link.token.value) || (descriptor.link.local.value != link.remote.value) ||
        (descriptor.link.remote.value != link.local.value) || (descriptor.instance != m_owner.m_grant_reply.instance) ||
        (descriptor.device_grant != m_owner.m_grant) || !descriptor.objects.pipeline || !descriptor.objects.layout ||
        !descriptor.objects.destroy_pipeline || !descriptor.objects.destroy_layout ||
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
        return (descriptor.stage_count == 1u) && !descriptor.presentation && !descriptor.objects.render_pass &&
            descriptor.objects.destroy_set_layout && descriptor.objects.descriptor_set_layout &&
            !std::memcmp(&descriptor.recipe, &empty, sizeof(empty)) &&
            !descriptor.surface.provider && !descriptor.surface.window && !descriptor.surface.surface &&
            !descriptor.surface.revision && (selected.enabled.queues.compute != k_no_queue);
    }
    if ((descriptor.stage_count != 2u) || descriptor.objects.descriptor_set_layout || !descriptor.objects.render_pass ||
        !descriptor.objects.destroy_pass || !descriptor.recipe.valid())
    {
        return false;
    }
    if (!descriptor.presentation)
    {
        return ((m_owner.m_request.purposes & k_purpose_presentation) == 0u) &&
            ((m_owner.m_request.purposes & k_purpose_graphics) != 0u);
    }
    SSurfaceBinding current;
    return m_owner.m_window.current_binding(current) && (current.provider == descriptor.surface.provider) &&
        (current.window == descriptor.surface.window) && (current.surface == descriptor.surface.surface) &&
        (current.revision == descriptor.surface.revision) && (selected.binding.provider == current.provider) &&
        (selected.binding.window == current.window) && (selected.binding.surface == current.surface) &&
        (selected.binding.revision == current.revision) && (selected.surface.format.format == descriptor.recipe.colour);
}

const SInstalledPipeline* CPipelineConsumer::acquire(const std::uint64_t resource) noexcept
{
    if (m_closed || m_lost || m_owner.device_draining())
    {
        return nullptr;
    }
    for (SRecord& record : m_records)
    {
        if ((record.tuple.identity == resource) && record.accepted && record.reply_sent && !record.closing &&
            (record.reads != UINT32_MAX))
        {
            ++record.reads;
            return &record.installed;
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
}

bool CPipelineConsumer::reading() const noexcept
{
    for (const SRecord& record : m_records)
    {
        if (record.reads)
        {
            return true;
        }
    }
    return false;
}

bool CPipelineConsumer::unresolved_children() const noexcept
{
    return m_owner.m_children.load(std::memory_order_acquire) || pending();
}

bool CPipelineConsumer::pending() const noexcept
{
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
        record->accepted = m_owner.m_grant_exposed && m_owner.m_children.load(std::memory_order_acquire) &&
            (message.instance == m_owner.m_grant_reply.instance) && (message.device == m_owner.m_generation) &&
            (view->size == sizeof(SPipelineDescriptor)) && (view->version == 1u) &&
            (view->resource == message.identity) && (view->instance == message.instance) &&
            (view->device == message.device) && eligible(*view);
        if (record->accepted)
        {
            static_cast<SPipelineDescriptor&>(record->installed) = *view;
            record->installed.queues = m_owner.m_plan.enabled.queues;
        }
        return true;
    }
    // A withdrawal may cross the retirement of a replaced or rejected slot.
    if (!record)
    {
        return (message.kind == EPipelineMessage::withdraw) && (slot <= m_last_slot) &&
            (message.instance == m_owner.m_grant_reply.instance) && (message.device == m_owner.m_generation) &&
            (message.identity <= m_last_resource);
    }
    if (message.kind == EPipelineMessage::withdraw)
    {
        if (m_owner.session().uses(message.identity)) m_owner.session().close(ESessionOutcome::invalidated);
        record->closing = true;
        return true;
    }
    return false;
}

bool CPipelineConsumer::service(const modules::CCommunication& communication, const connections::SToken token) noexcept
{
    if (m_lost) return true;
    const modules::SDestination destination{ modules::SDestination::EKind::connection, {}, token };
    for (SRecord& record : m_records)
    {
        if (record.slot < 0) continue;
        record.closing |= m_closed || m_owner.device_draining();
        SPipelineMessage message = record.tuple;
        if (!record.reply_sent)
        {
            if (record.accepted && (record.closing || !eligible(record.installed)))
            {
                record.accepted = false;
            }
            message.kind = record.accepted ? EPipelineMessage::accepted : EPipelineMessage::rejected;
            message.status = record.accepted ? 0u : static_cast<std::uint32_t>(EPipelineOutcome::rejected);
        }
        else if (record.closing && !record.reads)
        {
            if (record.installed.objects.pipeline)
            {
                record.installed.objects.destroy(m_owner.m_device.access().device);
                MV_LOG(info, "Vulkan pipeline destroyed resource {} instance {} device {}", message.identity,
                    message.instance, message.device);
            }
            message.kind = EPipelineMessage::retired;
        }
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
                        if ((&previous != &record) && previous.accepted &&
                            (previous.installed.kind == record.installed.kind))
                        {
                            previous.closing = true;
                            if (m_owner.session().uses(previous.tuple.identity))
                            {
                                m_owner.session().close(ESessionOutcome::invalidated);
                            }
                        }
                    }
                }
                else record = {};
            }
            else record = {};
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
