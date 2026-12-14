
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    file_diagnostics.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    07 Dec 26
//
//  Allocation-independent native file outcomes and explicitly known scalar facts.

#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace platform::filesystem
{

//==============================================================================
//  File operations and native errors
//==============================================================================

enum class EFileErrorDomain : std::uint8_t { none = 0, errno_value, win32 };

enum class EFileOperation : std::uint8_t { none = 0, resolve, open, size, read, close, allocate, length_check };
inline constexpr std::uint8_t k_file_observed_known = 1u;
inline constexpr std::uint8_t k_file_allowed_known = 2u;
inline constexpr std::uint8_t k_file_error_known = 4u;

struct alignas(8) SFileDiagnostic
{
    std::uint64_t observed_bytes{}, allowed_bytes{};
    std::uint32_t native_error{};
    EFileErrorDomain domain{};
    EFileOperation operation{};
    std::uint8_t validity{}, reserved{};

    [[nodiscard]] bool is_valid() const noexcept
    {
        return (domain <= EFileErrorDomain::win32) && (operation <= EFileOperation::length_check) &&
            ((validity & ~7u) == 0u) && (reserved == 0u) &&
            (((validity & k_file_observed_known) != 0u) || (observed_bytes == 0u)) &&
            (((validity & k_file_allowed_known) != 0u) || (allowed_bytes == 0u)) &&
            (((validity & k_file_error_known) != 0u) ? (domain != EFileErrorDomain::none) :
                ((domain == EFileErrorDomain::none) && (native_error == 0u)));
    }
};

//==============================================================================
//  File read results
//==============================================================================

enum class EFileReadOutcome : std::uint8_t
{
    none = 0, success, empty, not_found, limit_exceeded, open_failed, size_failed,
    read_failed, short_read, changed_length, allocation_failed, close_failed
};

struct SFileReadResult
{
    SFileDiagnostic diagnostic;
    SFileDiagnostic secondary; // A close failure never replaces the primary failure.
    EFileReadOutcome outcome{}; // Default is not a completed file operation.
};

//==============================================================================
//  File save failures
//==============================================================================

enum class EFileSaveOperation : std::uint8_t { none = 0, path, open, write, flush, close, replace, remove };

struct SFileSaveFailure
{
    std::uint32_t native_error{};
    EFileErrorDomain domain{};
    EFileSaveOperation operation{};
};

struct SFileSaveDiagnostic
{
    SFileSaveFailure primary;
    SFileSaveFailure secondary;
    SFileSaveFailure cleanup;
};

static_assert(sizeof(SFileDiagnostic) == 24u);
static_assert(alignof(SFileDiagnostic) == 8u);
static_assert(offsetof(SFileDiagnostic, observed_bytes) == 0u);
static_assert(offsetof(SFileDiagnostic, allowed_bytes) == 8u);
static_assert(offsetof(SFileDiagnostic, native_error) == 16u);
static_assert(offsetof(SFileDiagnostic, domain) == 20u);
static_assert(offsetof(SFileDiagnostic, operation) == 21u);
static_assert(offsetof(SFileDiagnostic, validity) == 22u);
static_assert(offsetof(SFileDiagnostic, reserved) == 23u);
static_assert(std::is_standard_layout_v<SFileDiagnostic> && std::is_trivially_copyable_v<SFileDiagnostic>);

}   //  namespace platform::filesystem
