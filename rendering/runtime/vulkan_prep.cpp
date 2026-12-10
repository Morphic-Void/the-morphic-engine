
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
#include "runtime/render_prep.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "framework/communications/module_tests.hpp"
#include "platform/threading/awake_clock.hpp"
#include <cstdlib>
#include <cstdio>
#include <type_traits>

namespace rendering
{

void CRenderPrep::bind(vulkan::CPipelinePrep& pipelines) noexcept
{
    // One construction-time binding lasts through every admitted completion and
    // late publisher. An attempted second binding cannot replace that lifetime.
    MV_ASSERT(!m_pipelines);
    if (m_pipelines) return;
    m_pipelines = &pipelines;
    m_pipeline_complete = [](vulkan::CPipelinePrep& peer, const threading::SBatchResponse response) noexcept
    {
        return peer.complete(response);
    };
}

}   //  namespace rendering

namespace rendering::vulkan
{

void CPrepPeer::invocation_budget(const std::uint64_t duration) noexcept
{
    std::uint64_t now{};
    if (platform::threading::query_awake_nanoseconds(now).code != platform::threading::EWaitError::none)
    {
        m_invocation_deadline = 0u;
        return;
    }
    m_invocation_deadline = (duration > (UINT64_MAX - now)) ? UINT64_MAX : (now + duration);
}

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
    m_audit.invalidate();
    m_view = nullptr;
    if (m_access_phase == EAccessPhase::send) m_access_phase = EAccessPhase::idle;
    if (m_access_phase == EAccessPhase::held) m_access_phase = EAccessPhase::returning;
}

void CPrepPeer::bind(CRenderPrep& domain) noexcept
{
    domain.bind(m_pipelines);
}

void CPrepPeer::close() noexcept
{
    m_closed = true;
    m_session.close();
    m_compute.close();
    m_pipelines.close();
    m_devices.close();
    m_baseline.close();
    m_audit.close();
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
    m_session.lost();
    m_compute.lost();
    m_pipelines.lost();
    m_devices.lost();
    close();
    if (!m_selection_exposed) (void)settle_selection();
}

bool CPrepPeer::local_quiescent(const SWorkerLink& link) const noexcept
{
    return m_lost && m_link.matches(link) && !m_in_call && !m_view && !m_devices.reading() &&
        !m_pipelines.reading() && !m_compute.reading();
}

bool CPrepPeer::retired(const SWorkerLink& link) noexcept
{
    if (!local_quiescent(link)) return false;
    m_compute.retired();
    if (!m_devices.retired()) return false;
    m_session.retired();
    if (!settle_selection()) return false;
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
        (m_test != ETest::idle) || m_reject_client.value || (m_selection_slot >= 0) || m_devices.pending() ||
        m_audit.pending() || m_baseline.pending() || m_pipelines.pending() || m_session.pending() || m_compute.pending();
}

