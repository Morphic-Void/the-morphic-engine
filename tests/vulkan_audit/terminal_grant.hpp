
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
#include <vector>

namespace audit_tests
{
void terminal_device_setup(tests::TTestContext& test) noexcept;
bool terminal_session_setup(rendering::vulkan::COwnerPeer& owner, tests::TTestContext& test,
    const rendering::vulkan::SDeviceAccess& access) noexcept;
bool terminal_session_pending(rendering::vulkan::COwnerPeer& owner) noexcept;
bool terminal_compute_setup(rendering::vulkan::COwnerPeer& owner, tests::TTestContext& test,
    const rendering::vulkan::SDeviceAccess& access) noexcept;
bool terminal_compute_pending(rendering::vulkan::COwnerPeer& owner) noexcept;
}
namespace device_tests
{
unsigned created_devices() noexcept;
unsigned destroyed_devices() noexcept;
void pipeline_dispatch(const PFN_vkGetDeviceProcAddr resolver) noexcept;
}
namespace pipeline_tests
{
PFN_vkGetDeviceProcAddr controlled_native(tests::TTestContext& test) noexcept;
bool runtime_inputs(tests::TTestContext& test, shader::CShaderCompileReport (&runtime)[2]);
unsigned live_native_children() noexcept;
}

// The enclosing test TU installs its own local message identities first.
namespace vulkan_tests
{

class CTerminalGrant final
{
public:
    explicit CTerminalGrant(tests::TTestContext* const device_test = nullptr, const bool children = false,
        const bool session = false, const bool compute = false) noexcept
        : m_functions{ loader() }, m_owner{ m_functions }, m_device{ device_test != nullptr }, m_children{ children },
          m_session{ session }, m_compute{ compute }, m_test{ device_test }
    {
        if (device_test) audit_tests::terminal_device_setup(*device_test);
        if (children && device_test) device_tests::pipeline_dispatch(pipeline_tests::controlled_native(*device_test));
    }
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
        m_preparing = m_device;
        if (!m_owner.receive(threading::make_pod_message(0, request), false) ||
            !m_owner.service(wire, owner.token, false, m_platform))
        {
            return false;
        }
        return !m_device || publish_device(wire);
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
        SDeviceMessage device;
        if (m_device)
        {
            const host::CDirectOperation admission{ peer.admission };
            if (!admission || !peer.incoming->read(pod) || !pod.copy_payload_to(device) || !device.valid_layout() ||
                (device.kind != EDeviceMessage::grant) || (device.instance != 1u) || (device.generation != 1u) ||
                (device.grant != 1u) || device.outcome || !device.descriptor || (device.descriptor_size != sizeof(SDeviceAccess)))
            {
                return false;
            }
            const auto* const access = static_cast<const SDeviceAccess*>(device.descriptor);
            if ((access->size != sizeof(SDeviceAccess)) || (access->version != 1u) || !access->device || !access->resolve ||
                (access->instance != 1u) || (access->generation != 1u) || (access->enabled.purposes != k_purpose_compute))
            {
                return false;
            }
        }
        if (m_children)
        {
            const host::CDirectOperation admission{ peer.admission };
            SPipelineMessage opened;
            if (!admission || !peer.incoming->read(pod) || !pod.copy_payload_to(opened) || !opened.valid() ||
                (opened.kind != EPipelineMessage::child_opened) || opened.status || (opened.identity != 1u))
            {
                return false;
            }
        }
        borrowed.store(true, std::memory_order_release);
        while (!release.load(std::memory_order_acquire)) std::this_thread::yield();
        // Native thread finishes its final dispatch and returns without publishing a grant return or acknowledgement.
        bool resolved = grant.view->resolve(grant.view->instance, "vkDestroyInstance") != nullptr;
        if (m_device)
        {
            const auto* const access = static_cast<const SDeviceAccess*>(device.descriptor);
            resolved &= access->resolve(access->device, "vkDestroyDevice") != nullptr;
        }
        return resolved;
    }
    bool close() noexcept
    {
        m_owner.lost(m_link);
        bool more{};
        return m_owner.local_quiescent(m_link) && m_owner.service_local(more) && m_owner.pending() && driver().live &&
            (!m_device || ((device_tests::created_devices() == 1u) && !device_tests::destroyed_devices()));
    }
    bool retired(const connections::SToken actual) noexcept
    {
        bool more{};
        const rendering::SWorkerLink notice{ actual, m_link.local, m_link.remote };
        if (!m_owner.retired(notice)) return false;
        for (unsigned step = 0u; step < 16u; ++step)
        {
            if (!m_owner.service_local(more)) return false;
            if (!m_owner.pending()) break;
        }
        return !m_owner.pending() && !driver().live && (driver().destroys == 1u) && (driver().unloads == 1u) &&
            (!m_device || (device_tests::destroyed_devices() == 1u));
    }
    bool children_unproved() const noexcept { return m_children || m_session || m_compute; }
    bool session_unproved() const noexcept { return m_session; }
    bool compute_unproved() const noexcept { return m_compute; }
    bool retained_after_join(const connections::SToken actual) noexcept
    {
        const rendering::SWorkerLink notice{ actual, m_link.local, m_link.remote };
        if ((!m_children && !m_session && !m_compute) || m_owner.retired(notice))
        {
            return false;
        }
        for (unsigned step = 0u; step < 16u; ++step)
        {
            bool more{};
            if (!m_owner.service_local(more)) return false;
        }
        if (m_compute)
        {
            return m_owner.pending() && audit_tests::terminal_compute_pending(m_owner) && driver().live &&
                !driver().destroys && !driver().unloads && !device_tests::destroyed_devices();
        }
        if (m_session)
        {
            return m_owner.pending() && audit_tests::terminal_session_pending(m_owner) && driver().live &&
                !driver().destroys && !driver().unloads && !device_tests::destroyed_devices();
        }
        return m_owner.pending() && m_owner.pipelines().unresolved_children() && driver().live && !driver().destroys &&
            !driver().unloads && !device_tests::destroyed_devices() && (pipeline_tests::live_native_children() == 3u) &&
            m_native.handles.pipeline && m_native.handles.layout && m_native.handles.render_pass &&
            m_runtime[0].shader.bytes.is_ready() && m_runtime[1].shader.bytes.is_ready();
    }
    std::atomic<bool> requested{}, borrowed{};
private:
    bool publish_device(const modules::CCommunication& wire) noexcept
    {
        if (!m_access || !m_query.begin(*m_access))
        {
            return false;
        }
        for (unsigned step = 0u; !m_query.finished() && (step < 128u); ++step)
        {
            if (!m_query.advance(*m_access)) return false;
        }
        if (!m_query.finished() || !m_query.facts().complete)
        {
            return false;
        }
        m_physical = m_query.take_devices();
        m_selection.link = { m_link.token, m_link.remote, m_link.local };
        m_selection.instance = m_selection.capture = 1u;
        m_selection.owner = 42u;
        m_selection.facts = &m_query.facts();
        m_selection.devices = m_physical.data();
        m_selection.count = static_cast<std::uint32_t>(m_physical.size());
        SDeviceRequest request;
        request.instance = request.capture = request.local = 1u;
        request.owner = m_selection.owner;
        request.selection = EDeviceSelection::current;
        request.purposes = k_purpose_compute;
        SDeviceMessage control;
        control.kind = EDeviceMessage::control;
        control.instance = 1u;
        control.descriptor = &request;
        control.descriptor_size = sizeof(request);
        if (!m_owner.receive(threading::make_pod_message(1, control), false))
        {
            return false;
        }
        for (unsigned step = 0u; step < 128u; ++step)
        {
            if (!m_responses.empty())
            {
                const threading::CErasedPodMsg response = m_responses.front();
                m_responses.erase(m_responses.begin());
                if (!m_owner.receive(response, false))
                {
                    return false;
                }
                if (response.is_payload_a<SDeviceMessage>())
                {
                    break;
                }
            }
            bool more{};
            if (!m_owner.service_local(more) || !m_owner.service(wire, m_link.token, false, m_platform))
            {
                return false;
            }
        }
        if (!m_result || m_pin || !m_responses.empty())
        {
            return false;
        }
        m_preparing = false;
        if (post(this, { modules::SDestination::EKind::connection, {}, m_link.token }, m_instance_grant) != modules::ESubmission::accepted)
        {
            return false;
        }
        SDeviceMessage access;
        access.kind = EDeviceMessage::access;
        access.instance = access.generation = 1u;
        if (!m_owner.receive(threading::make_pod_message(2, access), false) ||
            !m_owner.service(wire, m_link.token, false, m_platform))
        {
            return false;
        }
        if (m_compute)
        {
            return audit_tests::terminal_compute_setup(m_owner, *m_test, m_child_access);
        }
        if (m_session)
        {
            return audit_tests::terminal_session_setup(m_owner, *m_test, m_child_access);
        }
        if (!m_children) return true;
        SPipelineMessage child;
        child.kind = EPipelineMessage::child_open;
        child.instance = child.device = child.identity = 1u;
        if (!m_owner.receive(threading::make_pod_message(3, child), false) ||
            !m_owner.service(wire, m_link.token, false, m_platform) || !m_owner.pipelines().unresolved_children() ||
            !pipeline_tests::runtime_inputs(*m_test, m_runtime))
        {
            return false;
        }
        SPipelineRecipe recipe;
        recipe.colour = VK_FORMAT_B8G8R8A8_SRGB;
        if (!m_native.prepare(m_child_access, recipe, m_runtime[0].shader.view(), m_runtime[1].shader.view()))
        {
            return false;
        }
        m_native.run();
        m_native.destroy_modules();
        return (m_native.result.outcome == EPipelineNative::success) && (pipeline_tests::live_native_children() == 3u);
    }
    bool prepare_response(const threading::CErasedPodMsg& pod) noexcept
    {
        SMessage instance;
        SSelectionMessage selection;
        SDeviceMessage device;
        if (pod.copy_payload_to(instance))
        {
            if ((instance.kind != EMessage::grant) || m_access || !instance.view)
            {
                return false;
            }
            m_instance_grant = pod;
            m_access = instance.view;
            return true;
        }
        if (pod.copy_payload_to(selection))
        {
            if (!selection.valid_layout() || (selection.instance != m_selection.instance) ||
                (selection.owner != m_selection.owner) || (selection.capture != m_selection.capture)) return false;
            if (selection.kind == ESelectionMessage::returned)
            {
                if (!m_pin) return false;
                m_pin = false;
                return true;
            }
            if (m_pin || (selection.kind != ESelectionMessage::request))
            {
                return false;
            }
            m_pin = true;
            selection.kind = ESelectionMessage::grant;
            selection.view = &m_selection;
            selection.view_size = sizeof(m_selection);
            m_responses.push_back(threading::make_pod_message(pod.query_async_slot(), selection));
            return true;
        }
        if (!pod.copy_payload_to(device) || !device.valid_layout() || (device.kind != EDeviceMessage::result) ||
            device.outcome || !device.descriptor || (device.descriptor_size != sizeof(SDeviceResult))) return false;
        const auto* const result = static_cast<const SDeviceResult*>(device.descriptor);
        if ((result->size != sizeof(SDeviceResult)) || (result->version != 1u) || !device_result_valid(*result) ||
            (result->generation != 1u) || !result->cleanup_complete || m_result) return false;
        m_result = true;
        device.kind = EDeviceMessage::result_returned;
        device.descriptor = nullptr;
        device.descriptor_size = 0u;
        m_responses.push_back(threading::make_pod_message(pod.query_async_slot(), device));
        return true;
    }
    static modules::ESubmission MV_STD_ABI_CALL post(void* const cookie, const modules::SDestination& dest,
        const threading::CErasedPodMsg& pod) noexcept
    {
        CTerminalGrant& self = *static_cast<CTerminalGrant*>(cookie);
        const auto& route = *self.m_route;
        if (self.m_preparing)
        {
            return self.prepare_response(pod) ? modules::ESubmission::accepted : modules::ESubmission::invalid;
        }
        if (self.m_children || self.m_session || self.m_compute)
        {
            SDeviceMessage grant;
            if (pod.copy_payload_to(grant) && (grant.kind == EDeviceMessage::grant) && grant.descriptor)
            {
                self.m_child_access = *static_cast<const SDeviceAccess*>(grant.descriptor);
            }
        }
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
    const bool m_device, m_children, m_session, m_compute;
    tests::TTestContext* const m_test;
    SDeviceAccess m_child_access;
    CPipelineNativeJob m_native;
    shader::CShaderCompileReport m_runtime[2];
    bool m_preparing{}, m_pin{}, m_result{};
    const SAccess* m_access{};
    threading::CErasedPodMsg m_instance_grant;
    CAuditQuery m_query;
    TPodVector<VkPhysicalDevice> m_physical;
    SSelectionView m_selection;
    std::vector<threading::CErasedPodMsg> m_responses;
    static constexpr modules::SCommunicationV1 m_facade{ &post };
};

}   //  namespace vulkan_tests
