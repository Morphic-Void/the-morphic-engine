
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    service_facilities.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    02 Dec 26
//
//  Authenticated facility discovery, transactional publication and retirement on the Host owner.

#include "runtime/services/service_router.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include <cstring>

namespace host
{

using namespace services;

static bool departing(const SClientRecord& client) noexcept
{
    return client.stop_requested || client.seal_pending || client.terminal() ||
        (client.endpoint->module_state && client.endpoint->module_state->stopping.load(std::memory_order_acquire));
}

static std::uint64_t next_nonzero(const std::uint64_t previous) noexcept
{
    return (previous == UINT64_MAX) ? 1u : (previous + 1u);
}

CServiceRouter::SFacility* CServiceRouter::facility(const SFacilityRegistration token) noexcept
{
    if (!token.value) return nullptr;
    for (SFacility& record : m_facilities)
    {
        if (record.token.value == token.value)
        {
            return &record;
        }
    }
    return nullptr;
}

bool CServiceRouter::active(const SFacility& record) noexcept
{
    return record.worker && !record.closing && record.declaration->module_ready() &&
        (record.worker->phase == EClientPhase::ready) && !record.worker->provider_closed && !departing(*record.worker);
}

void CServiceRouter::register_facility(const FacilityRegisterRequest& request, const std::int32_t slot,
    SClientRecord& client, const SServiceProvider* const declaration, CAssetService& assets) noexcept
{
    FacilityRegisterResult result;
    result.request = request.request;
    if (request.layout.matches<FacilityRegisterRequest>() && (slot >= 0) && request.request.value &&
        request.contract.number && request.contract.version && request.status.valid() &&
        (request.kind <= schema::ESchemaOutput::runtime_data_block))
    {
        result.status = EServiceStatus::unsupported;
        const bool installed = declaration && declaration->client &&
            (declaration->client->instance.value == client.instance.value) && (declaration->client->module == client.module);
        if (installed && client.thread && !client.closure.preparation && !departing(client) && !client.provider_closed && m_accepting)
        {
            const modules::SDeclaredService* const entry = declaration->find_contract(request.contract);
            if (entry && (entry->dispatch == modules::EServiceDispatch::registered_facility))
            {
                result.status = EServiceStatus::success;
            }
        }
        else if (client.closure.preparation || departing(client) || client.provider_closed || !m_accepting)
        {
            result.status = EServiceStatus::closing;
        }
    }
    if (result.status == EServiceStatus::success)
    {
        SFacility* vacant = nullptr;
        std::uint32_t count{};
        for (SFacility& record : m_facilities)
        {
            if (!record.worker)
            {
                vacant = &record;
            }
            else if (record.worker->module == client.module)
            {
                ++count;
                if (record.contract.number == request.contract.number)
                {
                    result.status = EServiceStatus::occupied;
                    break;
                }
            }
        }
        if (result.status == EServiceStatus::success)
        {
            if (!vacant || (count >= 16u))
            {
                result.status = EServiceStatus::busy;
            }
            else
            {
                m_last_registration = next_nonzero(m_last_registration);
                result.registration = vacant->token = { m_last_registration };
                vacant->worker = &client;
                vacant->declaration = declaration;
                vacant->assets = &assets;
                vacant->contract = request.contract;
                vacant->current.descriptor.kind = request.kind;
                vacant->current.descriptor.status = request.status;
                vacant->current.descriptor.provider = client.instance;
            }
        }
    }
    if (!client.reply(threading::make_pod_message(slot, result)))
    {
        m_failed = true;
    }
}

EServiceStatus CServiceRouter::mutation(const SFacility* const record, const SClientRecord& client, const std::uint64_t expected_revision, const std::uint64_t operation) const noexcept
{
    if (!record || record->closing)
    {
        return EServiceStatus::stale;
    }
    if (record->worker != &client)
    {
        return EServiceStatus::foreign;
    }
    if (!operation && (!m_accepting || client.closure.preparation))
    {
        return EServiceStatus::closing;
    }
    if (!active(*record))
    {
        return EServiceStatus::unavailable;
    }
    if (record->mutation_frontier > client.pending_replies->published())
    {
        return EServiceStatus::busy;
    }
    return (record->current.descriptor.revision == expected_revision) ? EServiceStatus::success : EServiceStatus::revision_conflict;
}

void CServiceRouter::update_status(const FacilityStatusRequest& request, const std::int32_t slot, SClientRecord& client) noexcept
{
    FacilityStatusResult result;
    result.request = request.request;
    result.registration = request.registration;
    SFacility* const record = facility(request.registration);
    if (record && (record->worker == &client))
    {
        result.revision = record->current.descriptor.revision;
    }
    if ((slot >= 0) && request.request.value && request.layout.matches<FacilityStatusRequest>() && request.status.valid())
    {
        result.status = mutation(record, client, request.expected_revision, 0u);
        if (result.status == EServiceStatus::success)
        {
            record->current.descriptor.status = request.status;
        }
    }
    if (!client.reply(threading::make_pod_message(slot, result)))
    {
        m_failed = true;
    }
    if (record && (record->worker == &client))
    {
        record->mutation_frontier = client.pending_replies->issued();
    }
}

static EServiceStatus publication_time(const modules::SEligibleBudgetAnchor& anchor, const SClientRecord& client) noexcept
{
    if (!anchor.generation)
    {
        return (anchor.eligible_start_ns || anchor.awake_start_ns || anchor.duration_ns) ?
            EServiceStatus::invalid_request : EServiceStatus::success;
    }
    modules::CHostEligibleBudget budget;
    switch (budget.resume(client.host_execution.restriction, anchor))
    {
        case modules::EBudgetStatus::restricted:
        case modules::EBudgetStatus::running: return EServiceStatus::success;
        case modules::EBudgetStatus::expired: return EServiceStatus::timed_out;
        case modules::EBudgetStatus::retry: return EServiceStatus::busy;
        default: return EServiceStatus::invalid_request;
    }
}

EServiceStatus CServiceRouter::publish(SFacility& record, const FacilityPublishRequest& request, EFacilityCompletion& completion) noexcept
{
    SOperation* routed = nullptr;
    if (request.operation)
    {
        for (SOperation& operation : m_operations)
        {
            if (operation.route && (operation.order == request.operation))
            {
                if ((operation.route->registration.value != record.token.value) || (operation.route->provider != record.worker))
                {
                    return EServiceStatus::foreign;
                }
                if (!operation.delivered || operation.completed)
                {
                    return EServiceStatus::stale;
                }
                if (!operation.request.flags)
                {
                    return EServiceStatus::invalid_request;
                }
                routed = &operation;
                break;
            }
        }
        if (!routed) return EServiceStatus::stale;
    }

    CAssetService::SFacilityBacking candidate;
    candidate.descriptor = record.current.descriptor;
    candidate.descriptor.status = request.status;
    candidate.descriptor.revision = next_nonzero(candidate.descriptor.revision);
    const EServiceStatus retained = record.assets->retain_facility_source(*record.worker, request.source, candidate);
    if (retained != EServiceStatus::success)
    {
        return retained;
    }
    const EServiceStatus time = publication_time(request.deadline, *record.worker);
    if (time != EServiceStatus::success) return time;

    if (routed)
    {
        if (departing(*routed->route->client))
        {
            cancel(*routed);
        }
        if (routed->cancelled)
        {
            completion = EFacilityCompletion::abandoned;
        }
        else
        {
            SFacilityGrant grant;
            if (!record.assets->bind_snapshot(routed->snapshot, candidate, grant))
            {
                return EServiceStatus::busy;
            }
            ServiceReply& reply = routed->reply;
            reply.route = routed->request.route;
            reply.request = routed->request.request;
            reply.opcode = routed->request.opcode;
            reply.status = EServiceStatus::success;
            reply.payload_size = sizeof(grant);
            std::memcpy(reply.payload, &grant, sizeof(grant));
            completion = EFacilityCompletion::committed;
        }
        routed->completed = true;
    }
    record.current = std::move(candidate);
    return EServiceStatus::success;
}

void CServiceRouter::publish_facility(threading::CErasedOwnerMsg& message, SClientRecord& client) noexcept
{
    const std::int32_t slot = message.query_async_slot();
    const FacilityPublishRequest* const request = message.owner().payload<FacilityPublishRequest>();
    FacilityPublishResult result;
    SFacility* record = nullptr;
    if (request)
    {
        result.request = request->request;
        result.registration = request->registration;
        record = facility(request->registration);
        if ((slot >= 0) && request->request.value && request->layout.matches<FacilityPublishRequest>() && request->status.valid())
        {
            result.status = mutation(record, client, request->expected_revision, request->operation);
            if (result.status == EServiceStatus::success)
            {
                result.status = publish(*record, *request, result.completion);
            }
        }
        if (record && (record->worker == &client))
        {
            result.revision = record->current.descriptor.revision;
        }
    }
    // The envelope can use the publishing image's allocator and destruction code.
    // Retire it on this admitted turn, before returning the terminal result.
    message.owner().destroy();
    if (!client.reply(threading::make_pod_message(slot, result)))
    {
        m_failed = true;
    }
    if (record && (record->worker == &client))
    {
        record->mutation_frontier = client.pending_replies->issued();
    }
}

void CServiceRouter::read_facility(const FacilityReadRequest& request, const std::int32_t slot, SClientRecord& client) noexcept
{
    FacilityReadResult result = (request.mode == EFacilityRead::current_data) ? FacilityReadResult{ SFacilityGrant{} } : FacilityReadResult{};
    result.request = request.request;
    result.mode = request.mode;
    SRoute* const route = find_route(request.route);
    SFacility* const record = route ? facility(route->registration) : nullptr;
    std::int32_t snapshot = -1;
    if ((slot >= 0) && request.request.value && request.layout.matches<FacilityReadRequest>() &&
        (request.mode <= EFacilityRead::current_data))
    {
        result.status = EServiceStatus::stale;
        if (route && (route->client == &client) && !route->closing)
        {
            if (!route->registration.value)
            {
                result.status = EServiceStatus::unsupported;
            }
            else if (!m_accepting || client.closure.preparation || (record && record->worker && record->worker->closure.preparation)) result.status = EServiceStatus::closing;
            else if (!record || !active(*record) || departing(client))
            {
                result.status = EServiceStatus::unavailable;
            }
            else
            {
                result.available = 1u;
                result.status = EServiceStatus::success;
                if (request.mode == EFacilityRead::status_only)
                {
                    result.observation = { record->current.descriptor.revision, record->current.descriptor.status };
                }
                else if (!record->current.lease.state())
                {
                    result.status = EServiceStatus::not_ready;
                }
                else
                {
                    result.status = record->assets->reserve_snapshot(snapshot);
                    if (result.status == EServiceStatus::success)
                    {
                        SFacilityGrant grant;
                        if (record->assets->bind_snapshot(snapshot, record->current, grant))
                        {
                            result.grant = grant;
                        }
                        else
                        {
                            result.status = EServiceStatus::busy;
                        }
                    }
                }
            }
        }
    }
    // The worker can exit concurrently with the write. The Host-owned output
    // ordinal tells us whether this reply entered transport or its retained FIFO.
    const std::uint64_t before = client.pending_replies->issued();
    const bool delivered = client.reply(threading::make_pod_message(slot, result));
    if (!delivered) m_failed = true;
    if (snapshot >= 0)
    {
        const bool retained = (client.pending_replies->issued() != before) && (result.status == EServiceStatus::success);
        record->assets->settle_snapshot(snapshot, (retained ? &client : nullptr));
    }
}

void CServiceRouter::retire_facility(SFacility& record) noexcept
{
    if (record.closing) return;
    record.closing = true;
    record.current.lease.reset();
    record.current.descriptor.bytes = {};
    for (SRoute& route : m_routes)
    {
        if (route.registration.value == record.token.value)
        {
            route.closing = true;
            m_borrows.close_route(route.token);
        }
    }
    for (SOperation& operation : m_operations)
    {
        if (operation.route && (operation.route->registration.value == record.token.value))
        {
            cancel(operation);
        }
    }
}

bool CServiceRouter::facility_settled(const SFacility& record) const noexcept
{
    if (!record.worker->terminal() && (record.mutation_frontier > record.worker->pending_replies->published()))
    {
        return false;
    }
    for (const SOperation& operation : m_operations)
    {
        if (operation.route && (operation.route->registration.value == record.token.value) && !operation.completed)
        {
            return false;
        }
    }
    for (const SRoute& route : m_routes)
    {
        if ((route.registration.value == record.token.value) && !m_borrows.route_idle(route.token))
        {
            return false;
        }
    }
    return true;
}

bool CServiceRouter::reserved_withdrawal(const threading::CErasedPodMsg& message, const SClientRecord& client) const noexcept
{
    FacilityWithdrawRequest request;
    if (!message.copy_payload_to(request) || !request.layout.matches<FacilityWithdrawRequest>() ||
        (message.query_async_slot() < 0) || !request.request.value)
    {
        return false;
    }
    for (const SFacility& record : m_facilities)
    {
        if ((record.worker == &client) && (record.token.value == request.registration.value) && !record.withdrawal.value)
        {
            return true;
        }
    }
    return false;
}

void CServiceRouter::withdraw_facility(const FacilityWithdrawRequest& request, const std::int32_t slot, SClientRecord& client) noexcept
{
    FacilityWithdrawResult result;
    result.request = request.request;
    result.registration = request.registration;
    if ((slot >= 0) && request.request.value && request.layout.matches<FacilityWithdrawRequest>())
    {
        SFacility* const record = facility(request.registration);
        if (!record)
        {
            result.status = EServiceStatus::stale;
        }
        else if (record->worker != &client)
        {
            result.status = EServiceStatus::foreign;
        }
        else if (record->withdrawal.value)
        {
            result.status = EServiceStatus::busy;
        }
        else
        {
            record->withdrawal = request.request;
            record->withdrawal_slot = slot;
            retire_facility(*record);
            return;
        }
    }
    if (!client.reply(threading::make_pod_message(slot, result)))
    {
        m_failed = true;
    }
}

void CServiceRouter::progress_facilities() noexcept
{
    for (SOperation& operation : m_operations)
    {
        if (operation.assets && !operation.cancelled && !operation.completed && departing(*operation.route->client))
        {
            cancel(operation);
        }
    }
    for (SFacility& record : m_facilities)
    {
        if (!record.worker || record.detached)
        {
            continue;
        }
        if (record.worker->provider_closed || departing(*record.worker))
        {
            retire_facility(record);
        }
        if (!record.closing || !facility_settled(record))
        {
            continue;
        }
        // Only committed/abandoned consumer deliveries can remain. They use
        // Host storage and no longer require access to the worker or its DLL.
        for (SRoute& route : m_routes)
        {
            if (route.registration.value == record.token.value)
            {
                route.provider = nullptr;
            }
        }
        record.detached = true;
        if (!record.withdrawal.value)
        {
            record = {};
        }
    }
}

bool CServiceRouter::facility_output_ready(const SFacility& record) const noexcept
{
    if (record.closing)
    {
        return record.withdrawal.value && record.detached;
    }
    return !record.activated && active(record);
}

bool CServiceRouter::facility_output_ready(const SClientRecord& client) const noexcept
{
    for (const SFacility& record : m_facilities)
    {
        if ((record.worker == &client) && facility_output_ready(record))
        {
            return true;
        }
    }
    return false;
}

void CServiceRouter::retry_facility_output(SClientRecord& client) noexcept
{
    std::int32_t& cursor = client.output_cursors[static_cast<std::uint32_t>(EOutputProducer::facility)];
    for (std::uint32_t offset = 1u; offset <= 64u; ++offset)
    {
        const std::uint32_t index = (static_cast<std::uint32_t>(cursor) + offset) & 63u;
        SFacility& record = m_facilities[index];
        if ((record.worker != &client) || !facility_output_ready(record))
        {
            continue;
        }
        cursor = static_cast<std::int32_t>(index);
        if (record.closing)
        {
            FacilityWithdrawResult result{ record.withdrawal, record.token, EServiceStatus::success };
            if (client.retry_reply(threading::make_pod_message(record.withdrawal_slot, result)))
            {
                record = {};
            }
        }
        else
        {
            record.activated = client.post(threading::make_pod_message(-1, FacilityActivated{ record.token }));
        }
        return;
    }
}

}   //  namespace host
