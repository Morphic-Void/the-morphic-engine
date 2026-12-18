
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    device_cases.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    08 Dec 26
//
//  Controlled queue, surface-query and exact device-creation/rollback checks.

#include "rendering/runtime/vulkan/device/vulkan_device.hpp"
#include "tests/support/test_context.hpp"
#include "tests/support/test_allocator.hpp"
#include "tests/support/test_scopes.hpp"
#include <cstring>

namespace device_tests
{

using namespace rendering::vulkan;

struct SDriver
{
    tests::TTestContext* test{};
    std::uint32_t creates{}, destroys{}, queues{}, format_calls{}, mode_calls{}, support_calls{};
    std::uint32_t capability_calls{};
    VkPhysicalDevice unsupported{}, failed{}, lost{}, contradictory{}, oversized{};
    bool omit_colour_space{}, fail_after_support{};
    bool retry_formats{}, retry_modes{}, omit_fill{}, omit_support{};
    bool incomplete{}, cap{}, surface_lost{}, create_failed{}, missing_destroy{}, missing_queue{};
    bool presentation{}, khr{}, zero_extent{};
    bool mode_cap{}, mode_incomplete{}, format_grow{}, mode_grow{}, invalid_support{}, capability_failure{};
    bool empty_formats{}, empty_modes{}, null_device{}, null_queue{};
    const char* missing{};
    PFN_vkGetDeviceProcAddr pipeline_resolver{};
    std::uint32_t present_family{ 1u };
    VkFormat format{ VK_FORMAT_B8G8R8A8_SRGB };
    VkSurfaceKHR lost_surface{};
};
static SDriver* active{};

static VKAPI_ATTR VkResult VKAPI_CALL support(const VkPhysicalDevice physical, const std::uint32_t family, const VkSurfaceKHR surface, VkBool32* const value)
{
    ++active->support_calls;
    if (physical == active->lost) return VK_ERROR_SURFACE_LOST_KHR;
    if ((physical == active->failed) || (active->fail_after_support && (family == 2u)))
    {
        return VK_ERROR_OUT_OF_HOST_MEMORY;
    }
    if (active->omit_support) return VK_SUCCESS;
    if (physical == active->unsupported)
    {
        *value = VK_FALSE;
        return VK_SUCCESS;
    }
    if (active->surface_lost) active->lost_surface = surface;
    else TEST_EXPECT(*active->test, (!active->lost_surface || (surface != active->lost_surface)));
    *value = active->invalid_support ? 2u : ((family == active->present_family) ? VK_TRUE : VK_FALSE);
    return active->surface_lost ? VK_ERROR_SURFACE_LOST_KHR : VK_SUCCESS;
}
static VKAPI_ATTR VkResult VKAPI_CALL capabilities(const VkPhysicalDevice physical, VkSurfaceKHR, VkSurfaceCapabilitiesKHR* const value)
{
    ++active->capability_calls;
    TEST_EXPECT(*active->test, physical != active->unsupported);
    *value = { 2u, 3u, { UINT32_MAX, UINT32_MAX }, { 1u, 1u }, { 4096u, 4096u }, 1u,
        VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR, VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR,
        VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT };
    if (physical == active->contradictory) value->currentExtent = { 4097u, 768u };
    if (physical == active->oversized) value->currentExtent = value->maxImageExtent = { 4097u, 768u };
    if (active->zero_extent)
    {
        value->currentExtent = value->minImageExtent = value->maxImageExtent = {};
    }
    return active->capability_failure ? VK_ERROR_INITIALIZATION_FAILED : VK_SUCCESS;
}
static VKAPI_ATTR VkResult VKAPI_CALL formats(VkPhysicalDevice, VkSurfaceKHR, std::uint32_t* const count, VkSurfaceFormatKHR* const values)
{
    ++active->format_calls;
    if (!values)
    {
        *count = active->cap ? 257u : (active->empty_formats ? 0u : 1u);
        return VK_SUCCESS;
    }
    if (active->incomplete) return VK_INCOMPLETE;
    *count = active->format_grow ? 2u : 1u;
    if (active->retry_formats && (active->format_calls == 2u))
    {
        values[0] = { VK_FORMAT_R8G8B8A8_SRGB, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR };
        return VK_INCOMPLETE;
    }
    if (active->omit_colour_space) values[0].format = active->format;
    else if (!active->omit_fill) values[0] = { active->format, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR };
    return VK_SUCCESS;
}
static VKAPI_ATTR VkResult VKAPI_CALL modes(VkPhysicalDevice, VkSurfaceKHR, std::uint32_t* const count, VkPresentModeKHR* const values)
{
    ++active->mode_calls;
    if (!values)
    {
        *count = active->mode_cap ? 65u : (active->empty_modes ? 0u : 1u);
        return VK_SUCCESS;
    }
    if (active->mode_incomplete) return VK_INCOMPLETE;
    *count = active->mode_grow ? 2u : 1u;
    if (active->retry_modes && (active->mode_calls == 2u))
    {
        values[0] = VK_PRESENT_MODE_MAILBOX_KHR;
        return VK_INCOMPLETE;
    }
    values[0] = VK_PRESENT_MODE_FIFO_KHR;
    return VK_SUCCESS;
}
static VKAPI_ATTR void VKAPI_CALL destroy(VkDevice, const VkAllocationCallbacks* const allocator)
{
    TEST_EXPECT(*active->test, !allocator);
    ++active->destroys;
}
static VKAPI_ATTR void VKAPI_CALL queue(VkDevice, const std::uint32_t family, const std::uint32_t index, VkQueue* const value)
{
    TEST_EXPECT(*active->test, ((family < 3u) && !index));
    ++active->queues;
    *value = active->null_queue ? VK_NULL_HANDLE : reinterpret_cast<VkQueue>(static_cast<std::uintptr_t>(family + 1u));
}
static VKAPI_ATTR VkResult VKAPI_CALL create(VkPhysicalDevice, const VkDeviceCreateInfo* const info,
    const VkAllocationCallbacks* const allocator, VkDevice* const value)
{
    ++active->creates;
    TEST_EXPECT(*active->test, (!allocator && !info->flags && !info->enabledLayerCount && !info->ppEnabledLayerNames));
    const VkPhysicalDeviceFeatures zero{};
    TEST_EXPECT(*active->test, (info->pEnabledFeatures && (std::memcmp(info->pEnabledFeatures, &zero, sizeof(zero)) == 0)));
    TEST_EXPECT(*active->test, ((info->queueCreateInfoCount > 0u) && (info->queueCreateInfoCount <= 3u)));
    for (std::uint32_t i = 0u; i < info->queueCreateInfoCount; ++i)
    {
        const VkDeviceQueueCreateInfo& item = info->pQueueCreateInfos[i];
        TEST_EXPECT(*active->test, ((item.sType == VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO) && !item.pNext && !item.flags &&
            (item.queueCount == 1u) && (item.pQueuePriorities[0] == 1.0f)));
        for (std::uint32_t j = 0u; j < i; ++j)
        {
            TEST_EXPECT(*active->test, (item.queueFamilyIndex != info->pQueueCreateInfos[j].queueFamilyIndex));
        }
    }
    if (active->presentation)
    {
        TEST_EXPECT(*active->test, ((info->enabledExtensionCount == 2u) && info->pNext));
        if ((info->enabledExtensionCount == 2u) && info->pNext)
        {
            const auto* const feature = static_cast<const VkPhysicalDeviceSwapchainMaintenance1FeaturesKHR*>(info->pNext);
            TEST_EXPECT(*active->test, ((feature->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SWAPCHAIN_MAINTENANCE_1_FEATURES_KHR) &&
                !feature->pNext && (feature->swapchainMaintenance1 == VK_TRUE)));
            TEST_EXPECT(*active->test, (std::strcmp(info->ppEnabledExtensionNames[0], VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0));
            TEST_EXPECT(*active->test, (std::strcmp(info->ppEnabledExtensionNames[1],
                active->khr ? VK_KHR_SWAPCHAIN_MAINTENANCE_1_EXTENSION_NAME : VK_EXT_SWAPCHAIN_MAINTENANCE_1_EXTENSION_NAME) == 0));
        }
    }
    else TEST_EXPECT(*active->test, (!info->pNext && !info->enabledExtensionCount && !info->ppEnabledExtensionNames));
    if (active->create_failed)
    {
        return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    }
    *value = active->null_device ? VK_NULL_HANDLE : reinterpret_cast<VkDevice>(std::uintptr_t{ 55u });
    return VK_SUCCESS;
}
static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL device_resolve(VkDevice, const char* const name)
{
    if (std::strcmp(name, "vkDestroyDevice") == 0)
    {
        return active->missing_destroy ? nullptr : reinterpret_cast<PFN_vkVoidFunction>(&destroy);
    }
    if (std::strcmp(name, "vkGetDeviceQueue") == 0)
    {
        return active->missing_queue ? nullptr : reinterpret_cast<PFN_vkVoidFunction>(&queue);
    }
    return active->pipeline_resolver ? active->pipeline_resolver(VK_NULL_HANDLE, name) : nullptr;
}
static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL resolve(VkInstance, const char* const name)
{
    if (active->missing && (std::strcmp(name, active->missing) == 0))
    {
        return nullptr;
    }
    if (std::strcmp(name, "vkGetPhysicalDeviceSurfaceSupportKHR") == 0)
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&support);
    }
    if (std::strcmp(name, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR") == 0)
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&capabilities);
    }
    if (std::strcmp(name, "vkGetPhysicalDeviceSurfaceFormatsKHR") == 0)
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&formats);
    }
    if (std::strcmp(name, "vkGetPhysicalDeviceSurfacePresentModesKHR") == 0)
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&modes);
    }
    if (std::strcmp(name, "vkCreateDevice") == 0)
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&create);
    }
    if (std::strcmp(name, "vkDestroyDevice") == 0)
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&destroy);
    }
    if (std::strcmp(name, "vkGetDeviceProcAddr") == 0)
    {
        return reinterpret_cast<PFN_vkVoidFunction>(&device_resolve);
    }
    return nullptr;
}

