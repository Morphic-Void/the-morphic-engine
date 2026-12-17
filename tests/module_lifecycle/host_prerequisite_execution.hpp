
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    host_prerequisite_execution.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    05 Dec 26
//
//  Public endpoint fixture for nested activation, bounded admission and ordered module preparation.

#pragma once

#include "framework/module/module_requests.hpp"
#include "framework/module/module_execution.hpp"
#include "platform/filesystem/file.hpp"
#include "platform/threading/processor_relax.hpp"
#include "platform/threading/wait_deadline.hpp"
#include "debug/macros.hpp"

namespace module_lifecycle_tests
{

class CHostPrerequisiteExecution
{
public:
    CHostPrerequisiteExecution(const modules::SExecutionContext& context, const char* const scenario) noexcept
        : m_communication{ *context.communication }, m_execution{ context.execution }, m_instance{ context.instance },
          m_executive{ system_ids::ops::get_module_id(context.address) == module_ids::executive },
          m_membership_case{ std::strcmp(scenario, "host1a1-preparation") == 0 },
          m_pending_case{ std::strcmp(scenario, "host1a1-pending-acquisition") == 0 },
          m_management_case{ (std::strcmp(scenario, "host1a1-acquisition") == 0) ||
              (std::strcmp(scenario, "host1a1-observation") == 0) },
          m_pressure{ std::strcmp(scenario, "host1a1-pressure") == 0 },
          m_failure_case{ std::strcmp(scenario, "host1a1-failure") == 0 }
    {
        const std::size_t size = std::strlen(scenario);
        if (size < 40u)
        {
            std::memcpy(m_marker, scenario, size);
            std::memcpy(m_marker + size, ".admitted", 10u);
        }
    }

