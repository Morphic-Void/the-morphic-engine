
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File: HostWait_test_cases.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date: 06 Nov 26
//
//  Aggregate owner wake races, publication adapters and anchored Host cadence.

#pragma once

#include "platform/platform_defines.hpp"
#include "tests/support/test_context.hpp"

void run_host_wait_tests(tests::TTestContext& ctx);
int run_owner_wait_native_tests(const char* const case_name);

#if MV_PLATFORM_LINUX
int poll_test_wakes(const int engine, const int device, const int timeout, bool& engine_ready, bool& device_ready) noexcept;
bool run_owner_wait_linux_tests(tests::TTestContext& ctx, const char* const case_name);
#endif
