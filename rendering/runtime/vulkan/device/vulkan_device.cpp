
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_device.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    08 Dec 26
//
//  Selects minimal queues and surface configuration, then creates one logical device.

#include "runtime/vulkan/device/vulkan_device.hpp"
#include "debug/macros.hpp"
#include <algorithm>

namespace rendering::vulkan
{

bool SDeviceLimits::valid() const noexcept
{
    return attempts && (attempts <= 3u) && devices && (devices <= 64u) && queues && (queues <= 256u) &&
        formats && (formats <= 256u) && modes && (modes <= 64u) && calls && (calls <= 8192u);
}

std::uint32_t device_purposes(const std::uint32_t requested) noexcept
{
    return (requested & k_purpose_presentation) ? (requested | k_purpose_graphics) : requested;
}

bool SDeviceRequest::valid() const noexcept
{
    if ((size != sizeof(SDeviceRequest)) || (version != 1u) || reserved || !instance || !purposes ||
        (purposes & ~k_purpose_mask) || (selection > EDeviceSelection::current) || !limits.valid())
    {
        return false;
    }
    const bool has_uuid = nonzero_identity(uuid, sizeof(uuid));
    if (selection == EDeviceSelection::current)
    {
        return owner && capture && local && !has_uuid;
    }
    return !owner && !capture && !local && ((selection == EDeviceSelection::uuid) ? has_uuid : !has_uuid);
}

SEligibility device_eligibility(const SAuditFacts& facts, const SAuditDevice& device, const std::uint32_t purposes) noexcept
{
    if (!purposes || (purposes & ~k_purpose_mask))
    {
        return { EEligibility::ineligible, EEligibilityReason::invalid_ranges };
    }
    if (purposes & k_purpose_presentation)
    {
        if (!device.queue_count || (device.queue_first > facts.queues.size()) ||
            (device.queue_count > (facts.queues.size() - device.queue_first)))
        {
            return { EEligibility::unresolved, EEligibilityReason::missing_queries };
        }
        for (std::uint32_t i = 0u; i < device.queue_count; ++i)
        {
            const SAuditQueue& family = facts.queues[device.queue_first + i];
            if ((family.device != device.id) || (family.index != i) || !family.value.queueCount)
            {
                return { EEligibility::unresolved, EEligibilityReason::invalid_ranges };
            }
        }
    }
    if (purposes & k_purpose_compute)
    {
        SComputeRequirements required;
        required.local[0] = 64u;
        required.groups[0] = 4u;
        required.storage_bytes = 1024u;
        const SEligibility compute = compute_eligibility(facts, device, required);
        if (compute.status != EEligibility::eligible)
        {
            return compute;
        }
    }
    if (device_purposes(purposes) & k_purpose_graphics)
    {
        return (purposes & k_purpose_presentation) ? graphics_eligibility(facts, device) : graphics_preparation_eligibility(facts, device);
    }
    return { EEligibility::eligible, EEligibilityReason::none };
}

EDeviceOutcome choose_device_queues(const SAuditFacts& facts, const SAuditDevice& device,
    const std::uint32_t purposes, const SSurfaceEvidence* const surface, SDeviceQueues& queues) noexcept
{
    queues = {};
    const std::uint32_t required = device_purposes(purposes);
    const bool presentation = (required & k_purpose_presentation) != 0u;
    if (!required || (required & ~k_purpose_mask) || (device.queue_first > facts.queues.size()) ||
        (device.queue_count > (facts.queues.size() - device.queue_first)))
    {
        return EDeviceOutcome::invalid_request;
    }
    if (presentation && (!device.queue_count || !surface || !surface->complete || (surface->support.size() != device.queue_count)))
    {
        return EDeviceOutcome::unresolved;
    }
    std::uint32_t shared = k_no_queue, compute = k_no_queue;
    for (std::uint32_t i = 0u; i < device.queue_count; ++i)
    {
        const SAuditQueue& queue = facts.queues[device.queue_first + i];
        if ((queue.device != device.id) || (queue.index != i))
        {
            return EDeviceOutcome::unresolved;
        }
        if (presentation && (!queue.value.queueCount || (surface->support[i] > VK_TRUE)))
        {
            return EDeviceOutcome::unresolved;
        }
        if (!queue.value.queueCount) continue;
        const bool graphics = (queue.value.queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0u;
        const bool present = presentation && (surface->support[i] == VK_TRUE);
        if (graphics && (queues.graphics == k_no_queue)) queues.graphics = i;
        if (present && (queues.present == k_no_queue)) queues.present = i;
        if (graphics && present && (shared == k_no_queue)) shared = i;
        if ((queue.value.queueFlags & VK_QUEUE_COMPUTE_BIT) && (compute == k_no_queue)) compute = i;
    }
    if (presentation && (shared != k_no_queue)) queues.graphics = queues.present = shared;
    if (!(required & k_purpose_graphics)) queues.graphics = k_no_queue;
    if (required & k_purpose_compute)
    {
        const auto can_compute = [&](const std::uint32_t family) noexcept
        {
            return (family != k_no_queue) && ((facts.queues[device.queue_first + family].value.queueFlags & VK_QUEUE_COMPUTE_BIT) != 0u);
        };
        queues.compute = can_compute(queues.graphics) ? queues.graphics : (can_compute(queues.present) ? queues.present : compute);
    }
    if (((required & k_purpose_graphics) && (queues.graphics == k_no_queue)) ||
        (presentation && (queues.present == k_no_queue)) || ((required & k_purpose_compute) && (queues.compute == k_no_queue)))
    {
        return EDeviceOutcome::ineligible;
    }
    for (const std::uint32_t family : { queues.graphics, queues.present, queues.compute })
    {
        if (family == k_no_queue) continue;
        bool present{};
        for (std::uint32_t i = 0u; i < queues.count; ++i) present |= queues.families[i] == family;
        if (!present) queues.families[queues.count++] = family;
    }
    return queues.count ? EDeviceOutcome::success : EDeviceOutcome::ineligible;
}

static bool valid_capabilities(const VkSurfaceCapabilitiesKHR& capabilities) noexcept
{
    const VkExtent2D current = capabilities.currentExtent;
    const VkExtent2D minimum = capabilities.minImageExtent;
    const VkExtent2D maximum = capabilities.maxImageExtent;
    const VkSurfaceTransformFlagsKHR transform = capabilities.currentTransform;
    constexpr VkCompositeAlphaFlagsKHR alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR | VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR |
        VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR | VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
    if (!capabilities.minImageCount || (capabilities.maxImageCount && (capabilities.maxImageCount < capabilities.minImageCount)) ||
        (minimum.width > maximum.width) || (minimum.height > maximum.height) ||
        ((current.width == UINT32_MAX) != (current.height == UINT32_MAX)) ||
        !capabilities.maxImageArrayLayers || !transform || (transform & (transform - 1u)) ||
        (transform > VK_SURFACE_TRANSFORM_INHERIT_BIT_KHR) || !(capabilities.supportedTransforms & transform) ||
        !(capabilities.supportedCompositeAlpha & alpha) || !capabilities.supportedUsageFlags)
    {
        return false;
    }
    // A zero extent suspends drawing. A fixed drawable extent must agree with
    // the surface's own bounds before checking the selected GPU's limits.
    return !current.width || !current.height || (current.width == UINT32_MAX) ||
        ((current.width >= minimum.width) && (current.width <= maximum.width) &&
            (current.height >= minimum.height) && (current.height <= maximum.height));
}

static bool valid_surface_format(const VkSurfaceFormatKHR& pair) noexcept
{
    return (pair.format != VK_FORMAT_UNDEFINED) && (pair.format != VK_FORMAT_MAX_ENUM) &&
        (pair.colorSpace != VK_COLOR_SPACE_MAX_ENUM_KHR);
}

EDeviceOutcome choose_surface_configuration(const SAuditFacts& facts, const SAuditDevice& device,
    const SSurfaceEvidence& evidence, const platform::windows::SWindowSnapshot& window, SSurfaceConfiguration& configuration) noexcept
{
    if (!evidence.complete || !evidence.formats.size() || !evidence.modes.size())
    {
        return EDeviceOutcome::unresolved;
    }
    for (std::size_t i = 0u; i < evidence.formats.size(); ++i)
    {
        if (!valid_surface_format(evidence.formats[i]))
        {
            return EDeviceOutcome::unresolved;
        }
    }
    const VkSurfaceCapabilitiesKHR& capabilities = evidence.capabilities;
    if (!valid_capabilities(capabilities) || (device.format_first > facts.formats.size()) ||
        (device.format_count > (facts.formats.size() - device.format_first)))
    {
        return EDeviceOutcome::unresolved;
    }
    if (!(capabilities.supportedUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT))
    {
        return EDeviceOutcome::ineligible;
    }
    SSurfaceConfiguration selected;
    bool format_found{};
    for (const VkFormat format : { VK_FORMAT_B8G8R8A8_SRGB, VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM })
    {
        bool attachment{};
        for (std::uint32_t i = 0u; i < device.format_count; ++i)
        {
            const SAuditFormat& fact = facts.formats[device.format_first + i];
            attachment |= (fact.device == device.id) && (fact.format == format) &&
                ((fact.value.optimalTilingFeatures & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT) != 0u);
        }
        if (!attachment) continue;
        for (std::size_t i = 0u; i < evidence.formats.size(); ++i)
        {
            const VkSurfaceFormatKHR& pair = evidence.formats[i];
            if ((pair.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) && (pair.format == format))
            {
                selected.format = { format, pair.colorSpace };
                format_found = true;
                break;
            }
        }
        if (format_found) break;
    }
    bool fifo{};
    for (std::size_t i = 0u; i < evidence.modes.size(); ++i) fifo |= evidence.modes[i] == VK_PRESENT_MODE_FIFO_KHR;
    if (!format_found || !fifo)
    {
        return EDeviceOutcome::ineligible;
    }
    if (capabilities.minImageCount == UINT32_MAX)
    {
        return EDeviceOutcome::ineligible;
    }
    selected.images = capabilities.minImageCount + 1u;
    if (capabilities.maxImageCount) selected.images = std::min(selected.images, capabilities.maxImageCount);
    if (capabilities.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR)
    {
        selected.transform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    }
    else
    {
        selected.transform = capabilities.currentTransform;
    }
    for (const VkCompositeAlphaFlagBitsKHR alpha : { VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
        VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR })
    {
        if (capabilities.supportedCompositeAlpha & alpha)
        {
            selected.alpha = alpha;
            break;
        }
    }
    if (!selected.alpha) return EDeviceOutcome::ineligible;
    selected.extent = capabilities.currentExtent;
    if (selected.extent.width == UINT32_MAX)
    {
        selected.extent.width = std::clamp(window.pixel_width, capabilities.minImageExtent.width, capabilities.maxImageExtent.width);
        selected.extent.height = std::clamp(window.pixel_height, capabilities.minImageExtent.height, capabilities.maxImageExtent.height);
    }
    selected.drawable_pending = !window.drawable() || !selected.extent.width || !selected.extent.height;
    if (selected.extent.width && selected.extent.height)
    {
        const VkPhysicalDeviceLimits& limits = device.properties.limits;
        if ((selected.extent.width < capabilities.minImageExtent.width) || (selected.extent.width > capabilities.maxImageExtent.width) ||
            (selected.extent.height < capabilities.minImageExtent.height) || (selected.extent.height > capabilities.maxImageExtent.height) ||
            (selected.extent.width > limits.maxImageDimension2D) || (selected.extent.height > limits.maxImageDimension2D) ||
            (selected.extent.width > limits.maxFramebufferWidth) || (selected.extent.height > limits.maxFramebufferHeight) ||
            (selected.extent.width > limits.maxViewportDimensions[0]) || (selected.extent.height > limits.maxViewportDimensions[1]) ||
            (static_cast<float>(selected.extent.width) > limits.viewportBoundsRange[1]) ||
            (static_cast<float>(selected.extent.height) > limits.viewportBoundsRange[1]) || (limits.viewportBoundsRange[0] > 0.0f))
        {
            return EDeviceOutcome::ineligible;
        }
    }
    configuration = selected;
    return EDeviceOutcome::success;
}

bool enabled_device_satisfies(const SEnabledDeviceProfile& actual, const SEnabledDeviceProfile& required) noexcept
{
    if (!enabled_device_valid(actual) || !enabled_device_valid(required) || (actual.api < required.api))
    {
        return false;
    }
    if ((required.purposes & k_purpose_presentation) &&
        ((actual.maintenance != required.maintenance) || !actual.swapchain_maintenance))
    {
        return false;
    }
    // Fresh selection proved each requested role on its deterministic family.
    // Creation provides one queue at index zero per family, independently of
    // the role that originally caused that queue to be created.
    for (std::uint32_t required_index = 0u; required_index < required.queues.count; ++required_index)
    {
        bool created{};
        for (std::uint32_t actual_index = 0u; actual_index < actual.queues.count; ++actual_index)
        {
            created |= required.queues.families[required_index] == actual.queues.families[actual_index];
        }
        if (!created) return false;
    }
    return true;
}

bool CSurfaceQuery::fail(const EDeviceOutcome outcome, const char* const operation) noexcept
{
    m_failure.outcome = outcome;
    m_failure.operation = operation;
    m_phase = EPhase::done;
    return true;
}

bool CSurfaceQuery::limit(const char* const operation, const std::uint64_t requested, const std::uint64_t allowed) noexcept
{
    m_failure.requested = requested;
    m_failure.allowed = allowed;
    return fail(EDeviceOutcome::limit, operation);
}

bool CSurfaceQuery::begin(const SAccess& access, const VkPhysicalDevice physical, const VkSurfaceKHR surface,
    const std::uint32_t queues, const SDeviceLimits limits, const std::uint32_t preceding_calls,
    const SSurfaceBinding binding) noexcept
{
    if ((m_phase != EPhase::empty) || !physical || !surface || !access.instance || !access.resolve || !limits.valid())
    {
        return false;
    }
    m_limits = limits;
    m_evidence.binding = binding;
    m_failure.calls = preceding_calls;
    if (!queues)
    {
        return fail(EDeviceOutcome::unresolved, "missing surface queue families");
    }
    if (queues > limits.queues)
    {
        return limit("queue families", queues, limits.queues);
    }
    if (preceding_calls >= limits.calls)
    {
        return limit("native calls", (static_cast<std::uint64_t>(preceding_calls) + 1u), limits.calls);
    }
    m_physical = physical;
    m_surface = surface;
    m_support = reinterpret_cast<PFN_vkGetPhysicalDeviceSurfaceSupportKHR>(access.resolve(access.instance, "vkGetPhysicalDeviceSurfaceSupportKHR"));
    m_capabilities = reinterpret_cast<PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR>(access.resolve(access.instance, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR"));
    m_formats = reinterpret_cast<PFN_vkGetPhysicalDeviceSurfaceFormatsKHR>(access.resolve(access.instance, "vkGetPhysicalDeviceSurfaceFormatsKHR"));
    m_modes = reinterpret_cast<PFN_vkGetPhysicalDeviceSurfacePresentModesKHR>(access.resolve(access.instance, "vkGetPhysicalDeviceSurfacePresentModesKHR"));
    if (!m_support)
    {
        return fail(EDeviceOutcome::dispatch_failed, "vkGetPhysicalDeviceSurfaceSupportKHR");
    }
    if (!m_evidence.support.resize(queues))
    {
        return fail(EDeviceOutcome::allocation_failed, "surface support storage");
    }
    m_phase = EPhase::support;
    return true;
}

bool CSurfaceQuery::advance() noexcept
{
    if ((m_phase == EPhase::empty) || (m_phase == EPhase::done))
    {
        return false;
    }
    m_failure.has_native = 0u;
    m_failure.native = VK_SUCCESS;
    if (m_failure.calls == m_limits.calls)
    {
        return limit("native calls", (static_cast<std::uint64_t>(m_failure.calls) + 1u), m_limits.calls);
    }
    const bool count = (m_phase == EPhase::formats_count) || (m_phase == EPhase::modes_count);
    const bool formats = (m_phase == EPhase::formats_count) || (m_phase == EPhase::formats_fill);
    const bool enumeration = count || formats || (m_phase == EPhase::modes_fill);
    if (count)
    {
        ++m_attempt;
        m_count = 0u;
    }
    const std::uint32_t capacity = m_count;
    ++m_failure.calls;
    m_failure.has_native = 1u;
    VkResult result = VK_SUCCESS;
    const char* operation{};
    switch (m_phase)
    {
        case EPhase::support:
        {
            operation = "vkGetPhysicalDeviceSurfaceSupportKHR";
            VkBool32 supported{ UINT32_MAX };
            result = m_support(m_physical, m_queue, m_surface, &supported);
            m_failure.native = result;
            if (result != VK_SUCCESS) break;
            if (supported > VK_TRUE)
            {
                return fail(EDeviceOutcome::query_failed, operation);
            }
            m_evidence.support[m_queue++] = supported;
            m_supported |= supported == VK_TRUE;
            if (m_queue == m_evidence.support.size())
            {
                if (!m_supported)
                {
                    return fail(EDeviceOutcome::ineligible, operation);
                }
                if (!m_capabilities || !m_formats || !m_modes)
                {
                    m_failure.has_native = 0u;
                    const char* const missing = !m_capabilities ? "vkGetPhysicalDeviceSurfaceCapabilitiesKHR" :
                        (!m_formats ? "vkGetPhysicalDeviceSurfaceFormatsKHR" : "vkGetPhysicalDeviceSurfacePresentModesKHR");
                    return fail(EDeviceOutcome::dispatch_failed, missing);
                }
                m_phase = EPhase::capabilities;
            }
            break;
        }
        case EPhase::capabilities:
        {
            operation = "vkGetPhysicalDeviceSurfaceCapabilitiesKHR";
            result = m_capabilities(m_physical, m_surface, &m_evidence.capabilities);
            if ((result == VK_SUCCESS) && !valid_capabilities(m_evidence.capabilities))
            {
                return fail(EDeviceOutcome::unresolved, operation);
            }
            m_phase = EPhase::formats_count;
            break;
        }
        case EPhase::formats_count:
        case EPhase::formats_fill:
        {
            operation = "vkGetPhysicalDeviceSurfaceFormatsKHR";
            result = m_formats(m_physical, m_surface, &m_count, count ? nullptr : m_evidence.formats.data());
            break;
        }
        case EPhase::modes_count:
        case EPhase::modes_fill:
        {
            operation = "vkGetPhysicalDeviceSurfacePresentModesKHR";
            result = m_modes(m_physical, m_surface, &m_count, count ? nullptr : m_evidence.modes.data());
            break;
        }
        case EPhase::empty:
        case EPhase::done:
        {
            return false;
        }
    }
    m_failure.native = result;
    if ((result != VK_SUCCESS) && ((result != VK_INCOMPLETE) || !enumeration))
    {
        return fail((result == VK_ERROR_SURFACE_LOST_KHR) ? EDeviceOutcome::surface_lost : EDeviceOutcome::query_failed, operation);
    }
    if (!enumeration) return true;
    const std::uint32_t cap = formats ? m_limits.formats : m_limits.modes;
    if (m_count > cap)
    {
        return limit(formats ? "surface formats" : "present modes", m_count, cap);
    }
    if (!count && (m_count > capacity))
    {
        return fail(EDeviceOutcome::query_failed, operation);
    }
    if (result == VK_INCOMPLETE)
    {
        if (m_attempt == m_limits.attempts)
        {
            return limit(operation, (static_cast<std::uint64_t>(m_attempt) + 1u), m_limits.attempts);
        }
        m_phase = formats ? EPhase::formats_count : EPhase::modes_count;
        return true;
    }
    if (!m_count)
    {
        return fail(EDeviceOutcome::query_failed, operation);
    }
    if (count)
    {
        const bool allocated = formats ? m_evidence.formats.resize(m_count) : m_evidence.modes.resize(m_count);
        if (!allocated)
        {
            return fail(EDeviceOutcome::allocation_failed, "surface enumeration storage");
        }
        // A retry must not inherit entries left by an incomplete fill.
        for (std::uint32_t i = 0u; i < m_count; ++i)
        {
            if (formats) m_evidence.formats[i] = { VK_FORMAT_UNDEFINED, VK_COLOR_SPACE_MAX_ENUM_KHR };
            else m_evidence.modes[i] = VK_PRESENT_MODE_MAX_ENUM_KHR;
        }
        m_phase = formats ? EPhase::formats_fill : EPhase::modes_fill;
        return true;
    }
    for (std::uint32_t i = 0u; i < m_count; ++i)
    {
        if (formats ? !valid_surface_format(m_evidence.formats[i]) :
            (m_evidence.modes[i] == VK_PRESENT_MODE_MAX_ENUM_KHR))
        {
            return fail(EDeviceOutcome::query_failed, operation);
        }
    }
    if (formats) (void)m_evidence.formats.resize(m_count);
    else (void)m_evidence.modes.resize(m_count);
    m_attempt = m_count = 0u;
    m_phase = formats ? EPhase::modes_count : EPhase::done;
    m_evidence.complete = m_phase == EPhase::done;
    return true;
}

CDevice::~CDevice() noexcept
{
    MV_ASSERT(!m_access.device);
}

bool enabled_device_valid(const SEnabledDeviceProfile& profile) noexcept
{
    if (!profile.purposes || (profile.purposes & ~k_purpose_mask) || (device_purposes(profile.purposes) != profile.purposes) ||
        (profile.api < VK_API_VERSION_1_1) || (profile.maintenance > EMaintenance::ext) || !profile.queues.count ||
        (profile.queues.count > 3u))
    {
        return false;
    }
    const bool presentation = (profile.purposes & k_purpose_presentation) != 0u;
    if (presentation ? ((profile.maintenance == EMaintenance::none) || (profile.swapchain_maintenance != 1u)) :
        ((profile.maintenance != EMaintenance::none) || profile.swapchain_maintenance))
    {
        return false;
    }
    const std::uint32_t roles[]{ profile.queues.compute, profile.queues.graphics, profile.queues.present };
    bool used[3]{};
    for (std::uint32_t role = 0u; role < 3u; ++role)
    {
        if (!(profile.purposes & (1u << role)))
        {
            if (roles[role] != k_no_queue) return false;
            continue;
        }
        bool found{};
        for (std::uint32_t family = 0u; family < profile.queues.count; ++family)
        {
            if (roles[role] == profile.queues.families[family]) used[family] = found = true;
        }
        if (!found) return false;
    }
    for (std::uint32_t i = 0u; i < 3u; ++i)
    {
        if (i >= profile.queues.count)
        {
            if (profile.queues.families[i] != k_no_queue)
            {
                return false;
            }
            continue;
        }
        if (!used[i] || (profile.queues.families[i] >= 256u))
        {
            return false;
        }
        for (std::uint32_t j = 0u; j < i; ++j)
        {
            if (profile.queues.families[i] == profile.queues.families[j])
            {
                return false;
            }
        }
    }
    return true;
}

static bool device_failure_valid(const SDeviceFailure& failure) noexcept
{
    return (failure.outcome <= EDeviceOutcome::exhausted) && (failure.has_native <= 1u) &&
        (failure.has_native || (failure.native == VK_SUCCESS)) && (failure.calls <= 8192u) &&
        ((failure.outcome != EDeviceOutcome::surface_lost) || (failure.native == VK_ERROR_SURFACE_LOST_KHR))
#if UINTPTR_MAX == UINT32_MAX
        && !failure.pointer_padding
#endif
        ;
}

bool device_result_valid(const SDeviceResult& result) noexcept
{
    if ((result.size != sizeof(SDeviceResult)) || (result.version != 1u))
    {
        return false;
    }
    if ((result.operation > EControl::status) || result.reserved[0] || result.reserved[1] || result.reserved[2] ||
        (result.old_retired > 1u) || (result.cleanup_complete != 1u) || result.failure_padding || result.profile_padding ||
        !device_failure_valid(result.failure) || (result.drawable_pending > 1u) || (result.configuration.drawable_pending > 1u) ||
        (result.window_status > static_cast<std::uint32_t>(services::EServiceStatus::revision_conflict)) ||
        (result.candidate_count > 64u) || result.selected.reserved || (result.selected.luid_valid > 1u))
    {
        return false;
    }
    const SEnabledDeviceProfile empty;
    if (result.generation ? (!result.instance || !result.selected.owner || !enabled_device_valid(result.enabled)) :
        (std::memcmp(&result.enabled, &empty, sizeof(empty)) != 0))
    {
        return false;
    }
    if (result.selected.owner ? (!result.instance || !result.selected.capture || !result.selected.local || (result.selected.local > 64u)) :
        (result.selected.capture || result.selected.local || result.selected.luid_valid ||
            nonzero_identity(result.selected.uuid, sizeof(result.selected.uuid))))
    {
        return false;
    }
    if ((!result.selected.luid_valid && (result.selected.node_mask || nonzero_identity(result.selected.luid, sizeof(result.selected.luid)))) ||
        (result.surface && (!result.provider || !result.window || !result.observation)))
    {
        return false;
    }
    for (std::uint32_t i = 0u; i < 64u; ++i)
    {
        const SDeviceResult::SCandidate& record = result.candidates[i];
        if ((record.eligibility > EEligibility::unresolved) || (record.reason > EEligibilityReason::maintenance) ||
            record.reserved[0] || record.reserved[1] || !device_failure_valid(record.failure) ||
            ((i < result.candidate_count) ? (record.local != (i + 1u)) : (record.local != 0u)))
        {
            return false;
        }
    }
    return true;
}

EDeviceOutcome CDevice::create(const SAccess& instance, const SDevicePlan& plan, const std::uint64_t generation) noexcept
{
    if (live() || !generation || !plan.physical || !plan.instance || !instance.instance || !instance.resolve ||
        !enabled_device_valid(plan.enabled))
    {
        return EDeviceOutcome::invalid_request;
    }
    m_failure = {};
    const PFN_vkCreateDevice create = reinterpret_cast<PFN_vkCreateDevice>(instance.resolve(instance.instance, "vkCreateDevice"));
    const PFN_vkDestroyDevice fallback = reinterpret_cast<PFN_vkDestroyDevice>(instance.resolve(instance.instance, "vkDestroyDevice"));
    const PFN_vkGetDeviceProcAddr resolve = reinterpret_cast<PFN_vkGetDeviceProcAddr>(instance.resolve(instance.instance, "vkGetDeviceProcAddr"));
    if (!create || !resolve || !fallback)
    {
        m_failure.outcome = EDeviceOutcome::dispatch_failed;
        m_failure.operation = "device creation/destruction dispatch";
        return m_failure.outcome;
    }
    const float priority = 1.0f;
    VkDeviceQueueCreateInfo queues[3]{};
    for (std::uint32_t i = 0u; i < plan.enabled.queues.count; ++i)
    {
        queues[i].sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        queues[i].queueFamilyIndex = plan.enabled.queues.families[i];
        queues[i].queueCount = 1u;
        queues[i].pQueuePriorities = &priority;
    }
    VkPhysicalDeviceFeatures core{};
    VkPhysicalDeviceSwapchainMaintenance1FeaturesKHR maintenance{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SWAPCHAIN_MAINTENANCE_1_FEATURES_KHR };
    const bool presentation = (plan.enabled.purposes & k_purpose_presentation) != 0u;
    maintenance.swapchainMaintenance1 = presentation ? VK_TRUE : VK_FALSE;
    const char* extensions[2]{ VK_KHR_SWAPCHAIN_EXTENSION_NAME,
        (plan.enabled.maintenance == EMaintenance::khr) ? VK_KHR_SWAPCHAIN_MAINTENANCE_1_EXTENSION_NAME : VK_EXT_SWAPCHAIN_MAINTENANCE_1_EXTENSION_NAME };
    VkDeviceCreateInfo info{ VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO };
    info.pNext = presentation ? &maintenance : nullptr;
    info.queueCreateInfoCount = plan.enabled.queues.count;
    info.pQueueCreateInfos = queues;
    info.enabledExtensionCount = presentation ? 2u : 0u;
    info.ppEnabledExtensionNames = presentation ? extensions : nullptr;
    info.pEnabledFeatures = &core;
    MV_LOG(info, "Vulkan device creation request instance {} device {} core features zero maintenance {} extensions {}",
        plan.instance, generation, maintenance.swapchainMaintenance1, info.enabledExtensionCount);
    for (std::uint32_t i = 0u; i < info.enabledExtensionCount; ++i)
    {
        MV_LOG_RICH(info, "Vulkan device enabled extension %s", info.ppEnabledExtensionNames[i]);
    }
    m_failure.native = create(plan.physical, &info, nullptr, &m_access.device);
    m_failure.has_native = 1u;
    m_failure.operation = "vkCreateDevice";
    if ((m_failure.native != VK_SUCCESS) || !m_access.device)
    {
        m_access.device = VK_NULL_HANDLE;
        m_failure.outcome = EDeviceOutcome::creation_failed;
        return m_failure.outcome;
    }
    m_access.generation = generation;
    m_access.instance = plan.instance;
    m_access.enabled = plan.enabled;
    m_destroy = reinterpret_cast<PFN_vkDestroyDevice>(resolve(m_access.device, "vkDestroyDevice"));
    const bool scoped_destroy = m_destroy != nullptr;
    if (!m_destroy) m_destroy = fallback;
    const PFN_vkGetDeviceQueue get_queue = reinterpret_cast<PFN_vkGetDeviceQueue>(resolve(m_access.device, "vkGetDeviceQueue"));
    if (!scoped_destroy || !get_queue)
    {
        m_failure.outcome = EDeviceOutcome::dispatch_failed;
        m_failure.operation = "device-scoped dispatch";
        (void)retire();
        return m_failure.outcome;
    }
    for (std::uint32_t i = 0u; i < plan.enabled.queues.count; ++i)
    {
        get_queue(m_access.device, plan.enabled.queues.families[i], 0u, &m_queues[i]);
        if (!m_queues[i])
        {
            m_failure.outcome = EDeviceOutcome::dispatch_failed;
            m_failure.operation = "vkGetDeviceQueue";
            (void)retire();
            return m_failure.outcome;
        }
    }
    m_access.generation = generation;
    m_access.instance = plan.instance;
    m_access.enabled = plan.enabled;
    m_access.resolve = resolve;
    m_plan = plan;
    MV_LOG(info, "Vulkan created device instance {} device {} owner {} capture {} local {} purposes {} maintenance {} queues {}",
        plan.instance, generation, plan.owner, plan.capture, plan.local, plan.enabled.purposes,
        static_cast<unsigned>(plan.enabled.maintenance), plan.enabled.queues.count);
    return EDeviceOutcome::success;
}

bool CDevice::retire() noexcept
{
    if (m_access.device)
    {
        if (!m_destroy) return false;
        m_destroy(m_access.device, nullptr);
        MV_LOG(info, "Vulkan destroyed device instance {} device {}", m_access.instance, m_access.generation);
    }
    m_access = {};
    m_plan = {};
    m_destroy = nullptr;
    for (VkQueue& queue : m_queues) queue = VK_NULL_HANDLE;
    return true;
}

bool CDeviceSelection::begin(const SAccess& access, const SSelectionView& view, const SDeviceRequest& request,
    const VkSurfaceKHR surface, const platform::windows::SWindowSnapshot& window, const SSurfaceBinding binding,
    const std::uint32_t previous_calls) noexcept
{
    if (m_view || !request.valid() || (view.size != sizeof(SSelectionView)) || (view.version != 1u) || view.reserved ||
        !view.owner || !view.capture || !view.instance || (view.instance != request.instance) || !view.facts ||
        !view.facts->complete || (view.count != view.facts->devices.size()) || (view.count && !view.devices) ||
        ((request.selection == EDeviceSelection::current) && ((view.owner != request.owner) || (view.capture != request.capture))))
    {
        return false;
    }
    m_request = request;
    m_request.purposes = device_purposes(request.purposes);
    m_index = m_calls = m_record_count = 0u;
    for (SDeviceResult::SCandidate& record : m_records) record = {};
    m_finished = m_querying = false;
    m_query = {};
    m_plan = {};
    m_failure = {};
    if ((request.selection == EDeviceSelection::current) && (request.local > view.count))
    {
        m_failure.outcome = EDeviceOutcome::stale;
        m_finished = true;
        return true;
    }
    if (view.count > request.limits.devices)
    {
        m_failure = { EDeviceOutcome::limit, VK_SUCCESS, 0u, 0u, view.count, request.limits.devices, "physical devices" };
        m_finished = true;
        return true;
    }
    if (!m_plans.resize(view.count))
    {
        m_failure.outcome = EDeviceOutcome::allocation_failed;
        m_finished = true;
        return true;
    }
    m_access = &access;
    m_view = &view;
    m_surface = surface;
    m_binding = binding;
    m_window = window;
    m_calls = (request.selection == EDeviceSelection::current) ? 0u : view.facts->native_calls;
    if (previous_calls > m_calls) m_calls = previous_calls;
    if (m_calls > request.limits.calls)
    {
        m_failure = { EDeviceOutcome::limit, VK_SUCCESS, 0u, m_calls, m_calls, request.limits.calls, "native calls" };
        m_finished = true;
    }
    return true;
}

bool CDeviceSelection::advance() noexcept
{
    if (m_finished || !m_view || !m_access)
    {
        return false;
    }
    if (m_index == m_view->count)
    {
        finish();
        return true;
    }
    const SAuditFacts& facts = *m_view->facts;
    const SAuditDevice& device = facts.devices[m_index];
    SDevicePlan& plan = m_plans[m_index];
    SDeviceResult::SCandidate& record = m_records[m_index];
    const bool presentation = (m_request.purposes & k_purpose_presentation) != 0u;
    if (!m_querying)
    {
        plan = {};
        plan.physical = m_view->devices[m_index];
        plan.owner = m_view->owner;
        plan.capture = m_view->capture;
        plan.instance = m_view->instance;
        plan.local = device.id;
        plan.identity = device.identity;
        plan.identity.pNext = nullptr;
        plan.binding = m_binding;
        plan.enabled.api = device.effective_api;
        plan.enabled.purposes = m_request.purposes;
        const SEligibility eligibility = device_eligibility(facts, device, m_request.purposes);
        m_eligibility[m_index] = eligibility.status;
        record.local = device.id;
        record.eligibility = eligibility.status;
        record.reason = eligibility.reason;
        m_record_count = m_index + 1u;
        if (device.queue_count > m_request.limits.queues)
        {
            record.failure = { EDeviceOutcome::limit, VK_SUCCESS, 0u, m_calls, device.queue_count, m_request.limits.queues, "queue families" };
            record.eligibility = EEligibility::unresolved;
            if (m_failure.outcome == EDeviceOutcome::success) m_failure = record.failure;
            m_failure.calls = m_calls;
            m_finished = true;
            return true;
        }
        if (!plan.physical || (device.id != (m_index + 1u)))
        {
            record.eligibility = EEligibility::unresolved;
            m_eligibility[m_index++] = EEligibility::unresolved;
            return true;
        }
        if (presentation && (eligibility.status == EEligibility::unresolved) && (eligibility.reason == EEligibilityReason::surface))
        {
            if (!m_surface)
            {
                ++m_index;
                return true;
            }
            m_query = {};
            if (!m_query.begin(*m_access, plan.physical, m_surface, device.queue_count, m_request.limits, m_calls, m_binding))
            {
                return false;
            }
            m_querying = true;
            return true;
        }
        if (eligibility.status == EEligibility::eligible)
        {
            const EDeviceOutcome queues = choose_device_queues(facts, device, m_request.purposes, nullptr, plan.enabled.queues);
            m_eligibility[m_index] = (queues == EDeviceOutcome::success) ? EEligibility::eligible : EEligibility::ineligible;
            record.eligibility = m_eligibility[m_index];
            if (queues != EDeviceOutcome::success) record.reason = EEligibilityReason::queue;
        }
        ++m_index;
        return true;
    }
    if (!m_query.finished())
    {
        if (!m_query.advance()) return false;
        if (!m_query.finished()) return true;
    }
    m_calls = m_query.failure().calls;
    if (m_query.failure().outcome != EDeviceOutcome::success)
    {
        record.failure = m_query.failure();
        record.eligibility = (record.failure.outcome == EDeviceOutcome::ineligible) ?
            EEligibility::ineligible : EEligibility::unresolved;
        m_eligibility[m_index] = record.eligibility;
        if (record.failure.outcome == EDeviceOutcome::surface_lost)
        {
            // The earlier per-device failures remain in their candidate records.
            m_failure = record.failure;
            m_finished = true;
        }
        else if ((record.eligibility == EEligibility::unresolved) && (m_failure.outcome == EDeviceOutcome::success) &&
            ((m_request.selection == EDeviceSelection::automatic) ||
                ((m_request.selection == EDeviceSelection::current) && (m_request.local == device.id)) ||
                ((m_request.selection == EDeviceSelection::uuid) && device.identity_queried &&
                    !std::memcmp(m_request.uuid, device.identity.deviceUUID, VK_UUID_SIZE))))
        {
            m_failure = record.failure;
        }
    }
    else
    {
        const EDeviceOutcome queues = choose_device_queues(facts, device, m_request.purposes, &m_query.evidence(), plan.enabled.queues);
        const EDeviceOutcome outcome = (queues == EDeviceOutcome::success) ?
            choose_surface_configuration(facts, device, m_query.evidence(), m_window, plan.surface) : queues;
        record.eligibility = (outcome == EDeviceOutcome::success) ? EEligibility::eligible :
            ((outcome == EDeviceOutcome::ineligible) ? EEligibility::ineligible : EEligibility::unresolved);
        m_eligibility[m_index] = record.eligibility;
        record.reason = (queues != EDeviceOutcome::success) ? EEligibilityReason::queue :
            ((outcome != EDeviceOutcome::success) ? EEligibilityReason::limits : EEligibilityReason::none);
        plan.enabled.maintenance = (device.khr_maintenance && device.khr_dependencies && facts.enabled_khr) ? EMaintenance::khr : EMaintenance::ext;
        plan.enabled.swapchain_maintenance = 1u;
    }
    m_query = {};
    m_querying = false;
    ++m_index;
    if (!m_finished && (m_index == m_view->count)) finish();
    return true;
}

void CDeviceSelection::finish() noexcept
{
    SSelection selected;
    if (m_request.selection == EDeviceSelection::current)
    {
        if (m_request.local && (m_request.local <= m_view->count))
        {
            const EEligibility eligibility = m_eligibility[m_request.local - 1u];
            selected = { (eligibility == EEligibility::eligible) ? ESelection::selected :
                ((eligibility == EEligibility::unresolved) ? ESelection::unresolved : ESelection::ineligible), m_request.local };
        }
    }
    else
    {
        selected = select_device(*m_view->facts, m_eligibility, (m_request.selection == EDeviceSelection::uuid) ? m_request.uuid : nullptr);
    }
    if (selected.status == ESelection::selected)
    {
        if (!selected.device || (selected.device > m_view->count))
        {
            m_failure.outcome = EDeviceOutcome::unresolved;
        }
        else
        {
            m_plan = m_plans[selected.device - 1u];
            m_failure = {};
        }
    }
    else if ((selected.status != ESelection::unresolved) || (m_failure.outcome == EDeviceOutcome::success))
    {
        m_failure = {};
        switch (selected.status)
        {
            case ESelection::selected: m_failure.outcome = EDeviceOutcome::success; break;
            case ESelection::absent: m_failure.outcome = EDeviceOutcome::absent; break;
            case ESelection::ineligible: m_failure.outcome = EDeviceOutcome::ineligible; break;
            case ESelection::unresolved: m_failure.outcome = EDeviceOutcome::unresolved; break;
            case ESelection::ambiguous: m_failure.outcome = EDeviceOutcome::ambiguous; break;
            case ESelection::explicit_required: m_failure.outcome = EDeviceOutcome::explicit_required; break;
        }
    }
    m_failure.calls = m_calls;
    m_finished = true;
}

}   //  namespace rendering::vulkan
