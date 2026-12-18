
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_instance.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    06 Dec 26
//
//  Rendering-owned Vulkan bootstrap, immutable instance access and diagnostic storage.

#pragma once

#include "containers/TPodVector.hpp"
#include "platform/module/binding.hpp"
#include "runtime/vulkan/vulkan_messages.hpp"
#include <atomic>

#define VK_NO_PROTOTYPES
#include <vulkan/vulkan_core.h>

namespace rendering::vulkan
{

//==============================================================================
//  Loader and instance access
//==============================================================================

struct SLibrary
{
    platform::module::NativeHandle handle{};
    PFN_vkGetInstanceProcAddr resolve{};
    // The loader's exported core trampoline provides emergency cleanup if a broken
    // implementation omits the instance-scoped destroy dispatch after creation.
    PFN_vkDestroyInstance emergency_destroy{};
    char requested[32]{}, resolved[1024]{}, error[1024]{};
};

enum class ESurfaceBackend : std::uint8_t { none, win32, xcb };

struct SLoader
{
    EOutcome (*open)(SLibrary&) noexcept;
    bool (*unload)(const platform::module::NativeHandle) noexcept;
    ESurfaceBackend backend{};
};
const SLoader& native_loader() noexcept;

// All borrowed fields are read-only for the duration of one access conversation.
struct SAccess
{
    VkInstance instance{};
    PFN_vkGetInstanceProcAddr resolve{};
    std::uint32_t api{};
    SConfig config;
    const struct SObservations* observations{};
    PFN_vkEnumeratePhysicalDevices enumerate{};
    const void* diagnostic_context{};
    bool (*diagnostics)(const void* const, struct SDiagnosticSnapshot&) noexcept{};
};

//==============================================================================
//  Diagnostics and instance observations
//==============================================================================

struct SDiagnostic
{
    VkDebugUtilsMessageSeverityFlagBitsEXT severity{};
    VkDebugUtilsMessageTypeFlagsEXT type{};
    std::int32_t id{};
    char name[128]{}, text[2049]{};
};

struct SDiagnosticSnapshot
{
    std::uint64_t total{}, errors{}, truncated{}, dropped{}, invalid_text{}, pending{};
    TPodVector<SDiagnostic> records;
};

struct SObservations
{
    std::uint32_t loader_api{}, requested_api{};
    std::uint32_t layer_attempts{}, global_attempts{}, validation_attempts{}, discovery_calls{};
    static constexpr std::uint32_t ceiling = VK_API_VERSION_1_3;
    TPodVector<VkLayerProperties> layers;
    TPodVector<VkExtensionProperties> global, validation;
    const char* enabled[7]{};
    std::uint32_t enabled_count{};
    VkResult result{ VK_SUCCESS };
    const char* missing{};
    char library_name[32]{}, library_path[1024]{}, native_error[1024]{};
    std::uint64_t diagnostic_count{}, errors{}, truncated{}, dropped{}, invalid_text{};
    TPodVector<SDiagnostic> retired_diagnostics;
};

//==============================================================================
//  Instance creation and retirement
//==============================================================================

class CInstance final
{
public:
    explicit CInstance(const SLoader& loader, const SConfig config) noexcept : m_loader{ loader }, m_config{ config } {}
    CInstance(const CInstance&) = delete;
    CInstance& operator=(const CInstance&) = delete;
    // Each probe step makes at most one inventory call. Ready permits commitment to drain.
    EOutcome probe(bool& ready) noexcept;
    EOutcome create() noexcept;
    bool retire() noexcept;
    const SAccess& access() const noexcept { return m_access; }
    const SObservations& observations() const noexcept { return m_observed; }
    void take_observations(SObservations& destination) noexcept { destination = std::move(m_observed); }
    bool diagnostics_complete() const noexcept;
    const SConfig& config() const noexcept { return m_config; }
private:
    static VKAPI_ATTR VkBool32 VKAPI_CALL diagnostic(const VkDebugUtilsMessageSeverityFlagBitsEXT severity,
        const VkDebugUtilsMessageTypeFlagsEXT type, const VkDebugUtilsMessengerCallbackDataEXT* const data, void* const user) noexcept;
    EOutcome configure() noexcept;
    EOutcome dispatch() noexcept;
    void record(const VkDebugUtilsMessageSeverityFlagBitsEXT severity, const VkDebugUtilsMessageTypeFlagsEXT type,
        const VkDebugUtilsMessengerCallbackDataEXT& data) noexcept;
    static bool snapshot_diagnostics(const void* const context, SDiagnosticSnapshot& output) noexcept;
    enum class EProbe { open, version, layers_count, layers_fill, global_count, global_fill, layer_count, layer_fill, configure, ready };
    const SLoader& m_loader;
    const SConfig m_config;
    EProbe m_phase{};
    std::uint32_t m_count{};
    unsigned m_retries{};
    SLibrary m_library;
    SAccess m_access;
    SObservations m_observed;
    PFN_vkEnumerateInstanceVersion m_version{};
    PFN_vkEnumerateInstanceLayerProperties m_layers{};
    PFN_vkEnumerateInstanceExtensionProperties m_extensions{};
    PFN_vkCreateInstance m_create{};
    PFN_vkDestroyInstance m_destroy{};
    VkDebugUtilsMessengerEXT m_messenger{};
    PFN_vkDestroyDebugUtilsMessengerEXT m_destroy_messenger{};
    TPodVector<SDiagnostic> m_records;
    std::atomic<bool> m_record_ready[256]{};
    std::atomic<std::uint64_t> m_total{}, m_errors{}, m_truncated{}, m_dropped{}, m_invalid_text{};
};

}   //  namespace rendering::vulkan