    modules::EExecutionStatus handle(const modules::SInvocation& invocation, modules::SExecutionProgress& progress) noexcept
    {
        progress = {};
        if (invocation.event == modules::EExecutionEvent::message)
        {
            if (!invocation.source.is_host() || !receive(*invocation.message))
            {
                return error(invocation);
            }
        }
        else if (invocation.event == modules::EExecutionEvent::prepare_shutdown)
        {
            m_release_creation.store(true, std::memory_order_release);
            m_prepare = invocation.notification.preparation;
            if (!m_prepare || (invocation.notification.instance.value != m_instance.value))
            {
                return error(invocation);
            }
            progress.disposition = modules::EPreparationDisposition::pending;
            progress.preparation = m_prepare;
            MV_LOG(info, "1A.1 prepare endpoint {} instance {} token {}", invocation.notification.first.value, m_instance.value, m_prepare);
        }
        else if (invocation.event == modules::EExecutionEvent::child_created)
        {
            if (invocation.notification.status != services::EServiceStatus::success)
            {
                return error(invocation);
            }
            if (invocation.notification.correlation == 501) m_first_child = invocation.notification.first;
        }
        else if (invocation.event == modules::EExecutionEvent::child_prepare_result)
        {
            if ((invocation.notification.correlation != 502) || (invocation.notification.first.value != m_first_child.value) ||
                (invocation.notification.preparation != m_peer_token[0].load()) ||
                (invocation.notification.status != services::EServiceStatus::success)) return error(invocation);
            MV_LOG(info, "1A.1 child-only preparation joined module drain with original token {}", invocation.notification.preparation);
        }
        else if (invocation.event == modules::EExecutionEvent::child_retired)
        {
            ++m_children_retired;
        }
        else if (invocation.event == modules::EExecutionEvent::dependency_unavailable)
        {
            if (!m_failure_case || !m_executive || m_observed_failure || m_subscription ||
                (invocation.notification.dependency != m_edge) || (invocation.notification.provider.value != m_provider.value) ||
                (invocation.notification.module_status != modules::EModuleStatus::delivery_failed)) return error(invocation);
            m_observed_failure = true;
            MV_LOG(info, "1A.1 unsubscribed consumer observed failure for committed edge {} provider {}", m_edge, m_provider.value);
        }
        else if (invocation.event == modules::EExecutionEvent::stop)
        {
            if (!m_prepared && !m_failure_case)
            {
                return error(invocation);
            }
            m_stopped = true;
            if (m_prepared) MV_LOG(info, "1A.1 stop after explicit preparation instance {}", m_instance.value);
        }
        else if (invocation.event == modules::EExecutionEvent::admission_closed) m_closed = true;
        if (m_prepare && !m_prepared && (invocation.event == modules::EExecutionEvent::service_async))
        {
            ++m_drain_turn;
            if (m_drain_turn > 1u)
            {
                progress.disposition = modules::EPreparationDisposition::complete;
                progress.preparation = (m_drain_turn == 2u) ? (m_prepare + 1u) : m_prepare;
                m_prepared = m_drain_turn >= 3u;
            }
        }
        bool runnable = false;
        if (m_pending_case && !m_closed && !m_stopped)
        {
            if (!pending_acquisition(runnable))
            {
                return error(invocation);
            }
        }
        else if (!m_closed && !m_stopped)
        {
            if (!(m_executive ? executive(runnable) : provider(runnable)))
            {
                return error(invocation);
            }
        }
        progress.ready = m_ready;
        progress.work_pending = runnable || (m_prepare && !m_prepared);
        if ((m_membership_case || m_pending_case) && m_executive && !m_closed) progress.next_wake_ns = 1000000u;
        if (!m_executive && (!m_marker_seen || (m_failure_case && !m_injected))) progress.next_wake_ns = 1000000u;
        progress.work_complete = complete();
        return modules::EExecutionStatus::success;
    }
    bool complete() const noexcept
    {
        if (m_pending_case)
        {
            return m_stopped && m_prepared && (!m_executive || (m_completed == 1u));
        }
        return m_stopped && m_ready && (!m_membership_case || !m_executive || (m_children_retired == 2u)) &&
            (m_failure_case ? (m_executive ? m_observed_failure : m_injected) : m_prepared);
    }

private:
    modules::EExecutionStatus error(const modules::SInvocation& invocation) const noexcept
    {
        MV_LOG(error, "1A.1 fixture failed instance {} event {} phase {} receipts {} completions {}", m_instance.value,
            static_cast<unsigned>(invocation.event), m_phase, m_receipts, m_completed);
        return modules::EExecutionStatus::failed;
    }
    bool submit_owner(const std::int32_t slot, const modules::SModuleTransition& request, bool& runnable) noexcept
    {
        if (!m_owner.has_owner()) m_owner = modules::make_module_request(slot, request);
        if (!m_owner.has_owner()) return false;
        const auto status = m_communication.submit({}, std::move(m_owner));
        runnable = modules::accepted(status);
        return runnable || (status == modules::ESubmission::busy);
    }
    template<typename T>
    bool pod(const std::int32_t slot, const T& request, bool& runnable) noexcept
    {
        const auto status = m_communication.submit({}, threading::make_pod_message(slot, request));
        runnable = modules::accepted(status);
        return runnable || (status == modules::ESubmission::busy);
    }
    struct SPeer
    {
        CHostPrerequisiteExecution* owner{};
        std::uint32_t index{};
        bool stopped{};
        static modules::EExecutionStatus MV_STD_ABI_CALL create(const modules::SExecutionContext* const context,
            void** const runtime) noexcept
        {
            auto& peer = *static_cast<SPeer*>(context->creation_context);
            if (peer.index == 1u)
            {
                platform::threading::CWaitDeadline watchdog;
                if (watchdog.set_after_milliseconds(8000u).code != platform::threading::EWaitError::none)
                {
                    return modules::EExecutionStatus::failed;
                }
                peer.owner->m_creating_late.store(true);
                while (!peer.owner->m_release_creation.load(std::memory_order_acquire))
                {
                    std::uint64_t remaining{};
                    if ((watchdog.remaining_nanoseconds(remaining).code != platform::threading::EWaitError::none) || !remaining)
                        return modules::EExecutionStatus::failed;
                    platform::threading::processor_relax();
                }
                MV_LOG(info, "1A.1 admitted child finished creation during module preparation");
            }
            *runtime = &peer;
            return modules::EExecutionStatus::success;
        }
        static modules::EExecutionStatus MV_STD_ABI_CALL handle(void* const runtime, const modules::SInvocation* const invocation,
            modules::SExecutionProgress* const progress) noexcept
        {
            if (!runtime || !modules::valid_execution_call(invocation, progress))
            {
                return modules::EExecutionStatus::invalid_argument;
            }
            auto& peer = *static_cast<SPeer*>(runtime);
            auto& tokens = peer.owner->m_peer_token;
            if (invocation->event == modules::EExecutionEvent::prepare_shutdown)
            {
                if (tokens[peer.index].exchange(invocation->notification.preparation))
                {
                    return modules::EExecutionStatus::failed;
                }
                MV_LOG(info, "1A.1 mutually dependent child {} prepared with token {}", peer.index, invocation->notification.preparation);
            }
            if (invocation->event == modules::EExecutionEvent::stop) peer.stopped = true;
            progress->ready = peer.index == 0u;
            progress->work_complete = peer.stopped;
            if (const std::uint64_t token = tokens[peer.index].load())
            {
                progress->preparation = token;
                progress->disposition = tokens[1u - peer.index].load() ? modules::EPreparationDisposition::complete :
                    modules::EPreparationDisposition::pending;
                progress->next_wake_ns = 1000000u;
            }
            return modules::EExecutionStatus::success;
        }
        static modules::EExecutionStatus MV_STD_ABI_CALL destroy(void* const runtime) noexcept
        {
            const auto& peer = *static_cast<SPeer*>(runtime);
            return peer.stopped && peer.owner->m_peer_token[peer.index].load() ?
                modules::EExecutionStatus::success : modules::EExecutionStatus::failed;
        }
    };
    bool start_membership_case(bool& runnable) noexcept
    {
        static const modules::SExecutionV1 descriptor{ sizeof(modules::SExecutionV1), 1u, 0u, &SPeer::create, &SPeer::handle, &SPeer::destroy };
        modules::SExecutionIntent intent;
        if (m_child_stage == 3u)
        {
            if (m_creating_late.load() && !m_requested_shutdown)
            {
                m_requested_shutdown = m_execution->stop.request();
                return m_requested_shutdown;
            }
            return true;
        }
        if (m_child_stage == 1u)
        {
            if (!m_first_child.value) return true;
            intent.kind = modules::SExecutionIntent::EKind::prepare_child;
            intent.endpoint = m_first_child;
            intent.correlation = 502;
        }
        else
        {
            const bool late = m_child_stage == 2u;
            if (late && !m_peer_token[0].load())
            {
                return true;
            }
            const unsigned index = late ? 1u : 0u;
            m_peers[index].owner = this;
            m_peers[index].index = index;
            intent.kind = modules::SExecutionIntent::EKind::create_child;
            intent.correlation = late ? 503 : 501;
            intent.child = { &descriptor, &m_peers[index], late ? thread_ids::rendering : thread_ids::simulation };
        }
        const auto status = m_communication.submit(intent);
        if (modules::accepted(status))
        {
            ++m_child_stage;
            runnable = true;
            return true;
        }
        return status == modules::ESubmission::busy;
    }
    bool pending_acquisition(bool& runnable) noexcept
    {
        if (!m_executive)
        {
            if (m_marker_seen) return true;
            constexpr std::uint8_t entered[]{ 1u };
            m_marker_seen = platform::filesystem::saveFile(m_marker, CByteConstView{ entered, sizeof(entered) });
            MV_LOG(info, "1A.1 provider entered activation with readiness withheld, instance {}", m_instance.value);
            return m_marker_seen;
        }
        if (!m_posted)
        {
            modules::SModuleTransition request;
            request.action = modules::EModuleAction::acquire;
            request.selector = modules::SModuleSelector::by_role(mount_point_ids::conditioning);
            if (!submit_owner(100, request, runnable))
            {
                return false;
            }
            if (runnable) ++m_posted;
            m_ready = true;
        }
        std::size_t bytes{};
        if (m_receipts && !m_requested_shutdown && platform::filesystem::queryFileSize(m_marker, bytes) && (bytes == 1u))
        {
            m_requested_shutdown = m_execution->stop.request();
            return m_requested_shutdown;
        }
        return true;
    }

