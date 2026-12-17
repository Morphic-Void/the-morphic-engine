
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    owner_wait.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    06 Nov 26
//
//  Aggregate producer wake with optional owner queue or borrowed descriptor.

#include "platform/threading/owner_wait.hpp"

#if MV_PLATFORM_WINDOWS
#include "platform/threading/wait_deadline_math.hpp"
#include "platform/windows_include.hpp"
#elif MV_PLATFORM_LINUX
#include <cerrno>
#include <poll.h>
#include <sys/eventfd.h>
#include <unistd.h>
#else
#include "platform/threading/wait_word.hpp"
#endif

namespace platform::threading
{

EWaitError SOwnerWaitSource::validate() const noexcept
{
    switch (kind)
    {
        case EOwnerWaitSourceKind::none:
        {
            if ((descriptor != -1) || generation)
            {
                return EWaitError::invalid_argument;
            }
            return EWaitError::none;
        }
        case EOwnerWaitSourceKind::owner_queue:
        {
            if ((descriptor != -1) || !generation)
            {
                return EWaitError::invalid_argument;
            }
            return MV_PLATFORM_WINDOWS ? EWaitError::none : EWaitError::unsupported;
        }
        case EOwnerWaitSourceKind::readable_descriptor:
        {
            if ((descriptor < 0) || !generation)
            {
                return EWaitError::invalid_argument;
            }
            return MV_PLATFORM_LINUX ? EWaitError::none : EWaitError::unsupported;
        }
        default:
        {
            return EWaitError::invalid_argument;
        }
    }
}

SOwnerWaitDiagnostic SOwnerWaitDiagnostic::clock(const WaitError error) noexcept
{
#if MV_PLATFORM_WINDOWS
    constexpr EOwnerWaitDomain domain = EOwnerWaitDomain::win32;
#elif MV_PLATFORM_LINUX
    constexpr EOwnerWaitDomain domain = EOwnerWaitDomain::errno_value;
#else
    constexpr EOwnerWaitDomain domain = EOwnerWaitDomain::wait_word;
#endif
    return { (error.native_error ? domain : EOwnerWaitDomain::none), EOwnerWaitOperation::clock, error.native_error };
}

static SOwnerWaitResult deadline_failure(const WaitError error) noexcept
{
    const SOwnerWaitDiagnostic detail = SOwnerWaitDiagnostic::clock(error);
    switch (error.code)
    {
        case EWaitError::unsupported:    return { EOwnerWaitStatus::unsupported, detail };
        case EWaitError::native_failure: return { EOwnerWaitStatus::native_failure, detail };
        default:                         return { EOwnerWaitStatus::invalid_argument, detail };
    }
}

COwnerWait::~COwnerWait() noexcept
{
#if MV_PLATFORM_WINDOWS
    if (m_native) (void)CloseHandle(m_native);
#elif MV_PLATFORM_LINUX
    if (m_native >= 0) (void)close(m_native);
#endif
}

WaitError COwnerWait::initialise() noexcept
{
    if (m_initialised)
    {
        return { EWaitError::invalid_argument, 0u };
    }
#if MV_PLATFORM_WINDOWS
    m_native = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!m_native)
    {
        return { EWaitError::native_failure, GetLastError() };
    }
#elif MV_PLATFORM_LINUX
    do
    {
        m_native = eventfd(0u, (EFD_NONBLOCK | EFD_CLOEXEC));
    } while ((m_native < 0) && (errno == EINTR));
    if (m_native < 0)
    {
        return { EWaitError::native_failure, static_cast<std::uint32_t>(errno) };
    }
#endif
    m_initialised = true;
    return {};
}

void COwnerWait::record_failure(const SOwnerWaitDiagnostic failure) noexcept
{
    //  Concurrent publishers and the waiter preserve the first failure as one unit.
    SOwnerWaitDiagnostic empty{};
    (void)m_failure.compare_exchange_strong(empty, failure, std::memory_order_release);
}

WaitError COwnerWait::error() const noexcept
{
    if (!m_initialised)
    {
        return { EWaitError::invalid_argument, 0u };
    }
    const SOwnerWaitDiagnostic failure = diagnostic();
    if (failure.operation != EOwnerWaitOperation::none)
    {
        return { EWaitError::native_failure, failure.native_error };
    }
    return {};
}

