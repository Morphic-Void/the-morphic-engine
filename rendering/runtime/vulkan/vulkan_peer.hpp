
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_peer.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    06 Dec 26
//
//  Owner control and RenderPrep's protected Vulkan instance conversation.

#pragma once

#include "runtime/vulkan/vulkan_instance.hpp"
#include "runtime/worker_link.hpp"
#include "runtime/platform_dependency.hpp"
#include "runtime/vulkan/audit/vulkan_audit_capture.hpp"
#include "runtime/vulkan/baseline/vulkan_baseline.hpp"
#include "runtime/vulkan/device/vulkan_device_peer.hpp"
#include "runtime/vulkan/vulkan_qualification.hpp"
#include "containers/TInstance.hpp"

namespace rendering { class CRenderPrep; }

namespace rendering::vulkan
{

class COwnerPeer : public SPodPeerLifetime
{
public:
    explicit COwnerPeer(const modules::SExecutionContext& context) noexcept
        : m_devices{ *this, *context.communication }, m_loader{ native_loader() } {}
    explicit COwnerPeer(const SLoader& loader, const modules::CCommunication communication = {}) noexcept
        : m_devices{ *this, communication }, m_loader{ loader } {}
    COwnerPeer(const COwnerPeer&) = delete;
    COwnerPeer& operator=(const COwnerPeer&) = delete;
    ~COwnerPeer() noexcept;
    void activate(const SWorkerLink& link) noexcept { m_link = link; }
    void close() noexcept;
    void lost(const SWorkerLink& link) noexcept;
    bool local_quiescent(const SWorkerLink& link) const noexcept;
    bool retired(const SWorkerLink& link) noexcept;
    bool pending() const noexcept;
    bool receive(const threading::CErasedPodMsg& pod, const bool peer_closed) noexcept;
    bool service_local(bool& continuation) noexcept;
    bool service(const modules::CCommunication& communication, const connections::SToken token, const bool,
        CPlatformDependency&) noexcept;

