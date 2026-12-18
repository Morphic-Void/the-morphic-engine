
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    fixture_io.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    23 Nov 26
//
//  Native file/environment access shared by lifecycle fixture component tests.

#pragma once

#include "foundation/platform/platform_defines.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace module_lifecycle_tests
{

[[nodiscard]] inline std::FILE* open_disposal_handoff(const char* const mode) noexcept
{
    constexpr char path[]{ "development/logical-roots/test-output/lifecycle-render-disposal.ids" };
#if MV_PLATFORM_WINDOWS
    std::FILE* file = nullptr;
    return (fopen_s(&file, path, mode) == 0) ? file : nullptr;
#else
    return std::fopen(path, mode);
#endif
}

template<std::size_t Size>
inline bool read_fixture_option(const char* const name, char (&value)[Size]) noexcept
{
    value[0] = '\0';
#if MV_PLATFORM_WINDOWS
    std::size_t required{};
    return (getenv_s(&required, value, Size, name) == 0) && (required != 0u);
#else
    const char* const selected = std::getenv(name);
    if (!selected) return false;
    const std::size_t length = std::strlen(selected);
    if (length >= Size) return false;
    std::memcpy(value, selected, (length + 1u));
    return true;
#endif
}

[[nodiscard]] inline bool select_case(const char* const value) noexcept
{
#if MV_PLATFORM_WINDOWS
    return _putenv_s("MORPHIC_LIFECYCLE_CASE", value) == 0;
#else
    return setenv("MORPHIC_LIFECYCLE_CASE", value, 1) == 0;
#endif
}

}   //  namespace module_lifecycle_tests