bool COwnerWait::wake_native() noexcept
{
#if MV_PLATFORM_WINDOWS
    if (!SetEvent(m_native))
    {
        const DWORD failure = GetLastError();
        record_failure({ EOwnerWaitDomain::win32, EOwnerWaitOperation::signal, failure ? failure : ERROR_GEN_FAILURE });
        return false;
    }
#elif MV_PLATFORM_LINUX
    while (eventfd_write(m_native, 1u) != 0)
    {
        const int failure = errno;
        if (failure == EINTR) continue;
        if (failure == EAGAIN) return true; // A saturated counter is already readable.
        record_failure({ EOwnerWaitDomain::errno_value, EOwnerWaitOperation::signal, static_cast<std::uint32_t>(failure) });
        return false;
    }
#else
    wake_one_waiter(m_state);
#endif
    return true;
}

bool COwnerWait::signal() noexcept
{
    if (!m_initialised) return false;
    //  Every publisher participates even when the native wake is coalesced.
    const std::uint32_t previous = m_state.fetch_or(k_pending, std::memory_order_acq_rel);
    if (diagnostic().operation != EOwnerWaitOperation::none)
    {
        return false;
    }
    return (previous & k_pending) || wake_native();
}

void COwnerWait::release() noexcept
{
    if (!m_initialised) return;
    m_state.fetch_or(k_released, std::memory_order_release);
    (void)wake_native();
}

WaitError COwnerWait::begin_cycle() noexcept
{
    const WaitError failure = error();
    if (failure.code != EWaitError::none) return failure;
    //  Reset BEFORE acknowledging publications. A concurrent signal either
    //  belongs to the following acquire/drain or leaves the wake signalled.
#if MV_PLATFORM_WINDOWS
    if (!ResetEvent(m_native))
    {
        const DWORD native_error = GetLastError();
        record_failure({ EOwnerWaitDomain::win32, EOwnerWaitOperation::reset, native_error ? native_error : ERROR_GEN_FAILURE });
        return error();
    }
#elif MV_PLATFORM_LINUX
    //  One non-semaphore read drains the entire counter. A late write can
    //  cause one extra turn but must never be drained after acknowledgement.
    eventfd_t count{};
    while (eventfd_read(m_native, &count) != 0)
    {
        const int native_error = errno;
        if (native_error == EINTR) continue;
        if (native_error == EAGAIN) break;
        record_failure({ EOwnerWaitDomain::errno_value, EOwnerWaitOperation::reset, static_cast<std::uint32_t>(native_error) });
        return error();
    }
#endif
    m_state.fetch_and(~k_pending, std::memory_order_acq_rel);
    return {};
}