PFN_vkGetInstanceProcAddr controlled_dispatch(tests::TTestContext& test) noexcept
{
    static SDriver driver;
    driver = {};
    driver.test = &test;
    active = &driver;
    return &resolve;
}

unsigned created_devices() noexcept { return active->creates; }
unsigned destroyed_devices() noexcept { return active->destroys; }
void fail_creation(const bool fail) noexcept { active->create_failed = fail; }
void lose_surface(const bool lost) noexcept { active->surface_lost = lost; }
unsigned support_calls() noexcept { return active->support_calls; }
unsigned dependent_calls() noexcept { return active->capability_calls + active->format_calls + active->mode_calls; }
void surface_support(const std::uint32_t family, const bool malformed) noexcept
{
    active->present_family = family;
    active->invalid_support = malformed;
}
void exclude_first_device() noexcept
{
    active->unsupported = reinterpret_cast<VkPhysicalDevice>(std::uintptr_t{ 1u });
}
void presentation_setup() noexcept
{
    active->presentation = active->khr = true;
    active->present_family = 0u;
}
void headless_setup() noexcept { active->presentation = false; }
void zero_surface_extent(const bool zero) noexcept { active->zero_extent = zero; }
void session_capability(const unsigned variant) noexcept
{
    if (variant < 3u) active->present_family = variant;
    else active->format = VK_FORMAT_R8G8B8A8_SRGB;
}
void pipeline_dispatch(const PFN_vkGetDeviceProcAddr resolver) noexcept { active->pipeline_resolver = resolver; }

