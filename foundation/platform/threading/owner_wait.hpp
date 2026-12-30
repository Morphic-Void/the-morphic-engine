
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    owner_wait.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    06 Nov 26
//
//  One owner waits for coalesced producer signals and optional native activity.

#pragma once

#include <atomic>
#include <cstdint>
#include "platform/platform_defines.hpp"
#include "platform/threading/wait_deadline.hpp"

namespace platform::threading
{

class COwnerWait;

//  Install before starting producers. The owner and native target must outlive
//  every signal call, including the final calls made after terminal publication.
struct SWakeEndpoint
{
    COwnerWait* target{ nullptr };
    [[nodiscard]] bool is_valid() const noexcept { return target != nullptr; }
    [[nodiscard]] bool signal() const noexcept;
};

enum class EOwnerWaitSourceKind : std::uint32_t
{
    none, owner_queue, readable_descriptor
};

//  A borrow for one wait. The owner alone services and closes the source.
//  A replacement must use a fresh generation even if its descriptor is reused.
struct SOwnerWaitSource
{
    EOwnerWaitSourceKind kind{ EOwnerWaitSourceKind::none };
    std::int32_t descriptor{ -1 };
    std::uint64_t generation{ 0u };

    [[nodiscard]] EWaitError validate() const noexcept;
};
static_assert(sizeof(SOwnerWaitSource) == 16u);

enum class EOwnerWaitStatus : std::uint32_t
{
    activity, native_activity, timed_out, released, invalid_argument, unsupported, native_failure,
    source_failure // Only the borrowed source failed. The aggregate wake remains usable.
};

enum class EOwnerWaitDomain : std::uint16_t
{
    none, win32, errno_value, poll_events, wait_word
};

enum class EOwnerWaitOperation : std::uint16_t
{
    none, signal, reset, wait, clock, poll_wake, poll_source, invalid_idle_result
};

//  Native compare-exchange requires the full diagnostic's alignment.
struct alignas(8) SOwnerWaitDiagnostic
{
    EOwnerWaitDomain domain{};
    EOwnerWaitOperation operation{};
    std::uint32_t native_error{}; // Full revents mask for poll_events, including simultaneous readiness.

    [[nodiscard]] static SOwnerWaitDiagnostic clock(const WaitError error) noexcept;
};
static_assert(sizeof(SOwnerWaitDiagnostic) == 8u);
static_assert(alignof(SOwnerWaitDiagnostic) == 8u);

struct SOwnerWaitResult
{
    EOwnerWaitStatus status{ EOwnerWaitStatus::invalid_argument };
    SOwnerWaitDiagnostic diagnostic{};
};

//  Wait only. The owner retains exclusive signal, reset, drain and close rights.
struct SNativeWakeView
{
#if MV_PLATFORM_WINDOWS
    void* handle{ nullptr };
    [[nodiscard]] bool valid() const noexcept { return handle != nullptr; }
#else
    std::int32_t descriptor{ -1 };
    [[nodiscard]] bool valid() const noexcept { return descriptor >= 0; }
#endif
};

class COwnerWait final
{
public:
    COwnerWait() noexcept = default;
    COwnerWait(const COwnerWait&) = delete;
    COwnerWait& operator=(const COwnerWait&) = delete;
    ~COwnerWait() noexcept;

    [[nodiscard]] WaitError initialise() noexcept;
    [[nodiscard]] SWakeEndpoint endpoint() noexcept { return { m_initialised ? this : nullptr }; }
    [[nodiscard]] SNativeWakeView borrow() const noexcept
    {
#if MV_PLATFORM_WINDOWS || MV_PLATFORM_LINUX
        return { m_native };
#else
        return {};
#endif
    }
    //  Owner only, before ALL durable checks and output retries. This is the
    //  sole acknowledgement: never call it between the final check and wait.
    [[nodiscard]] WaitError begin_cycle() noexcept;
    //  Every wake is a hint to service ALL durable work, including native events.
    [[nodiscard]] SOwnerWaitResult wait(const CWaitDeadline& deadline, const SOwnerWaitSource source = {}) noexcept;
    [[nodiscard]] SOwnerWaitDiagnostic diagnostic() const noexcept { return m_failure.load(std::memory_order_acquire); }
    [[nodiscard]] WaitError error() const noexcept;
    //  Owner may also observe failure in an external aggregate wait.
    void record_failure(const SOwnerWaitDiagnostic failure) noexcept;
    //  Release interrupts the owner, but does not join producers or permit
    //  destruction. The endpoint remains alive until external quiescence.
    void release() noexcept;

private:
    friend struct SWakeEndpoint;
    [[nodiscard]] bool signal() noexcept;
    [[nodiscard]] bool wake_native() noexcept;
    static constexpr std::uint32_t k_pending = 1u, k_released = 2u;
    std::atomic<std::uint32_t> m_state{ 0u };
    std::atomic<SOwnerWaitDiagnostic> m_failure{ SOwnerWaitDiagnostic{} };
#if MV_PLATFORM_WINDOWS
    void* m_native{ nullptr };
#elif MV_PLATFORM_LINUX
    int m_native{ -1 };
#endif
    bool m_initialised{ false };
};

inline bool SWakeEndpoint::signal() const noexcept
{
    return target && target->signal();
}

}   //  namespace platform::threading
