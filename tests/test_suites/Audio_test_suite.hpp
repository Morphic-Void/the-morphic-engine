
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    Audio_test_suite.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    31 Oct 26

#pragma once
#include "platform/platform_defines.hpp"

int run_audio_tests();
#if MV_PLATFORM_LINUX
namespace tests { struct TTestContext; }
void pulse_wait_tests(tests::TTestContext& ctx);
int run_private_pulse_tests();
int run_private_alsa_tests();
#endif
