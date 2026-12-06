
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_prep.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    06 Dec 26
//
//  RenderPrep control, borrowed access, settled returns and explicit native qualification.

#include "framework/system/system_ids.hpp"
#include <local_type_ids.hpp>
#include "runtime/vulkan_peer.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "framework/communications/module_tests.hpp"
#include "platform/threading/awake_clock.hpp"
#include <cstdlib>

namespace rendering::vulkan
{

EOutcome CPrepPeer::control(const EControl operation, const std::uint64_t expected, const SConfig config) noexcept
{
    if (m_closed || !m_link.token.value)
    {
        return EOutcome::cancelled;
    }
    if ((m_control_phase != EControlPhase::idle) || (m_access_phase == EAccessPhase::send))
    {
        return EOutcome::busy;
    }
    if (m_next_slot > INT32_MAX) return EOutcome::exhausted;
    m_control_slot = static_cast<std::int32_t>(m_next_slot++);
    m_control = {};
    m_control.kind = EMessage::control;
    m_control.control = operation;
    m_control.config = config;
    m_control.generation = expected;
    m_control_phase = EControlPhase::send;
    m_cancel_requested = m_cancel_published = false;
    return EOutcome::success;
}

bool CPrepPeer::take_result(SMessage& result) noexcept
{
    if (m_control_phase != EControlPhase::result)
    {
        return false;
    }
    result = m_result;
    m_control_phase = EControlPhase::idle;
    return true;
}

bool CPrepPeer::cancel_control() noexcept
{
    if (m_control_phase == EControlPhase::send)
    {
        m_result = {};
        m_result.kind = EMessage::result;
        m_result.control = m_control.control;
        m_result.outcome = EOutcome::cancelled;
        m_control_phase = EControlPhase::result;
        return true;
    }
    if ((m_control_phase != EControlPhase::waiting) || m_cancel_requested)
    {
        return false;
    }
    m_cancel_requested = true;
    return true;
}

EOutcome CPrepPeer::request_access(const std::uint64_t generation) noexcept
{
    if (m_closed || !generation || !m_link.token.value)
    {
        return EOutcome::cancelled;
    }
    if ((m_access_phase != EAccessPhase::idle) || (m_control_phase == EControlPhase::send))
    {
        return EOutcome::busy;
    }
    if (m_next_slot > INT32_MAX) return EOutcome::exhausted;
    m_access_slot = static_cast<std::int32_t>(m_next_slot++);
    m_generation = generation;
    m_grant = 0u;
    m_close_access = m_closing_seen = false;
    m_access_phase = EAccessPhase::send;
    return EOutcome::success;
}

bool CPrepPeer::query(const FQuery call, void* const user) noexcept
{
    if (!call || !m_view || m_in_call || m_closed || m_close_access || (m_access_phase != EAccessPhase::held))
    {
        return false;
    }
    m_in_call = true;
    const bool result = call(user, *m_view);
    m_in_call = false;
    if (m_close_access) return_access();
    return result;
}

void CPrepPeer::return_access() noexcept
{
    m_close_access = true;
    if (m_in_call) return;
    m_view = nullptr;
    if (m_access_phase == EAccessPhase::send) m_access_phase = EAccessPhase::idle;
    if (m_access_phase == EAccessPhase::held) m_access_phase = EAccessPhase::returning;
}

void CPrepPeer::close() noexcept
{
    m_closed = true;
    return_access();
    if (m_control_phase == EControlPhase::send)
    {
        m_result = {};
        m_result.kind = EMessage::result;
        m_result.control = m_control.control;
        m_result.outcome = EOutcome::cancelled;
        m_control_phase = EControlPhase::result;
    }
}

void CPrepPeer::lost(const SWorkerLink& link) noexcept
{
    if (!m_link.token.value) m_link = link;
    if (!m_link.matches(link)) return;
    m_lost = true;
    close();
}

bool CPrepPeer::local_quiescent(const SWorkerLink& link) const noexcept
{
    return m_lost && m_link.matches(link) && !m_in_call && !m_view;
}

bool CPrepPeer::retired(const SWorkerLink& link) noexcept
{
    if (!local_quiescent(link)) return false;
    m_access_phase = EAccessPhase::idle;
    if (m_control_phase == EControlPhase::waiting)
    {
        m_result = {};
        m_result.kind = EMessage::result;
        m_result.control = m_control.control;
        m_result.outcome = EOutcome::cancelled;
        m_control_phase = EControlPhase::result;
    }
    m_link = {};
    return true;
}

bool CPrepPeer::pending() const noexcept
{
    return (m_control_phase != EControlPhase::idle) || (m_access_phase != EAccessPhase::idle) ||
        (m_test != ETest::idle) || m_reject_client.value;
}

bool CPrepPeer::receive(const threading::CErasedPodMsg& pod, const bool) noexcept
{
    SMessage msg;
    const std::int32_t slot = pod.query_async_slot();
    if (m_lost || (slot < 0) || !pod.copy_payload_to(msg) || !msg.valid_layout())
    {
        return false;
    }
    if (msg.kind == EMessage::result)
    {
        if ((m_control_phase != EControlPhase::waiting) || (slot != m_control_slot) ||
            (msg.control != m_control.control) || (msg.outcome > EOutcome::cleanup_failed) || msg.view)
        {
            return false;
        }
        m_result = msg;
        m_control_phase = EControlPhase::result;
        return true;
    }
    if ((msg.kind == EMessage::closing) && m_late_closing && (slot == m_returned_slot) &&
        (msg.generation == m_returned_generation) && (msg.grant == m_returned_grant))
    {
        m_late_closing = false;
        return true;
    }
    if ((slot != m_access_slot) || (msg.generation != m_generation))
    {
        return false;
    }
    if (msg.kind == EMessage::closing)
    {
        if (m_closing_seen || !m_grant || (msg.grant != m_grant) ||
            ((m_access_phase != EAccessPhase::held) && (m_access_phase != EAccessPhase::returning)))
        {
            return false;
        }
        m_closing_seen = true;
        return_access();
        return true;
    }
    if ((msg.kind != EMessage::grant) || (m_access_phase != EAccessPhase::waiting))
    {
        return false;
    }
    if (msg.outcome != EOutcome::success)
    {
        if (msg.grant || msg.view || (msg.outcome > EOutcome::cleanup_failed))
        {
            return false;
        }
        m_access_phase = EAccessPhase::idle;
        return true;
    }
    if (!msg.grant || !msg.view)
    {
        return false;
    }
    m_grant = msg.grant;
    m_access_phase = EAccessPhase::held;
    if (m_closed || m_close_access) return_access();
    else m_view = msg.view;
    return true;
}

bool CPrepPeer::service(const modules::CCommunication& communication, const connections::SToken token, const bool,
    CPlatformDependency&) noexcept
{
    const modules::SDestination dest{ modules::SDestination::EKind::connection, {}, token };
    if ((m_control_phase == EControlPhase::waiting) && m_cancel_requested && !m_cancel_published)
    {
        SMessage cancel;
        cancel.kind = EMessage::cancel;
        const modules::ESubmission sent = communication.submit(dest, threading::make_pod_message(m_control_slot, cancel));
        if (sent == modules::ESubmission::busy) return true;
        m_cancel_published = modules::accepted(sent);
        if (sent != modules::ESubmission::accepted)
        {
            return false;
        }
    }
    if (m_control_phase == EControlPhase::send)
    {
        const modules::ESubmission sent = communication.submit(dest, threading::make_pod_message(m_control_slot, m_control));
        if (sent == modules::ESubmission::busy) return true;
        if (modules::accepted(sent)) m_control_phase = EControlPhase::waiting;
        if (sent != modules::ESubmission::accepted)
        {
            return false;
        }
    }
    if ((m_access_phase == EAccessPhase::send) || (m_access_phase == EAccessPhase::returning))
    {
        SMessage msg;
        const bool returning = m_access_phase == EAccessPhase::returning;
        msg.kind = returning ? EMessage::returned : EMessage::access;
        msg.generation = m_generation;
        msg.grant = m_grant;
        const modules::ESubmission sent = communication.submit(dest, threading::make_pod_message(m_access_slot, msg));
        if (modules::accepted(sent))
        {
            m_access_phase = returning ? EAccessPhase::idle : EAccessPhase::waiting;
            if (returning)
            {
                m_returned_slot = m_access_slot;
                m_returned_generation = m_generation;
                m_returned_grant = m_grant;
                m_late_closing = !m_closing_seen;
                MV_LOG(info, "Vulkan published return token {} generation {} grant {}", token.value, m_generation, m_grant);
            }
        }
        return (sent == modules::ESubmission::accepted) || (sent == modules::ESubmission::busy);
    }
    return true;
}

static bool query_access(void*, const SAccess& access) noexcept
{
    // One count-only native call exercises access lifetime. No device handles,
    // inventory or count are retained or published by this qualification request.
    std::uint64_t start{}, end{};
    std::uint32_t discarded_count{};
    (void)platform::threading::query_awake_nanoseconds(start);
    MV_LOG(info, "Vulkan entering protected vkEnumeratePhysicalDevices");
    const VkResult result = access.enumerate(access.instance, &discarded_count, nullptr);
    (void)platform::threading::query_awake_nanoseconds(end);
    MV_LOG(info, "Vulkan returned protected vkEnumeratePhysicalDevices result {} elapsed_ns {}", static_cast<int>(result), (end - start));
    return result == VK_SUCCESS;
}

bool CPrepPeer::handle_external(const connections::SToken token, const threading::CErasedPodMsg& pod, bool& handled) noexcept
{
    modules::RunTestsRequest request;
    handled = false;
    if (!pod.copy_payload_to(request) || (pod.query_async_slot() < 0) || (request.module != module_ids::rendering))
    {
        return true;
    }
    // Only an explicit module-test request reads this native qualification selector.
#if MV_PLATFORM_WINDOWS
    char selection[64]{};
    std::size_t length{};
    if (getenv_s(&length, selection, sizeof(selection), "MORPHIC_VULKAN_BOOTSTRAP_TEST") != 0)
    {
        return false;
    }
    if (!length) return true;
#else
    const char* const selection = std::getenv("MORPHIC_VULKAN_BOOTSTRAP_TEST");
    if (!selection || !selection[0])
    {
        return true;
    }
#endif
    handled = true;
    if ((m_test != ETest::idle) || m_reject_client.value)
    {
        if (m_reject_client.value) m_close_client = true;
        else
        {
            m_reject_client = token;
            m_reject_slot = pod.query_async_slot();
        }
        return true;
    }
    SConfig config;
    bool valid = false;
    static constexpr const char* names[][3] = {
        { "core-off", "core-required", "core-synchronisation" },
        { "presentation-off", "presentation-required", "presentation-synchronisation" }
    };
    for (unsigned p = 0u; p < 2u; ++p)
    {
        for (unsigned d = 0u; d < 3u; ++d)
        {
            if (std::strcmp(selection, names[p][d]) == 0)
            {
                config = { static_cast<EProfile>(p), static_cast<EDiagnostics>(d) };
                valid = true;
            }
        }
    }
    m_test_client = token;
    m_test_slot = pod.query_async_slot();
    m_test_ok = valid && (control(EControl::ensure, 0u, config) == EOutcome::success);
    m_test = m_test_ok ? ETest::ensuring : ETest::replying;
    return true;
}

bool CPrepPeer::advance_test(bool& continuation) noexcept
{
    SMessage result;
    switch (m_test)
    {
        case ETest::idle:
        {
            break;
        }
        case ETest::ensuring:
        {
            if (!take_result(result)) break;
            m_test_ok = (result.outcome == EOutcome::success) &&
                (request_access(result.generation) == EOutcome::success);
            m_test = m_test_ok ? ETest::acquiring : ETest::replying;
            continuation = true;
            break;
        }
        case ETest::acquiring:
        {
            if (m_access_phase == EAccessPhase::held)
            {
                m_test_ok = query(&query_access, nullptr);
                return_access();
                m_test = ETest::using_access;
                continuation = true;
            }
            else if (m_access_phase == EAccessPhase::idle)
            {
                m_test_ok = false;
                m_test = ETest::replying;
                continuation = true;
            }
            break;
        }
        case ETest::using_access:
        {
            if (m_access_phase != EAccessPhase::idle) break;
            const bool retiring = control(EControl::retire, m_generation, {}) == EOutcome::success;
            m_test_ok &= retiring;
            m_test = retiring ? ETest::retiring : ETest::replying;
            continuation = true;
            break;
        }
        case ETest::retiring:
        {
            if (!take_result(result)) break;
            m_test_ok &= (result.outcome == EOutcome::success) && !result.generation && result.old_retired;
            m_test = ETest::replying;
            continuation = true;
            break;
        }
        case ETest::replying:
        {
            modules::RunTestsResult reply;
            reply.module = module_ids::rendering;
            reply.status = m_test_ok ? modules::ETestRunStatus::success : modules::ETestRunStatus::failed;
            reply.passed = m_test_ok ? 1u : 0u;
            reply.failed = m_test_ok ? 0u : 1u;
            const modules::ESubmission sent = m_communication.submit(
                { modules::SDestination::EKind::connection, {}, m_test_client }, threading::make_pod_message(m_test_slot, reply));
            if (sent == modules::ESubmission::busy) break;
            m_test = ETest::idle;
            return (sent == modules::ESubmission::accepted) || (sent == modules::ESubmission::no_pipe) ||
                (sent == modules::ESubmission::closed);
        }
    }
    return true;
}

bool CPrepPeer::service_local(bool& continuation) noexcept
{
    if (m_reject_client.value)
    {
        modules::ESubmission sent;
        if (m_close_client)
        {
            modules::SExecutionIntent close;
            close.kind = modules::SExecutionIntent::EKind::close_connection;
            close.connection = m_reject_client;
            sent = m_communication.submit(close);
        }
        else
        {
            const modules::RunTestsResult busy{ module_ids::rendering, modules::ETestRunStatus::busy };
            sent = m_communication.submit({ modules::SDestination::EKind::connection, {}, m_reject_client },
                threading::make_pod_message(m_reject_slot, busy));
        }
        if (sent != modules::ESubmission::busy)
        {
            m_reject_client = {};
            m_close_client = false;
            if ((sent != modules::ESubmission::accepted) && (sent != modules::ESubmission::closed) &&
                (sent != modules::ESubmission::no_pipe))
            {
                return false;
            }
        }
    }
    if (m_test != ETest::idle)
    {
        return advance_test(continuation);
    }
    if (m_closed && (m_control_phase == EControlPhase::result))
    {
        SMessage discarded;
        (void)take_result(discarded);
    }
    return true;
}

}   //  namespace rendering::vulkan