static void reuse_profiles(tests::TTestContext& test)
{
    SEnabledDeviceProfile compute;
    compute.purposes = k_purpose_compute;
    compute.api = VK_API_VERSION_1_1;
    compute.queues.compute = compute.queues.families[0] = 0u;
    compute.queues.count = 1u;
    SEnabledDeviceProfile graphics = compute;
    graphics.purposes = k_purpose_graphics;
    graphics.queues.compute = k_no_queue;
    graphics.queues.graphics = 0u;
    SEnabledDeviceProfile combined = graphics;
    combined.purposes |= k_purpose_compute;
    combined.queues.compute = 0u;
    TEST_EXPECT(test, (enabled_device_valid(compute) && enabled_device_valid(graphics) && enabled_device_valid(combined)));
    TEST_EXPECT(test, enabled_device_satisfies(compute, graphics));
    TEST_EXPECT(test, enabled_device_satisfies(graphics, compute));
    TEST_EXPECT(test, enabled_device_satisfies(compute, combined));
    TEST_EXPECT(test, enabled_device_satisfies(graphics, combined));
    SEnabledDeviceProfile other_family = graphics;
    other_family.queues.graphics = other_family.queues.families[0] = 1u;
    TEST_EXPECT(test, !enabled_device_satisfies(compute, other_family));
    SEnabledDeviceProfile presentation = graphics;
    presentation.purposes |= k_purpose_presentation;
    presentation.queues.present = 0u;
    presentation.maintenance = EMaintenance::khr;
    presentation.swapchain_maintenance = 1u;
    TEST_EXPECT(test, !enabled_device_satisfies(compute, presentation));
    TEST_EXPECT(test, enabled_device_satisfies(presentation, compute));
    SEnabledDeviceProfile split = presentation;
    split.queues.count = 2u;
    split.queues.present = split.queues.families[1] = 1u;
    TEST_EXPECT(test, enabled_device_satisfies(split, presentation));
    TEST_EXPECT(test, !enabled_device_satisfies(presentation, split));
    SEnabledDeviceProfile ext = presentation;
    ext.maintenance = EMaintenance::ext;
    TEST_EXPECT(test, !enabled_device_satisfies(presentation, ext));
    SEnabledDeviceProfile newer = compute;
    newer.api = VK_API_VERSION_1_2;
    TEST_EXPECT(test, !enabled_device_satisfies(compute, newer));
    SEnabledDeviceProfile invalid = compute;
    invalid.queues.count = 0u;
    TEST_EXPECT(test, !enabled_device_satisfies(invalid, compute));
    TEST_EXPECT(test, !enabled_device_satisfies(compute, invalid));
    invalid = compute;
    invalid.swapchain_maintenance = 1u;
    TEST_EXPECT(test, !enabled_device_satisfies(invalid, compute));
}

static void support_cases(tests::TTestContext& test, const SAccess& instance, const VkPhysicalDevice physical,
    const VkSurfaceKHR surface)
{
    SDriver& driver = *active;
    for (unsigned scenario = 0u; scenario < 9u; ++scenario)
    {
        driver = {};
        driver.test = &test;
        if (scenario == 1u) driver.unsupported = physical;
        if (scenario == 2u) driver.failed = physical;
        if (scenario == 3u) driver.lost = physical;
        if (scenario == 4u) driver.omit_support = true;
        if (scenario == 5u) driver.invalid_support = true;
        if (scenario == 6u) driver.missing = "vkGetPhysicalDeviceSurfaceSupportKHR";
        SDeviceLimits limits;
        if (scenario == 7u) limits.calls = 2u;
        driver.fail_after_support = scenario == 8u;
        CSurfaceQuery query;
        TEST_EXPECT(test, query.begin(instance, physical, surface, (scenario ? 3u : 0u), limits, 0u));
        for (unsigned i = 0u; !query.finished() && (i < 12u); ++i) TEST_EXPECT(test, query.advance());
        constexpr EDeviceOutcome expected[]{ EDeviceOutcome::unresolved, EDeviceOutcome::ineligible,
            EDeviceOutcome::query_failed, EDeviceOutcome::surface_lost, EDeviceOutcome::query_failed,
            EDeviceOutcome::query_failed, EDeviceOutcome::dispatch_failed, EDeviceOutcome::limit, EDeviceOutcome::query_failed };
        constexpr unsigned calls[]{ 0u, 3u, 1u, 1u, 1u, 1u, 0u, 2u, 3u };
        TEST_EXPECT(test, query.finished() && !query.evidence().complete && (query.failure().outcome == expected[scenario]));
        TEST_EXPECT(test, (driver.support_calls == calls[scenario]) && (query.failure().calls == driver.support_calls) &&
            !driver.capability_calls && !driver.format_calls && !driver.mode_calls);
    }
    for (unsigned scenario = 0u; scenario < 5u; ++scenario)
    {
        driver = {};
        driver.test = &test;
        driver.retry_formats = driver.retry_modes = scenario < 2u;
        driver.omit_fill = scenario == 1u;
        if (scenario == 2u) driver.format = VK_FORMAT_UNDEFINED;
        driver.omit_colour_space = scenario == 3u;
        driver.incomplete = scenario == 4u;
        SDeviceLimits limits;
        if (driver.incomplete) limits.calls = 6u;
        CSurfaceQuery query;
        TEST_EXPECT(test, query.begin(instance, physical, surface, 3u, limits, 0u));
        for (unsigned i = 0u; !query.finished() && (i < 20u); ++i) TEST_EXPECT(test, query.advance());
        TEST_EXPECT(test, query.finished() && (query.evidence().complete == !scenario));
        if (driver.incomplete)
        {
            TEST_EXPECT(test, (query.failure().outcome == EDeviceOutcome::limit) && !query.failure().has_native &&
                (query.failure().native == VK_SUCCESS) && (query.failure().calls == limits.calls));
        }
        else if (scenario)
        {
            TEST_EXPECT(test, (query.failure().outcome == EDeviceOutcome::query_failed) && !driver.mode_calls);
        }
        else
        {
            TEST_EXPECT(test, (driver.format_calls == 4u) && (driver.mode_calls == 4u) &&
                (query.evidence().formats[0].format == driver.format) && (query.evidence().modes[0] == VK_PRESENT_MODE_FIFO_KHR));
        }
    }
    driver = {};
    driver.test = &test;
}

