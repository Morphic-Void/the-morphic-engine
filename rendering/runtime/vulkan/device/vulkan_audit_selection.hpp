
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_audit_selection.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    06 Dec 26
//
//  Pure pre-creation eligibility and identity-based preference; no native execution.

#pragma once

#include "runtime/vulkan/audit/vulkan_audit_query.hpp"
#include <cstring>

namespace rendering::vulkan
{

enum class EEligibility : std::uint8_t { eligible, ineligible, unresolved };

enum class EEligibilityReason : std::uint8_t
{
    none, missing_queries, api, invalid_ranges, queue, memory, limits, shader, surface, colour, maintenance
};

struct SEligibility { EEligibility status; EEligibilityReason reason; };

enum class ESelection : std::uint8_t { selected, absent, ineligible, unresolved, ambiguous, explicit_required };

struct SSelection { ESelection status{ ESelection::absent }; std::uint32_t device{}; };

struct SComputeRequirements
{
    std::uint32_t api{ VK_API_VERSION_1_1 }, local[3]{ 1u, 1u, 1u }, groups[3]{ 1u, 1u, 1u };
    std::uint64_t storage_bytes{ 4u };
    std::uint32_t storage_descriptors{ 1u };
    bool google_hlsl{}, google_user_type{}, non_semantic{};
};

static inline bool nonzero_identity(const std::uint8_t* const bytes, const std::size_t count) noexcept
{
    for (std::size_t i = 0u; i < count; ++i)
    {
        if (bytes[i]) return true;
    }
    return false;
}

static inline SEligibility compute_eligibility(const SAuditFacts& facts, const SAuditDevice& device,
    const SComputeRequirements& required) noexcept
{
    if (!device.effective_api)
    {
        return { EEligibility::unresolved, EEligibilityReason::missing_queries };
    }
    if (!device.baseline || (device.effective_api < required.api))
    {
        return { EEligibility::ineligible, EEligibilityReason::api };
    }
    if (!facts.complete)
    {
        return { EEligibility::unresolved, EEligibilityReason::missing_queries };
    }
    if ((device.queue_first > facts.queues.size()) || (device.queue_count > (facts.queues.size() - device.queue_first)) ||
        (device.memory.memoryTypeCount > VK_MAX_MEMORY_TYPES) || (device.memory.memoryHeapCount > VK_MAX_MEMORY_HEAPS))
    {
        return { EEligibility::ineligible, EEligibilityReason::invalid_ranges };
    }
    bool compute{}, readback{};
    for (std::uint32_t i = 0u; i < device.queue_count; ++i)
    {
        const VkQueueFamilyProperties& queue = facts.queues[device.queue_first + i].value;
        compute |= queue.queueCount && ((queue.queueFlags & VK_QUEUE_COMPUTE_BIT) != 0u);
    }
    for (std::uint32_t i = 0u; i < device.memory.memoryTypeCount; ++i)
    {
        readback |= (device.memory.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) != 0u;
    }
    const VkPhysicalDeviceLimits& limits = device.properties.limits;
    std::uint64_t invocations{ 1u };
    for (unsigned i = 0u; i < 3u; ++i)
    {
        if (!required.local[i] || !required.groups[i] || (required.local[i] > limits.maxComputeWorkGroupSize[i]) ||
            (required.groups[i] > limits.maxComputeWorkGroupCount[i]) || (invocations > (UINT64_MAX / required.local[i])))
        {
            return { EEligibility::ineligible, EEligibilityReason::limits };
        }
        invocations *= required.local[i];
    }
    if (!compute)
    {
        return { EEligibility::ineligible, EEligibilityReason::queue };
    }
    if (!readback)
    {
        return { EEligibility::ineligible, EEligibilityReason::memory };
    }
    if ((invocations > limits.maxComputeWorkGroupInvocations) || !required.storage_bytes || !required.storage_descriptors ||
        (required.storage_bytes > limits.maxStorageBufferRange) ||
        (required.storage_descriptors > limits.maxPerStageDescriptorStorageBuffers) ||
        (required.storage_descriptors > limits.maxDescriptorSetStorageBuffers))
    {
        return { EEligibility::ineligible, EEligibilityReason::limits };
    }
    if ((required.google_hlsl && !device.google_hlsl) || (required.google_user_type && !device.google_user_type) ||
        (required.non_semantic && !device.non_semantic))
    {
        return { EEligibility::ineligible, EEligibilityReason::shader };
    }
    return { EEligibility::eligible, EEligibilityReason::none };
}

static inline SEligibility graphics_preparation_eligibility(const SAuditFacts& facts, const SAuditDevice& device) noexcept
{
    if (!device.effective_api)
    {
        return { EEligibility::unresolved, EEligibilityReason::missing_queries };
    }
    if (!device.baseline)
    {
        return { EEligibility::ineligible, EEligibilityReason::api };
    }
    if (!facts.complete)
    {
        return { EEligibility::unresolved, EEligibilityReason::missing_queries };
    }
    if ((device.queue_first > facts.queues.size()) || (device.queue_count > (facts.queues.size() - device.queue_first)) ||
        (device.format_first > facts.formats.size()) || (device.format_count < 4u) ||
        (device.format_count > (facts.formats.size() - device.format_first)))
    {
        return { EEligibility::ineligible, EEligibilityReason::invalid_ranges };
    }
    bool graphics{}, colour{};
    for (std::uint32_t i = 0u; i < device.queue_count; ++i)
    {
        const VkQueueFamilyProperties& queue = facts.queues[device.queue_first + i].value;
        graphics |= queue.queueCount && ((queue.queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0u);
    }
    for (std::uint32_t i = 0u; i < 4u; ++i)
    {
        colour |= (facts.formats[device.format_first + i].value.optimalTilingFeatures & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT) != 0u;
    }
    if (!graphics)
    {
        return { EEligibility::ineligible, EEligibilityReason::queue };
    }
    if (!colour)
    {
        return { EEligibility::ineligible, EEligibilityReason::colour };
    }
    const VkPhysicalDeviceLimits& limits = device.properties.limits;
    if (!limits.maxColorAttachments || !limits.maxFragmentOutputAttachments || !limits.maxViewports ||
        (limits.maxVertexOutputComponents < 4u) || (limits.maxFragmentInputComponents < 4u) ||
        !(limits.framebufferColorSampleCounts & VK_SAMPLE_COUNT_1_BIT))
    {
        return { EEligibility::ineligible, EEligibilityReason::limits };
    }
    return { EEligibility::eligible, EEligibilityReason::none };
}

static inline SEligibility graphics_eligibility(const SAuditFacts& facts, const SAuditDevice& device) noexcept
{
    const SEligibility preparation = graphics_preparation_eligibility(facts, device);
    if (preparation.status != EEligibility::eligible)
    {
        return preparation;
    }
    const bool maintenance = device.maintenance &&
        ((device.khr_maintenance && device.khr_dependencies && facts.enabled_khr) ||
         (device.ext_maintenance && device.ext_dependencies && facts.enabled_ext));
    if (!device.swapchain || !maintenance)
    {
        return { EEligibility::ineligible, EEligibilityReason::maintenance };
    }
    //  The standalone audit still has no protected actual-surface evidence.
    return { EEligibility::unresolved, EEligibilityReason::surface };
}

static inline int compare_identity(const SAuditDevice& a, const SAuditDevice& b) noexcept
{
    if (a.identity_queried && b.identity_queried && nonzero_identity(a.identity.deviceUUID, VK_UUID_SIZE) &&
        nonzero_identity(b.identity.deviceUUID, VK_UUID_SIZE))
    {
        const int comparison = std::memcmp(a.identity.deviceUUID, b.identity.deviceUUID, VK_UUID_SIZE);
        if (comparison) return comparison;
    }
    if (a.identity_queried && b.identity_queried && a.identity.deviceLUIDValid && b.identity.deviceLUIDValid &&
        nonzero_identity(a.identity.deviceLUID, VK_LUID_SIZE) && nonzero_identity(b.identity.deviceLUID, VK_LUID_SIZE))
    {
        return std::memcmp(a.identity.deviceLUID, b.identity.deviceLUID, VK_LUID_SIZE);
    }
    return 0;
}

static inline SSelection select_device(const SAuditFacts& facts, const EEligibility* const eligibility,
    const std::uint8_t* const uuid = nullptr) noexcept
{
    if (!facts.complete || (!eligibility && facts.devices.size()))
    {
        return { ESelection::unresolved };
    }
    if (uuid)
    {
        if (!nonzero_identity(uuid, VK_UUID_SIZE))
        {
            return {};
        }
        std::size_t found{ facts.devices.size() };
        bool unknown{};
        for (std::size_t i = 0u; i < facts.devices.size(); ++i)
        {
            const SAuditDevice& device = facts.devices[i];
            if (!device.identity_queried)
            {
                unknown = true;
                continue;
            }
            if (std::memcmp(device.identity.deviceUUID, uuid, VK_UUID_SIZE) != 0)
            {
                continue;
            }
            if (found != facts.devices.size())
            {
                return { ESelection::ambiguous };
            }
            found = i;
        }
        if (unknown) return { ESelection::unresolved };
        if (found == facts.devices.size()) return {};
        if (eligibility[found] != EEligibility::eligible)
        {
            return { (eligibility[found] == EEligibility::unresolved) ? ESelection::unresolved : ESelection::ineligible };
        }
        return { ESelection::selected, facts.devices[found].id };
    }
    std::size_t selected{ facts.devices.size() };
    unsigned rank{ 3u };
    bool ambiguous{}, unresolved{}, explicit_only{};
    for (std::size_t i = 0u; i < facts.devices.size(); ++i)
    {
        const SAuditDevice& device = facts.devices[i];
        unresolved |= eligibility[i] == EEligibility::unresolved;
        if (eligibility[i] != EEligibility::eligible)
        {
            continue;
        }
        const unsigned candidate = (device.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) ? 0u :
            ((device.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) ? 1u : 2u);
        if (candidate == 2u) { explicit_only = true; continue; }
        if (candidate > rank) continue;
        if (candidate < rank) { rank = candidate; selected = i; ambiguous = false; continue; }
        const int order = compare_identity(device, facts.devices[selected]);
        if (!order) ambiguous = true;
        else if (order < 0) selected = i;
    }
    if (selected == facts.devices.size())
    {
        return { unresolved ? ESelection::unresolved : (explicit_only ? ESelection::explicit_required : ESelection::absent) };
    }
    // Recheck the whole preferred set. A fallback native comparison need not
    // form a total order when another pair can use UUIDs. Require one strict
    // minimum and reject every unresolved pair, independently of enumeration.
    std::size_t minimum{ facts.devices.size() };
    for (std::size_t i = 0u; i < facts.devices.size(); ++i)
    {
        const SAuditDevice& a = facts.devices[i];
        const unsigned a_rank = (a.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) ? 0u : 1u;
        if ((eligibility[i] != EEligibility::eligible) || (a_rank != rank) ||
            ((a.properties.deviceType != VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) &&
             (a.properties.deviceType != VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU)))
        {
            continue;
        }
        bool least{ true };
        for (std::size_t j = 0u; j < facts.devices.size(); ++j)
        {
            const SAuditDevice& b = facts.devices[j];
            if ((i == j) || (eligibility[j] != EEligibility::eligible) || (a.properties.deviceType != b.properties.deviceType))
            {
                continue;
            }
            const int order = compare_identity(a, b);
            if (!order) return { ESelection::ambiguous };
            least &= order < 0;
        }
        if (least) minimum = i;
    }
    if (minimum == facts.devices.size())
    {
        return { ESelection::ambiguous };
    }
    selected = minimum;
    for (std::size_t i = 0u; i < facts.devices.size(); ++i)
    {
        if (eligibility[i] != EEligibility::unresolved)
        {
            continue;
        }
        const SAuditDevice& candidate = facts.devices[i];
        const unsigned candidate_rank = (candidate.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) ? 0u :
            ((candidate.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) ? 1u : 2u);
        if (!candidate.effective_api || (candidate_rank < rank) ||
            ((candidate_rank == rank) && (compare_identity(candidate, facts.devices[selected]) <= 0)))
        {
            return { ESelection::unresolved };
        }
    }
    return ambiguous ? SSelection{ ESelection::ambiguous } : SSelection{ ESelection::selected, facts.devices[selected].id };
}

}   //  namespace rendering::vulkan
