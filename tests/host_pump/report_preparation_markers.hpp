
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    report_preparation_markers.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    05 Dec 26
//
//  Process-local fixture milestones shared by separately loaded public protocol participants.

#pragma once

#include "platform/filesystem/file.hpp"
#include "platform/threading/wait_deadline.hpp"
#include "platform/threading/processor_relax.hpp"
#include "framework/module/module_execution.hpp"
#include "framework/services/service_borrow.hpp"
#include "framework/threading/messages/message_helpers.hpp"

namespace pump_tests::preparation
{

inline bool mark(const char* const file) noexcept
{
    constexpr std::uint8_t byte[]{ 1u };
    return platform::filesystem::saveFile(file, CByteConstView{ byte, sizeof(byte) });
}

inline bool marked(const char* const file) noexcept
{
    std::size_t bytes{};
    return platform::filesystem::queryFileSize(file, bytes) && (bytes == 1u);
}

inline bool before_deadline(const platform::threading::CWaitDeadline& deadline) noexcept
{
    std::uint64_t remaining{};
    return (deadline.remaining_nanoseconds(remaining).code == platform::threading::EWaitError::none) && remaining;
}

inline bool await_marker(const char* const file, const platform::threading::CWaitDeadline& deadline) noexcept
{
    while (!marked(file))
    {
        if (!before_deadline(deadline)) return false;
        platform::threading::processor_relax();
    }
    return true;
}

template<typename T>
bool send(const modules::CCommunication& communication, const platform::threading::CWaitDeadline& deadline,
    const std::int32_t slot, const T& value) noexcept
{
    const auto message = threading::make_pod_message(slot, value);
    for (;;)
    {
        const auto status = communication.submit({}, message);
        if (modules::accepted(status))
        {
            return status == modules::ESubmission::accepted;
        }
        if ((status != modules::ESubmission::busy) || !before_deadline(deadline))
        {
            return false;
        }
        platform::threading::processor_relax();
    }
}

inline bool consumed_through(const modules::CCommunication& communication,
    const platform::threading::CWaitDeadline& deadline) noexcept
{
    // The ordinary input ring holds 1024 and Host retains one head. These zero-reply
    // records cannot all be posted until the preceding request has left both.
    for (unsigned i = 0u; i < 1026u; ++i)
    {
        if (!send(communication, deadline, -1, services::CancelServiceRequest{}))
        {
            return false;
        }
    }
    return true;
}

}   //  namespace pump_tests::preparation
