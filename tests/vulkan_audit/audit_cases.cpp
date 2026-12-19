
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    audit_cases.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    06 Dec 26
//
//  Controlled native dispatch, fixed coverage and independent combined-report validation.

#include "tests/vulkan_audit/controlled.hpp"
#include "tests/support/test_scopes.hpp"
#include "tests/support/test_allocator.hpp"
#include "tests/environment/test_environment.hpp"
#include "rendering/runtime/vulkan/audit/vulkan_audit_report.hpp"
#include "rendering/runtime/vulkan/device/vulkan_audit_selection.hpp"
#include "data_model/document_parser.hpp"
#include "schema/schema.hpp"
#include <string>
#include <cstdio>
#include <climits>
#include <limits>

namespace device_tests { void cases(tests::TTestContext& test); }
#if MV_PLATFORM_LINUX
namespace device_tests { void xcb_cases(tests::TTestContext& test); }
#endif
namespace session_tests { void native_cases(tests::TTestContext& test); }
namespace compute_tests { void controlled_cases(tests::TTestContext& test); }
namespace pipeline_tests
{
void artifact_cases(tests::TTestContext& test);
void fixture_cases(tests::TTestContext& test);
void native_cases(tests::TTestContext& test, const bool validation);
void native_fault_cases(tests::TTestContext& test);
}

