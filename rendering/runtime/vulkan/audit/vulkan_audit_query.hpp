
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_audit_query.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    06 Dec 26
//
//  Bounded vulkan_device_audit_v1 discovery under an exact protected instance access.

#pragma once

#include "runtime/vulkan/vulkan_instance.hpp"

namespace rendering::vulkan
{

//==============================================================================
//  Query limits, paths and outcomes
//==============================================================================

struct SAuditLimits
{
    std::uint32_t attempts{ 3u }, devices{ 64u }, queues{ 256u }, layers{ 256u };
    std::uint32_t extensions{ 1024u }, aggregate_extensions{ 65536u }, calls{ 8192u };
    bool valid() const noexcept;
};

enum class EQueryStatus : std::uint32_t { success = 1u, unsupported, unavailable, not_requested, failed, limited };

enum class EQueryKind : std::uint32_t
{
    bootstrap = 1u, devices, properties, features, identity, driver, maintenance,
    queues, memory, extensions, formats, shaders, surface, image, budget
};

enum class EQueryPath : std::uint32_t { none, legacy, core11, core12, core13, khr, ext, observation };

enum class EAuditLimit : std::uint32_t { none, attempts, devices, queues, layers, extensions, aggregate_extensions, calls, native };

struct SAuditQuery
{
    std::uint32_t subject{};
    EQueryKind kind{};
    EQueryStatus status{};
    EQueryPath path{};
    bool has_result{};
    VkResult result{ VK_SUCCESS };
    EAuditLimit limit{};
    std::uint64_t requested{}, allowed{};
    const char* diagnostic{}; // Static engine text only; never a native pointer.
};

//==============================================================================
//  Device capabilities and platform associations
//==============================================================================

struct SAuditExtension
{
    std::uint32_t device{}, source{}; // Source: 0 global, 1 selected validation layer, 2 device.
    VkExtensionProperties value{};
    bool enabled{};
};

struct SAuditQueue { std::uint32_t device{}, index{}; VkQueueFamilyProperties value{}; };

struct SAuditFormat { std::uint32_t device{}; VkFormat format{}; VkFormatProperties value{}; };

enum class EAssociation : std::uint32_t { unavailable = 1u, matched, absent, ambiguous };

struct SAuditAssociation
{
    std::uint32_t device{}, adapter{};
    EAssociation match{ EAssociation::unavailable };
    std::uint8_t luid[VK_LUID_SIZE]{};
    std::uint32_t node_mask{};
};

inline bool valid_addresses(const VkPhysicalDeviceDrmPropertiesEXT& drm,
    const VkPhysicalDevicePCIBusInfoPropertiesEXT& pci) noexcept
{
    const auto node = [](const VkBool32 present, const std::int64_t major_number, const std::int64_t minor_number) noexcept
    {
        if (!present)
        {
            return (major_number == 0) && (minor_number == 0);
        }
        return (major_number > 0) && (major_number <= UINT32_MAX) && (minor_number >= 0) && (minor_number <= UINT32_MAX);
    };
    return node(drm.hasPrimary, drm.primaryMajor, drm.primaryMinor) && node(drm.hasRender, drm.renderMajor, drm.renderMinor) &&
        (!drm.hasPrimary || !drm.hasRender || (drm.primaryMajor != drm.renderMajor) || (drm.primaryMinor != drm.renderMinor)) &&
        (pci.pciBus <= 255u) && (pci.pciDevice <= 31u) && (pci.pciFunction <= 7u);
}

struct SAuditDevice
{
    std::uint32_t id{}, effective_api{};
    VkPhysicalDeviceProperties properties{};
    VkPhysicalDeviceFeatures features{};
    // These staging fields never enter schema bytes. The author maps named members.
    VkPhysicalDeviceIDProperties identity{};
    VkPhysicalDeviceDrmPropertiesEXT drm{};
    VkPhysicalDevicePCIBusInfoPropertiesEXT pci{};
    bool drm_queried{}, pci_queried{};
    VkPhysicalDeviceDriverProperties driver{};
    VkPhysicalDeviceMemoryProperties memory{};
    bool baseline{}, identity_queried{}, driver_queried{}, maintenance_queried{}, maintenance{};
    bool khr_maintenance{}, ext_maintenance{}, swapchain{};
    bool khr_dependencies{}, ext_dependencies{};
    bool google_hlsl{}, google_user_type{}, non_semantic{}, spirv14{}, float_controls{};
    std::uint32_t queue_first{}, queue_count{}, extension_first{}, extension_count{}, format_first{}, format_count{};
};

inline constexpr VkFormat k_audit_formats[]{
    VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_B8G8R8A8_SRGB,
    VK_FORMAT_D16_UNORM, VK_FORMAT_X8_D24_UNORM_PACK32, VK_FORMAT_D32_SFLOAT, VK_FORMAT_S8_UINT,
    VK_FORMAT_D16_UNORM_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT
};

//==============================================================================
//  Collected facts and query progress
//==============================================================================

struct SAuditFacts
{
    SAuditLimits limits;
    SConfig config;
    std::uint32_t loader_api{}, instance_api{}, native_calls{};
    std::uint32_t bootstrap_calls{}, layer_attempts{}, global_attempts{}, validation_attempts{};
    std::uint64_t begin_ns{}, end_ns{};
    bool complete{}, enabled_khr{}, enabled_ext{};
    TPodVector<VkLayerProperties> layers;
    TPodVector<SAuditExtension> extensions;
    TPodVector<SAuditDevice> devices;
    TPodVector<SAuditQueue> queues;
    TPodVector<SAuditFormat> formats;
    TPodVector<SAuditQuery> queries;
    TPodVector<SAuditAssociation> associations;
    SDiagnosticSnapshot diagnostics;
    char library_name[32]{}, library_path[1024]{};
};

class CAuditQuery final
{
public:
    bool begin(const SAccess& access, const SAuditLimits limits = {}) noexcept;
    // Exactly one native discovery call at most; callers check closure between steps.
    bool advance(const SAccess& access) noexcept;
    bool finished() const noexcept { return m_phase == EPhase::done; }
    const SAuditFacts& facts() const noexcept { return m_facts; }
    SAuditFacts& facts() noexcept { return m_facts; }
    void invalidate() noexcept;
    TPodVector<VkPhysicalDevice> take_devices() noexcept { return std::move(m_devices); }

private:
    enum class EPhase { empty, devices_count, devices_fill, properties, extensions_count, extensions_fill,
        extended_properties, features, queues_count, queues_fill, queues_verify, memory, formats, next, done };
    bool record(const EQueryKind kind, const EQueryStatus status, const EQueryPath path = EQueryPath::none,
        const char* const diagnostic = nullptr) noexcept;
    bool fail(const EQueryKind kind, const char* const diagnostic) noexcept;
    bool limited(const EQueryKind kind, const EAuditLimit limit, const std::uint64_t requested, const std::uint64_t allowed) noexcept;
    bool result(const EQueryKind kind, const VkResult result, const bool fill, const EPhase restart) noexcept;
    bool copy_bootstrap(const SAccess& access) noexcept;
    bool has(const char* const name) const noexcept;
    void finish() noexcept;
    SAuditFacts m_facts;
    EPhase m_phase{};
    VkInstance m_instance{};
    std::uint32_t m_device{}, m_count{}, m_attempt{}, m_format{};
    TPodVector<VkPhysicalDevice> m_devices;
    TPodVector<VkExtensionProperties> m_extensions;
    TPodVector<VkQueueFamilyProperties> m_queues;
    TPodVector<VkQueueFamilyProperties2> m_queues2;
    PFN_vkGetPhysicalDeviceProperties m_properties{};
    PFN_vkGetPhysicalDeviceProperties2 m_properties2{};
    PFN_vkGetPhysicalDeviceFeatures m_features{};
    PFN_vkGetPhysicalDeviceFeatures2 m_features2{};
    PFN_vkGetPhysicalDeviceQueueFamilyProperties m_queue_properties{};
    PFN_vkGetPhysicalDeviceQueueFamilyProperties2 m_queue_properties2{};
    PFN_vkGetPhysicalDeviceMemoryProperties m_memory{};
    PFN_vkGetPhysicalDeviceMemoryProperties2 m_memory2{};
    PFN_vkGetPhysicalDeviceFormatProperties m_format_properties{};
    PFN_vkEnumerateDeviceExtensionProperties m_device_extensions{};
};

}   //  namespace rendering::vulkan
