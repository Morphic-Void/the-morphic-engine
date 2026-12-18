
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_instance.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    06 Dec 26
//
//  Scoped bootstrap dispatch, instance configuration and bounded Vulkan diagnostics.

#include "runtime/vulkan/vulkan_instance.hpp"
#include "text/utf8_string.hpp"
#include "platform/threading/awake_clock.hpp"
#include "platform/threading/native_thread_id.hpp"

namespace rendering::vulkan
{

static constexpr char validation_layer[] = "VK_LAYER_KHRONOS_validation";

static const char* surface_extension(const ESurfaceBackend backend) noexcept
{
    switch (backend)
    {
        case ESurfaceBackend::win32: return "VK_KHR_win32_surface";
        case ESurfaceBackend::xcb: return "VK_KHR_xcb_surface";
        case ESurfaceBackend::none: return nullptr;
    }
    return nullptr;
}

static bool native_utf8(const char* const text, const std::size_t size) noexcept
{
    // The document validator also accepts C0 80. Vulkan strings use strict UTF-8.
    std::size_t measured{};
    return !std::memchr(text, 0xc0, size) && utf8_string::validate_and_measure(
        reinterpret_cast<const std::uint8_t*>(text), size, utf8_string::ELiteralNulPolicy::reject, measured);
}

template<std::size_t N>
static bool valid_native_string(const char (&text)[N]) noexcept
{
    const char* const end = static_cast<const char*>(std::memchr(text, 0, N));
    return end && native_utf8(text, static_cast<std::size_t>(end - text));
}

static const char* invalid_text(const VkLayerProperties& row) noexcept
{
    if (!row.layerName[0] || !valid_native_string(row.layerName))
    {
        return "invalid native text: VkLayerProperties.layerName";
    }
    if (!valid_native_string(row.description))
    {
        return "invalid native text: VkLayerProperties.description";
    }
    return nullptr;
}

static const char* invalid_text(const VkExtensionProperties& row) noexcept
{
    if (!row.extensionName[0] || !valid_native_string(row.extensionName))
    {
        return "invalid native text: VkExtensionProperties.extensionName";
    }
    return nullptr;
}

template<typename Call>
static VkResult observe_call(const char* const name, const Call& call) noexcept
{
    std::uint64_t start{}, end{};
    (void)platform::threading::query_awake_nanoseconds(start);
    MV_LOG_RICH(info, "Vulkan entering %s", name);
    const VkResult result = call();
    (void)platform::threading::query_awake_nanoseconds(end);
    MV_LOG_RICH(info, "Vulkan returned %s result %d elapsed_ns %llu", name, static_cast<int>(result),
        static_cast<unsigned long long>(end - start));
    return result;
}

static bool has_extension(const TPodVector<VkExtensionProperties>& extensions, const char* const name) noexcept
{
    for (std::size_t i = 0u; i < extensions.size(); ++i)
    {
        if (std::strcmp(extensions[i].extensionName, name) == 0)
        {
            return true;
        }
    }
    return false;
}

EOutcome CInstance::dispatch() noexcept
{
    if (!m_library.resolve || !m_library.emergency_destroy)
    {
        m_observed.missing = m_library.resolve ? "vkDestroyInstance loader trampoline" : "vkGetInstanceProcAddr";
        return EOutcome::missing_entrypoint;
    }
    const PFN_vkGetInstanceProcAddr get = m_library.resolve;
    m_version = reinterpret_cast<PFN_vkEnumerateInstanceVersion>(get(nullptr, "vkEnumerateInstanceVersion"));
    m_layers = reinterpret_cast<PFN_vkEnumerateInstanceLayerProperties>(get(nullptr, "vkEnumerateInstanceLayerProperties"));
    m_extensions = reinterpret_cast<PFN_vkEnumerateInstanceExtensionProperties>(get(nullptr, "vkEnumerateInstanceExtensionProperties"));
    m_create = reinterpret_cast<PFN_vkCreateInstance>(get(nullptr, "vkCreateInstance"));
    if (!m_layers) m_observed.missing = "vkEnumerateInstanceLayerProperties";
    else if (!m_extensions) m_observed.missing = "vkEnumerateInstanceExtensionProperties";
    else if (!m_create) m_observed.missing = "vkCreateInstance";
    return m_observed.missing ? EOutcome::missing_entrypoint : EOutcome::success;
}

template<typename T, typename Enumerate>
static EOutcome enumerate_step(TPodVector<T>& entries, std::uint32_t& count, const bool fill, bool& repeat,
    SObservations& observed, const char* const name, const Enumerate& enumerate) noexcept
{
    constexpr std::uint32_t maximum = 65536u;
    // Only complete, validated fills may reach observations, including on cancellation.
    TPodVector<T> rows;
    if (fill && !rows.resize(count))
    {
        return EOutcome::allocation_failed;
    }
    observed.result = observe_call(name, [&] { return enumerate(&count, rows.data()); });
    ++observed.discovery_calls;
    repeat = fill && (observed.result == VK_INCOMPLETE);
    if (repeat) return EOutcome::success;
    if ((observed.result != VK_SUCCESS) || (count > maximum) || (fill && (count > rows.size())))
    {
        return EOutcome::query_failed;
    }
    if (!fill) return EOutcome::success;
    for (std::uint32_t i = 0u; i < count; ++i)
    {
        observed.missing = invalid_text(rows[i]);
        if (observed.missing)
        {
            MV_LOG_RICH(info, "Vulkan %s row %u: %s", name, i, observed.missing);
            return EOutcome::query_failed;
        }
    }
    if (!rows.resize(count))
    {
        return EOutcome::allocation_failed;
    }
    entries = std::move(rows);
    return EOutcome::success;
}

EOutcome CInstance::probe(bool& ready) noexcept
{
    ready = false;
    bool repeat{};
    EOutcome outcome{ EOutcome::success };
    switch (m_phase)
    {
        case EProbe::open:
        {
            if ((m_config.profile > EProfile::presentation) || (m_config.diagnostics > EDiagnostics::synchronisation))
            {
                return EOutcome::invalid_configuration;
            }
            if ((m_config.profile == EProfile::presentation) && !surface_extension(m_loader.backend))
            {
                return EOutcome::unsupported_backend;
            }
            outcome = m_loader.open(m_library);
            if (!valid_native_string(m_library.requested) || !valid_native_string(m_library.resolved) ||
                !valid_native_string(m_library.error))
            {
                m_observed.missing = "invalid native text: loader identity or diagnostic";
                return (outcome == EOutcome::success) ? EOutcome::query_failed : outcome;
            }
            std::memcpy(m_observed.library_name, m_library.requested, sizeof(m_library.requested));
            std::memcpy(m_observed.library_path, m_library.resolved, sizeof(m_library.resolved));
            std::memcpy(m_observed.native_error, m_library.error, sizeof(m_library.error));
            MV_LOG_RICH(info, "Vulkan loader requested %s resolved %s error %s", m_library.requested, m_library.resolved, m_library.error);
            if (outcome == EOutcome::success) outcome = dispatch();
            m_phase = EProbe::version;
            break;
        }
        case EProbe::version:
        {
            m_observed.loader_api = VK_API_VERSION_1_0;
            if (m_version)
            {
                m_observed.result = observe_call("vkEnumerateInstanceVersion", [&] { return m_version(&m_observed.loader_api); });
                if (m_observed.result != VK_SUCCESS)
                {
                    return EOutcome::query_failed;
                }
            }
            const std::uint32_t api = m_observed.loader_api;
            if (VK_API_VERSION_VARIANT(api) || (api < VK_API_VERSION_1_1))
            {
                return EOutcome::unsupported_api;
            }
            m_observed.requested_api = std::min(SObservations::ceiling,
                VK_MAKE_API_VERSION(0, VK_API_VERSION_MAJOR(api), VK_API_VERSION_MINOR(api), 0));
            MV_LOG(info, "Vulkan API loader {} ceiling {} requested {}", api, SObservations::ceiling, m_observed.requested_api);
            m_phase = EProbe::layers_count;
            break;
        }
        case EProbe::layers_count:
        case EProbe::layers_fill:
        {
            const bool fill = m_phase == EProbe::layers_fill;
            if (!fill) ++m_observed.layer_attempts;
            outcome = enumerate_step(m_observed.layers, m_count, fill, repeat, m_observed, "vkEnumerateInstanceLayerProperties", m_layers);
            if (outcome != EOutcome::success)
            {
                return outcome;
            }
            if (repeat) m_phase = EProbe::layers_count;
            else if (!fill && m_count) m_phase = EProbe::layers_fill;
            else
            {
                bool validation = false;
                for (std::size_t i = 0u; i < m_observed.layers.size(); ++i)
                {
                    const VkLayerProperties& layer = m_observed.layers[i];
                    MV_LOG_RICH(info, "Vulkan layer %s spec %u implementation %u", layer.layerName, layer.specVersion, layer.implementationVersion);
                    validation |= std::strcmp(layer.layerName, validation_layer) == 0;
                }
                if (!validation && (m_config.diagnostics != EDiagnostics::off))
                {
                    m_observed.missing = validation_layer;
                    return EOutcome::tool_unavailable;
                }
                m_phase = EProbe::global_count;
            }
            break;
        }
        case EProbe::global_count:
        case EProbe::global_fill:
        case EProbe::layer_count:
        case EProbe::layer_fill:
        {
            const bool layer = (m_phase == EProbe::layer_count) || (m_phase == EProbe::layer_fill);
            const bool fill = (m_phase == EProbe::global_fill) || (m_phase == EProbe::layer_fill);
            if (!fill)
            {
                if (layer) ++m_observed.validation_attempts;
                else ++m_observed.global_attempts;
            }
            TPodVector<VkExtensionProperties>& entries = layer ? m_observed.validation : m_observed.global;
            outcome = enumerate_step(entries, m_count, fill, repeat, m_observed, "vkEnumerateInstanceExtensionProperties",
                [&](std::uint32_t* const count, VkExtensionProperties* const data)
                {
                    return m_extensions((layer ? validation_layer : nullptr), count, data);
                });
            if (outcome != EOutcome::success)
            {
                return outcome;
            }
            if (repeat) m_phase = layer ? EProbe::layer_count : EProbe::global_count;
            else if (!fill && m_count) m_phase = layer ? EProbe::layer_fill : EProbe::global_fill;
            else
            {
                for (std::size_t i = 0u; i < entries.size(); ++i)
                {
                    MV_LOG_RICH(info, "Vulkan extension source %s name %s revision %u", (layer ? validation_layer : "global"),
                        entries[i].extensionName, entries[i].specVersion);
                }
                m_phase = (!layer && (m_config.diagnostics != EDiagnostics::off)) ? EProbe::layer_count : EProbe::configure;
            }
            break;
        }
        case EProbe::configure:
        {
            outcome = configure();
            ready = outcome == EOutcome::success;
            m_phase = EProbe::ready;
            break;
        }
        case EProbe::ready:
        {
            ready = true;
            break;
        }
    }
    if (repeat && (++m_retries > 8u))
    {
        return EOutcome::query_failed;
    }
    return outcome;
}

EOutcome CInstance::configure() noexcept
{
    const auto enable = [&](const char* const name)
    {
        if (!has_extension(m_observed.global, name) && !has_extension(m_observed.validation, name))
        {
            return false;
        }
        m_observed.enabled[m_observed.enabled_count++] = name;
        return true;
    };
    if (m_config.profile == EProfile::presentation)
    {
        for (const char* const name : { VK_KHR_SURFACE_EXTENSION_NAME, surface_extension(m_loader.backend),
            VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME })
        {
            if (!enable(name))
            {
                m_observed.missing = name;
                return EOutcome::missing_extension;
            }
        }
        const bool khr = enable(VK_KHR_SURFACE_MAINTENANCE_1_EXTENSION_NAME);
        const bool ext = enable(VK_EXT_SURFACE_MAINTENANCE_1_EXTENSION_NAME);
        if (!khr && !ext)
        {
            m_observed.missing = "VK_KHR_surface_maintenance1 or VK_EXT_surface_maintenance1";
            return EOutcome::missing_extension;
        }
    }
    if (m_config.diagnostics != EDiagnostics::off)
    {
        if (!enable(VK_EXT_DEBUG_UTILS_EXTENSION_NAME)) m_observed.missing = VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
        else if ((m_config.diagnostics == EDiagnostics::synchronisation) && !enable(VK_EXT_LAYER_SETTINGS_EXTENSION_NAME))
        {
            m_observed.missing = VK_EXT_LAYER_SETTINGS_EXTENSION_NAME;
        }
        if (m_observed.missing)
        {
            return EOutcome::tool_unavailable;
        }
        if (!m_records.resize(256u))
        {
            return EOutcome::allocation_failed;
        }
    }
    return EOutcome::success;
}

EOutcome CInstance::create() noexcept
{
    if (m_phase != EProbe::ready)
    {
        return EOutcome::invalid_configuration;
    }
    VkApplicationInfo app{ VK_STRUCTURE_TYPE_APPLICATION_INFO };
    app.pApplicationName = "MorphicEngine";
    app.apiVersion = m_observed.requested_api;
    const VkBool32 enabled = VK_TRUE;
    const VkLayerSettingEXT setting{ validation_layer, "validate_sync", VK_LAYER_SETTING_TYPE_BOOL32_EXT, 1u, &enabled };
    VkLayerSettingsCreateInfoEXT settings{ VK_STRUCTURE_TYPE_LAYER_SETTINGS_CREATE_INFO_EXT, nullptr, 1u, &setting };
    VkDebugUtilsMessengerCreateInfoEXT debug{ VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT };
    debug.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    debug.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
        VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    debug.pfnUserCallback = &diagnostic;
    debug.pUserData = this;
    VkInstanceCreateInfo info{ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
    info.pApplicationInfo = &app;
    info.enabledExtensionCount = m_observed.enabled_count;
    info.ppEnabledExtensionNames = m_observed.enabled;
    const char* layer = validation_layer;
    if (m_config.diagnostics != EDiagnostics::off)
    {
        info.pNext = &debug;
        info.enabledLayerCount = 1u;
        info.ppEnabledLayerNames = &layer;
        if (m_config.diagnostics == EDiagnostics::synchronisation)
        {
            settings.pNext = &debug;
            info.pNext = &settings;
        }
    }
    VkInstance instance{};
    m_observed.result = observe_call("vkCreateInstance", [&] { return m_create(&info, nullptr, &instance); });
    if (m_observed.result != VK_SUCCESS)
    {
        return EOutcome::creation_failed;
    }
    if (!instance) return EOutcome::creation_failed;
    m_access = { instance, m_library.resolve, app.apiVersion, m_config, &m_observed };
    m_destroy = reinterpret_cast<PFN_vkDestroyInstance>(m_library.resolve(instance, "vkDestroyInstance"));
    if (!m_destroy)
    {
        m_observed.missing = "vkDestroyInstance";
        m_destroy = m_library.emergency_destroy;
        return EOutcome::missing_entrypoint;
    }
    m_access.enumerate = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(m_library.resolve(instance, "vkEnumeratePhysicalDevices"));
    m_access.diagnostic_context = this;
    m_access.diagnostics = &snapshot_diagnostics;
    if (!m_access.enumerate)
    {
        m_observed.missing = "vkEnumeratePhysicalDevices";
        return EOutcome::missing_entrypoint;
    }
    if (m_config.diagnostics != EDiagnostics::off)
    {
        const auto create_debug = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
            m_library.resolve(instance, "vkCreateDebugUtilsMessengerEXT"));
        m_destroy_messenger = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
            m_library.resolve(instance, "vkDestroyDebugUtilsMessengerEXT"));
        if (!create_debug || !m_destroy_messenger)
        {
            m_observed.missing = create_debug ? "vkDestroyDebugUtilsMessengerEXT" : "vkCreateDebugUtilsMessengerEXT";
            return EOutcome::missing_entrypoint;
        }
        VkDebugUtilsMessengerEXT messenger{};
        m_observed.result = observe_call("vkCreateDebugUtilsMessengerEXT", [&] { return create_debug(instance, &debug, nullptr, &messenger); });
        if (m_observed.result != VK_SUCCESS)
        {
            return EOutcome::creation_failed;
        }
        if (!messenger) return EOutcome::creation_failed;
        m_messenger = messenger;
    }
    for (std::uint32_t i = 0u; i < info.enabledExtensionCount; ++i)
    {
        MV_LOG_RICH(info, "Vulkan enabled extension %s", info.ppEnabledExtensionNames[i]);
    }
    MV_LOG_RICH(info, "Vulkan created instance API %u validation %s validate_sync %u owner %llu", app.apiVersion,
        (info.enabledLayerCount ? layer : "off"), static_cast<unsigned>(info.pNext == &settings),
        static_cast<unsigned long long>(platform::threading::query_current_thread_id().value()));
    return EOutcome::success;
}

