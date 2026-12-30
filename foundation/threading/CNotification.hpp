
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    CNotification.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    03 Nov 26
//
//  Coalesced non-owning notification handles. Quiesce all users before destruction.

#pragma once

#include <atomic>
#include <cstdint>
#include <type_traits>
#include "threading/CWaitPredicate.hpp"
#include "platform/threading/owner_wait.hpp"

namespace threading
{

//  Stable for the lifetime of the predicate and all pinned publishers.
struct SWorkerWake
{
    SWorkerWake() noexcept = default;
    SWorkerWake(CWaitPredicate& target) noexcept : predicate{ &target } {}

    CWaitPredicate* predicate{ nullptr };

    void* context{ nullptr };
    platform::threading::COwnerWait* native{ nullptr };
    bool (*report_fault)(void* const, const bool native_fault) noexcept{ nullptr };

    //  Publish any native fault before the final epoch wake. A healthy
    //  predicate remains usable by cleanup even if the native signal failed.
    [[nodiscard]] bool signal(bool& epoch_ok) const noexcept
    {
        //  COwnerWait suppresses native operations after a sticky fault.
        //  Report the transition once. Later epoch-only cleanup can succeed.
        bool native_ok = true;
        if (native && !native->endpoint().signal() &&
            (native->diagnostic().operation == platform::threading::EOwnerWaitOperation::signal))
        {
            //  An owner-side fault already belongs to the target. Never
            //  attribute it to the peer returning capacity during cleanup.
            native_ok = report_fault && !report_fault(context, true);
        }
        epoch_ok = predicate && predicate->poke_epoch_and_wake_one();
        if (!epoch_ok && report_fault) (void)report_fault(context, false);
        return native_ok && epoch_ok;
    }
    [[nodiscard]] bool signal() const noexcept
    {
        bool epoch_ok;
        return signal(epoch_ok);
    }
};

class CNotification;

struct SNotificationEndpoint
{
    [[nodiscard]] bool is_valid() const noexcept;
    //  False reports a wake fault after publication.
    [[nodiscard]] bool signal() const noexcept;
    [[nodiscard]] bool failed() const noexcept;

private:
    friend class CNotification;
    CNotification* m_state{ nullptr };
};

struct SNotificationReader
{
    [[nodiscard]] bool is_valid() const noexcept;
    [[nodiscard]] bool pending() const noexcept;
    [[nodiscard]] bool failed() const noexcept;
    void clear_pending() const noexcept;

private:
    friend class CNotification;
    CNotification* m_state{ nullptr };
};

class CNotification
{
public:
    CNotification() noexcept = default;
    CNotification(const CNotification&) = delete;
    CNotification& operator=(const CNotification&) = delete;
    CNotification(CNotification&&) = delete;
    CNotification& operator=(CNotification&&) = delete;

    //  Initialise once, before exposing handles. Targets outlive every user.
    [[nodiscard]] bool initialise(const SWorkerWake wake) noexcept;
    [[nodiscard]] bool initialise(std::atomic<std::uint32_t>& work_pending,
        const platform::threading::SWakeEndpoint owner_wake = {}) noexcept;
    [[nodiscard]] SNotificationEndpoint endpoint() noexcept;
    [[nodiscard]] SNotificationReader reader() noexcept;

private:
    friend struct SNotificationEndpoint;
    friend struct SNotificationReader;
    [[nodiscard]] bool signal() noexcept;
    static constexpr std::uint32_t k_pending = 1u, k_failed = 2u;
    std::atomic<std::uint32_t> m_state{ 0u };
    SWorkerWake m_worker;
    std::atomic<std::uint32_t>* m_work_pending{ nullptr };
    platform::threading::SWakeEndpoint m_owner_wake;
};

inline bool CNotification::initialise(const SWorkerWake wake) noexcept
{
    if (m_worker.predicate || m_work_pending || !wake.predicate || !wake.predicate->has_control())
    {
        return false;
    }
    m_worker = wake;
    return true;
}

inline bool CNotification::initialise(std::atomic<std::uint32_t>& work_pending,
    const platform::threading::SWakeEndpoint owner_wake) noexcept
{
    if (m_worker.predicate || m_work_pending) return false;
    m_work_pending = &work_pending;
    m_owner_wake = owner_wake;
    return true;
}

inline SNotificationEndpoint CNotification::endpoint() noexcept
{
    SNotificationEndpoint result;
    if (m_worker.predicate || m_work_pending) result.m_state = this;
    return result;
}

inline SNotificationReader CNotification::reader() noexcept
{
    SNotificationReader result;
    if (m_worker.predicate || m_work_pending) result.m_state = this;
    return result;
}

inline bool CNotification::signal() noexcept
{
    //  Even coalesced publications participate in the consumer's clear/recheck.
    const auto previous = m_state.fetch_or(k_pending, std::memory_order_acq_rel);
    if (previous & k_failed) return false;
    if (previous & k_pending) return true;
    if (m_work_pending)
    {
        m_work_pending->store(1u, std::memory_order_release);
        if (!m_owner_wake.is_valid() || m_owner_wake.signal())
        {
            return true;
        }
        m_state.fetch_or(k_failed, std::memory_order_release);
        return false;
    }
    bool epoch_ok;
    const bool success = m_worker.signal(epoch_ok);
    if (!epoch_ok) m_state.fetch_or(k_failed, std::memory_order_release);
    return success;
}

inline bool SNotificationEndpoint::is_valid() const noexcept { return m_state != nullptr; }
inline bool SNotificationEndpoint::signal() const noexcept { return m_state && m_state->signal(); }
inline bool SNotificationEndpoint::failed() const noexcept
{
    return !m_state || (m_state->m_state.load(std::memory_order_acquire) & CNotification::k_failed);
}
inline bool SNotificationReader::is_valid() const noexcept { return m_state != nullptr; }
inline bool SNotificationReader::pending() const noexcept
{
    return m_state && (m_state->m_state.load(std::memory_order_acquire) & CNotification::k_pending);
}
inline bool SNotificationReader::failed() const noexcept
{
    return !m_state || (m_state->m_state.load(std::memory_order_acquire) & CNotification::k_failed);
}
inline void SNotificationReader::clear_pending() const noexcept
{
    if (m_state) m_state->m_state.fetch_and(~CNotification::k_pending, std::memory_order_acq_rel);
}

static_assert(std::atomic<std::uint32_t>::is_always_lock_free);
static_assert(std::is_standard_layout_v<SNotificationEndpoint> && std::is_trivially_copyable_v<SNotificationEndpoint>);
static_assert(std::is_standard_layout_v<SNotificationReader> && std::is_trivially_copyable_v<SNotificationReader>);

}   //  namespace threading