bool CPrepPeer::receive(const threading::CErasedPodMsg& pod, const bool peer_closed) noexcept
{
    if (pod.is_payload_a<SSessionMessage>())
    {
        return m_session.receive(pod);
    }
    if (pod.is_payload_a<SComputeMessage>())
    {
        return m_compute.receive(pod);
    }
    if (pod.is_payload_a<SExecutionGate>())
    {
        return m_session.gate_reply(pod);
    }
    if (pod.is_payload_a<SPipelineMessage>())
    {
        return m_pipelines.receive(pod);
    }
    if (pod.is_payload_a<SDeviceMessage>())
    {
        return m_devices.receive(pod);
    }
    if (pod.is_payload_a<SSelectionMessage>())
    {
        return receive_selection(pod, peer_closed);
    }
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
    CPlatformDependency& dependency) noexcept
{
    m_dependency = &dependency;
    if (!m_devices.service(communication, token)) return false;
    if (!m_session.service(communication, token)) return false;
    if (!m_compute.service(communication, token))
    {
        return false;
    }
    if (!m_pipelines.service(communication, token))
    {
        return false;
    }
    if (!service_selection(communication, token))
    {
        return false;
    }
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
    m_device_test_purposes = m_device_test_initial = 0u;
    m_device_test_transition = m_device_test_closing = false;
    m_device_test_reuse = m_device_test_reused = false;
    m_device_test_original = {};
    m_device_test_grant = 0u;
    m_device_test_selection = EDeviceSelection::automatic;
    m_device_test_reselected = false;
    m_device_test_explicit_uuid = false;
    m_pipeline_test = false;
    m_session_test = false;
    m_compute_test = false;
    m_compute_runs = 0u;
    std::memset(m_device_test_uuid, 0, sizeof(m_device_test_uuid));
#if MV_PLATFORM_WINDOWS
    char device_selection[64]{};
    std::size_t device_length{};
    if (getenv_s(&device_length, device_selection, sizeof(device_selection), "MORPHIC_VULKAN_DEVICE_TEST") != 0)
    {
        return false;
    }
    const bool device_test = device_length != 0u;
#else
    const char* const device_selection = std::getenv("MORPHIC_VULKAN_DEVICE_TEST");
    const bool device_test = device_selection && device_selection[0];
#endif
#if MV_PLATFORM_WINDOWS
    char pipeline_selection[32]{};
    std::size_t pipeline_length{};
    if (getenv_s(&pipeline_length, pipeline_selection, sizeof(pipeline_selection), "MORPHIC_VULKAN_PIPELINE_TEST") != 0)
    {
        return false;
    }
#else
    const char* const pipeline_selection = std::getenv("MORPHIC_VULKAN_PIPELINE_TEST");
#endif
    if (pipeline_selection && pipeline_selection[0])
    {
        m_session_test = std::strcmp(pipeline_selection, "triangle-present") == 0;
        m_pipeline_test = m_session_test || (std::strcmp(pipeline_selection, "triangle") == 0);
        valid &= m_pipeline_test && device_test;
    }
#if MV_PLATFORM_WINDOWS
    char compute_selection[32]{};
    std::size_t compute_length{};
    if (getenv_s(&compute_length, compute_selection, sizeof(compute_selection), "MORPHIC_VULKAN_COMPUTE_TEST") != 0)
    {
        return false;
    }
#else
    const char* const compute_selection = std::getenv("MORPHIC_VULKAN_COMPUTE_TEST");
#endif
    if (compute_selection && compute_selection[0])
    {
        m_compute_test = std::strcmp(compute_selection, "compute-u32") == 0;
        valid &= m_compute_test && !m_pipeline_test && device_test;
        m_pipeline_test = m_compute_test;
    }
    if (device_test)
    {
#if MV_PLATFORM_WINDOWS
        char selected_device[32]{};
        std::size_t selected_length{};
        if (getenv_s(&selected_length, selected_device, sizeof(selected_device), "MORPHIC_VULKAN_DEVICE_SELECTION") != 0)
        {
            return false;
        }
#else
        const char* const selected_device = std::getenv("MORPHIC_VULKAN_DEVICE_SELECTION");
#endif
        if (selected_device && selected_device[0])
        {
            if (std::strcmp(selected_device, "current") == 0) m_device_test_selection = EDeviceSelection::current;
            else if (std::strcmp(selected_device, "uuid") == 0) m_device_test_selection = EDeviceSelection::uuid;
            else valid &= std::strcmp(selected_device, "automatic") == 0;
        }
#if MV_PLATFORM_WINDOWS
        char selected_uuid[33]{};
        std::size_t uuid_length{};
        if (getenv_s(&uuid_length, selected_uuid, sizeof(selected_uuid), "MORPHIC_VULKAN_DEVICE_UUID") != 0)
        {
            return false;
        }
#else
        const char* const selected_uuid = std::getenv("MORPHIC_VULKAN_DEVICE_UUID");
#endif
        if (selected_uuid && selected_uuid[0])
        {
            m_device_test_explicit_uuid = true;
            valid &= (m_device_test_selection == EDeviceSelection::uuid) && (std::strlen(selected_uuid) == (VK_UUID_SIZE << 1u));
            for (std::size_t i = 0u; valid && (i < (VK_UUID_SIZE << 1u)); ++i)
            {
                const char value = selected_uuid[i];
                const unsigned nibble = ((value >= '0') && (value <= '9')) ? static_cast<unsigned>(value - '0') :
                    (((value >= 'a') && (value <= 'f')) ? static_cast<unsigned>((value - 'a') + 10) :
                        (((value >= 'A') && (value <= 'F')) ? static_cast<unsigned>((value - 'A') + 10) : 16u));
                valid &= nibble < 16u;
                if (valid) m_device_test_uuid[i >> 1u] |= static_cast<std::uint8_t>(nibble << ((i & 1u) ? 0u : 4u));
            }
            valid &= nonzero_identity(m_device_test_uuid, sizeof(m_device_test_uuid));
        }
        const char* const purposes[]{ "compute", "graphics", "presentation", "compute-graphics", "compute-presentation" };
        const std::uint32_t masks[]{ k_purpose_compute, k_purpose_graphics, device_purposes(k_purpose_presentation),
            k_purpose_compute | k_purpose_graphics, k_purpose_mask };
        for (std::uint32_t i = 0u; i < std::extent_v<decltype(purposes)>; ++i)
        {
            const std::size_t length = std::strlen(purposes[i]);
            if (std::strncmp(device_selection, purposes[i], length) != 0)
            {
                continue;
            }
            const char* const suffix = device_selection + length;
            const bool transition = std::strcmp(suffix, "-transition") == 0;
            const bool closing = (i == 2u) && (std::strcmp(suffix, "-close") == 0);
            const bool reuse = !(masks[i] & k_purpose_presentation) && (std::strcmp(suffix, "-reuse") == 0);
            if (*suffix && !transition && !closing && !reuse)
            {
                continue;
            }
            m_device_test_purposes = masks[i];
            m_device_test_transition = transition;
            m_device_test_closing = closing;
            m_device_test_reuse = reuse;
            m_device_test_initial = transition ? k_purpose_compute :
                (reuse ? ((masks[i] == k_purpose_compute) ? k_purpose_graphics : k_purpose_compute) : masks[i]);
            break;
        }
        if (m_pipeline_test)
        {
            valid &= !m_device_test_transition && !m_device_test_closing && !m_device_test_reuse &&
                (m_compute_test ? (m_device_test_purposes == k_purpose_compute) :
                    ((m_device_test_purposes == k_purpose_graphics) ||
                        (m_device_test_purposes == device_purposes(k_purpose_presentation))));
        }
        m_test_ok = valid && m_device_test_purposes && (control(EControl::ensure, 0u, config) == EOutcome::success);
        m_test = m_test_ok ? ETest::ensuring : ETest::replying;
        return true;
    }
    bool audit{};
#if MV_PLATFORM_WINDOWS
    char audit_selection[32]{};
    std::size_t audit_length{};
    if (getenv_s(&audit_length, audit_selection, sizeof(audit_selection), "MORPHIC_VULKAN_AUDIT_TEST") != 0)
    {
        return false;
    }
    audit = audit_length && (std::strcmp(audit_selection, "capture") == 0);
#else
    const char* const audit_selection = std::getenv("MORPHIC_VULKAN_AUDIT_TEST");
    audit = audit_selection && (std::strcmp(audit_selection, "capture") == 0);
#endif
    m_audit_stop = 0u;
    m_hold_audit = false;
    m_audit_platform_ready = false;
    m_audit_cancel_ready_ns = 0u;
    if (audit_selection)
    {
        if (std::strcmp(audit_selection, "stop-query") == 0) m_audit_stop = 1u;
        else if (std::strcmp(audit_selection, "stop-platform") == 0) m_audit_stop = 2u;
        else if (std::strcmp(audit_selection, "stop-schema") == 0) m_audit_stop = 3u;
        else if (std::strcmp(audit_selection, "stop-cancel") == 0) m_audit_stop = 4u;
    }
    const bool baseline_refresh = audit_selection && (std::strcmp(audit_selection, "baseline-refresh") == 0);
    m_baseline_save_stop = audit_selection && (std::strcmp(audit_selection, "baseline-stop") == 0);
    const bool baseline = m_baseline_save_stop || baseline_refresh || (audit_selection && ((std::strcmp(audit_selection, "baseline") == 0) ||
        (std::strcmp(audit_selection, "baseline-reload") == 0)));
    if (baseline)
    {
        m_baseline_reload = baseline_refresh || (std::strcmp(audit_selection, "baseline-reload") == 0);
        m_baseline_load_checked = false;
        m_audit_test_config = config;
        m_audit_test_request = 1u;
        m_test_ok = valid && m_baseline.configure(CStringView{ "state:/baseline-integration.bsd" }) &&
            (m_baseline.check({ m_audit_test_request, config, baseline_refresh ? EDisplayMode::refresh : EDisplayMode::current }) == EAuditOutcome::success);
        m_test = m_test_ok ? (baseline_refresh ? ETest::baseline_refresh : ETest::baseline_current) : ETest::replying;
        return true;
    }
    audit |= m_audit_stop != 0u;
    if (audit)
    {
        m_audit_test_config = config;
        m_audit_test_request = 1u;
        const EDisplayMode display = ((m_audit_stop == 2u) || (m_audit_stop == 4u)) ? EDisplayMode::current :
            (m_audit_stop ? EDisplayMode::none : EDisplayMode::current);
        m_test_ok = valid && (m_audit.capture({ 1u, config, display }) == EAuditOutcome::success);
        m_test = m_test_ok ? (m_audit_stop ? ETest::auditing_shutdown : ETest::auditing_current) : ETest::replying;
        return true;
    }
    m_test_ok = valid && (control(EControl::ensure, 0u, config) == EOutcome::success);
    m_test = m_test_ok ? ETest::ensuring : ETest::replying;
    return true;
}

static bool write_audit_fixture_bytes(const char* const name, const CByteConstView bytes) noexcept
{
    FILE* file{};
#if MV_PLATFORM_WINDOWS
    (void)fopen_s(&file, name, "wb");
#else
    file = std::fopen(name, "wb");
#endif
    if (!file) return false;
    const bool written = std::fwrite(bytes.data(), 1u, bytes.size(), file) == bytes.size();
    const bool closed = std::fclose(file) == 0;
    return written && closed;
}

static bool write_audit_fixture(const char* const name, const CDocumentWriteResult& inspection) noexcept
{
    return inspection.report.succeeded() && write_audit_fixture_bytes(name,
        { inspection.output.data(), inspection.report.logical_text_byte_size, 1u });
}

