
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_compute.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    10 Dec 26
//
//  Exact one-shot compute access and execution-result layouts.

#pragma once

#include "runtime/vulkan_device.hpp"
#include <cstddef>
#include <type_traits>

namespace rendering::vulkan
{

struct alignas(8) SComputeStart
{
    std::uint32_t size{ sizeof(SComputeStart) }, version{ 1u };
    std::uint64_t resource{}, buffer_grant{}, device_grant{}, epoch{}, owner{}, capture{};
    std::uint32_t local{}, reserved{};
    VkBuffer buffer{};
    std::uint64_t bytes{ 1024u }, descriptor_offset{}, descriptor_range{ 1024u };
    std::uint32_t groups_x{ 4u }, groups_y{ 1u }, groups_z{ 1u }, tail_reserved{};
    [[nodiscard]] bool valid() const noexcept
    {
        return (size == sizeof(SComputeStart)) && (version == 1u) && resource && buffer_grant &&
            device_grant && epoch && owner && capture && local && !reserved && buffer &&
            (bytes == 1024u) && !descriptor_offset && (descriptor_range == 1024u) &&
            (groups_x == 4u) && (groups_y == 1u) && (groups_z == 1u) && !tail_reserved;
    }
};

struct alignas(8) SComputeExecutionResult
{
    std::uint32_t size{ sizeof(SComputeExecutionResult) }, version{ 1u };
    std::uint64_t instance{}, device{}, operation{}, resource{}, buffer_grant{}, epoch{};
    EComputeOutcome outcome{ EComputeOutcome::not_pending };
    EComputeCall first_call{};
    VkResult first_native{ VK_SUCCESS };
    EComputeCall cleanup_call{};
    VkResult cleanup_native{ VK_SUCCESS };
    std::uint32_t reserved{};
    std::uint32_t family{ UINT32_MAX }, queue_index{};
    std::uint64_t submissions{}, completions{};
    std::uint32_t buffer_use_quiescent{}, execution_cleanup_complete{};
    std::uint64_t tail_reserved[2]{};
    [[nodiscard]] bool valid() const noexcept
    {
        if ((size != sizeof(SComputeExecutionResult)) || (version != 1u) ||
            !instance || !device || !operation || (buffer_grant != operation) ||
            (outcome >= EComputeOutcome::verification_failed) || (first_call > EComputeCall::fence_destroy) ||
            (cleanup_call != EComputeCall::none) || (cleanup_native != VK_SUCCESS) ||
            reserved || queue_index ||
            (submissions > 1u) || (completions > submissions) ||
            (submissions && (family == UINT32_MAX)) ||
            (buffer_use_quiescent > 1u) || (execution_cleanup_complete > 1u) ||
            (execution_cleanup_complete && !buffer_use_quiescent) ||
            tail_reserved[0] || tail_reserved[1])
        {
            return false;
        }
        if (((first_call == EComputeCall::none) && (first_native != VK_SUCCESS)) ||
            ((cleanup_call == EComputeCall::none) && (cleanup_native != VK_SUCCESS)))
        {
            return false;
        }
        const bool no_failure = (first_call == EComputeCall::none) && (first_native == VK_SUCCESS) &&
            (cleanup_call == EComputeCall::none) && (cleanup_native == VK_SUCCESS);
        if ((outcome != EComputeOutcome::retained) &&
            (!buffer_use_quiescent || !execution_cleanup_complete))
        {
            return false;
        }
        if (outcome == EComputeOutcome::busy)
        {
            return !resource && !epoch && (family == UINT32_MAX) && !submissions && !completions &&
                buffer_use_quiescent && execution_cleanup_complete && no_failure;
        }
        if (!resource || !epoch)
        {
            return false;
        }
        if (outcome == EComputeOutcome::success)
        {
            return (family != UINT32_MAX) && (submissions == 1u) && (completions == 1u) &&
                buffer_use_quiescent && execution_cleanup_complete && no_failure;
        }
        if (outcome == EComputeOutcome::cancelled)
        {
            return (completions == submissions) && buffer_use_quiescent &&
                execution_cleanup_complete && no_failure;
        }
        if ((outcome == EComputeOutcome::closing) || (outcome == EComputeOutcome::stale) ||
            (outcome == EComputeOutcome::invalid_request) || (outcome == EComputeOutcome::needs_setup) ||
            (outcome == EComputeOutcome::needs_prepare) || (outcome == EComputeOutcome::inhibited) ||
            (outcome == EComputeOutcome::invalidated) || (outcome == EComputeOutcome::unsupported) ||
            (outcome == EComputeOutcome::limit) || (outcome == EComputeOutcome::exhausted) ||
            (outcome == EComputeOutcome::allocation_failed) || (outcome == EComputeOutcome::missing_entry))
        {
            return !submissions && !completions;
        }
        if ((outcome == EComputeOutcome::native_failed) &&
            ((first_call == EComputeCall::none) || (submissions != completions)))
        {
            return false;
        }
        if ((outcome == EComputeOutcome::device_lost) && (first_call == EComputeCall::none))
        {
            return false;
        }
        if ((outcome == EComputeOutcome::device_lost) && completions)
        {
            return false;
        }
        return true;
    }
};

static_assert(sizeof(SComputeStart) == 112u);
static_assert(alignof(SComputeStart) == 8u);
static_assert(offsetof(SComputeStart, resource) == 8u);
static_assert(offsetof(SComputeStart, buffer) == 64u);
static_assert(offsetof(SComputeStart, bytes) == 72u);
static_assert(offsetof(SComputeStart, groups_x) == 96u);
static_assert(sizeof(SComputeExecutionResult) == 128u);
static_assert(alignof(SComputeExecutionResult) == 8u);
static_assert(offsetof(SComputeExecutionResult, instance) == 8u);
static_assert(offsetof(SComputeExecutionResult, outcome) == 56u);
static_assert(offsetof(SComputeExecutionResult, family) == 80u);
static_assert(offsetof(SComputeExecutionResult, submissions) == 88u);
static_assert(offsetof(SComputeExecutionResult, buffer_use_quiescent) == 104u);
static_assert(offsetof(SComputeExecutionResult, tail_reserved) == 112u);
static_assert(std::is_trivially_copyable_v<SComputeStart>);
static_assert(std::is_trivially_copyable_v<SComputeExecutionResult>);

}   // namespace rendering::vulkan
