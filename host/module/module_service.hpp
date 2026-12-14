
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    module_service.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    20 Sep 26
//
//  Serial module lifecycle requests over stable Host-owned binding records.

#pragma once

#include "framework/module/module_requests.hpp"
#include "host/module/module_inventory.hpp"
#include "host/module/bound_module.hpp"
#include "host/runtime/execution/client_record.hpp"

namespace host
{

// A worker borrows only this job and its exact binding until completion.
// Activation, observation and client output are owned separately by the Host.
struct SModuleWork
{
    modules::CBoundModule* binding{};
    const SInstalledModule* selection{};
    memory::CMemoryContext* memory_context{};
    const system_id_registry::SSystemRegistryView* registry{};
    debug_system::CDebugServiceState* debug_service{};
    CSimpleString physical_file;
    modules::SExecutionV1 execution;
    modules::SServiceProviderV1 service_provider;
    bool unloading{};
};

class CModuleService
{
public:
    using EPhase = modules::EModulePhase;
    using EStatus = modules::EModuleStatus;
    using EAction = modules::EModuleAction;
    explicit CModuleService(memory::CMemoryAllocator& allocator) noexcept : m_allocator{ allocator } {}

    struct SRole
    {
        SRole(memory::CMemoryAllocator& allocator, const module_ids::id_type slot) noexcept;
        const module_ids::id_type slot;
        memory::CMemoryContext memory;
        modules::CBoundModule binding;
        SModuleWork work;
        const SInstalledModule* installed{};
        const SInstalledModule* successor{};
        modules::SModuleInstance instance, successor_instance;
        EPhase phase{ EPhase::absent };
        EStatus failure{ EStatus::success };
        bool bootstrap{}, self_shutdown{}, after_activation{}, replacement_loading{};
    };

    void set_filesystem(filesystem_image::CImage& image) noexcept { m_filesystem = &image; }
    void set_inventory(const CModuleInventory& inventory) noexcept { m_inventory = &inventory; }
    [[nodiscard]] SRole* role(const std::uint32_t index) noexcept { return m_roles[index] ? &*m_roles[index] : nullptr; }
    [[nodiscard]] bool bootstrap() noexcept;
    [[nodiscard]] bool request(const modules::SModuleTransition& request, const std::int32_t slot,
        SClientRecord& client, const bool closing, const bool provider_in_use) noexcept;
    void dispatch(SRole& role, threading::CThreadPackage& worker, debug_system::CDebugServiceState* const debug) noexcept;
    void complete(const threading::CErasedPodMsg& message) noexcept;
    [[nodiscard]] bool cancel_unused_start(SRole& role, const bool global_closure, const bool exposed) noexcept;
    void activated(SRole& role) noexcept;
    void failed_activation(SRole& role) noexcept;
    void retained(SRole& role) noexcept;
    void phase(SRole& role, const EPhase phase) noexcept;
    void withdraw(SClientRecord& client) noexcept;
    void depart(SClientRecord& client) noexcept;
    void consumer_retired(const modules::SModuleInstance instance) noexcept;
    void unavailable(const modules::SModuleInstance provider, const EStatus status) noexcept;
    void progress_failures(SClientRecord& client) noexcept;
    void acknowledge_failure(SClientRecord& client, const std::uint64_t edge) noexcept;
    [[nodiscard]] bool protected_provider(const modules::SModuleInstance provider) const noexcept;
    [[nodiscard]] bool observe(const threading::CErasedPodMsg& message, SClientRecord& client, const bool closing) noexcept;
    [[nodiscard]] bool reserved_unsubscribe(const threading::CErasedPodMsg& message, const SClientRecord& client) const noexcept;
    [[nodiscard]] bool permits_seal(const SClientRecord& client) const noexcept;
    [[nodiscard]] bool output_ready(const SClientRecord& client) const noexcept;
    void retry_output(SClientRecord& client) noexcept;
    [[nodiscard]] bool is_in_flight() const noexcept { return m_worker_role != nullptr; }
    void worker_lost() noexcept;
    [[nodiscard]] bool release_records() noexcept;
    [[nodiscard]] bool failed() const noexcept { return m_failed; }
    [[nodiscard]] std::uint64_t revision() const noexcept { return m_revision; }

private:
    struct SWaiter
    {
        SClientRecord* client{};
        const SInstalledModule* target{};
        modules::ModuleResult result;
        std::int32_t slot{ -1 };
        bool complete{}, snapshot{};
        modules::ModuleStateRow rows[module_ids::k_count - 1u];
        modules::ModuleStateResult state;
        std::uint32_t cursor{};
    };

    struct SEdge
    {
        SWaiter primary;
        modules::SModuleInstance consumer, provider;
        std::uint64_t token{};
        std::uint32_t waiting{};
        EStatus failure{ EStatus::success };
        bool committed{};
    };
    [[nodiscard]] std::uint64_t token() noexcept;
    [[nodiscard]] SRole* reserve_role(const SInstalledModule& entry) noexcept;
    [[nodiscard]] const SInstalledModule* resolve(const modules::SModuleSelector& selector, EStatus& status) const noexcept;
    [[nodiscard]] bool reaches(const modules::SModuleInstance start, const modules::SModuleInstance target,
        const std::uint32_t visited) const noexcept;
    void finish(SRole& role, const EStatus status) noexcept;
    void finish(SWaiter& waiter, SRole& role, const EStatus status) noexcept;
    [[nodiscard]] SEdge& edge(const SWaiter& waiter) noexcept;
    template<typename F> void each_waiter(F&& visit) noexcept
    {
        for (SWaiter& waiter : m_waiters) visit(waiter);
        for (auto& row : m_edges) for (SEdge& dependency : row) visit(dependency.primary);
    }
    memory::CMemoryAllocator& m_allocator;
    filesystem_image::CImage* m_filesystem{};
    const CModuleInventory* m_inventory{};
    TInstance<SRole> m_roles[module_ids::k_count];
    SEdge m_edges[module_ids::k_count][module_ids::k_count];
    SWaiter m_waiters[64];
    struct SSubscription
    {
        SClientRecord* client{};
        std::uint64_t token{}, captured{}, outstanding{};
        std::int32_t withdrawal{ -1 };
        bool publishing{};
    };
    SSubscription m_subscriptions[64];
    SRole* m_worker_role{};
    std::uint64_t m_last_token{}, m_revision{ 1u };
    std::int32_t m_job{};
    bool m_failed{};
};

}   //  namespace host
