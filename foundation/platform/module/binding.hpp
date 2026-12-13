
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:   binding.hpp
//  Author: Ritchie Brannan
//  Date:   9 May 26
//
//  Requirements:
//  - Requires C++17 or later.
//  - No exceptions.
//
//  Native library operations. Callers own each acquired reference.
//
//  Note: get_modules_std_ext() returns the extension without any preceding '.'

#pragma once

#ifndef MODULE_BINDING_HPP_INCLUDED
#define MODULE_BINDING_HPP_INCLUDED

#include "platform/path/native_path.hpp"
#include "platform/platform_defines.hpp"
#include "containers/StringBuffers.hpp"
#include <cstdint>
#include <type_traits>

namespace platform::module
{

struct SNativeModule;
using NativeHandle = SNativeModule*;

struct SNativeError
{
    std::uint32_t code{};   // Win32 error, zero on POSIX.
    char text[1024]{};
};

const char* get_modules_std_ext() noexcept;

//  Append '.' and the native extension to a basename or logical path stem.
//  The destination is unchanged on failure; an existing suffix is not removed.
[[nodiscard]] bool make_module_filename(const char* const stem, CSimpleString& destination) noexcept;

//  Paths retain the normal platform dependency search. System names use
//  System32 on Windows and the versioned SONAME search on Linux.
[[nodiscard]] NativeHandle load(const platform::path::NativePath& path, SNativeError& error) noexcept;
[[nodiscard]] NativeHandle load_system(const native_char* const name, SNativeError& error) noexcept;
//  Clears the caller's handle only on success.
[[nodiscard]] bool unload(NativeHandle& handle, SNativeError& error) noexcept;

namespace detail
{
    using FProcedure = void(*)();
    [[nodiscard]] FProcedure lookup(const NativeHandle handle, const char* const name, SNativeError& error) noexcept;
    [[nodiscard]] FProcedure resident(const native_char* const path, const char* const name, SNativeError& error) noexcept;
}

template<typename T>
[[nodiscard]] T find_function(const NativeHandle handle, const char* const name, SNativeError& error) noexcept
{
    static_assert(std::is_pointer_v<T> && std::is_function_v<std::remove_pointer_t<T>>);
    return reinterpret_cast<T>(detail::lookup(handle, name, error));
}

//  Full deployed path. Retain the image for the process and balance the
//  temporary reference before returning a callable export.
template<typename T>
[[nodiscard]] T load_resident_function(const native_char* const path, const char* const name, SNativeError& error) noexcept
{
    static_assert(std::is_pointer_v<T> && std::is_function_v<std::remove_pointer_t<T>>);
    return reinterpret_cast<T>(detail::resident(path, name, error));
}

}   //  namespace platform::module

#endif  //  #ifndef MODULE_BINDING_HPP_INCLUDED