    bool executive(bool& runnable) noexcept
    {
        if (m_phase == 0u)
        {
            if (!pod(1, modules::SubscribeModuleState{}, runnable))
            {
                return false;
            }
            if (runnable) ++m_phase;
            return true;
        }
        if (m_phase == 2u)
        {
            const unsigned ensures = m_pressure ? 64u : 1u;
            const unsigned total = ensures + 2u;
            if (m_posted < total)
            {
                modules::SModuleTransition request;
                request.selector = modules::SModuleSelector::by_role(mount_point_ids::conditioning);
                request.action = (m_posted < ensures) ? modules::EModuleAction::ensure : modules::EModuleAction::acquire;
                if (!submit_owner(static_cast<std::int32_t>(100u + m_posted), request, runnable))
                {
                    return false;
                }
                if (runnable) ++m_posted;
                return true;
            }
            if ((m_receipts == total) && (!m_pressure || m_busy))
            {
                if (m_pressure)
                {
                    if (!pod(2, modules::UnsubscribeModuleState{ m_subscription }, runnable))
                    {
                        return false;
                    }
                    if (runnable) ++m_phase;
                }
                else m_phase = 4u;
                runnable = true;
            }
            return true;
        }
        if (m_phase == 4u)
        {
            constexpr std::uint8_t admitted[]{ 1u };
            if (!platform::filesystem::saveFile(m_marker, CByteConstView{ admitted, sizeof(admitted) }))
            {
                return false;
            }
            MV_LOG(info, "1A.1 admitted {} receipts before allowing nested dependency", m_receipts);
            ++m_phase;
            return true;
        }
        if ((m_phase == 5u) && (m_completed == m_posted))
        {
            if (!m_edge || !m_provider.value)
            {
                return false;
            }
            ++m_phase;
        }
        if ((m_phase == 6u) || (m_phase == 8u) || (m_phase == 10u))
        {
            modules::SModuleTransition request;
            request.module = module_ids::conditioning_general;
            request.action = modules::EModuleAction::unload;
            request.expected = m_provider;
            if (m_phase == 6u)
            {
                request.action = modules::EModuleAction::ensure;
                if (!request.selector.select_name("conditioning.passive", 20u))
                {
                    return false;
                }
            }
            if (m_phase == 8u) ++request.expected.value;
            if (!submit_owner(static_cast<std::int32_t>(200u + m_phase), request, runnable))
            {
                return false;
            }
            if (runnable) ++m_phase;
            return true;
        }
        if (m_phase == 12u)
        {
            m_rows = 0u;
            if (!pod(3, modules::ReadModuleState{ m_subscription, m_notice }, runnable))
            {
                return false;
            }
            if (runnable) ++m_phase;
            return true;
        }
        if (m_phase == 14u)
        {
            if (m_subscription)
            {
                if (!pod(2, modules::UnsubscribeModuleState{ m_subscription }, runnable))
                {
                    return false;
                }
                if (runnable) ++m_phase;
            }
            else m_phase = 16u;
        }
        if (m_phase == 16u)
        {
            m_ready = true;
            ++m_phase;
            runnable = true;
        }
        else if (m_phase == 17u)
        {
            MV_LOG(info, "1A.1 executive verified exact conflicts, snapshots and dependency {}", m_edge);
            if (m_membership_case)
            {
                ++m_phase;
                return start_membership_case(runnable);
            }
            if (m_failure_case)
            {
                constexpr std::uint8_t trigger[]{ 1u };
                if (!platform::filesystem::saveFile("host1a1-fail-provider", CByteConstView{ trigger, sizeof(trigger) }))
                {
                    return false;
                }
            }
            else if (!m_execution->stop.request()) return false;
            ++m_phase;
        }
        if (m_membership_case && (m_phase == 18u))
        {
            return start_membership_case(runnable);
        }
        return true;
    }

