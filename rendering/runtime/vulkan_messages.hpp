
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_messages.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    06 Dec 26
//
//  Module-local instance configuration, control outcomes and access conversation POD.

#pragma once

#include <cstddef>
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

enum class EPipelineOutcome : std::uint32_t
{
    success, busy, invalid_request, unsupported, stale, closing, compilation_failed, reflection_failed,
    physical_mismatch, limit, allocation_failed, missing_entry, native_failed, cancelled,
    rejected, superseded, batch_rejected, batch_discarded, exhausted, cleanup_pending, not_pending
};
enum class EPipelineMessage : std::uint8_t
{
    child_open, child_opened, offer, accepted, rejected, withdraw, closed, returned, retired, child_clean, child_cleaned
};
struct SPipelineDescriptor;
struct alignas(8) SPipelineMessage
{
    std::uint16_t size{ sizeof(SPipelineMessage) }, version{ 1u };
    EPipelineMessage kind{};
    std::uint8_t flags{};
    std::uint16_t reserved{};
    std::uint32_t status{}, descriptor_size{};
    std::uint64_t instance{}, device{}, identity{};
    const SPipelineDescriptor* descriptor{};
#if UINTPTR_MAX == UINT32_MAX
    std::uint32_t pointer_padding{};
#endif
    [[nodiscard]] bool valid() const noexcept;
};
static_assert(sizeof(SPipelineMessage) == 48u);
static_assert(alignof(SPipelineMessage) == 8u);
static_assert(offsetof(SPipelineMessage, size) == 0u);
static_assert(offsetof(SPipelineMessage, version) == 2u);
static_assert(offsetof(SPipelineMessage, kind) == 4u);
static_assert(offsetof(SPipelineMessage, flags) == 5u);
static_assert(offsetof(SPipelineMessage, reserved) == 6u);
static_assert(offsetof(SPipelineMessage, status) == 8u);
static_assert(offsetof(SPipelineMessage, descriptor_size) == 12u);
static_assert(offsetof(SPipelineMessage, instance) == 16u);
static_assert(offsetof(SPipelineMessage, device) == 24u);
static_assert(offsetof(SPipelineMessage, identity) == 32u);
static_assert(offsetof(SPipelineMessage, descriptor) == 40u);
#if UINTPTR_MAX == UINT32_MAX
static_assert(offsetof(SPipelineMessage, pointer_padding) == 44u);
#endif
static_assert(std::is_trivially_copyable_v<SPipelineMessage>);

enum class ESessionMessage : std::uint8_t { start, stop, cancel, result, result_returned };
enum class ESessionOutcome : std::uint32_t
{
    success, busy, cancelled, closing, stale, invalid_request, needs_setup, needs_prepare,
    inhibited, invalidated, limit, exhausted, missing_entry, native_failed, surface_lost,
    device_lost, retained, not_pending
};
struct alignas(8) SSessionMessage
{
    std::uint16_t size{ sizeof(SSessionMessage) }, version{ 1u };
    ESessionMessage kind{};
    std::uint8_t flags{};
    std::uint16_t reserved{};
    std::uint32_t outcome{}, descriptor_size{};
    std::uint64_t instance{}, device{}, session{};
    const void* descriptor{};
#if UINTPTR_MAX == UINT32_MAX
    std::uint32_t pointer_padding{};
#endif
    [[nodiscard]] bool valid() const noexcept;
};