SOwnerWaitResult COwnerWait::wait(const CWaitDeadline& deadline, const SOwnerWaitSource source) noexcept
{
    if (!m_initialised) return {};
    if (!deadline.is_valid())
    {
        return deadline_failure(deadline.error());
    }
    const EWaitError validation = source.validate();
    if (validation != EWaitError::none)
    {
        return { (validation == EWaitError::unsupported) ? EOwnerWaitStatus::unsupported : EOwnerWaitStatus::invalid_argument };
    }
#if MV_PLATFORM_WINDOWS || MV_PLATFORM_LINUX
    const bool native_events = source.kind != EOwnerWaitSourceKind::none;
#endif
#if MV_PLATFORM_LINUX
    if (source.descriptor == m_native) return {};
#endif
    for (;;)
    {
        const std::uint32_t state = m_state.load(std::memory_order_acquire);
        const SOwnerWaitDiagnostic failure = diagnostic();
        if (failure.operation != EOwnerWaitOperation::none)
        {
            return { EOwnerWaitStatus::native_failure, failure };
        }
        if (state & k_released)
        {
            return { EOwnerWaitStatus::released };
        }
#if MV_PLATFORM_LINUX
        //  Pending work must not hide a simultaneous source failure.
        if ((state & k_pending) && !native_events)
#else
        if (state & k_pending)
#endif
        {
            return { EOwnerWaitStatus::activity };
        }
        std::uint64_t remaining = 0u;
        const WaitError clock_error = deadline.remaining_nanoseconds(remaining);
        if (clock_error.code != EWaitError::none)
        {
            return deadline_failure(clock_error);
        }
#if MV_PLATFORM_LINUX
        //  A zero timeout checks both descriptors at expiry. After a timed
        //  park or EINTR recompute from the same absolute awake deadline.
        if (state & k_pending) remaining = 0u;
        constexpr std::uint64_t second = 1000000000u;
        const timespec timeout{ static_cast<time_t>(remaining / second), static_cast<long>(remaining % second) };
        pollfd descriptors[]{ { m_native, POLLIN, 0 }, { source.descriptor, POLLIN, 0 } };
        const int result = ppoll(descriptors, (native_events ? 2u : 1u), &timeout, nullptr);
        if (result < 0)
        {
            const int native_error = errno;
            if (native_error == EINTR) continue;
            record_failure({ EOwnerWaitDomain::errno_value, EOwnerWaitOperation::wait, static_cast<std::uint32_t>(native_error) });
            return { EOwnerWaitStatus::native_failure, diagnostic() };
        }
        const short wake = descriptors[0].revents;
        const short events = descriptors[1].revents;
        constexpr short faults = POLLERR | POLLHUP | POLLNVAL;
        if (wake & faults)
        {
            record_failure({ EOwnerWaitDomain::poll_events, EOwnerWaitOperation::poll_wake, static_cast<std::uint32_t>(wake) });
        }
        const std::uint32_t current = m_state.load(std::memory_order_acquire);
        const SOwnerWaitDiagnostic wake_error = diagnostic();
        if (wake_error.operation != EOwnerWaitOperation::none)
        {
            return { EOwnerWaitStatus::native_failure, wake_error };
        }
        if (current & k_released)
        {
            return { EOwnerWaitStatus::released };
        }
        if (events & faults)
        {
            return { EOwnerWaitStatus::source_failure,
                { EOwnerWaitDomain::poll_events, EOwnerWaitOperation::poll_source, static_cast<std::uint32_t>(events) } };
        }
        if (events & POLLIN)
        {
            return { EOwnerWaitStatus::native_activity };
        }
        if ((current & k_pending) || (wake & POLLIN))
        {
            return { EOwnerWaitStatus::activity };
        }
        if (!remaining)
        {
            return { EOwnerWaitStatus::timed_out };
        }
#else
        if (!remaining)
        {
            //  A final acquired signal wins over timeout.
            if (m_state.load(std::memory_order_acquire))
            {
                continue;
            }
            return { EOwnerWaitStatus::timed_out };
        }
#if MV_PLATFORM_WINDOWS
        const std::uint32_t milliseconds = internal::finite_wait_milliseconds(remaining);
        const HANDLE handle = m_native;
        const DWORD result = native_events ?
            MsgWaitForMultipleObjectsEx(1u, &handle, milliseconds, QS_ALLINPUT, MWMO_INPUTAVAILABLE) :
            WaitForSingleObject(handle, milliseconds);
        if (result == WAIT_TIMEOUT) continue;
        if ((result != WAIT_OBJECT_0) && !(native_events && (result == (WAIT_OBJECT_0 + 1u))))
        {
            const DWORD native_error = (result == WAIT_FAILED) ? GetLastError() : ERROR_GEN_FAILURE;
            record_failure({ EOwnerWaitDomain::win32, EOwnerWaitOperation::wait, native_error ? native_error : ERROR_GEN_FAILURE });
            return { EOwnerWaitStatus::native_failure, diagnostic() };
        }
        //  A delayed SetEvent can outlive the publication's acknowledgement.
        //  Return a hint instead of spinning on the signalled manual event.
        const EOwnerWaitStatus activity = (result == WAIT_OBJECT_0) ?
            EOwnerWaitStatus::activity : EOwnerWaitStatus::native_activity;
#else
        const WaitWordResult result = wait_while_equal(m_state, 0u, deadline);
        switch (result.status)
        {
            case EWaitWordStatus::awoken_or_changed:
            {
                break;
            }
            case EWaitWordStatus::timed_out:
            {
                continue;
            }
            case EWaitWordStatus::unsupported:
            {
                return { EOwnerWaitStatus::unsupported, { EOwnerWaitDomain::wait_word, EOwnerWaitOperation::wait, result.native_error } };
            }
            case EWaitWordStatus::native_failure:
            {
                record_failure({ EOwnerWaitDomain::wait_word, EOwnerWaitOperation::wait, result.native_error });
                return { EOwnerWaitStatus::native_failure, diagnostic() };
            }
            default:
            {
                return { EOwnerWaitStatus::invalid_argument, { EOwnerWaitDomain::wait_word, EOwnerWaitOperation::wait, result.native_error } };
            }
        }
        constexpr EOwnerWaitStatus activity = EOwnerWaitStatus::activity;
#endif
        if (m_state.load(std::memory_order_acquire) & k_released)
        {
            return { EOwnerWaitStatus::released };
        }
        const SOwnerWaitDiagnostic wake_error = diagnostic();
        if (wake_error.operation != EOwnerWaitOperation::none)
        {
            return { EOwnerWaitStatus::native_failure, wake_error };
        }
        return { activity };
#endif
    }
}

}   //  namespace platform::threading
