
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    native_faults.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    07 Dec 26
//
//  Isolated compiled-source fault harness. The runner generates the included
//  algorithm from current production bytes; no production injection hook exists.

#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>
#include "tests/support/test_allocator.hpp"
#include "framework/system/system_ids.hpp"
#include "framework/module/module_execution.hpp"
#include "foundation/platform/filesystem/file.hpp"
#include "foundation/platform/filesystem/internal/file_utils.hpp"
#include "foundation/memory/memory_context.hpp"
#include "foundation/system/system_context.hpp"
#include "foundation/debug/macros.hpp"
#include "foundation/debug/service.hpp"
#if MV_PLATFORM_WINDOWS
#include "foundation/platform/windows_include.hpp"
#else
#include <unistd.h>
#include <sys/mman.h>
#endif

namespace file_faults
{
enum class EFault { none, huge, short_read, read_error, growth, size_change, size_error, allocation,
    close, read_close, write, flush, replace, write_close_remove, write_flush, write_flush_close_remove };
static EFault fault{};
static unsigned size_queries{}, content_allocations{};
static bool opened{};

static void reset(const EFault selected) noexcept
{
    fault = selected;
    size_queries = content_allocations = 0u;
    opened = false;
}
static void* MV_STD_ABI_CALL allocate(void* const, const std::size_t alignment, const std::size_t bytes) noexcept
{
    if (opened)
    {
        ++content_allocations;
        if (fault == EFault::allocation) return nullptr;
    }
    return tests::allocate_scalar_test_memory(nullptr, alignment, bytes);
}
static bool MV_STD_ABI_CALL deallocate(void* const, const std::size_t alignment, void* const pointer) noexcept
{
    return tests::deallocate_scalar_test_memory(nullptr, alignment, pointer);
}
static std::FILE* open(const platform::path::NativePath& path, const platform::filesystem::EOpenMode mode) noexcept
{
    std::FILE* const handle = platform::filesystem::openFile(path, mode);
    opened = handle != nullptr;
    return handle;
}
static bool size(std::FILE* const handle, std::uint64_t& value) noexcept
{
    ++size_queries;
    if (fault == EFault::size_error)
    {
        errno = EIO;
        return false;
    }
    if (fault == EFault::huge)
    {
        value = 0x100000001ull;
        return true;
    }
    const bool success = platform::filesystem::queryFileSizeWide(handle, value);
    if (success && (fault == EFault::size_change) && (size_queries == 2u)) ++value;
    return success;
}
static std::size_t read(void* const destination, const std::size_t unit, const std::size_t count,
    std::FILE* const handle) noexcept
{
    if ((fault == EFault::short_read) || (fault == EFault::read_close))
    {
        return 0u;
    }
    if (fault == EFault::read_error)
    {
        errno = EIO;
        return 0u;
    }
    return std::fread(destination, unit, count, handle);
}
static int error(std::FILE* const handle) noexcept
{
    return (fault == EFault::read_error) ? 1 : std::ferror(handle);
}
static int end(std::FILE* const handle) noexcept
{
    return (fault == EFault::growth) ? 42 : std::fgetc(handle);
}
static int close(std::FILE* const handle) noexcept
{
    const int closed = std::fclose(handle);
    if ((fault == EFault::close) || (fault == EFault::read_close) || (fault == EFault::write_close_remove) ||
        (fault == EFault::write_flush_close_remove))
    {
        errno = EIO;
        return EOF;
    }
    return closed;
}
static std::size_t write(const void* const source, const std::size_t unit, const std::size_t count,
    std::FILE* const handle) noexcept
{
    if ((fault == EFault::write) || (fault == EFault::write_close_remove) || (fault == EFault::write_flush) ||
        (fault == EFault::write_flush_close_remove))
    {
        const std::size_t written = std::fwrite(source, unit, 1u, handle);
        errno = ENOSPC;
        return written;
    }
    return std::fwrite(source, unit, count, handle);
}
static int flush(std::FILE* const handle) noexcept
{
    const int flushed = std::fflush(handle);
    if ((fault == EFault::flush) || (fault == EFault::write_flush) || (fault == EFault::write_flush_close_remove))
    {
        errno = EIO;
        return EOF;
    }
    return flushed;
}
static bool replace(const platform::path::NativePath& source, const platform::path::NativePath& target) noexcept
{
    if (fault == EFault::replace)
    {
#if MV_PLATFORM_WINDOWS
        SetLastError(ERROR_ACCESS_DENIED);
#else
        errno = EACCES;
#endif
        return false;
    }
    return platform::filesystem::renameFile(source, target);
}
static bool remove(const platform::path::NativePath& path) noexcept
{
    if ((fault == EFault::write_close_remove) || (fault == EFault::write_flush_close_remove))
    {
        errno = EACCES;
        return false;
    }
    return platform::filesystem::removeFile(path);
}
}   // namespace file_faults