template<std::size_t N>
static bool copy_diagnostic(char (&out)[N], const char* const source, bool& invalid) noexcept
{
    std::size_t size{};
    if (source)
    {
        while (((size + 1u) < N) && source[size]) ++size;
    }
    const bool truncated = source && source[size];
    std::size_t checked = size;
    if (truncated)
    {
        // Check the scalar crossing the retention boundary before dropping it.
        while (((checked - size) < 3u) && ((static_cast<unsigned char>(source[checked]) & 0xc0u) == 0x80u)) ++checked;
    }
    if (checked && !native_utf8(source, checked))
    {
        constexpr char reason[] = "[invalid native UTF-8]";
        static_assert(sizeof(reason) <= N);
        std::memcpy(out, reason, sizeof(reason));
        invalid = true;
        return truncated;
    }
    if (checked != size)
    {
        while (size && ((static_cast<unsigned char>(source[size]) & 0xc0u) == 0x80u)) --size;
    }
    if (size) std::memcpy(out, source, size);
    out[size] = '\0';
    return truncated;
}

void CInstance::record(const VkDebugUtilsMessageSeverityFlagBitsEXT severity, const VkDebugUtilsMessageTypeFlagsEXT type,
    const VkDebugUtilsMessengerCallbackDataEXT& data) noexcept
{
    const std::uint64_t index = m_total.fetch_add(1u, std::memory_order_relaxed);
    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) m_errors.fetch_add(1u, std::memory_order_relaxed);
    SDiagnostic discarded;
    SDiagnostic& row = (index < m_records.size()) ? m_records[static_cast<std::size_t>(index)] : discarded;
    row.severity = severity;
    row.type = type;
    row.id = data.messageIdNumber;
    bool invalid{};
    const bool name_truncated = copy_diagnostic(row.name, data.pMessageIdName, invalid);
    const bool text_truncated = copy_diagnostic(row.text, data.pMessage, invalid);
    if (invalid) m_invalid_text.fetch_add(1u, std::memory_order_relaxed);
    if (name_truncated || text_truncated) m_truncated.fetch_add(1u, std::memory_order_relaxed);
    if (index >= m_records.size()) m_dropped.fetch_add(1u, std::memory_order_relaxed);
    else m_record_ready[index].store(true, std::memory_order_release);
}

