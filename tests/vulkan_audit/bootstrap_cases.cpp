
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    bootstrap_cases.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    06 Dec 26
//
//  Exercise the owner against scope-checked Vulkan functions and configuration outcomes.

#include "tests/vulkan_audit/controlled.hpp"
#include "tests/support/test_allocator.hpp"
#include "tests/support/test_scopes.hpp"
#include "tests/environment/test_environment.hpp"
#include "tests/rendering_workers/shader_probe.hpp"
#include <thread>
#if MV_PLATFORM_WINDOWS
#include "platform/windows_include.hpp"
#else
#include <dlfcn.h>
#endif

namespace vulkan_tests
{

static SDriver state;
static const char* omitted_extension{};
static bool enabled_surface{}, enabled_win32{}, enabled_xcb{}, enabled_capabilities{};
static std::uint32_t enabled_count{};
static bool dependency_load_error{};
static const VkLayerProperties* layer_row{};
static const VkExtensionProperties* global_row{};
static const VkExtensionProperties* provider_row{};
static bool invalid_loader_path{};
SDriver& driver() noexcept { return state; }

static bool vulkan_resident() noexcept
{
#if MV_PLATFORM_WINDOWS
    return GetModuleHandleW(L"vulkan-1.dll") != nullptr;
#else
    void* const handle = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_NOLOAD);
    if (!handle) return false;
    dlclose(handle);
    return true;
#endif
}

static VKAPI_ATTR VkResult VKAPI_CALL version(std::uint32_t* const value)
{
    *value = state.api;
    return state.bad_result ? VK_ERROR_INITIALIZATION_FAILED : VK_SUCCESS;
}

static VKAPI_ATTR VkResult VKAPI_CALL layers(std::uint32_t* const count, VkLayerProperties* const entries)
{
    *count = state.layer ? 1u : 0u;
    if (entries && *count)
    {
        entries[0] = {};
        std::memcpy(entries[0].layerName, "VK_LAYER_KHRONOS_validation", sizeof("VK_LAYER_KHRONOS_validation"));
        if (layer_row) entries[0] = *layer_row;
    }
    return VK_SUCCESS;
}

