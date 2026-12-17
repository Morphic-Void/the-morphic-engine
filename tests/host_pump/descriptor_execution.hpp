
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File: descriptor_execution.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date: 16 Dec 26
//
//  Headless Host pump fixture with an owner-serviced Linux pipe.

#pragma once

#include "platform/platform_defines.hpp"

#if MV_PLATFORM_LINUX
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#include "debug/macros.hpp"
#include "framework/module/module_execution.hpp"
#include "framework/services/service_protocol.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "platform/threading/wait_deadline.hpp"

namespace pump_tests
{

class CDescriptorExecution
{
public:
    ~CDescriptorExecution() noexcept
    {
        if (m_reader >= 0) (void)close_pipe();
    }

    [[nodiscard]] bool message(const modules::SInvocation& invocation,
        const modules::CCommunication& communication) noexcept
    {
        if ((m_phase != EPhase::traffic) || !invocation.message ||
            (invocation.message->query_async_slot() != static_cast<std::int32_t>(m_messages)) ||
            (m_messages >= k_messages))
        {
            return false;
        }
        ++m_messages;
        if (m_messages == k_messages) return true;
        return submit(communication);
    }

    [[nodiscard]] bool progress(const modules::SInvocation& invocation,
        const modules::CCommunication& communication, modules::SExecutionProgress& result) noexcept
    {
        using modules::EExecutionEvent;
        if (invocation.event == EExecutionEvent::stop)
        {
            const bool finished = (m_phase == EPhase::shutdown) && (m_generation == 2u);
            const bool closed = close_pipe();
            m_phase = EPhase::stopped;
            if (finished && closed) MV_LOG(info, "Descriptor owner: retired generation 2 on stop");
            return finished && closed;
        }
        if (m_phase == EPhase::stopped) return true;
        if (invocation.wait_failure.generation)
        {
            const modules::SNativeWaitFailure& failure = invocation.wait_failure;
            if ((m_phase != EPhase::hangup) || (failure.generation != 1u) ||
                (failure.diagnostic.domain != platform::threading::EOwnerWaitDomain::poll_events) ||
                (failure.diagnostic.operation != platform::threading::EOwnerWaitOperation::poll_source) ||
                (failure.diagnostic.native_error != POLLHUP) ||
                (fcntl(m_reader, F_GETFD) < 0) || !open_pipe())
            {
                return false;
            }
            MV_LOG(info, "Descriptor owner: generation 1 hangup delivered once, replaced fd 0 with generation 2");
            //  Keep the descriptor readable beyond the final self message.
            //  Only the async callback consumes bytes, one per service slice.
            unsigned char bytes[k_bytes]{};
            if ((write(m_writer, bytes, sizeof(bytes)) != sizeof(bytes)) || !submit(communication))
            {
                return false;
            }
            m_phase = EPhase::traffic;
        }
        if (invocation.event == EExecutionEvent::start)
        {
            if (!open_pipe() || (m_idle.set_after_milliseconds(25u).code != platform::threading::EWaitError::none))
            {
                return false;
            }
            m_phase = EPhase::idle;
        }
        if ((invocation.event == EExecutionEvent::service_async) && !service())
        {
            return false;
        }
        if (m_reader != 0) return false;
        result.native_source = { platform::threading::EOwnerWaitSourceKind::readable_descriptor, m_reader, m_generation };
        if (m_phase == EPhase::idle)
        {
            if (m_idle.remaining_nanoseconds(result.next_wake_ns).code != platform::threading::EWaitError::none)
            {
                return false;
            }
        }
        if (m_phase == EPhase::shutdown) result.stop_requested = 1u;
        return true;
    }

private:
    enum class EPhase { start, idle, readable, hangup, traffic, shutdown, stopped };

