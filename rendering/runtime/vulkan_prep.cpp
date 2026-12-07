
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
#include <cstdio>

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
    m_audit.invalidate();
    m_view = nullptr;
    if (m_access_phase == EAccessPhase::send) m_access_phase = EAccessPhase::idle;
    if (m_access_phase == EAccessPhase::held) m_access_phase = EAccessPhase::returning;
}

void CPrepPeer::close() noexcept
{
    m_closed = true;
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
        (m_test != ETest::idle) || m_reject_client.value || m_audit.pending() || m_baseline.pending();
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
    CPlatformDependency& dependency) noexcept
{
    m_dependency = &dependency;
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