    bool provider(bool& runnable) noexcept
    {
        std::size_t bytes{};
        if (m_failure_case && m_ready && !m_injected && platform::filesystem::queryFileSize("host1a1-fail-provider", bytes))
        {
            m_injected = true;
            modules::SExecutionIntent failure;
            failure.kind = modules::SExecutionIntent::EKind::fail;
            MV_LOG(info, "1A.1 provider execution failed after acquisition commitments instance {}", m_instance.value);
            return modules::accepted(m_communication.submit(failure));
        }
        if (!m_marker_seen) m_marker_seen = platform::filesystem::queryFileSize(m_marker, bytes) && (bytes == 1u);
        if (m_management_case && (m_phase >= 4u))
        {
            if (m_ready || (m_phase & 1u)) return true;
            modules::SModuleTransition request;
            request.module = module_ids::audio;
            request.selector = modules::SModuleSelector::by_role(mount_point_ids::audio);
            if (m_phase == 6u)
            {
                request.action = modules::EModuleAction::replace;
                request.expected = m_original_audio;
            }
            else if (m_phase >= 8u)
            {
                request.action = modules::EModuleAction::unload;
                request.expected = (m_phase == 8u) ? m_original_audio : m_successor_audio;
            }
            if (!submit_owner(static_cast<std::int32_t>(300u + m_phase), request, runnable))
            {
                return false;
            }
            if (runnable) ++m_phase;
            return true;
        }
        if (!m_marker_seen || ((m_phase != 0u) && (m_phase != 2u)))
        {
            return true;
        }
        modules::SModuleTransition request;
        request.action = modules::EModuleAction::acquire;
        request.selector = modules::SModuleSelector::by_role((m_phase == 0u) ? mount_point_ids::executive : mount_point_ids::rendering);
        if (!submit_owner(static_cast<std::int32_t>(300u + m_phase), request, runnable))
        {
            return false;
        }
        if (runnable) ++m_phase;
        return true;
    }

