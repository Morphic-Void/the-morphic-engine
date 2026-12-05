
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    module_identity.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    03 Nov 26
//
//  Exact identity of one installed module instance.

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

#include "framework/system/system_ids.hpp"

namespace modules
{

struct SModuleInstance { std::uint64_t value{ 0u }; };

inline constexpr std::size_t k_implementation_name_capacity = 128u;

[[nodiscard]] constexpr bool valid_implementation_name(const char* const name, const std::size_t length) noexcept
{
    if (!name || !length || (length >= k_implementation_name_capacity))
    {
        return false;
    }
    for (std::size_t i = 0u; i < length; ++i)
    {
        const char c = name[i];
        const bool alphanumeric = ((c >= 'a') && (c <= 'z')) || ((c >= 'A') && (c <= 'Z')) ||
            ((c >= '0') && (c <= '9'));
        if (!alphanumeric && ((i == 0u) || ((c != '.') && (c != '_') && (c != '-'))))
        {
            return false;
        }
    }
    return true;
}

struct SImplementationIdentity
{
    std::uint32_t size{ sizeof(SImplementationIdentity) };
    std::uint32_t version{ 1u };
    mount_point_ids::id_type role{};
    std::uint32_t name_length{};
    char name[k_implementation_name_capacity]{};
};

enum class EModuleSelection : std::uint32_t { role_default = 0u, exact };

struct SModuleSelector
{
    EModuleSelection kind{};
    std::uint32_t name_length{};
    mount_point_ids::id_type role{};
    char name[k_implementation_name_capacity]{};

    [[nodiscard]] static constexpr SModuleSelector by_role(const mount_point_ids::id_type selected) noexcept
    {
        SModuleSelector selector{};
        selector.role = selected;
        return selector;
    }

    [[nodiscard]] bool select_name(const char* const selected, const std::size_t length) noexcept
    {
        if (!valid_implementation_name(selected, length))
        {
            return false;
        }
        *this = {};
        kind = EModuleSelection::exact;
        name_length = static_cast<std::uint32_t>(length);
        std::memcpy(name, selected, length);
        return true;
    }
};

[[nodiscard]] inline bool valid_inline_name(const char (&name)[k_implementation_name_capacity],
    const std::uint32_t length) noexcept
{
    if (!valid_implementation_name(name, length))
    {
        return false;
    }
    for (std::size_t i = length; i < sizeof(name); ++i)
    {
        if (name[i] != 0) return false;
    }
    return true;
}

static_assert(std::is_standard_layout_v<SImplementationIdentity> && std::is_trivially_copyable_v<SImplementationIdentity>);
static_assert(sizeof(SImplementationIdentity) == 152u);
static_assert(offsetof(SImplementationIdentity, name) == 20u);
static_assert(std::is_standard_layout_v<SModuleSelector> && std::is_trivially_copyable_v<SModuleSelector>);
static_assert(sizeof(SModuleSelector) == 144u);
static_assert(offsetof(SModuleSelector, name) == 16u);

}   //  namespace modules
