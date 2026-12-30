
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    host_endpoints.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    20 Nov 26
//
//  Host endpoint creation, common dispatch and safe module execution retirement.

#include "runtime/host.hpp"
#include "framework/services/provider_messages.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "foundation/system/system_id_registry.hpp"

namespace host
{

std::uint64_t CHost::allocate_identity() noexcept
{
    const std::uint64_t identity = m_next_identity;
    if (!identity)
    {
        begin_emergency_shutdown();
        return 0u;
    }
    m_next_identity = (identity == UINT64_MAX) ? 0u : (identity + 1u);
    return identity;
}

SModuleEndpoints* CHost::module_endpoints(const module_ids::id_type module) noexcept
{
    if (!module_ids::ops::is_valid_id(module))
    {
        return nullptr;
    }
    const std::uint64_t index = module_ids::ops::decode_id(module).raw_value();
    return ((index < module_ids::k_count) && m_modules[index]) ? &*m_modules[index] : nullptr;
}

SClientRecord* CHost::module_client(const module_ids::id_type module) noexcept
{
    SModuleEndpoints* const record = module_endpoints(module);
    return (record && record->coordinator) ? &*record->coordinator : nullptr;
}

SClientRecord* CHost::first_client() noexcept
{
    for (TInstance<SModuleEndpoints>& module : m_modules)
    {
        if (module && module->coordinator)
        {
            return &*module->coordinator;
        }
    }
    return nullptr;
}

SClientRecord* CHost::next_client(const SClientRecord& previous) noexcept
{
    bool found = false;
    for (TInstance<SModuleEndpoints>& module : m_modules)
    {
        if (!module) continue;
        if (module->coordinator)
        {
            if (found) return &*module->coordinator;
            found = &*module->coordinator == &previous;
        }
        for (std::int32_t slot = module->threads.first_live(); slot >= 0; slot = module->threads.next_live(slot))
        {
            SRequestedThread& thread = *module->threads.get_object(slot);
            if (!thread.client) continue;
            if (found) return &*thread.client;
            found = &*thread.client == &previous;
        }
    }
    return nullptr;
}

SClientRecord* CHost::client_for(const threading::CThreadPackage& package) noexcept
{
    for (SClientRecord* client = first_client(); client; client = next_client(*client))
    {
        if (client->thread == &package) return client;
    }
    return nullptr;
}

SClientRecord* CHost::designated_client(const module_ids::id_type module) noexcept
{
    SModuleEndpoints* const record = module_endpoints(module);
    if (!record || !record->designated_service.value)
    {
        return nullptr;
    }
    for (std::int32_t slot = record->threads.first_live(); slot >= 0; slot = record->threads.next_live(slot))
    {
        SRequestedThread& thread = *record->threads.get_object(slot);
        if ((thread.identity.value == record->designated_service.value) && thread.client &&
            !thread.client->stop_requested && !thread.client->terminal())
        {
            return &*thread.client;
        }
    }
    return nullptr;
}

SClientRecord* CHost::endpoint_client(const system_ids::id_type address) noexcept
{
    if (!system_ids::ops::is_valid_id(address))
    {
        return nullptr;
    }
    const module_ids::id_type module = system_ids::ops::get_module_id(address);
    const thread_ids::id_type thread = system_ids::ops::get_thread_id(address);
    SModuleEndpoints* const endpoints = module_endpoints(module);
    if (!endpoints) return nullptr;
    if (thread == thread_ids::host)
    {
        return endpoints->coordinator ? &*endpoints->coordinator : nullptr;
    }
    for (std::int32_t slot = endpoints->threads.first_live(); slot >= 0; slot = endpoints->threads.next_live(slot))
    {
        SRequestedThread& candidate = *endpoints->threads.get_object(slot);
        if ((candidate.thread == thread) && candidate.client)
        {
            return &*candidate.client;
        }
    }
    return nullptr;
}

threading::CThreadPackage* CHost::module_thread_package(const module_ids::id_type module) noexcept
{
    SClientRecord* const client = designated_client(module);
    return client ? client->thread : nullptr;
}

void CHost::create_child(SClientRecord& requester, const modules::SChildExecution& request,
    const std::int32_t correlation) noexcept
{
    using services::EServiceStatus;
    SModuleEndpoints* const module = module_endpoints(requester.module);
    if (!module || (module->state.instance.value != requester.instance.value))
    {
        requester.endpoint->fail(threading::EEndpointFailure::lifecycle_failure);
        return;
    }
    if (!module->threads.is_ready() && !module->threads.initialise())
    {
        SLifecycleMessage failure;
        failure.operation = ELifecycle::child_created;
        failure.correlation = correlation;
        failure.notification.status = EServiceStatus::allocation_failed;
        requester.retain_control(failure);
        return;
    }
    const std::int32_t slot = module->threads.emplace();
    if (slot < 0)
    {
        SLifecycleMessage failure;
        failure.operation = ELifecycle::child_created;
        failure.correlation = correlation;
        failure.notification.status = EServiceStatus::allocation_failed;
        requester.retain_control(failure);
        return;
    }
    SRequestedThread& attempt = *module->threads.get_object(slot);
    attempt.thread = request.thread;
    attempt.requester = &requester;
    attempt.origin = requester.identity;
    attempt.correlation = correlation;
    attempt.outcome_ready = true;
    attempt.outcome = EServiceStatus::invalid_request;
    if ((correlation < 0) || !request.descriptor || !request.descriptor->is_valid() || !request.descriptor->create ||
        request.descriptor->flags || (request.thread == thread_ids::host) || !thread_ids::ops::is_valid_id(request.thread) ||
        !system_id_registry::lookup_thread_name(request.thread) ||
        (request.priority > platform::threading::EThreadPriority::Realtime) || (request.designated_service > 1u))
    {
        return;
    }
    //  Copy while the request's descriptor is pinned by its creation outcome.
    attempt.execution = *request.descriptor;
    attempt.outcome = EServiceStatus::closing;
    if (module->aggregate || requester.closure.preparation || module->state.stopping.load(std::memory_order_acquire) ||
        requester.seal_pending || m_work_admission_closed)
    {
        return;
    }
    attempt.outcome = EServiceStatus::occupied;
    if (request.designated_service && module->designated_service.value)
    {
        return;
    }
    for (std::int32_t other = module->threads.first_live(); other >= 0; other = module->threads.next_live(other))
    {
        const SRequestedThread& existing = *module->threads.get_object(other);
        if ((other != slot) && existing.identity.value && (existing.thread == request.thread))
        {
            return;
        }
    }
    attempt.outcome = EServiceStatus::allocation_failed;
    attempt.identity.value = allocate_identity();
    if (!attempt.identity.value) return;
    threading::ThreadConfig config;
    config.thread_id = request.thread;
    config.worker_module_id = requester.module;
    config.priority = request.priority;
    if (!attempt.package.emplace(config, m_perf_count_conversion) ||
        !attempt.client.emplace(requester.module, attempt.identity.value, &*attempt.package, module->state.instance)) return;
    SClientRecord& client = *attempt.client;
    client.owner_wake = m_owner_wait.endpoint();
    client.endpoint->module_state = &module->state;
    const bool prepared = client.initialise_execution(*module->binding, attempt.execution, request.context) &&
        attempt.package->install_owner_wake(m_owner_wait.endpoint()) &&
        client.install_host_execution(m_maintenance.restrictions().reader()) &&
        attempt.package->install_batch_client(m_batch_pool.shared(), requester.module, module->binding);
    if (prepared) m_module_service.progress_failures(client);
    if (!prepared || !attempt.package->startup())
    {
        client.phase = EClientPhase::stopped;
        attempt.outcome = EServiceStatus::native_failure;
        return;
    }
    if (request.designated_service) module->designated_service = attempt.identity;
    attempt.outcome_ready = false;
}

bool CHost::drain_module_controls(std::uint32_t& count) noexcept
{
    bool drained = true;
    for (SClientRecord* client = first_client(); client; client = next_client(*client))
    {
        if (!client->channel) continue;
        SLifecycleMessage message;
        while ((count < 64u) && client->channel->read_host_control(message))
        {
            ++count;
            receive_module_control(*client, message);
        }
        progress_module_frontiers(*client);
        client->flush_controls();
        if (client->channel->lifecycle.to_host.readable_count()) drained = false;
    }
    if (!drained) m_turn_pending = true;
    return drained;
}

void CHost::receive_module_control(SClientRecord& client, const SLifecycleMessage& message) noexcept
{
    using services::EServiceStatus;
    const connections::SToken token = message.notification.connection;
    switch (message.operation)
    {
        case ELifecycle::ready:
        {
            SModuleEndpoints* const module = module_endpoints(client.module);
            if (!module || (module->state.instance.value != client.instance.value))
            {
                break;
            }
            if (client.stop_requested || client.terminal() || client.seal_pending ||
                module->state.stopping.load(std::memory_order_acquire)) return;
            if (!client.thread) return; //  Pump observes the same preamble state directly.
            for (std::int32_t slot = module->threads.first_live(); slot >= 0; slot = module->threads.next_live(slot))
            {
                SRequestedThread& attempt = *module->threads.get_object(slot);
                if (!attempt.client || (&*attempt.client != &client))
                {
                    continue;
                }
                if (attempt.ready_observed || (client.phase != EClientPhase::starting) || (attempt.package->preparation() != 1u))
                {
                    break;
                }
                attempt.ready_observed = true;
                client.phase = EClientPhase::ready;
                return;
            }
            break;
        }
        case ELifecycle::create_child:
        {
            create_child(client, message.child, message.correlation);
            return;
        }
        case ELifecycle::prepare_child:
        {
            prepare_child(client, message);
            return;
        }
        case ELifecycle::prepared:
        {
            if (!client.prepare_sent || (client.preparation.preparation != message.notification.preparation) ||
                (client.instance.value != message.notification.instance.value)) break;
            client.prepared = true;
            // A prepared child may retire before another endpoint has output capacity.
            for (SClientRecord* requester = first_client(); requester; requester = next_client(*requester))
            {
                if (requester->instance.value != client.instance.value)
                {
                    continue;
                }
                for (auto& outcome : requester->preparations)
                {
                    if (!outcome.terminal && (outcome.correlation >= 0) &&
                        (outcome.target.value == client.identity.value) && (outcome.token == client.preparation.preparation))
                    {
                        outcome.terminal = true;
                        outcome.status = EServiceStatus::success;
                    }
                }
            }
            m_turn_pending = true;
            return;
        }
        case ELifecycle::membership_observed:
        {
            SModuleEndpoints* const module = module_endpoints(client.module);
            if (!module || (module->coordinator.operator->() != &client) || !module->membership_sent ||
                (module->aggregate != message.notification.aggregate) || (module->membership_revision != message.notification.revision)) break;
            module->membership_observed = true;
            m_turn_pending = true;
            return;
        }
        case ELifecycle::prepare_result_observed:
        {
            for (auto& outcome : client.preparations)
            {
                if (outcome.sent && (outcome.correlation == message.correlation) &&
                    (outcome.target.value == message.notification.first.value) && (outcome.token == message.notification.preparation))
                {
                    outcome = {};
                    m_turn_pending = true;
                    return;
                }
            }
            break;
        }
        case ELifecycle::stop_child:
        {
            SLifecycleMessage result;
            result.operation = ELifecycle::child_stop_result;
            result.correlation = message.correlation;
            result.notification.first = message.notification.first;
            result.notification.status = EServiceStatus::stale;
            for (SClientRecord* target = first_client(); target; target = next_client(*target))
            {
                if (target->identity.value != message.notification.first.value)
                {
                    continue;
                }
                if ((target->instance.value == client.instance.value) && target->thread)
                {
                    const SModuleEndpoints* const module = module_endpoints(client.module);
                    if (module && module->aggregate && !module->state.stopping.load(std::memory_order_acquire))
                    {
                        result.notification.status = EServiceStatus::closing;
                    }
                    else
                    {
                        if (m_emergency_shutdown || (module && module->state.stopping.load(std::memory_order_acquire)))
                        {
                            target->request_exit();
                        }
                        else
                        {
                            prepare_execution(*target, 0u, modules::EExecutionStop::requested);
                            target->stop_after_preparation = true;
                        }
                        result.notification.status = EServiceStatus::success;
                    }
                }
                else result.notification.status = EServiceStatus::invalid_request;
                break;
            }
            client.retain_control(result);
            return;
        }
        case ELifecycle::stop_module:
        {
            SModuleEndpoints* const module = module_endpoints(client.module);
            if (!module || (module->state.instance.value != client.instance.value))
            {
                break;
            }
            CModuleService::SRole* const role = m_module_service.role(
                static_cast<std::uint32_t>(module_ids::ops::decode_id(client.module).raw_value()));
            if (role && !m_module_service.protected_provider(role->instance) && ((role->phase == CModuleService::EPhase::ready) || (role->phase == CModuleService::EPhase::activating)))
            {
                role->self_shutdown = client.module == module_ids::executive;
                m_module_service.phase(*role, CModuleService::EPhase::preparing);
            }
            return;
        }
        case ELifecycle::dependency_acknowledged:
        {
            m_module_service.acknowledge_failure(client, message.notification.dependency);
            return;
        }
        case ELifecycle::close_provider_admission:
        {
            if (client.close_frontier_pending || client.admission_frontier_fixed)
            {
                break;
            }
            client.close_frontier = message.frontier;
            client.close_frontier_pending = true;
            return;
        }
        case ELifecycle::seal:
        {
            if (client.seal_pending || (message.frontier.pods < client.last_independent_pod) ||
                (message.frontier.owners < client.last_independent_owner)) break;
            client.seal_boundary = { message.frontier.pods, message.frontier.owners };
            client.seal_pending = true;
            m_direct_connections.close_client(client);
            return;
        }
        case ELifecycle::participate:
        {
            m_direct_connections.register_client(client, message.correlation);
            return;
        }
        case ELifecycle::connect:
        {
            SDirectRequest request;
            request.first = message.first_address;
            request.second = message.second_address;
            request.version = message.notification.connection_version;
            request.bulk = message.notification.bulk;
            request.pod_admission = message.notification.pod_admission;
            SClientRecord* const first = endpoint_client(request.first);
            SClientRecord* const second = endpoint_client(request.second);
            if (request.bulk.is_bulk() && first && second)
            {
                request.bulk_peer = (first->module == client.module) ? second->module : first->module;
            }
            m_direct_connections.request(client, first, second, request, message.correlation, m_maintenance.restrictions().reader());
            return;
        }
        case ELifecycle::decision:
        {
            m_direct_connections.decision(client, token, message.notification.connection_status);
            return;
        }
        case ELifecycle::installed:
        {
            m_direct_connections.ready(client, token);
            return;
        }
        case ELifecycle::activated:
        {
            m_direct_connections.activated(client, token);
            return;
        }
        case ELifecycle::close:
        {
            m_direct_connections.close(client, token, message.notification.connection_status);
            return;
        }
        case ELifecycle::quiescent:
        {
            m_direct_connections.quiescent(client, token);
            return;
        }
        default:
        {
            break;
        }
    }
    client.endpoint->fail(threading::EEndpointFailure::lifecycle_failure);
}

void CHost::progress_module_frontiers(SClientRecord& client) noexcept
{
    if (!client.channel) return;
    progress_preparation(client);
    m_module_service.progress_failures(client);
    if (client.close_frontier_pending && (client.accounted_pods >= client.close_frontier.pods) &&
        (client.accounted_owners >= client.close_frontier.owners))
    {
        m_service_router.close_provider_admission(client);
        client.close_frontier.host_output = client.pending_replies->issued();
        client.close_frontier_pending = false;
        client.admission_frontier_fixed = client.admission_notice_pending = true;
    }
    if (client.admission_notice_pending)
    {
        SLifecycleMessage result;
        result.operation = ELifecycle::provider_admission_closed;
        result.frontier = client.close_frontier;
        if (client.terminal() || client.channel->host_control(result)) client.admission_notice_pending = false;
    }
    const SModuleEndpoints* const module = module_endpoints(client.module);
    const bool children_remain = module && (&*module->coordinator == &client) && !module->threads.is_empty();
    if (!children_remain && client.seal_pending && !client.seal_acknowledged && (client.accounted_pods >= client.seal_boundary.pods) &&
        (client.accounted_owners >= client.seal_boundary.owners) && m_direct_connections.client_idle(client) &&
        m_service_router.provider_borrows_retired(client) && m_module_service.permits_seal(client) && !client.invocation_active)
    {
        //  This grants affine destruction, not just transport accounting. Borrow
        //  retirement includes the provider's notification leases and client
        //  users; the serviced endpoint's own join follows its destroy callback.
        SLifecycleMessage result;
        result.operation = ELifecycle::sealed;
        client.seal_acknowledged = client.terminal() || client.channel->host_control(result);
    }
}

void CHost::close_work(SClientRecord& client, const modules::EPreparationScope scope,
    const modules::EExecutionStop reason) noexcept
{
    if (client.closure.preparation) return;
    client.closure.preparation = allocate_identity();
    client.closure.scope = scope;
    client.closure.stop_reason = reason;
    client.closure.first = client.identity;
    client.closure.instance = client.instance;
    m_module_service.withdraw(client);
}

void CHost::prepare_execution(SClientRecord& client, const std::uint64_t aggregate,
    const modules::EExecutionStop reason) noexcept
{
    if (client.preparation.preparation) return;
    const auto scope = aggregate ? modules::EPreparationScope::module : modules::EPreparationScope::execution;
    close_work(client, scope, reason);
    client.preparation = client.closure;
    client.preparation.scope = scope;
    client.preparation.preparation = allocate_identity();
    client.preparation.aggregate = aggregate;
    client.preparation.stop_reason = reason;
}

void CHost::prepare_child(SClientRecord& requester, const SLifecycleMessage& message) noexcept
{
    using services::EServiceStatus;
    SClientRecord::SPrepareOutcome* record = nullptr;
    for (auto& outcome : requester.preparations)
    {
        if (outcome.correlation < 0)
        {
            record = &outcome;
            break;
        }
    }
    if (!record)
    {
        requester.endpoint->fail(threading::EEndpointFailure::accounting_failure);
        return;
    }
    record->correlation = message.correlation;
    record->target = message.notification.first;
    record->aggregate = message.notification.aggregate;
    record->status = EServiceStatus::stale;
    record->terminal = true;
    SModuleEndpoints* const module = module_endpoints(requester.module);
    if (!module) return;
    if (record->aggregate && ((module->aggregate != record->aggregate) || (&*module->coordinator != &requester)))
    {
        record->status = EServiceStatus::invalid_request;
        return;
    }
    for (std::int32_t i = module->threads.first_live(); i >= 0; i = module->threads.next_live(i))
    {
        SRequestedThread& child = *module->threads.get_object(i);
        if (!child.client || (child.identity.value != record->target.value))
        {
            continue;
        }
        if (child.client->terminal()) return;
        prepare_execution(*child.client, record->aggregate, requester.preparation.stop_reason);
        record->token = child.client->preparation.preparation;
        record->terminal = child.client->prepared;
        record->status = EServiceStatus::success;
        return;
    }
}

void CHost::progress_preparation(SClientRecord& client) noexcept
{
    if (client.terminal() || !client.channel)
    {
        return;
    }
    if (client.prepared && client.stop_after_preparation)
    {
        const SModuleEndpoints* const module = module_endpoints(client.module);
        if (module && (!module->aggregate || module->state.stopping.load(std::memory_order_acquire)))
        {
            client.stop_after_preparation = false;
            client.request_exit();
        }
    }
    SLifecycleMessage message;
    if (client.closure.preparation && !client.closure_sent)
    {
        message.operation = ELifecycle::admission_closed;
        message.notification = client.closure;
        if (!client.channel->host_control(message)) return;
        client.closure_sent = true;
    }
    if (client.preparation.preparation && !client.prepare_sent)
    {
        message.operation = ELifecycle::prepare_shutdown;
        message.notification = client.preparation;
        if (!client.channel->host_control(message)) return;
        client.prepare_sent = true;
    }
    for (auto& record : client.preparations)
    {
        if ((record.correlation < 0) || record.sent)
        {
            continue;
        }
        if (!record.terminal)
        {
            record.status = services::EServiceStatus::native_failure;
            record.terminal = true;
            for (SClientRecord* target = first_client(); target; target = next_client(*target))
            {
                if ((target->identity.value == record.target.value) && !target->terminal() &&
                    (target->preparation.preparation == record.token))
                {
                    record.terminal = target->prepared;
                    record.status = services::EServiceStatus::success;
                    break;
                }
            }
        }
        if (!record.terminal) continue;
        message.operation = ELifecycle::child_prepare_result;
        message.correlation = record.correlation;
        message.notification.instance = client.instance;
        message.notification.first = record.target;
        message.notification.aggregate = record.aggregate;
        message.notification.preparation = record.token;
        message.notification.status = record.status;
        record.sent = client.channel->host_control(message);
    }
}

bool CHost::prepare_module(SModuleEndpoints& module, const modules::EExecutionStop reason) noexcept
{
    if (m_emergency_shutdown || module.coordinator->terminal())
    {
        return true;
    }
    SClientRecord& coordinator = *module.coordinator;
    if (!module.aggregate) module.aggregate = allocate_identity();
    prepare_execution(coordinator, module.aggregate, reason);
    progress_preparation(coordinator);
    bool membership_complete = true;
    bool prepared = coordinator.prepared;
    for (std::int32_t i = module.threads.first_live(); i >= 0; i = module.threads.next_live(i))
    {
        SRequestedThread& child = *module.threads.get_object(i);
        if (!child.outcome_ready || !child.creation_sent)
        {
            membership_complete = false;
            continue;
        }
        if (!child.client || (child.outcome != services::EServiceStatus::success))
        {
            continue;
        }
        close_work(*child.client, modules::EPreparationScope::module, reason);
        if (!child.member_sent && coordinator.prepare_sent)
        {
            SLifecycleMessage member;
            member.operation = ELifecycle::preparation_member;
            member.notification.instance = module.state.instance;
            member.notification.aggregate = module.aggregate;
            member.notification.revision = module.membership_revision + 1u;
            member.notification.first = child.identity;
            member.notification.thread = child.thread;
            member.notification.preparation = child.client->preparation.preparation;
            if (coordinator.channel->host_control(member))
            {
                child.member_sent = true;
                ++module.membership_revision;
            }
        }
        membership_complete = membership_complete && child.member_sent;
        prepared = prepared && child.client->prepared;
    }
    if (membership_complete && coordinator.prepare_sent && !module.membership_sent)
    {
        SLifecycleMessage settled;
        settled.operation = ELifecycle::membership_settled;
        settled.notification.aggregate = module.aggregate;
        settled.notification.revision = module.membership_revision;
        settled.notification.instance = module.state.instance;
        module.membership_sent = coordinator.channel->host_control(settled);
    }
    for (SClientRecord* endpoint = first_client(); endpoint; endpoint = next_client(*endpoint))
    {
        if ((endpoint->instance.value != module.state.instance.value) || endpoint->terminal())
        {
            continue;
        }
        for (const auto& outcome : endpoint->preparations)
        {
            if (outcome.correlation >= 0) return false;
        }
    }
    return prepared && module.membership_observed;
}

void CHost::stop_module(SModuleEndpoints& module, const modules::EExecutionStop reason) noexcept
{
    module.state.stopping.store(1u, std::memory_order_release);
    if (module.pump) module.pump->request_stop(reason);
    //  The coordinator orders ordinary child shutdown. Only failure handling
    //  bypasses that ordering to attempt emergency quiescence.
    if (!m_emergency_shutdown && (reason != modules::EExecutionStop::creation_failure) &&
        (reason != modules::EExecutionStop::execution_failure))
    {
        return;
    }
    for (std::int32_t slot = module.threads.first_live(); slot >= 0; slot = module.threads.next_live(slot))
    {
        SRequestedThread& thread = *module.threads.get_object(slot);
        if (thread.client) thread.client->request_exit();
    }
}

bool CHost::retire_endpoint(SClientRecord& client) noexcept
{
    if (!client.execution_quiescent()) return false;
    const SModuleEndpoints* const module = module_endpoints(client.module);
    if (module && client.channel)
    {
        for (std::int32_t slot = module->threads.first_live(); slot >= 0; slot = module->threads.next_live(slot))
        {
            const SRequestedThread& attempt = *module->threads.get_object(slot);
            if (attempt.requester == &client) return false;
        }
    }
    m_module_service.depart(client);
    m_direct_connections.close_client(client);
    m_service_router.stop_provider(client, true);
    m_service_router.retire_client(client);
    m_asset_service.release_client_acquisitions(client);
    if (!m_direct_connections.client_idle(client) || !m_service_router.client_idle(client) ||
        !m_asset_service.client_idle(client) || !client.replies_idle())
    {
        return false;
    }
    client.flush();
    return true;
}

static bool child_notice(SRequestedThread& attempt, const ELifecycle operation) noexcept
{
    SLifecycleMessage message;
    message.operation = operation;
    message.correlation = attempt.correlation;
    message.notification.first = (attempt.outcome == services::EServiceStatus::success) ? attempt.identity : services::SClientToken{};
    message.notification.second = attempt.origin;
    message.notification.status = attempt.outcome;
    return attempt.requester->terminal() || attempt.requester->channel->host_control(message);
}

static void report_idle_failure(SClientRecord& client) noexcept
{
    if (!client.endpoint->native_wait || client.idle_fault_logged)
    {
        return;
    }
    const platform::threading::SOwnerWaitDiagnostic detail = client.endpoint->native_wait->diagnostic();
    if (detail.operation == platform::threading::EOwnerWaitOperation::none)
    {
        return;
    }
    client.idle_fault_logged = true;
    MV_LOG(error, "Host: worker wait failure module {}, instance {}, endpoint {}, thread {}, operation {}, domain {}, native error {}",
        client.module.raw_value(), client.instance.value, client.identity.value, client.endpoint->thread_id.raw_value(),
        static_cast<std::uint32_t>(detail.operation), static_cast<std::uint32_t>(detail.domain), detail.native_error);
}

void CHost::progress_threads(SModuleEndpoints& module) noexcept
{
    using services::EServiceStatus;
    for (std::int32_t slot = module.threads.first_live(); slot >= 0;)
    {
        const std::int32_t next = module.threads.next_live(slot);
        SRequestedThread& attempt = *module.threads.get_object(slot);
        if (!attempt.outcome_ready && attempt.package->preparation())
        {
            attempt.outcome = (attempt.package->preparation() == 1u) ? EServiceStatus::success : EServiceStatus::native_failure;
            attempt.outcome_ready = true;
            if (attempt.outcome == EServiceStatus::success)
            {
                MV_LOG_RICH(info, "Host: Module %s service thread started, endpoint %llu",
                    system_id_registry::lookup_module_name(attempt.client->module), attempt.identity.value);
            }
        }
        if (!attempt.outcome_ready)
        {
            slot = next;
            continue;
        }
        const bool success = attempt.outcome == EServiceStatus::success;
        if (!success && attempt.package && attempt.package->retains_execution() && !attempt.package->join_terminated_execution())
        {
            slot = next;
            continue;
        }
        if (!attempt.creation_sent)
        {
            attempt.creation_sent = child_notice(attempt, ELifecycle::child_created);
        }
        if (success && attempt.client && attempt.creation_sent && attempt.ready_observed && !attempt.ready_sent &&
            (attempt.client->phase == EClientPhase::ready) && !attempt.client->stop_requested &&
            !attempt.client->seal_pending && !attempt.client->provider_closed && !attempt.client->terminal() &&
            (attempt.client->direct_connections != EDirectConnectionState::closing) &&
            !module.state.stopping.load(std::memory_order_acquire))
        {
            attempt.ready_sent = child_notice(attempt, ELifecycle::child_ready);
        }
        if (attempt.client && (!success || attempt.package->execution_ended()))
        {
            if (!attempt.joined)
            {
                attempt.joined = attempt.package->join_terminated_execution();
                if (attempt.joined)
                {
                    MV_LOG_RICH(info, "Host: Module %s service thread joined, endpoint %llu",
                        system_id_registry::lookup_module_name(attempt.client->module), attempt.identity.value);
                }
            }
            if (attempt.joined)
            {
                attempt.client->phase = EClientPhase::stopped;
                if (success && (attempt.package->query_state() == threading::EThreadRunState::Failed))
                {
                    attempt.client->endpoint->fail(threading::EEndpointFailure::execution_failed);
                    if (!m_emergency_shutdown)
                    {
                        MV_LOG(error, "Host: requested execution failed, module {}, instance {}, endpoint {}, correlation {}",
                            attempt.client->module.raw_value(), attempt.client->instance.value, attempt.identity.value, attempt.correlation);
                        begin_emergency_shutdown();
                    }
                }
                if (success && attempt.creation_sent && !attempt.ended_sent)
                {
                    attempt.ended_sent = child_notice(attempt, ELifecycle::child_ended);
                }
                if ((!success || attempt.ended_sent) && retire_endpoint(*attempt.client) &&
                    attempt.client->retire_host_execution(false) && attempt.package->shutdown())
                {
                    //  A final publisher can fail after drain_client inspected
                    //  the endpoint. Shutdown has now excluded every publisher.
                    report_idle_failure(*attempt.client);
                    if (!m_emergency_shutdown && attempt.client->idle_fault_logged)
                    {
                        begin_emergency_shutdown();
                    }
                    MV_LOG_RICH(info, "Host: Module %s endpoint retired, endpoint %llu",
                        system_id_registry::lookup_module_name(attempt.client->module), attempt.identity.value);
                    m_asset_service.detach_client(*attempt.client);
                    attempt.client.reset();
                    attempt.package.reset();
                    attempt.retired = true;
                }
            }
        }
        if (!attempt.client && !success)
        {
            attempt.package.reset();
            attempt.retired = true;
        }
        if (attempt.retired && attempt.creation_sent)
        {
            if (!success || child_notice(attempt, ELifecycle::child_retired))
            {
                if (module.designated_service.value == attempt.identity.value) module.designated_service = {};
                (void)module.threads.erase(slot);
            }
        }
        slot = next;
    }
}

void CHost::start_pending_module(CModuleService::SRole& role) noexcept
{
    modules::CBoundModule* const binding = &role.binding;
    if (!binding) return;
    const module_ids::id_type identity = binding->advertised_module_identity().advertised_module_id;
    const std::uint64_t index = module_ids::ops::decode_id(identity).raw_value();
    const modules::SExecutionV1& capability = role.work.execution;
    if (!m_modules[index])
    {
        if (capability.flags & modules::k_execution_native_events)
        {
            for (const TInstance<SModuleEndpoints>& existing : m_modules)
            {
                if (existing && existing->pump && existing->pump->owns_native_events())
                {
                    m_module_service.failed_activation(role);
                    return;
                }
            }
        }
        const std::uint64_t instance = role.instance.value, endpoint = allocate_identity();
        if (!instance || !endpoint || !m_modules[index].emplace())
        {
            m_module_service.failed_activation(role);
            return;
        }
        SModuleEndpoints& module = *m_modules[index];
        module.state.instance = { instance };
        module.binding = binding;
        if (!module.threads.initialise() || !module.coordinator.emplace(identity, endpoint, nullptr, module.state.instance))
        {
            m_modules[index].reset();
            m_module_service.failed_activation(role);
            return;
        }
        SClientRecord& client = *module.coordinator;
        client.owner_wake = m_owner_wait.endpoint();
        client.endpoint->module_state = &module.state;
        if (!module.pump.emplace(client, *binding, capability, m_maintenance) || !module.pump->initialise() ||
            !client.endpoint->batch_owner.emplace(m_batch_pool.shared(), client.endpoint->control_state,
                client.endpoint->work_pending, identity, binding))
        {
            m_modules[index].reset();
            m_module_service.failed_activation(role);
            return;
        }
        client.endpoint->batch_client = &*client.endpoint->batch_owner;
        const modules::SServiceProviderV1& advertisement = role.work.service_provider;
        module.provider = { &client, advertisement.contracts, advertisement.contract_count, false };
        module.pump->activate();
    }
    SModuleEndpoints& module = *m_modules[index];
    if (module.pump->ready())
    {
        module.provider.installed = true;
        module.ready = true;
        m_module_service.activated(role);
        MV_LOG_RICH(info, "Host: Module %s execution activated", system_id_registry::lookup_module_name(identity));
    }
    else if (module.pump->failed() || module.coordinator->stop_requested || module.pump->stopped())
    {
        //  Escalate at the pending activation boundary, before cleanup can
        //  remove this failed coordinator or defer its outcome to a worker.
        //  The failed context need not have become an active module.
        if (module.pump->failed() && !m_emergency_shutdown)
        {
            begin_emergency_shutdown();
        }
        stop_module(module, modules::EExecutionStop::creation_failure);
        m_module_service.failed_activation(role);
    }
}

bool CHost::stop_module_thread(CModuleService::SRole& role) noexcept
{
    for (TInstance<SModuleEndpoints>& owned : m_modules)
    {
        if (!owned || (owned->coordinator->module != role.slot))
        {
            continue;
        }
        SModuleEndpoints& module = *owned;
        SClientRecord& client = *module.coordinator;
        stop_module(module, role.successor ?
            modules::EExecutionStop::replacement : modules::EExecutionStop::shutdown);
        if (module.threads.is_empty() && client.process_retention_eligible())
        {
            //  The failed destroy is never retried. Keep the endpoint, its
            //  dependencies, subscription and binding in the retained graph.
            m_retain_runtime = true;
            m_module_service.retained(role);
            return false;
        }
        if (!module.threads.is_empty() || !module.pump->stopped() || !retire_endpoint(client))
        {
            return false;
        }
        if (!module.pump->deactivated())
        {
            if (module.pump->retained())
            {
                m_retain_runtime = true;
                m_module_service.retained(role);
            }
            return false;
        }
        if (!client.retire_host_execution(true))
        {
            return false;
        }
        m_asset_service.detach_client(client);
        module.pump.reset();
        module.coordinator.reset();
        owned.reset();
        return true;
    }
    return true;
}

std::uint32_t client_reply_count(const threading::CErasedPodMsg& message) noexcept
{
    if (message.is_payload_a<SchemaProcessCancel>() ||
        message.is_payload_a<services::ReleaseServiceBorrow>() ||
        message.is_payload_a<services::ServiceBorrowQuiescent>() || message.is_payload_a<services::CancelServiceRequest>())
    {
        return 0u;
    }
    return message.is_payload_a<services::ServiceRequest>() ? 2u : 1u;
}

bool CHost::receive_endpoint_message(const threading::CErasedPodMsg& message, SClientRecord& client) noexcept
{
    using services::EServiceStatus;
    const std::int32_t slot = message.query_async_slot();
    services::FacilityRegisterRequest registration;
    services::FacilityReadRequest read;
    services::FacilityStatusRequest status;
    services::FacilityWithdrawRequest withdraw;
    if (message.copy_payload_to(registration))
    {
        const SModuleEndpoints* const module = module_endpoints(client.module);
        m_service_router.register_facility(registration, slot, client, (module ? &module->provider : nullptr), m_asset_service);
        return true;
    }
    if (message.copy_payload_to(read))
    {
        m_service_router.read_facility(read, slot, client);
        return true;
    }
    if (message.copy_payload_to(status))
    {
        m_service_router.update_status(status, slot, client);
        return true;
    }
    if (message.copy_payload_to(withdraw))
    {
        m_service_router.withdraw_facility(withdraw, slot, client);
        return true;
    }
    services::CompleteServiceRequest complete;
    services::CommitServiceResource commit;
    services::PrepareServiceBorrow prepare;
    services::BeginServiceBorrowRetirement begin;
    services::FinishServiceBorrowRetirement finish;
    services::BindServiceNotification bind;
    services::ProviderOperationResult result;
    if (message.copy_payload_to(complete)) result.status = m_service_router.complete(client, complete.reply);
    else if (message.copy_payload_to(commit)) result.status = m_service_router.commit_resource(client, commit.reply);
    else if (message.copy_payload_to(prepare)) result.status = m_service_router.prepare_borrow(client, prepare.offer, result.borrow);
    else if (message.copy_payload_to(begin)) result.status = m_service_router.begin_borrow_retirement(client, begin.borrow);
    else if (message.copy_payload_to(finish)) result.status = m_service_router.finish_borrow_retirement(client, finish.borrow);
    else if (message.copy_payload_to(bind)) result.status = m_service_router.bind_borrow_notification(client, bind.borrow, bind.registration, result.notification);
    else return false;
    (void)client.reply(threading::make_pod_message(slot, result));
    return true;
}

void CHost::drain_client(SClientRecord& client) noexcept
{
    client.terminal_before_drain = client.terminal();
    if (client.thread && client.terminal_before_drain && !client.thread->join_terminated_execution())
    {
        client.endpoint->fail(threading::EEndpointFailure::execution_failed);
        return;
    }
    const threading::CBatchClient* const batch = client.batch_client();
    if (client.terminal_before_drain && !client.invocation_active && batch && batch->outstanding())
    {
        //  Only the endpoint owner can consume batch returns. Execution has
        //  ended, so these obligations cannot settle through ordinary progress.
        client.endpoint->fail(threading::EEndpointFailure::lifecycle_failure);
    }
    const bool pods_drained = !client.pod_head_live && (!client.channel || !client.channel->to_host.readable_count());
    const bool owners_drained = !client.owner_head_live && !client.endpoint->worker_to_host_owned_msgs.readable_count();
    client.incoming_drained = pods_drained && owners_drained;
    if (client.channel)
    {
        //  Native termination may have become quiescent during this drain.
        //  Settle retained output now rather than depending on another wake.
        client.flush_replies();
        client.flush_controls();
        progress_module_frontiers(client);
    }
    if (client.execution_quiescent()) (void)retire_endpoint(client);
    report_idle_failure(client);
    const threading::EEndpointFailure failure = client.endpoint->failure.load(std::memory_order_acquire);
    if (failure != threading::EEndpointFailure::none)
    {
        m_module_service.unavailable(client.instance, modules::EModuleStatus::delivery_failed);
        if (m_emergency_shutdown) return;
        MV_LOG(error, "Host: endpoint failure module {}, instance {}, endpoint {}, stage {}",
            client.module.raw_value(), client.instance.value, client.identity.value, static_cast<std::uint32_t>(failure));
        begin_emergency_shutdown();
    }
}

void CHost::pump_clients() noexcept
{
    for (TInstance<SModuleEndpoints>& owned : m_modules)
    {
        if (!owned) continue;
        SModuleEndpoints& module = *owned;
        if (module.coordinator->stop_requested || module.state.stopping.load(std::memory_order_acquire))
        {
            stop_module(module, modules::EExecutionStop::requested);
        }
        module.pump->pump();
        m_turn_pending = m_turn_pending || module.pump->work_pending();
        m_native_stop_requested = m_native_stop_requested || module.pump->native_stop_requested();
        if (module.pump->stopped() && !module.threads.is_empty())
        {
            module.coordinator->endpoint->fail(threading::EEndpointFailure::lifecycle_failure);
        }
        if (module.pump->failed() && !m_emergency_shutdown)
        {
            m_module_service.unavailable(module.state.instance, modules::EModuleStatus::delivery_failed);
            MV_LOG(error, "Host: module coordinator failed, module {}, instance {}, endpoint {}",
                module.coordinator->module.raw_value(), module.state.instance.value, module.coordinator->identity.value);
            begin_emergency_shutdown();
        }
    }
    drain_module_inputs();
    for (SClientRecord* client = first_client(); client; client = next_client(*client)) drain_client(*client);
    for (TInstance<SModuleEndpoints>& module : m_modules)
    {
        if (module) progress_threads(*module);
    }
}

}   //  namespace host