    bool receive(const threading::CErasedPodMsg& message) noexcept
    {
        const auto slot = message.query_async_slot();
        modules::ModuleStateChanged changed;
        if (message.copy_payload_to(changed))
        {
            if (m_subscription && (changed.subscription == m_subscription)) m_notice = changed.revision;
            return true;
        }
        modules::ModuleStateRow row;
        if (message.copy_payload_to(row))
        {
            if ((row.module == module_ids::executable) || (m_rows && (m_snapshot != row.revision)))
            {
                return false;
            }
            m_snapshot = row.revision;
            ++m_rows;
            return true;
        }
        modules::ModuleStateResult snapshot;
        if (message.copy_payload_to(snapshot))
        {
            if (snapshot.status != modules::EModuleStatus::success)
            {
                return false;
            }
            if (slot == 2)
            {
                if (!m_subscription || (m_subscription != snapshot.subscription))
                {
                    return false;
                }
                m_subscription = m_notice = 0u;
                m_phase = (m_phase == 3u) ? 4u : 16u;
                return true;
            }
            if ((m_rows != (module_ids::k_count - 1u)) || (m_rows != snapshot.rows) ||
                (m_snapshot != snapshot.revision)) return false;
            if (slot == 1) m_subscription = snapshot.subscription;
            m_phase = (slot == 1) ? 2u : 14u;
            return (slot != 1) || m_subscription;
        }
        modules::ModuleResult result;
        if (!message.copy_payload_to(result)) return false;
        if (result.notice == modules::EModuleNotice::acknowledged)
        {
            if ((slot >= 100) && (slot < 200)) ++m_receipts;
            return result.status == modules::EModuleStatus::success;
        }
        if (m_pending_case)
        {
            if (!m_executive || (slot != 100) || m_completed || !m_requested_shutdown ||
                (result.status != modules::EModuleStatus::closing) || result.available || result.dependency)
            {
                return false;
            }
            ++m_completed;
            MV_LOG(info, "1A.1 abandoned acquisition settled once with closing and no grant");
            return true;
        }
        if (!m_executive)
        {
            if (slot == 300)
            {
                if (result.status != modules::EModuleStatus::dependency_cycle)
                {
                    return false;
                }
                m_phase = 2u;
                return true;
            }
            if (slot == 302)
            {
                if ((result.status != modules::EModuleStatus::success) || !result.dependency || !result.available)
                {
                    return false;
                }
                MV_LOG(info, "1A.1 consumer acquired Rendering during activation, edge {} provider {}", result.dependency, result.instance.value);
                m_ready = !m_management_case;
                m_phase = 4u;
                return true;
            }
            if (!m_management_case || (result.module != module_ids::audio)) return false;
            if ((slot == 304) && (result.status == modules::EModuleStatus::success) && result.available)
            {
                m_original_audio = result.instance;
            }
            else if ((slot == 306) && (result.status == modules::EModuleStatus::success) && result.available &&
                (result.previous.value == m_original_audio.value) && result.instance.value && (result.instance.value != m_original_audio.value))
            {
                m_successor_audio = result.instance;
            }
            else if ((slot == 308) && (result.status == modules::EModuleStatus::stale) &&
                (result.instance.value == m_successor_audio.value))
            {
                MV_LOG(info, "1A.1 non-Executive replacement rejected retired Audio instance {} while successor {} remained live",
                    m_original_audio.value, m_successor_audio.value);
            }
            else if ((slot == 310) && (result.status == modules::EModuleStatus::success) &&
                (result.previous.value == m_successor_audio.value) && !result.available)
            {
                m_ready = true;
            }
            else return false;
            ++m_phase;
            return true;
        }
        if ((slot >= 100) && (slot < 200))
        {
            ++m_completed;
            if (m_pressure && (slot == 165))
            {
                m_busy = result.status == modules::EModuleStatus::busy;
                return m_busy;
            }
            if ((result.status != modules::EModuleStatus::success) || !result.available || !result.identity ||
                !result.instance.value || (m_provider.value && (m_provider.value != result.instance.value))) return false;
            m_provider = result.instance;
            if (result.action == modules::EModuleAction::acquire)
            {
                if (!result.dependency || (m_edge && (m_edge != result.dependency)))
                {
                    return false;
                }
                m_edge = result.dependency;
            }
            return true;
        }
        const bool valid = ((slot == 206) && (result.status == modules::EModuleStatus::busy)) ||
            ((slot == 208) && (result.status == modules::EModuleStatus::stale)) ||
            ((slot == 210) && (result.status == modules::EModuleStatus::dependency_busy));
        if (valid) ++m_phase;
        return valid;
    }

    const modules::CCommunication m_communication;
    const modules::SHostExecutionContext* const m_execution;
    const modules::SModuleInstance m_instance;
    const bool m_executive, m_membership_case, m_pending_case, m_management_case, m_pressure, m_failure_case;
    SPeer m_peers[2];
    std::atomic<std::uint64_t> m_peer_token[2]{};
    std::atomic<bool> m_creating_late{}, m_release_creation{};
    services::SClientToken m_first_child;
    unsigned m_child_stage{}, m_children_retired{};
    bool m_requested_shutdown{};
    bool m_injected{}, m_observed_failure{};
    char m_marker[64]{};
    threading::CErasedOwnerMsg m_owner;
    modules::SModuleInstance m_provider, m_original_audio, m_successor_audio;
    std::uint64_t m_edge{}, m_prepare{}, m_subscription{}, m_notice{}, m_snapshot{};
    std::uint32_t m_phase{}, m_posted{}, m_receipts{}, m_completed{}, m_drain_turn{}, m_rows{};
    bool m_ready{}, m_busy{}, m_marker_seen{}, m_closed{}, m_prepared{}, m_stopped{};
};

}   //  namespace module_lifecycle_tests
