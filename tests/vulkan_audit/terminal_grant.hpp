
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    terminal_grant.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    06 Dec 26
//
//  Expose one retained instance grant across actual Host connection retirement and native join.

#pragma once

#include "tests/vulkan_audit/controlled.hpp"
#include "host/runtime/execution/direct_endpoint.hpp"
#include "framework/threading/messages/message_helpers.hpp"

// The enclosing test TU installs its own local message identities first.
namespace vulkan_tests
{

class CTerminalGrant final
{
public:
    CTerminalGrant() noexcept : m_functions{ loader() }, m_owner{ m_functions } {}
    bool publish(const host::SDirectEndpointDescriptor& owner) noexcept
    {
        m_route = &owner;
        m_link = { owner.token, owner.local, owner.peer };
        m_owner.activate(m_link);
        if (m_owner.begin(EControl::ensure, 0u, {}) != EOutcome::success)
        {
            return false;
        }
        SMessage result;
        for (unsigned step = 0u; step < 32u; ++step)
        {
            if (m_owner.take_result(result)) break;
            bool more{};
            if (!m_owner.service_local(more)) return false;
        }
        if (result.generation != 1u) return false;
        SMessage request;
        request.kind = EMessage::access;
        request.generation = result.generation;
        const modules::CCommunication wire{ m_facade, this };
        return m_owner.receive(threading::make_pod_message(0, request), false) &&
            m_owner.service(wire, owner.token, false, m_platform);
    }
    bool borrow(const host::SDirectEndpointDescriptor& peer, const std::atomic<bool>& release) noexcept
    {
        threading::CErasedPodMsg pod;
        {
            const host::CDirectOperation admission{ peer.admission };
            if (!admission || !peer.incoming->read(pod))
            {
                return false;
            }
        }
        SMessage grant;
        if (!pod.copy_payload_to(grant) || (grant.kind != EMessage::grant) ||
            (grant.generation != 1u) || (grant.grant != 1u) || !grant.view)
        {
            return false;
        }
        borrowed.store(true, std::memory_order_release);
        while (!release.load(std::memory_order_acquire)) std::this_thread::yield();
        // Native thread finishes its final dispatch and returns without publishing a grant return or acknowledgement.
        return grant.view->resolve(grant.view->instance, "vkDestroyInstance") != nullptr;
    }
    bool close() noexcept
    {
        m_owner.lost(m_link);
        bool more{};
        return m_owner.local_quiescent(m_link) && m_owner.service_local(more) && m_owner.pending() && driver().live;
    }
    bool retired(const connections::SToken actual) noexcept
    {
        bool more{};
        const rendering::SWorkerLink notice{ actual, m_link.local, m_link.remote };
        return m_owner.retired(notice) && m_owner.service_local(more) && !m_owner.pending() &&
            !driver().live && (driver().destroys == 1u) && (driver().unloads == 1u);
    }
    std::atomic<bool> requested{}, borrowed{};
private:
    static modules::ESubmission MV_STD_ABI_CALL post(void* const cookie, const modules::SDestination& dest,
        const threading::CErasedPodMsg& pod) noexcept
    {
        const auto& route = *static_cast<CTerminalGrant*>(cookie)->m_route;
        const host::CDirectOperation operation{ route.admission };
        if (!operation || (dest.token.value != route.token.value))
        {
            return modules::ESubmission::closed;
        }
        if (route.outgoing->post(pod) != host::EModulePipePost::published)
        {
            return modules::ESubmission::busy;
        }
        return route.peer_notification.signal() ? modules::ESubmission::accepted : modules::ESubmission::published_wake_failed;
    }
    const SLoader m_functions;
    COwnerPeer m_owner;
    rendering::CPlatformDependency m_platform;
    rendering::SWorkerLink m_link;
    const host::SDirectEndpointDescriptor* m_route{};
    static constexpr modules::SCommunicationV1 m_facade{ &post };
};

}   //  namespace vulkan_tests