bool CInstance::snapshot_diagnostics(const void* const context, SDiagnosticSnapshot& output) noexcept
{
    const auto& instance = *static_cast<const CInstance*>(context);
    SDiagnosticSnapshot snapshot;
    snapshot.total = instance.m_total.load(std::memory_order_acquire);
    snapshot.errors = instance.m_errors.load();
    snapshot.truncated = instance.m_truncated.load();
    snapshot.dropped = instance.m_dropped.load();
    snapshot.invalid_text = instance.m_invalid_text.load();
    for (std::size_t i = 0u; (i < snapshot.total) && (i < instance.m_records.size()); ++i)
    {
        if (!instance.m_record_ready[i].load(std::memory_order_acquire)) ++snapshot.pending;
        else if (!snapshot.records.push_back(instance.m_records[i]))
        {
            return false;
        }
    }
    output = std::move(snapshot);
    return true;
}

VKAPI_ATTR VkBool32 VKAPI_CALL CInstance::diagnostic(const VkDebugUtilsMessageSeverityFlagBitsEXT severity,
    const VkDebugUtilsMessageTypeFlagsEXT type, const VkDebugUtilsMessengerCallbackDataEXT* const data, void* const user) noexcept
{
    if (data && user) static_cast<CInstance*>(user)->record(severity, type, *data);
    return VK_FALSE;
}

