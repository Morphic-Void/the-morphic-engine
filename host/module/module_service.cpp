
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    module_service.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    20 Sep 26
//
//  Host admission, notification and storage for worker-owned binding transitions.

#include "host/module/module_service.hpp"
#include "host/system/system_id_definitions.hpp"
#include "host/runtime/host_payloads.hpp"
#include <local_type_ids.hpp>

namespace host
{

CModuleService::SRole::SRole(memory::CMemoryAllocator& allocator, const module_ids::id_type slot) noexcept
    : slot{ slot }, memory{ allocator, system_ids::ops::make_system_id(slot, thread_ids::host) }
{
}

std::uint64_t CModuleService::token() noexcept
{
    if (m_last_token == UINT64_MAX)
    {
        m_failed = true;
        return 0u;
    }
    return ++m_last_token;
}

void CModuleService::phase(SRole& role, const EPhase next) noexcept
{
    if (role.phase == next) return;
    role.phase = next;
    if (m_revision == UINT64_MAX) m_failed = true;
    else ++m_revision;
}

CModuleService::SRole* CModuleService::reserve_role(const SInstalledModule& entry) noexcept
{
    const auto index = module_ids::ops::decode_id(entry.slot).raw_value();
    if (!m_roles[index] && !m_roles[index].emplace(m_allocator, entry.slot))
    {
        return nullptr;
    }
    return &*m_roles[index];
}

const SInstalledModule* CModuleService::resolve(const modules::SModuleSelector& selector, EStatus& status) const noexcept
{
    const SInstalledModule* selected = nullptr;
    status = EStatus::invalid_request;
    if (selector.kind == modules::EModuleSelection::role_default)
    {
        static constexpr char empty[modules::k_implementation_name_capacity]{};
        if ((selector.role == mount_point_ids::executable) || !system_id_registry::find_mount_point(selector.role) ||
            selector.name_length || std::memcmp(selector.name, empty, sizeof(empty)))
        {
            return nullptr;
        }
        selected = m_inventory->role_default(selector.role);
    }
    else if ((selector.kind == modules::EModuleSelection::exact) && !selector.role.raw_value() &&
        modules::valid_inline_name(selector.name, selector.name_length))
    {
        selected = m_inventory->named(CStringView{ selector.name, selector.name_length });
    }
    else return nullptr;
    status = selected ? EStatus::success : EStatus::not_loaded;
    return selected;
}

bool CModuleService::bootstrap() noexcept
{
    const SInstalledModule* const selected = m_inventory->role_default(mount_point_ids::executive);
    SRole* const role = selected ? reserve_role(*selected) : nullptr;
    if (!role || (role->phase != EPhase::absent))
    {
        return false;
    }
    role->installed = selected;
    role->instance = { token() };
    role->bootstrap = true;
    phase(*role, EPhase::loading);
    return role->instance.value != 0u;
}

bool CModuleService::protected_provider(const modules::SModuleInstance provider) const noexcept
{
    if (!provider.value) return false;
    for (const auto& row : m_edges)
    {
        for (const SEdge& edge : row)
        {
            if (edge.token && (edge.provider.value == provider.value))
            {
                return true;
            }
        }
    }
    return false;
}

bool CModuleService::reaches(const modules::SModuleInstance start, const modules::SModuleInstance target,
    const std::uint32_t visited) const noexcept
{
    if (start.value == target.value) return true;
    for (std::uint32_t i = 0u; i < module_ids::k_count; ++i)
    {
        const std::uint32_t bit = 1u << i;
        if (visited & bit) continue;
        for (const SEdge& dependency : m_edges[i])
        {
            if (dependency.token && (dependency.consumer.value == start.value) &&
                reaches(dependency.provider, target, (visited | bit)))
            {
                return true;
            }
        }
    }
    return false;
}

bool CModuleService::request(const modules::SModuleTransition& request, const std::int32_t slot,
    SClientRecord& client, const bool closing, const bool provider_in_use) noexcept
{
    const bool acquire = request.action == EAction::acquire;
    const bool availability = acquire || (request.action == EAction::ensure);
    modules::ModuleResult result;
    result.action = request.action;
    result.module = request.module;
    EStatus status = EStatus::success;
    const SInstalledModule* selected = (request.action == EAction::unload) ? nullptr : resolve(request.selector, status);
    if (availability && selected) result.module = selected->slot;
    const auto index = module_ids::ops::decode_id(result.module).raw_value();
    SRole* current = (index < module_ids::k_count) ? role(static_cast<std::uint32_t>(index)) : nullptr;
    result.notice = modules::EModuleNotice::acknowledged;
    result.status = EStatus::success;
    if (!client.reply(threading::make_pod_message(slot, result))) m_failed = true;
    result.notice = modules::EModuleNotice::completed;
    if (current && current->installed)
    {
        result.instance = current->instance;
        result.identity = &current->installed->identity;
        result.available = current->phase == EPhase::ready;
    }
    if (closing) status = EStatus::closing;
    else if (!availability && (!system_id_registry::find_module(request.module) ||
        (request.module == module_ids::executable) || !request.expected.value ||
        (selected && (selected->slot != request.module))))
    {
        status = EStatus::invalid_request;
    }
    else if (!availability && (!current || !current->installed)) status = EStatus::not_loaded;
    else if (!availability && (current->instance.value != request.expected.value)) status = EStatus::stale;
    else if (!availability && protected_provider(current->instance)) status = EStatus::dependency_busy;
    else if (!availability && (provider_in_use || current->after_activation ||
        ((current->phase != EPhase::ready) && ((current->phase != EPhase::activating) ||
            (client.instance.value != current->instance.value))))) status = EStatus::busy;
    else if (availability && current && current->installed && selected)
    {
        if ((current->installed != selected) || current->after_activation) status = EStatus::busy;
        else if ((current->phase == EPhase::retained_failure) || (current->failure != EStatus::success)) status = EStatus::not_ready;
        else if (current->phase >= EPhase::preparing) status = EStatus::closing;
    }
    if (acquire && (status == EStatus::success) && ((client.module == selected->slot) ||
        (current && current->installed && reaches(current->instance, client.instance, 0u))))
    {
        status = EStatus::dependency_cycle;
    }
    SEdge* dependency = nullptr;
    SWaiter* waiter = nullptr;
    if (status == EStatus::success)
    {
        if (acquire)
        {
            dependency = &m_edges[module_ids::ops::decode_id(client.module).raw_value()][index];
            if (!dependency->token && !dependency->primary.client) waiter = &dependency->primary;
        }
        if (!waiter)
        {
            for (SWaiter& candidate : m_waiters)
            {
                if (!candidate.client)
                {
                    waiter = &candidate;
                    break;
                }
            }
        }
        if (!waiter) status = EStatus::busy;
        else if (!current && !(current = reserve_role(*selected))) status = EStatus::allocation_failed;
    }
    if (status != EStatus::success)
    {
        result.status = status;
        if (!client.reply(threading::make_pod_message(slot, result))) m_failed = true;
        return false;
    }
    if (availability && !current->installed)
    {
        current->installed = selected;
        current->replacement_loading = false;
        current->failure = EStatus::success;
        current->instance = { token() };
        phase(*current, EPhase::loading);
    }
    waiter->client = &client;
    waiter->slot = slot;
    waiter->target = selected ? selected : current->installed;
    waiter->result = result;
    if (dependency)
    {
        if (!dependency->token)
        {
            dependency->consumer = client.instance;
            dependency->provider = current->instance;
            dependency->token = token();
        }
        ++dependency->waiting;
    }
    if (!availability)
    {
        waiter->result.previous = current->instance;
        current->successor = selected;
        current->successor_instance = { selected ? token() : 0u };
        current->self_shutdown = (request.action == EAction::unload) && (client.module == module_ids::executive) &&
            (client.instance.value == current->instance.value);
        if (current->phase == EPhase::activating) current->after_activation = true;
        else phase(*current, EPhase::preparing);
    }
    else if (current->phase == EPhase::ready) finish(*waiter, *current, EStatus::success);
    return true;
}

CModuleService::SEdge& CModuleService::edge(const SWaiter& waiter) noexcept
{
    return m_edges[module_ids::ops::decode_id(waiter.client->module).raw_value()][module_ids::ops::decode_id(waiter.target->slot).raw_value()];
}

void CModuleService::finish(SWaiter& waiter, SRole& role, const EStatus status) noexcept
{
    waiter.complete = true;
    modules::ModuleResult& result = waiter.result;
    result.status = status;
    result.available = (role.phase == EPhase::ready);
    result.identity = role.installed ? &role.installed->identity : nullptr;
    result.instance = role.instance;
    if (result.action != EAction::acquire) return;
    SEdge& dependency = edge(waiter);
    --dependency.waiting;
    if (status == EStatus::success)
    {
        dependency.committed = true;
        result.dependency = dependency.token;
        auto& delivery = waiter.client->dependencies[module_ids::ops::decode_id(result.module).raw_value()];
        delivery.token = dependency.token;
        ++delivery.unissued;
    }
    if (!dependency.waiting && !dependency.committed) dependency.token = 0u;
}

void CModuleService::finish(SRole& role, const EStatus status) noexcept
{
    each_waiter([&](SWaiter& waiter) noexcept
    {
        if (waiter.client && !waiter.snapshot && !waiter.complete && (waiter.result.module == role.slot))
        {
            if (role.after_activation && (role.phase == EPhase::ready) &&
                ((waiter.result.action == EAction::unload) || (waiter.result.action == EAction::replace))) return;
            finish(waiter, role, status);
        }
    });
}

void CModuleService::dispatch(SRole& role, threading::CThreadPackage& worker, debug_system::CDebugServiceState* const debug) noexcept
{
    if (m_worker_role) return;
    SModuleWork& work = role.work;
    work.binding = &role.binding;
    work.selection = role.installed;
    work.registry = &system_registry_view();
    work.memory_context = &role.memory;
    work.debug_service = debug;
    work.unloading = role.phase == EPhase::unloading;
    if (!work.unloading)
    {
        work.physical_file.deallocate();
        (void)m_filesystem->resolve(work.selection->file, false, work.physical_file);
    }
    m_job = (m_job == INT32_MAX) ? 1 : (m_job + 1);
    const auto posted = worker.post(threading::make_pod_message(m_job, ModuleWorkRequest{ &work }));
    if (posted) m_worker_role = &role;
    else if (posted.status != threading::EEndpointPost::busy) retained(role);
}

void CModuleService::complete(const threading::CErasedPodMsg& message) noexcept
{
    ModuleWorkResult result;
    if (!m_worker_role || (message.query_async_slot() != m_job) || !message.copy_payload_to(result))
    {
        m_failed = true;
        return;
    }
    SRole& role = *m_worker_role;
    m_worker_role = nullptr;
    if (result.status != EStatus::success)
    {
        role.failure = result.status;
        if (role.binding.is_bound()) retained(role);
        else
        {
            role.installed = nullptr;
            role.instance = {};
            phase(role, EPhase::absent);
            finish(role, result.status);
        }
        return;
    }
    if (!role.work.unloading)
    {
        phase(role, EPhase::activating);
        return;
    }
    consumer_retired(role.instance);
    role.replacement_loading = role.successor != nullptr;
    if (role.replacement_loading && (role.slot == module_ids::executive)) role.bootstrap = true;
    role.installed = role.successor;
    role.instance = role.successor_instance;
    role.successor = nullptr;
    role.successor_instance = {};
    if (role.installed)
    {
        phase(role, EPhase::loading);
        return;
    }
    phase(role, EPhase::absent);
    finish(role, role.failure);
}

bool CModuleService::cancel_unused_start(SRole& role, const bool global_closure, const bool exposed) noexcept
{
    if (!global_closure && (role.bootstrap || role.replacement_loading))
    {
        return false;
    }
    bool wanted = false;
    each_waiter([&](const SWaiter& waiter) noexcept
    {
        if (waiter.client && !waiter.complete && !waiter.snapshot && (waiter.result.module == role.slot)) wanted = true;
    });
    if (wanted && !global_closure)
    {
        return false;
    }

    role.failure = EStatus::closing;
    role.replacement_loading = false;
    role.after_activation = false;
    role.successor = nullptr;
    role.successor_instance = {};
    finish(role, EStatus::closing);
    if (&role == m_worker_role) return true;
    if (role.binding.is_bound()) phase(role, exposed ? EPhase::preparing : EPhase::unloading);
    else
    {
        role.installed = nullptr;
        role.instance = {};
        phase(role, EPhase::absent);
    }
    return false;
}

void CModuleService::activated(SRole& role) noexcept
{
    role.replacement_loading = false;
    phase(role, EPhase::ready);
    finish(role, EStatus::success);
}

void CModuleService::failed_activation(SRole& role) noexcept
{
    role.failure = EStatus::installation_failed;
    phase(role, EPhase::preparing);
    // Commit activation failures before emergency closure can withdraw their waiters.
    each_waiter([&](SWaiter& waiter) noexcept
    {
        if ((waiter.client != nullptr) && !waiter.complete && !waiter.snapshot && (waiter.result.module == role.slot) &&
            ((waiter.result.action == EAction::ensure) || (waiter.result.action == EAction::acquire)))
        {
            finish(waiter, role, role.failure);
        }
    });
}

void CModuleService::retained(SRole& role) noexcept
{
    role.failure = EStatus::unload_failed;
    phase(role, EPhase::retained_failure);
    finish(role, role.failure);
    m_failed = true;
}

void CModuleService::withdraw(SClientRecord& client) noexcept
{
    each_waiter([&](SWaiter& waiter) noexcept
    {
        if ((waiter.client == &client) && !waiter.snapshot && !waiter.complete &&
            ((waiter.result.action == EAction::acquire) || (waiter.result.action == EAction::ensure)))
        {
            SRole& target = *m_roles[module_ids::ops::decode_id(waiter.target->slot).raw_value()];
            finish(waiter, target, EStatus::closing);
        }
    });
}

bool CModuleService::reserved_unsubscribe(const threading::CErasedPodMsg& message, const SClientRecord& client) const noexcept
{
    modules::UnsubscribeModuleState withdrawal;
    if ((message.query_async_slot() < 0) || !message.copy_payload_to(withdrawal))
    {
        return false;
    }
    for (const SSubscription& subscription : m_subscriptions)
    {
        if ((subscription.client == &client) && (subscription.token == withdrawal.subscription) &&
            (subscription.withdrawal < 0)) return true;
    }
    return false;
}

bool CModuleService::observe(const threading::CErasedPodMsg& message, SClientRecord& client, const bool closing) noexcept
{
    modules::ReadModuleState read;
    modules::UnsubscribeModuleState withdrawal;
    const bool subscribe = message.is_payload_a<modules::SubscribeModuleState>();
    const bool unsubscribe = message.copy_payload_to(withdrawal);
    if (!subscribe && !unsubscribe && !message.copy_payload_to(read))
    {
        return false;
    }
    const std::int32_t slot = message.query_async_slot();
    SSubscription* existing = nullptr;
    SSubscription* vacant = nullptr;
    for (SSubscription& subscription : m_subscriptions)
    {
        if (subscription.client == &client) existing = &subscription;
        if (!subscription.client && !vacant) vacant = &subscription;
    }
    modules::ModuleStateResult result;
    result.revision = m_revision;
    result.subscription = unsubscribe ? withdrawal.subscription : read.subscription;
    result.status = EStatus::success;
    SWaiter* record = nullptr;
    if (slot < 0) result.status = EStatus::invalid_request;
    else if (unsubscribe)
    {
        if (!existing || (existing->token != withdrawal.subscription)) result.status = EStatus::stale;
        else if (existing->withdrawal >= 0) result.status = EStatus::busy;
        else
        {
            existing->withdrawal = slot;
            return true;
        }
    }
    else if (closing) result.status = EStatus::closing;
    else if (subscribe && (existing || !vacant)) result.status = EStatus::busy;
    else if (read.subscription && (!existing || (read.subscription != existing->token) || (existing->withdrawal >= 0)))
    {
        result.status = EStatus::stale;
    }
    else if (!read.subscription && read.consumed_notice) result.status = EStatus::invalid_request;
    else
    {
        for (SWaiter& waiter : m_waiters)
        {
            if (waiter.snapshot && (waiter.client == &client))
            {
                record = nullptr;
                break;
            }
            if (!waiter.client && !record) record = &waiter;
        }
        if (!record) result.status = EStatus::busy;
    }
    if (result.status != EStatus::success)
    {
        if (!client.reply(threading::make_pod_message(slot, result))) m_failed = true;
        return true;
    }
    if (subscribe)
    {
        existing = vacant;
        existing->token = token();
        existing->client = &client;
        result.subscription = existing->token;
    }
    if (result.subscription)
    {
        if (read.consumed_notice == existing->outstanding) existing->outstanding = 0u;
        existing->captured = m_revision;
        existing->publishing = true;
    }
    record->client = &client;
    record->slot = slot;
    record->snapshot = record->complete = true;
    const auto& registry = system_registry_view();
    for (std::uint32_t i = 0u; i < registry.module_count; ++i)
    {
        const auto& registered = registry.modules[i];
        if (registered.id == module_ids::executable)
        {
            continue;
        }
        modules::ModuleStateRow& row = record->rows[result.rows++];
        row.module = registered.id;
        row.revision = m_revision;
        if (SRole* const current = role(static_cast<std::uint32_t>(registered.index.raw_value())))
        {
            row.instance = current->instance;
            row.identity = current->installed ? &current->installed->identity : nullptr;
            row.phase = current->phase;
            row.failure = current->failure;
        }
    }
    record->state = result;
    if (!client.reserve_replies(result.rows)) m_failed = true;
    return true;
}

bool CModuleService::permits_seal(const SClientRecord& client) const noexcept
{
    if (output_ready(client)) return false;
    const auto consumer = module_ids::ops::decode_id(client.module).raw_value();
    for (std::uint32_t i = 0u; i < module_ids::k_count; ++i)
    {
        const SEdge& edge = m_edges[consumer][i];
        if (edge.committed && (edge.consumer.value == client.instance.value) &&
            (edge.failure != EStatus::success) && !client.dependencies[i].acknowledged) return false;
    }
    return true;
}

bool CModuleService::output_ready(const SClientRecord& client) const noexcept
{
    if (client.terminal()) return false;
    for (const SSubscription& sub : m_subscriptions)
    {
        if ((sub.client == &client) && ((sub.withdrawal >= 0) ||
            (!sub.publishing && !sub.outstanding && (sub.captured < m_revision)))) return true;
    }
    for (const SWaiter& waiter : m_waiters)
    {
        if ((waiter.client == &client) && waiter.complete)
        {
            return true;
        }
    }
    for (const SEdge& dependency : m_edges[module_ids::ops::decode_id(client.module).raw_value()])
    {
        if ((dependency.primary.client == &client) && dependency.primary.complete)
        {
            return true;
        }
    }
    return false;
}

// Terminal execution can race the initial output-ready check. Leave the producer
// record and its credit intact until either physical publication or actual departure.
static bool issue_module_result(SClientRecord& client, const threading::CErasedPodMsg& message) noexcept
{
    if (!client.post(message)) return false;
    client.cancel_reservation(1u);
    return true;
}

void CModuleService::retry_output(SClientRecord& client) noexcept
{
    if (client.terminal()) return;
    bool attempted = false;
    each_waiter([&](SWaiter& waiter) noexcept
    {
        if (attempted || (waiter.client != &client) || !waiter.complete)
        {
            return;
        }
        attempted = true;
        if (waiter.snapshot)
        {
            if (waiter.cursor < waiter.state.rows)
            {
                if (issue_module_result(client, threading::make_pod_message(waiter.slot, waiter.rows[waiter.cursor]))) ++waiter.cursor;
                return;
            }
            if (!issue_module_result(client, threading::make_pod_message(waiter.slot, waiter.state)))
            {
                return;
            }
            for (SSubscription& sub : m_subscriptions)
            {
                if (sub.token && (sub.token == waiter.state.subscription)) sub.publishing = false;
            }
            waiter = {};
            return;
        }
        if (!issue_module_result(client, threading::make_pod_message(waiter.slot, waiter.result)))
        {
            return;
        }
        if (waiter.result.dependency)
        {
            auto& delivery = client.dependencies[module_ids::ops::decode_id(waiter.result.module).raw_value()];
            --delivery.unissued;
            delivery.issued = client.pending_replies->issued();
        }
        waiter = {};
    });
    if (attempted) return;
    for (SSubscription& sub : m_subscriptions)
    {
        if (sub.client != &client) continue;
        if (sub.withdrawal >= 0)
        {
            const modules::ModuleStateResult result{ sub.token, m_revision, 0u, EStatus::success };
            if (issue_module_result(client, threading::make_pod_message(sub.withdrawal, result))) sub = {};
        }
        else if (!sub.publishing && !sub.outstanding && (sub.captured < m_revision))
        {
            if (client.post(threading::make_pod_message(-1, modules::ModuleStateChanged{ sub.token, m_revision }))) sub.outstanding = m_revision;
        }
        return;
    }
}

void CModuleService::depart(SClientRecord& client) noexcept
{
    if (!client.execution_quiescent()) return;
    // A self-management transition outlives its requester.
    withdraw(client);
    each_waiter([&](SWaiter& waiter) noexcept
    {
        if (waiter.client == &client)
        {
            client.cancel_reservation(waiter.snapshot ? (1u + waiter.state.rows - waiter.cursor) : 1u);
            MV_LOG(info, "Host: undeliverable module result endpoint {} correlation {}", client.identity.value, waiter.slot);
            waiter = {};
        }
    });
    for (SSubscription& sub : m_subscriptions)
    {
        if (sub.client != &client) continue;
        if (sub.withdrawal >= 0) client.cancel_reservation(1u);
        sub = {};
    }
    for (auto& delivery : client.dependencies) delivery = {};
}

void CModuleService::consumer_retired(const modules::SModuleInstance instance) noexcept
{
    for (auto& row : m_edges) for (SEdge& dependency : row)
    {
        if (dependency.consumer.value == instance.value) dependency = {};
    }
}

void CModuleService::unavailable(const modules::SModuleInstance provider, const EStatus status) noexcept
{
    for (auto& current : m_roles)
    {
        if (current && (current->instance.value == provider.value) && (current->failure == EStatus::success))
        {
            if (current->phase == EPhase::activating)
            {
                failed_activation(*current);
                continue;
            }
            current->failure = status;
            if (m_revision == UINT64_MAX) m_failed = true;
            else ++m_revision;
        }
    }
    for (auto& row : m_edges) for (SEdge& dependency : row)
    {
        if (dependency.committed && (dependency.provider.value == provider.value)) dependency.failure = status;
    }
}

void CModuleService::progress_failures(SClientRecord& client) noexcept
{
    if (client.terminal() || !client.channel)
    {
        return;
    }
    const auto consumer = module_ids::ops::decode_id(client.module).raw_value();
    for (std::uint32_t i = 0u; i < module_ids::k_count; ++i)
    {
        const SEdge& edge = m_edges[consumer][i];
        auto& delivery = client.dependencies[i];
        if (!edge.committed || (edge.consumer.value != client.instance.value) || (edge.failure == EStatus::success) ||
            delivery.unissued || delivery.sent)
        {
            continue;
        }
        SLifecycleMessage notice;
        notice.operation = ELifecycle::dependency_unavailable;
        notice.notification.dependency = edge.token;
        notice.notification.provider = edge.provider;
        notice.notification.module_status = edge.failure;
        notice.frontier.host_output = delivery.issued;
        if (client.channel->host_control(notice))
        {
            delivery.token = edge.token;
            delivery.sent = true;
        }
    }
}

void CModuleService::acknowledge_failure(SClientRecord& client, const std::uint64_t edge) noexcept
{
    for (auto& delivery : client.dependencies)
    {
        if (delivery.sent && (delivery.token == edge))
        {
            delivery.acknowledged = true;
            return;
        }
    }
    client.endpoint->fail(threading::EEndpointFailure::lifecycle_failure);
}

void CModuleService::worker_lost() noexcept
{
    if (!m_worker_role) return;
    retained(*m_worker_role);
    m_worker_role = nullptr;
}

bool CModuleService::release_records() noexcept
{
    bool clean = true;
    for (auto& role : m_roles)
    {
        if (role && role->binding.is_bound())
        {
            role->binding.retain_until_process_exit();
            clean = false;
        }
        role.reset();
    }
    return clean;
}

}   //  namespace host
