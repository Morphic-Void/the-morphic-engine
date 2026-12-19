
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_qualification.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    14 Dec 26
//
//  Explicit Vulkan module-test scenarios serviced on RenderPrep.

#pragma once

#include "runtime/vulkan/device/vulkan_device.hpp"

namespace rendering::vulkan
{

class CPrepPeer;

class CPrepQualification final
{
public:
    CPrepQualification(CPrepPeer& prep, const modules::CCommunication communication) noexcept
        : m_prep{ prep }, m_communication{ communication } {}
    bool handle_external(const connections::SToken token, const threading::CErasedPodMsg& pod, bool& handled) noexcept;
    bool active() const noexcept { return m_test != ETest::idle; }
    bool device_fixture() const noexcept { return active() && m_device_test_purposes && !m_pipeline_test; }
    bool session_fixture() const noexcept { return active() && m_session_test; }
    bool pending() const noexcept { return active() || m_reject_client.value; }
    bool external_pending(const connections::SToken token) const noexcept
    {
        return (active() && (token.value == m_test_client.value)) || (m_reject_client.value == token.value);
    }
    bool service_rejection() noexcept;
    bool advance(bool& continuation) noexcept;
    std::uint64_t next_wake() const noexcept;

    // Shutdown scenarios can outlive the test reply. Close always releases the holds.
    void observe_source() noexcept;
    void observe_selection(const std::int32_t slot, const SSelectionView& view, const SDeviceResult& result) const noexcept;
    bool holds_audit() const noexcept { return m_hold_audit; }
    bool holds_baseline() const noexcept { return m_hold_baseline; }
    bool delay_save(const threading::CErasedPodMsg& message) const noexcept;
    bool retain_save(const threading::CErasedPodMsg& message) noexcept;
    bool release_save() noexcept;

private:
    friend struct SBaselineTestAccess;
    void device_result(bool& continuation) noexcept;
    void device_access(bool& continuation) noexcept;
    void pipeline_result(bool& continuation) noexcept;
    void poll_session_stop() noexcept;
    void compute_result(bool& continuation) noexcept;
    void audit_shutdown(bool& continuation) noexcept;
    void audit_result(bool& continuation) noexcept;
    void baseline_result(bool& continuation) noexcept;
    CPrepPeer& m_prep;
    const modules::CCommunication m_communication;
    enum class ETest
    {
        idle, ensuring, acquiring, device_ensure, device_access, device_transition,
        device_reselect, device_reuse, device_return, device_retire, device_close, device_replace, device_replaced,
        pipeline_prepare, session_run, compute_start, compute_run, pipeline_return,
        auditing_current, auditing_refresh, auditing_none, auditing_shutdown,
        baseline_current, baseline_refresh, baseline_retry, using_access, retiring, replying
    };
    ETest m_test{};
    connections::SToken m_test_client;
    std::int32_t m_test_slot{ -1 };
    bool m_test_ok{};
    std::uint32_t m_device_test_purposes{}, m_device_test_initial{};
    std::uint64_t m_device_instance{}, m_device_test_generation{}, m_device_test_previous{};
    bool m_device_test_transition{}, m_device_test_closing{}, m_device_test_observer{}, m_device_test_unavailable{};
    SSurfaceBinding m_device_test_binding;
    bool m_device_test_reuse{}, m_device_test_reused{};
    SDeviceAccess m_device_test_original;
    std::uint64_t m_device_test_grant{};
    EDeviceSelection m_device_test_selection{};
    SDeviceRequest m_device_test_reselect;
    bool m_device_test_reselected{};
    std::uint8_t m_device_test_uuid[VK_UUID_SIZE]{};
    bool m_device_test_explicit_uuid{};
    bool m_pipeline_test{};
    bool m_session_test{};
    bool m_session_changes{}, m_session_stopped{};
    bool m_session_reopen{}, m_session_transition{}, m_transition_requested{}, m_resuming{};
    std::uint64_t m_session_deadline{}, m_session_poll{};
    bool m_compute_test{};
    std::uint64_t m_session_resource{};
    std::uint64_t m_compute_resource{};
    std::uint32_t m_compute_runs{};
    SConfig m_audit_test_config;
    std::uint64_t m_audit_test_request{};
    std::uint64_t m_audit_cancel_ready_ns{};
    unsigned m_audit_stop{};
    bool m_hold_audit{};
    bool m_audit_platform_ready{};
    bool m_baseline_reload{}, m_baseline_load_checked{};
    bool m_baseline_save_stop{}, m_hold_baseline{}, m_baseline_have_delayed{};
    threading::CErasedPodMsg m_baseline_delayed;
    connections::SToken m_reject_client;
    std::int32_t m_reject_slot{ -1 };
    bool m_close_client{};
};

}   //  namespace rendering::vulkan