namespace audit_tests
{
void pipeline_peer_cases(tests::TTestContext& test, const char* const scenario);
void compute_peer_cases(tests::TTestContext& test, const char* const scenario);
void pipeline_geometry_cases(tests::TTestContext& test);

using namespace rendering::vulkan;
struct SDriver
{
    std::uint32_t api{ VK_API_VERSION_1_3 }, devices{ 1u }, calls{}, queue_calls{}, formats{}, driver_version{ 7u };
    bool unstable{}, queue_unstable{}, invalid_text{}, bad_memory{}, missing_driver{}, bad_chain{};
    unsigned fault{}, pipeline_requirement{}, addresses{};
    bool competitors{}, ext_only{}, setup_ready{}, session_queues{}, no_maintenance{}, compute_noncoherent{};
    std::uint32_t extension_count{ UINT32_MAX }, queues{ 1u };
    std::uint64_t compute_atom{};
} driver;

static void properties(VkPhysicalDeviceProperties& output)
{
    output = {};
    output.apiVersion = driver.api;
    output.driverVersion = driver.driver_version;
    output.vendorID = 0x1234u;
    output.deviceID = 0x5678u;
    output.deviceType = VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
    std::memcpy(output.deviceName, "Controlled device", sizeof("Controlled device"));
    if (driver.invalid_text) std::memset(output.deviceName, 'x', sizeof(output.deviceName));
    output.pipelineCacheUUID[0] = 41u;
    output.limits.maxImageDimension1D = 123u;
    output.limits.minTexelOffset = -8;
    output.limits.minMemoryMapAlignment = 256u;
    output.limits.maxComputeWorkGroupCount[2] = 4096u;
    output.limits.nonCoherentAtomSize = driver.compute_atom;
    output.limits.pointSizeRange[1] = 3.5f;
    output.sparseProperties.residencyAlignedMipSize = VK_TRUE;
    if (driver.setup_ready)
    {
        VkPhysicalDeviceLimits& limits = output.limits;
        for (unsigned i = 0u; i < 3u; ++i)
        {
            limits.maxComputeWorkGroupSize[i] = 64u;
            limits.maxComputeWorkGroupCount[i] = 4096u;
        }
        limits.maxComputeWorkGroupInvocations = 64u;
        limits.maxStorageBufferRange = 1024u;
        limits.maxPerStageDescriptorStorageBuffers = limits.maxDescriptorSetStorageBuffers = 1u;
        limits.maxColorAttachments = limits.maxFragmentOutputAttachments = limits.maxViewports = 1u;
        limits.maxVertexOutputComponents = limits.maxFragmentInputComponents = 4u;
        limits.framebufferColorSampleCounts = VK_SAMPLE_COUNT_1_BIT;
        limits.maxImageDimension2D = limits.maxFramebufferWidth = limits.maxFramebufferHeight = 4096u;
        limits.maxViewportDimensions[0] = limits.maxViewportDimensions[1] = 4096u;
        limits.viewportBoundsRange[0] = -8192.0f;
        limits.viewportBoundsRange[1] = 8192.0f;
    }
    if (driver.fault == 1u) output.sparseProperties.residencyAlignedMipSize = 2u;
    if (driver.fault == 2u) output.limits.pointSizeRange[0] = std::numeric_limits<float>::quiet_NaN();
    if (driver.pipeline_requirement == 1u) output.apiVersion = VK_API_VERSION_1_0;
    if (driver.pipeline_requirement == 2u) output.limits.maxColorAttachments = 0u;
}

static VKAPI_ATTR VkResult VKAPI_CALL devices(VkInstance, std::uint32_t* const count, VkPhysicalDevice* const output)
{
    ++driver.calls;
    if (output)
    {
        if (driver.unstable) return VK_INCOMPLETE;
        for (std::uint32_t i = 0u; i < std::min(*count, driver.devices); ++i)
        {
            output[i] = reinterpret_cast<VkPhysicalDevice>(static_cast<std::uintptr_t>(i + 1u));
        }
    }
    *count = driver.devices;
    return VK_SUCCESS;
}
static VKAPI_ATTR void VKAPI_CALL properties1(VkPhysicalDevice, VkPhysicalDeviceProperties* const output)
{
    ++driver.calls;
    properties(*output);
}
static VKAPI_ATTR void VKAPI_CALL properties2(const VkPhysicalDevice physical, VkPhysicalDeviceProperties2* const output)
{
    ++driver.calls;
    driver.bad_chain |= driver.api < VK_API_VERSION_1_1;
    properties(output->properties);
    auto* identity = static_cast<VkPhysicalDeviceIDProperties*>(output->pNext);
    driver.bad_chain |= !identity || (identity->sType != VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES);
    if (!identity) return;
    identity->deviceUUID[0] = 11u;
    if (driver.competitors && (physical == reinterpret_cast<VkPhysicalDevice>(std::uintptr_t{ 2u })))
    {
        identity->deviceUUID[0] = 12u;
        output->properties.deviceType = VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU;
    }
    identity->driverUUID[0] = 21u;
    identity->deviceLUID[0] = 31u;
    identity->deviceLUIDValid = VK_TRUE;
    if (driver.addresses) identity->deviceLUIDValid = VK_FALSE;
    if (driver.fault == 10u) identity->deviceLUIDValid = 2u;
    identity->deviceNodeMask = 3u;
    auto* metadata = static_cast<VkPhysicalDeviceDriverProperties*>(identity->pNext);
    const bool expected = (driver.api >= VK_API_VERSION_1_2) || !driver.missing_driver;
    driver.bad_chain |= expected != (metadata != nullptr);
    if (!metadata) return;
    driver.bad_chain |= metadata->sType != VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES;
    void* chain = metadata->pNext;
    if (driver.addresses & 1u)
    {
        auto* const drm = static_cast<VkPhysicalDeviceDrmPropertiesEXT*>(chain);
        if (!drm || (drm->sType != VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRM_PROPERTIES_EXT))
        {
            driver.bad_chain = true;
            return;
        }
        drm->hasPrimary = drm->hasRender = VK_TRUE;
        drm->primaryMajor = drm->renderMajor = 226;
        drm->primaryMinor = 1;
        drm->renderMinor = 128;
        if (driver.fault == 11u) drm->hasPrimary = 2u;
        if (driver.fault == 12u) drm->renderMajor = -1;
        if (driver.fault == 13u) drm->renderMinor = INT64_C(1) << 32u;
        if (driver.fault == 15u) drm->hasRender = VK_FALSE;
        if (driver.fault == 16u) drm->renderMinor = drm->primaryMinor;
        chain = drm->pNext;
    }
    if (driver.addresses & 2u)
    {
        auto* const pci = static_cast<VkPhysicalDevicePCIBusInfoPropertiesEXT*>(chain);
        if (!pci || (pci->sType != VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PCI_BUS_INFO_PROPERTIES_EXT))
        {
            driver.bad_chain = true;
            return;
        }
        pci->pciDomain = 1u;
        pci->pciBus = 2u;
        pci->pciDevice = 3u;
        pci->pciFunction = (driver.fault == 14u) ? 8u : 4u;
        chain = pci->pNext;
    }
    driver.bad_chain |= chain != nullptr;
    metadata->driverID = VK_DRIVER_ID_NVIDIA_PROPRIETARY;
    std::memcpy(metadata->driverName, "Controlled driver", sizeof("Controlled driver"));
    if (driver.fault == 3u) { metadata->driverInfo[0] = static_cast<char>(0xc0); metadata->driverInfo[1] = static_cast<char>(0x80); }
    metadata->conformanceVersion = { 1u, 2u, 3u, 4u };
}
static VKAPI_ATTR void VKAPI_CALL features1(VkPhysicalDevice, VkPhysicalDeviceFeatures* const output)
{
    ++driver.calls;
    *output = {};
    output->robustBufferAccess = output->shaderInt64 = VK_TRUE;
    if (driver.fault == 4u) output->shaderInt64 = 2u;
}
static VKAPI_ATTR void VKAPI_CALL features2(VkPhysicalDevice device, VkPhysicalDeviceFeatures2* const output)
{
    driver.bad_chain |= driver.api < VK_API_VERSION_1_1;
    features1(device, &output->features);
    auto* maintenance = static_cast<VkPhysicalDeviceSwapchainMaintenance1FeaturesKHR*>(output->pNext);
    if (maintenance)
    {
        driver.bad_chain |= (maintenance->sType != VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SWAPCHAIN_MAINTENANCE_1_FEATURES_KHR) || (maintenance->pNext != nullptr);
        maintenance->swapchainMaintenance1 = driver.no_maintenance ? VK_FALSE : VK_TRUE;
    }
}
static VKAPI_ATTR VkResult VKAPI_CALL extensions(VkPhysicalDevice, const char*, std::uint32_t* const count, VkExtensionProperties* const output)
{
    ++driver.calls;
    const char* names[]{ VK_KHR_SWAPCHAIN_MAINTENANCE_1_EXTENSION_NAME, VK_KHR_DRIVER_PROPERTIES_EXTENSION_NAME,
        VK_KHR_SHADER_NON_SEMANTIC_INFO_EXTENSION_NAME, VK_GOOGLE_HLSL_FUNCTIONALITY_1_EXTENSION_NAME,
        VK_KHR_SWAPCHAIN_EXTENSION_NAME, VK_EXT_SWAPCHAIN_MAINTENANCE_1_EXTENSION_NAME };
    if (driver.addresses & 1u) names[2] = VK_EXT_PHYSICAL_DEVICE_DRM_EXTENSION_NAME;
    if (driver.addresses & 2u) names[3] = VK_EXT_PCI_BUS_INFO_EXTENSION_NAME;
    *count = (driver.extension_count != UINT32_MAX) ? driver.extension_count : (driver.missing_driver ? 1u : 4u);
    if (output)
    {
        if (driver.fault == 9u) return VK_INCOMPLETE;
        for (std::uint32_t i = 0u; i < *count; ++i)
        {
            output[i] = {};
            if (i < 6u) std::memcpy(output[i].extensionName, names[i], (std::strlen(names[i]) + 1u));
            else std::snprintf(output[i].extensionName, sizeof(output[i].extensionName), "VK_CONTROLLED_extension_%u", i);
            output[i].specVersion = 1u;
        }
        if (driver.ext_only && *count) std::memcpy(output[0].extensionName, "VK_CONTROLLED_unused", sizeof("VK_CONTROLLED_unused"));
        if ((driver.fault == 7u) && *count) std::memset(output[0].extensionName, 'x', sizeof(output[0].extensionName));
        if ((driver.fault == 8u) && (*count > 1u)) output[1] = output[0];
    }
    return VK_SUCCESS;
}
static VkQueueFamilyProperties queue()
{
    const VkQueueFlags flags = (driver.pipeline_requirement == 4u) ? VK_QUEUE_COMPUTE_BIT : (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT);
    return { flags, (driver.fault == 6u) ? 0u : 1u, 64u, { 1u, 2u, 3u } };
}
static VKAPI_ATTR void VKAPI_CALL queues1(VkPhysicalDevice, std::uint32_t* const count, VkQueueFamilyProperties* const output)
{
    ++driver.calls;
    ++driver.queue_calls;
    if (output)
    {
        output[0] = queue();
        if (driver.session_queues)
        {
            for (std::uint32_t i = 0u; i < std::min(*count, driver.queues); ++i)
            {
                output[i] = queue();
                output[i].queueFlags = (i == 1u) ? VK_QUEUE_COMPUTE_BIT : VK_QUEUE_GRAPHICS_BIT;
            }
        }
    }
    *count = (driver.queue_unstable && ((driver.queue_calls % 3u) == 0u)) ? 2u : driver.queues;
}
static VKAPI_ATTR void VKAPI_CALL queues2(VkPhysicalDevice, std::uint32_t* const count, VkQueueFamilyProperties2* const output)
{
    ++driver.calls;
    ++driver.queue_calls;
    if (output)
    {
        driver.bad_chain |= (output[0].sType != VK_STRUCTURE_TYPE_QUEUE_FAMILY_PROPERTIES_2) || (output[0].pNext != nullptr);
        output[0].queueFamilyProperties = queue();
        if (driver.session_queues)
        {
            for (std::uint32_t i = 0u; i < std::min(*count, driver.queues); ++i)
            {
                output[i].queueFamilyProperties = queue();
                output[i].queueFamilyProperties.queueFlags = (i == 1u) ? VK_QUEUE_COMPUTE_BIT : VK_QUEUE_GRAPHICS_BIT;
            }
        }
    }
    *count = (driver.queue_unstable && ((driver.queue_calls % 3u) == 0u)) ? 2u : driver.queues;
}
static VKAPI_ATTR void VKAPI_CALL memory1(VkPhysicalDevice, VkPhysicalDeviceMemoryProperties* const output)
{
    ++driver.calls;
    *output = {};
    output->memoryHeapCount = 1u;
    if (driver.fault == 5u) output->memoryHeapCount = VK_MAX_MEMORY_HEAPS + 1u;
    output->memoryTypeCount = driver.bad_memory ? (VK_MAX_MEMORY_TYPES + 1u) : 1u;
    output->memoryHeaps[0] = { UINT64_C(1024) << 20u, VK_MEMORY_HEAP_DEVICE_LOCAL_BIT };
    output->memoryTypes[0] = { VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
        (driver.compute_noncoherent ? 0u : VK_MEMORY_PROPERTY_HOST_COHERENT_BIT), 0u };
}
static VKAPI_ATTR void VKAPI_CALL memory2(VkPhysicalDevice device, VkPhysicalDeviceMemoryProperties2* const output)
{
    driver.bad_chain |= (output->sType != VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2) || (output->pNext != nullptr);
    memory1(device, &output->memoryProperties);
}
static VKAPI_ATTR void VKAPI_CALL formats(VkPhysicalDevice, const VkFormat format, VkFormatProperties* const output)
{
    ++driver.calls;
    driver.bad_chain |= format != k_audit_formats[driver.formats % 11u];
    ++driver.formats;
    *output = { 1u, driver.setup_ready ? VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT : 2u, 4u };
    if (driver.pipeline_requirement == 3u) output->optimalTilingFeatures = 0u;
}
static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL resolve(VkInstance, const char* const name)
{
#define QUERY(Name, Function) \
    if (std::strcmp(name, Name) == 0) \
    { \
        return reinterpret_cast<PFN_vkVoidFunction>(&Function); \
    }
    QUERY("vkGetPhysicalDeviceProperties", properties1)
    QUERY("vkGetPhysicalDeviceProperties2", properties2)
    QUERY("vkGetPhysicalDeviceFeatures", features1)
    QUERY("vkGetPhysicalDeviceFeatures2", features2)
    QUERY("vkGetPhysicalDeviceQueueFamilyProperties", queues1)
    QUERY("vkGetPhysicalDeviceQueueFamilyProperties2", queues2)
    QUERY("vkGetPhysicalDeviceMemoryProperties", memory1)
    QUERY("vkGetPhysicalDeviceMemoryProperties2", memory2)
    QUERY("vkGetPhysicalDeviceFormatProperties", formats)
    QUERY("vkEnumerateDeviceExtensionProperties", extensions)
#undef QUERY
    return nullptr;
}

SAccess controlled_access() noexcept
{
    driver = {};
    static SObservations observations;
    observations.loader_api = observations.requested_api = VK_API_VERSION_1_3;
    observations.layer_attempts = observations.global_attempts = 1u;
    return { reinterpret_cast<VkInstance>(1u), &resolve, VK_API_VERSION_1_3, {}, &observations, &devices };
}

SAccess controlled_addresses(const unsigned mask, const std::uint32_t count) noexcept
{
    const SAccess access = controlled_access();
    driver.addresses = mask;
    driver.devices = count;
    return access;
}

SAccess controlled_inventory(const std::uint32_t count) noexcept
{
    const SAccess access = controlled_access();
    driver.devices = count;
    return access;
}

SAccess controlled_setup() noexcept
{
    const SAccess access = controlled_access();
    driver.setup_ready = true;
    driver.extension_count = 6u;
    return access;
}

void controlled_competitors() noexcept
{
    driver.competitors = true;
    driver.devices = 2u;
}

void controlled_compute_atom(const std::uint64_t atom) noexcept { driver.compute_atom = atom; }
void controlled_compute_noncoherent() noexcept { driver.compute_noncoherent = true; }

void controlled_driver_version(const std::uint32_t version) noexcept { driver.driver_version = version; }
void controlled_pipeline_requirement(const unsigned requirement) noexcept { driver.pipeline_requirement = requirement; }
void controlled_session_capability(const unsigned variant) noexcept
{
    if (variant == 0u)
    {
        driver.session_queues = true;
        driver.queues = 3u;
    }
    else if (variant == 1u) driver.no_maintenance = true;
    else if (variant == 2u) driver.api = VK_API_VERSION_1_0;
}

void ownership_cases(tests::TTestContext& test, const unsigned group);
void device_peer_cases(tests::TTestContext& test, const char* const scenario);
void section_cases(tests::TTestContext& test);
void mode_cases(tests::TTestContext& test);
void composition_cases(tests::TTestContext& test);
void admission_cases(tests::TTestContext& test);
void close_cases(tests::TTestContext& test);
void baseline_cpu_cases(tests::TTestContext& test);
void baseline_owner_cases(tests::TTestContext& test, const unsigned group, const unsigned scenario_only = UINT_MAX);
void association_cases(tests::TTestContext& test, const unsigned group);
void baseline_randr_cases(tests::TTestContext& test, const unsigned group);
void baseline_platform_cases(tests::TTestContext& test, const unsigned group);
void baseline_allocation_cases(tests::TTestContext& test, const bool loading);
void baseline_changes_cases(tests::TTestContext& test, const unsigned group);
void baseline_boundary_cases(tests::TTestContext& test, const unsigned group);
void baseline_counter_cases(tests::TTestContext& test);
void baseline_disposal_cases(tests::TTestContext& test, const unsigned group);
void baseline_global_cases(tests::TTestContext& test, const unsigned group);
void baseline_required_cases(tests::TTestContext& test, const unsigned group);
void baseline_mask_cases(tests::TTestContext& test, const unsigned group);
void baseline_provenance_cases(tests::TTestContext& test, const unsigned group);
void baseline_retained_cases(tests::TTestContext& test, const unsigned group);
void baseline_validation_cases(tests::TTestContext& test, const unsigned group);
void baseline_gpu_cases(tests::TTestContext& test, const unsigned group);
void baseline_bounds_cases(tests::TTestContext& test, const unsigned group);
void baseline_bounds_loaded_cases(tests::TTestContext& test, const unsigned group);
void baseline_state_cases(tests::TTestContext& test);
void baseline_file_cases(tests::TTestContext& test);
void baseline_usability_cases(tests::TTestContext& test, const unsigned group);
void baseline_device_cases(tests::TTestContext& test);

static void selection_cases(tests::TTestContext& test)
{
    SAuditFacts facts;
    facts.complete = true;
    SAuditDevice* const devices = facts.devices.push_back_zeroed(3u);
    TEST_EXPECT(test, (devices != nullptr));
    if (!devices) return;
    EEligibility eligibility[]{ EEligibility::eligible, EEligibility::eligible, EEligibility::eligible };
    for (std::uint32_t i = 0u; i < 3u; ++i)
    {
        SAuditDevice& device = devices[i];
        device.id = i + 1u;
        device.effective_api = VK_API_VERSION_1_1;
        device.identity_queried = true;
        device.identity.deviceUUID[0] = static_cast<std::uint8_t>(i + 1u);
        device.properties.deviceType = (i == 0u) ? VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU : VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
    }
    for (unsigned permutation = 0u; permutation < 6u; ++permutation)
    {
        const SSelection result = select_device(facts, eligibility);
        TEST_EXPECT(test, (result.status == ESelection::selected) && (result.device == 2u));
        if (permutation & 1u) std::swap(facts.devices[1], facts.devices[2]);
        else std::swap(facts.devices[0], facts.devices[1]);
    }
    for (std::size_t i = 0u; i < 3u; ++i) facts.devices[i].properties.deviceType = VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
    facts.devices[1].identity = facts.devices[0].identity;
    TEST_EXPECT(test, (select_device(facts, eligibility).status == ESelection::ambiguous));
    TEST_EXPECT(test, (select_device(facts, eligibility, facts.devices[0].identity.deviceUUID).status == ESelection::ambiguous));
    for (std::size_t i = 0u; i < 3u; ++i)
    {
        devices[i].identity.deviceUUID[0] = static_cast<std::uint8_t>(i + 1u);
        devices[i].properties.deviceType = VK_PHYSICAL_DEVICE_TYPE_CPU;
    }
    TEST_EXPECT(test, (select_device(facts, eligibility).status == ESelection::explicit_required));
    TEST_EXPECT(test, (select_device(facts, eligibility, facts.devices[1].identity.deviceUUID).status == ESelection::selected));
    eligibility[1] = EEligibility::ineligible;
    TEST_EXPECT(test, (select_device(facts, eligibility, facts.devices[1].identity.deviceUUID).status == ESelection::ineligible));
    std::uint8_t absent[VK_UUID_SIZE]{ 99u };
    TEST_EXPECT(test, (select_device(facts, eligibility, absent).status == ESelection::absent));
    facts.devices[2].identity_queried = false;
    TEST_EXPECT(test, (select_device(facts, eligibility, absent).status == ESelection::unresolved));
    TEST_EXPECT(test, (select_device(facts, eligibility, facts.devices[0].identity.deviceUUID).status == ESelection::unresolved));
    facts.devices[2].identity_queried = true;
    facts.devices[0].properties.deviceType = VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU;
    facts.devices[1].properties.deviceType = VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
    eligibility[1] = EEligibility::unresolved;
    TEST_EXPECT(test, (select_device(facts, eligibility).status == ESelection::unresolved));
    facts.devices[0].properties.deviceType = VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
    facts.devices[0].identity.deviceUUID[0] = 2u;
    facts.devices[1].identity.deviceUUID[0] = 1u;
    TEST_EXPECT(test, (select_device(facts, eligibility).status == ESelection::unresolved));
    facts.devices[1].identity.deviceUUID[0] = 3u;
    TEST_EXPECT(test, (select_device(facts, eligibility).status == ESelection::selected));
    facts.devices[1].identity.deviceUUID[0] = 2u;
    TEST_EXPECT(test, (select_device(facts, eligibility).status == ESelection::unresolved));
    facts.complete = false;
    TEST_EXPECT(test, (select_device(facts, eligibility).status == ESelection::unresolved));
    SAuditDevice& device = facts.devices[0];
    device.effective_api = VK_API_VERSION_1_1;
    device.baseline = true;
    SComputeRequirements required;
    required.local[0] = 64u;
    required.groups[0] = 4u;
    required.storage_bytes = 1024u;
    TEST_EXPECT(test, (compute_eligibility(facts, device, required).reason == EEligibilityReason::missing_queries));
    facts.complete = true;
    const bool added_queue = facts.queues.push_back({ 1u, 0u,
        { (VK_QUEUE_COMPUTE_BIT | VK_QUEUE_GRAPHICS_BIT), 1u, 64u, { 1u, 1u, 1u } } });
    TEST_EXPECT(test, added_queue);
    if (!added_queue) return;
    device.queue_count = 1u;
    device.memory.memoryHeapCount = device.memory.memoryTypeCount = 1u;
    device.memory.memoryTypes[0].propertyFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    VkPhysicalDeviceLimits& limits = device.properties.limits;
    limits.maxComputeWorkGroupInvocations = 64u;
    limits.maxStorageBufferRange = 1024u;
    limits.maxPerStageDescriptorStorageBuffers = limits.maxDescriptorSetStorageBuffers = 1u;
    for (unsigned i = 0u; i < 3u; ++i)
    {
        limits.maxComputeWorkGroupSize[i] = required.local[i];
        limits.maxComputeWorkGroupCount[i] = required.groups[i];
    }
    TEST_EXPECT(test, (compute_eligibility(facts, device, required).status == EEligibility::eligible));
    required.google_hlsl = true;
    TEST_EXPECT(test, (compute_eligibility(facts, device, required).reason == EEligibilityReason::shader));
    required.google_hlsl = false;
    --limits.maxComputeWorkGroupInvocations;
    TEST_EXPECT(test, (compute_eligibility(facts, device, required).reason == EEligibilityReason::limits));
    ++limits.maxComputeWorkGroupInvocations;
    device.memory.memoryTypes[0].propertyFlags = 0u;
    TEST_EXPECT(test, (compute_eligibility(facts, device, required).reason == EEligibilityReason::memory));
    SAuditFormat* const formats = facts.formats.push_back_zeroed(4u);
    TEST_EXPECT(test, (formats != nullptr));
    if (!formats) return;
    device.format_count = 4u;
    formats[0].value.optimalTilingFeatures = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT;
    device.swapchain = device.maintenance = device.khr_maintenance = device.khr_dependencies = facts.enabled_khr = true;
    limits.maxColorAttachments = limits.maxFragmentOutputAttachments = limits.maxViewports = 1u;
    limits.maxVertexOutputComponents = limits.maxFragmentInputComponents = 4u;
    limits.framebufferColorSampleCounts = VK_SAMPLE_COUNT_1_BIT;
    TEST_EXPECT(test, (graphics_eligibility(facts, device).status == EEligibility::unresolved) &&
        (graphics_eligibility(facts, device).reason == EEligibilityReason::surface));
    device.khr_dependencies = false;
    TEST_EXPECT(test, (graphics_eligibility(facts, device).reason == EEligibilityReason::maintenance));
    device.swapchain = device.maintenance = false;
    facts.enabled_khr = facts.enabled_ext = false;
    TEST_EXPECT(test, (graphics_preparation_eligibility(facts, device).status == EEligibility::eligible));
}

static bool compose(const SAuditFacts& facts, const SAuditProvenance& provenance, schema::CBakedDataBlock& output)
{
    CLiveDocument authored;
    if (!author_audit(facts, provenance, authored))
    {
        return false;
    }
    const schema::SSchemaAssemblyPlan plan{ schema::ESchemaAssembly::existing, schema::ESchemaOutput::runtime_data_block, 1u };
    const schema::SSchemaProcessSource inputs[3]{ { &authored } };
    CBakedDocumentBlock bytes;
    schema::SSchemaProcessingDiagnostic diagnostic;
    schema::SDataBlockDiagnostic storage;
    const bool result = schema::process_schema(plan, inputs, {}, bytes, diagnostic) && output.adopt_local(std::move(bytes), storage);
    if (!result) std::cerr << "audit schema stage " << static_cast<unsigned>(diagnostic.stage) << " reason " << static_cast<unsigned>(diagnostic.reason)
        << " operation " << static_cast<unsigned>(diagnostic.operation.reason) << " instances " << static_cast<unsigned>(diagnostic.instances)
        << " bulk " << static_cast<unsigned>(diagnostic.bulk) << '\n';
    return result;
}

static CBakedValueIndex audit_header(const CBakedDocument& doc)
{
    const CBakedValueIndex instances = doc.object_child(doc.root(), CStringView{ "instances" });
    const CBakedValueIndex group = doc.object_child(instances, CStringView{ "RenderingAuditHeader" });
    return doc.object_child(doc.object_child(group, CStringView{ "rendering_audit" }), CStringView{ "declaration" });
}

static CBakedValueIndex audit_queries(const CBakedDocument& doc)
{
    const CBakedValueIndex data = doc.object_child(doc.root(), CStringView{ "data" });
    const CBakedValueIndex group = doc.object_child(data, CStringView{ "VulkanAuditQuery" });
    return doc.object_child(doc.object_child(group, CStringView{ "vulkan_queries" }), CStringView{ "data" });
}

static void check_observations(tests::TTestContext& test, const schema::CDataBlockView& view, const bool failed)
{
    CBakedDocumentBlock exported;
    schema::SDataOperationDiagnostic diagnostic;
    TEST_EXPECT(test, schema::export_data(view, {}, exported, diagnostic));
    if (!exported.is_ready()) return;
    const CBakedDocument doc = exported.document();
    const CBakedValueIndex bounds = doc.object_child(audit_header(doc), CStringView{ "bounds" });
    const auto number = [&](const CBakedValueIndex row, const char* const name, const std::uint64_t expected)
    {
        std::uint64_t value{};
        TEST_EXPECT(test, (doc.unsigned_integer_value(doc.object_child(row, CStringView{ name }), value) && (value == expected)));
    };
    number(bounds, "layers", 211u);
    number(bounds, "queues", 157u);
    number(bounds, "devices", 43u);
    number(bounds, "attempts", 2u);
    number(bounds, "calls", 7999u);
    number(bounds, "extensions", 911u);
    number(bounds, "aggregate_extensions", 32767u);

    const CBakedValueIndex queries = audit_queries(doc);
    const CBakedValueIndex bootstrap = doc.array_at(queries, 0u);
    const CBakedValueIndex devices = doc.array_at(queries, 1u);
    bool observed{};
    std::int64_t result{};
    TEST_EXPECT(test, (doc.boolean_value(doc.object_child(bootstrap, CStringView{ "has_vk_result" }), observed) && !observed));
    TEST_EXPECT(test, (doc.boolean_value(doc.object_child(devices, CStringView{ "has_vk_result" }), observed) && observed));
    TEST_EXPECT(test, (doc.signed_integer_value(doc.object_child(devices, CStringView{ "vk_result" }), result) &&
        (result == (failed ? -4 : 0))));
    TEST_EXPECT(test, (doc.string_value(doc.object_child(devices, CStringView{ "diagnostic" })) ==
        CStringView{ failed ? "device lost" : "" }));
    if (failed)
    {
        number(devices, "requested", 0x12345678abcdef01ull);
        number(devices, "allowed", 0x1234567812345678ull);
    }
}

static void failed_observation(tests::TTestContext& test, SAuditFacts& facts, const SAuditProvenance& provenance)
{
    facts.complete = false;
    SAuditQuery& devices = facts.queries[1];
    devices.result = VK_ERROR_DEVICE_LOST;
    devices.status = EQueryStatus::failed;
    devices.requested = 0x12345678abcdef01ull;
    devices.allowed = 0x1234567812345678ull;
    devices.diagnostic = "device lost";
    for (const bool observed : { true, false })
    {
        devices.has_result = observed;
        schema::CBakedDataBlock report;
        schema::CDataBlockView view;
        schema::SDataOperationDiagnostic diagnostic;
        TEST_EXPECT(test, (compose(facts, provenance, report) && view.bind(report, {}, diagnostic)));
        if (!view.is_ready()) return;
        TEST_EXPECT(test, (validate_audit(view, provenance) == observed));
        if (observed) check_observations(test, view, true);
    }
}

static void label_cases(tests::TTestContext& test)
{
    //  Exercise every mapping in isolation. These combinations test authoring,
    //  independent of which paths a particular driver can actually select.
    constexpr EQueryKind kinds[]{ EQueryKind::bootstrap, EQueryKind::devices, EQueryKind::properties, EQueryKind::features,
        EQueryKind::identity, EQueryKind::driver, EQueryKind::maintenance, EQueryKind::queues, EQueryKind::memory,
        EQueryKind::extensions, EQueryKind::formats, EQueryKind::shaders, EQueryKind::surface, EQueryKind::image, EQueryKind::budget };
    constexpr EQueryStatus statuses[]{ EQueryStatus::success, EQueryStatus::unsupported, EQueryStatus::unavailable,
        EQueryStatus::not_requested, EQueryStatus::failed, EQueryStatus::limited };
    constexpr EQueryPath paths[]{ EQueryPath::none, EQueryPath::legacy, EQueryPath::core11, EQueryPath::core12,
        EQueryPath::core13, EQueryPath::khr, EQueryPath::ext, EQueryPath::observation };
    constexpr const char* kind_names[]{ "bootstrap", "devices", "properties", "features", "identity", "driver", "maintenance",
        "queues", "memory", "extensions", "formats", "shaders", "surface", "image", "budget" };
    constexpr const char* status_names[]{ "success", "unsupported", "unavailable", "not_requested", "failed", "limited" };
    constexpr const char* path_names[]{ "none", "legacy", "core11", "core12", "core13", "khr", "ext", "observation" };
    static_assert(std::size(kinds) == std::size(kind_names));
    static_assert(std::size(statuses) == std::size(status_names));
    static_assert(std::size(paths) == std::size(path_names));
    constexpr std::size_t path_mask = std::size(paths) - 1u;
    static_assert((std::size(paths) & path_mask) == 0u);
    SAuditFacts facts;
    SAuditProvenance provenance{ 71u, 1u };
    for (const EQueryKind kind : kinds)
    {
        const std::size_t i = facts.queries.size();
        TEST_EXPECT(test, facts.queries.push_back({ 0u, kind, statuses[i % std::size(statuses)], paths[i & path_mask] }));
    }
    if (facts.queries.size() != std::size(kinds)) return;
    for (unsigned i = 0u; i < std::size(statuses); ++i)
    {
        provenance.platform_status = statuses[i];
        schema::CBakedDataBlock report;
        schema::CDataBlockView view;
        schema::SDataOperationDiagnostic diagnostic;
        CBakedDocumentBlock exported;
        TEST_EXPECT(test, (compose(facts, provenance, report) && view.bind(report, {}, diagnostic) &&
            schema::export_data(view, {}, exported, diagnostic)));
        if (!exported.is_ready()) return;
        const CBakedDocument doc = exported.document();
        const auto label = [&](const CBakedValueIndex row, const char* const key, const char* const expected)
        {
            TEST_EXPECT(test, (doc.string_value(doc.object_child(row, CStringView{ key })) == CStringView{ expected }));
        };
        label(audit_header(doc), "platform_status", status_names[i]);
        if (i) continue;
        const CBakedValueIndex queries = audit_queries(doc);
        for (std::uint32_t n = 0u; n < facts.queries.size(); ++n)
        {
            const CBakedValueIndex row = doc.array_at(queries, n);
            label(row, "kind", kind_names[n]);
            label(row, "status", status_names[n % std::size(status_names)]);
            label(row, "path", path_names[n & path_mask]);
        }
    }

    const auto author = [&]()
    {
        CLiveDocument doc;
        return author_audit(facts, provenance, doc);
    };
    SAuditQuery& row = facts.queries[0];
    const SAuditQuery saved = row;
    for (const unsigned value : { 0u, 777u })
    {
        row.kind = static_cast<EQueryKind>(value);
        TEST_EXPECT(test, !author());
        row = saved;
        row.status = static_cast<EQueryStatus>(value);
        TEST_EXPECT(test, !author());
        row = saved;
        provenance.platform_status = static_cast<EQueryStatus>(value);
        TEST_EXPECT(test, !author());
        provenance.platform_status = EQueryStatus::not_requested;
    }
    row.path = static_cast<EQueryPath>(777u);
    TEST_EXPECT(test, !author());
    row = saved;

    tests::TAllocationFailureFixture requests;
    memory::CMemoryAllocator allocator{ &requests, &tests::allocate_with_failure, &tests::deallocate_test_memory };
    memory::CMemoryContext context{ allocator };
    tests::TMemoryContextScope scope{ &context };
    TEST_EXPECT(test, (author() && context.is_attribution_empty()));
    const std::size_t count = requests.attempts;
    TEST_EXPECT(test, (count > 0u));
    for (std::size_t index = 0u; index < count; ++index)
    {
        requests = {};
        requests.fail_on = index;
        TEST_EXPECT(test, (!author() && requests.failed && context.is_attribution_empty()));
    }
}

static void authoring_cases(tests::TTestContext& test)
{
    label_cases(test);
    const SAccess access = controlled_access();
    SAuditLimits limits;
    limits.attempts = 2u;
    limits.devices = 43u;
    limits.queues = 157u;
    limits.layers = 211u;
    limits.extensions = 911u;
    limits.aggregate_extensions = 32767u;
    limits.calls = 7999u;
    CAuditQuery query;
    TEST_EXPECT(test, query.begin(access, limits));
    for (unsigned step = 0u; !query.finished() && (step < 1000u); ++step)
    {
        TEST_EXPECT(test, query.advance(access));
    }
    SAuditFacts& facts = query.facts();
    TEST_EXPECT(test, (query.finished() && facts.complete && (facts.queries.size() >= 2u)));
    if (!facts.complete || (facts.queries.size() < 2u))
    {
        return;
    }
    const SAuditProvenance provenance{ 71u, 1u };
    schema::CBakedDataBlock report;
    schema::CDataBlockView view;
    schema::SDataOperationDiagnostic diagnostic;
    TEST_EXPECT(test, (compose(facts, provenance, report) && view.bind(report, {}, diagnostic) && validate_audit(view, provenance)));
    if (!view.is_ready()) return;
    failed_observation(test, facts, provenance);
    query.invalidate();
    check_observations(test, view, false);
}

static void inventory_storage(tests::TTestContext& test)
{
    const SAccess access = controlled_access();
    tests::TAllocationFailureFixture requests;
    memory::CMemoryAllocator allocator{ &requests, &tests::allocate_with_failure, &tests::deallocate_test_memory };
    memory::CMemoryContext context{ allocator };
    const tests::TMemoryContextScope scope{ &context };
    for (const bool legacy : { false, true })
    {
        driver = {};
        if (legacy) driver.api = VK_API_VERSION_1_0;
        CAuditQuery query;
        TEST_EXPECT(test, (query.begin(access) && query.advance(access)));
        // Retry a one-slot enumeration at three slots, then return just two handles.
        driver.unstable = true;
        TEST_EXPECT(test, query.advance(access));
        driver.unstable = false;
        driver.devices = 3u;
        TEST_EXPECT(test, query.advance(access));
        driver.devices = 2u;
        TEST_EXPECT(test, (query.advance(access) && (query.facts().devices.capacity() == 2u)));
        // A short extension fill after VK_INCOMPLETE must only expose the final prefix.
        TEST_EXPECT(test, (query.advance(access) && query.advance(access)));
        driver.fault = 9u;
        TEST_EXPECT(test, query.advance(access));
        driver.fault = 0u;
        driver.extension_count = 6u;
        TEST_EXPECT(test, query.advance(access));
        driver.extension_count = 4u;
        TEST_EXPECT(test, query.advance(access));
        for (unsigned step = 0u; !query.finished() && (step < 100u); ++step)
        {
            const std::uint32_t queues = driver.queue_calls;
            if (queues == 2u)
            {
                // Verification now sees a larger list, requiring a fresh count and fill.
                driver.queues = 2u;
                driver.session_queues = true;
            }
            const std::uint32_t live = context.get_live_allocation_count();
            TEST_EXPECT(test, query.advance(access));
            if (!queues && driver.queue_calls)
            {
                TEST_EXPECT(test, (context.get_live_allocation_count() == (live + 1u)));
            }
        }
        TEST_EXPECT(test, query.finished());
        {
            const TPodVector<VkPhysicalDevice> handles = query.take_devices();
            const SAuditFacts facts = std::move(query.facts());
            TEST_EXPECT(test, (facts.complete && (facts.devices.size() == 2u) && (handles.size() == 2u) &&
                (handles.capacity() == 3u) && (facts.queues.size() == 4u) && (facts.extensions.size() == 8u) &&
                !facts.devices[0].swapchain && (driver.queue_calls == 9u)));
            std::printf("Audit inventory legacy %u devices %zu capacity %zu stride %zu retained bytes %llu\n",
                static_cast<unsigned>(legacy), facts.devices.size(), facts.devices.capacity(), sizeof(SAuditDevice),
                static_cast<unsigned long long>(context.get_live_allocated_bytes()));
        }
        // The query itself is still alive. All storage should have travelled with the facts and handles.
        TEST_EXPECT(test, context.is_attribution_empty());
    }
    for (const bool cancel : { false, true })
    {
        driver = {};
        CAuditQuery query;
        TEST_EXPECT(test, query.begin(access));
        for (unsigned step = 0u; !driver.queue_calls && (step < 20u); ++step)
        {
            TEST_EXPECT(test, query.advance(access));
        }
        TEST_EXPECT(test, (driver.queue_calls == 1u));
        if (cancel) query.invalidate();
        else
        {
            requests.reject_all = true;
            TEST_EXPECT(test, (query.advance(access) && !query.advance(access) && requests.failed));
            requests.reject_all = false;
            query.invalidate();
        }
        TEST_EXPECT(test, (query.finished() && !query.facts().complete));
        query.facts() = {};
        TEST_EXPECT(test, context.is_attribution_empty());
    }
}

static void profile_replay(tests::TTestContext& test, SAuditFacts& facts, const SAuditProvenance& provenance)
{
    const auto check = [&](const bool accepted)
    {
        schema::CBakedDataBlock report;
        schema::CDataBlockView view;
        schema::SDataOperationDiagnostic diagnostic;
        TEST_EXPECT(test, compose(facts, provenance, report) && view.bind(report, {}, diagnostic));
        TEST_EXPECT(test, view.is_ready() && (validate_audit(view, provenance) == accepted));
    };
    // Both native names are advertised. A second source also advertises surface.
    TPodVector<SAuditExtension>& rows = facts.extensions;
    if (rows.size() < 8u)
    {
        TEST_EXPECT(test, false);
        return;
    }
    SAuditExtension& surface = rows[0];
    SAuditExtension& capabilities = rows[1];
    SAuditExtension& win32 = rows[2];
    SAuditExtension& xcb = rows[3];
    SAuditExtension& ext = rows[4];
    SAuditExtension& khr = rows[5];
    SAuditExtension& debug = rows[6];
    SAuditExtension& second = rows[7];
    TEST_EXPECT(test, surface.enabled && second.enabled && win32.enabled && !xcb.enabled);
    // A different backend may be advertised, but cannot be enabled alongside Win32.
    constexpr char other[] = "VK_KHR_wayland_surface";
    const VkExtensionProperties saved = xcb.value;
    std::memcpy(xcb.value.extensionName, other, sizeof(other));
    check(true);
    xcb.enabled = true;
    check(false);
    xcb.enabled = false;
    xcb.value = saved;
    second.enabled = false;
    check(false);
    surface.enabled = false;
    check(false);
    surface.enabled = second.enabled = true;
    capabilities.enabled = false;
    check(false);
    capabilities.enabled = true;
    win32.enabled = false;
    check(false);
    xcb.enabled = true;
    check(true);
    win32.enabled = true;
    check(false);
    win32.enabled = false;
    facts.enabled_khr = false;
    check(false);
    khr.enabled = false;
    check(false);
    khr.enabled = facts.enabled_khr = true;
    ext.enabled = facts.enabled_ext = false;
    check(false);
    khr.enabled = facts.enabled_khr = false;
    check(false);
    facts.config.profile = EProfile::core;
    surface.enabled = second.enabled = capabilities.enabled = false;
    check(false);
    xcb.enabled = false;
    check(true);
    std::memcpy(xcb.value.extensionName, other, sizeof(other));
    check(true);
    xcb.enabled = true;
    check(false);
    xcb.enabled = false;
    xcb.value = saved;

    facts.config.diagnostics = EDiagnostics::off;
    check(false);
    debug.enabled = false;
    check(true);
    facts.config.diagnostics = EDiagnostics::required;
    check(false);
    debug.enabled = true;
    constexpr char settings[] = VK_EXT_LAYER_SETTINGS_EXTENSION_NAME;
    std::memcpy(win32.value.extensionName, settings, sizeof(settings));
    win32.enabled = true;
    check(false);
    facts.config.diagnostics = EDiagnostics::synchronisation;
    check(true);
    win32.enabled = false;
    check(false);
    facts.config.diagnostics = EDiagnostics::required;
    for (SAuditExtension* const row : { &xcb, &capabilities, &surface })
    {
        row->enabled = true;
        second.enabled = surface.enabled;
        check(false);
        row->enabled = second.enabled = false;
    }
    for (std::size_t i = 0u; i < facts.queries.size(); ++i)
    {
        SAuditQuery& query = facts.queries[i];
        if (query.kind != EQueryKind::surface) continue;
        TEST_EXPECT(test, query.status == EQueryStatus::not_requested);
        query.status = EQueryStatus::success;
        check(false);
        facts.complete = false;
        check(false);
        query.status = EQueryStatus::not_requested;
        check(true);
        return;
    }
    TEST_EXPECT(test, false);
}

static void query_cases(tests::TTestContext& test, const bool profiles_only)
{
    if (!profiles_only) inventory_storage(test);
    for (std::uint32_t scenario = 0u; scenario < 43u; ++scenario)
    {
        const bool profile_case = ((scenario >= 31u) && (scenario <= 33u)) || (scenario == 42u);
        if (profiles_only && !profile_case)
        {
            continue;
        }
        driver = {};
        if (scenario == 1u) driver.api = VK_API_VERSION_1_0;
        if (scenario == 2u) driver.devices = 0u;
        if (scenario == 3u) driver.devices = 65u;
        if (scenario == 4u) driver.unstable = true;
        if (scenario == 5u) driver.queue_unstable = true;
        if (scenario == 6u) driver.invalid_text = true;
        if (scenario == 7u) driver.bad_memory = true;
        if (scenario == 8u) { driver.api = VK_API_VERSION_1_1; driver.missing_driver = true; }
        if (scenario == 10u) driver.queues = 257u;
        if (scenario == 11u) driver.queues = 0u;
        if (scenario == 12u) driver.extension_count = 0u;
        if (scenario == 13u) driver.extension_count = 1025u;
        if (scenario == 14u) driver.fault = 9u;
        if (scenario == 15u) driver.fault = 7u;
        if (scenario == 16u) driver.fault = 8u;
        if (scenario == 17u) driver.fault = 5u;
        if (scenario == 18u) driver.fault = 4u;
        if (scenario == 19u) driver.fault = 2u;
        if (scenario == 20u) driver.fault = 1u;
        if (scenario == 21u) driver.fault = 6u;
        if (scenario == 22u) driver.fault = 3u;
        if (scenario == 23u) driver.fault = 10u;
        if ((scenario >= 36u) && (scenario <= 41u))
        {
            driver.addresses = 3u;
            driver.fault = scenario - 25u;
        }
        if (scenario == 30u) driver.api = VK_API_VERSION_1_1;
        SObservations observations;
        SConfig config;
        observations.loader_api = observations.requested_api = VK_API_VERSION_1_3;
        if (profile_case)
        {
            driver.extension_count = 6u;
            driver.ext_only = scenario == 33u;
            const bool khr_only = scenario == 42u;
            if (scenario != 32u) config.profile = EProfile::presentation;
            const auto advertise = [&](const char* const name, const bool selected)
            {
                VkExtensionProperties extension{};
                std::memcpy(extension.extensionName, name, (std::strlen(name) + 1u));
                TEST_EXPECT(test, observations.global.push_back(extension));
                if (selected && (config.profile == EProfile::presentation))
                {
                    observations.enabled[observations.enabled_count++] = name;
                }
            };
            advertise(VK_KHR_SURFACE_EXTENSION_NAME, true);
            advertise(VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME, true);
            advertise("VK_KHR_win32_surface", (scenario == 31u));
            advertise("VK_KHR_xcb_surface", (scenario != 31u));
            if (!khr_only) advertise(VK_EXT_SURFACE_MAINTENANCE_1_EXTENSION_NAME, true);
            if (!driver.ext_only) advertise(VK_KHR_SURFACE_MAINTENANCE_1_EXTENSION_NAME, true);
            if (scenario == 31u)
            {
                config.diagnostics = EDiagnostics::required;
                VkLayerProperties layer{};
                constexpr char name[] = "VK_LAYER_KHRONOS_validation";
                std::memcpy(layer.layerName, name, sizeof(name));
                TEST_EXPECT(test, observations.layers.push_back(layer));
                advertise(VK_EXT_DEBUG_UTILS_EXTENSION_NAME, true);
                TEST_EXPECT(test, observations.validation.push_back(observations.global[0]));
            }
        }
        if (scenario == 34u)
        {
            VkLayerProperties layer{};
            std::memcpy(layer.layerName, "duplicate", sizeof("duplicate"));
            TEST_EXPECT(test, observations.layers.push_back(layer) && observations.layers.push_back(layer));
        }
        if (scenario == 35u)
        {
            VkExtensionProperties extension{};
            std::memcpy(extension.extensionName, "duplicate", sizeof("duplicate"));
            TEST_EXPECT(test, observations.global.push_back(extension) && observations.global.push_back(extension));
        }
        if (scenario == 24u) TEST_EXPECT(test, observations.layers.resize(257u));
        if (scenario == 25u) TEST_EXPECT(test, observations.global.resize(1025u));
        if (scenario == 26u) observations.global_attempts = 4u;
        if (scenario == 27u) TEST_EXPECT(test, observations.validation.resize(1025u));
        if (scenario == 28u) { driver.extension_count = 1024u; driver.devices = 64u; }
        if (scenario == 28u)
        {
            TEST_EXPECT(test, observations.global.resize(1024u));
            for (std::size_t i = 0u; i < observations.global.size(); ++i)
            {
                observations.global[i] = {};
                std::snprintf(observations.global[i].extensionName, VK_MAX_EXTENSION_NAME_SIZE, "VK_CONTROLLED_instance_%u", static_cast<unsigned>(i));
            }
        }
        if (scenario == 29u)
        {
            VkLayerProperties layer{};
            layer.layerName[0] = static_cast<char>(0xff);
            TEST_EXPECT(test, observations.layers.push_back(layer));
        }
        const SAccess access{ reinterpret_cast<VkInstance>(1u), &resolve, VK_API_VERSION_1_3, config, &observations, &devices };
        CAuditQuery query;
        SAuditLimits limits;
        if (scenario == 9u) limits.calls = 2u;
        TEST_EXPECT(test, query.begin(access, limits));
        for (unsigned step = 0u; !query.finished() && (step < 10000u); ++step)
        {
            const std::uint32_t before = driver.calls;
            TEST_EXPECT(test, query.advance(access));
            TEST_EXPECT(test, ((driver.calls - before) <= 1u));
        }
        const bool expected = (scenario < 3u) || (scenario == 8u) || (scenario == 11u) || (scenario == 12u) ||
            (scenario == 30u) || profile_case || (scenario == 40u);
        TEST_EXPECT(test, query.finished() && !driver.bad_chain && (query.facts().complete == expected));
        TEST_EXPECT(test, (driver.calls == query.facts().native_calls));
        if (!expected) continue;
        TEST_EXPECT(test, (query.facts().devices.size() == driver.devices));
        TEST_EXPECT(test, (query.facts().devices.capacity() == driver.devices));
        if (driver.devices)
        {
            const SAuditDevice& device = query.facts().devices[0];
            TEST_EXPECT(test, (driver.formats == 11u) && (device.baseline == (scenario != 1u)));
            TEST_EXPECT(test, (device.identity_queried == device.baseline));
            if (scenario == 40u)
            {
                TEST_EXPECT(test, (device.drm_queried && device.pci_queried && device.drm.hasPrimary &&
                    !device.drm.hasRender && !device.drm.renderMajor && !device.drm.renderMinor));
            }
            TEST_EXPECT(test, (device.driver_queried == ((scenario != 1u) && (scenario != 8u))));
            TEST_EXPECT(test, (device.features.shaderInt64 == VK_TRUE) && (device.properties.limits.minTexelOffset == -8));
            TEST_EXPECT(test, device.non_semantic == (scenario != 8u));
            if (profile_case)
            {
                TEST_EXPECT(test, device.maintenance_queried && device.maintenance && device.ext_maintenance &&
                    (device.khr_dependencies != driver.ext_only) && (device.ext_dependencies == (scenario != 42u)) &&
                    (device.khr_maintenance != driver.ext_only));
                TEST_EXPECT(test, (query.facts().enabled_ext == ((scenario == 31u) || driver.ext_only)) &&
                    (query.facts().enabled_khr == ((scenario == 31u) || (scenario == 42u))));
            }
        }
        const SAuditProvenance provenance{ 71u, 1u };
        schema::CBakedDataBlock report;
        const bool composed = compose(query.facts(), provenance, report);
        TEST_EXPECT(test, composed);
        if (!composed) continue;
        schema::CDataBlockView view;
        schema::SDataOperationDiagnostic diagnostic;
        TEST_EXPECT(test, view.bind(report, {}, diagnostic));
        TEST_EXPECT(test, validate_audit(view, provenance));
        const CDocumentWriteResult json = inspect_audit(view);
        TEST_EXPECT(test, json.report.succeeded());
        if (json.report.succeeded())
        {
            const std::string text(reinterpret_cast<const char*>(json.output.data()), json.report.logical_text_byte_size);
            TEST_EXPECT(test, (text.find("maxImageDimension1D") != std::string::npos));
            TEST_EXPECT(test, (text.find("vulkan_device_audit_v1") != std::string::npos));
        }
        if (scenario == 31u) profile_replay(test, query.facts(), provenance);
        query.invalidate();
        TEST_EXPECT(test, validate_audit(view, provenance));
    }
}

}   //  namespace audit_tests

