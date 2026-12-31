
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    Audio_test_suite.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    31 Oct 26

#pragma once
#include "platform/platform_defines.hpp"
#include <cstdint>

namespace tests { struct TTestContext; }

int run_audio_tests();
int qualify_audio(const char* const route);
void audio_response_tests(tests::TTestContext& ctx);
#if MV_PLATFORM_LINUX
namespace audio { class CPulseOutput; }
std::uint64_t pulse_underflows(const audio::CPulseOutput& output);
void pulse_buffer(const audio::CPulseOutput& output, unsigned& target, unsigned& request);
unsigned alsa_preparations();
unsigned alsa_period();
void pulse_wait_tests(tests::TTestContext& ctx);
int run_private_pulse_tests();
int run_private_alsa_tests();
#endif