    static constexpr unsigned k_messages = 2048u;
    static constexpr unsigned k_bytes = 256u;
    EPhase m_phase{ EPhase::start };
    int m_reader{ -1 }, m_writer{ -1 };
    std::uint64_t m_generation{};
    platform::threading::CWaitDeadline m_idle;
    unsigned m_idle_passes{}, m_idle_intervals{}, m_ready_passes{}, m_messages{}, m_bytes{}, m_last_messages{}, m_overlap{};

    [[nodiscard]] bool submit(const modules::CCommunication& communication) const noexcept
    {
        const threading::CErasedPodMsg message = threading::make_pod_message(
            static_cast<std::int32_t>(m_messages), services::OpenServiceResult{});
        return modules::accepted(communication.submit({ modules::SDestination::EKind::self }, message));
    }

    [[nodiscard]] bool open_pipe() noexcept
    {
        int ends[2]{};
        if (pipe2(ends, (O_CLOEXEC | O_NONBLOCK)) != 0)
        {
            return false;
        }
        //  The harness reserves stdin for this isolated child. The second
        //  lifetime must reuse exactly the same descriptor number.
        //  Replace atomically so another thread cannot claim fd 0.
        if (ends[0] != STDIN_FILENO)
        {
            if (dup3(ends[0], STDIN_FILENO, O_CLOEXEC) < 0)
            {
                (void)close(ends[0]);
                (void)close(ends[1]);
                return false;
            }
            (void)close(ends[0]);
        }
        m_reader = STDIN_FILENO;
        m_writer = ends[1];
        ++m_generation;
        return true;
    }

    [[nodiscard]] bool close_pipe() noexcept
    {
        const bool read_closed = (m_reader >= 0) && (close(m_reader) == 0);
        const bool write_closed = (m_writer < 0) || (close(m_writer) == 0);
        m_reader = m_writer = -1;
        return read_closed && write_closed;
    }

    [[nodiscard]] bool service() noexcept
    {
        switch (m_phase)
        {
            case EPhase::idle:
            {
                std::uint64_t remaining = 0u;
                if ((++m_idle_passes > 128u) ||
                    (m_idle.remaining_nanoseconds(remaining).code != platform::threading::EWaitError::none))
                {
                    return false;
                }
                if (remaining) return true;
                //  A single descheduling should not consume the entire idle sample.
                if (++m_idle_intervals < 4u)
                {
                    return m_idle.set_after_milliseconds(25u).code == platform::threading::EWaitError::none;
                }
                MV_LOG(info, "Descriptor owner: idle deadline after {} passes", m_idle_passes);
                if (write(m_writer, "A", 1u) != 1)
                {
                    return false;
                }
                m_phase = EPhase::readable;
                break;
            }
            case EPhase::readable:
            {
                if (++m_ready_passes < 4u) break;
                char value{};
                if ((read(m_reader, &value, 1u) != 1) || (value != 'A'))
                {
                    return false;
                }
                const int writer = m_writer;
                m_writer = -1;
                if (close(writer) != 0) return false;
                m_phase = EPhase::hangup;
                break;
            }
            case EPhase::traffic:
            {
                unsigned char value{};
                if ((read(m_reader, &value, 1u) != 1) || value || ((m_messages - m_last_messages) > 32u))
                {
                    return false;
                }
                if (m_messages > m_last_messages) ++m_overlap;
                m_last_messages = m_messages;
                ++m_bytes;
                if (m_bytes == (k_bytes - 1u))
                {
                    if ((m_messages != k_messages) || (m_overlap < 64u))
                    {
                        return false;
                    }
                    MV_LOG(info, "Descriptor owner: {} messages, {} bytes, {} overlapping slices, stopping while readable",
                        m_messages, m_bytes, m_overlap);
                    m_phase = EPhase::shutdown;
                }
                break;
            }
            case EPhase::hangup:
            case EPhase::shutdown:
            {
                break;
            }
            default:
            {
                return false;
            }
        }
        return true;
    }
};

}   //  namespace pump_tests
#endif