int run_vulkan_device_terminal_peer();
int run_vulkan_pipeline_terminal_peer();
int run_vulkan_session_terminal_peer();
int run_vulkan_compute_terminal_peer();
void run_platform_pipeline_cases(tests::TTestContext& test, const unsigned scenario);

int run_vulkan_audit(const char* const scenario)
{
    if (std::strcmp(scenario, "session-terminal-peer") == 0)
    {
        return run_vulkan_session_terminal_peer();
    }
    if (std::strcmp(scenario, "compute-terminal-peer") == 0)
    {
        return run_vulkan_compute_terminal_peer();
    }
    if (std::strcmp(scenario, "pipeline-terminal-peer") == 0)
    {
        return run_vulkan_pipeline_terminal_peer();
    }
    if (std::strcmp(scenario, "device-terminal-peer") == 0)
    {
        return run_vulkan_device_terminal_peer();
    }
    tests::TTestContext test;
    tests::TMemoryContextScope memory{ test_environment::rendering_memory_context() };
    if (std::strncmp(scenario, "session-window-", 15u) == 0)
    {
        const unsigned number = static_cast<unsigned>(std::atoi(scenario + 15u));
        TEST_EXPECT(test, (number < 88u));
        // Internal 89–91 are the mixed compute/session schedules below.
        if (number < 88u) run_platform_pipeline_cases(test, (number + ((number < 85u) ? 4u : 7u)));
    }
    else if (std::strcmp(scenario, "compute-session-window") == 0)
        run_platform_pipeline_cases(test, 89u);
    else if (std::strcmp(scenario, "compute-session-window-inverse") == 0)
        run_platform_pipeline_cases(test, 90u);
    else if (std::strcmp(scenario, "compute-session-window-close") == 0)
        run_platform_pipeline_cases(test, 91u);
    else if ((std::strncmp(scenario, "pipeline-window-", 16u) == 0) && (std::strlen(scenario) == 17u) &&
        (scenario[16] >= '0') && (scenario[16] <= '3'))
    {
        run_platform_pipeline_cases(test, static_cast<unsigned>(scenario[16] - '0'));
    }
    else if (std::strcmp(scenario, "query") == 0) audit_tests::query_cases(test, false);
    else if (std::strcmp(scenario, "profiles") == 0) audit_tests::query_cases(test, true);
    else if (std::strcmp(scenario, "authoring") == 0) audit_tests::authoring_cases(test);
    else if (std::strcmp(scenario, "ownership") == 0) audit_tests::ownership_cases(test, 0u);
    else if (std::strcmp(scenario, "status") == 0) audit_tests::ownership_cases(test, 25u);
    else if (std::strncmp(scenario, "prepare-", 8u) == 0)
    {
        const char* const number = scenario + 8u;
        const std::size_t length = std::strlen(number);
        unsigned group{ 24u };
        if ((length == 1u) && (number[0] >= '0') && (number[0] <= '9'))
        {
            group = static_cast<unsigned>(number[0] - '0');
        }
        else if ((length == 2u) && (number[0] >= '1') && (number[0] <= '2') && (number[1] >= '0') && (number[1] <= '9'))
        {
            group = (static_cast<unsigned>(number[0] - '0') * 10u) + static_cast<unsigned>(number[1] - '0');
        }
        if (group < 24u) audit_tests::ownership_cases(test, (group + 1u));
        else TEST_EXPECT(test, false);
    }
    else if (std::strcmp(scenario, "selection") == 0) audit_tests::selection_cases(test);
    else if (std::strcmp(scenario, "device") == 0) device_tests::cases(test);
#if MV_PLATFORM_LINUX
    else if (std::strcmp(scenario, "xcb-client") == 0) device_tests::xcb_cases(test);
#endif
    else if (std::strcmp(scenario, "pipeline-artifact") == 0) pipeline_tests::artifact_cases(test);
    else if (std::strcmp(scenario, "pipeline-fixtures") == 0) pipeline_tests::fixture_cases(test);
    else if (std::strcmp(scenario, "pipeline-native") == 0) pipeline_tests::native_cases(test, true);
    else if (std::strcmp(scenario, "pipeline-native-off") == 0) pipeline_tests::native_cases(test, false);
    else if (std::strcmp(scenario, "pipeline-native-faults") == 0) pipeline_tests::native_fault_cases(test);
    else if (std::strcmp(scenario, "session-native") == 0) session_tests::native_cases(test);
    else if (std::strcmp(scenario, "compute-controlled") == 0) compute_tests::controlled_cases(test);
    else if (std::strncmp(scenario, "pipeline-peer", 13u) == 0) audit_tests::pipeline_peer_cases(test, scenario);
    else if (std::strncmp(scenario, "compute-peer", 12u) == 0) audit_tests::compute_peer_cases(test, scenario);
    else if (std::strcmp(scenario, "pipeline-geometry") == 0) audit_tests::pipeline_geometry_cases(test);
    else if ((std::strncmp(scenario, "device-peer", 11u) == 0) ||
        (std::strncmp(scenario, "device-worker-", 14u) == 0) || (std::strncmp(scenario, "selection-worker-", 17u) == 0))
    {
        audit_tests::device_peer_cases(test, scenario);
    }
    else if (std::strcmp(scenario, "section") == 0) audit_tests::section_cases(test);
    else if (std::strcmp(scenario, "modes") == 0) audit_tests::mode_cases(test);
    else if (std::strcmp(scenario, "composition") == 0) audit_tests::composition_cases(test);
    else if (std::strcmp(scenario, "admission") == 0) audit_tests::admission_cases(test);
    else if (std::strcmp(scenario, "close") == 0) audit_tests::close_cases(test);
    else if (std::strcmp(scenario, "baseline-cpu") == 0) audit_tests::baseline_cpu_cases(test);
    else if (std::strcmp(scenario, "baseline-owner") == 0) audit_tests::baseline_owner_cases(test, 0u);
    else if (std::strcmp(scenario, "baseline-load") == 0) audit_tests::baseline_owner_cases(test, 1u);
    else if (std::strcmp(scenario, "baseline-reload") == 0) audit_tests::baseline_owner_cases(test, 2u);
    else if (std::strcmp(scenario, "baseline-alloc-load") == 0) audit_tests::baseline_allocation_cases(test, true);
    else if (std::strcmp(scenario, "baseline-alloc-compare") == 0) audit_tests::baseline_allocation_cases(test, false);
    else if (std::strcmp(scenario, "baseline-counters") == 0) audit_tests::baseline_counter_cases(test);
    else if (std::strcmp(scenario, "baseline-state") == 0) audit_tests::baseline_state_cases(test);
    else if (std::strcmp(scenario, "baseline-files") == 0) audit_tests::baseline_file_cases(test);
    else if (std::strcmp(scenario, "baseline-devices") == 0) audit_tests::baseline_device_cases(test);
    else if ((std::strncmp(scenario, "baseline-mask-", 14u) == 0) && (std::strlen(scenario) == 15u) &&
        (scenario[14] >= '0') && (scenario[14] <= '3'))
    {
        audit_tests::baseline_mask_cases(test, static_cast<unsigned>(scenario[14] - '0'));
    }
    else if ((std::strncmp(scenario, "baseline-required-", 18u) == 0) && (std::strlen(scenario) == 19u) &&
        (scenario[18] >= '0') && (scenario[18] <= '9'))
    {
        audit_tests::baseline_required_cases(test, static_cast<unsigned>(scenario[18] - '0'));
    }
    else if ((std::strncmp(scenario, "baseline-provenance-", 20u) == 0) && (std::strlen(scenario) == 21u) &&
        (scenario[20] >= '0') && (scenario[20] <= '5'))
    {
        audit_tests::baseline_provenance_cases(test, static_cast<unsigned>(scenario[20] - '0'));
    }
    else if ((std::strncmp(scenario, "baseline-retained-", 18u) == 0) && (std::strlen(scenario) == 19u) &&
        (scenario[18] >= '0') && (scenario[18] <= '6'))
    {
        audit_tests::baseline_retained_cases(test, static_cast<unsigned>(scenario[18] - '0'));
    }
    else if ((std::strncmp(scenario, "baseline-disposal-", 18u) == 0) && (std::strlen(scenario) == 19u) &&
        (scenario[18] >= '0') && (scenario[18] <= '8'))
    {
        audit_tests::baseline_disposal_cases(test, static_cast<unsigned>(scenario[18] - '0'));
    }
    else if ((std::strncmp(scenario, "baseline-global-", 16u) == 0) && (std::strlen(scenario) == 17u) &&
        (scenario[16] >= '0') && (scenario[16] <= '5'))
    {
        audit_tests::baseline_global_cases(test, static_cast<unsigned>(scenario[16] - '0'));
    }
    else if ((std::strncmp(scenario, "baseline-owner-case-", 20u) == 0) && (std::strlen(scenario) == 21u) &&
        (scenario[20] >= '0') && (scenario[20] <= '8'))
    {
        audit_tests::baseline_owner_cases(test, 0u, static_cast<unsigned>(scenario[20] - '0'));
    }
    else if ((std::strncmp(scenario, "baseline-usability-", 19u) == 0) && (std::strlen(scenario) == 20u) &&
        (scenario[19] >= '0') && (scenario[19] <= '1'))
    {
        audit_tests::baseline_usability_cases(test, static_cast<unsigned>(scenario[19] - '0'));
    }
    else if ((std::strncmp(scenario, "baseline-gpu-", 13u) == 0) && (std::strlen(scenario) == 14u) &&
        (scenario[13] >= '0') && (scenario[13] <= '2'))
    {
        audit_tests::baseline_gpu_cases(test, static_cast<unsigned>(scenario[13] - '0'));
    }
    else if ((std::strncmp(scenario, "baseline-bounds-loaded-", 23u) == 0) && (std::strlen(scenario) == 24u) &&
        (scenario[23] >= '0') && (scenario[23] <= '6'))
    {
        audit_tests::baseline_bounds_loaded_cases(test, static_cast<unsigned>(scenario[23] - '0'));
    }
    else if ((std::strncmp(scenario, "baseline-bounds-", 16u) == 0) && (std::strlen(scenario) == 17u) &&
        (scenario[16] >= '0') && (scenario[16] <= '6'))
    {
        audit_tests::baseline_bounds_cases(test, static_cast<unsigned>(scenario[16] - '0'));
    }
    else if (std::strncmp(scenario, "baseline-boundary-", 18u) == 0)
    {
        const char* const value = scenario + 18u;
        unsigned group{ UINT_MAX };
        if ((std::strlen(value) == 1u) && (value[0] >= '0') && (value[0] <= '9'))
        {
            group = static_cast<unsigned>(value[0] - '0');
        }
        else if ((std::strlen(value) == 2u) && (value[0] == '1') && (value[1] >= '0') && (value[1] <= '5'))
        {
            group = 10u + static_cast<unsigned>(value[1] - '0');
        }
        if (group < 16u) audit_tests::baseline_boundary_cases(test, group);
        else TEST_EXPECT(test, false);
    }
    else if ((std::strncmp(scenario, "association-", 12u) == 0) && (std::strlen(scenario) == 13u) &&
        (scenario[12] >= '0') && (scenario[12] <= '8'))
    {
        audit_tests::association_cases(test, static_cast<unsigned>(scenario[12] - '0'));
    }
    else if ((std::strncmp(scenario, "baseline-randr-", 15u) == 0) && (std::strlen(scenario) == 16u) &&
        (scenario[15] >= '0') && (scenario[15] <= '5'))
    {
        audit_tests::baseline_randr_cases(test, static_cast<unsigned>(scenario[15] - '0'));
    }
    else if ((std::strncmp(scenario, "baseline-platform-", 18u) == 0) && (std::strlen(scenario) == 19u) &&
        (scenario[18] >= '0') && (scenario[18] <= '3'))
    {
        audit_tests::baseline_platform_cases(test, static_cast<unsigned>(scenario[18] - '0'));
    }
    else if ((std::strncmp(scenario, "baseline-changes-", 17u) == 0) && (std::strlen(scenario) == 18u) &&
        (scenario[17] >= '0') && (scenario[17] <= '4'))
    {
        audit_tests::baseline_changes_cases(test, static_cast<unsigned>(scenario[17] - '0'));
    }
    else if ((std::strncmp(scenario, "baseline-invalid-", 17u) == 0) && (std::strlen(scenario) == 18u) &&
        (scenario[17] >= '0') && (scenario[17] <= '3'))
    {
        audit_tests::baseline_validation_cases(test, static_cast<unsigned>(scenario[17] - '0'));
    }
    else TEST_EXPECT(test, false);
    return test.report("VulkanAudit");
}