bool CInstance::diagnostics_complete() const noexcept
{
    return !m_errors.load() && !m_dropped.load() && !m_truncated.load() && !m_invalid_text.load();
}

bool CInstance::retire() noexcept
{
    if (m_messenger)
    {
        m_destroy_messenger(m_access.instance, m_messenger, nullptr);
        m_messenger = {};
    }
    if (m_access.instance)
    {
        m_destroy(m_access.instance, nullptr);
        m_access = {};
        MV_LOG(info, "Vulkan destroyed instance owner {}", platform::threading::query_current_thread_id().value());
    }
    const std::uint64_t count = m_total.load();
    m_observed.diagnostic_count = count;
    m_observed.errors = m_errors.load();
    m_observed.truncated = m_truncated.load();
    m_observed.dropped = m_dropped.load();
    m_observed.invalid_text = m_invalid_text.load();
    for (std::size_t i = 0u; (i < count) && (i < m_records.size()); ++i)
    {
        const SDiagnostic& row = m_records[i];
        MV_LOG_RICH(info, "Vulkan diagnostic severity %u type %u id %d %s %s", static_cast<unsigned>(row.severity), row.type,
            row.id, row.name, row.text);
    }
    MV_LOG(info, "Vulkan diagnostics total {} errors {} dropped {} truncated {}", count, m_errors.load(), m_dropped.load(), m_truncated.load());
    if (m_observed.invalid_text) MV_LOG(info, "Vulkan diagnostics with invalid native text {}", m_observed.invalid_text);
    if (m_library.handle)
    {
        if (!m_loader.unload(m_library.handle))
        {
            return false;
        }
        m_library.handle = nullptr;
        MV_LOG_RICH(info, "Vulkan unloaded %s owner %llu", m_observed.library_name,
            static_cast<unsigned long long>(platform::threading::query_current_thread_id().value()));
    }
    if (count < m_records.size()) (void)m_records.resize(static_cast<std::size_t>(count));
    m_observed.retired_diagnostics = std::move(m_records);
    return true;
}

}   //  namespace rendering::vulkan
