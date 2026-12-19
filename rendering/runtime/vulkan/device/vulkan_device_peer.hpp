
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_device_peer.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    08 Dec 26
//
//  One device control/result and one protected preparation grant on the sibling link.

#pragma once

#include "runtime/vulkan/device/vulkan_window.hpp"
#include "runtime/vulkan/pipeline/vulkan_pipeline_peer.hpp"
#include "runtime/vulkan/session/vulkan_session.hpp"
#include "runtime/vulkan/compute/vulkan_compute_peer.hpp"

namespace rendering::vulkan
{

class COwnerPeer;
class CPrepPeer;

// Discovery backing is immutable until the matching control result or link retirement.
struct SDeviceControl
{
    SDeviceRequest request;
    SSelectionView selection;
    bool fixture{}, session_fixture{};
};
static_assert(std::is_trivially_copyable_v<SDeviceControl>);

class CDeviceOwner final
{
public:
    CDeviceOwner(COwnerPeer& owner, const modules::CCommunication communication = {}) noexcept
        : m_owner{ owner }, m_pipelines{ *this }, m_session{ *this }, m_compute{ *this }, m_communication{ communication } {}
    CPipelineConsumer& pipelines() noexcept { return m_pipelines; }
    CSessionOwner& session() noexcept { return m_session; }
    CComputeOwner& compute() noexcept { return m_compute; }
    bool reserve_workload(const EPipelineKind kind) noexcept;
    void release_workload(const EPipelineKind kind) noexcept;
    std::uint64_t next_wake() const noexcept;
    bool receive(const threading::CErasedPodMsg& message, const bool peer_closed) noexcept;
    bool service(const modules::CCommunication& communication, const connections::SToken token, CPlatformDependency& dependency) noexcept;
    bool progress(bool& continuation) noexcept;
    bool host(const threading::CErasedPodMsg& message, bool& handled) noexcept;
    void close(const bool admission_closed) noexcept;
    void lost() noexcept;
    bool retired() noexcept;
    bool pending() const noexcept;
    bool retains_instance() const noexcept;
    bool reading() const noexcept { return m_selection.reading() || m_pipelines.reading(); }
    bool drain_instance() noexcept;

private:
    friend class CPipelineConsumer;
    friend class CSessionOwner;
    friend class CComputeOwner;
    friend struct SDevicePeerTestAccess;
    friend struct SXcbWindowTestAccess;

    enum class EPhase { idle, window, select, preflight, preflight_query, drain, recheck, rechecking, create, created, result };
    void finish(const EDeviceOutcome outcome) noexcept;
    void describe() noexcept;
    bool begin(const EControl control, const SDeviceRequest& request) noexcept;
    bool device_draining() const noexcept;
    bool pending_presentation() const noexcept;
    void cancel() noexcept;
    bool retire_device() noexcept;
    bool grant(const std::int32_t slot, const SDeviceMessage& request) noexcept;
    bool copy_surface_facts() noexcept;
    bool begin_recheck() noexcept;
    bool recheck(bool& complete) noexcept;
    COwnerPeer& m_owner;
    CPipelineConsumer m_pipelines;
    CSessionOwner m_session;
    CComputeOwner m_compute;
    const modules::CCommunication m_communication;
    CPlatformDependency* m_dependency{};
    CWindowSession m_window;
    CDevice m_device;
    SDeviceAccess m_publication;
    std::atomic<bool> m_children{};
    SAuditFacts m_presentation_facts;
    SAuditDevice m_presentation_device;
    CDeviceSelection m_selection;
    SSelectionView m_view;
    CSurfaceQuery m_recheck;
    SAuditFacts m_surface_facts;
    SAuditDevice m_surface_device;
    platform::windows::SWindowSnapshot m_surface_snapshot;
    SDevicePlan m_plan;
    SDeviceRequest m_request;
    SDeviceResult m_result;
    EPhase m_phase{};
    EControl m_operation{};
    std::uint64_t m_generation{}, m_next_generation{}, m_next_grant{}, m_grant{}, m_previous{};
    EPipelineKind m_workload_kind{};
    bool m_workload_reserved{}, m_fixture{}, m_session_fixture{};
    std::int32_t m_control_slot{ -1 }, m_last_control_slot{ -1 }, m_late_cancel_slot{ -1 },
        m_grant_slot{ -1 }, m_last_grant_slot{ -1 };
    SDeviceMessage m_grant_reply;
    SDeviceMessage m_busy_reply;
    std::int32_t m_busy_slot{ -1 }, m_late_busy_cancel_slot{ -1 };
    bool m_result_exposed{}, m_grant_output{}, m_grant_exposed{}, m_grant_closing{}, m_cancelled{}, m_committed{},
        m_closed{}, m_lost{}, m_instance_drain{}, m_provisional_window{}, m_cancel_seen{}, m_device_lost{}, m_busy_cancel_seen{},
        m_lost_surface_cleanup{};
};

class CDevicePrep final
{
public:
    explicit CDevicePrep(CPrepPeer& prep) noexcept : m_prep{ prep } {}
    EDeviceOutcome control(const EControl operation, const SDeviceRequest& request) noexcept;
    bool cancel() noexcept;
    bool take_result(SDeviceResult& result) noexcept;
    EDeviceOutcome request_access(const std::uint64_t instance, const std::uint64_t generation) noexcept;
    using FQuery = bool (*)(void* const, const SDeviceAccess&) noexcept;
    bool query(const FQuery call, void* const user) noexcept;
    void return_access() noexcept;
    bool receive(const threading::CErasedPodMsg& message) noexcept;
    bool service(const modules::CCommunication& communication, const connections::SToken token) noexcept;
    bool progress(bool& continuation) noexcept;
    void close() noexcept;
    void lost() noexcept;
    bool retired() noexcept;
    bool pending() const noexcept;
    bool reading() const noexcept { return m_in_call || m_view; }
private:
    friend class CPipelinePrep;
    friend class CComputePrep;
    friend class CPrepQualification; // Explicit native qualification inspects its own local access phase.
    friend struct SDevicePeerTestAccess;
    enum class EControlPhase { idle, instance_access, acquiring, discover, discovering, send, waiting, result, local_result };

    enum class EAccessPhase { idle, send, waiting, held, returning };
    void finish(const EDeviceOutcome outcome) noexcept;
    static bool discover(void* const self, const SAccess& access) noexcept;
    void discover_step() noexcept;
    void release_snapshot() noexcept;
    CPrepPeer& m_prep;
    CAuditQuery m_discovery;
    TPodVector<VkPhysicalDevice> m_physical;
    SSelectionView m_selection;
    SDeviceResult::SIdentity m_selected;
    SDeviceControl m_setup;
    bool m_snapshot{};
    SDeviceResult m_result;
    SDeviceMessage m_control;
    const SDeviceAccess* m_view{};
    EControlPhase m_control_phase{};
    EAccessPhase m_access_phase{};
    std::int64_t m_next_slot{};
    std::int32_t m_control_slot{ -1 }, m_access_slot{ -1 }, m_returned_slot{ -1 };
    std::uint64_t m_instance{}, m_generation{}, m_grant{}, m_returned_instance{}, m_returned_generation{}, m_returned_grant{};
    bool m_cancelled{}, m_cancel_sent{}, m_result_consumed{}, m_in_call{}, m_returning{}, m_closing{},
        m_late_closing{}, m_closed{}, m_lost{}, m_child_hold{};
};

}   //  namespace rendering::vulkan
