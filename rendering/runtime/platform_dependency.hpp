
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    platform_dependency.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    05 Dec 26
//
//  First-use acquisition of a Host-retained Platform dependency by one worker.

#pragma once

#include "framework/module/module_requests.hpp"
#include "framework/module/module_execution.hpp"
#include "debug/macros.hpp"

namespace rendering
{

class CPlatformDependency final
{
public:
    enum class EState { idle, pending, ready, unavailable };

    void request() noexcept
    {
        if (!m_closed && (m_state == EState::idle)) m_wanted = true;
    }
    void close() noexcept
    {
        m_closed = true;
        m_wanted = false;
        m_envelope = {};
        if (m_state == EState::idle) m_state = EState::unavailable;
    }
    [[nodiscard]] bool progress(const modules::CCommunication& communication) noexcept
    {
        if (!m_wanted) return true;
        if (!m_envelope.has_owner())
        {
            const modules::AcquireModuleDependencyRequest request{
                modules::SModuleSelector::by_role(mount_point_ids::platform) };
            m_envelope = modules::module_envelope(k_slot, request);
            if (!m_envelope.has_owner())
            {
                m_wanted = false;
                m_state = EState::unavailable;
                return true;
            }
        }
        const modules::ESubmission status = communication.submit({}, std::move(m_envelope));
        if (status == modules::ESubmission::busy)
        {
            return true;
        }
        m_wanted = false;
        m_envelope = {};
        m_state = modules::accepted(status) ? EState::pending : EState::unavailable;
        if (status == modules::ESubmission::closed) close();
        return (status == modules::ESubmission::accepted) || (status == modules::ESubmission::closed);
    }
    [[nodiscard]] bool consume(const threading::CErasedPodMsg& message) noexcept
    {
        modules::ModuleResult result;
        if ((m_state != EState::pending) || (message.query_async_slot() != k_slot) || !message.copy_payload_to(result) ||
            (result.action != modules::EModuleAction::acquire))
        {
            return false;
        }
        if (result.notice == modules::EModuleNotice::acknowledged)
        {
            if (m_receipt) return false;
            m_receipt = true;
            return true;
        }
        if (result.notice != modules::EModuleNotice::completed)
        {
            return false;
        }
        m_state = EState::unavailable;
        MV_LOG(info, "Worker Platform acquire outcome slot {} status {} provider {} dependency {} closing {}",
            k_slot, static_cast<unsigned>(result.status), result.instance.value, result.dependency, static_cast<unsigned>(m_closed));
        if (result.status != modules::EModuleStatus::success)
        {
            return true;
        }
        if (!result.available || !result.instance.value || !result.dependency || (result.module != module_ids::platform) ||
            !result.identity || (result.identity->size != sizeof(*result.identity)) || (result.identity->version != 1u) ||
            (result.identity->role != mount_point_ids::platform))
        {
            return false;
        }
        m_provider = result.instance;
        m_dependency = result.dependency;
        m_state = EState::ready;
        return true;
    }
    void unavailable(const modules::SExecutionNotification& notice) noexcept
    {
        if (m_dependency && (notice.dependency == m_dependency) && (notice.provider.value == m_provider.value))
        {
            m_state = EState::unavailable;
        }
    }
    [[nodiscard]] bool pending() const noexcept { return m_state == EState::pending; }
    [[nodiscard]] bool closed() const noexcept { return m_closed; }
    [[nodiscard]] EState state() const noexcept { return m_state; }
    [[nodiscard]] bool available() const noexcept { return !m_closed && (m_state == EState::ready); }
    [[nodiscard]] modules::SModuleInstance provider() const noexcept { return m_provider; }
    [[nodiscard]] std::uint64_t dependency() const noexcept { return m_dependency; }

private:
    static constexpr std::int32_t k_slot = 0x20000000;
    EState m_state{};
    bool m_wanted{}, m_closed{}, m_receipt{};
    threading::CErasedOwnerMsg m_envelope;
    modules::SModuleInstance m_provider;
    std::uint64_t m_dependency{};
};

}   //  namespace rendering