static void configuration_cases(tests::TTestContext& test, const SAuditFacts& facts, const SAuditDevice& device,
    const SSurfaceEvidence& source, const platform::windows::SWindowSnapshot& window)
{
    SSurfaceEvidence evidence;
    evidence.complete = true;
    TEST_EXPECT(test, evidence.formats.push_back(source.formats[0]) && evidence.modes.push_back(source.modes[0]));
    SSurfaceConfiguration selected;
    const auto check = [&](const EDeviceOutcome expected)
    {
        TEST_EXPECT(test, choose_surface_configuration(facts, device, evidence, window, selected) == expected);
    };
    VkSurfaceCapabilitiesKHR& caps = evidence.capabilities;
    caps = source.capabilities;
    caps.currentExtent = caps.minImageExtent = caps.maxImageExtent = { 1024u, 768u };
    caps.maxImageCount = caps.minImageCount;
    caps.supportedCompositeAlpha = VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
    caps.currentTransform = VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR;
    caps.supportedTransforms = caps.currentTransform;
    check(EDeviceOutcome::success);
    TEST_EXPECT(test, (selected.extent.width == 1024u) && (selected.extent.height == 768u) &&
        (selected.images == 2u) && (selected.alpha == VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR) &&
        (selected.transform == VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR));
    caps.currentExtent.width = 1025u;
    check(EDeviceOutcome::unresolved);
    caps.currentExtent.width = caps.maxImageExtent.width = 4097u;
    check(EDeviceOutcome::ineligible);
    caps.currentExtent.width = UINT32_MAX;
    check(EDeviceOutcome::unresolved);
    caps = source.capabilities;
    caps.currentTransform = VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR;
    check(EDeviceOutcome::unresolved);
    caps = source.capabilities;
    caps.maxImageCount = 1u;
    check(EDeviceOutcome::unresolved);
    caps = source.capabilities;
    caps.supportedUsageFlags = 0u;
    check(EDeviceOutcome::unresolved);
    caps.supportedUsageFlags = VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    check(EDeviceOutcome::ineligible);
    caps = source.capabilities;
    caps.supportedCompositeAlpha = 0u;
    check(EDeviceOutcome::unresolved);
    caps = source.capabilities;
    evidence.modes[0] = VK_PRESENT_MODE_MAILBOX_KHR;
    check(EDeviceOutcome::ineligible);
    evidence.modes[0] = VK_PRESENT_MODE_FIFO_KHR;
    evidence.formats[0].colorSpace = VK_COLOR_SPACE_DISPLAY_P3_NONLINEAR_EXT;
    TEST_EXPECT(test, evidence.formats.push_back({ VK_FORMAT_R8G8B8A8_SRGB, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR }));
    check(EDeviceOutcome::ineligible);
    evidence.formats[0] = source.formats[0];
    evidence.formats[1].format = VK_FORMAT_UNDEFINED;
    check(EDeviceOutcome::unresolved);
}

