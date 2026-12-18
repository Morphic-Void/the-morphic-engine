
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    report_execution.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    23 Nov 26
//
//  Common-context report acquisition, historical views and requester departure.

#pragma once

#include "framework/module/module_requests.hpp"
#include "tests/host_pump/report_preparation_markers.hpp"
#include "framework/module/module_execution.hpp"
#include "framework/module/module_messages.hpp"
#include "framework/platform/report_messages.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "platform/filesystem/file.hpp"
#include "platform/threading/wait_deadline.hpp"
#include "tests/environment/test_paths.hpp"
#include "debug/macros.hpp"
#include <cstdio>
#include <cstdlib>
#include <string>

namespace pump_tests
{

// Local observations keep the acquisition next to the exact descriptor and bytes.
struct SReportObservation
{
    platform::reports::EStatus status{ platform::reports::EStatus::unavailable };
    platform::reports::ELastUpdate last_update{};
    platform::reports::SFailure failure;
    bool update_in_progress{};
    std::uint64_t completed_capture{};
    CAssetAcquisitionId acquisition;
    CByteConstView bytes;
    const services::SFacilitySnapshotV1* descriptor{};
};

class CReportExecution
{
public:
    enum class EMode : unsigned { snapshot, cancel, shutdown, departure, injected, live, prepare_finish, prepare_cancel };
    CReportExecution(const modules::CCommunication& communication, const bool replacement,
        const char* const output_prefix = "", const modules::SModuleInstance own_instance = {},
        const modules::SHostExecutionContext* const execution = nullptr) noexcept
        : m_communication{ communication }, m_own_instance{ own_instance }, m_execution{ execution }, m_replacement{ replacement }, m_output_prefix{ output_prefix } {}
    bool start(const EMode mode, const bool close_live_route = false) noexcept
    {
        if (m_active) return false;
        m_active = true;
        m_mode = mode;
        m_close_live_route = close_live_route;
        next((mode == EMode::snapshot) ? EPhase::before_load :
            (((m_replacement && (mode == EMode::departure)) || (mode == EMode::live)) ? EPhase::initial : EPhase::load));
        return true;
    }
    bool active() const noexcept { return m_active; }
    bool preparation_case() const noexcept { return (m_mode == EMode::prepare_finish) || (m_mode == EMode::prepare_cancel); }
    void preparation_started(const std::uint64_t token) noexcept
    {
        if (!preparation_case()) return;
        if (!m_shutdown || !historical_snapshot()) { unsafe(); return; }
        m_preparation_token = token;
        MV_LOG(info, "H2 consumer preparing token {} snapshot provider {} revision {} grant {}", token, m_p0.value, m_revision, m_views[1].acquisition.query_value());
    }
    void preparation_progress(modules::SExecutionProgress& progress) const noexcept
    {
        if (!m_preparation_token) return;
        progress.preparation = m_preparation_token;
        progress.disposition = m_settled ? modules::EPreparationDisposition::complete : modules::EPreparationDisposition::pending;
    }
    bool failed() const noexcept { return m_failed; }
    bool live_current_acquired() const noexcept { return (m_mode == EMode::live) && m_views[1].acquisition; }
    bool live_ready() const noexcept { return m_live_done && !m_failed; }
    bool live_update_pending() const noexcept { return (m_mode == EMode::live) && (m_phase == EPhase::refresh) && m_report_waiting; }
    bool done() const noexcept { return m_active && m_stopping && domain_complete(); }
    bool domain_complete() const noexcept
    {
        if (!m_active) return true;
        if (m_unsafe || (!m_stopping && !m_live_done))
        {
            return false;
        }
        for (const SReportObservation& result : m_views)
        {
            if (result.acquisition) return false;
        }
        return m_operation != EOperation::release;
    }
    void stop() noexcept
    {
        m_stopping = true;
        for (SReportObservation& result : m_views) result.bytes = {};
        // An unread report result owns no module-local view. Host final ingress,
        // reply cancellation and acquisition reclamation protect its backing.
        // Keep a release already in flight until its exact acknowledgement.
        if (m_operation != EOperation::release) reset_operation();
    }
    void receive(const threading::CErasedPodMsg& message) noexcept
    {
        using namespace platform::reports;
        if (m_unsafe) return;
        const std::int32_t slot = message.query_async_slot();
        services::ServiceReply acknowledged;
        if (message.copy_payload_to(acknowledged) && (acknowledged.notice == services::EServiceNotice::acknowledged))
        {
            if ((acknowledged.route.value != m_route.value) || (acknowledged.opcode != k_refresh) ||
                (acknowledged.status != services::EServiceStatus::success) || acknowledged.payload_size) unsafe();
            return;
        }
        if (preparation_case() && ((slot == 270) || (slot == 271)))
        {
            services::FacilityReadResult read;
            if (!message.copy_payload_to(read)) { unsafe(); return; }
            if (slot == 270)
            {
                if ((read.status != services::EServiceStatus::success) || (++m_fill_received > 1025u)) unsafe();
            }
            else
            {
                if (m_fresh_rejected || (read.status != services::EServiceStatus::closing)) unsafe();
                m_fresh_rejected = true;
            }
            return;
        }
        if (slot == 272)
        {
            services::ServiceReply close;
            if ((m_operation != EOperation::close) || !m_sent || !message.copy_payload_to(close) ||
                (close.route.value != m_route.value) || (close.request.value != m_sequence) ||
                (close.notice != services::EServiceNotice::completed) || (close.status != services::EServiceStatus::success))
            {
                unsafe();
                return;
            }
            m_route = {};
            next(m_phase);
            return;
        }
        if ((m_mode == EMode::injected) && (slot >= 267) && (slot <= 269))
        {
            receive_overlap(message);
            return;
        }
        if ((slot == 264) || (slot == 267))
        {
            bool& waiting = (slot == 264) ? m_report_waiting : m_departure_waiting;
            SReportObservation result;
            if (!waiting || !decode(message, result))
            {
                unsafe();
                return;
            }
            waiting = false;
            // Once stopped, never acquire a local reader from late output.
            // Its accepted Host acquisition is reclaimed at endpoint quiescence;
            // reopening local cleanup after work_complete would violate sealing.
            if (m_stopping) return;
            const unsigned index = (slot == 264) ? 0u : 4u;
            if (m_views[index].acquisition)
            {
                unsafe();
                return;
            }
            m_views[index] = result;
            if (slot == 264) m_report_done = true;
            return;
        }
        if (slot == 265)
        {
            AssetReleaseResult result;
            if ((m_operation != EOperation::release) || !m_sent || !message.copy_payload_to(result) ||
                (result.acquisition != m_views[m_release_index].acquisition))
            {
                unsafe();
                return;
            }
            reset_operation();
            if (result.status != EAssetStatus::success)
            {
                unsafe();
                return;
            }
            if (preparation_case())
            {
                MV_LOG(info, "H2 consumer release grant {} from snapshot {}", result.acquisition.query_value(), m_release_index);
            }
            m_views[m_release_index] = {};
            if (!m_stopping)
            {
                if (m_poll_release) retry_poll();
                else next(m_after_release);
            }
            return;
        }
        if (slot == 10)
        {
            modules::ModuleResult result;
            if (!message.copy_payload_to(result))
            {
                unsafe();
                return;
            }
            if (m_stopping || m_self_sent)
            {
                return;
            }
            if ((m_operation != EOperation::module) || !m_sent || (result.module != module_ids::platform))
            {
                fail();
                return;
            }
            if (!m_acknowledged)
            {
                m_acknowledged = (result.notice == modules::EModuleNotice::acknowledged) &&
                    (result.status == modules::EModuleStatus::success);
                if (!m_acknowledged) fail();
                return;
            }
            reset_operation();
            if ((result.notice != modules::EModuleNotice::completed) || (result.status != modules::EModuleStatus::success))
            {
                fail();
                return;
            }
            if (preparation_case())
            {
                if (m_phase == EPhase::load) m_p0 = result.instance;
                if ((m_phase == EPhase::unload) && (result.instance.value || !historical_snapshot())) { unsafe(); return; }
                if (m_phase == EPhase::reload)
                {
                    if ((result.action != modules::EModuleAction::acquire) || !result.dependency || !result.instance.value ||
                        (result.instance.value == m_p0.value) || !historical_snapshot()) { unsafe(); return; }
                    MV_LOG(info, "H2 historical P0 {} acquired before unload; P1 {} edge {}", m_p0.value, result.instance.value, result.dependency);
                }
            }
            m_provider = result.instance;
            next(m_after_module);
            return;
        }
        unsafe();
    }
    void advance(bool& runnable, std::uint64_t& next_wake, const bool hold_live_refresh = false) noexcept
    {
        if (!m_active || m_unsafe)
        {
            return;
        }
        if (m_timing && !m_stopping)
        {
            std::uint64_t remaining = 0u;
            if ((m_deadline.remaining_nanoseconds(remaining).code != platform::threading::EWaitError::none) || !remaining)
            {
                fail();
            }
            else if (remaining < next_wake) next_wake = remaining;
        }
        if (m_stopping)
        {
            if (m_operation == EOperation::none)
            {
                for (unsigned index = 0u; index < 5u; ++index)
                {
                    if (m_views[index].acquisition)
                    {
                        release(index, EPhase::waiting);
                        break;
                    }
                }
            }
            publish(runnable);
            return;
        }
        if (m_operation != EOperation::none)
        {
            publish(runnable);
            return;
        }
        if (m_views[4].acquisition)
        {
            release(4u, m_phase);
            publish(runnable);
            return;
        }
        if (m_poll_pending)
        {
            std::uint64_t remaining = 0u;
            if (m_poll_due.remaining_nanoseconds(remaining).code != platform::threading::EWaitError::none)
            {
                fail();
                return;
            }
            if (remaining)
            {
                if (remaining < next_wake) next_wake = remaining;
                return;
            }
            m_poll_pending = false;
        }
        if (m_report_done)
        {
            m_report_done = false;
            consume_report();
            runnable = !m_failed;
            return;
        }
        if (m_report_waiting)
        {
            if (preparation_case() && (m_phase == EPhase::refresh) && !m_shutdown)
            {
                if (preparation::marked("schema-admitted"))
                {
                    if (!pressured_shutdown()) unsafe();
                }
                else if (next_wake > 1000000u) next_wake = 1000000u;
            }
            return;
        }
        if (hold_live_refresh && live_current_acquired() && (m_phase == EPhase::refresh))
        {
            return;
        }
        if (!m_timing && (m_phase != EPhase::waiting))
        {
            m_timing = true;
            if (m_deadline.set_after_milliseconds(8000u).code != platform::threading::EWaitError::none)
            {
                fail();
                return;
            }
            if (next_wake > UINT64_C(8000000000)) next_wake = UINT64_C(8000000000);
        }
        switch (m_phase)
        {
            case EPhase::load:
            case EPhase::reload:
            {
                const bool dependency = preparation_case() && (m_phase == EPhase::reload);
                module(dependency ? modules::EModuleAction::acquire : modules::EModuleAction::ensure,
                    (m_phase == EPhase::load) ? EPhase::initial : EPhase::current);
                break;
            }
            case EPhase::unload:
            case EPhase::final_unload:
            {
                if (m_route.value)
                {
                    m_pod = threading::make_pod_message(272, services::CloseServiceRequest{ m_route, { ++m_sequence } });
                    m_operation = EOperation::close;
                }
                else
                {
                    module(modules::EModuleAction::unload, (m_phase == EPhase::unload) ?
                        (preparation_case() ? EPhase::reload : EPhase::unavailable) : EPhase::self_stop);
                }
                break;
            }
            case EPhase::before_load:
            case EPhase::initial:
            case EPhase::unavailable:
            case EPhase::current:
            case EPhase::refresh:
            case EPhase::failed_update:
            case EPhase::retained:
            case EPhase::departure_admission:
            {
                if (!m_route.value)
                {
                    m_pod = threading::make_pod_message(264, platform::reports::open({ ++m_sequence }));
                }
                else if ((m_phase == EPhase::refresh) || (m_phase == EPhase::failed_update))
                {
                    m_refresh_request = ++m_sequence;
                    m_pod = threading::make_pod_message(264, platform::reports::refresh(m_route, { m_refresh_request }));
                }
                else
                {
                    const bool status = (m_phase == EPhase::departure_admission) || (!m_observed && ((m_phase == EPhase::initial) || (m_phase == EPhase::current)));
                    m_pod = threading::make_pod_message(264, platform::reports::read(m_route, { ++m_sequence },
                        status ? services::EFacilityRead::status_only : services::EFacilityRead::current_data));
                }
                m_operation = EOperation::report;
                break;
            }
            case EPhase::foreign:
            {
                using namespace platform::reports;
                next(EPhase::failed_update);
                runnable = true;
                break;
            }
            case EPhase::overlap:
            {
                // Three named requests share one bounded publication pass so
                // the capture's controlled pending interval is actually tested.
                while (m_overlap_posted < 3u)
                {
                    const std::int32_t slot = 267 + static_cast<std::int32_t>(m_overlap_posted);
                    const threading::CErasedPodMsg request = (m_overlap_posted == 2u) ?
                        threading::make_pod_message(slot, platform::reports::read(m_route, { m_sequence + 1u }, services::EFacilityRead::current_data)) :
                        threading::make_pod_message(slot, platform::reports::refresh(m_route, { m_sequence + 1u }));
                    const modules::ESubmission result = m_communication.submit({}, request);
                    if (result == modules::ESubmission::busy)
                    {
                        return;
                    }
                    if (!modules::accepted(result))
                    {
                        fail();
                        return;
                    }
                    ++m_sequence;
                    ++m_overlap_posted;
                }
                if (m_overlap_seen == 7u) release(0u, EPhase::unload);
                else return;
                break;
            }
            case EPhase::release_all:
            {
                if (preparation_case() && !m_preparation_token)
                {
                    break;
                }
                for (unsigned index = 0u; index < 5u; ++index)
                {
                    if (m_views[index].acquisition)
                    {
                        release(index, EPhase::release_all);
                        break;
                    }
                }
                if (m_operation == EOperation::none)
                {
                    if (preparation_case())
                    {
                        m_settled = m_preparation_token && m_terminal && (m_fill_received == 1025u) && m_fresh_rejected;
                        if (!m_settled) break;
                        MV_LOG(info, "H2 consumer settled original result, {} FIFO replies and all acquisition releases", m_fill_received);
                        next(EPhase::waiting);
                        break;
                    }
                    // Integrated input explicitly unloads Platform after releasing
                    // both snapshots. Return its route before reporting readiness.
                    if ((m_mode == EMode::live) && m_close_live_route && m_route.value)
                    {
                        m_pod = threading::make_pod_message(272, services::CloseServiceRequest{ m_route, { ++m_sequence } });
                        m_operation = EOperation::close;
                        break;
                    }
                    m_live_done = m_mode == EMode::live;
                    next(m_live_done ? EPhase::waiting : EPhase::final_unload);
                    runnable = !m_live_done;
                }
                break;
            }
            case EPhase::departure_update:
            {
                m_pod = threading::make_pod_message(267, platform::reports::refresh(m_route, { ++m_sequence }));
                m_operation = EOperation::departure;
                break;
            }
            case EPhase::self_stop:
            {
                module(((m_mode == EMode::departure) && !m_replacement) ? modules::EModuleAction::replace :
                    modules::EModuleAction::unload, EPhase::waiting, true);
                break;
            }
            case EPhase::waiting:
            {
                break;
            }
        }
        publish(runnable); // One named submission, apart from the three-request overlap pass.
    }

private:
    friend struct SReportExecutionTestAccess;
    enum class EPhase : unsigned
    {
        before_load, load, initial, refresh, unload, unavailable, reload, current,
        release_all, final_unload, departure_update, departure_admission, self_stop, waiting, foreign, failed_update, retained, overlap
    };

