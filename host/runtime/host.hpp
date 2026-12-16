
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    host.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    15 May 26
//
//  Requirements:
//  - Requires C++17 or later.
//  - No exceptions.
//
//  The main host runtime and process-facing entry point.

#pragma once

#ifndef HOST_HPP_INCLUDED
#define HOST_HPP_INCLUDED

#include "framework/system/system_ids.hpp"
#include "framework/filesystem/filesystem_messages.hpp"
#include "framework/module/module_messages.hpp"
#include <cstddef>      //  std::size_t
#include <cstdint>      //  std::int32_t, std::uint8_t

#include "assets/asset_service.hpp"
#include "runtime/workers/batch_pool.hpp"
#include "module/module_service.hpp"
#include "runtime/execution/module_endpoints.hpp"
#include "runtime/host_maintenance.hpp"
#include "runtime/execution/direct_connections.hpp"
#include "runtime/host_cadence.hpp"
#include "platform/threading/owner_wait.hpp"
#include "runtime/workers/worker_policy.hpp"
#include "containers/TInstance.hpp"
#include "containers/TUnorderedCollection.hpp"
#include "debug/service.hpp"
#include "host/module/bound_module.hpp"
#include "platform/system/performance_counter.hpp"
#include "host/threading/CThreadPackage.hpp"

namespace host
{

class CHost final
{
public:
    explicit CHost(memory::CMemoryAllocator& allocator) noexcept;
    CHost(const CHost&) = delete;
    CHost& operator=(const CHost&) = delete;
    CHost(CHost&&) = delete;
    CHost& operator=(CHost&&) = delete;
    ~CHost() noexcept;

    [[nodiscard]] int execute(const char* const log_tag, const char* const inventory_locator,
        const char* const log_directory, const std::uint32_t worker_count,
        const std::uint32_t batch_runner_count) noexcept;
    [[nodiscard]] bool retains_state() const noexcept { return m_retain_runtime; }

private:
    friend class CHostMaintenance;
    enum class EPhase : std::uint8_t
    {
        starting = 0,
        running,
        shutting_down,
        complete
    };

    //  Scheduling estimate for the default composition, not a service capacity.
    static constexpr std::uint32_t k_expected_service_threads = 2u;

    void initialise_debug_service(const char* const log_tag, const char* const log_directory) noexcept;
    [[nodiscard]] bool initialise_runtime(const char* const inventory_locator) noexcept;
    [[nodiscard]] bool start_threads() noexcept;
    [[nodiscard]] bool workers_failed() noexcept;
    [[nodiscard]] bool drain_worker(threading::CThreadPackage& package) noexcept;
    [[nodiscard]] std::uint64_t allocate_identity() noexcept;
    void create_child(SClientRecord& requester, const modules::SChildExecution& request, const std::int32_t correlation) noexcept;
    void progress_threads(SModuleEndpoints& module) noexcept;
    void close_work(SClientRecord& client, const modules::EPreparationScope scope, const modules::EExecutionStop reason) noexcept;
    void prepare_execution(SClientRecord& client, const std::uint64_t aggregate, const modules::EExecutionStop reason) noexcept;
    void prepare_child(SClientRecord& requester, const SLifecycleMessage& message) noexcept;
    void progress_preparation(SClientRecord& client) noexcept;
    [[nodiscard]] bool prepare_module(SModuleEndpoints& module, const modules::EExecutionStop reason) noexcept;
    void stop_module(SModuleEndpoints& module, const modules::EExecutionStop reason) noexcept;
    [[nodiscard]] bool retire_endpoint(SClientRecord& client) noexcept;
    [[nodiscard]] SClientRecord* first_client() noexcept;
    [[nodiscard]] SClientRecord* next_client(const SClientRecord& previous) noexcept;
    [[nodiscard]] SClientRecord* designated_client(const module_ids::id_type module) noexcept;
    [[nodiscard]] SClientRecord* endpoint_client(const system_ids::id_type address) noexcept;
    [[nodiscard]] SModuleEndpoints* module_endpoints(const module_ids::id_type module) noexcept;
    void start_pending_module(CModuleService::SRole& role) noexcept;
    void pump_clients() noexcept;
    void drain_client(SClientRecord& client) noexcept;
    void drain_module_inputs() noexcept;
    [[nodiscard]] bool drain_module_controls(std::uint32_t& count) noexcept;
    void receive_module_control(SClientRecord& client, const SLifecycleMessage& message) noexcept;
    void progress_module_frontiers(SClientRecord& client) noexcept;
    void refresh_module_inputs() noexcept;
    void schedule_module_work() noexcept;
    [[nodiscard]] bool module_pod_runnable(const SClientRecord& client) const noexcept;
    [[nodiscard]] bool module_owner_runnable(const SClientRecord& client) const noexcept;
    void progress_module_output(SClientRecord& client) noexcept;
    [[nodiscard]] SClientRecord* client_for(const threading::CThreadPackage& package) noexcept;
    [[nodiscard]] SClientRecord* module_client(const module_ids::id_type module) noexcept;
    [[nodiscard]] bool stop_module_thread(CModuleService::SRole& role) noexcept;
    void receive_request(threading::CErasedOwnerMsg& message, SClientRecord& executive) noexcept;
    void receive_message(const threading::CErasedPodMsg& message, SClientRecord& client) noexcept;
    [[nodiscard]] bool receive_endpoint_message(const threading::CErasedPodMsg& message, SClientRecord& client) noexcept;
    void request_refresh(threading::CErasedOwnerMsg& message, SClientRecord& executive) noexcept;
    void dispatch_refresh() noexcept;
    void complete_inventory(const threading::CErasedPodMsg& message) noexcept;
    void complete_scan(threading::CErasedOwnerMsg& message) noexcept;
    void reply_refresh(SClientRecord& client, const std::int32_t slot, const filesystem::EFilesystemStatus status) noexcept;
    [[nodiscard]] bool refresh_output_ready(const SClientRecord& client) const noexcept;
    void retry_refresh_output() noexcept;
    [[nodiscard]] bool filesystem_idle() const noexcept { return !m_inventory_in_flight && !m_initial_scan && (m_refresh_count == 0u); }
    void advance_lifecycle() noexcept;
    void executive_failure(const modules::EModuleStatus status) noexcept;
    void run() noexcept;
    void run_turn() noexcept;
    void wait_for_work() noexcept;
    void fail_wait(const platform::threading::EWaitError code,
        const platform::threading::SOwnerWaitDiagnostic diagnostic) noexcept;
    void begin_emergency_shutdown() noexcept;
    void apply_host_stop() noexcept;
    void check_shutdown_deadline() noexcept;
    [[nodiscard]] bool shutdown() noexcept;
    [[nodiscard]] bool shutdown_threads() noexcept;
    [[nodiscard]] bool shutdown_debug_service() noexcept;

