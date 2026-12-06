
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_loader.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    06 Dec 26
//
//  First-use operating-system Vulkan loader binding for the instance owner.

#include "runtime/vulkan_instance.hpp"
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

static void format_error(SLibrary& library, const DWORD code) noexcept
{
    wchar_t detail[512]{};
    const DWORD count = FormatMessageW((FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS), nullptr, code, 0u,
        detail, 512u, nullptr);
    copy_wide(library.error, detail, count);
    MV_LOG_RICH(info, "Vulkan Windows loader error %lu %s", code, library.error);
}

static EOutcome open_native(SLibrary& library) noexcept
{
    std::memcpy(library.requested, "vulkan-1.dll", sizeof("vulkan-1.dll"));
    const HMODULE handle = LoadLibraryExW(L"vulkan-1.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!handle)
    {
        const DWORD code = GetLastError();
        format_error(library, code);
        // ERROR_MOD_NOT_FOUND can also name a dependency of an installed loader.
        wchar_t system_path[MAX_PATH]{};
        const UINT length = GetSystemDirectoryW(system_path, MAX_PATH);
        constexpr wchar_t suffix[] = L"\\vulkan-1.dll";
        if ((code == ERROR_MOD_NOT_FOUND) && length && ((length + (sizeof(suffix) / sizeof(wchar_t))) <= MAX_PATH))
        {
            std::memcpy(system_path + length, suffix, sizeof(suffix));
            if ((GetFileAttributesW(system_path) == INVALID_FILE_ATTRIBUTES) && (GetLastError() == ERROR_FILE_NOT_FOUND))
            {
                return EOutcome::unavailable_runtime;
            }
        }
        return EOutcome::native_load_error;
    }
    library.handle = handle;
    wchar_t path[1024]{};
    const DWORD length = GetModuleFileNameW(handle, path, 1024u);
    if (length && (length < 1024u))
    {
        copy_wide(library.resolved, path, length);
    }
    library.resolve = reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(handle, "vkGetInstanceProcAddr"));
    library.emergency_destroy = reinterpret_cast<PFN_vkDestroyInstance>(GetProcAddress(handle, "vkDestroyInstance"));
    return EOutcome::success;
}

static bool unload_native(void* const handle) noexcept
{
    return FreeLibrary(static_cast<HMODULE>(handle)) != 0;
}

#else

template<std::size_t N>
static void copy_native(char (&buffer)[N], const char* const text) noexcept
{
    if (!text) return;
    std::size_t i = 0u;
    while (((i + 1u) < N) && text[i])
    {
        buffer[i] = text[i];
        ++i;
    }
    buffer[i] = '\0';
}

static EOutcome open_native(SLibrary& library) noexcept
{
    std::memcpy(library.requested, "libvulkan.so.1", sizeof("libvulkan.so.1"));
    library.handle = dlopen(library.requested, RTLD_NOW | RTLD_LOCAL);
    if (!library.handle)
    {
        copy_native(library.error, dlerror());
        // Recognise the unambiguous glibc missing-SONAME report. Other loaders,
        // locales and missing transitive dependencies retain their native error.
        if (std::strcmp(library.error, "libvulkan.so.1: cannot open shared object file: No such file or directory") == 0)
        {
            return EOutcome::unavailable_runtime;
        }
        return EOutcome::native_load_error;
    }
    void* const symbol = dlsym(library.handle, "vkGetInstanceProcAddr");
    Dl_info info{};
    if (symbol && dladdr(symbol, &info)) copy_native(library.resolved, info.dli_fname);
    library.resolve = reinterpret_cast<PFN_vkGetInstanceProcAddr>(symbol);
    library.emergency_destroy = reinterpret_cast<PFN_vkDestroyInstance>(dlsym(library.handle, "vkDestroyInstance"));
    return EOutcome::success;
}

static bool unload_native(void* const handle) noexcept
{
    return dlclose(handle) == 0;
}

#endif

const SLoader& native_loader() noexcept
{
    static const SLoader loader{ &open_native, &unload_native, MV_PLATFORM_WINDOWS != 0 };
    return loader;
}

}   //  namespace rendering::vulkan