    enum class EOperation : unsigned { none, module, report, release, departure, self, foreign, close };
    const modules::CCommunication& m_communication;
    modules::SModuleInstance m_own_instance;
    const modules::SHostExecutionContext* const m_execution;
    modules::SModuleInstance m_p0;
    std::uint64_t m_preparation_token{}, m_revision{}, m_refresh_request{};
    unsigned m_fill_received{};
    bool m_shutdown{}, m_terminal{}, m_fresh_rejected{}, m_settled{};
    const bool m_replacement;
    const char* const m_output_prefix;
    EMode m_mode{ EMode::snapshot };
    EPhase m_phase{ EPhase::before_load }, m_after_module{ EPhase::waiting }, m_after_release{ EPhase::waiting };
    EOperation m_operation{ EOperation::none };
    threading::CErasedOwnerMsg m_owner;
    threading::CErasedPodMsg m_pod;
    SReportObservation m_views[5]; // Current, cold, refresh, reload, late departure.
    services::SServiceRoute m_route;
    modules::SModuleInstance m_provider;
    std::uint64_t m_sequence{};
    bool m_observed{};
    unsigned m_release_index{};
    unsigned m_failure_index{}, m_overlap_posted{}, m_overlap_seen{};
    std::uint8_t m_signature{};
    bool m_active{}, m_stopping{}, m_failed{}, m_unsafe{}, m_sent{}, m_acknowledged{}, m_self_sent{};
    bool m_live_done{}, m_close_live_route{};
    bool m_report_waiting{}, m_report_done{}, m_departure_waiting{}, m_poll_pending{}, m_poll_release{}, m_timing{};
    platform::threading::CWaitDeadline m_deadline, m_poll_due;
    void reset_operation() noexcept
    {
        m_owner = {};
        m_operation = EOperation::none;
        m_sent = m_acknowledged = false;
    }
    void next(const EPhase phase) noexcept
    {
        reset_operation();
        m_phase = phase;
        m_observed = false;
        m_timing = false;
    }
    void fail() noexcept { m_failed = true; stop(); }
    void unsafe() noexcept
    {
        MV_LOG(error, "Report fixture protocol failure phase {} operation {} sequence {}",
            static_cast<unsigned>(m_phase), static_cast<unsigned>(m_operation), m_sequence);
        m_unsafe = true;
        fail();
    }
    bool decode(const threading::CErasedPodMsg& message, SReportObservation& observation) noexcept
    {
        using namespace platform::reports;
        using namespace services;
        OpenServiceResult opened;
        if (message.copy_payload_to(opened))
        {
            if (opened.request.value != m_sequence)
            {
                return false;
            }
            if (opened.status == EServiceStatus::unavailable)
            {
                return true;
            }
            if ((opened.status != EServiceStatus::success) || !opened.route.value || !opened.provider.value)
            {
                return false;
            }
            m_route = opened.route;
            m_provider = opened.provider;
            observation.status = EStatus::not_ready;
            return true;
        }
        FacilityReadResult read_result;
        ServiceReply reply;
        SFacilityGrant grant;
        SProviderStatus status;
        if (message.copy_payload_to(read_result))
        {
            if (!read_result.layout.matches<FacilityReadResult>())
            {
                return false;
            }
            if ((read_result.status == EServiceStatus::stale) || (read_result.status == EServiceStatus::unavailable))
            {
                m_route = {};
                return true;
            }
            observation.status = EStatus::not_ready;
            if (read_result.status == EServiceStatus::not_ready)
            {
                return true;
            }
            if (read_result.status != EServiceStatus::success)
            {
                return false;
            }
            if (read_result.mode == EFacilityRead::status_only)
            {
                if (!decode_status(read_result.observation.status, status))
                {
                    return false;
                }
                m_observed = read_result.observation.revision && !status.in_progress;
            }
            else grant = read_result.grant;
        }
        else if (message.copy_payload_to(reply))
        {
            if ((reply.route.value != m_route.value) || (reply.opcode != k_refresh) ||
                (preparation_case() && (reply.request.value != m_refresh_request)))
            {
                return false;
            }
            if (reply.status == EServiceStatus::cancelled)
            {
                observation.status = EStatus::interrupted;
                return !reply.payload_size;
            }
            if (reply.status != EServiceStatus::success)
            {
                if ((reply.payload_size != 1u) || (reply.payload[0] > static_cast<unsigned>(EStatus::delivery_failed)))
                {
                    return false;
                }
                observation.status = static_cast<EStatus>(reply.payload[0]);
                return true;
            }
            if (!refresh_grant(reply, grant)) return false;
        }
        else return false;
        if (grant.acquisition)
        {
            observation.acquisition = grant.acquisition;
            observation.descriptor = grant.descriptor;
            if (!snapshot(grant, m_provider, status))
            {
                return false;
            }
            observation.bytes = grant.descriptor->bytes;
            observation.status = EStatus::success;
        }
        observation.completed_capture = status.completed_capture;
        observation.last_update = status.last_update;
        observation.failure = status.failure;
        observation.update_in_progress = status.in_progress;
        return true;
    }
    void receive_overlap(const threading::CErasedPodMsg& message) noexcept
    {
        using namespace platform::reports;
        const unsigned index = static_cast<unsigned>(message.query_async_slot() - 267);
        const unsigned bit = 1u << index;
        SReportObservation result;
        if ((index >= m_overlap_posted) || (m_overlap_seen & bit) || !decode(message, result))
        {
            unsafe();
            return;
        }
        m_overlap_seen |= bit;
        if (m_stopping) return; // Host cancels late, unread acquisition custody.
        if (index == 1u)
        {
            if (result.status != EStatus::update_in_progress) fail();
            return;
        }
        if (result.status != EStatus::success)
        {
            fail();
            return;
        }
        const unsigned held = (index == 0u) ? 2u : 0u;
        if (m_views[held].acquisition || (result.acquisition == m_views[1].acquisition) ||
            (result.acquisition == m_views[(held == 0u) ? 2u : 0u].acquisition))
        {
            unsafe();
            return;
        }
        m_views[held] = result; // Preserve even an unexpected view for cleanup.
        if ((index == 0u) ? (result.bytes.data() == m_views[1].bytes.data()) :
            (result.bytes.data() != m_views[1].bytes.data())) fail();
    }
    void retry_poll() noexcept
    {
        m_poll_pending = true;
        if (m_poll_due.set_after_milliseconds(1u).code != platform::threading::EWaitError::none) fail();
    }
    void release(const unsigned index, const EPhase after, const bool poll = false) noexcept
    {
        m_release_index = index;
        m_after_release = after;
        m_poll_release = poll;
        m_views[index].bytes = {}; // No byte access after release publication.
        m_pod = threading::make_pod_message(265, AssetReleaseRequest{ m_views[index].acquisition });
        m_operation = EOperation::release;
        m_sent = false;
    }
    void module(const modules::EModuleAction action, const EPhase after, const bool self = false) noexcept
    {
        modules::SModuleTransition transition;
        transition.action = action;
        transition.module = self ? module_ids::executive : module_ids::platform;
        transition.expected = self ? m_own_instance : m_provider;
        if (action != modules::EModuleAction::unload)
        {
            const char* const name = self ? "executive.pump-replacement" :
                ((m_mode == EMode::snapshot) ? "platform.native" : "platform.input-fixture");
            if (!transition.selector.select_name(name, std::strlen(name)))
            {
                fail();
                return;
            }
        }
        m_owner = modules::make_module_request(10, transition);
        if (!m_owner.has_owner()) { fail(); return; }
        m_after_module = after;
        m_operation = self ? EOperation::self : EOperation::module;
    }
    void publish(bool& runnable) noexcept
    {
        if ((m_operation == EOperation::none) || m_sent || m_unsafe)
        {
            return;
        }
        const modules::ESubmission result = m_owner.has_owner() ?
            m_communication.submit({}, std::move(m_owner)) : m_communication.submit({}, m_pod);
        if (result == modules::ESubmission::busy) return;
        if (!modules::accepted(result))
        {
            // A refused release still leaves proven acquisition custody locally.
            if (m_operation == EOperation::release) unsafe();
            else fail();
            return;
        }
        m_sent = true;
        if (m_operation == EOperation::report)
        {
            m_report_waiting = true;
            reset_operation();
        }
        else if (m_operation == EOperation::departure)
        {
            m_departure_waiting = true;
            next(EPhase::departure_admission);
            runnable = true;
        }
        else if (m_operation == EOperation::self)
        {
            m_self_sent = true;
            next(EPhase::waiting);
        }
        else if (m_operation == EOperation::foreign)
        {
            next(EPhase::failed_update);
            runnable = true;
        }
    }
    bool historical_snapshot() const noexcept
    {
        const SReportObservation& old = m_views[1];
        return old.acquisition && old.descriptor && old.bytes.size() && (old.bytes.data()[0] == m_signature) &&
            (old.descriptor->provider.value == m_p0.value) && (old.descriptor->revision == m_revision);
    }
    bool pressured_shutdown() noexcept
    {
        platform::threading::CWaitDeadline deadline;
        if (deadline.set_after_milliseconds(8000u).code != platform::threading::EWaitError::none)
        {
            return false;
        }
        for (unsigned i = 0u; i < 1025u; ++i)
        {
            const auto filler = platform::reports::read(m_route, { ++m_sequence }, services::EFacilityRead::status_only);
            if (!preparation::send(m_communication, deadline, 270, filler))
            {
                return false;
            }
        }
        if (!preparation::consumed_through(m_communication, deadline) || !m_execution || !m_execution->stop.request() ||
            !preparation::await_marker("global-closed", deadline)) return false;
        m_shutdown = true;
        const auto fresh = platform::reports::read(m_route, { ++m_sequence }, services::EFacilityRead::current_data);
        if (!preparation::send(m_communication, deadline, 271, fresh) ||
            !preparation::consumed_through(m_communication, deadline)) return false;
        const services::CancelServiceRequest cancel{ m_route, { m_refresh_request } };
        if ((m_mode == EMode::prepare_cancel) && (!preparation::send(m_communication, deadline, -1, cancel) ||
            !preparation::consumed_through(m_communication, deadline))) return false;
        if (!preparation::mark("resume-report") || !preparation::await_marker("publication-settled", deadline))
        {
            return false;
        }
        if ((m_mode == EMode::prepare_finish) && !preparation::send(m_communication, deadline, -1, cancel))
        {
            return false;
        }
        MV_LOG(info, "H2 closure and publication observed with 1025 ordinary results held; refresh {}", m_refresh_request);
        return true;
    }
    bool save(const char* const name, const CByteConstView bytes) const
    {
        const std::string path = std::string(m_output_prefix) + name + ".bsd";
        return platform::filesystem::saveFile(path.c_str(), bytes);
    }
    void consume_report() noexcept
    {
        using namespace platform::reports;
        SReportObservation& result = m_views[0];
        if (m_phase == EPhase::departure_admission)
        {
            if (result.update_in_progress) next(EPhase::self_stop);
            else retry_poll();
            return;
        }
        if ((m_phase == EPhase::before_load) || (m_phase == EPhase::unavailable))
        {
            if ((result.status != EStatus::unavailable) || result.update_in_progress)
            {
                fail();
                return;
            }
            next((m_phase == EPhase::before_load) ? EPhase::load :
                ((m_mode == EMode::cancel) ? EPhase::self_stop : EPhase::reload));
            return;
        }
        if (((m_phase == EPhase::initial) || (m_phase == EPhase::current)) && (result.status == EStatus::not_ready) &&
            ((result.last_update == ELastUpdate::none) || (result.last_update == ELastUpdate::succeeded)) &&
            !(((m_mode == EMode::cancel) || (m_mode == EMode::shutdown)) && result.update_in_progress))
        {
            retry_poll();
            return;
        }
        if ((m_phase == EPhase::initial) && ((m_mode == EMode::cancel) || (m_mode == EMode::shutdown)))
        {
            if ((result.status != EStatus::not_ready) || !result.update_in_progress || (result.last_update != ELastUpdate::none))
            {
                fail();
                return;
            }
            next((m_mode == EMode::cancel) ? EPhase::unload : EPhase::self_stop);
            return;
        }
        if (((m_phase == EPhase::initial) || (m_phase == EPhase::current) || (m_phase == EPhase::retained)) && result.update_in_progress)
        {
            if (result.acquisition) release(0u, m_phase, true);
            else retry_poll();
            return;
        }
        if (preparation_case())
        {
            if (m_phase == EPhase::initial)
            {
                if ((result.status != EStatus::success) || !result.descriptor || !result.bytes.size()) { unsafe(); return; }
                m_signature = result.bytes.data()[0];
                m_revision = result.descriptor->revision;
                m_views[1] = result;
                result = {};
                next(EPhase::unload);
            }
            else if (m_phase == EPhase::current)
            {
                if ((result.status != EStatus::success) || !result.acquisition) { unsafe(); return; }
                release(0u, EPhase::refresh);
            }
            else if (m_phase == EPhase::refresh)
            {
                const bool success = m_mode == EMode::prepare_finish;
                if (!m_shutdown || m_terminal || (success != static_cast<bool>(result.acquisition)) ||
                    (result.status != (success ? EStatus::success : EStatus::interrupted))) { unsafe(); return; }
                m_terminal = true;
                MV_LOG(info, "H2 original terminal refresh {} grant {} success {}", m_refresh_request, result.acquisition.query_value(), success);
                next(EPhase::release_all);
            }
            else unsafe();
            return;
        }
        if (m_mode == EMode::injected)
        {
            if (m_phase == EPhase::failed_update)
            {
                if ((result.status != EStatus::failed))
                {
                    fail();
                    return;
                }
                next(EPhase::retained);
                return;
            }
            if (result.status != EStatus::success)
            {
                fail();
                return;
            }
            if (m_phase == EPhase::retained)
            {
                if ((result.last_update != ELastUpdate::failed) ||
                    (result.failure.stage != ((m_failure_index == 0u) ? EStage::capture : EStage::validation)) ||
                    (result.bytes.data() != m_views[1].bytes.data()) || (result.acquisition == m_views[1].acquisition))
                {
                    unsafe();
                    return;
                }
                ++m_failure_index;
                release(0u, (m_failure_index == 1u) ? EPhase::foreign : EPhase::overlap);
                return;
            }
            if (m_phase == EPhase::initial)
            {
                m_signature = result.bytes.data()[0];
                m_views[1] = result;
                result = {};
                next(EPhase::foreign);
                return;
            }
            if ((m_phase != EPhase::current) || !m_views[1].bytes.data() ||
                (m_views[1].bytes.data()[0] != m_signature) || (result.bytes.data() == m_views[1].bytes.data()) ||
                (result.acquisition == m_views[1].acquisition) || (result.acquisition == m_views[2].acquisition))
            {
                unsafe();
                return;
            }
            m_views[3] = result;
            result = {};
            next(EPhase::release_all);
            return;
        }
        if (m_mode == EMode::departure)
        {
            if ((result.status != EStatus::success) || (result.last_update != ELastUpdate::succeeded))
            {
                fail();
                return;
            }
            if (m_replacement && result.descriptor && (result.descriptor->revision < 2u))
            {
                release(0u, m_phase, true);
                return;
            }
            if (m_replacement) MV_LOG(info, "Replacement Executive acquired current after requester departure");
            release(0u, m_replacement ? EPhase::final_unload : EPhase::departure_update);
            return;
        }
        if (m_mode == EMode::live)
        {
            if ((result.status != EStatus::success) ||
                ((m_phase == EPhase::refresh) && !save("window-refresh", result.bytes)))
            {
                fail();
                return;
            }
            const unsigned held = (m_phase == EPhase::initial) ? 1u : 2u;
            if (result.acquisition == m_views[1].acquisition)
            {
                unsafe();
                return;
            }
            m_views[held] = result;
            result = {};
            next((m_phase == EPhase::initial) ? EPhase::refresh : EPhase::release_all);
            return;
        }
#if MV_PLATFORM_LINUX
        const bool isolated = std::getenv("MORPHIC_ISOLATED_REPORT") != nullptr;
        if (isolated && (m_phase == EPhase::failed_update))
        {
            if ((std::rename("authority-held", "authority-private") != 0) || (result.status != EStatus::failed))
            {
                fail();
                return;
            }
            next(EPhase::retained);
            return;
        }
        if (isolated && (m_phase == EPhase::retained))
        {
            const SReportObservation& prior = m_views[2];
            if ((result.status != EStatus::success) || (result.last_update != ELastUpdate::failed) ||
                (result.completed_capture != (prior.completed_capture + 1u)) ||
                (result.failure.reason != EReason::native_failure) || (result.failure.domain != EErrorDomain::xcb) ||
                (result.bytes.data() != prior.bytes.data()) || (result.acquisition == prior.acquisition) ||
                (result.descriptor->revision != prior.descriptor->revision) || !save("retained", result.bytes))
            {
                fail();
                return;
            }
            MV_LOG(info, "Isolated XCB failure capture {} retained revision {}", result.completed_capture, result.descriptor->revision);
            release(0u, EPhase::refresh);
            return;
        }
        if (isolated && (m_phase == EPhase::refresh) && m_views[2].acquisition)
        {
            const SReportObservation& prior = m_views[2];
            if ((result.status != EStatus::success) || (result.last_update != ELastUpdate::succeeded) ||
                (result.completed_capture != (prior.completed_capture + 2u)) ||
                (result.descriptor->revision != (prior.descriptor->revision + 1u)) ||
                (result.acquisition == prior.acquisition) || !save("recovery", result.bytes))
            {
                fail();
                return;
            }
            MV_LOG(info, "Isolated XCB recovery capture {} revision {}", result.completed_capture, result.descriptor->revision);
            release(0u, EPhase::unload);
            return;
        }
        if (!std::getenv("DISPLAY"))
        {
            if (((m_phase != EPhase::refresh) && ((result.failure.reason != EReason::native_failure) ||
                (result.failure.domain != EErrorDomain::xcb))) ||
                ((m_phase == EPhase::refresh) ? (result.status != EStatus::failed) : (result.status != EStatus::not_ready)))
            {
                fail();
                return;
            }
            next((m_phase == EPhase::initial) ? EPhase::refresh :
                ((m_phase == EPhase::refresh) ? EPhase::unload : EPhase::release_all));
            return;
        }
#endif
        if (result.status != EStatus::success)
        {
            fail();
            return;
        }
        const unsigned index = (m_phase == EPhase::initial) ? 1u : ((m_phase == EPhase::refresh) ? 2u : 3u);
        for (unsigned held = 1u; held < index; ++held)
        {
            if (m_views[held].acquisition == result.acquisition)
            {
                unsafe();
                return;
            }
        }
        if (!save((index == 1u) ? "cold" : ((index == 2u) ? "refresh" : "reload"), result.bytes) ||
            ((index == 3u) && (!save("historical", m_views[1].bytes) || !save("historical-refresh", m_views[2].bytes))))
        {
            fail();
            return;
        }
        m_views[index] = result;
        result = {};
#if MV_PLATFORM_LINUX
        if (isolated && (index == 2u))
        {
            // The runner supplies a private copy for this Host only. Existing
            // connections stay authorised. Only the next fresh setup fails.
            if (std::rename("authority-private", "authority-held") != 0)
            {
                fail();
                return;
            }
            next(EPhase::failed_update);
            return;
        }
#endif
        next((m_phase == EPhase::initial) ? EPhase::refresh :
            ((m_phase == EPhase::refresh) ? EPhase::unload : EPhase::release_all));
    }
};

} // namespace pump_tests
