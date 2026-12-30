
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    CEndpointResources.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    20 Nov 26
//
//  Host-owned endpoint storage retained independently of module execution.

#pragma once

#include "framework/module/host_execution_context.hpp"
#include "framework/threading/CBatchWork.hpp"
#include "framework/services/service_protocol.hpp"
#include "framework/threading/messages/CErasedMessageTransports.hpp"
#include "foundation/containers/TInstance.hpp"

namespace threading
{

//  Match the provisional ordinary module pipe capacity. Worker roles stay SPSC.
inline constexpr std::uint32_t k_worker_pod_capacity = 1024u;

enum class EEndpointFailure : std::uint32_t
{
    none, transport_poisoned, publication_overflow, accounting_failure, execution_failed, lifecycle_failure, wake_failed, direct_transport_poisoned
};

struct SModuleEndpointState
{
    modules::SModuleInstance instance;
    std::atomic<std::uint32_t> stopping{ 0u };
};

class CEndpointResources
{
public:
    CEndpointResources(const module_ids::id_type owner, const module_ids::id_type module,
        const thread_ids::id_type thread) noexcept
        : owner_module_id{ owner }, worker_module_id{ module }, thread_id{ thread }
        , host_to_worker_msgs{ module }, worker_to_host_msgs{ owner }, worker_to_host_owned_msgs{ owner, nullptr }
    {}

    [[nodiscard]] bool initialise() noexcept
    {
        return host_to_worker_msgs.initialise(k_worker_pod_capacity) && worker_to_host_msgs.initialise(k_worker_pod_capacity) &&
            worker_to_host_owned_msgs.initialise(0u);
    }
    void fail(const EEndpointFailure reason) noexcept
    {
        EEndpointFailure expected = EEndpointFailure::none;
        (void)failure.compare_exchange_strong(expected, reason, std::memory_order_acq_rel);
        (void)owner_wake.signal();
    }
    [[nodiscard]] SWorkerWake worker_wake(CWaitPredicate& predicate) noexcept
    {
        SWorkerWake wake{ predicate };
        wake.native = native_wait;
        wake.context = this;
        wake.report_fault = [](void* const context, const bool native_fault) noexcept
        {
            CEndpointResources& target = *static_cast<CEndpointResources*>(context);
            if (native_fault && target.native_fault_reported.exchange(true, std::memory_order_acq_rel))
            {
                return false;
            }
            target.fail(EEndpointFailure::wake_failed);
            return true;
        };
        return wake;
    }
    void wake_worker() noexcept
    {
        if (wait_target) (void)worker_wake(*wait_target).signal();
    }
    void signal_consumer() noexcept
    {
        work_pending.store(1u, std::memory_order_release);
        if (wait_target)
        {
            wake_worker();
        }
        else (void)owner_wake.signal();
    }
    void request_exit() noexcept
    {
        control_state.request_exit();
        signal_consumer();
    }
    [[nodiscard]] bool pin_notification(CNotification& notification) noexcept
    {
        if (notification_pins == UINT32_MAX) return false;
        if (!(wait_target ? notification.initialise(worker_wake(*wait_target)) : notification.initialise(work_pending, owner_wake)))
        {
            return false;
        }
        ++notification_pins;
        return true;
    }
    void unpin_notification() noexcept
    {
        MV_ASSERT(notification_pins != 0u);
        if (notification_pins != 0u) --notification_pins;
    }

    const module_ids::id_type owner_module_id;
    const module_ids::id_type worker_module_id;
    const thread_ids::id_type thread_id;
    modules::SModuleInstance instance;
    services::SClientToken identity;
    SModuleEndpointState* module_state{ nullptr };
    transports::CErasedPodMsgTransport host_to_worker_msgs;
    transports::CErasedPodMsgTransport worker_to_host_msgs;
    transports::CErasedOwnerMsgTransport worker_to_host_owned_msgs;
    CThreadControlState control_state;
    CBatchClient* batch_client{ nullptr };
    TInstance<CBatchClient> batch_owner;
    const modules::SHostExecutionContext* host_execution{ nullptr };
    platform::threading::SWakeEndpoint owner_wake;
    platform::threading::COwnerWait* native_wait{ nullptr };
    CWaitPredicate* wait_target{ nullptr };
    std::atomic<std::uint32_t> work_pending{ 0u };
    std::atomic<bool> native_fault_reported{ false };
    std::atomic<EEndpointFailure> failure{ EEndpointFailure::none };
    std::uint32_t notification_pins{ 0u }; //  Host owned; all publishers relinquish before the final unpin.

    //  Producer-owned publication boundaries, observed through the private lifecycle lane.
    std::uint64_t published_pods{ 0u }, published_owners{ 0u };
    bool sealing{ false }, sealed{ false };
};

}   //  namespace threading
