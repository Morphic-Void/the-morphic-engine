
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_messages.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    06 Dec 26
//
//  Module-local instance configuration, control outcomes and access conversation POD.

#pragma once

#include <cstdint>

namespace rendering::vulkan
{

enum class EProfile : std::uint8_t { core, presentation };
enum class EDiagnostics : std::uint8_t { off, required, synchronisation };
struct SConfig
{
    EProfile profile{};
    EDiagnostics diagnostics{};
};
enum class EOutcome : std::uint8_t
{
    success, busy, cancelled, stale_generation, transition_required, invalid_configuration, unavailable_runtime,
    native_load_error, missing_entrypoint, unsupported_api, unsupported_backend, missing_extension,
    tool_unavailable, query_failed, creation_failed, allocation_failed, exhausted, cleanup_failed
};

enum class EControl : std::uint8_t { ensure, transition, retire, status };
enum class EMessage : std::uint8_t { control, result, access, grant, closing, returned, cancel };
struct SAccess;
struct SMessage
{
    EMessage kind{};
    EControl control{};
    SConfig config;
    EOutcome outcome{};
    std::uint8_t old_retired{};
    std::uint64_t generation{}, previous{}, grant{};
    const SAccess* view{};
    std::uint16_t size{ sizeof(SMessage) }, version{ 1u };

    bool valid_layout() const noexcept
    {
        return (size == sizeof(SMessage)) && (version == 1u) && (kind <= EMessage::cancel) && (old_retired <= 1u);
    }
};

}   //  namespace rendering::vulkan