    // A caller reserves the terminal result by admitting one operation; take_result releases it.
    EOutcome begin(const EControl operation, const std::uint64_t expected, const SConfig config) noexcept;
    bool take_result(SMessage& result) noexcept;
    SMessage context_status() const noexcept;
    const SObservations* last_probe() const noexcept;
    void cancel() noexcept;
    bool host(const threading::CErasedPodMsg& message, bool& handled) noexcept { return m_devices.host(message, handled); }
    CPipelineConsumer& pipelines() noexcept { return m_devices.pipelines(); }
    std::uint64_t next_wake() const noexcept { return m_devices.next_wake(); }
    void invocation_budget(const std::uint64_t duration) noexcept;

private:
    friend class CDeviceOwner;
    friend class CPipelineConsumer;
    friend class CSessionOwner;
    friend class CComputeOwner;
    friend struct SDevicePeerTestAccess;
    CDeviceOwner m_devices;
    std::uint64_t m_invocation_deadline{ UINT64_MAX };
    enum class EPhase { idle, preflight, drain, create, created, discard, result };
    bool reclaim(TInstance<CInstance>& instance) noexcept;
    bool discard_candidate(const EOutcome outcome) noexcept;
    void finish(const EOutcome outcome) noexcept;
    bool accept_access(const std::int32_t slot, const std::uint64_t generation) noexcept;
    const SLoader& m_loader;
    SWorkerLink m_link;
    TInstance<CInstance> m_active, m_candidate;
    SObservations m_last_probe;
    bool m_have_last_probe{};
    std::uint64_t m_generation{}, m_next_generation{}, m_next_grant{}, m_grant{}, m_previous{};
    EPhase m_phase{};
    EControl m_operation{};
    SMessage m_result, m_grant_reply, m_busy_reply;
    std::int32_t m_busy_slot{ -1 };
    std::int32_t m_control_slot{ -1 }, m_grant_slot{ -1 }, m_last_request{ -1 }, m_late_cancel_slot{ -1 };
    bool m_cancel_seen{};
    bool m_grant_output{}, m_exposed{}, m_closing_sent{}, m_cancelled{}, m_committed{}, m_closed{}, m_lost{};
};

class CPrepPeer final : public SPodPeerLifetime
{
public:
    explicit CPrepPeer(const modules::SExecutionContext& context) noexcept
        : m_devices{ *this }, m_pipelines{ *this, context.batch }, m_session{ *this },
          m_audit{ context }, m_baseline{ context, m_audit }, m_qualification{ *this, *context.communication } {}
    void bind(CRenderPrep& domain) noexcept;
    using SPodPeerLifetime::bind;
    CPrepPeer(const CPrepPeer&) = delete;
    CPrepPeer& operator=(const CPrepPeer&) = delete;
    std::uint64_t next_wake() const noexcept { return m_qualification.next_wake(); }
    void invocation_budget(const std::uint64_t duration) noexcept;
    void activate(const SWorkerLink& link) noexcept { m_link = link; }
    void close() noexcept;
    void lost(const SWorkerLink& link) noexcept;
    bool local_quiescent(const SWorkerLink& link) const noexcept;
    bool retired(const SWorkerLink& link) noexcept;
    bool pending() const noexcept;
    bool receive(const threading::CErasedPodMsg& pod, const bool peer_closed) noexcept;
    bool service_local(bool& continuation) noexcept;
    bool service(const modules::CCommunication& communication, const connections::SToken token, const bool,
        CPlatformDependency&) noexcept;
    bool handle_external(const connections::SToken token, const threading::CErasedPodMsg& message, bool& handled) noexcept
    {
        return m_qualification.handle_external(token, message, handled);
    }
    bool external_pending(const connections::SToken token) const noexcept
    {
        return m_qualification.external_pending(token);
    }
    EOutcome control(const EControl operation, const std::uint64_t expected, const SConfig config) noexcept;
    bool cancel_control() noexcept;
    bool take_result(SMessage& result) noexcept;
    EOutcome request_access(const std::uint64_t generation) noexcept;
    // Runs synchronously on RenderPrep. The callback must drop derived views before returning.
    using FQuery = bool (*)(void* const, const SAccess&) noexcept;
    bool query(const FQuery call, void* const user) noexcept;
    void return_access() noexcept;
    CAuditCapture& audit() noexcept { return m_audit; }
    CBaseline& baseline() noexcept { return m_baseline; }
    CDevicePrep& devices() noexcept { return m_devices; }
    CPipelinePrep& pipelines() noexcept { return m_pipelines; }
    CSessionPrep& session() noexcept { return m_session; }
    CComputePrep& compute() noexcept { return m_compute; }
    bool host(const threading::CErasedPodMsg& message, bool& handled) noexcept
    {
        handled = CAuditCapture::owns_slot(message.query_async_slot()) || CBaseline::owns_slot(message.query_async_slot());
        if (CBaseline::owns_slot(message.query_async_slot()))
        {
            if (!m_closed && m_qualification.delay_save(message))
            {
                return m_qualification.retain_save(message);
            }
            return m_baseline.host(message);
        }
        return !handled || m_audit.host(message);
    }

private:
    friend class CAuditCapture;
    friend class CDevicePrep;
    friend class CPipelinePrep;
    friend class CSessionPrep;
    friend class CComputePrep;
    friend class CPrepQualification;
    friend struct SBaselineTestAccess;
    CDevicePrep m_devices;
    CPipelinePrep m_pipelines;
    CSessionPrep m_session;
    CComputePrep m_compute{ *this };
    std::uint64_t m_invocation_deadline{ UINT64_MAX };
    enum class EControlPhase { idle, send, waiting, result };

    enum class EAccessPhase { idle, send, waiting, held, returning };
    CAuditCapture m_audit;
    CBaseline m_baseline;
    CPlatformDependency* m_dependency{};
    SWorkerLink m_link;
    const SAccess* m_view{};
    SMessage m_control, m_result;
    std::int64_t m_next_slot{};
    std::int32_t m_control_slot{ -1 }, m_access_slot{ -1 }, m_returned_slot{ -1 };
    std::uint64_t m_generation{}, m_grant{}, m_returned_grant{}, m_returned_generation{};
    EControlPhase m_control_phase{};
    EAccessPhase m_access_phase{};
    bool m_in_call{}, m_close_access{}, m_closing_seen{}, m_late_closing{}, m_closed{}, m_lost{};
    bool m_cancel_requested{}, m_cancel_published{};
    CPrepQualification m_qualification;
};

}   //  namespace rendering::vulkan
