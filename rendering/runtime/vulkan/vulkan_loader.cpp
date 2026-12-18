
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_loader.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    06 Dec 26
//
//  First-use operating-system Vulkan loader binding for the instance owner.

#include "runtime/vulkan/vulkan_instance.hpp"
#include "platform/platform_defines.hpp"

#if MV_PLATFORM_WINDOWS
#include "platform/windows_include.hpp"
#else
#include <dlfcn.h>
#endif

namespace rendering::vulkan
{

#if MV_PLATFORM_WINDOWS

template<std::size_t N>
static void copy_wide(char (&out)[N], const wchar_t* const source, const DWORD count) noexcept
{
    if (!count) return;
    const int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, source, static_cast<int>(count),
        out, static_cast<int>(N - 1u), nullptr, nullptr);
    if (!bytes)
    {
        const DWORD code = GetLastError();
        MV_LOG_RICH(info, "Vulkan loader native text conversion failed, Win32 error %lu", code);
    }
    out[bytes] = '\0';
}

#endif

static EOutcome load_failure(const platform::module::SNativeError& error) noexcept
{
#if MV_PLATFORM_WINDOWS
    MV_LOG_RICH(info, "Vulkan Windows loader error %u %s", error.code, error.text);
    // ERROR_MOD_NOT_FOUND can also name a dependency of an installed loader.
    wchar_t system_path[MAX_PATH]{};
    const UINT length = GetSystemDirectoryW(system_path, MAX_PATH);
    constexpr wchar_t suffix[] = L"\\vulkan-1.dll";
    if ((error.code == ERROR_MOD_NOT_FOUND) && length && ((length + (sizeof(suffix) / sizeof(wchar_t))) <= MAX_PATH))
    {
        std::memcpy(system_path + length, suffix, sizeof(suffix));
        if ((GetFileAttributesW(system_path) == INVALID_FILE_ATTRIBUTES) && (GetLastError() == ERROR_FILE_NOT_FOUND))
        {
            return EOutcome::unavailable_runtime;
        }
    }
#else
    // Recognise only the unambiguous glibc missing-SONAME report.
    if (std::strcmp(error.text, "libvulkan.so.1: cannot open shared object file: No such file or directory") == 0)
    {
        return EOutcome::unavailable_runtime;
    }
#endif
    return EOutcome::native_load_error;
}

static EOutcome open_native(SLibrary& library) noexcept
{
    platform::module::SNativeError error;
#if MV_PLATFORM_WINDOWS
    std::memcpy(library.requested, "vulkan-1.dll", sizeof("vulkan-1.dll"));
    library.handle = platform::module::load_system(L"vulkan-1.dll", error);
#else
    std::memcpy(library.requested, "libvulkan.so.1", sizeof("libvulkan.so.1"));
    library.handle = platform::module::load_system(library.requested, error);
#endif
    if (!library.handle)
    {
        static_assert(sizeof(library.error) == sizeof(error.text));
        std::memcpy(library.error, error.text, sizeof(library.error));
        return load_failure(error);
    }

    library.resolve = platform::module::find_function<PFN_vkGetInstanceProcAddr>(library.handle, "vkGetInstanceProcAddr", error);
    if (library.resolve)
    {
        library.emergency_destroy = platform::module::find_function<PFN_vkDestroyInstance>(library.handle, "vkDestroyInstance", error);
    }
    if (!library.resolve || !library.emergency_destroy)
    {
        std::memcpy(library.error, error.text, sizeof(library.error));
        MV_LOG_RICH(info, "Vulkan loader export missing: native code %u %s", error.code, error.text);
    }
#if MV_PLATFORM_WINDOWS
    wchar_t path[1024]{};
    const DWORD length = GetModuleFileNameW(reinterpret_cast<HMODULE>(library.handle), path, 1024u);
    if (length && (length < 1024u))
    {
        copy_wide(library.resolved, path, length);
    }
#else
    Dl_info info{};
    if (library.resolve && dladdr(reinterpret_cast<void*>(library.resolve), &info) && info.dli_fname)
    {
        std::size_t length{};
        while (((length + 1u) < sizeof(library.resolved)) && info.dli_fname[length]) ++length;
        std::memcpy(library.resolved, info.dli_fname, length);
        library.resolved[length] = '\0';
    }
#endif
    // CInstance classifies missing exports and retires even a partial binding.
    return EOutcome::success;
}

static bool unload_native(platform::module::NativeHandle handle) noexcept
{
    platform::module::SNativeError error;
    if (platform::module::unload(handle, error)) return true;
    MV_LOG_RICH(error, "Vulkan loader unload failed: native code %u %s", error.code, error.text);
    return false;
}

const SLoader& native_loader() noexcept
{
#if MV_PLATFORM_WINDOWS
    constexpr ESurfaceBackend backend = ESurfaceBackend::win32;
#elif MV_PLATFORM_LINUX
    constexpr ESurfaceBackend backend = ESurfaceBackend::xcb;
#else
    constexpr ESurfaceBackend backend = ESurfaceBackend::none;
#endif
    static const SLoader loader{ &open_native, &unload_native, backend };
    return loader;
}

}   //  namespace rendering::vulkan