static bool device_fixture_query(void*, const SDeviceAccess& access) noexcept
{
    const bool resolved = access.resolve(access.device, "vkCreateShaderModule") != nullptr;
    MV_LOG(info, "Vulkan device protected dispatch instance {} device {} resolved {} purposes {}", access.instance,
        access.generation, resolved, access.enabled.purposes);
    return resolved;
}

// Explicit RunTests fixture only. Startup never reads a pipeline source bundle.
static bool pipeline_fixture_sources(CBakedDocumentBlock& sources, const bool compute = false) noexcept
{
    FILE* file{};
    const char* const path = compute ? "stage1c1-compute.bundle" : "stage1b2-triangle.bundle";
#if MV_PLATFORM_WINDOWS
    (void)fopen_s(&file, path, "rb");
#else
    file = std::fopen(path, "rb");
#endif
    if (!file) return false;
    const bool seek = std::fseek(file, 0, SEEK_END) == 0;
    const long length = seek ? std::ftell(file) : -1;
    CByteBuffer bytes;
    bool read = (length > 0) && (length <= 1048576) && (std::fseek(file, 0, SEEK_SET) == 0) &&
        bytes.reallocate(static_cast<std::size_t>(length), static_cast<std::size_t>(length), bundle::k_alignment);
    if (read)
    {
        read = (std::fread(bytes.data(), 1u, bytes.size(), file) == bytes.size()) && !std::ferror(file);
    }
    const bool closed = std::fclose(file) == 0;
    return read && closed && sources.adopt_buffer(std::move(bytes));
}

static bool pipeline_fixture_artifacts(const SPipelineResult& result) noexcept
{
    static constexpr const char* original_names[]{ "pipeline-vertex-original.spv", "pipeline-fragment-original.spv" };
    static constexpr const char* runtime_names[]{ "pipeline-vertex-runtime.spv", "pipeline-fragment-runtime.spv" };
    static constexpr const char* reflection_names[]{ "pipeline-vertex-reflection.json", "pipeline-fragment-reflection.json" };
    static constexpr const char* derived_names[]{ "pipeline-vertex-runtime-reflection.json", "pipeline-fragment-runtime-reflection.json" };
    bool written = true;
    const bool compute = result.kind == EPipelineKind::compute_u32;
    for (std::uint32_t i = 0u; i < (compute ? 1u : 2u); ++i)
    {
        const SPipelineDerivation& stage = result.derivation[i];
        const char* const original_name = compute ? "pipeline-compute-original.spv" : original_names[i];
        const char* const runtime_name = compute ? "pipeline-compute-runtime.spv" : runtime_names[i];
        const char* const reflection_name = compute ? "pipeline-compute-reflection.json" : reflection_names[i];
        const char* const derived_name = compute ? "pipeline-compute-runtime-reflection.json" : derived_names[i];
        MV_LOG(info, "Vulkan pipeline artifact stage {} original {} runtime {} words {} {} removed {} {}", i,
            stage.original_hash, stage.runtime_hash, stage.original_words, stage.runtime_words,
            stage.removed_annotations, stage.removed_extensions);
        written &= write_audit_fixture_bytes(original_name, result.original[i].compilation.shader.view());
        written &= write_audit_fixture_bytes(runtime_name, result.runtime[i].shader.view());
        const schema::CSchema* const reflected = result.original[i].reflection.schema();
        CBakedDocumentBlock document;
        schema::SSchemaDiagnostic diagnostic;
        written &= reflected && reflected->save(document, diagnostic) &&
            write_audit_fixture(reflection_name, document_writer::write(document.document()));
        shader_reflection::CResult runtime_reflection;
        shader_reflection::SLimits limits;
        limits.artifact_bytes = k_pipeline_artifact_bytes;
        const bool derived = shader_reflection::reflect({ &result.runtime[i],
            CStringView{ compute ? "stage1c1-runtime" : "stage1b2-runtime" } }, limits,
            runtime_reflection) == shader_reflection::EStatus::success;
        document = {};
        written &= derived && runtime_reflection.schema() && runtime_reflection.schema()->save(document, diagnostic) &&
            write_audit_fixture(derived_name, document_writer::write(document.document()));
    }
    return written;
}

static bool compute_fixture_report(const SComputeReport& report, const std::uint32_t ordinal) noexcept
{
    char binary[40]{}, json[40]{};
    if ((std::snprintf(binary, sizeof(binary), "compute-result-%u.bin", ordinal) <= 0) ||
        (std::snprintf(json, sizeof(json), "compute-result-%u.json", ordinal) <= 0))
    {
        return false;
    }
    bool written = write_audit_fixture_bytes(binary,
        { reinterpret_cast<const std::uint8_t*>(&report), sizeof(report) });
    FILE* file{};
#if MV_PLATFORM_WINDOWS
    (void)fopen_s(&file, json, "wb");
#else
    file = std::fopen(json, "wb");
#endif
    if (!file) return false;
    written &= std::fprintf(file,
        "{\"operation\":%llu,\"resource\":%llu,\"device_grant\":%llu,"
        "\"outcome\":%u,\"execution_outcome\":%u,\"family\":%u,"
        "\"submissions\":%llu,\"completions\":%llu,\"buffer_use_quiescent\":%u,"
        "\"execution_cleanup_complete\":%u,\"allocation_bytes\":%llu,\"alignment\":%llu,"
        "\"type_bits\":%u,\"memory_type\":%u,\"memory_flags\":%u,\"memory_heap\":%u,"
        "\"atom_bytes\":%llu,\"coherent\":%u,\"dedicated_required\":%u,"
        "\"dedicated_preferred\":%u,\"first_call\":%u,\"first_native\":%d,"
        "\"values_valid\":%u,\"checked\":%u,\"mismatches\":%u,\"first_mismatch\":%u,"
        "\"first_expected\":%u,\"first_actual\":%u,\"readback_attempted\":%u,"
        "\"verification_passed\":%u,\"buffer_returned\":%u,\"cleanup_complete\":%u,\"uuid\":\"",
        static_cast<unsigned long long>(report.operation), static_cast<unsigned long long>(report.resource),
        static_cast<unsigned long long>(report.device_grant), static_cast<unsigned>(report.outcome),
        static_cast<unsigned>(report.execution.outcome), report.execution.family,
        static_cast<unsigned long long>(report.execution.submissions),
        static_cast<unsigned long long>(report.execution.completions), report.execution.buffer_use_quiescent,
        report.execution.execution_cleanup_complete, static_cast<unsigned long long>(report.allocation_bytes),
        static_cast<unsigned long long>(report.alignment), report.memory_type_bits, report.memory_type,
        report.memory_flags, report.memory_heap, static_cast<unsigned long long>(report.atom_bytes),
        report.memory_coherent, report.dedicated_required, report.dedicated_preferred,
        static_cast<unsigned>(report.first_call), static_cast<int>(report.first_native),
        report.values_valid, report.checked, report.mismatches, report.first_mismatch,
        report.first_expected, report.first_actual, report.readback_attempted,
        report.verification_passed, report.buffer_returned, report.cleanup_complete) > 0;
    for (const std::uint8_t byte : report.selected.uuid) written &= std::fprintf(file, "%02x", byte) == 2;
    written &= std::fprintf(file, "\",\"values\":[") > 0;
    for (std::uint32_t i = 0u; i < 256u; ++i)
    {
        written &= std::fprintf(file, "%s%u", i ? "," : "", report.values[i]) > 0;
    }
    written &= std::fprintf(file, "]}\n") > 0;
    written &= std::fclose(file) == 0;
    return written;
}

