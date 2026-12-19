
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_window.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    08 Dec 26
//
//  Rendering's serviced creator borrow and surface; Platform retains native ownership.

#pragma once

#include "platform/platform_defines.hpp"
#include "runtime/vulkan/device/vulkan_device.hpp"
#include "runtime/platform_dependency.hpp"
#include "framework/services/service_borrow_client.hpp"

#if MV_PLATFORM_LINUX
struct xcb_connection_t;
#endif

namespace rendering::vulkan
{

struct SSessionResult;

class CWindowSession final
{
public:
    EDeviceOutcome begin() noexcept;
    void close(const bool admission_closed = false) noexcept;
    bool owns(const threading::CErasedPodMsg& message) const noexcept;
    bool host(const threading::CErasedPodMsg& message) noexcept;
    bool progress(const modules::CCommunication& communication, CPlatformDependency& dependency,
        bool& continuation) noexcept;
    bool pending() const noexcept { return m_active || native_pending(); }
    bool native_pending() const noexcept
    {
#if MV_PLATFORM_LINUX
        return m_surface || m_xcb.connection;
#else
        return m_surface != VK_NULL_HANDLE;
#endif
    }
#if MV_PLATFORM_LINUX
    bool verify_client(bool& continuation) noexcept;
    bool write_session_fixture(const SSessionResult& result) noexcept;
#endif
    bool refresh(bool& continuation) noexcept;
    bool open() const noexcept
    {
        return ready() && (m_read_deadline == UINT64_MAX) && m_snapshot.presentation_revision &&
            (m_snapshot.phase == platform::windows::EWindowPhase::open);
    }
    const char* operation() const noexcept { return m_operation; }
    bool closing() const noexcept { return m_stopping; }
    bool ready() const noexcept { return m_terminal && m_ready_complete && !m_stopping && m_view; }
    const platform::windows::SWindowSnapshot& snapshot() const noexcept { return m_snapshot; }
    EDeviceOutcome outcome() const noexcept { return m_outcome; }
    services::EServiceStatus service_status() const noexcept { return m_service_status; }
    EDeviceOutcome create_surface(const SAccess& access, const std::uint64_t instance) noexcept;
    //  Caller has already retired every surface-dependent device child.
    bool retire_surface() noexcept;
    VkSurfaceKHR surface() const noexcept { return m_surface; }
    std::uint64_t surface_generation() const noexcept { return m_surface_generation; }
    std::uint64_t instance_generation() const noexcept { return m_instance_generation; }
    modules::SModuleInstance provider() const noexcept { return m_provider; }
    platform::windows::SWindowToken window() const noexcept { return m_window; }
    VkResult native_result() const noexcept { return m_native; }
    SSurfaceBinding binding() const noexcept { return { m_provider.value, m_window.value, m_surface_generation, m_snapshot.presentation_revision }; }
    bool write_fixture(const std::int32_t slot, const SAuditFacts& facts, const SAuditDevice& device,
        const SSurfaceEvidence& evidence, const SDevicePlan& plan) const noexcept;
    bool current_binding(SSurfaceBinding& binding) noexcept;
    platform::windows::EWindowRead current_observation(platform::windows::SWindowSnapshot& snapshot,
        SSurfaceBinding& binding) noexcept;
    std::uint64_t next_wake() const noexcept;

private:
#if MV_PLATFORM_LINUX
    friend struct SXcbWindowTestAccess;

    enum class EXcbStep { geometry, attributes, atom, property, verified };

    struct SXcbClient
    {
        xcb_connection_t* connection{};
        std::uint32_t sequences[4]{};
        std::uint32_t client{}, screen{}, root{}, visual{}, identity[4]{};
        EXcbStep step{};
        std::uint64_t deadline{ UINT64_MAX };
    };

    SXcbClient m_xcb;
    bool m_session_fixture{};
    bool connected() noexcept;
    bool connect_client() noexcept;
    bool accept_reply(const void* const reply) noexcept;
    bool fail_client(const char* const operation, const unsigned protocol = 0u) noexcept;
    void disconnect_client() noexcept;
#endif
    enum class EPost { none, open, create, registration, ready, answer, release, cancel, quiesce, close_route };
    bool reserve(std::int32_t& slot) noexcept;
    bool read(bool& continuation) noexcept;
    bool transmit(const modules::CCommunication& communication, bool& continuation) noexcept;
    void fail(const EDeviceOutcome outcome) noexcept;
    template<typename Message>
    void prepare(const EPost kind, const std::int32_t slot, const Message& message) noexcept;
    static constexpr std::int32_t k_first_slot = 0x50000000, k_last_slot = 0x60000000;
    std::int32_t m_next_slot{ k_first_slot }, m_open_slot{ -1 }, m_create_slot{ -1 }, m_registration_slot{ -1 },
        m_ready_slot{ -1 }, m_answer_slot{ -1 }, m_close_slot{ -1 };
    services::CServiceBorrowClient m_client;
    services::SServiceRoute m_route;
    services::SServiceBorrow m_borrow;
    modules::SModuleInstance m_provider;
    platform::windows::SWindowToken m_window;
    const platform::windows::SWindowViewV1* m_view{};
    platform::windows::SWindowSnapshot m_snapshot;
    threading::SNotificationReader m_reader;
    threading::CErasedPodMsg m_pending;
    EPost m_post{};
    EDeviceOutcome m_outcome{ EDeviceOutcome::success };
    services::EServiceStatus m_service_status{ services::EServiceStatus::success };
    bool m_active{}, m_stopping{}, m_admission_closed{}, m_open_sent{}, m_open_complete{}, m_create_begun{},
        m_create_sent{}, m_acknowledged{}, m_terminal{}, m_registration_prepared{}, m_registration_sent{},
        m_registration_complete{}, m_ready_sent{}, m_ready_acknowledged{}, m_ready_complete{}, m_answer_sent{},
        m_answer_acknowledged{}, m_answer_complete{}, m_releasing{}, m_quiescent{}, m_close_sent{};
    std::uint64_t m_close_sequence{};
    std::uint64_t m_read_deadline{ UINT64_MAX };
    VkSurfaceKHR m_surface{};
    VkInstance m_instance{};
    PFN_vkDestroySurfaceKHR m_destroy_surface{};
    std::uint64_t m_instance_generation{}, m_surface_generation{}, m_next_surface_generation{};
    const char* m_operation{};
    VkResult m_native{ VK_SUCCESS };
};

}   //  namespace rendering::vulkan