static VKAPI_ATTR VkResult VKAPI_CALL extensions(const char* const layer, std::uint32_t* const count,
    VkExtensionProperties* const entries)
{
    const std::uint32_t capacity = *count;
    *count = 0u;
    const auto add = [&](const char* const name)
    {
        if (omitted_extension && (std::strcmp(omitted_extension, name) == 0))
        {
            return;
        }
        if (entries && (*count < capacity))
        {
            entries[*count] = {};
            std::memcpy(entries[*count].extensionName, name, (std::strlen(name) + 1u));
        }
        ++*count;
    };
    if (!layer)
    {
        if (state.dependencies)
        {
            add(VK_KHR_SURFACE_EXTENSION_NAME);
            add("VK_KHR_win32_surface");
            add("VK_KHR_xcb_surface");
            add(VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME);
        }
        if (state.khr) add(VK_KHR_SURFACE_MAINTENANCE_1_EXTENSION_NAME);
        if (state.ext) add(VK_EXT_SURFACE_MAINTENANCE_1_EXTENSION_NAME);
    }
    if ((layer != nullptr) == state.layer_only)
    {
        if (state.debug) add(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        if (state.settings) add(VK_EXT_LAYER_SETTINGS_EXTENSION_NAME);
    }
    const VkExtensionProperties* const extra = layer ? provider_row : global_row;
    if (extra)
    {
        if (entries && (*count < capacity)) entries[*count] = *extra;
        ++*count;
    }
    return (entries && (*count > capacity)) ? VK_INCOMPLETE : VK_SUCCESS;
}

static VKAPI_ATTR VkResult VKAPI_CALL create(const VkInstanceCreateInfo* const info, const VkAllocationCallbacks* const,
    VkInstance* const instance)
{
    ++state.creates;
    enabled_count = info->enabledExtensionCount;
    enabled_surface = enabled_win32 = enabled_xcb = enabled_capabilities = false;
    state.enabled_khr = state.enabled_ext = false;
    state.requested = info->pApplicationInfo->apiVersion;
    state.has_layer = info->enabledLayerCount == 1u;
    for (std::uint32_t i = 0u; i < info->enabledExtensionCount; ++i)
    {
        const char* const name = info->ppEnabledExtensionNames[i];
        if (std::strcmp(name, VK_KHR_SURFACE_EXTENSION_NAME) == 0) enabled_surface = true;
        if (std::strcmp(name, "VK_KHR_win32_surface") == 0) enabled_win32 = true;
        if (std::strcmp(name, "VK_KHR_xcb_surface") == 0) enabled_xcb = true;
        if (std::strcmp(name, VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME) == 0) enabled_capabilities = true;
        if (std::strcmp(name, VK_KHR_SURFACE_MAINTENANCE_1_EXTENSION_NAME) == 0) state.enabled_khr = true;
        if (std::strcmp(name, VK_EXT_SURFACE_MAINTENANCE_1_EXTENSION_NAME) == 0) state.enabled_ext = true;
        if (std::strcmp(name, VK_EXT_DEBUG_UTILS_EXTENSION_NAME) == 0) state.enabled_debug = true;
        if (std::strcmp(name, VK_EXT_LAYER_SETTINGS_EXTENSION_NAME) == 0) state.enabled_settings = true;
    }
    const auto* next = static_cast<const VkBaseInStructure*>(info->pNext);
    while (next)
    {
        if (next->sType == VK_STRUCTURE_TYPE_LAYER_SETTINGS_CREATE_INFO_EXT)
        {
            const auto* const config = reinterpret_cast<const VkLayerSettingsCreateInfoEXT*>(next);
            const VkLayerSettingEXT& setting = config->pSettings[0];
            state.sync = (config->settingCount == 1u) && (setting.valueCount == 1u) &&
                (std::strcmp(setting.pLayerName, "VK_LAYER_KHRONOS_validation") == 0) &&
                (std::strcmp(setting.pSettingName, "validate_sync") == 0) && (setting.type == VK_LAYER_SETTING_TYPE_BOOL32_EXT) &&
                (*static_cast<const VkBool32*>(setting.pValues) == VK_TRUE);
        }
        if (next->sType == VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT)
        {
            const auto* const debug = reinterpret_cast<const VkDebugUtilsMessengerCreateInfoEXT*>(next);
            state.callback = debug->pfnUserCallback;
            state.callback_data = debug->pUserData;
        }
        next = next->pNext;
    }
    if (state.creation_failure)
    {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    state.scope_error |= state.live != 0u;
    ++state.live;
    *instance = reinterpret_cast<VkInstance>(&state);
    return VK_SUCCESS;
}

static VKAPI_ATTR void VKAPI_CALL destroy(const VkInstance instance, const VkAllocationCallbacks* const)
{
    state.scope_error |= (instance != reinterpret_cast<VkInstance>(&state)) || (state.live != 1u) ||
        (state.messengers != state.destroyed_messengers);
    --state.live;
    ++state.destroys;
}

static VKAPI_ATTR VkResult VKAPI_CALL messenger(const VkInstance, const VkDebugUtilsMessengerCreateInfoEXT* const info,
    const VkAllocationCallbacks* const, VkDebugUtilsMessengerEXT* const handle)
{
    if (state.messenger_failure)
    {
        return VK_ERROR_OUT_OF_HOST_MEMORY;
    }
    state.scope_error |= (info->pfnUserCallback != state.callback) || (info->pUserData != state.callback_data);
    ++state.messengers;
    *handle = (VkDebugUtilsMessengerEXT)(std::uintptr_t{1});
    return VK_SUCCESS;
}

static VKAPI_ATTR void VKAPI_CALL destroy_messenger(const VkInstance, const VkDebugUtilsMessengerEXT,
    const VkAllocationCallbacks* const)
{
    ++state.destroyed_messengers;
}

static VKAPI_ATTR VkResult VKAPI_CALL enumerate_devices(const VkInstance instance, std::uint32_t* const count,
    VkPhysicalDevice* const devices)
{
    if (state.during_query) state.during_query(state.query_context);
    if ((instance != reinterpret_cast<VkInstance>(&state)) || !state.live || devices)
    {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    *count = 0u;
    return VK_SUCCESS;
}

static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL resolve(const VkInstance instance, const char* const name)
{
    if (std::strcmp(name, state.missing) == 0)
    {
        return nullptr;
    }
    struct SProc { const char* name; bool global; PFN_vkVoidFunction function; };
    const SProc functions[] = {
        { "vkEnumerateInstanceVersion", true, state.version_entry ? reinterpret_cast<PFN_vkVoidFunction>(&version) : nullptr },
        { "vkEnumerateInstanceLayerProperties", true, reinterpret_cast<PFN_vkVoidFunction>(&layers) },
        { "vkEnumerateInstanceExtensionProperties", true, reinterpret_cast<PFN_vkVoidFunction>(&extensions) },
        { "vkCreateInstance", true, reinterpret_cast<PFN_vkVoidFunction>(&create) },
        { "vkDestroyInstance", false, reinterpret_cast<PFN_vkVoidFunction>(&destroy) },
        { "vkEnumeratePhysicalDevices", false, reinterpret_cast<PFN_vkVoidFunction>(&enumerate_devices) },
        { "vkCreateDebugUtilsMessengerEXT", false, reinterpret_cast<PFN_vkVoidFunction>(&messenger) },
        { "vkDestroyDebugUtilsMessengerEXT", false, reinterpret_cast<PFN_vkVoidFunction>(&destroy_messenger) }
    };
    for (const SProc& entry : functions)
    {
        if (std::strcmp(name, entry.name) != 0) continue;
        if (entry.global == (instance == nullptr))
        {
            if (state.supplementary && (std::strcmp(name, "vkEnumeratePhysicalDevices") == 0))
            {
                return state.supplementary(instance, name);
            }
            return entry.function;
        }
        state.scope_error = true;
    }
    return (instance && state.supplementary) ? state.supplementary(instance, name) : nullptr;
}

static EOutcome open(SLibrary& library) noexcept
{
    ++state.opens;
    if (dependency_load_error)
    {
        constexpr char error[] = "unresolved loader dependency";
        std::memcpy(library.error, error, sizeof(error));
        return EOutcome::native_load_error;
    }
    if (!state.available)
    {
        return EOutcome::unavailable_runtime;
    }
    library.handle = reinterpret_cast<platform::module::NativeHandle>(&state);
    if (invalid_loader_path) std::memset(library.resolved, 'P', sizeof(library.resolved));
    library.resolve = (std::strcmp(state.missing, "vkGetInstanceProcAddr") == 0) ? nullptr : &resolve;
    library.emergency_destroy = (std::strcmp(state.missing, "loader destroy trampoline") == 0) ? nullptr : &destroy;
    return EOutcome::success;
}

static bool unload(const platform::module::NativeHandle handle) noexcept
{
    ++state.unloads;
    return handle == reinterpret_cast<platform::module::NativeHandle>(&state);
}

SLoader loader(const ESurfaceBackend backend) noexcept { return { &open, &unload, backend }; }

static SMessage complete(tests::TTestContext& test, COwnerPeer& owner)
{
    SMessage result;
    for (unsigned i = 0u; i < 40u; ++i)
    {
        if (owner.take_result(result))
        {
            std::cout << "control " << static_cast<unsigned>(result.control) << " outcome " << static_cast<unsigned>(result.outcome)
                << " generation " << result.generation << " previous " << result.previous << " retired " << static_cast<unsigned>(result.old_retired)
                << " opens " << state.opens << " creates " << state.creates << " destroys " << state.destroys
                << " unloads " << state.unloads << '\n';
            return result;
        }
        bool more{};
        TEST_EXPECT(test, owner.service_local(more));
    }
    TEST_EXPECT(test, false);
    return result;
}

static SMessage control(tests::TTestContext& test, COwnerPeer& owner, const EControl op, const SConfig config = {},
    const std::uint64_t generation = 0u)
{
    TEST_EXPECT(test, owner.begin(op, generation, config) == EOutcome::success);
    return complete(test, owner);
}

static std::uint64_t presentation_cases(tests::TTestContext& test, COwnerPeer& owner, const bool win32)
{
    const SConfig presentation{ EProfile::presentation };
    state.khr = state.ext = true;
    state.missing = "vkCreateInstance";
    TEST_EXPECT(test, control(test, owner, EControl::ensure, presentation).outcome == EOutcome::missing_entrypoint);
    TEST_EXPECT(test, !state.live && !owner.context_status().generation);
    state.missing = "";
    state.enabled_debug = false;
    const SMessage first = control(test, owner, EControl::ensure);
    TEST_EXPECT(test, first.generation && (first.outcome == EOutcome::success) && !state.has_layer && !state.enabled_debug);
    TEST_EXPECT(test, !enabled_count);
    TEST_EXPECT(test, (owner.last_probe()->loader_api == state.api) && (state.requested == VK_API_VERSION_1_3));
    TEST_EXPECT(test, control(test, owner, EControl::ensure).generation == first.generation);
    TEST_EXPECT(test, control(test, owner, EControl::ensure, presentation).outcome == EOutcome::transition_required);
    const unsigned creates = state.creates;
    const char* const native_name = win32 ? "VK_KHR_win32_surface" : "VK_KHR_xcb_surface";
    for (const char* const name : { VK_KHR_SURFACE_EXTENSION_NAME, native_name, VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME })
    {
        omitted_extension = name;
        const SMessage failed = control(test, owner, EControl::transition, presentation, first.generation);
        TEST_EXPECT(test, (failed.outcome == EOutcome::missing_extension) && !failed.old_retired);
        const SObservations* const probe = owner.last_probe();
        TEST_EXPECT(test, probe && probe->missing && (std::strcmp(probe->missing, name) == 0));
        TEST_EXPECT(test, owner.context_status().generation == first.generation);
    }
    omitted_extension = nullptr;
    state.khr = state.ext = false;
    TEST_EXPECT(test, control(test, owner, EControl::transition, presentation, first.generation).outcome == EOutcome::missing_extension);
    TEST_EXPECT(test, (state.creates == creates) && (owner.context_status().generation == first.generation));
    std::uint64_t generation = first.generation;
    for (unsigned mask = 1u; mask < 4u; ++mask)
    {
        state.khr = (mask & 1u) != 0u;
        state.ext = (mask & 2u) != 0u;
        const SMessage result = control(test, owner, EControl::transition, presentation, generation);
        TEST_EXPECT(test, (result.outcome == EOutcome::success) && (result.generation > generation) && result.old_retired);
        TEST_EXPECT(test, (state.khr == state.enabled_khr) && (state.ext == state.enabled_ext));
        TEST_EXPECT(test, enabled_surface && enabled_capabilities && (enabled_win32 == win32) && (enabled_xcb == !win32));
        TEST_EXPECT(test, enabled_count == (3u + state.khr + state.ext));
        generation = result.generation;
        const unsigned before = state.creates;
        const SMessage reused = control(test, owner, EControl::ensure);
        TEST_EXPECT(test, (reused.outcome == EOutcome::success) && (reused.config.profile == EProfile::presentation) &&
            (reused.generation == generation) && (before == state.creates));
    }
    TEST_EXPECT(test, control(test, owner, EControl::retire, {}, first.generation).outcome == EOutcome::stale_generation);
    return generation;
}

void bootstrap_cases(tests::TTestContext& test)
{
    const SLoader native = loader();
    const SConfig presentation{ EProfile::presentation }, validation{ EProfile::core, EDiagnostics::required };
    const SConfig synch{ EProfile::core, EDiagnostics::synchronisation };
    COwnerPeer owner{ native };
    TEST_EXPECT(test, !vulkan_resident());
    TEST_EXPECT(test, !owner.context_status().generation && !state.opens);
    TEST_EXPECT(test, control(test, owner, EControl::status).outcome == EOutcome::success && !state.opens);
    TEST_EXPECT(test, rendering::shader_compiler::initialise_compiler());
    TEST_EXPECT(test, render_worker_tests::compile_pixel_shader() && !state.opens && !vulkan_resident());
    TEST_EXPECT(test, control(test, owner, EControl::ensure, { static_cast<EProfile>(55u) }).outcome == EOutcome::invalid_configuration);
    state.available = false;
    TEST_EXPECT(test, control(test, owner, EControl::ensure).outcome == EOutcome::unavailable_runtime);
    state.available = true;
    dependency_load_error = true;
    TEST_EXPECT(test, control(test, owner, EControl::ensure).outcome == EOutcome::native_load_error);
    TEST_EXPECT(test, std::strcmp(owner.last_probe()->native_error, "unresolved loader dependency") == 0);
    dependency_load_error = false;
    for (const char* const name : { "vkGetInstanceProcAddr", "loader destroy trampoline", "vkCreateInstance", "vkEnumerateInstanceLayerProperties",
        "vkEnumerateInstanceExtensionProperties", "vkDestroyInstance", "vkEnumeratePhysicalDevices",
        "vkCreateDebugUtilsMessengerEXT", "vkDestroyDebugUtilsMessengerEXT" })
    {
        state.missing = name;
        TEST_EXPECT(test, control(test, owner, EControl::ensure, validation).outcome == EOutcome::missing_entrypoint);
        TEST_EXPECT(test, !state.live && !owner.context_status().generation);
    }
    state.missing = "";
    state.version_entry = false;
    TEST_EXPECT(test, control(test, owner, EControl::ensure).outcome == EOutcome::unsupported_api);
    TEST_EXPECT(test, owner.last_probe()->loader_api == VK_API_VERSION_1_0);
    state.version_entry = true;
    state.api = VK_MAKE_API_VERSION(1, 1, 3, 0);
    TEST_EXPECT(test, control(test, owner, EControl::ensure).outcome == EOutcome::unsupported_api);
    state.api = VK_API_VERSION_1_0;
    TEST_EXPECT(test, control(test, owner, EControl::ensure).outcome == EOutcome::unsupported_api);
    state.api = VK_MAKE_API_VERSION(0, 1, 4, 321);
    state.bad_result = true;
    TEST_EXPECT(test, control(test, owner, EControl::ensure).outcome == EOutcome::query_failed);
    state.bad_result = false;
    state.layer = false;
    TEST_EXPECT(test, control(test, owner, EControl::ensure, validation).outcome == EOutcome::tool_unavailable);
    state.layer = true;
    state.debug = false;
    TEST_EXPECT(test, control(test, owner, EControl::ensure, validation).outcome == EOutcome::tool_unavailable);
    state.debug = true;
    state.settings = false;
    TEST_EXPECT(test, control(test, owner, EControl::ensure, synch).outcome == EOutcome::tool_unavailable);
    state.settings = true;
    state.messenger_failure = true;
    TEST_EXPECT(test, control(test, owner, EControl::ensure, validation).outcome == EOutcome::creation_failed && !state.live);
    state.messenger_failure = false;
#if MV_PLATFORM_WINDOWS
    TEST_EXPECT(test, native_loader().backend == ESurfaceBackend::win32);
#elif MV_PLATFORM_LINUX
    TEST_EXPECT(test, native_loader().backend == ESurfaceBackend::xcb);
#endif
    {
        const SLoader xcb = loader(ESurfaceBackend::xcb);
        COwnerPeer linux_owner{ xcb };
        const std::uint64_t current = presentation_cases(test, linux_owner, false);
        TEST_EXPECT(test, control(test, linux_owner, EControl::retire, {}, current).outcome == EOutcome::success);
    }
    std::uint64_t generation = presentation_cases(test, owner, true);
    state.layer_only = true;
    state.api = VK_MAKE_API_VERSION(0, 1, 1, 120);
    const SMessage synced = control(test, owner, EControl::transition, synch, generation);
    TEST_EXPECT(test, (synced.outcome == EOutcome::success) && state.sync && state.enabled_settings && (state.requested == VK_API_VERSION_1_1));
    TEST_EXPECT(test, owner.last_probe()->validation.size() == 2u);
    TEST_EXPECT(test, control(test, owner, EControl::ensure).outcome == EOutcome::transition_required);
    TEST_EXPECT(test, owner.begin(EControl::transition, synced.generation, {}) == EOutcome::success);
    TEST_EXPECT(test, owner.begin(EControl::ensure, 0u, {}) == EOutcome::busy);
    owner.cancel();
    TEST_EXPECT(test, (complete(test, owner).outcome == EOutcome::cancelled) && (owner.context_status().generation == synced.generation));
    state.creation_failure = true;
    const SMessage failed = control(test, owner, EControl::transition, {}, synced.generation);
    TEST_EXPECT(test, (failed.outcome == EOutcome::creation_failed) && failed.old_retired && !failed.generation && !state.live);
    state.creation_failure = false;
    generation = control(test, owner, EControl::ensure).generation;
    TEST_EXPECT(test, generation > synced.generation);
    TEST_EXPECT(test, control(test, owner, EControl::retire, {}, generation).outcome == EOutcome::success);
    const unsigned created_before = state.creates;
    TEST_EXPECT(test, owner.begin(EControl::ensure, 0u, {}) == EOutcome::success);
    for (unsigned step = 0u; (step < 32u) && (state.creates == created_before); ++step)
    {
        bool more{};
        TEST_EXPECT(test, owner.service_local(more));
    }
    TEST_EXPECT(test, (state.creates == (created_before + 1u)) && (state.live == 1u));
    owner.cancel();
    TEST_EXPECT(test, (complete(test, owner).outcome == EOutcome::cancelled) && !state.live);
    generation = control(test, owner, EControl::ensure, validation).generation;
    TEST_EXPECT(test, generation && state.callback);
    char long_text[2052];
    std::memset(long_text, 'x', sizeof(long_text));
    long_text[2051] = 0;
    std::atomic<unsigned> unexpected{};
    const auto diagnostic = [&]
    {
        VkDebugUtilsMessengerCallbackDataEXT data{ VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CALLBACK_DATA_EXT };
        data.pMessage = long_text;
        data.messageIdNumber = 87;
        data.pMessageIdName = "diagnostic-pressure";
        for (unsigned i = 0u; i < 130u; ++i)
        {
            if (state.callback(VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT, VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT,
                &data, state.callback_data) != VK_FALSE) ++unexpected;
        }
    };
    std::thread first_callback{ diagnostic };
    diagnostic();
    first_callback.join();
    TEST_EXPECT(test, !unexpected.load());
    TEST_EXPECT(test, control(test, owner, EControl::retire, {}, generation).outcome == EOutcome::cleanup_failed);
    const SObservations& captured = *owner.last_probe();
    TEST_EXPECT(test, (captured.diagnostic_count == 260u) && (captured.truncated == 260u) &&
        (captured.errors == 260u) && (captured.dropped == 4u));
    TEST_EXPECT(test, (captured.retired_diagnostics.size() == 256u) && (captured.retired_diagnostics[255].id == 87) &&
        (std::strlen(captured.retired_diagnostics[255].text) == 2048u));
    generation = control(test, owner, EControl::ensure, validation).generation;
    VkDebugUtilsMessengerCallbackDataEXT invalid{ VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CALLBACK_DATA_EXT };
    invalid.pMessageIdName = "\xc0\x80";
    invalid.pMessage = "\xed\xa0\x80";
    TEST_EXPECT(test, generation && (state.callback(VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT,
        VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT, &invalid, state.callback_data) == VK_FALSE));
    TEST_EXPECT(test, control(test, owner, EControl::retire, {}, generation).outcome == EOutcome::cleanup_failed);
    const SObservations& malformed = *owner.last_probe();
    TEST_EXPECT(test, (malformed.invalid_text == 1u) && !malformed.errors && !malformed.truncated &&
        (malformed.retired_diagnostics.size() == 1u));
    TEST_EXPECT(test, (std::strcmp(malformed.retired_diagnostics[0].name, "[invalid native UTF-8]") == 0) &&
        (std::strcmp(malformed.retired_diagnostics[0].text, "[invalid native UTF-8]") == 0));
    const SLoader unsupported = loader(ESurfaceBackend::none);
    COwnerPeer headless{ unsupported };
    const unsigned before_unsupported = state.opens;
    TEST_EXPECT(test, control(test, headless, EControl::ensure, presentation).outcome == EOutcome::unsupported_backend);
    TEST_EXPECT(test, state.opens == before_unsupported);
    state.dependencies = state.khr = state.ext = false;
    const SMessage core = control(test, headless, EControl::ensure);
    TEST_EXPECT(test, (core.outcome == EOutcome::success) && core.generation && !enabled_count);
    TEST_EXPECT(test, control(test, headless, EControl::retire, {}, core.generation).outcome == EOutcome::success);
    state.dependencies = state.khr = state.ext = true;
    TEST_EXPECT(test, !state.scope_error && !state.live && ((state.opens - 2u) == state.unloads));

    // Admit under a different context from peer construction and retirement.
    tests::TAllocationFailureFixture requests;
    memory::CMemoryAllocator allocator{ &requests, &tests::allocate_with_failure, &tests::deallocate_test_memory };
    memory::CMemoryContext context{ allocator };
    SLoader controlled = loader();
    {
        COwnerPeer retry{ controlled };
        const unsigned opens = state.opens;
        requests.fail_on = 0u;
        {
            const tests::TMemoryContextScope scope{ &context };
            TEST_EXPECT(test, retry.begin(EControl::ensure, 0u, {}) == EOutcome::success);
        }
        TEST_EXPECT(test, (complete(test, retry).outcome == EOutcome::allocation_failed) &&
            requests.failed && context.is_attribution_empty() && (state.opens == opens));

        memory::SMemoryAttribution retained;
        for (const bool candidate : { true, false })
        {
            const unsigned creates = state.creates;
            const unsigned destroys = state.destroys;
            const unsigned unloads = state.unloads;
            controlled.unload = [](const platform::module::NativeHandle) noexcept { return false; };
            state.messenger_failure = candidate;
            {
                const tests::TMemoryContextScope scope{ &context };
                TEST_EXPECT(test, retry.begin(EControl::ensure, 0u, validation) == EOutcome::success);
            }
            const std::size_t alignment = context.condition_alignment(memory::t_default_align<CInstance>());
            const std::size_t bytes = context.condition_bytes(alignment, sizeof(CInstance));
            TEST_EXPECT(test, (context.get_live_allocation_count() == (retained.allocation_count + 1u)) &&
                (context.get_live_allocated_bytes() == (retained.allocation_size + bytes)));
            if (!candidate)
            {
                const SMessage active = complete(test, retry);
                TEST_EXPECT(test, active.generation && state.live && state.callback_data);
                VkDebugUtilsMessengerCallbackDataEXT warning{ VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CALLBACK_DATA_EXT };
                warning.pMessage = "retained through unload retry";
                TEST_EXPECT(test, state.callback(VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT,
                    VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT, &warning, state.callback_data) == VK_FALSE);
                TEST_EXPECT(test, retry.begin(EControl::retire, active.generation, {}) == EOutcome::success);
            }
            bool more{}, failed_unload{};
            for (unsigned step = 0u; !failed_unload && (step < 32u); ++step)
            {
                failed_unload = !retry.service_local(more);
            }
            SMessage premature;
            TEST_EXPECT(test, failed_unload && retry.pending() && !retry.take_result(premature) &&
                !context.is_attribution_empty() && !state.live && (state.destroys == (destroys + 1u)));
            controlled.unload = &unload;
            state.messenger_failure = false;
            const SMessage settled = complete(test, retry);
            TEST_EXPECT(test, (settled.outcome == (candidate ? EOutcome::creation_failed : EOutcome::success)) &&
                !settled.generation && !retry.pending() && (state.creates == (creates + 1u)) &&
                (state.destroys == (destroys + 1u)) && (state.unloads == (unloads + 1u)) && !state.scope_error);
            const SObservations* const probe = retry.last_probe();
            TEST_EXPECT(test, probe && (probe->validation.size() == 2u));
            if (!probe) return;
            TEST_EXPECT(test, probe->retired_diagnostics.size() == (candidate ? 0u : 1u));
            // The last probe can retain diagnostic capacity even with no recorded messages.
            retained = probe->retired_diagnostics.memory_attribution();
            TEST_EXPECT(test, (retained.source == &context) &&
                (context.get_live_allocation_count() == retained.allocation_count) &&
                (context.get_live_allocated_bytes() == retained.allocation_size));
        }
    }
    TEST_EXPECT(test, context.is_attribution_empty());
}

void native_text_preflight(tests::TTestContext& test, COwnerPeer& owner, CPrepPeer& prep)
{
    const SConfig validation{ EProfile::core, EDiagnostics::required };
    const std::uint64_t generation = owner.context_status().generation;
    const auto query = [](void*, const SAccess& access) noexcept
    {
        std::uint32_t count{};
        return access.enumerate(access.instance, &count, nullptr) == VK_SUCCESS;
    };
    const auto reject = [&](const char* const field)
    {
        const unsigned opens = state.opens;
        const unsigned unloads = state.unloads;
        const SMessage result = control(test, owner, EControl::transition, validation, generation);
        TEST_EXPECT(test, (result.outcome == EOutcome::query_failed) && (result.previous == generation) &&
            (result.generation == generation) && !result.old_retired && (result.config.diagnostics == EDiagnostics::off));
        const SObservations& candidate = *owner.last_probe();
        TEST_EXPECT(test, candidate.missing && (std::strcmp(candidate.missing, field) == 0));
        TEST_EXPECT(test, (!layer_row || !candidate.layers.size()) && (!global_row || !candidate.global.size()) &&
            (!provider_row || !candidate.validation.size()));
        TEST_EXPECT(test, (state.opens == (opens + 1u)) && (state.unloads == (unloads + 1u)) &&
            (state.live == 1u) && (state.creates == 1u) && !state.destroys);
        TEST_EXPECT(test, prep.query(query, nullptr));
        std::cout << field << ", candidate unloaded, generation " << result.generation << " grant still callable\n";
    };
    constexpr char bad_layer[] = "invalid native text: VkLayerProperties.layerName";
    constexpr char bad_description[] = "invalid native text: VkLayerProperties.description";
    constexpr char bad_extension[] = "invalid native text: VkExtensionProperties.extensionName";
    VkLayerProperties layer{};
    layer_row = &layer;
    std::memset(layer.layerName, 'L', sizeof(layer.layerName));
    reject(bad_layer);
    layer.layerName[0] = '\0';
    reject(bad_layer);
    std::memcpy(layer.layerName, "\xc0\x80", 3u);
    reject(bad_layer);
    std::memcpy(layer.layerName, "VK_LAYER_KHRONOS_validation", sizeof("VK_LAYER_KHRONOS_validation"));
    std::memset(layer.description, 'D', sizeof(layer.description));
    reject(bad_description);
    std::memcpy(layer.description, "\xed\xa0\x80", 4u);
    reject(bad_description);
    layer_row = nullptr;

    VkExtensionProperties extension{};
    global_row = &extension;
    std::memset(extension.extensionName, 'E', sizeof(extension.extensionName));
    reject(bad_extension);
    extension.extensionName[0] = '\0';
    reject(bad_extension);
    std::memcpy(extension.extensionName, "\xf4\x90\x80\x80", 5u);
    reject(bad_extension);
    global_row = nullptr;
    provider_row = &extension;
    std::memset(extension.extensionName, 'E', sizeof(extension.extensionName));
    reject(bad_extension);
    std::memcpy(extension.extensionName, "\xc2", 2u);
    reject(bad_extension);
    provider_row = nullptr;
    invalid_loader_path = true;
    reject("invalid native text: loader identity or diagnostic");
    invalid_loader_path = false;

    // A terminator in the final array byte is valid. Bytes after an earlier
    // terminator are unspecified and do not participate in UTF-8 validation.
    std::memset(layer.description, 'D', sizeof(layer.description));
    std::memcpy(layer.description + sizeof(layer.description) - 4u, "\xe2\x82\xac", 4u);
    std::memset(extension.extensionName, 'E', sizeof(extension.extensionName));
    std::memcpy(extension.extensionName + sizeof(extension.extensionName) - 5u, "\xf0\x9f\x8e\xa8", 5u);
    layer.layerName[sizeof("VK_LAYER_KHRONOS_validation")] = static_cast<char>(0xff);
    layer_row = &layer;
    global_row = provider_row = &extension;
    const SLoader functions = loader();
    CInstance candidate{ functions, validation };
    bool ready{};
    for (unsigned step = 0u; (step < 20u) && !ready; ++step)
    {
        TEST_EXPECT(test, candidate.probe(ready) == EOutcome::success);
    }
    const SObservations& accepted = candidate.observations();
    TEST_EXPECT(test, ready && (accepted.layers.size() == 1u) && accepted.global.size() && accepted.validation.size());
    TEST_EXPECT(test, (std::strcmp(accepted.layers[0].description, layer.description) == 0) &&
        (std::strcmp(accepted.global.last().extensionName, extension.extensionName) == 0) &&
        (std::strcmp(accepted.validation.last().extensionName, extension.extensionName) == 0));
    TEST_EXPECT(test, candidate.retire() && prep.query(query, nullptr));
    layer_row = nullptr;
    global_row = provider_row = nullptr;
}

}   //  namespace vulkan_tests

int run_vulkan_terminal_peer();

int run_vulkan_bootstrap(const char* const scenario)
{
    if (std::strcmp(scenario, "terminal-peer") == 0)
    {
        return run_vulkan_terminal_peer();
    }
    tests::TTestContext test;
    tests::TMemoryContextScope memory{ test_environment::rendering_memory_context() };
    if (std::strcmp(scenario, "bootstrap") == 0) vulkan_tests::bootstrap_cases(test);
    else vulkan_tests::lifetime_cases(test, scenario);
    return test.report("VulkanBootstrap");
}