static bool device_fixture_copy(void* const stored, const SDeviceAccess& access) noexcept
{
    std::memcpy(stored, &access, sizeof(access));
    return true;
}

static bool device_fixture_unchanged(void* const stored, const SDeviceAccess& access) noexcept
{
    return std::memcmp(stored, &access, sizeof(access)) == 0;
}

static void device_fixture_result(const SDeviceResult& result) noexcept
{
    MV_LOG(info, "Vulkan device fixture outcome {} instance {} device {} previous {} old retired {} cleanup {} purposes {} candidates {}",
        static_cast<unsigned>(result.failure.outcome), result.instance, result.generation, result.previous, result.old_retired,
        result.cleanup_complete, result.enabled.purposes, result.candidate_count);
    MV_LOG(info, "Vulkan device fixture selection owner {} capture {} local {} api {} maintenance {}",
        result.selected.owner, result.selected.capture, result.selected.local, result.enabled.api,
        static_cast<unsigned>(result.enabled.maintenance));
    MV_LOG(info, "Vulkan device fixture queues count {} graphics {} present {} compute {}",
        result.enabled.queues.count, result.enabled.queues.graphics,
        result.enabled.queues.present, result.enabled.queues.compute);
    MV_LOG(info, "Vulkan device fixture surface provider {} window {} surface {} observation {}",
        result.provider, result.window, result.surface, result.observation);
    MV_LOG(info, "Vulkan device fixture configuration format {} colour {} mode {} width {} height {} pending {}",
        static_cast<unsigned>(result.configuration.format.format),
        static_cast<unsigned>(result.configuration.format.colorSpace), static_cast<unsigned>(result.configuration.mode),
        result.configuration.extent.width, result.configuration.extent.height, result.drawable_pending);
    std::uint32_t uuid[4]{}, luid[2]{};
    for (std::uint32_t i = 0u; i < VK_UUID_SIZE; ++i)
    {
        uuid[i >> 2u] = (uuid[i >> 2u] << 8u) | result.selected.uuid[i];
    }
    for (std::uint32_t i = 0u; i < VK_LUID_SIZE; ++i)
    {
        luid[i >> 2u] = (luid[i >> 2u] << 8u) | result.selected.luid[i];
    }
    MV_LOG(info, "Vulkan device fixture UUID words {} {} {} {}", uuid[0], uuid[1], uuid[2], uuid[3]);
    MV_LOG(info, "Vulkan device fixture LUID words {} {} valid {} nodes {}", luid[0], luid[1], result.selected.luid_valid, result.selected.node_mask);
    MV_LOG(info, "Vulkan device fixture enabled maintenance feature {} queue families {} {} {}",
        result.enabled.swapchain_maintenance, result.enabled.queues.families[0], result.enabled.queues.families[1], result.enabled.queues.families[2]);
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
            if (m_device_test_purposes)
            {
                SDeviceRequest request;
                request.instance = result.generation;
                request.purposes = m_device_test_initial;
                if (m_device_test_explicit_uuid)
                {
                    request.selection = EDeviceSelection::uuid;
                    std::memcpy(request.uuid, m_device_test_uuid, VK_UUID_SIZE);
                }
                m_generation = result.generation;
                m_device_test_generation = m_device_test_previous = 0u;
                m_test_ok = (result.outcome == EOutcome::success) &&
                    (m_devices.control(EControl::ensure, request) == EDeviceOutcome::success);
                m_test = m_test_ok ? ETest::device_ensure : ETest::replying;
                continuation = true;
                break;
            }
            m_test_ok = (result.outcome == EOutcome::success) &&
                (request_access(result.generation) == EOutcome::success);
            m_test = m_test_ok ? ETest::acquiring : ETest::replying;
            continuation = true;
            break;
        }
        case ETest::device_ensure:
        case ETest::device_transition:
        {
            SDeviceResult device;
            if (!m_devices.take_result(device)) break;
            device_fixture_result(device);
            const std::uint32_t expected = (m_test == ETest::device_ensure) ? m_device_test_initial : m_device_test_purposes;
            m_test_ok &= (device.failure.outcome == EDeviceOutcome::success) && device.generation && device.cleanup_complete &&
                (device.enabled.purposes == expected);
            if (m_test == ETest::device_transition)
            {
                m_test_ok &= device.old_retired && (device.previous == m_device_test_previous) &&
                    (device.generation > m_device_test_previous);
            }
            m_device_test_generation = device.generation;
            if (m_test_ok && !m_device_test_transition && (m_device_test_reuse || (m_device_test_selection != EDeviceSelection::automatic)))
            {
                m_device_test_reselect = {};
                m_device_test_reselect.instance = device.instance;
                m_device_test_reselect.device = device.generation;
                m_device_test_reselect.purposes = m_device_test_purposes;
                m_device_test_reselect.selection = m_device_test_selection;
                if (m_device_test_selection == EDeviceSelection::current)
                {
                    m_device_test_reselect.owner = device.selected.owner;
                    m_device_test_reselect.capture = device.selected.capture;
                    m_device_test_reselect.local = device.selected.local;
                }
                else if (m_device_test_selection == EDeviceSelection::uuid)
                {
                    std::memcpy(m_device_test_reselect.uuid, device.selected.uuid, VK_UUID_SIZE);
                }
            }
            if (m_test_ok) m_test_ok &= m_devices.request_access(device.instance, device.generation) == EDeviceOutcome::success;
            m_test = m_test_ok ? ETest::device_access : ETest::using_access;
            if (!m_test_ok) return_access();
            continuation = true;
            break;
        }
        case ETest::device_access:
        {
            if (m_devices.m_access_phase == CDevicePrep::EAccessPhase::held)
            {
                if (m_devices.m_control_phase != CDevicePrep::EControlPhase::idle)
                {
                    break;
                }
                m_test_ok &= m_devices.query(&device_fixture_query, nullptr);
                if (m_test_ok && m_pipeline_test)
                {
                    CBakedDocumentBlock sources;
                    SDeviceRequest request;
                    request.instance = m_generation;
                    request.device = m_device_test_generation;
                    request.purposes = m_device_test_purposes;
                    if (m_device_test_selection == EDeviceSelection::uuid)
                    {
                        request.selection = EDeviceSelection::uuid;
                        std::memcpy(request.uuid, m_device_test_reselect.uuid, VK_UUID_SIZE);
                    }
                    const bool loaded = pipeline_fixture_sources(sources, m_compute_test);
                    const EPipelineOutcome prepared = loaded ? m_pipelines.prepare(1u, request, std::move(sources),
                        m_compute_test ? EPipelineKind::compute_u32 : EPipelineKind::graphics_triangle) :
                        EPipelineOutcome::invalid_request;
                    MV_LOG(info, "Vulkan pipeline fixture input loaded {} preparation {}", loaded, static_cast<unsigned>(prepared));
                    m_test_ok &= loaded && (prepared == EPipelineOutcome::success);
                    m_test = m_test_ok ? ETest::pipeline_prepare : ETest::device_return;
                    if (!m_test_ok) m_devices.return_access();
                }
                else if (m_test_ok && m_device_test_transition)
                {
                    m_device_test_transition = false;
                    m_device_test_previous = m_device_test_generation;
                    SDeviceRequest request;
                    request.instance = m_generation;
                    request.device = m_device_test_generation;
                    request.purposes = m_device_test_purposes;
                    if (m_device_test_explicit_uuid)
                    {
                        request.selection = EDeviceSelection::uuid;
                        std::memcpy(request.uuid, m_device_test_uuid, VK_UUID_SIZE);
                    }
                    m_test_ok &= m_devices.control(EControl::transition, request) == EDeviceOutcome::success;
                    m_test = m_test_ok ? ETest::device_transition : ETest::device_return;
                }
                else if (m_test_ok && m_device_test_reuse && !m_device_test_reused)
                {
                    m_test_ok &= m_devices.query(&device_fixture_copy, &m_device_test_original);
                    m_device_test_grant = m_devices.m_grant;
                    MV_LOG(info, "Vulkan device fixture reuse request purposes {} instance {} device {} grant {}",
                        m_device_test_purposes, m_generation, m_device_test_generation, m_device_test_grant);
                    m_test_ok &= m_devices.control(EControl::ensure, m_device_test_reselect) == EDeviceOutcome::success;
                    m_device_test_reused = true;
                    m_test = m_test_ok ? ETest::device_reuse : ETest::device_return;
                    if (!m_test_ok)
                    {
                        m_device_test_original = {};
                        m_devices.return_access();
                    }
                }
                else if (m_test_ok && !m_device_test_reuse && !m_device_test_reselected &&
                    (m_device_test_selection != EDeviceSelection::automatic))
                {
                    MV_LOG(info, "Vulkan device fixture explicit selection {} instance {} device {} owner {} capture {} local {}",
                        static_cast<unsigned>(m_device_test_selection), m_generation, m_device_test_generation,
                        m_device_test_reselect.owner, m_device_test_reselect.capture, m_device_test_reselect.local);
                    m_test_ok &= m_devices.control(EControl::ensure, m_device_test_reselect) == EDeviceOutcome::success;
                    m_device_test_reselected = true;
                    m_test = m_test_ok ? ETest::device_reselect : ETest::device_return;
                    if (!m_test_ok) m_devices.return_access();
                }
                else if (m_test_ok && m_device_test_closing)
                {
                    MV_LOG(info, "Vulkan device fixture awaiting ordinary close instance {} device {}", m_generation, m_device_test_generation);
                    static constexpr std::uint8_t ready[]{ 'r', 'e', 'a', 'd', 'y', '\n' };
                    m_test_ok &= write_audit_fixture_bytes("vulkan-device-close.ready", { ready, sizeof(ready) });
                    m_test = m_test_ok ? ETest::device_close : ETest::device_return;
                    if (!m_test_ok) m_devices.return_access();
                }
                else
                {
                    m_devices.return_access();
                    m_test = ETest::device_return;
                }
                continuation = true;
            }
            else if (m_devices.m_access_phase == CDevicePrep::EAccessPhase::idle)
            {
                m_test_ok = false;
                return_access();
                m_test = ETest::using_access;
                continuation = true;
            }
            break;
        }
        case ETest::device_reuse:
        {
            SDeviceResult device;
            if (!m_devices.take_result(device)) break;
            device_fixture_result(device);
            const bool unchanged = m_devices.query(&device_fixture_unchanged, &m_device_test_original) &&
                (m_devices.m_grant == m_device_test_grant);
            m_device_test_original = {};
            m_test_ok &= unchanged && (device.failure.outcome == EDeviceOutcome::success) && device.cleanup_complete &&
                !device.old_retired && (device.generation == m_device_test_generation) &&
                (device.previous == m_device_test_generation) && (device.enabled.purposes == m_device_test_initial);
            MV_LOG(info, "Vulkan device fixture reuse unchanged {} instance {} device {} grant {} requested {}",
                unchanged, m_generation, device.generation, m_devices.m_grant, m_device_test_purposes);
            m_test = m_test_ok ? ETest::device_access : ETest::device_return;
            if (!m_test_ok) m_devices.return_access();
            continuation = true;
            break;
        }
        case ETest::device_reselect:
        {
            SDeviceResult device;
            if (!m_devices.take_result(device)) break;
            device_fixture_result(device);
            m_test_ok &= (device.failure.outcome == EDeviceOutcome::success) && device.cleanup_complete && !device.old_retired &&
                (device.generation == m_device_test_generation) && (device.previous == m_device_test_generation) &&
                (device.enabled.purposes == m_device_test_purposes);
            if (m_test_ok && (m_device_test_selection == EDeviceSelection::uuid) &&
                (m_device_test_reselect.selection == EDeviceSelection::uuid))
            {
                m_device_test_reselect.selection = EDeviceSelection::current;
                std::memset(m_device_test_reselect.uuid, 0, VK_UUID_SIZE);
                m_device_test_reselect.owner = device.selected.owner;
                m_device_test_reselect.capture = device.selected.capture;
                m_device_test_reselect.local = device.selected.local;
                MV_LOG(info, "Vulkan device fixture UUID follow-up current instance {} device {} owner {} capture {} local {}",
                    device.instance, device.generation, device.selected.owner, device.selected.capture, device.selected.local);
                //  Service the previous result return before admitting another
                //  control. Keep the existing preparation grant throughout.
                m_device_test_selection = EDeviceSelection::current;
                m_device_test_reselected = false;
                m_test = ETest::device_access;
                continuation = true;
                break;
            }
            m_test_ok &= (device.selected.owner == m_device_test_reselect.owner) &&
                (device.selected.capture == m_device_test_reselect.capture) && (device.selected.local == m_device_test_reselect.local);
            m_test = m_test_ok ? ETest::device_access : ETest::device_return;
            if (!m_test_ok) m_devices.return_access();
            continuation = true;
            break;
        }
        case ETest::device_close:
        {
            if (m_devices.m_access_phase != CDevicePrep::EAccessPhase::idle)
            {
                break;
            }
            SDeviceRequest request;
            request.instance = m_generation;
            m_test_ok &= m_devices.control(EControl::status, request) == EDeviceOutcome::success;
            m_test = m_test_ok ? ETest::device_retire : ETest::using_access;
            continuation = true;
            break;
        }
        case ETest::pipeline_prepare:
        {
            SPipelineResult result;
            if (!m_pipelines.take_result(result)) break;
            MV_LOG(info, "Vulkan pipeline terminal correlation {} resource {} epoch {} outcome {} created {} accepted {} native {} calls {}",
                result.correlation, result.resource, result.epoch, static_cast<unsigned>(result.outcome), result.created,
                result.accepted, static_cast<unsigned>(result.native.outcome), result.native.calls);
            if (m_compute_test && (result.outcome != EPipelineOutcome::success))
            {
                MV_LOG(error, "Vulkan compute physical diagnostic outcome {} word {} field {} expected {} actual {} stage {}",
                    static_cast<unsigned>(result.artifact.outcome), result.artifact.word, result.artifact.field,
                    result.artifact.expected, result.artifact.actual, result.artifact.stage);
                (void)write_audit_fixture_bytes("pipeline-compute-rejected.spv", result.original[0].compilation.shader.view());
            }
            m_test_ok &= (result.outcome == EPipelineOutcome::success) && result.created && result.accepted &&
                (result.native.outcome == EPipelineNative::success) &&
                (result.native.calls == (m_compute_test ? 4u : 5u));
            if (m_test_ok) m_test_ok &= pipeline_fixture_artifacts(result);
            if (m_test_ok && m_compute_test)
            {
                m_compute_resource = result.resource;
                m_test = ETest::compute_start;
                continuation = true;
                break;
            }
            if (m_test_ok && m_session_test)
            {
                m_session_resource = result.resource;
                SDeviceRequest request;
                request.instance = m_generation;
                request.device = m_device_test_generation;
                request.purposes = k_purpose_graphics | k_purpose_presentation;
                const ESessionOutcome outcome = m_session.start(result.resource, request, 600u);
                m_test_ok &= outcome == ESessionOutcome::success;
                if (m_test_ok)
                {
                    m_test = ETest::session_run;
                    continuation = true;
                    break;
                }
            }
            if (result.accepted)
            {
                m_test_ok &= m_pipelines.withdraw(result.resource) == EPipelineOutcome::success;
            }
            m_test = ETest::pipeline_return;
            continuation = true;
            break;
        }
        case ETest::pipeline_return:
        {
            if (m_pipelines.pending()) break;
            MV_LOG(info, "Vulkan pipeline fixture settled instance {} device {}", m_generation, m_device_test_generation);
            m_devices.return_access();
            m_test = ETest::device_return;
            continuation = true;
            break;
        }
        case ETest::session_run:
        {
            if (m_closed)
            {
                // Closure discards local session results. The scalar fixture
                // reply must settle independently of native and remote duties.
                m_test_ok = false;
                m_test = ETest::replying;
                continuation = true;
                break;
            }
            SSessionResult result;
            if (!m_session.take_result(result)) break;
            MV_LOG(info, "Vulkan session terminal instance {} device {} session {} resource {} outcome {} cleanup {}",
                result.instance, result.device, result.session, result.resource, static_cast<unsigned>(result.outcome), result.session_cleanup_complete);
            MV_LOG(info, "Vulkan session counts acquired {} submitted {} accepted presents {} graphics completed {} presentation released {} rebuilds {}",
                result.acquired, result.submitted, result.accepted_presents, result.graphics_completed, result.presentation_released, result.rebuilds);
            m_test_ok &= (result.outcome == ESessionOutcome::success) && result.session_cleanup_complete &&
                (result.accepted_presents == 600u) && (result.graphics_completed == result.submitted) &&
                (result.presentation_released == result.accepted_presents);
            m_test_ok &= write_audit_fixture_bytes("session-result.bin", { reinterpret_cast<const std::uint8_t*>(&result), sizeof(result) });
            m_test_ok &= m_pipelines.withdraw(m_session_resource) == EPipelineOutcome::success;
            m_test = ETest::pipeline_return;
            continuation = true;
            break;
        }
        case ETest::compute_start:
        {
            if (m_closed)
            {
                m_test_ok = false;
                m_test = ETest::replying;
                continuation = true;
                break;
            }
            if (m_compute.pending() || (m_devices.m_control_phase != CDevicePrep::EControlPhase::idle))
            {
                break;
            }
            SDeviceRequest request;
            request.instance = m_generation;
            request.device = m_device_test_generation;
            request.purposes = k_purpose_compute;
            if (m_device_test_selection == EDeviceSelection::uuid)
            {
                request.selection = EDeviceSelection::uuid;
                std::memcpy(request.uuid, m_device_test_reselect.uuid, VK_UUID_SIZE);
            }
            const EComputeOutcome outcome = m_compute.start(m_compute_resource, request);
            MV_LOG(info, "Vulkan compute fixture start ordinal {} resource {} outcome {}",
                m_compute_runs + 1u, m_compute_resource, static_cast<unsigned>(outcome));
            m_test_ok &= outcome == EComputeOutcome::success;
            if (m_test_ok) m_test = ETest::compute_run;
            else
            {
                (void)m_pipelines.withdraw(m_compute_resource);
                m_test = ETest::pipeline_return;
            }
            continuation = true;
            break;
        }
        case ETest::compute_run:
        {
            if (m_closed)
            {
                m_test_ok = false;
                m_test = ETest::replying;
                continuation = true;
                break;
            }
            SComputeReport report;
            if (!m_compute.take_result(report)) break;
            ++m_compute_runs;
            MV_LOG(info, "Vulkan compute fixture terminal ordinal {} operation {} resource {} outcome {} execution {}",
                m_compute_runs, report.operation, report.resource, static_cast<unsigned>(report.outcome),
                static_cast<unsigned>(report.execution.outcome));
            MV_LOG(info, "Vulkan compute fixture evidence family {} submissions {} completions {} cleanup {} returned {} checked {} mismatches {}",
                report.execution.family,
                report.execution.submissions, report.execution.completions,
                report.execution.execution_cleanup_complete, report.buffer_returned,
                report.checked, report.mismatches);
            m_test_ok &= (report.outcome == EComputeOutcome::success) &&
                (report.execution.outcome == EComputeOutcome::success) &&
                (report.execution.submissions == 1u) && (report.execution.completions == 1u) &&
                report.execution.buffer_use_quiescent && report.execution.execution_cleanup_complete &&
                report.values_valid && (report.checked == 256u) && !report.mismatches &&
                (report.first_mismatch == UINT32_MAX) && report.verification_passed &&
                report.buffer_returned && report.cleanup_complete &&
                (report.operation == m_compute_runs) && (report.resource == m_compute_resource);
            for (std::uint32_t i = 0u; i < 256u; ++i)
            {
                m_test_ok &= report.values[i] == (3u * i) + 7u;
            }
            m_test_ok &= compute_fixture_report(report, m_compute_runs);
            if (m_test_ok && (m_compute_runs < 2u)) m_test = ETest::compute_start;
            else
            {
                m_test_ok &= m_pipelines.withdraw(m_compute_resource) == EPipelineOutcome::success;
                m_test = ETest::pipeline_return;
            }
            continuation = true;
            break;
        }
        case ETest::device_return:
        {
            if (m_devices.m_access_phase != CDevicePrep::EAccessPhase::idle)
            {
                break;
            }
            SDeviceRequest request;
            request.instance = m_generation;
            request.device = m_device_test_generation;
            const bool admitted = m_devices.control(EControl::retire, request) == EDeviceOutcome::success;
            m_test_ok &= admitted;
            m_test = admitted ? ETest::device_retire : ETest::using_access;
            if (!admitted) return_access();
            continuation = true;
            break;
        }
        case ETest::device_retire:
        {
            SDeviceResult device;
            if (!m_devices.take_result(device)) break;
            device_fixture_result(device);
            m_test_ok &= (device.failure.outcome == EDeviceOutcome::success) && !device.generation && device.cleanup_complete;
            if (!m_device_test_closing) m_test_ok &= device.old_retired && (device.previous == m_device_test_generation);
            if (m_device_test_closing && m_test_ok)
            {
                static constexpr std::uint8_t ready[]{ 'r', 'e', 'a', 'd', 'y', '\n' };
                m_test_ok &= write_audit_fixture_bytes("vulkan-device-close.retired", { ready, sizeof(ready) });
            }
            return_access();
            m_test = ETest::using_access;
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
        case ETest::auditing_shutdown:
        {
            using EPhase = CAuditCapture::EPhase;
            const EPhase phase = m_audit.m_phase;
            const SAuditFacts& facts = m_audit.m_query.facts();
            const bool query = (m_audit_stop == 1u) && (phase == EPhase::query) && facts.devices.size() && facts.devices[0].identity_queried;
            const bool platform = (m_audit_stop == 2u) && m_audit_platform_ready &&
                (((phase == EPhase::reading) && m_audit.m_acknowledged) || (phase == EPhase::validate_source));
            const bool schema = (m_audit_stop == 3u) &&
                (((phase == EPhase::schema_wait) && m_audit.m_acknowledged) || (phase == EPhase::validate_output));
            const bool cancel_refresh = (m_audit_stop == 4u) && m_audit_platform_ready &&
                (phase == EPhase::reading) && m_audit.m_acknowledged;
            if (cancel_refresh)
            {
                std::uint64_t now{};
                (void)platform::threading::query_awake_nanoseconds(now);
                static constexpr std::uint64_t delay_ns = UINT64_C(250000000);
                if (!m_audit_cancel_ready_ns && now && (now <= (UINT64_MAX - delay_ns)))
                {
                    m_audit_cancel_ready_ns = now + delay_ns;
                }
                if (now && (now < m_audit_cancel_ready_ns))
                {
                    // Yield serviced turns to the real provider. The runner
                    // independently requires native admission and continued
                    // master work; elapsed fixture time alone proves neither.
                    continuation = true;
                    break;
                }
            }
            if (query || platform || schema || cancel_refresh)
            {
                // The fixture completes its Executive scenario while retaining
                // real accepted/local work until ordinary Host preparation arrives.
                // This is controlled scheduling over production native operations.
                m_hold_audit = !cancel_refresh;
                if (cancel_refresh)
                {
                    std::uint64_t now{};
                    (void)platform::threading::query_awake_nanoseconds(now);
                    m_test_ok &= now && (m_audit.cancel(m_audit_test_request) == EAuditOutcome::success);
                    MV_LOG(info, "Vulkan audit cancelled-refresh fixture capture {} awake ns {}",
                        m_audit.m_result.provenance.capture, now);
                }
                MV_LOG(info, "Vulkan audit shutdown fixture stage {} pending phase {} capture {}", m_audit_stop,
                    static_cast<unsigned>(phase), m_audit.m_result.provenance.capture);
                m_test = ETest::replying;
                continuation = true;
            }
            else if (phase == EPhase::result)
            {
                SAuditResult failed;
                (void)m_audit.take_result(failed);
                if (((m_audit_stop == 2u) || (m_audit_stop == 4u)) && !m_closed &&
                    (m_audit_test_request < 16u) && failed.cleanup_complete)
                {
                    if (!m_audit_platform_ready && failed.published && (failed.provenance.platform_status == EQueryStatus::success))
                    {
                        MV_LOG(info, "Vulkan audit shutdown baseline capture {} provider {} capture {} revision {}",
                            failed.provenance.capture, failed.provenance.platform.platform_instance.value,
                            failed.provenance.platform.capture_id, failed.provenance.revision);
                    }
                    m_audit_platform_ready |= failed.published && (failed.provenance.platform_status == EQueryStatus::success);
                    m_audit_cancel_ready_ns = 0u;
                    m_test_ok = m_audit.capture({ ++m_audit_test_request, m_audit_test_config,
                        m_audit_platform_ready ? EDisplayMode::refresh : EDisplayMode::current }) == EAuditOutcome::success;
                    if (!m_test_ok) m_test = ETest::replying;
                    continuation = true;
                    break;
                }
                m_test_ok = false;
                m_test = ETest::replying;
                continuation = true;
            }
            break;
        }
        case ETest::auditing_current:
        case ETest::auditing_refresh:
        {
            SAuditResult captured;
            if (!m_audit.take_result(captured)) break;
            const bool current = m_test == ETest::auditing_current;
            CDocumentWriteResult inspection;
            m_test_ok &= (captured.outcome == EAuditOutcome::success) && captured.published && captured.cleanup_complete &&
                m_audit.inspect_current(inspection);
#if MV_PLATFORM_WINDOWS
            // The fixture can start before Platform's first publication. Each retry
            // is a separate explicit capture, never a hidden refresh of current.
            if (m_test_ok && (captured.provenance.platform_status != EQueryStatus::success) &&
                !m_closed && (m_audit_test_request < 16u))
            {
                m_test_ok = m_audit.capture({ ++m_audit_test_request, m_audit_test_config,
                    current ? EDisplayMode::current : EDisplayMode::refresh }) == EAuditOutcome::success;
                continuation = true;
                break;
            }
            m_test_ok &= captured.provenance.platform_status == EQueryStatus::success;
#endif
            if (m_test_ok)
            {
                const char* const name = current ? "vulkan-audit-current.json" : "vulkan-audit-refresh.json";
                m_test_ok = write_audit_fixture(name, inspection);
                // Retain this exact immutable schema report for independent CPU
                // export-budget trials. This is a test artifact, never adoption
                // or an engine state-path save/load operation.
                const char* const report_name = current ? "vulkan-audit-current.bsd" : "vulkan-audit-refresh.bsd";
                m_test_ok &= write_audit_fixture_bytes(report_name, m_audit.m_current.buffer_bytes().const_view());
                MV_LOG(info, "Vulkan audit inspection current {} capture {} Platform provider {} capture {} revision {} status {}",
                    static_cast<unsigned>(current), captured.provenance.capture, captured.provenance.platform.platform_instance.value,
                    captured.provenance.platform.capture_id, captured.provenance.revision,
                    static_cast<unsigned>(captured.provenance.platform_status));
            }
            if (current && m_test_ok && !m_closed)
            {
                m_test_ok &= m_audit.capture({ ++m_audit_test_request, m_audit_test_config, EDisplayMode::refresh }) == EAuditOutcome::success;
                m_test = m_test_ok ? ETest::auditing_refresh : ETest::using_access;
            }
            else
            {
                return_access();
                m_test = ETest::using_access;
            }
            continuation = true;
            break;
        }
        case ETest::baseline_current:
        case ETest::baseline_refresh:
        {
            const bool current = m_test == ETest::baseline_current;
            const SBaselineStatus status = m_baseline.status();
            if (!m_baseline_load_checked && !m_audit.pending() &&
                ((status.load == EBaselineLoad::missing) || ((status.load == EBaselineLoad::valid) && status.ready)))
            {
                m_baseline_load_checked = true;
                m_test_ok &= !m_generation && !m_view &&
                    (status.load == (m_baseline_reload ? EBaselineLoad::valid : EBaselineLoad::missing));
                if (m_baseline_reload)
                {
                    CBakedDocumentBlock restored, live;
                    SBaselineStatus historical;
                    SAuditProvenance live_identity;
                    CDocumentWriteResult inspection;
                    m_test_ok &= m_baseline.read(restored, historical) && m_baseline.inspect(inspection) &&
                        !m_audit.read_current(live, live_identity) &&
                        write_audit_fixture_bytes("baseline-loaded.bsd", restored.buffer_bytes().const_view()) &&
                        write_audit_fixture("baseline-loaded.json", inspection);
                }
                MV_LOG(info, "Vulkan baseline initial load {} ready {} generation {} historical owner {} capture {}",
                    static_cast<unsigned>(status.load), status.ready, m_generation, status.provenance.owner, status.provenance.capture);
            }
            if (m_baseline_save_stop && m_baseline.m_result.save_admitted && !m_closed)
            {
                m_hold_baseline = true;
                CBakedDocumentBlock adopted;
                SBaselineStatus identity;
                CDocumentWriteResult inspection;
                m_test_ok &= m_baseline_load_checked && m_baseline.m_result.adopted &&
                    m_baseline.read(adopted, identity) && m_baseline.inspect(inspection) &&
                    write_audit_fixture("vulkan-audit-current.json", inspection) &&
                    write_audit_fixture_bytes("vulkan-audit-current.bsd", adopted.buffer_bytes().const_view());
                MV_LOG(info, "Vulkan baseline preparation fixture admitted correlation {} revision {} pending {}",
                    m_baseline.m_correlation, identity.revision, m_baseline.pending());
                m_test = ETest::replying;
                continuation = true;
                break;
            }
            SBaselineResult checked;
            if (!m_baseline.take_result(checked)) break;
            // Each unavailable startup observation finishes before another explicit
            // check. A later provider publication never changes retained facts.
            if (m_test_ok && checked.capture.published && !checked.usability.usable &&
                (checked.capture.provenance.platform_status != EQueryStatus::success) && checked.cleanup_complete &&
                !m_closed && (m_audit_test_request < 16u))
            {
                m_test_ok = m_baseline.check({ ++m_audit_test_request, m_audit_test_config,
                    current ? EDisplayMode::current : EDisplayMode::refresh }) == EAuditOutcome::success;
                continuation = true;
                break;
            }
            m_test_ok &= m_baseline_load_checked && (checked.outcome == EAuditOutcome::success) &&
                checked.capture.published && checked.cleanup_complete && checked.comparison.complete &&
                checked.usability.usable && checked.adopted;
            if (m_test_ok)
            {
                CBakedDocumentBlock adopted;
                SBaselineStatus identity;
                CDocumentWriteResult inspection;
                const char* const json = current ? "vulkan-audit-current.json" : "vulkan-audit-refresh.json";
                const char* const bsd = current ? "vulkan-audit-current.bsd" : "vulkan-audit-refresh.bsd";
                m_test_ok = m_baseline.read(adopted, identity) && m_baseline.inspect(inspection) &&
                    write_audit_fixture(json, inspection) && write_audit_fixture_bytes(bsd, adopted.buffer_bytes().const_view());
                MV_LOG(info, "Vulkan baseline inspection current {} revision {} saved_revision {} save {} changes {} unresolved {}",
                    current, identity.revision, identity.saved_revision, static_cast<unsigned>(checked.save),
                    checked.comparison.has_changes, checked.comparison.has_unresolved);
            }
            if (m_test_ok && !m_baseline.status().saved_equivalent && !m_closed)
            {
                // Explicit fixture retry records usable uncertain observations;
                // it does not turn unknown correspondence into compatibility.
                m_test_ok = m_baseline.retry_save(++m_audit_test_request, m_baseline.status().revision) == EAuditOutcome::success;
                m_test = m_test_ok ? ETest::baseline_retry : ETest::using_access;
            }
            else
            {
                return_access();
                m_test = ETest::using_access;
            }
            continuation = true;
            break;
        }
        case ETest::baseline_retry:
        {
            SBaselineResult saved;
            if (!m_baseline.take_result(saved)) break;
            m_test_ok &= (saved.outcome == EAuditOutcome::success) && (saved.save == EBaselineSave::saved) &&
                saved.save_admitted && saved.cleanup_complete && m_baseline.status().saved_equivalent;
            return_access();
            m_test = ETest::using_access;
            continuation = true;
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

bool CPrepPeer::service_effects(bool& continuation) noexcept
{
    std::uint64_t effect_correlation{};
    if (const SBaselineComparison* const effect = m_baseline.pending_effect(effect_correlation))
    {
        bool complete{};
        const bool success = m_pipelines.effects(effect_correlation, *effect, complete);
        if (complete || !success)
        {
            const std::uint64_t epoch = m_pipelines.effect_epoch();
            const EBaselineEffect outcome = !success ? EBaselineEffect::failed :
                (epoch ? EBaselineEffect::admission_closed : EBaselineEffect::not_needed);
            if (!m_baseline.acknowledge_effect({ effect_correlation, epoch, outcome }))
            {
                return false;
            }
            continuation = true;
        }
    }
    return true;
}

bool CPrepPeer::service_local(bool& continuation) noexcept
{
    if (!m_closed && ((m_test == ETest::auditing_current) || (m_test == ETest::auditing_refresh) ||
        (m_test == ETest::baseline_current) || (m_test == ETest::baseline_refresh)) &&
        (m_audit.m_phase == CAuditCapture::EPhase::export_source))
    {
        // Fixture-only full standalone export under the source acquisition. The
        // runner compares every canonical definition and value after full combined
        // inspection, reference relocation, repacking and source release.
        schema::CDataBlockView source;
        schema::SDataOperationDiagnostic diagnostic;
        const bool current = (m_test == ETest::auditing_current) || (m_test == ETest::baseline_current);
        const char* const name = current ? "platform-before-current.json" : "platform-before-refresh.json";
        m_test_ok &= source.bind(m_audit.m_block, {}, diagnostic) && write_audit_fixture(name, inspect_audit(source));
    }
    if ((!m_hold_audit || m_closed) && !m_audit.progress(*this, m_dependency, continuation))
    {
        return false;
    }
    if (!m_session.progress(continuation)) return false;
    if (!m_devices.progress(continuation)) return false;
    if (!m_pipelines.progress(continuation)) return false;
    if (!m_compute.progress(continuation)) return false;
    if (m_closed && m_baseline_have_delayed)
    {
        // Explicit native fixture scheduling: retain the actual authenticated
        // terminal until ordinary preparation closes admission, then consume it.
        if (!m_baseline.host(m_baseline_delayed)) return false;
        m_baseline_have_delayed = false;
        m_baseline_delayed = {};
        MV_LOG(info, "Vulkan baseline delayed save terminal consumed after close correlation {}", m_baseline.m_correlation);
    }
    if ((!m_hold_baseline || m_closed) && !m_baseline.progress(continuation)) return false;
    if (!service_effects(continuation)) return false;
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
    if (m_closed)
    {
        SBaselineResult baseline;
        (void)m_baseline.take_result(baseline);
        SAuditResult discarded;
        if (!m_baseline.pending()) (void)m_audit.take_result(discarded);
    }
    return true;
}

}   //  namespace rendering::vulkan
