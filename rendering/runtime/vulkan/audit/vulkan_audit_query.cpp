
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_audit_query.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    06 Dec 26
//
//  Serviced discovery with explicit legal query paths, list bounds and coverage outcomes.

#include "runtime/vulkan/audit/vulkan_audit_query.hpp"
#include "runtime/vulkan/vulkan_native_text.hpp"
#include "platform/threading/awake_clock.hpp"
#include <algorithm>
#include <cmath>

namespace rendering::vulkan
{

template<typename T> static bool finite_native(const T) noexcept { return true; }
static bool finite_native(const float value) noexcept { return std::isfinite(value); }
#define AUDIT_BEGIN(Native, Schema) static bool valid_native_members(const Native& value) noexcept { (void)value;
#define AUDIT_END() return true; }
#define AUDIT_U8(Member)
#define AUDIT_U32(Member)
#define AUDIT_U64(Member)
#define AUDIT_SIZE(Member)
#define AUDIT_I32(Member)
#define AUDIT_I64(Member)
#define AUDIT_BOOL(Member) if (value.Member > VK_TRUE) return false;
#define AUDIT_F32(Member) if (!std::isfinite(value.Member)) return false;
#define AUDIT_STRUCT(Member, Schema) if (!valid_native_members(value.Member)) return false;
#define AUDIT_TEXT(Member, Count) if (!valid_native_string(value.Member)) return false;
#define AUDIT_ARRAY(Member, Kind, Count) for (const auto item : value.Member) { if (!finite_native(item)) return false; }
#include "runtime/vulkan/audit/vulkan_audit_members.def"
#undef AUDIT_BEGIN
#undef AUDIT_END
#undef AUDIT_U8
#undef AUDIT_U32
#undef AUDIT_U64
#undef AUDIT_SIZE
#undef AUDIT_I32
#undef AUDIT_I64
#undef AUDIT_BOOL
#undef AUDIT_F32
#undef AUDIT_STRUCT
#undef AUDIT_TEXT
#undef AUDIT_ARRAY

static bool instance_advertises(const SAuditFacts& facts, const char* const name) noexcept
{
    for (std::size_t i = 0u; i < facts.extensions.size(); ++i)
    {
        const SAuditExtension& extension = facts.extensions[i];
        if (!extension.device && (std::strcmp(extension.value.extensionName, name) == 0))
        {
            return true;
        }
    }
    return false;
}

bool SAuditLimits::valid() const noexcept
{
    const SAuditLimits maximum;
    return attempts && (attempts <= maximum.attempts) && devices && (devices <= maximum.devices) &&
        queues && (queues <= maximum.queues) && layers && (layers <= maximum.layers) &&
        extensions && (extensions <= maximum.extensions) && aggregate_extensions &&
        (aggregate_extensions <= maximum.aggregate_extensions) && calls && (calls <= maximum.calls);
}

bool CAuditQuery::record(const EQueryKind kind, const EQueryStatus status, const EQueryPath path,
    const char* const diagnostic) noexcept
{
    return m_facts.queries.push_back({ ((kind != EQueryKind::bootstrap) && (kind != EQueryKind::devices) &&
        (m_device < m_facts.devices.size())) ? (m_device + 1u) : 0u,
        kind, status, path, ((status == EQueryStatus::success) && ((kind == EQueryKind::devices) || (kind == EQueryKind::extensions))),
        VK_SUCCESS, EAuditLimit::none, 0u, 0u, diagnostic });
}

void CAuditQuery::finish() noexcept
{
    // Selection can still take the handles and borrow the captured facts.
    m_extensions.deallocate();
    m_queues.deallocate();
    m_queues2.deallocate();
    m_phase = EPhase::done;
}

bool CAuditQuery::fail(const EQueryKind kind, const char* const diagnostic) noexcept
{
    while (m_facts.devices.size() && !m_facts.devices[m_facts.devices.size() - 1u].id)
    {
        (void)m_facts.devices.discard_back();
    }
    finish();
    m_facts.complete = false;
    (void)platform::threading::query_awake_nanoseconds(m_facts.end_ns);
    return record(kind, EQueryStatus::failed, EQueryPath::none, diagnostic);
}

bool CAuditQuery::limited(const EQueryKind kind, const EAuditLimit limit,
    const std::uint64_t requested, const std::uint64_t allowed) noexcept
{
    while (m_facts.devices.size() && !m_facts.devices[m_facts.devices.size() - 1u].id)
    {
        (void)m_facts.devices.discard_back();
    }
    finish();
    m_facts.complete = false;
    (void)platform::threading::query_awake_nanoseconds(m_facts.end_ns);
    if (!record(kind, EQueryStatus::limited)) return false;
    SAuditQuery& query = m_facts.queries[m_facts.queries.size() - 1u];
    query.limit = limit;
    query.requested = requested;
    query.allowed = allowed;
    return true;
}

bool CAuditQuery::result(const EQueryKind kind, const VkResult value, const bool fill, const EPhase restart) noexcept
{
    if (fill && (value == VK_INCOMPLETE))
    {
        if (m_attempt < m_facts.limits.attempts) m_phase = restart;
        else (void)limited(kind, EAuditLimit::attempts, (m_attempt + 1u), m_facts.limits.attempts);
        if (finished() && m_facts.queries.size())
        {
            SAuditQuery& query = m_facts.queries[m_facts.queries.size() - 1u];
            query.has_result = true;
            query.result = value;
        }
        return false;
    }
    if (value == VK_SUCCESS) return true;
    (void)fail(kind, "native enumeration failed");
    if (m_facts.queries.size())
    {
        SAuditQuery& query = m_facts.queries[m_facts.queries.size() - 1u];
        query.has_result = true;
        query.result = value;
    }
    return false;
}

bool CAuditQuery::copy_bootstrap(const SAccess& access) noexcept
{
    if (!access.observations)
    {
        return fail(EQueryKind::bootstrap, "missing bootstrap observations");
    }
    const SObservations& source = *access.observations;
    if (!valid_native_string(source.library_name) || !valid_native_string(source.library_path) || (source.enabled_count > 7u))
    {
        return fail(EQueryKind::bootstrap, "invalid bootstrap text or enabled count");
    }
    m_facts.loader_api = source.loader_api;
    m_facts.instance_api = access.api;
    m_facts.config = access.config;
    std::memcpy(m_facts.library_name, source.library_name, sizeof(source.library_name));
    std::memcpy(m_facts.library_path, source.library_path, sizeof(source.library_path));
    const SAuditLimits& limits = m_facts.limits;
    m_facts.bootstrap_calls = source.discovery_calls;
    m_facts.layer_attempts = source.layer_attempts;
    m_facts.global_attempts = source.global_attempts;
    m_facts.validation_attempts = source.validation_attempts;
    const std::uint32_t attempts = std::max({ source.layer_attempts, source.global_attempts, source.validation_attempts });
    if (attempts > limits.attempts)
    {
        return limited(EQueryKind::bootstrap, EAuditLimit::attempts, attempts, limits.attempts);
    }
    if (source.layers.size() > limits.layers)
    {
        return limited(EQueryKind::bootstrap, EAuditLimit::layers, source.layers.size(), limits.layers);
    }
    for (std::size_t n = 0u; n < source.layers.size(); ++n)
    {
        const VkLayerProperties& layer = source.layers[n];
        if (!layer.layerName[0] || !valid_native_string(layer.layerName) || !valid_native_string(layer.description))
        {
            return fail(EQueryKind::bootstrap, "invalid native layer text");
        }
        for (std::size_t prior = 0u; prior < n; ++prior)
        {
            if (std::strcmp(source.layers[prior].layerName, layer.layerName) == 0)
            {
                return fail(EQueryKind::bootstrap, "duplicate native layer");
            }
        }
        if (!m_facts.layers.push_back(layer)) return false;
    }
    const TPodVector<VkExtensionProperties>* const lists[]{ &source.global, &source.validation };
    for (std::uint32_t i = 0u; i < 2u; ++i)
    {
        const auto& list = *lists[i];
        if (list.size() > limits.extensions)
        {
            return limited(EQueryKind::bootstrap, EAuditLimit::extensions, list.size(), limits.extensions);
        }
        if ((m_facts.extensions.size() + list.size()) > limits.aggregate_extensions)
        {
            return limited(EQueryKind::bootstrap, EAuditLimit::aggregate_extensions,
                (m_facts.extensions.size() + list.size()), limits.aggregate_extensions);
        }
        for (std::size_t n = 0u; n < list.size(); ++n)
        {
            const VkExtensionProperties& extension = list[n];
            if (!extension.extensionName[0] || !valid_native_string(extension.extensionName))
            {
                return fail(EQueryKind::bootstrap, "invalid native instance extension text");
            }
            for (std::size_t prior = 0u; prior < n; ++prior)
            {
                if (std::strcmp(list[prior].extensionName, extension.extensionName) == 0)
                {
                    return fail(EQueryKind::bootstrap, "duplicate native instance extension");
                }
            }
            bool enabled{};
            for (std::uint32_t j = 0u; j < source.enabled_count; ++j)
            {
                if (!source.enabled[j])
                {
                    return fail(EQueryKind::bootstrap, "missing enabled extension");
                }
                enabled |= std::strcmp(source.enabled[j], extension.extensionName) == 0;
            }
            if (!m_facts.extensions.push_back({ 0u, i, extension, enabled }))
            {
                return false;
            }
        }
    }
    // Enabled names belong to the immutable engine-authored instance descriptor.
    for (std::uint32_t i = 0u; i < source.enabled_count; ++i)
    {
        if (!source.enabled[i])
        {
            return fail(EQueryKind::bootstrap, "missing enabled extension");
        }
        m_facts.enabled_khr |= std::strcmp(source.enabled[i], VK_KHR_SURFACE_MAINTENANCE_1_EXTENSION_NAME) == 0;
        m_facts.enabled_ext |= std::strcmp(source.enabled[i], VK_EXT_SURFACE_MAINTENANCE_1_EXTENSION_NAME) == 0;
    }
    return record(EQueryKind::bootstrap, EQueryStatus::success, EQueryPath::observation);
}

bool CAuditQuery::begin(const SAccess& access, const SAuditLimits limits) noexcept
{
    if ((m_phase != EPhase::empty) || !limits.valid() || !access.instance || !access.resolve || !access.enumerate)
    {
        return false;
    }
    m_facts.limits = limits;
    m_instance = access.instance;
    if (platform::threading::query_awake_nanoseconds(m_facts.begin_ns).code != platform::threading::EWaitError::none)
    {
        return false;
    }
    m_phase = EPhase::devices_count;
    if (!copy_bootstrap(access) || finished())
    {
        return finished();
    }
    const auto get = [&](const char* const name) noexcept { return access.resolve(access.instance, name); };
    m_properties = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(get("vkGetPhysicalDeviceProperties"));
    m_properties2 = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties2>(get("vkGetPhysicalDeviceProperties2"));
    m_features = reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures>(get("vkGetPhysicalDeviceFeatures"));
    m_features2 = reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures2>(get("vkGetPhysicalDeviceFeatures2"));
    m_queue_properties = reinterpret_cast<PFN_vkGetPhysicalDeviceQueueFamilyProperties>(get("vkGetPhysicalDeviceQueueFamilyProperties"));
    m_queue_properties2 = reinterpret_cast<PFN_vkGetPhysicalDeviceQueueFamilyProperties2>(get("vkGetPhysicalDeviceQueueFamilyProperties2"));
    m_memory = reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(get("vkGetPhysicalDeviceMemoryProperties"));
    m_memory2 = reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties2>(get("vkGetPhysicalDeviceMemoryProperties2"));
    m_format_properties = reinterpret_cast<PFN_vkGetPhysicalDeviceFormatProperties>(get("vkGetPhysicalDeviceFormatProperties"));
    m_device_extensions = reinterpret_cast<PFN_vkEnumerateDeviceExtensionProperties>(get("vkEnumerateDeviceExtensionProperties"));
    if (!m_properties || !m_properties2 || !m_features || !m_features2 || !m_queue_properties ||
        !m_queue_properties2 || !m_memory || !m_memory2 || !m_format_properties || !m_device_extensions)
    {
        return fail(EQueryKind::devices, "missing required physical-device entry point");
    }
    return true;
}

bool CAuditQuery::has(const char* const name) const noexcept
{
    for (std::size_t n = 0u; n < m_extensions.size(); ++n)
    {
        const VkExtensionProperties& row = m_extensions[n];
        if (std::strcmp(row.extensionName, name) == 0)
        {
            return true;
        }
    }
    return false;
}

// Call boundaries are also diagnostic boundaries. Void functions have no VkResult.
template<typename Call>
static void native_call(const char* const name, const Call& call) noexcept
{
    std::uint64_t start{}, end{};
    (void)platform::threading::query_awake_nanoseconds(start);
    MV_LOG_RICH(info, "Vulkan audit entering %s", name);
    call();
    (void)platform::threading::query_awake_nanoseconds(end);
    MV_LOG_RICH(info, "Vulkan audit returned %s elapsed_ns %llu", name, static_cast<unsigned long long>(end - start));
}

bool CAuditQuery::advance(const SAccess& access) noexcept
{
    if (finished()) return true;
    if (!m_instance || (access.instance != m_instance))
    {
        return false;
    }
    if (m_phase == EPhase::next)
    {
        if (++m_device == m_devices.size())
        {
            if (access.diagnostics && !access.diagnostics(access.diagnostic_context, m_facts.diagnostics))
            {
                return false;
            }
            m_facts.complete = true;
            finish();
            return platform::threading::query_awake_nanoseconds(m_facts.end_ns).code == platform::threading::EWaitError::none;
        }
        m_phase = EPhase::properties;
        return true;
    }
    if (m_facts.native_calls == m_facts.limits.calls)
    {
        return limited(EQueryKind::devices, EAuditLimit::calls, (m_facts.native_calls + 1u), m_facts.limits.calls);
    }
    ++m_facts.native_calls;
    switch (m_phase)
    {
        case EPhase::devices_count:
        case EPhase::devices_fill:
        {
            const bool fill = m_phase == EPhase::devices_fill;
            if (!fill) ++m_attempt;
            VkResult value{};
            native_call("vkEnumeratePhysicalDevices", [&] { value = access.enumerate(m_instance, &m_count, fill ? m_devices.data() : nullptr); });
            if (!result(EQueryKind::devices, value, fill, EPhase::devices_count))
            {
                return true;
            }
            if (m_count > m_facts.limits.devices)
            {
                return limited(EQueryKind::devices, EAuditLimit::devices, m_count, m_facts.limits.devices);
            }
            if (fill && (m_count > m_devices.size()))
            {
                return fail(EQueryKind::devices, "invalid device fill count");
            }
            if (!fill && m_count)
            {
                // A retry starts a fresh inventory, including null sentinels for unwritten handles.
                m_devices.clear();
                if (!m_devices.reallocate(m_count, m_count))
                {
                    return false;
                }
                m_phase = EPhase::devices_fill;
                return true;
            }
            if (!m_devices.set_size(m_count)) return false;
            for (std::uint32_t i = 0u; i < m_count; ++i)
            {
                if (!m_devices[i])
                {
                    return fail(EQueryKind::devices, "null physical device");
                }
                for (std::uint32_t j = 0u; j < i; ++j)
                {
                    if (m_devices[i] == m_devices[j])
                    {
                        return fail(EQueryKind::devices, "duplicate physical device");
                    }
                }
            }
            if (!m_facts.devices.reallocate(m_count, m_count) ||
                !record(EQueryKind::devices, EQueryStatus::success, EQueryPath::legacy))
            {
                return false;
            }
            m_attempt = 0u;
            if (m_count) m_phase = EPhase::properties;
            else finish();
            m_facts.complete = !m_count;
            if (!m_count && access.diagnostics && !access.diagnostics(access.diagnostic_context, m_facts.diagnostics))
            {
                return false;
            }
            if (!m_count)
            {
                return platform::threading::query_awake_nanoseconds(m_facts.end_ns).code == platform::threading::EWaitError::none;
            }
            break;
        }
        case EPhase::properties:
        {
            SAuditDevice& device = m_facts.devices[m_device];
            device.id = m_device + 1u;
            device.format_first = static_cast<std::uint32_t>(m_facts.formats.size());
            device.queue_first = static_cast<std::uint32_t>(m_facts.queues.size());
            device.extension_first = static_cast<std::uint32_t>(m_facts.extensions.size());
            native_call("vkGetPhysicalDeviceProperties", [&] { m_properties(m_devices[m_device], &device.properties); });
            if (!valid_native_members(device.properties) || VK_API_VERSION_VARIANT(device.properties.apiVersion) ||
                (device.properties.deviceType > VK_PHYSICAL_DEVICE_TYPE_CPU))
            {
                device.properties = {};
                return fail(EQueryKind::properties, "invalid device properties or native name");
            }
            device.effective_api = std::min(access.api, device.properties.apiVersion);
            device.baseline = device.effective_api >= VK_API_VERSION_1_1;
            m_phase = EPhase::extensions_count;
            m_attempt = 0u;
            break;
        }
        case EPhase::extensions_count:
        case EPhase::extensions_fill:
        {
            const bool fill = m_phase == EPhase::extensions_fill;
            if (!fill) ++m_attempt;
            VkResult value{};
            native_call("vkEnumerateDeviceExtensionProperties", [&] {
                value = m_device_extensions(m_devices[m_device], nullptr, &m_count, fill ? m_extensions.data() : nullptr); });
            if (!result(EQueryKind::extensions, value, fill, EPhase::extensions_count))
            {
                return true;
            }
            if (m_count > m_facts.limits.extensions)
            {
                return limited(EQueryKind::extensions, EAuditLimit::extensions, m_count, m_facts.limits.extensions);
            }
            if (fill && (m_count > m_extensions.size()))
            {
                return fail(EQueryKind::extensions, "invalid extension fill count");
            }
            if (!m_extensions.reallocate(m_count, std::max<std::size_t>(m_count, m_extensions.capacity())))
            {
                return false;
            }
            if (!fill && m_count)
            {
                m_phase = EPhase::extensions_fill;
                return true;
            }
            if ((m_facts.extensions.size() + m_count) > m_facts.limits.aggregate_extensions)
            {
                return limited(EQueryKind::extensions, EAuditLimit::aggregate_extensions,
                    (m_facts.extensions.size() + m_count), m_facts.limits.aggregate_extensions);
            }
            SAuditDevice& device = m_facts.devices[m_device];
            for (std::size_t n = 0u; n < m_extensions.size(); ++n)
            {
                const VkExtensionProperties& row = m_extensions[n];
                if (!row.extensionName[0] || !valid_native_string(row.extensionName))
                {
                    return fail(EQueryKind::extensions, "invalid native device extension text");
                }
                for (std::size_t prior = 0u; prior < n; ++prior)
                {
                    if (std::strcmp(row.extensionName, m_extensions[prior].extensionName) == 0)
                    {
                        return fail(EQueryKind::extensions, "duplicate native device extension");
                    }
                }
            }
            device.extension_first = static_cast<std::uint32_t>(m_facts.extensions.size());
            device.extension_count = m_count;
            for (std::size_t n = 0u; n < m_extensions.size(); ++n)
            {
                const VkExtensionProperties& row = m_extensions[n];
                if (!row.extensionName[0] || !valid_native_string(row.extensionName))
                {
                    return fail(EQueryKind::extensions, "invalid native device extension text");
                }
                if (!m_facts.extensions.push_back({ device.id, 2u, row }))
                {
                    return false;
                }
            }
            device.khr_maintenance = has(VK_KHR_SWAPCHAIN_MAINTENANCE_1_EXTENSION_NAME);
            device.ext_maintenance = has(VK_EXT_SWAPCHAIN_MAINTENANCE_1_EXTENSION_NAME);
            device.swapchain = has(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
            const bool surface = instance_advertises(m_facts, VK_KHR_SURFACE_EXTENSION_NAME) &&
                instance_advertises(m_facts, VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME);
            device.khr_dependencies = device.baseline && device.swapchain && surface &&
                instance_advertises(m_facts, VK_KHR_SURFACE_MAINTENANCE_1_EXTENSION_NAME);
            device.ext_dependencies = device.baseline && device.swapchain && surface &&
                instance_advertises(m_facts, VK_EXT_SURFACE_MAINTENANCE_1_EXTENSION_NAME);
            device.google_hlsl = has(VK_GOOGLE_HLSL_FUNCTIONALITY_1_EXTENSION_NAME);
            device.google_user_type = has(VK_GOOGLE_USER_TYPE_EXTENSION_NAME);
            device.non_semantic = (device.effective_api >= VK_API_VERSION_1_3) || has(VK_KHR_SHADER_NON_SEMANTIC_INFO_EXTENSION_NAME);
            device.spirv14 = (device.effective_api >= VK_API_VERSION_1_2) || has(VK_KHR_SPIRV_1_4_EXTENSION_NAME);
            device.float_controls = (device.effective_api >= VK_API_VERSION_1_2) || has(VK_KHR_SHADER_FLOAT_CONTROLS_EXTENSION_NAME);
            if (!record(EQueryKind::extensions, EQueryStatus::success, EQueryPath::legacy) ||
                !record(EQueryKind::shaders, EQueryStatus::success, EQueryPath::observation))
            {
                return false;
            }
            m_phase = device.baseline ? EPhase::extended_properties : EPhase::features;
            if (!device.baseline && (!record(EQueryKind::identity, EQueryStatus::unsupported) ||
                !record(EQueryKind::driver, EQueryStatus::unsupported) ||
                !record(EQueryKind::properties, EQueryStatus::success, EQueryPath::legacy)))
            {
                return false;
            }
            break;
        }
        case EPhase::extended_properties:
        {
            SAuditDevice& device = m_facts.devices[m_device];
            const bool driver = (device.effective_api >= VK_API_VERSION_1_2) || has(VK_KHR_DRIVER_PROPERTIES_EXTENSION_NAME);
            VkPhysicalDeviceDriverProperties metadata{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES };
            VkPhysicalDeviceIDProperties identity{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES };
            const bool drm_supported = has(VK_EXT_PHYSICAL_DEVICE_DRM_EXTENSION_NAME);
            const bool pci_supported = has(VK_EXT_PCI_BUS_INFO_EXTENSION_NAME);
            VkPhysicalDeviceDrmPropertiesEXT drm{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRM_PROPERTIES_EXT };
            VkPhysicalDevicePCIBusInfoPropertiesEXT pci{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PCI_BUS_INFO_PROPERTIES_EXT };
            void* chain = pci_supported ? &pci : nullptr;
            if (drm_supported)
            {
                drm.pNext = chain;
                chain = &drm;
            }
            if (driver)
            {
                metadata.pNext = chain;
                chain = &metadata;
            }
            identity.pNext = chain;
            VkPhysicalDeviceProperties2 properties{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &identity };
            native_call("vkGetPhysicalDeviceProperties2", [&] { m_properties2(m_devices[m_device], &properties); });
            if (!valid_native_members(properties.properties) || (identity.deviceLUIDValid > VK_TRUE) ||
                (driver && (!valid_native_string(metadata.driverName) || !valid_native_string(metadata.driverInfo))) ||
                (properties.properties.apiVersion != device.properties.apiVersion))
            {
                return fail(EQueryKind::properties, "invalid extended properties or native text");
            }
            // Inactive native members are undefined. Never persist their contents.
            if (!identity.deviceLUIDValid)
            {
                std::memset(identity.deviceLUID, 0, sizeof(identity.deviceLUID));
                identity.deviceNodeMask = 0u;
            }
            if (!drm.hasPrimary) drm.primaryMajor = drm.primaryMinor = 0;
            if (!drm.hasRender) drm.renderMajor = drm.renderMinor = 0;
            if (!valid_native_members(drm) || !valid_native_members(pci) || !valid_addresses(drm, pci))
            {
                return fail(EQueryKind::properties, "invalid device address");
            }
            identity.pNext = metadata.pNext = drm.pNext = pci.pNext = nullptr;
            device.drm_queried = drm_supported;
            device.pci_queried = pci_supported;
            device.drm = drm;
            device.pci = pci;
            device.properties = properties.properties;
            device.identity = identity;
            device.driver = metadata;
            device.identity_queried = true;
            device.driver_queried = driver;
            if (!record(EQueryKind::properties, EQueryStatus::success, EQueryPath::core11) ||
                !record(EQueryKind::identity, EQueryStatus::success, EQueryPath::core11) ||
                !record(EQueryKind::driver, driver ? EQueryStatus::success : EQueryStatus::unsupported,
                    driver ? ((device.effective_api >= VK_API_VERSION_1_2) ? EQueryPath::core12 : EQueryPath::khr) : EQueryPath::none))
            {
                return false;
            }
            m_phase = EPhase::features;
            break;
        }
        case EPhase::features:
        {
            SAuditDevice& device = m_facts.devices[m_device];
            const bool maintenance = device.baseline && (device.khr_maintenance || device.ext_maintenance);
            VkPhysicalDeviceSwapchainMaintenance1FeaturesKHR extra{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SWAPCHAIN_MAINTENANCE_1_FEATURES_KHR };
            VkPhysicalDeviceFeatures2 features{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, maintenance ? &extra : nullptr };
            if (device.baseline)
            {
                native_call("vkGetPhysicalDeviceFeatures2", [&] { m_features2(m_devices[m_device], &features); });
                device.features = features.features;
            }
            else native_call("vkGetPhysicalDeviceFeatures", [&] { m_features(m_devices[m_device], &device.features); });
            if (!valid_native_members(device.features))
            {
                device.features = {};
                return fail(EQueryKind::features, "invalid native feature boolean");
            }
            if (extra.swapchainMaintenance1 > VK_TRUE)
            {
                return fail(EQueryKind::maintenance, "invalid native boolean");
            }
            device.maintenance_queried = maintenance;
            device.maintenance = extra.swapchainMaintenance1 == VK_TRUE;
            if (!record(EQueryKind::features, EQueryStatus::success, device.baseline ? EQueryPath::core11 : EQueryPath::legacy) ||
                !record(EQueryKind::maintenance, maintenance ? EQueryStatus::success : EQueryStatus::unsupported,
                    maintenance ? (device.khr_maintenance ? EQueryPath::khr : EQueryPath::ext) : EQueryPath::none))
            {
                return false;
            }
            m_phase = EPhase::queues_count;
            m_attempt = 0u;
            break;
        }
        case EPhase::queues_count:
        case EPhase::queues_fill:
        case EPhase::queues_verify:
        {
            SAuditDevice& device = m_facts.devices[m_device];
            const bool fill = m_phase == EPhase::queues_fill;
            const bool verify = m_phase == EPhase::queues_verify;
            if (!fill && !verify) ++m_attempt;
            const std::uint32_t filled = m_count;
            if (device.baseline)
            {
                native_call("vkGetPhysicalDeviceQueueFamilyProperties2", [&] { m_queue_properties2(m_devices[m_device], &m_count, fill ? m_queues2.data() : nullptr); });
            }
            else native_call("vkGetPhysicalDeviceQueueFamilyProperties", [&] { m_queue_properties(m_devices[m_device], &m_count, fill ? m_queues.data() : nullptr); });
            if (m_count > m_facts.limits.queues)
            {
                return limited(EQueryKind::queues, EAuditLimit::queues, m_count, m_facts.limits.queues);
            }
            if (fill)
            {
                if (m_count > filled)
                {
                    return fail(EQueryKind::queues, "invalid queue fill count");
                }
                m_phase = EPhase::queues_verify;
                break;
            }
            if (verify && (m_count != filled))
            {
                if (m_attempt == m_facts.limits.attempts)
                {
                    return limited(EQueryKind::queues, EAuditLimit::attempts, (m_attempt + 1u), m_attempt);
                }
                m_phase = EPhase::queues_count;
                break;
            }
            if (!verify && m_count)
            {
                if (device.baseline)
                {
                    m_queues.deallocate();
                    if (!m_queues2.allocate(std::max<std::size_t>(m_count, m_queues2.capacity())) ||
                        !m_queues2.set_size(m_count))
                    {
                        return false;
                    }
                    for (std::size_t n = 0u; n < m_queues2.size(); ++n)
                    {
                        m_queues2[n] = { VK_STRUCTURE_TYPE_QUEUE_FAMILY_PROPERTIES_2 };
                    }
                }
                else
                {
                    m_queues2.deallocate();
                    if (!m_queues.reallocate(m_count, std::max<std::size_t>(m_count, m_queues.capacity())))
                    {
                        return false;
                    }
                }
                m_phase = EPhase::queues_fill;
                break;
            }
            if (!verify)
            {
                m_phase = EPhase::queues_verify;
                break;
            }
            for (std::uint32_t i = 0u; i < m_count; ++i)
            {
                const VkQueueFamilyProperties& queue = device.baseline ? m_queues2[i].queueFamilyProperties : m_queues[i];
                if (!queue.queueCount || (queue.timestampValidBits > 64u))
                {
                    return fail(EQueryKind::queues, "invalid queue properties");
                }
            }
            device.queue_first = static_cast<std::uint32_t>(m_facts.queues.size());
            device.queue_count = m_count;
            for (std::uint32_t i = 0u; i < m_count; ++i)
            {
                const VkQueueFamilyProperties& queue = device.baseline ? m_queues2[i].queueFamilyProperties : m_queues[i];
                if (!m_facts.queues.push_back({ device.id, i, queue }))
                {
                    return false;
                }
            }
            if (!record(EQueryKind::queues, EQueryStatus::success, device.baseline ? EQueryPath::core11 : EQueryPath::legacy))
            {
                return false;
            }
            m_phase = EPhase::memory;
            break;
        }
        case EPhase::memory:
        {
            SAuditDevice& device = m_facts.devices[m_device];
            if (device.baseline)
            {
                VkPhysicalDeviceMemoryProperties2 properties{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2 };
                native_call("vkGetPhysicalDeviceMemoryProperties2", [&] { m_memory2(m_devices[m_device], &properties); });
                device.memory = properties.memoryProperties;
            }
            else native_call("vkGetPhysicalDeviceMemoryProperties", [&] { m_memory(m_devices[m_device], &device.memory); });
            if ((device.memory.memoryHeapCount > VK_MAX_MEMORY_HEAPS) || (device.memory.memoryTypeCount > VK_MAX_MEMORY_TYPES))
            {
                const bool heaps = device.memory.memoryHeapCount > VK_MAX_MEMORY_HEAPS;
                const std::uint32_t requested = heaps ? device.memory.memoryHeapCount : device.memory.memoryTypeCount;
                device.memory = {};
                return limited(EQueryKind::memory, EAuditLimit::native,
                    requested, (heaps ? VK_MAX_MEMORY_HEAPS : VK_MAX_MEMORY_TYPES));
            }
            for (std::uint32_t i = 0u; i < device.memory.memoryTypeCount; ++i)
            {
                if (device.memory.memoryTypes[i].heapIndex >= device.memory.memoryHeapCount)
                {
                    device.memory = {};
                    return fail(EQueryKind::memory, "invalid memory heap index");
                }
            }
            if (!record(EQueryKind::memory, EQueryStatus::success, device.baseline ? EQueryPath::core11 : EQueryPath::legacy))
            {
                return false;
            }
            m_phase = EPhase::formats;
            m_format = 0u;
            device.format_first = static_cast<std::uint32_t>(m_facts.formats.size());
            break;
        }
        case EPhase::formats:
        {
            SAuditFormat format{ m_device + 1u, k_audit_formats[m_format] };
            native_call("vkGetPhysicalDeviceFormatProperties", [&] { m_format_properties(m_devices[m_device], format.format, &format.value); });
            if (!m_facts.formats.push_back(format))
            {
                return false;
            }
            ++m_facts.devices[m_device].format_count;
            if (++m_format == std::extent_v<decltype(k_audit_formats)>)
            {
                if (!record(EQueryKind::formats, EQueryStatus::success, EQueryPath::legacy) ||
                    !record(EQueryKind::surface, EQueryStatus::not_requested) || !record(EQueryKind::image, EQueryStatus::not_requested) ||
                    !record(EQueryKind::budget, EQueryStatus::not_requested))
                {
                    return false;
                }
                m_phase = EPhase::next;
            }
            break;
        }
        default:
        {
            return false;
        }
    }
    return true;
}

void CAuditQuery::invalidate() noexcept
{
    m_devices = {};
    m_instance = {};
    m_properties = nullptr;
    m_properties2 = nullptr;
    m_features = nullptr;
    m_features2 = nullptr;
    m_queue_properties = nullptr;
    m_queue_properties2 = nullptr;
    m_memory = nullptr;
    m_memory2 = nullptr;
    m_format_properties = nullptr;
    m_device_extensions = nullptr;
    if (!finished()) m_facts.complete = false;
    finish();
}

}   //  namespace rendering::vulkan