enum class EExecutionGate : std::uint8_t { close, closed };
enum class EExecutionReason : std::uint8_t { uncertainty, affected_change };
inline constexpr std::uint32_t k_execution_graphics = 1u, k_execution_compute = 2u;
struct alignas(8) SExecutionGate
{
    std::uint16_t size{ sizeof(SExecutionGate) }, version{ 1u };
    EExecutionGate kind{};
    EExecutionReason reason{};
    std::uint16_t reserved{};
    std::uint32_t scope{ k_execution_graphics }, scope_reserved{};
    std::uint64_t instance{}, device{}, effect_epoch{}, tail_reserved{};
    [[nodiscard]] bool valid() const noexcept
    {
        return (size == sizeof(SExecutionGate)) && (version == 1u) && (kind <= EExecutionGate::closed) &&
            (reason <= EExecutionReason::affected_change) && !reserved && scope &&
            !(scope & ~(k_execution_graphics | k_execution_compute)) && !scope_reserved &&
            instance && device && effect_epoch && !tail_reserved;
    }
};
enum class EComputeMessage : std::uint8_t { start, cancel, result, result_returned };
enum class EComputeOutcome : std::uint32_t
{
    success, busy, cancelled, closing, stale, invalid_request, needs_setup, needs_prepare,
    inhibited, invalidated, unsupported, limit, exhausted, allocation_failed, missing_entry,
    native_failed, device_lost, retained, verification_failed, not_pending
};
enum class EComputeCall : std::uint32_t
{
    none, resolve, descriptor_pool, descriptor_allocate, descriptor_write, command_pool,
    command_allocate, fence_create, command_begin, host_barrier, bind_pipeline,
    bind_descriptor, dispatch, host_read_barrier, command_end, submit, fence_status,
    command_destroy, descriptor_destroy, fence_destroy
};
struct alignas(8) SComputeMessage
{
    std::uint16_t size{ sizeof(SComputeMessage) }, version{ 1u };
    EComputeMessage kind{};
    std::uint8_t flags{};
    std::uint16_t reserved{};
    std::uint32_t outcome{}, descriptor_size{};
    std::uint64_t instance{}, device{}, operation{};
    const void* descriptor{};
#if UINTPTR_MAX == UINT32_MAX
    std::uint32_t pointer_padding{};
#endif
    [[nodiscard]] bool valid() const noexcept
    {
        if ((size != sizeof(SComputeMessage)) || (version != 1u) || (kind > EComputeMessage::result_returned) ||
            flags || reserved || !instance || !device || !operation ||
            (outcome > static_cast<std::uint32_t>(EComputeOutcome::not_pending)))
        {
            return false;
        }
#if UINTPTR_MAX == UINT32_MAX
        if (pointer_padding) return false;
#endif
        if (kind == EComputeMessage::start)
        {
            return !outcome && descriptor && (descriptor_size == 112u);
        }
        if (kind == EComputeMessage::result)
        {
            return descriptor && (descriptor_size == 128u);
        }
        return !outcome && !descriptor && !descriptor_size;
    }
};
static_assert(sizeof(SComputeMessage) == 48u);
static_assert(alignof(SComputeMessage) == 8u);
static_assert(offsetof(SComputeMessage, size) == 0u);
static_assert(offsetof(SComputeMessage, version) == 2u);
static_assert(offsetof(SComputeMessage, kind) == 4u);
static_assert(offsetof(SComputeMessage, flags) == 5u);
static_assert(offsetof(SComputeMessage, reserved) == 6u);
static_assert(offsetof(SComputeMessage, outcome) == 8u);
static_assert(offsetof(SComputeMessage, descriptor_size) == 12u);
static_assert(offsetof(SComputeMessage, instance) == 16u);
static_assert(offsetof(SComputeMessage, device) == 24u);
static_assert(offsetof(SComputeMessage, operation) == 32u);
static_assert(offsetof(SComputeMessage, descriptor) == 40u);
#if UINTPTR_MAX == UINT32_MAX
static_assert(offsetof(SComputeMessage, pointer_padding) == 44u);
#endif
static_assert(std::is_trivially_copyable_v<SComputeMessage>);
static_assert(sizeof(SSessionMessage) == 48u);
static_assert(alignof(SSessionMessage) == 8u);
static_assert(offsetof(SSessionMessage, size) == 0u);
static_assert(offsetof(SSessionMessage, version) == 2u);
static_assert(offsetof(SSessionMessage, kind) == 4u);
static_assert(offsetof(SSessionMessage, flags) == 5u);
static_assert(offsetof(SSessionMessage, reserved) == 6u);
static_assert(offsetof(SSessionMessage, outcome) == 8u);
static_assert(offsetof(SSessionMessage, descriptor_size) == 12u);
static_assert(offsetof(SSessionMessage, instance) == 16u);
static_assert(offsetof(SSessionMessage, device) == 24u);
static_assert(offsetof(SSessionMessage, session) == 32u);
static_assert(offsetof(SSessionMessage, descriptor) == 40u);
#if UINTPTR_MAX == UINT32_MAX
static_assert(offsetof(SSessionMessage, pointer_padding) == 44u);
#endif
static_assert(std::is_trivially_copyable_v<SSessionMessage>);
static_assert(sizeof(SExecutionGate) == 48u);
static_assert(alignof(SExecutionGate) == 8u);
static_assert(offsetof(SExecutionGate, size) == 0u);
static_assert(offsetof(SExecutionGate, version) == 2u);
static_assert(offsetof(SExecutionGate, kind) == 4u);
static_assert(offsetof(SExecutionGate, reason) == 5u);
static_assert(offsetof(SExecutionGate, reserved) == 6u);
static_assert(offsetof(SExecutionGate, scope) == 8u);
static_assert(offsetof(SExecutionGate, scope_reserved) == 12u);
static_assert(offsetof(SExecutionGate, instance) == 16u);
static_assert(offsetof(SExecutionGate, device) == 24u);
static_assert(offsetof(SExecutionGate, effect_epoch) == 32u);
static_assert(offsetof(SExecutionGate, tail_reserved) == 40u);
static_assert(std::is_trivially_copyable_v<SExecutionGate>);

}   //  namespace rendering::vulkan
