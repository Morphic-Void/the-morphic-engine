
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    session_controlled.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    09 Dec 26
//
//  Controlled session dispatch shared by native-ledger and production-peer tests.

#pragma once

#include "rendering/runtime/vulkan/session/vulkan_session.hpp"
#include "tests/support/test_context.hpp"
#include "containers/TInstance.hpp"
#include "debug/service.hpp"
#include <string>

namespace session_tests
{
class COverrunLog
{
public:
    COverrunLog(tests::TTestContext& test, const char* const name);
    ~COverrunLog() noexcept;
    void expect(tests::TTestContext& test, const std::uint64_t session, const unsigned expected,
        const char* const marker_prefix = nullptr);
private:
    TInstance<debug_system::CDebugServiceState> m_service;
    std::string m_path, m_direct;
    bool m_installed{};
};
PFN_vkGetDeviceProcAddr controlled_native(tests::TTestContext& test, const PFN_vkGetDeviceProcAddr fallback) noexcept;
void control(const unsigned action) noexcept;
unsigned live() noexcept;
unsigned calls() noexcept;
unsigned presents() noexcept;
unsigned submits() noexcept;
unsigned draws() noexcept;
unsigned delayed_calls() noexcept;
bool mapped_queues(const std::uintptr_t graphics, const std::uintptr_t present) noexcept;
rendering::vulkan::SSessionSetup retained_setup(tests::TTestContext& test, const rendering::vulkan::SDeviceAccess& access) noexcept;
}
