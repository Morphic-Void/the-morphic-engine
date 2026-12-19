
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_window.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    08 Dec 26
//
//  Services window handshake, ordinary close and late cleanup without blocking Host.

#include "runtime/vulkan/device/vulkan_window.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "platform/platform_defines.hpp"
#include "platform/threading/awake_clock.hpp"
#if MV_PLATFORM_WINDOWS
#include "platform/windows_include.hpp"
#include <vulkan/vulkan_win32.h>
#elif MV_PLATFORM_LINUX
#include <xcb/xcb.h>
#include <vulkan/vulkan_xcb.h>
#endif

namespace rendering::vulkan
{

using platform::windows::EWindowCommand;
using services::EServiceStatus;

static constexpr std::uint16_t command(const EWindowCommand value) noexcept
{
    return static_cast<std::uint16_t>(value);
}

template<typename Message>
void CWindowSession::prepare(const EPost kind, const std::int32_t slot, const Message& message) noexcept
{
    MV_ASSERT(m_post == EPost::none);
    m_post = kind;
    m_pending = threading::make_pod_message(slot, message);
}

bool CWindowSession::reserve(std::int32_t& slot) noexcept
{
    if (m_next_slot == k_last_slot)
    {
        fail(EDeviceOutcome::exhausted);
        return false;
    }
    slot = m_next_slot++;
    return true;
}

EDeviceOutcome CWindowSession::begin() noexcept
{
    if (m_admission_closed)
    {
        return EDeviceOutcome::cancelled;
    }
    if (pending()) return EDeviceOutcome::busy;
    //  Preserve the non-reused slot/surface counters across explicit replacement.
    m_active = true;
    m_stopping = m_open_sent = m_open_complete = m_create_begun = m_create_sent = m_acknowledged = m_terminal = false;
    m_registration_prepared = m_registration_sent = m_registration_complete = false;
    m_ready_sent = m_ready_acknowledged = m_ready_complete = false;
    m_answer_sent = m_answer_acknowledged = m_answer_complete = false;
    m_releasing = m_quiescent = m_close_sent = false;
    m_outcome = EDeviceOutcome::success;
    m_service_status = EServiceStatus::success;
    m_native = VK_SUCCESS;
    m_operation = nullptr;
    m_provider = {};
    m_snapshot = {};
    m_window = {};
    m_close_sequence = 0u;
    m_open_slot = m_create_slot = m_registration_slot = m_ready_slot = m_answer_slot = m_close_slot = -1;
    return EDeviceOutcome::success;
}

void CWindowSession::close(const bool admission_closed) noexcept
{
    m_admission_closed |= admission_closed;
    m_stopping = true;
    m_read_deadline = UINT64_MAX;
#if MV_PLATFORM_LINUX
    m_xcb.deadline = UINT64_MAX;
#endif
    //  No more descriptor/latch reads. Native dependent cleanup is separate.
    m_reader = {};
    m_view = nullptr;
    if (m_post == EPost::registration)
    {
        if (!m_client.abandon_unsubmitted_notification(m_borrow)) m_outcome = EDeviceOutcome::cleanup_failed;
        m_registration_prepared = false;
        m_post = EPost::none;
    }
    if ((m_post == EPost::ready) || ((m_post == EPost::answer) && m_admission_closed)) m_post = EPost::none;
}

void CWindowSession::fail(const EDeviceOutcome outcome) noexcept
{
    if (m_outcome == EDeviceOutcome::success) m_outcome = outcome;
    close();
}

bool CWindowSession::owns(const threading::CErasedPodMsg& message) const noexcept
{
    const std::int32_t slot = message.query_async_slot();
    if ((slot >= k_first_slot) && (slot < k_last_slot))
    {
        return true;
    }
    services::ServiceBorrowControl control;
    return m_active && message.copy_payload_to(control) && (control.route.value == m_route.value);
}

bool CWindowSession::host(const threading::CErasedPodMsg& message) noexcept
{
    if (!m_active) return false;
    const std::int32_t slot = message.query_async_slot();
    services::OpenServiceResult opened;
    services::ServiceReply reply;
    services::ServiceNotificationRegistered registration;
    services::ServiceBorrowControl control;
    if (message.copy_payload_to(opened))
    {
        if (!m_open_sent || m_open_complete || (slot != m_open_slot) || (opened.request.value != static_cast<std::uint64_t>(slot)))
        {
            return false;
        }
        m_open_complete = true;
        m_route = opened.route;
        m_service_status = opened.status;
        if ((opened.status != EServiceStatus::success) || !opened.route.value || (opened.provider.value != m_provider.value))
        {
            fail(EDeviceOutcome::unsupported);
        }
        return true;
    }
    if (message.copy_payload_to(registration))
    {
        if (!m_registration_sent || m_registration_complete || (slot != m_registration_slot) ||
            (registration.route.value != m_route.value) || (registration.borrow.value != m_borrow.value) ||
            !m_client.observe(registration))
        {
            return false;
        }
        m_registration_complete = true;
        if (registration.status != EServiceStatus::success)
        {
            if (m_service_status == EServiceStatus::success) m_service_status = registration.status;
            fail(EDeviceOutcome::query_failed);
        }
        else if (!m_stopping) m_reader = m_client.notification(m_borrow);
        return true;
    }
    if (message.copy_payload_to(control))
    {
        if ((control.route.value != m_route.value) || (control.request.value != static_cast<std::uint64_t>(m_create_slot)) ||
            (m_borrow.value && (control.borrow.value != m_borrow.value)) ||
            ((control.control == services::EServiceBorrowControl::retired) && !m_quiescent &&
                (control.quiescence != services::EServiceQuiescence::never_published)) || !m_client.observe(control))
        {
            return false;
        }
        m_borrow = control.borrow;
        m_releasing = true;
        if ((control.control == services::EServiceBorrowControl::retired) &&
            (control.quiescence == services::EServiceQuiescence::never_published))
        {
            m_quiescent = true;
        }
        close();
        return true;
    }
    if (!message.copy_payload_to(reply) || (reply.route.value != m_route.value) ||
        (reply.request.value != static_cast<std::uint64_t>(slot)))
    {
        return false;
    }
    if (slot == m_create_slot)
    {
        if (!m_create_sent || !m_client.observe(reply))
        {
            return false;
        }
        if (reply.notice == services::EServiceNotice::acknowledged) m_acknowledged = true;
        else if (reply.notice == services::EServiceNotice::prepared)
        {
            m_borrow = m_client.borrow(m_route, { static_cast<std::uint64_t>(m_create_slot) });
            if (!m_stopping)
            {
                const services::SServiceView descriptor = m_client.view(m_borrow);
                if (!descriptor.descriptor || (descriptor.size != sizeof(platform::windows::SWindowViewV1)) || (descriptor.version != 1u))
                {
                    fail(EDeviceOutcome::invalid_request);
                    return true;
                }
                const auto* const view = static_cast<const platform::windows::SWindowViewV1*>(descriptor.descriptor);
#if MV_PLATFORM_WINDOWS
                constexpr auto kind = platform::windows::ENativeWindow::windows;
#else
                constexpr auto kind = platform::windows::ENativeWindow::x11;
#endif
                if (!view->is_valid() || (view->kind != kind) ||
                    (view->creation.requested != platform::windows::EWindowMode::windowed) ||
                    (view->provider.value != m_provider.value) || (view->controller != 1u))
                {
                    fail(EDeviceOutcome::invalid_request);
                    return true;
                }
                m_view = view;
                m_window = view->window;
            }
        }
        else if (reply.notice == services::EServiceNotice::completed)
        {
            m_terminal = true;
            if (m_service_status == EServiceStatus::success) m_service_status = reply.status;
            if (reply.status != EServiceStatus::success) fail(EDeviceOutcome::creation_failed);
        }
        return true;
    }
    if (slot == m_close_slot)
    {
        if (!m_close_sent || reply.opcode || (reply.notice != services::EServiceNotice::completed) || reply.payload_size)
        {
            return false;
        }
        m_close_sent = false;
        if (reply.status == EServiceStatus::busy)
        {
            return true;
        }
        if ((reply.status != EServiceStatus::success) && (reply.status != EServiceStatus::stale))
        {
            return false;
        }
        m_route = {};
        m_active = false;
        return true;
    }
    const bool ready = slot == m_ready_slot;
    if (!ready && (slot != m_answer_slot))
    {
        return false;
    }
    bool& acknowledged = ready ? m_ready_acknowledged : m_answer_acknowledged;
    bool& complete = ready ? m_ready_complete : m_answer_complete;
    if (!(ready ? m_ready_sent : m_answer_sent) || complete || reply.payload_size ||
        (reply.opcode != command(ready ? EWindowCommand::window_ready : EWindowCommand::answer_close)))
    {
        return false;
    }
    if (reply.notice == services::EServiceNotice::acknowledged)
    {
        if (acknowledged || (reply.status != EServiceStatus::success))
        {
            return false;
        }
        acknowledged = true;
    }
    else if (reply.notice == services::EServiceNotice::completed)
    {
        complete = true;
        if (m_service_status == EServiceStatus::success) m_service_status = reply.status;
        if (reply.status != EServiceStatus::success) fail(EDeviceOutcome::query_failed);
    }
    else return false;
    return true;
}

bool CWindowSession::current_binding(SSurfaceBinding& binding) noexcept
{
    platform::windows::SWindowSnapshot snapshot;
    return current_observation(snapshot, binding) == platform::windows::EWindowRead::success;
}

platform::windows::EWindowRead CWindowSession::current_observation(platform::windows::SWindowSnapshot& snapshot,
    SSurfaceBinding& binding) noexcept
{
    binding = {};
    snapshot = {};
#if MV_PLATFORM_LINUX
    if (ready() && m_surface && !connected())
    {
        return platform::windows::EWindowRead::failed;
    }
#endif
    if (!ready() || !m_surface || !m_view->state || (m_reader.is_valid() && m_reader.failed()))
    {
        return platform::windows::EWindowRead::failed;
    }
    platform::windows::SWindowSnapshot current;
    const platform::windows::EWindowRead read = m_view->state->read(current);
    if (read != platform::windows::EWindowRead::success)
    {
        return read;
    }
    if (current.phase != platform::windows::EWindowPhase::open)
    {
        return platform::windows::EWindowRead::failed;
    }
    snapshot = current;
    binding = { m_provider.value, m_window.value, m_surface_generation, current.presentation_revision };
    return platform::windows::EWindowRead::success;
}

std::uint64_t CWindowSession::next_wake() const noexcept
{
    std::uint64_t deadline = m_read_deadline;
#if MV_PLATFORM_LINUX
    if (m_xcb.deadline < deadline) deadline = m_xcb.deadline;
    // Check for an idle private connection hangup without adding a Host wait source.
    if (m_surface && !m_stopping && (deadline == UINT64_MAX))
    {
        return 1000000000u;
    }
#endif
    if (deadline == UINT64_MAX) return UINT64_MAX;
    std::uint64_t now{};
    if (platform::threading::query_awake_nanoseconds(now).code != platform::threading::EWaitError::none)
    {
        return 0u;
    }
    return (deadline > now) ? (deadline - now) : 0u;
}

bool CWindowSession::read(bool& continuation) noexcept
{
    if (!m_view || m_stopping)
    {
        return true;
    }
    std::uint64_t now{};
    if (platform::threading::query_awake_nanoseconds(now).code != platform::threading::EWaitError::none)
    {
        return false;
    }
    if ((m_read_deadline != UINT64_MAX) && (now < m_read_deadline))
    {
        return true;
    }
    m_read_deadline = UINT64_MAX;
    if (m_reader.is_valid())
    {
        if (m_reader.failed())
        {
            fail(EDeviceOutcome::query_failed);
            return true;
        }
        //  Clear before the coherent read; a concurrent publication is either
        //  included in that read or leaves a new pending notification.
        m_reader.clear_pending();
    }
    const platform::windows::EWindowRead read = m_view->state->read(m_snapshot);
    if (read == platform::windows::EWindowRead::retry)
    {
        if (now >= (UINT64_MAX - 1000000u))
        {
            fail(EDeviceOutcome::exhausted);
            continuation = true;
            return true;
        }
        m_read_deadline = now + 1000000u;
        return true;
    }
    if (read == platform::windows::EWindowRead::failed)
    {
        fail(EDeviceOutcome::query_failed);
        return true;
    }
    if (m_snapshot.phase == platform::windows::EWindowPhase::closing)
    {
        close();
        return true;
    }
    if ((m_snapshot.phase == platform::windows::EWindowPhase::close_pending) && m_snapshot.close_request && !m_close_sequence)
    {
        m_close_sequence = m_snapshot.close_request;
        if (m_post == EPost::none)
        {
            if (!reserve(m_answer_slot)) return true;
            services::ServiceRequest answer;
            answer.route = m_route;
            answer.request = { static_cast<std::uint64_t>(m_answer_slot) };
            answer.opcode = command(EWindowCommand::answer_close);
            const platform::windows::SAnswerClose payload{ m_window, m_close_sequence, 1u, 0u };
            answer.payload_size = sizeof(payload);
            std::memcpy(answer.payload, &payload, sizeof(payload));
            prepare(EPost::answer, m_answer_slot, answer);
            close();
        }
        else m_close_sequence = 0u; // Retain early intent in the durable publication.
    }
    if (m_reader.is_valid() && m_reader.pending()) continuation = true;
    return true;
}

bool CWindowSession::transmit(const modules::CCommunication& communication, bool& continuation) noexcept
{
    if (m_post == EPost::none) return true;
    const EPost kind = m_post;
    const modules::ESubmission sent = communication.submit({}, m_pending);
    if (sent == modules::ESubmission::busy) return true;
    if (!modules::accepted(sent))
    {
        if (kind == EPost::create)
        {
            if (!m_client.abandon_unsubmitted(m_route, { static_cast<std::uint64_t>(m_create_slot) }))
            {
                return false;
            }
            m_create_begun = false;
        }
        if (kind == EPost::registration)
        {
            if (!m_client.abandon_unsubmitted_notification(m_borrow))
            {
                return false;
            }
            m_registration_prepared = false;
        }
        m_post = EPost::none;
        fail(EDeviceOutcome::cancelled);
        continuation = true;
        return (sent == modules::ESubmission::closed) && ((kind == EPost::open) || (kind == EPost::create) ||
            (kind == EPost::registration) || (kind == EPost::ready) || (kind == EPost::answer));
    }
    switch (kind)
    {
        case EPost::open:
        {
            m_open_sent = true;
            break;
        }
        case EPost::create:
        {
            m_create_sent = true;
            break;
        }
        case EPost::registration:
        {
            m_registration_sent = true;
            break;
        }
        case EPost::ready:
        {
            m_ready_sent = true;
            break;
        }
        case EPost::answer:
        {
            m_answer_sent = true;
            break;
        }
        case EPost::release:
        case EPost::cancel:
        {
            m_releasing = true;
            break;
        }
        case EPost::quiesce:
        {
            m_quiescent = true;
#if MV_PLATFORM_LINUX
            if (m_session_fixture)
            {
                MV_LOG(info, "Vulkan window quiescent provider {} window {}", m_provider.value, m_window.value);
                m_session_fixture = false;
            }
#endif
            break;
        }
        case EPost::close_route:
        {
            m_close_sent = true;
            break;
        }
        case EPost::none:
        {
            break;
        }
    }
    m_post = EPost::none;
    if (kind == EPost::answer)
    {
        MV_LOG(info, "Vulkan window accepted close provider {} window {} sequence {} surface {}", m_provider.value,
            m_window.value, m_close_sequence, m_surface_generation);
    }
    continuation = true;
    return sent == modules::ESubmission::accepted;
}

bool CWindowSession::refresh(bool& continuation) noexcept
{
#if MV_PLATFORM_LINUX
    if (!m_stopping && m_xcb.connection && !connected())
    {
        continuation = true;
        return true;
    }
#endif
    return read(continuation);
}

bool CWindowSession::progress(const modules::CCommunication& communication, CPlatformDependency& dependency,
    bool& continuation) noexcept
{
    if (!m_active) return true;
    if (m_provider.value && !dependency.available()) close();
    if (!refresh(continuation)) return false;
    if (m_stopping && !m_create_sent && m_create_begun)
    {
        if (!m_client.abandon_unsubmitted(m_route, { static_cast<std::uint64_t>(m_create_slot) }))
        {
            return false;
        }
        m_create_begun = false;
        if (m_post == EPost::create) m_post = EPost::none;
    }
    if (m_stopping && !m_open_sent)
    {
        m_post = EPost::none;
        m_active = false;
        return true;
    }
    if (!transmit(communication, continuation))
    {
        return false;
    }
    if (m_post != EPost::none) return true;
    if (m_stopping)
    {
        if (native_pending() || (m_open_sent && !m_open_complete))
        {
            return true;
        }
        if (m_create_sent && !m_releasing && m_borrow.value)
        {
            services::ReleaseServiceBorrow release;
            if (!m_client.release(m_borrow, release))
            {
                return false;
            }
            prepare(EPost::release, -1, release);
        }
        else if (m_create_sent && !m_releasing && m_acknowledged && !m_terminal)
        {
            services::CancelServiceRequest cancel;
            if (!m_client.cancel(m_route, { static_cast<std::uint64_t>(m_create_slot) }, cancel))
            {
                return false;
            }
            prepare(EPost::cancel, -1, cancel);
        }
        else if (m_releasing && m_borrow.value && !m_quiescent)
        {
            services::ServiceBorrowQuiescent quiescent;
            if (m_client.quiesce(m_borrow, quiescent)) prepare(EPost::quiesce, -1, quiescent);
        }
        else if ((!m_create_sent || m_terminal) && (!m_registration_sent || m_registration_complete) &&
            (!m_ready_sent || m_ready_complete) && (!m_answer_sent || m_answer_complete) &&
            (!m_borrow.value || m_client.retired(m_borrow)))
        {
            if (m_create_begun)
            {
                if (!m_client.forget(m_route, { static_cast<std::uint64_t>(m_create_slot) }))
                {
                    return false;
                }
                m_create_begun = false;
                m_borrow = {};
            }
            if (!m_route.value) m_active = false;
            else if (!m_close_sent)
            {
                if (!reserve(m_close_slot)) return false;
                prepare(EPost::close_route, m_close_slot,
                    services::CloseServiceRequest{ m_route, { static_cast<std::uint64_t>(m_close_slot) } });
            }
        }
    }
    else if (!m_open_sent)
    {
        dependency.request();
        if (dependency.state() == CPlatformDependency::EState::unavailable) fail(EDeviceOutcome::unsupported);
        else if (dependency.available())
        {
            m_provider = dependency.provider();
            if (!reserve(m_open_slot)) return true;
            const services::SServiceContract contract = platform::windows::k_window_contract;
            prepare(EPost::open, m_open_slot, services::OpenServiceRequest{
                module_ids::platform, contract.number, contract.version, { static_cast<std::uint64_t>(m_open_slot) } });
        }
    }
    else if (m_open_complete && !m_create_sent)
    {
        if (!reserve(m_create_slot)) return true;
        services::ServiceRequest request;
        request.route = m_route;
        request.request = { static_cast<std::uint64_t>(m_create_slot) };
        request.opcode = command(EWindowCommand::create_window);
        platform::windows::SCreateWindowV1 payload;
        payload.interests = platform::windows::k_presentation;
        request.payload_size = sizeof(payload);
        std::memcpy(request.payload, &payload, sizeof(payload));
        if (!m_client.begin(m_route, request.request, request.opcode))
        {
            fail(EDeviceOutcome::allocation_failed);
            return true;
        }
        m_create_begun = true;
        prepare(EPost::create, m_create_slot, request);
    }
    else if (m_view && !m_registration_prepared)
    {
        if (!reserve(m_registration_slot)) return true;
        services::RegisterServiceNotification registration;
        if (!m_client.request_notification(m_borrow, registration))
        {
            fail(EDeviceOutcome::allocation_failed);
            return true;
        }
        m_registration_prepared = true;
        prepare(EPost::registration, m_registration_slot, registration);
    }
    else if (m_view && m_registration_complete && !m_ready_sent)
    {
        if (!reserve(m_ready_slot)) return true;
        services::ServiceRequest request;
        request.route = m_route;
        request.request = { static_cast<std::uint64_t>(m_ready_slot) };
        request.opcode = command(EWindowCommand::window_ready);
        const platform::windows::SWindowReady payload{ m_window, m_borrow, m_client.registration(m_borrow) };
        request.payload_size = sizeof(payload);
        std::memcpy(request.payload, &payload, sizeof(payload));
        prepare(EPost::ready, m_ready_slot, request);
    }
    return transmit(communication, continuation);
}

EDeviceOutcome CWindowSession::create_surface(const SAccess& access, const std::uint64_t instance) noexcept
{
    if (!open() || !instance || !access.instance || !access.resolve)
    {
        return EDeviceOutcome::invalid_request;
    }
    if (m_surface)
    {
        return (m_instance_generation == instance) ? EDeviceOutcome::success : EDeviceOutcome::stale;
    }
    if (m_next_surface_generation == UINT64_MAX)
    {
        return EDeviceOutcome::exhausted;
    }
#if MV_PLATFORM_WINDOWS
    constexpr const char* backend = VK_KHR_WIN32_SURFACE_EXTENSION_NAME;
    constexpr const char* operation = "vkCreateWin32SurfaceKHR";
    using TCreate = PFN_vkCreateWin32SurfaceKHR;
#else
    if ((m_xcb.step != EXcbStep::verified) || !connected())
    {
        return EDeviceOutcome::query_failed;
    }
    constexpr const char* backend = VK_KHR_XCB_SURFACE_EXTENSION_NAME;
    constexpr const char* operation = "vkCreateXcbSurfaceKHR";
    using TCreate = PFN_vkCreateXcbSurfaceKHR;
#endif
    bool surface{}, native{};
    if (access.observations && (access.observations->enabled_count <= 7u))
    {
        for (std::uint32_t i = 0u; i < access.observations->enabled_count; ++i)
        {
            const char* const name = access.observations->enabled[i];
            if (!name)
            {
                return EDeviceOutcome::invalid_request;
            }
            surface |= std::strcmp(name, VK_KHR_SURFACE_EXTENSION_NAME) == 0;
            native |= std::strcmp(name, backend) == 0;
        }
    }
    if (!surface || !native)
    {
        return EDeviceOutcome::instance_transition_required;
    }
    const TCreate create = reinterpret_cast<TCreate>(access.resolve(access.instance, operation));
    m_destroy_surface = reinterpret_cast<PFN_vkDestroySurfaceKHR>(access.resolve(access.instance, "vkDestroySurfaceKHR"));
    if (!create || !m_destroy_surface)
    {
        m_operation = create ? "vkDestroySurfaceKHR" : operation;
        return EDeviceOutcome::dispatch_failed;
    }
    // Resolving dispatch can enter the loader. Re-read after both lookups.
    bool more{};
    if (!refresh(more)) return EDeviceOutcome::query_failed;
    if (!open()) return EDeviceOutcome::busy;
#if MV_PLATFORM_WINDOWS
    VkWin32SurfaceCreateInfoKHR info{ VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR };
    info.hinstance = reinterpret_cast<HINSTANCE>(m_view->native_instance);
    info.hwnd = reinterpret_cast<HWND>(m_view->native_window);
    const std::uintptr_t client = m_view->native_window;
#else
    VkXcbSurfaceCreateInfoKHR info{ VK_STRUCTURE_TYPE_XCB_SURFACE_CREATE_INFO_KHR };
    info.connection = m_xcb.connection;
    info.window = m_xcb.client;
    const std::uint32_t client = m_xcb.client;
#endif
    m_native = create(access.instance, &info, nullptr, &m_surface);
    if ((m_native != VK_SUCCESS) || !m_surface)
    {
        m_operation = operation;
        m_surface = VK_NULL_HANDLE;
        return (m_native == VK_ERROR_SURFACE_LOST_KHR) ? EDeviceOutcome::surface_lost : EDeviceOutcome::creation_failed;
    }
    m_instance = access.instance;
    m_instance_generation = instance;
    m_surface_generation = ++m_next_surface_generation;
    MV_LOG(info, "Vulkan created surface instance {} surface {} provider {} window {} native {} observation {}", instance,
        m_surface_generation, m_provider.value, m_window.value, client, m_snapshot.presentation_revision);
    return EDeviceOutcome::success;
}

bool CWindowSession::retire_surface() noexcept
{
    if (m_surface)
    {
        if (!m_destroy_surface || !m_instance)
        {
            return false;
        }
        m_destroy_surface(m_instance, m_surface, nullptr);
        MV_LOG(info, "Vulkan destroyed surface instance {} surface {} provider {} window {}", m_instance_generation,
            m_surface_generation, m_provider.value, m_window.value);
    }
    m_surface = VK_NULL_HANDLE;
    m_instance = VK_NULL_HANDLE;
    m_instance_generation = m_surface_generation = 0u;
    m_destroy_surface = nullptr;
#if MV_PLATFORM_LINUX
    disconnect_client();
#endif
    return true;
}

}   //  namespace rendering::vulkan