// MORPHIC_FILE_UNDER_TEST

//  The runner copies the worker's unchanged reporting statements here. Their
//  real debug macros, bounded transport, formatter and writer remain in use.
static void report_save_result(const bool success, const char* const file,
    const platform::filesystem::SFileSaveDiagnostic& diagnostic) noexcept
{
    const struct { bool success; } result{ success };
    const struct { const char* file; } request{ file };
    // MORPHIC_SAVE_REPORT_UNDER_TEST
}

static unsigned failures{};
static void check(const bool condition, const char* const label) noexcept
{
    std::printf("%s %s\n", condition ? "PASS" : "FAIL", label);
    if (!condition) ++failures;
}

static void old_descriptor_guard() noexcept
{
#if MV_PLATFORM_WINDOWS
    SYSTEM_INFO information{};
    GetSystemInfo(&information);
    const std::size_t page = information.dwPageSize;
    std::uint8_t* const memory = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, (page << 1u), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (memory == nullptr)
    {
        check(false, "guard allocation");
        return;
    }
    DWORD previous = 0u;
    const bool protected_tail = VirtualProtect(memory + page, page, PAGE_NOACCESS, &previous) != 0;
#else
    const std::size_t page = static_cast<std::size_t>(sysconf(_SC_PAGESIZE));
    void* const allocation = mmap(nullptr, (page << 1u), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (allocation == MAP_FAILED)
    {
        check(false, "guard allocation");
        return;
    }
    std::uint8_t* const memory = static_cast<std::uint8_t*>(allocation);
    const bool protected_tail = mprotect(memory + page, page, PROT_NONE) == 0;
#endif
    check(protected_tail, "old descriptor guarded immediately after old size");
    if (protected_tail)
    {
        constexpr std::size_t old_size = offsetof(modules::SExecutionV1, asset_message_contract);
        modules::SExecutionV1 old;
        old.size = old_size;
        std::uint8_t* const address = memory + (page - old_size);
        std::memcpy(address, &old, old_size);
        const modules::SExecutionV1* const descriptor = reinterpret_cast<const modules::SExecutionV1*>(address);
        check(!descriptor->is_valid(), "old descriptor rejected without reading appended inaccessible field");
    }
#if MV_PLATFORM_WINDOWS
    check(VirtualFree(memory, 0u, MEM_RELEASE) != 0, "guard pages retired");
#else
    check(munmap(memory, (page << 1u)) == 0, "guard pages retired");
#endif
}

int main(const int argc, char** const argv)
{
    (void)std::setvbuf(stdout, nullptr, _IONBF, 0u);
    if (argc != 2) return 2;
    old_descriptor_guard();
    namespace fs = platform::filesystem;
    using file_faults::EFault;
    memory::CMemoryAllocator allocator{ nullptr, &file_faults::allocate, &file_faults::deallocate, system_ids::host };
    memory::CMemoryContext context{ allocator, system_ids::host };
    (void)memory::set_module_memory_context(&context);
    (void)system_context::set_ambient_module_id(module_ids::executable);
    (void)system_context::set_ambient_thread_id(thread_ids::host);
    {
        debug_system::CDebugServiceState logging;
        const std::string event_log = std::string(argv[1]) + ".events.log";
        const std::string direct_log = std::string(argv[1]) + ".direct.log";
        check(logging.configure_log_paths(event_log.c_str(), direct_log.c_str()) && logging.open_logs(), "logging provisioned");
        logging.publish_configuration(0u);
        check(debug_system::install_service(&logging), "real logging service installed");
        constexpr std::uint8_t old_bytes[]{ 1u, 2u, 3u, 4u, 5u };
        constexpr std::uint8_t new_bytes[]{ 9u, 8u, 7u };
        check(fs::saveFile(argv[1], CByteConstView{ old_bytes, sizeof(old_bytes) }), "native seed");
        CByteBuffer buffer;
        for (const EFault fault : { EFault::huge, EFault::short_read, EFault::read_error, EFault::growth,
            EFault::size_change, EFault::size_error, EFault::allocation, EFault::close, EFault::read_close })
        {
            file_faults::reset(fault);
            const fs::SFileReadResult result = fs::controlledLoadFileDetailed(argv[1], buffer, 16u, 0u, 16u);
            fs::EFileReadOutcome expected = fs::EFileReadOutcome::read_failed;
            switch (fault)
            {
                case EFault::huge: expected = fs::EFileReadOutcome::limit_exceeded; break;
                case EFault::short_read:
                case EFault::read_close: expected = fs::EFileReadOutcome::short_read; break;
                case EFault::growth:
                case EFault::size_change: expected = fs::EFileReadOutcome::changed_length; break;
                case EFault::size_error: expected = fs::EFileReadOutcome::size_failed; break;
                case EFault::allocation: expected = fs::EFileReadOutcome::allocation_failed; break;
                case EFault::close: expected = fs::EFileReadOutcome::close_failed; break;
                default: break;
            }
            check((result.outcome == expected) && !buffer.is_ready() && result.diagnostic.is_valid(), "read outcome, no partial publication");
            if (fault == EFault::huge)
            {
                check((result.diagnostic.observed_bytes == 0x100000001ull) && (file_faults::content_allocations == 0u),
                    "wide length and ceiling before content allocation");
            }
            if (fault == EFault::read_close)
            {
                check((result.diagnostic.operation == fs::EFileOperation::read) &&
                    (result.secondary.operation == fs::EFileOperation::close) && (result.secondary.native_error == EIO),
                    "primary short read and secondary close preserved");
            }
        }
        file_faults::reset(EFault::huge);
        const fs::SFileReadResult huge = fs::controlledLoadFileDetailed(argv[1], buffer, 0u, 0u, 16u);
        check((huge.outcome == fs::EFileReadOutcome::allocation_failed) &&
            (huge.diagnostic.observed_bytes == 0x100000001ull) && (file_faults::content_allocations == 0u),
            "uncapped oversized address/allocation bound without narrowing");
        for (const EFault fault : { EFault::write, EFault::flush, EFault::close, EFault::replace, EFault::write_close_remove,
            EFault::write_flush, EFault::write_flush_close_remove })
        {
            file_faults::reset(fault);
            fs::SFileSaveDiagnostic diagnostic;
            check(!fs::controlledSaveFile(argv[1], CByteConstView{ new_bytes, sizeof(new_bytes) }, &diagnostic), "save fault rejected");
            const fs::EFileSaveOperation expected = (fault == EFault::flush) ? fs::EFileSaveOperation::flush :
                ((fault == EFault::close) ? fs::EFileSaveOperation::close :
                    ((fault == EFault::replace) ? fs::EFileSaveOperation::replace : fs::EFileSaveOperation::write));
            check((diagnostic.primary.operation == expected) && (diagnostic.primary.native_error != 0u), "primary save error captured");
            if (fault == EFault::write_close_remove)
            {
                check((diagnostic.secondary.operation == fs::EFileSaveOperation::close) &&
                    (diagnostic.cleanup.operation == fs::EFileSaveOperation::remove) && (diagnostic.cleanup.native_error == EACCES),
                    "close and leftover temp reported without replacing write failure");
            }
            if ((fault == EFault::write_flush) || (fault == EFault::write_flush_close_remove))
            {
                const fs::EFileSaveOperation cleanup = (fault == EFault::write_flush) ? fs::EFileSaveOperation::none :
                    fs::EFileSaveOperation::remove;
                check((diagnostic.primary.native_error == ENOSPC) &&
                    (diagnostic.secondary.operation == fs::EFileSaveOperation::flush) && (diagnostic.secondary.native_error == EIO) &&
                    (diagnostic.cleanup.operation == cleanup) &&
                    (diagnostic.cleanup.native_error == ((fault == EFault::write_flush) ? 0u : EACCES)),
                    "write primary, first secondary flush and separate cleanup preserved");
            }
            report_save_result(false, argv[1], diagnostic);
            file_faults::reset(EFault::none);
            buffer = fs::loadFile(argv[1]);
            check((buffer.size() == sizeof(old_bytes)) && (std::memcmp(buffer.data(), old_bytes, sizeof(old_bytes)) == 0),
                "pre-replacement failure preserved old target");
        }
        file_faults::reset(EFault::none);
        fs::SFileSaveDiagnostic diagnostic;
        check(fs::controlledSaveFile(argv[1], CByteConstView{ new_bytes, sizeof(new_bytes) }, &diagnostic), "replacement success");
        report_save_result(true, argv[1], diagnostic);
        buffer = fs::loadFile(argv[1]);
        check((buffer.size() == sizeof(new_bytes)) && (std::memcmp(buffer.data(), new_bytes, sizeof(new_bytes)) == 0) &&
            (diagnostic.primary.operation == fs::EFileSaveOperation::none), "committed replacement publishes new bytes");
        check(logging.start({ thread_ids::debug_service, "file_fault_log" }), "logging writer started");
        check(logging.stop() && !logging.retains_execution(), "logging writer drained and retired");
        check(debug_system::uninstall_service(&logging), "logging service uninstalled");
    }
    check(context.is_attribution_empty(), "all native buffers retired");
    (void)memory::set_module_memory_context(nullptr);
    return failures == 0u ? 0 : 1;
}