    [[nodiscard]] threading::CThreadPackage* module_thread_package(const module_ids::id_type module) noexcept;
    [[nodiscard]] threading::CThreadPackage* worker_package(const std::uint32_t index) noexcept;

    //  All producer ownership is declared later and is retired first.
    platform::threading::COwnerWait m_owner_wait;
    platform::threading::WaitError m_wait_setup_error;
    CHostCadence m_cadence;
    bool m_wait_failed{ false }, m_turn_pending{ false }, m_native_stop_requested{ false };
    std::uint64_t m_wait_count{ 0u }, m_turn_count{ 0u };
    std::uint64_t m_native_timeouts{}, m_native_wakes{}, m_source_failures{};
    TInstance<debug_system::CDebugServiceState> m_debug_service_owner;
    debug_system::CDebugServiceState* m_debug_service{ nullptr };
    bool m_debug_service_installed{ false };
    bool m_debug_service_started{ false };

    TUnorderedCollection<threading::CThreadPackage> m_thread_packages;
    CAssetService m_asset_service;
    CBatchPool m_batch_pool;
    filesystem_image::CImage m_filesystem;
    CModuleInventory m_inventory;
    CSimpleString m_inventory_locator;
    bool m_inventory_in_flight{};
    struct SRefresh
    {
        CErasedOwner owner;
        SClientRecord* client{ nullptr };
        std::int32_t slot{ -1 };
        filesystem::EFilesystemStatus result{ filesystem::EFilesystemStatus::success };
        bool ready{ false };
    };
    static constexpr std::size_t k_refresh_capacity = 16u;
    SRefresh m_refresh_queue[k_refresh_capacity];
    filesystem_image::SRootScan m_root_scan;
    std::size_t m_refresh_head{ 0u };
    std::size_t m_refresh_count{ 0u };
    std::uint64_t m_scan_serial{ 0u };
    bool m_initial_scan{ false };
    bool m_scan_in_flight{ false };
    bool m_filesystem_failed{ false };
    bool m_runtime_failed{ false };
    bool m_batch_contract_failed{ false };
    platform::system::CPerfCountConversion m_perf_count_conversion;

    CModuleService m_module_service;
    EPhase m_phase{ EPhase::starting };
    TInstance<SModuleEndpoints> m_modules[module_ids::k_count];
    CServiceRouter m_service_router;
    CHostMaintenance m_maintenance;
    CDirectConnections m_direct_connections;
    static constexpr std::uint32_t k_module_input_slots = module_ids::k_count * thread_ids::k_count;
    SClientRecord* m_input_clients[k_module_input_slots]{};
    std::uint64_t m_input_identities[k_module_input_slots]{};
    SPressureLane m_input_lanes[k_module_input_slots];
    CPressureSelection m_input_selection{ m_input_lanes, k_module_input_slots };
    std::uint32_t m_owner_input_cursor{ 0u };
    std::uint64_t m_next_identity{ 1u };
    bool m_retain_runtime{ false };
    bool m_emergency_shutdown{ false };
    bool m_host_stop_applied{ false };
    bool m_work_admission_closed{ false };
    bool m_workers_unavailable{ false };
    bool m_worker_failure_drained{ false };
    threading::CWaitDeadline m_shutdown_deadline;
    bool m_shutdown_timed{ false };
    bool m_shutdown_reported{ false };
    threading::CWaitDeadline m_fatal_deadline;
    bool m_fatal_timed{ false };
    [[noreturn]] void terminate_runtime() noexcept;
    std::int32_t m_worker_slots[k_max_worker_count]{ -1, -1 };
    std::uint32_t m_worker_count{ 0u };
    std::uint32_t m_batch_runner_count{ 0u };
};

int host(const char* const log_tag, const char* const inventory_locator,
    const char* const log_directory, const std::uint32_t worker_count,
    const std::uint32_t batch_runner_count) noexcept;

}   //  namespace host

#endif  //  HOST_HPP_INCLUDED
