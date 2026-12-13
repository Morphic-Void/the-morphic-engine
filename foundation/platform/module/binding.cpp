
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:   binding.cpp
//  Author: Ritchie Brannan
//  Date:   9 May 26
//
//  Requirements:
//  - Requires C++17 or later.
//  - No exceptions.
//
//  Module (DLL/SO/DYLIB) binding.

#include "platform/module/binding.hpp"
#include "platform/platform_defines.hpp"
#include <cstring>
#include <limits>
#include <utility>

#if MV_PLATFORM_WINDOWS
#include "platform/windows_include.hpp"
#else
#include <dlfcn.h>
#endif

namespace platform::module
{

const char* get_modules_std_ext() noexcept
{
#if MV_PLATFORM_WINDOWS
    static const char* k_ext = "dll";
#elif MV_PLATFORM_MAC_OS
    static const char* k_ext = "dylib";
#else
    static const char* k_ext = "so";
#endif

    return k_ext;
}

bool make_module_filename(const char* const stem, CSimpleString& destination) noexcept
{
    if ((stem == nullptr) || (*stem == '\0')) { return false; }
    const char* const extension = get_modules_std_ext();
    const std::size_t length = std::strlen(stem);
    const std::size_t suffix = std::strlen(extension);
    if (length > (std::numeric_limits<std::size_t>::max() - suffix - 2u)) { return false; }
    TPodVector<char> filename;
    if (!filename.resize(length + suffix + 2u)) { return false; }
    std::memcpy(filename.data(), stem, length);
    filename[length] = '.';
    std::memcpy(filename.data() + length + 1u, extension, suffix + 1u);
    CSimpleString result;
    if (!result.set(filename.data())) { return false; }
    destination = std::move(result);
    return true;
}

#if MV_PLATFORM_WINDOWS
static void capture_error(SNativeError& error, const DWORD code) noexcept
{
    error.code = code;
    wchar_t message[512]{};
    const DWORD length = FormatMessageW((FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS),
        nullptr, code, 0u, message, 512u, nullptr);
    if (!length) return;
    const int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, message, static_cast<int>(length),
        error.text, static_cast<int>(sizeof(error.text) - 1u), nullptr, nullptr);
    error.text[bytes] = '\0';
}
#else
static void capture_error(SNativeError& error, const char* const message) noexcept
{
    if (!message) return;
    std::size_t length{};
    while (((length + 1u) < sizeof(error.text)) && message[length]) ++length;
    std::memcpy(error.text, message, length);
    error.text[length] = '\0';
}
#endif

static NativeHandle open_native(const native_char* const path, const int flags, SNativeError& error) noexcept
{
    error = {};
    if (!path || !*path)
    {
        return nullptr;
    }
#if MV_PLATFORM_WINDOWS
    const HMODULE handle = LoadLibraryExW(path, nullptr, static_cast<DWORD>(flags));
    if (!handle) capture_error(error, GetLastError());
#else
    void* const handle = dlopen(path, flags);
    if (!handle) capture_error(error, dlerror());
#endif
    return reinterpret_cast<NativeHandle>(handle);
}

NativeHandle load(const platform::path::NativePath& path, SNativeError& error) noexcept
{
#if MV_PLATFORM_WINDOWS
    constexpr int flags = 0;
#else
    constexpr int flags = RTLD_NOW | RTLD_LOCAL;
#endif
    return open_native((path.is_empty() ? nullptr : path.data()), flags, error);
}

NativeHandle load_system(const native_char* const name, SNativeError& error) noexcept
{
#if MV_PLATFORM_WINDOWS
    constexpr int flags = LOAD_LIBRARY_SEARCH_SYSTEM32;
#else
    constexpr int flags = RTLD_NOW | RTLD_LOCAL;
#endif
    return open_native(name, flags, error);
}

bool unload(NativeHandle& handle, SNativeError& error) noexcept
{
    error = {};
    if (!handle) return true;
#if MV_PLATFORM_WINDOWS
    if (!FreeLibrary(reinterpret_cast<HMODULE>(handle)))
    {
        capture_error(error, GetLastError());
        return false;
    }
#else
    if (dlclose(handle) != 0)
    {
        capture_error(error, dlerror());
        return false;
    }
#endif
    handle = nullptr;
    return true;
}

detail::FProcedure detail::lookup(const NativeHandle handle, const char* const name, SNativeError& error) noexcept
{
    error = {};
    if (!handle || !name || !*name)
    {
        return nullptr;
    }
#if MV_PLATFORM_WINDOWS
    const FARPROC address = GetProcAddress(reinterpret_cast<HMODULE>(handle), name);
    if (!address) capture_error(error, GetLastError());
#else
    (void)dlerror();
    void* const address = dlsym(handle, name);
    const char* const message = dlerror();
    if (message)
    {
        capture_error(error, message);
        return nullptr;
    }
#endif
    return reinterpret_cast<FProcedure>(address);
}

detail::FProcedure detail::resident(const native_char* const path, const char* const name, SNativeError& error) noexcept
{
#if MV_PLATFORM_WINDOWS
    constexpr int flags = LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS;
#else
    constexpr int flags = RTLD_NOW | RTLD_LOCAL | RTLD_NODELETE;
#endif
    NativeHandle handle = open_native(path, flags, error);
    if (!handle) return nullptr;
    FProcedure function = lookup(handle, name, error);
#if MV_PLATFORM_WINDOWS
    HMODULE pinned{};
    if (function && !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN, path, &pinned))
    {
        capture_error(error, GetLastError());
        function = nullptr;
    }
#endif
    SNativeError release_error;
    if (!unload(handle, release_error))
    {
        if (function) error = release_error;
        return nullptr;
    }
    return function;
}

}   //  namespace platform::module
