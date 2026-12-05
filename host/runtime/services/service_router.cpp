
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    service_router.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    02 Nov 26
//
//  Correlated operations and independent provider-owned resource borrows.

#include "framework/services/service_protocol.hpp"
#include "runtime/services/service_router.hpp"
#include "framework/threading/messages/message_helpers.hpp"

namespace host
{

using services::EServiceStatus;
using services::EServiceNotice;

CServiceRouter::SRoute* CServiceRouter::find_route(const services::SServiceRoute token) noexcept
{
    if (token.value != 0u)
        for (auto& route : m_routes) if (route.token.value == token.value) return &route;
    return nullptr;
}

CServiceRouter::SOperation* CServiceRouter::find_operation(const SRoute& route, const services::SServiceRequestId request) noexcept
{
    for (auto& operation : m_operations)
        if ((operation.route == &route) && (operation.request.request.value == request.value)) return &operation;
    return nullptr;
}

bool CServiceRouter::route_idle(const SRoute& route) const noexcept
{
    for (const auto& operation : m_operations) if (operation.route == &route) return false;
    return m_borrows.route_idle(route.token);
}

void CServiceRouter::open(const services::OpenServiceRequest& request, const std::int32_t slot, SClientRecord& client, const SServiceProvider* const provider) noexcept
{
    services::OpenServiceResult result;
    result.request = request.request;
    result.status = EServiceStatus::unavailable;
    if ((slot < 0) || (request.request.value == 0u) || (request.contract == 0u) || (request.version == 0u))
    {
        result.status = EServiceStatus::invalid_request;
    }
    else if (!m_accepting || client.closure.preparation || (provider && provider->client && provider->client->closure.preparation)) result.status = EServiceStatus::closing;
    else if ((provider != nullptr) && provider->module_ready() &&
        (provider->client->module_id() == request.module) && !client.terminal() && !client.stop_requested)
    {
        result.status = EServiceStatus::unsupported;
        const modules::SDeclaredService* const declaration = provider->find_contract({ request.contract, request.version });
        if (declaration)
        {
            SClientRecord* handler = nullptr;
            services::SFacilityRegistration registration;
            if (declaration->dispatch == modules::EServiceDispatch::coordinator)
            {
                handler = provider->client;
            }
            else if (declaration->dispatch == modules::EServiceDispatch::registered_facility)
            {
                for (const SFacility& record : m_facilities)
                {
                    if ((record.declaration == provider) && (record.contract.number == request.contract) && active(record))
                    {
                        handler = record.worker;
                        registration = record.token;
                        break;
                    }
                }
            }
            result.status = EServiceStatus::busy;
            if (!handler || handler->provider_closed || (handler == &client))
            {
                result.status = EServiceStatus::unavailable;
            }
            else if (handler->closure.preparation) result.status = EServiceStatus::closing;
            else if (m_next_route != 0u)
            {
                for (auto& route : m_routes)
                {
                    if (route.client != nullptr)
                    {
                        continue;
                    }
                    route.token.value = m_next_route++;
                    route.client = &client;
                    route.provider = handler;
                    route.registration = registration;
                    route.contract = declaration->contract;
                    result.route = route.token;
                    result.provider = provider->client->instance;
                    result.status = EServiceStatus::success;
                    break;
                }
            }
        }
    }
    if (!client.reply(threading::make_pod_message(slot, result)))
    {
        if (auto* const route = find_route(result.route))
        {
            *route = {};
        }
        m_failed = true;
    }
}

void CServiceRouter::close(const services::CloseServiceRequest& request, const std::int32_t slot, SClientRecord& client) noexcept
{
    services::ServiceReply result;
    result.route = request.route;
    result.request = request.request;
    auto* const route = find_route(request.route);
    result.status = EServiceStatus::stale;
    if ((slot < 0) || (request.request.value == 0u)) result.status = EServiceStatus::invalid_request;
    else if ((route != nullptr) && (route->client == &client))
    {
        result.status = route_idle(*route) ? EServiceStatus::success : EServiceStatus::busy;
        if (result.status == EServiceStatus::success) *route = {};
    }
    if (!client.reply(threading::make_pod_message(slot, result))) m_failed = true;
}

void CServiceRouter::request(const services::ServiceRequest& request, const std::int32_t slot, SClientRecord& client) noexcept
{
    services::ServiceReply result;
    result.route = request.route;
    result.request = request.request;
    result.opcode = request.opcode;
    result.notice = EServiceNotice::acknowledged;
    result.status = EServiceStatus::success;
    if (!client.reply(threading::make_pod_message(slot, result)))
    {
        client.cancel_reservation(1u);
        m_failed = true;
        return;
    }
    result.notice = EServiceNotice::completed;
    result.status = EServiceStatus::invalid_request;
    auto* const route = find_route(request.route);
    bool padding_valid = request.payload_size <= sizeof(request.payload);
    if (padding_valid)
    {
        for (std::uint32_t index = request.payload_size; index < sizeof(request.payload); ++index)
        {
            padding_valid = padding_valid && (request.payload[index] == 0u);
        }
    }
    if ((slot >= 0) && (request.request.value != 0u) && (request.opcode != 0u) &&
        ((request.flags & ~services::k_snapshot_on_success) == 0u) && (request.reserved == 0u) && padding_valid)
    {
        result.status = EServiceStatus::stale;
        if ((route != nullptr) && (route->client == &client) && (request.request.value > route->last_request))
        {
            result.status = EServiceStatus::closing;
            SFacility* const record = facility(route->registration);
            if (route->registration.value && (!record || !active(*record)))
            {
                result.status = EServiceStatus::stale;
            }
            else if (request.flags && (!record || (record->current.descriptor.kind == schema::ESchemaOutput::none)))
            {
                result.status = EServiceStatus::unsupported;
            }
            else if (m_accepting && !client.closure.preparation && !route->provider->closure.preparation && !route->closing && !route->provider->provider_closed && !route->provider->terminal() && !client.terminal() &&
                (!client.seal_pending || (client.accounted_pods < client.seal_boundary.pods)))
            {
                result.status = EServiceStatus::busy;
                if (m_next_order != 0u)
                {
                    for (auto& operation : m_operations)
                    {
                        if (operation.route != nullptr)
                        {
                            continue;
                        }
                        if (request.flags)
                        {
                            result.status = record->assets->reserve_snapshot(operation.snapshot);
                            if (result.status != EServiceStatus::success)
                            {
                                break;
                            }
                            operation.assets = record->assets;
                        }
                        operation.route = route;
                        operation.request = request;
                        operation.slot = slot;
                        operation.order = m_next_order++;
                        operation.descriptor = { request, client.instance, client.identity, route->contract };
                        route->last_request = request.request.value;
                        return;
                    }
                }
            }
        }
    }
    if (!client.reply(threading::make_pod_message(slot, result)))
    {
        m_failed = true;
    }
}

services::EServiceStatus CServiceRouter::commit_resource(const SClientRecord& provider, const services::ServiceReply& reply) noexcept
{
    SRoute* const route = find_route(reply.route);
    if (!route || (route->provider != &provider))
    {
        return EServiceStatus::stale;
    }
    SOperation* const operation = find_operation(*route, reply.request);
    if (!operation || operation->completed) return EServiceStatus::stale;
    if (operation->cancelled || route->closing || route->client->stop_requested || route->client->terminal())
    {
        return EServiceStatus::cancelled;
    }
    if (!operation->delivered) return EServiceStatus::busy;
    if ((reply.status != EServiceStatus::success) || operation->borrow.value)
    {
        return EServiceStatus::invalid_request;
    }
    //  Existing operation storage and reserved reply credit retain the success.
    //  Cancellation preserves a delivered, completed operation thereafter.
    return complete(provider, reply);
}

services::EServiceStatus CServiceRouter::complete(const SClientRecord& provider, const services::ServiceReply& reply) noexcept
{
    auto* const route = find_route(reply.route);
    if ((route == nullptr) || (route->provider != &provider))
    {
        return EServiceStatus::stale;
    }
    auto* const operation = find_operation(*route, reply.request);
    if ((operation == nullptr) || operation->completed || !operation->delivered)
    {
        return EServiceStatus::stale;
    }
    const EServiceStatus max_status = operation->route->registration.value ?
        EServiceStatus::revision_conflict : EServiceStatus::delivery_failed;
    if ((reply.notice != EServiceNotice::completed) || (reply.opcode != operation->request.opcode) ||
        (reply.status > max_status) || (reply.payload_size > sizeof(reply.payload)))
    {
        return EServiceStatus::invalid_request;
    }
    for (std::uint32_t index = reply.payload_size; index < sizeof(reply.payload); ++index)
    {
        if (reply.payload[index] != 0u)
        {
            return EServiceStatus::invalid_request;
        }
    }
    if (operation->request.flags && (reply.status == EServiceStatus::success))
    {
        return EServiceStatus::invalid_request;
    }
    if (operation->assets)
    {
        operation->assets->settle_snapshot(operation->snapshot, nullptr);
    }
    operation->reply = reply;
    operation->completed = true;
    if (reply.status != EServiceStatus::success)
    {
        m_borrows.cancel(operation->borrow);
    }
    return EServiceStatus::success;
}

EServiceStatus CServiceRouter::prepare_borrow(SClientRecord& provider, const services::SServiceBorrowOffer& offer, services::SServiceBorrow& borrow) noexcept
{
    borrow = {};
    auto* const route = find_route(offer.route);
    if ((route == nullptr) || (route->provider != &provider))
    {
        return EServiceStatus::stale;
    }
    auto* const operation = find_operation(*route, offer.request);
    if ((operation == nullptr) || !operation->delivered)
    {
        return EServiceStatus::stale;
    }
    if (operation->request.flags)
    {
        return EServiceStatus::invalid_request;
    }
    if (operation->cancelled || route->closing || route->client->terminal())
    {
        return EServiceStatus::closing;
    }
    if (operation->completed || (operation->borrow.value != 0u))
    {
        return EServiceStatus::invalid_request;
    }
    const auto status = m_borrows.prepare(provider, *route->client, offer, operation->slot,
        operation->request.opcode, operation->delivered, borrow);
    if (status == EServiceStatus::success)
    {
        operation->borrow = borrow;
    }
    return status;
}

EServiceStatus CServiceRouter::begin_borrow_retirement(SClientRecord& provider, const services::SServiceBorrow borrow) noexcept
{
    return m_borrows.begin_retirement(provider, borrow);
}

EServiceStatus CServiceRouter::finish_borrow_retirement(SClientRecord& provider, const services::SServiceBorrow borrow) noexcept
{
    return m_borrows.finish_retirement(provider, borrow);
}

void CServiceRouter::release_borrow(SClientRecord& client, const services::ReleaseServiceBorrow& request) noexcept
{
    m_borrows.release(client, request);
}

void CServiceRouter::register_notification(SClientRecord& client, const services::RegisterServiceNotification& request, const std::int32_t slot) noexcept
{
    const auto result = m_borrows.register_notification(client, request);
    if (!client.reply(threading::make_pod_message(slot, result))) m_failed = true;
}

EServiceStatus CServiceRouter::bind_borrow_notification(SClientRecord& provider, const services::SServiceBorrow borrow,
    const services::SNotificationRegistration registration, threading::SNotificationEndpoint& endpoint) noexcept
{
    return m_borrows.bind_notification(provider, borrow, registration, endpoint);
}

void CServiceRouter::quiesce_borrow(SClientRecord& client, const services::ServiceBorrowQuiescent& request) noexcept
{
    m_borrows.quiescent(client, request);
}

void CServiceRouter::cancel_request(SClientRecord& client, const services::CancelServiceRequest& request) noexcept
{
    auto* const route = find_route(request.route);
    if ((route == nullptr) || (route->client != &client)) return;
    //  A successful result may already be queued, and its operation gone, while
    //  the consumer is still cancelling. Preserve that terminal result but retire
    //  its independent borrow so the consumer's closed state cannot strand it.
    m_borrows.cancel_request(client, request);
    if (auto* const operation = find_operation(*route, request.request)) cancel(*operation);
}

bool CServiceRouter::provider_borrows_retired(const SClientRecord& provider) const noexcept
{
    return m_borrows.provider_retired(provider);
}

void CServiceRouter::close_provider_admission(SClientRecord& provider) noexcept
{
    provider.provider_closed = true;
    for (SOperation& operation : m_operations)
    {
        if (operation.route && (operation.route->provider == &provider) && !operation.delivered)
        {
            fail(operation, EServiceStatus::closing);
        }
    }
}

void CServiceRouter::fail(SOperation& operation, const EServiceStatus status) noexcept
{
    if (operation.assets)
    {
        operation.assets->settle_snapshot(operation.snapshot, nullptr);
    }
    operation.reply = {};
    operation.reply.route = operation.request.route;
    operation.reply.request = operation.request.request;
    operation.reply.opcode = operation.request.opcode;
    operation.reply.status = status;
    operation.completed = true;
    operation.delivered = true;
}

void CServiceRouter::progress() noexcept
{
    progress_facilities();
    //  Closed providers settle undispatched work locally. Publication remains
    //  exclusively in the bounded per-recipient output turn.
    for (SOperation& operation : m_operations)
    {
        if (operation.route && !operation.delivered && !operation.completed && !operation.cancelled &&
            (operation.route->provider->provider_closed || operation.route->provider->terminal()))
        {
            fail(operation, EServiceStatus::closing);
        }
    }
    for (auto& operation : m_operations)
    {
        if (operation.route == nullptr) continue;
        if (!operation.delivered || (!operation.completed && !operation.cancelled) ||
            !m_borrows.publication_settled(operation.borrow))
        {
            continue;
        }
        //  A cancelled wait can finish before its accepted provider work drains.
        if (operation.terminal_sent && operation.completed)
        {
            operation = {};
        }
    }
    for (SRoute& route : m_routes)
    {
        if ((route.client != nullptr) && route.closing && route_idle(route))
        {
            route = {};
        }
    }
}

bool CServiceRouter::output_ready(const SOperation& operation, const SClientRecord& client) const noexcept
{
    if (!operation.route) return false;
    if (operation.route->provider == &client)
    {
        if (operation.cancelled && operation.delivered && !operation.completed && !operation.cancellation_notified && !client.terminal())
        {
            return true;
        }
        if (!operation.delivered && !operation.completed && !operation.cancelled && !client.provider_closed && !client.terminal())
        {
            //  Commands to one provider preserve their accepted order across
            //  routes. Other results still rotate independently of that FIFO.
            for (const SOperation& earlier : m_operations)
            {
                if (earlier.route && (earlier.route->provider == &client) && !earlier.delivered &&
                    !earlier.completed && !earlier.cancelled && (earlier.order < operation.order))
                {
                    return false;
                }
            }
            return true;
        }
    }
    return (operation.route->client == &client) && operation.delivered && !operation.terminal_sent &&
        (operation.completed || operation.cancelled) && m_borrows.publication_settled(operation.borrow);
}

bool CServiceRouter::output_ready(const SClientRecord& client) const noexcept
{
    for (const SOperation& operation : m_operations)
    {
        if (output_ready(operation, client)) return true;
    }
    return false;
}

void CServiceRouter::retry_output(SClientRecord& client) noexcept
{
    std::int32_t& cursor = client.output_cursors[static_cast<std::uint32_t>(EOutputProducer::service)];
    for (std::uint32_t offset = 1u; offset <= 256u; ++offset)
    {
        const std::uint32_t index = (static_cast<std::uint32_t>(cursor) + offset) & 255u;
        SOperation& operation = m_operations[index];
        if (!output_ready(operation, client)) continue;
        cursor = static_cast<std::int32_t>(index);
        if (operation.route->provider == &client)
        {
            if (!operation.delivered)
            {
                operation.delivered = client.post(threading::make_pod_message(-1,
                    services::ServiceCommand{ operation.order, &operation.descriptor }));
            }
            else
            {
                operation.cancellation_notified = client.post(threading::make_pod_message(-1,
                    services::ServiceRequestCancelled{ operation.request.route, operation.request.request }));
            }
        }
        else
        {
            services::ServiceReply reply = operation.reply;
            if (operation.cancelled)
            {
                reply = {};
                reply.route = operation.request.route;
                reply.request = operation.request.request;
                reply.opcode = operation.request.opcode;
                reply.status = EServiceStatus::cancelled;
            }
            const EReplyPublication outcome = client.publish_reply(threading::make_pod_message(operation.slot, reply));
            operation.terminal_sent = outcome != EReplyPublication::busy;
            if (operation.terminal_sent && operation.assets)
            {
                operation.assets->settle_snapshot(operation.snapshot, ((outcome == EReplyPublication::queued) ? &client : nullptr));
            }
            if (operation.terminal_sent && operation.completed)
            {
                operation = {};
            }
        }
        return;
    }
}

void CServiceRouter::cancel(SOperation& operation) noexcept
{
    if (operation.completed && operation.delivered)
    {
        return;
    }
    if (operation.assets)
    {
        operation.assets->settle_snapshot(operation.snapshot, nullptr);
    }
    operation.cancelled = true;
    m_borrows.cancel(operation.borrow);
    if (!operation.delivered)
    {
        fail(operation, EServiceStatus::cancelled);
    }
}

void CServiceRouter::stop_provider(SClientRecord& provider, const bool quiescent) noexcept
{
    provider.provider_closed = true;
    m_borrows.stop_provider(provider);
    if (quiescent && !m_borrows.provider_retired(provider)) m_failed = true;
    for (auto& route : m_routes)
        if (route.provider == &provider) route.closing = true;
    for (auto& operation : m_operations)
        if ((operation.route != nullptr) && (operation.route->provider == &provider) &&
            !(operation.completed && operation.delivered) &&
            (quiescent || (!operation.delivered))) fail(operation, EServiceStatus::cancelled);
}

void CServiceRouter::retire_client(SClientRecord& client) noexcept
{
    m_borrows.retire_client(client, client.execution_quiescent());
    for (auto& route : m_routes)
        if (route.client == &client) route.closing = true;
    for (auto& operation : m_operations)
        if ((operation.route != nullptr) && (operation.route->client == &client) &&
            !(operation.completed && operation.delivered)) cancel(operation);
}

bool CServiceRouter::client_idle(const SClientRecord& client) const noexcept
{
    for (const SFacility& record : m_facilities)
    {
        if (record.worker == &client) return false;
    }
    for (const auto& route : m_routes)
    {
        if ((route.client == &client) || (route.provider == &client))
        {
            return false;
        }
    }
    return true;
}

bool CServiceRouter::provider_has_obligations(const SClientRecord& provider) const noexcept
{
    for (const SRoute& route : m_routes)
    {
        if ((route.provider == &provider) && !route_idle(route))
        {
            return true;
        }
    }
    for (const SFacility& facility : m_facilities)
    {
        if ((facility.worker == &provider) && !facility_settled(facility))
        {
            return true;
        }
    }
    return false;
}

bool CServiceRouter::provider_in_use(const SClientRecord& provider) const noexcept
{
    for (const auto& route : m_routes) if (route.provider == &provider) return true;
    return false;
}

}   //  namespace host
