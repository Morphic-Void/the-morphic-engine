
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    fixture_progress.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    05 Dec 26
//
//  Instance-qualified worker completion signals for the isolated lifecycle fixture Executive.

#pragma once

#include "framework/module/module_identity.hpp"
#include <cstdio>

namespace render_worker_tests
{

// Each process has an isolated working directory. The exact instance also
// distinguishes successive Rendering activations within the same process.
inline bool fixture_signal(const modules::SModuleInstance instance, const char* const label, const bool publish) noexcept
{
    char path[128]{};
    const int length = std::snprintf(path, sizeof(path), "development/logical-roots/test-output/worker-%llu-%s.ready",
        static_cast<unsigned long long>(instance.value), label);
    if ((length <= 0) || (static_cast<std::size_t>(length) >= sizeof(path)))
    {
        return false;
    }
    std::FILE* file = nullptr;
#if MV_PLATFORM_WINDOWS
    if (fopen_s(&file, path, (publish ? "wb" : "rb")) != 0)
    {
        return false;
    }
#else
    file = std::fopen(path, (publish ? "wb" : "rb"));
    if (!file) return false;
#endif
    const bool success = publish ? (std::fputc('1', file) == '1') : (std::fgetc(file) == '1');
    return (std::fclose(file) == 0) && success;
}

}   //  namespace render_worker_tests
