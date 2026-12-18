
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    controlled.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    06 Dec 26
//
//  Controlled Vulkan dispatch seam shared by bootstrap and access-lifetime cases.

#pragma once

#include "rendering/runtime/vulkan/vulkan_peer.hpp"
#include "tests/support/test_context.hpp"

namespace vulkan_tests
{

using namespace rendering::vulkan;

struct SDriver
{
    bool available{ true }, version_entry{ true }, layer{ true }, debug{ true }, settings{ true }, dependencies{ true };
    bool creation_failure{}, messenger_failure{}, layer_only{}, khr{}, ext{}, scope_error{}, bad_result{};
    unsigned opens{}, unloads{}, creates{}, destroys{}, messengers{}, destroyed_messengers{}, live{};
    std::uint32_t api{ VK_API_VERSION_1_3 }, requested{};
    bool enabled_khr{}, enabled_ext{}, enabled_debug{}, enabled_settings{}, sync{}, has_layer{};
    const char* missing{ "" };
    PFN_vkDebugUtilsMessengerCallbackEXT callback{};
    void* callback_data{};
    void (*during_query)(void* const) noexcept{};
    void* query_context{};
    PFN_vkGetInstanceProcAddr supplementary{};
};

SDriver& driver() noexcept;
SLoader loader(const ESurfaceBackend backend = ESurfaceBackend::win32) noexcept;
void bootstrap_cases(tests::TTestContext& test);
void native_text_preflight(tests::TTestContext& test, COwnerPeer& owner, CPrepPeer& prep);
void lifetime_cases(tests::TTestContext& test, const char* const scenario);

}   //  namespace vulkan_tests

namespace audit_tests
{
bool native_window_pending(const rendering::vulkan::COwnerPeer& owner) noexcept;

struct SDeviceWindowBridge
{
    modules::CCommunication communication;
    void* context{};
    void (*step)(void* const, rendering::vulkan::COwnerPeer&, rendering::CPlatformDependency&){};
    void (*change)(void* const, const unsigned){};
    PFN_vkGetInstanceProcAddr surface{};
};
void device_window_cases(tests::TTestContext& test, const SDeviceWindowBridge& bridge, const unsigned scenario);
void pipeline_window_cases(tests::TTestContext& test, const SDeviceWindowBridge& bridge, const unsigned scenario);
}
