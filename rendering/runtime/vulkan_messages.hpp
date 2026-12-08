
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
#include <type_traits>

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

enum class ESelectionMessage : std::uint8_t { request, grant, closing, returned };
struct SSelectionView;
//  The exact async slot is a non-reused acquisition identity on this link.
//  Failure replies carry no descriptor; successful views remain pinned until return.
struct alignas(8) SSelectionMessage
{
    std::uint16_t size{ sizeof(SSelectionMessage) }, version{ 1u };
    ESelectionMessage kind{};
    std::uint8_t reserved[3]{};
    std::uint32_t outcome{}, view_size{};
    std::uint64_t instance{}, owner{}, capture{};
    const SSelectionView* view{};
#if UINTPTR_MAX == UINT32_MAX
    std::uint32_t pointer_padding{};
#endif

    bool valid_layout() const noexcept
    {
        return (size == sizeof(SSelectionMessage)) && (version == 1u) && (kind <= ESelectionMessage::returned) &&
            !reserved[0] && !reserved[1] && !reserved[2]
#if UINTPTR_MAX == UINT32_MAX
            && !pointer_padding
#endif
            ;
    }
};
static_assert(sizeof(SSelectionMessage) == 48u);
static_assert(std::is_trivially_copyable_v<SSelectionMessage>);

enum class EDeviceMessage : std::uint8_t { control, result, result_returned, cancel, access, grant, closing, returned };
struct alignas(8) SDeviceMessage
{
    std::uint16_t size{ sizeof(SDeviceMessage) }, version{ 1u };
    EDeviceMessage kind{};
    EControl control{};
    std::uint16_t reserved{};
    std::uint32_t outcome{}, descriptor_size{};
    std::uint64_t instance{}, generation{}, grant{};
    const void* descriptor{};
#if UINTPTR_MAX == UINT32_MAX
    std::uint32_t pointer_padding{};
#endif
    bool valid_layout() const noexcept
    {
        return (size == sizeof(SDeviceMessage)) && (version == 1u) && (kind <= EDeviceMessage::returned) &&
            (control <= EControl::status) && !reserved &&
            (((kind == EDeviceMessage::control) || (kind == EDeviceMessage::result) || (kind == EDeviceMessage::result_returned)) ||
                (control == EControl::ensure))
#if UINTPTR_MAX == UINT32_MAX
            && !pointer_padding
#endif
            ;
    }
};
static_assert(sizeof(SDeviceMessage) == 48u);
static_assert(std::is_trivially_copyable_v<SDeviceMessage>);

}   //  namespace rendering::vulkan
