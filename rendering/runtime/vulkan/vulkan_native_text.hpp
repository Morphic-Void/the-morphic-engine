
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_native_text.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    06 Dec 26
//
//  Fixed native arrays must terminate and contain strict UTF-8 before use as text.

#pragma once

#include "text/utf8_string.hpp"
#include <cstring>

namespace rendering::vulkan
{

static inline bool native_utf8(const char* const text, const std::size_t size) noexcept
{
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

}   //  namespace rendering::vulkan