static void competing_devices(tests::TTestContext& test, const SAccess& instance, SAuditFacts& facts,
    SSelectionView view, const VkSurfaceKHR surface, const platform::windows::SWindowSnapshot& window)
{
    SDriver& driver = *active;
    const VkPhysicalDevice handles[]{ view.devices[0], reinterpret_cast<VkPhysicalDevice>(std::uintptr_t{ 21u }) };
    view.devices = handles;
    view.count = 2u;
    facts.enabled_khr = facts.devices[0].maintenance = true;
    SAuditDevice other = facts.devices[0];
    other.id = 2u;
    other.identity.deviceUUID[0] = 2u;
    other.properties.deviceType = VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU;
    other.queue_first = other.queue_count;
    other.format_first = other.format_count;
    for (std::uint32_t i = 0u; i < other.queue_count; ++i)
    {
        SAuditQueue queue = facts.queues[i];
        queue.device = other.id;
        TEST_EXPECT(test, facts.queues.push_back(queue));
    }
    for (std::uint32_t i = 0u; i < other.format_count; ++i)
    {
        SAuditFormat format = facts.formats[i];
        format.device = other.id;
        TEST_EXPECT(test, facts.formats.push_back(format));
    }
    TEST_EXPECT(test, facts.devices.push_back(other));
    for (unsigned scenario = 0u; scenario < 13u; ++scenario)
    {
        driver = {};
        driver.test = &test;
        SDeviceRequest request;
        request.instance = view.instance;
        request.purposes = k_purpose_presentation;
        if (scenario == 0u) driver.unsupported = handles[0];
        if (scenario == 1u) driver.failed = handles[1];
        if ((scenario >= 2u) && (scenario <= 5u)) driver.failed = handles[0];
        if (scenario == 3u) driver.capability_failure = true;
        if (scenario == 4u) driver.lost = handles[1];
        if (scenario == 5u)
        {
            request.selection = EDeviceSelection::uuid;
            request.uuid[0] = 2u;
        }
        if (scenario == 6u) driver.lost = handles[0];
        facts.devices[0].queue_count = (scenario == 7u) ? 0u : other.queue_count;
        facts.queues[0].value.queueCount = (scenario == 8u) ? 0u : 1u;
        if (scenario == 9u) driver.format = VK_FORMAT_UNDEFINED;
        if (scenario == 10u) driver.contradictory = handles[0];
        if (scenario == 11u) driver.oversized = handles[0];
        if (scenario == 12u)
        {
            driver.contradictory = handles[0];
            driver.incomplete = true;
        }
        CDeviceSelection selection;
        TEST_EXPECT(test, selection.begin(instance, view, request, surface, window));
        for (unsigned i = 0u; !selection.finished() && (i < 40u); ++i) TEST_EXPECT(test, selection.advance());
        constexpr EDeviceOutcome expected[]{ EDeviceOutcome::success, EDeviceOutcome::success, EDeviceOutcome::query_failed,
            EDeviceOutcome::query_failed, EDeviceOutcome::surface_lost, EDeviceOutcome::success, EDeviceOutcome::surface_lost,
            EDeviceOutcome::unresolved, EDeviceOutcome::unresolved, EDeviceOutcome::query_failed,
            EDeviceOutcome::unresolved, EDeviceOutcome::success, EDeviceOutcome::unresolved };
        const SDeviceFailure& failure = selection.failure();
        TEST_EXPECT(test, selection.finished() && (failure.outcome == expected[scenario]));
        TEST_EXPECT(test, failure.calls == (driver.support_calls + driver.capability_calls + driver.format_calls + driver.mode_calls));
        const SDeviceResult::SCandidate* const records = selection.records();
        if (scenario == 0u)
        {
            TEST_EXPECT(test, (records[0].eligibility == EEligibility::ineligible) && (driver.capability_calls == 1u) &&
                (driver.format_calls == 2u) && (driver.mode_calls == 2u));
        }
        if (expected[scenario] == EDeviceOutcome::success)
        {
            TEST_EXPECT(test, (selection.plan().physical == handles[(scenario == 1u) ? 0u : 1u]) && !failure.has_native &&
                !failure.operation);
        }
        if ((scenario == 10u) || (scenario == 12u))
        {
            TEST_EXPECT(test, (records[0].eligibility == EEligibility::unresolved) && failure.operation &&
                (std::strcmp(failure.operation, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR") == 0) &&
                failure.has_native && (failure.native == VK_SUCCESS) && (driver.format_calls == ((scenario == 10u) ? 2u : 6u)));
        }
        if (scenario == 3u)
        {
            TEST_EXPECT(test, (failure.native == VK_ERROR_OUT_OF_HOST_MEMORY) && failure.operation &&
                (std::strcmp(failure.operation, "vkGetPhysicalDeviceSurfaceSupportKHR") == 0) &&
                (records[1].failure.native == VK_ERROR_INITIALIZATION_FAILED));
        }
        if ((scenario == 4u) || (scenario == 6u))
        {
            TEST_EXPECT(test, (failure.native == VK_ERROR_SURFACE_LOST_KHR) && !driver.capability_calls &&
                (selection.record_count() == ((scenario == 6u) ? 1u : 2u)));
        }
        if ((scenario == 7u) || (scenario == 8u))
        {
            TEST_EXPECT(test, (records[0].eligibility == EEligibility::unresolved) && (driver.support_calls == 3u));
        }
        selection.stop_reads();
    }
}

void cases(tests::TTestContext& test)
{
    reuse_profiles(test);
    SDriver driver;
    driver.test = &test;
    active = &driver;
    SAccess instance;
    instance.instance = reinterpret_cast<VkInstance>(std::uintptr_t{ 10u });
    instance.resolve = &resolve;
    const VkPhysicalDevice physical = reinterpret_cast<VkPhysicalDevice>(std::uintptr_t{ 20u });
    VkSurfaceKHR surface{};
    const std::uint64_t surface_bits = 30u;
    static_assert(sizeof(surface) == sizeof(surface_bits));
    std::memcpy(&surface, &surface_bits, sizeof(surface));
    support_cases(test, instance, physical, surface);
    SAuditFacts facts;
    facts.complete = true;
    SAuditDevice device;
    device.id = 1u;
    device.queue_count = 3u;
    TEST_EXPECT(test, facts.queues.push_back({ 1u, 0u, { VK_QUEUE_GRAPHICS_BIT, 1u } }));
    TEST_EXPECT(test, facts.queues.push_back({ 1u, 1u, { VK_QUEUE_COMPUTE_BIT, 1u } }));
    TEST_EXPECT(test, facts.queues.push_back({ 1u, 2u, { VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT, 1u } }));
    CSurfaceQuery query;
    TEST_EXPECT(test, query.begin(instance, physical, surface, 3u, {}, 0u));
    for (unsigned step = 0u; !query.finished() && (step < 20u); ++step) TEST_EXPECT(test, query.advance());
    TEST_EXPECT(test, (query.finished() && query.evidence().complete && (query.failure().calls == 8u)));
    SDeviceQueues selected;
    TEST_EXPECT(test, (choose_device_queues(facts, device, k_purpose_mask, &query.evidence(), selected) == EDeviceOutcome::success));
    TEST_EXPECT(test, ((selected.graphics == 0u) && (selected.present == 1u) && (selected.compute == 1u) && (selected.count == 2u)));
    facts.queues[1].value.queueFlags |= VK_QUEUE_GRAPHICS_BIT;
    TEST_EXPECT(test, (choose_device_queues(facts, device, k_purpose_mask, &query.evidence(), selected) == EDeviceOutcome::success));
    TEST_EXPECT(test, ((selected.graphics == 1u) && (selected.present == 1u) && (selected.compute == 1u) && (selected.count == 1u)));
    TEST_EXPECT(test, (choose_device_queues(facts, device, k_purpose_compute, nullptr, selected) == EDeviceOutcome::success));
    TEST_EXPECT(test, ((selected.graphics == k_no_queue) && (selected.present == k_no_queue) && (selected.compute == 1u)));
    for (std::uint32_t i = 0u; i < device.queue_count; ++i) facts.queues[i].value.queueCount = 0u;
    TEST_EXPECT(test, (choose_device_queues(facts, device, k_purpose_compute, nullptr, selected) == EDeviceOutcome::ineligible));
    for (std::uint32_t i = 0u; i < device.queue_count; ++i) facts.queues[i].value.queueCount = 1u;
    device.format_count = 1u;
    TEST_EXPECT(test, facts.formats.push_back({ 1u, VK_FORMAT_B8G8R8A8_SRGB, { 0u, VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT, 0u } }));
    VkPhysicalDeviceLimits& limits = device.properties.limits;
    limits.maxImageDimension2D = limits.maxFramebufferWidth = limits.maxFramebufferHeight = 4096u;
    limits.maxViewportDimensions[0] = limits.maxViewportDimensions[1] = 4096u;
    limits.viewportBoundsRange[0] = -8192.0f;
    limits.viewportBoundsRange[1] = 8192.0f;
    platform::windows::SWindowSnapshot window;
    window.extent_valid = 1u;
    window.visibility = platform::windows::EVisibility::shown;
    window.pixel_width = 1280u;
    window.pixel_height = 720u;
    SSurfaceConfiguration configuration;
    TEST_EXPECT(test, (choose_surface_configuration(facts, device, query.evidence(), window, configuration) == EDeviceOutcome::success));
    TEST_EXPECT(test, ((configuration.extent.width == 1280u) && (configuration.images == 3u) && !configuration.drawable_pending));
    configuration_cases(test, facts, device, query.evidence(), window);
    for (const bool zero : { true, false })
    {
        zero_surface_extent(zero);
        CSurfaceQuery refresh;
        TEST_EXPECT(test, refresh.begin(instance, physical, surface, 3u, {}, 0u));
        for (unsigned step = 0u; !refresh.finished() && (step < 20u); ++step)
        {
            TEST_EXPECT(test, refresh.advance());
        }
        TEST_EXPECT(test, (window.drawable() && (choose_surface_configuration(facts, device, refresh.evidence(),
            window, configuration) == EDeviceOutcome::success) && (configuration.drawable_pending == zero) &&
            (configuration.extent.width == (zero ? 0u : window.pixel_width))));
    }
    window.visibility = platform::windows::EVisibility::hidden;
    TEST_EXPECT(test, ((choose_surface_configuration(facts, device, query.evidence(), window, configuration) ==
        EDeviceOutcome::success) && configuration.drawable_pending));
    window.visibility = platform::windows::EVisibility::minimised;
    TEST_EXPECT(test, ((choose_surface_configuration(facts, device, query.evidence(), window, configuration) == EDeviceOutcome::success) && configuration.drawable_pending));
    for (unsigned fault = 0u; fault < 4u; ++fault)
    {
        driver.lost_surface = VK_NULL_HANDLE; // Each standalone fault starts an independent query fixture.
        driver.incomplete = fault == 0u;
        driver.cap = fault == 1u;
        driver.surface_lost = fault == 2u;
        SDeviceLimits bounds;
        if (fault == 3u) bounds.calls = 2u;
        CSurfaceQuery failed;
        TEST_EXPECT(test, failed.begin(instance, physical, surface, 3u, bounds, 0u));
        for (unsigned step = 0u; !failed.finished() && (step < 20u); ++step) TEST_EXPECT(test, failed.advance());
        if (!fault)
        {
            TEST_EXPECT(test, failed.failure().has_native && (failed.failure().native == VK_INCOMPLETE) &&
                (failed.failure().allowed == bounds.attempts) && failed.failure().operation &&
                (std::strcmp(failed.failure().operation, "vkGetPhysicalDeviceSurfaceFormatsKHR") == 0));
        }
        TEST_EXPECT(test, (failed.finished() && !failed.evidence().complete &&
            (failed.failure().outcome == ((fault == 2u) ? EDeviceOutcome::surface_lost : EDeviceOutcome::limit))));
    }
    driver.incomplete = driver.cap = driver.surface_lost = false;
    driver.lost_surface = VK_NULL_HANDLE;
    for (unsigned fault = 0u; fault < 12u; ++fault)
    {
        driver.mode_cap = fault == 0u;
        driver.mode_incomplete = fault == 1u;
        driver.format_grow = fault == 2u;
        driver.mode_grow = fault == 3u;
        driver.invalid_support = fault == 4u;
        driver.capability_failure = fault == 5u;
        driver.empty_formats = fault == 6u;
        driver.empty_modes = fault == 7u;
        static constexpr const char* dispatch[]{ "vkGetPhysicalDeviceSurfaceSupportKHR", "vkGetPhysicalDeviceSurfaceCapabilitiesKHR",
            "vkGetPhysicalDeviceSurfaceFormatsKHR", "vkGetPhysicalDeviceSurfacePresentModesKHR" };
        driver.missing = (fault >= 8u) ? dispatch[fault - 8u] : nullptr;
        CSurfaceQuery failed;
        TEST_EXPECT(test, failed.begin(instance, physical, surface, 3u, {}, 0u));
        for (unsigned step = 0u; !failed.finished() && (step < 24u); ++step) TEST_EXPECT(test, failed.advance());
        const EDeviceOutcome expected = (fault < 2u) ? EDeviceOutcome::limit :
            ((fault < 8u) ? EDeviceOutcome::query_failed : EDeviceOutcome::dispatch_failed);
        TEST_EXPECT(test, (failed.finished() && (failed.failure().outcome == expected)));
        if ((fault == 6u) || (fault == 7u))
        {
            TEST_EXPECT(test, (choose_surface_configuration(facts, device, failed.evidence(), window, configuration) == EDeviceOutcome::unresolved));
        }
    }
    driver = {};
    driver.test = &test;
    for (unsigned index = 0u; index < 4u; ++index)
    {
        tests::TAllocationFailureFixture failure;
        failure.fail_on = index;
        memory::CMemoryAllocator allocator{ &failure, &tests::allocate_with_failure, &tests::deallocate_test_memory };
        memory::CMemoryContext context{ allocator };
        {
            tests::TMemoryContextScope scope{ &context };
            CSurfaceQuery allocation;
            TEST_EXPECT(test, allocation.begin(instance, physical, surface, 3u, {}, 0u));
            for (unsigned step = 0u; !allocation.finished() && (step < 24u); ++step) TEST_EXPECT(test, allocation.advance());
            TEST_EXPECT(test, (allocation.finished() && (failure.failed == (index < 3u)) &&
                (allocation.failure().outcome == (failure.failed ? EDeviceOutcome::allocation_failed : EDeviceOutcome::success))));
        }
        TEST_EXPECT(test, context.is_attribution_empty());
    }
    device.baseline = device.identity_queried = true;
    device.effective_api = VK_API_VERSION_1_1;
    device.properties.deviceType = VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
    device.identity.deviceUUID[0] = 1u;
    device.memory.memoryTypeCount = 1u;
    device.memory.memoryTypes[0].propertyFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    limits.maxComputeWorkGroupSize[0] = limits.maxComputeWorkGroupInvocations = 64u;
    limits.maxComputeWorkGroupSize[1] = limits.maxComputeWorkGroupSize[2] = 1u;
    limits.maxComputeWorkGroupCount[0] = 4u;
    limits.maxComputeWorkGroupCount[1] = limits.maxComputeWorkGroupCount[2] = 1u;
    limits.maxStorageBufferRange = 1024u;
    limits.maxPerStageDescriptorStorageBuffers = limits.maxDescriptorSetStorageBuffers = 1u;
    TEST_EXPECT(test, facts.devices.push_back(device));
    SSelectionView view;
    view.owner = 8u;
    view.capture = view.instance = 1u;
    view.facts = &facts;
    view.devices = &physical;
    view.count = 1u;
    SDeviceRequest request;
    request.instance = 1u;
    request.purposes = k_purpose_compute;
    {
        tests::TAllocationFailureFixture failure;
        failure.reject_all = true;
        memory::CMemoryAllocator allocator{ &failure, &tests::allocate_with_failure, &tests::deallocate_test_memory };
        memory::CMemoryContext context{ allocator };
        {
            tests::TMemoryContextScope scope{ &context };
            CDeviceSelection allocation;
            TEST_EXPECT(test, allocation.begin(instance, view, request, VK_NULL_HANDLE, {}));
            TEST_EXPECT(test, (failure.failed && allocation.finished() &&
                (allocation.failure().outcome == EDeviceOutcome::allocation_failed)));
        }
        TEST_EXPECT(test, context.is_attribution_empty());
    }
    for (const EDeviceMessage kind : { EDeviceMessage::cancel, EDeviceMessage::access, EDeviceMessage::grant,
        EDeviceMessage::closing, EDeviceMessage::returned })
    {
        SDeviceMessage message;
        message.kind = kind;
        TEST_EXPECT(test, message.valid_layout());
        message.control = EControl::transition;
        TEST_EXPECT(test, !message.valid_layout());
        message.control = EControl::ensure;
        message.reserved = 1u;
        TEST_EXPECT(test, !message.valid_layout());
    }
    CDeviceSelection selection;
    TEST_EXPECT(test, selection.begin(instance, view, request, VK_NULL_HANDLE, {}));
    for (unsigned step = 0u; !selection.finished() && (step < 8u); ++step) TEST_EXPECT(test, selection.advance());
    TEST_EXPECT(test, (selection.finished() && (selection.failure().outcome == EDeviceOutcome::success) &&
        (selection.plan().physical == physical) && (selection.plan().enabled.queues.compute == 1u)));
    selection.stop_reads();
    SDeviceResult valid_result;
    valid_result.instance = valid_result.generation = 1u;
    valid_result.selected.owner = 8u;
    valid_result.selected.capture = valid_result.selected.local = 1u;
    valid_result.enabled = selection.plan().enabled;
    valid_result.candidate_count = 1u;
    valid_result.candidates[0] = selection.records()[0];
    TEST_EXPECT(test, device_result_valid(valid_result));
    {
        SDeviceResult failed = valid_result;
        failed.generation = 0u;
        failed.enabled = {};
        failed.failure.outcome = EDeviceOutcome::creation_failed;
        TEST_EXPECT(test, device_result_valid(failed));
        failed.failure.outcome = EDeviceOutcome::surface_lost;
        TEST_EXPECT(test, !device_result_valid(failed));
        failed.failure.has_native = 1u;
        TEST_EXPECT(test, !device_result_valid(failed));
        failed.failure.native = VK_ERROR_SURFACE_LOST_KHR;
        TEST_EXPECT(test, device_result_valid(failed));
        failed.selected.capture = 0u;
        TEST_EXPECT(test, !device_result_valid(failed));
    }
    for (unsigned mutation = 0u; mutation < 18u; ++mutation)
    {
        SDeviceResult changed = valid_result;
        switch (mutation)
        {
            case 0u:
            {
                changed.size = 8u;
                break;
            }
            case 1u:
            {
                changed.version = 2u;
                break;
            }
            case 2u:
            {
                changed.failure_padding = 1u;
                break;
            }
            case 3u:
            {
                changed.profile_padding = 1u;
                break;
            }
            case 4u:
            {
                changed.selected.reserved = 1u;
                break;
            }
            case 5u:
            {
                changed.selected.luid_valid = 2u;
                break;
            }
            case 6u:
            {
                changed.selected.node_mask = 1u;
                break;
            }
            case 7u:
            {
                changed.candidate_count = 65u;
                break;
            }
            case 8u:
            {
                changed.candidates[0].eligibility = static_cast<EEligibility>(3u);
                break;
            }
            case 9u:
            {
                changed.candidates[0].reason = static_cast<EEligibilityReason>(11u);
                break;
            }
            case 10u:
            {
                changed.candidates[0].reserved[1] = 1u;
                break;
            }
            case 11u:
            {
                changed.candidates[0].failure.has_native = 2u;
                break;
            }
            case 12u:
            {
                changed.candidates[1].local = 2u;
                break;
            }
            case 13u:
            {
                changed.enabled.queues.families[2] = 0u;
                break;
            }
            case 14u:
            {
                changed.enabled.maintenance = EMaintenance::khr;
                break;
            }
            case 15u:
            {
                changed.failure.calls = 8193u;
                break;
            }
            case 16u:
            {
                changed.surface = 1u;
                break;
            }
            case 17u:
            {
                changed.configuration.drawable_pending = 2u;
                break;
            }
        }
        TEST_EXPECT(test, !device_result_valid(changed));
    }
    request.selection = EDeviceSelection::current;
    request.owner = 8u;
    request.capture = 1u;
    request.local = 2u;
    TEST_EXPECT(test, selection.begin(instance, view, request, VK_NULL_HANDLE, {}));
    TEST_EXPECT(test, (selection.finished() && (selection.failure().outcome == EDeviceOutcome::stale)));
    request.local = 1u;
    request.limits.queues = 2u;
    TEST_EXPECT(test, selection.begin(instance, view, request, VK_NULL_HANDLE, {}));
    TEST_EXPECT(test, selection.advance());
    TEST_EXPECT(test, (selection.finished() && (selection.failure().outcome == EDeviceOutcome::limit) &&
        (selection.failure().requested == 3u) && (selection.failure().allowed == 2u)));
    selection.stop_reads();
    for (unsigned mode = 0u; mode < 11u; ++mode)
    {
        driver.presentation = mode < 2u;
        driver.khr = mode == 0u;
        driver.create_failed = mode == 3u;
        driver.missing_destroy = mode == 4u;
        driver.missing_queue = mode == 5u;
        driver.null_device = mode == 6u;
        driver.null_queue = mode == 7u;
        static constexpr const char* missing[]{ "vkCreateDevice", "vkGetDeviceProcAddr", "vkDestroyDevice" };
        driver.missing = (mode >= 8u) ? missing[mode - 8u] : nullptr;
        driver.creates = driver.destroys = driver.queues = 0u;
        SDevicePlan plan;
        plan.physical = physical;
        plan.instance = 1u;
        plan.enabled.purposes = driver.presentation ? device_purposes(k_purpose_presentation) : k_purpose_compute;
        plan.enabled.api = VK_API_VERSION_1_1;
        plan.enabled.maintenance = driver.presentation ? (driver.khr ? EMaintenance::khr : EMaintenance::ext) : EMaintenance::none;
        plan.enabled.swapchain_maintenance = driver.presentation;
        TEST_EXPECT(test, (choose_device_queues(facts, device, plan.enabled.purposes, &query.evidence(), plan.enabled.queues) == EDeviceOutcome::success));
        CDevice logical;
        const EDeviceOutcome outcome = logical.create(instance, plan, 1u);
        const EDeviceOutcome expected = (mode < 3u) ? EDeviceOutcome::success :
            (((mode == 3u) || (mode == 6u)) ? EDeviceOutcome::creation_failed : EDeviceOutcome::dispatch_failed);
        TEST_EXPECT(test, ((outcome == expected) && (driver.creates == ((mode >= 8u) ? 0u : 1u))));
        TEST_EXPECT(test, logical.retire());
        TEST_EXPECT(test, (driver.destroys == (((mode == 3u) || (mode == 6u) || (mode >= 8u)) ? 0u : 1u)));
    }
    driver = {};
    driver.test = &test;
    TEST_EXPECT(test, facts.formats.push_back_zeroed(3u) != nullptr);
    device.format_count = 4u;
    limits.maxColorAttachments = limits.maxFragmentOutputAttachments = limits.maxViewports = 1u;
    limits.maxVertexOutputComponents = limits.maxFragmentInputComponents = 4u;
    limits.framebufferColorSampleCounts = VK_SAMPLE_COUNT_1_BIT;
    device.swapchain = device.maintenance = device.khr_maintenance = device.ext_maintenance = true;
    facts.devices[0] = device;
    request = {};
    request.instance = 1u;
    request.purposes = device_purposes(k_purpose_presentation);
    request.selection = EDeviceSelection::current;
    request.owner = view.owner;
    request.capture = view.capture;
    request.local = 1u;
    for (unsigned branch = 0u; branch < 6u; ++branch)
    {
        facts.devices[0].khr_dependencies = branch != 1u;
        facts.devices[0].ext_dependencies = branch != 3u;
        facts.enabled_khr = branch == 0u;
        facts.enabled_ext = branch != 4u;
        facts.devices[0].maintenance = branch != 5u;
        CDeviceSelection maintenance;
        TEST_EXPECT(test, maintenance.begin(instance, view, request, surface, window));
        for (unsigned step = 0u; !maintenance.finished() && (step < 20u); ++step)
        {
            TEST_EXPECT(test, maintenance.advance());
        }
        const bool eligible = branch < 3u;
        TEST_EXPECT(test, (maintenance.finished() && (maintenance.failure().outcome ==
            (eligible ? EDeviceOutcome::success : EDeviceOutcome::ineligible))));
        if (eligible)
        {
            TEST_EXPECT(test, ((maintenance.plan().enabled.maintenance == ((branch == 0u) ? EMaintenance::khr : EMaintenance::ext)) &&
                maintenance.plan().enabled.swapchain_maintenance));
        }
        maintenance.stop_reads();
    }
    competing_devices(test, instance, facts, view, surface, window);
    active = nullptr;
}

}   //  namespace device_tests
