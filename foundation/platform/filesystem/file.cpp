
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
// 
//  File:   file.cpp
//  Author: Ritchie Brannan
//  Date:   1 Mar 26
//
//  Basic load and save utility functions (file <=> memory blob)
//
//  Multi-threaded usage assumes that multiple threads will not be saving
//  files with the same name.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cerrno>
#include <limits>

#include "platform/platform_defines.hpp"
#if MV_PLATFORM_WINDOWS
#include "platform/windows_include.hpp"
#endif

#include "platform/filesystem/file.hpp"
#include "platform/filesystem/internal/file_utils.hpp"
#include "platform/path/native_path.hpp"
#include "memory/memory_policies.hpp"

namespace platform::filesystem
{

static_assert(ENOENT == 2, "Public native absence diagnostics require the supported errno ABI.");

static std::FILE* openReadFile(const char* const utf8_path) noexcept
{
    const path::NativePath native_path = path::makeNativePath(utf8_path);
    return native_path.is_empty() ? nullptr : openFile(native_path, EOpenMode::BinaryRead);
}

static bool closeReadFile(std::FILE* const handle, const bool success) noexcept
{
    const bool closed = (std::fclose(handle) == 0);
    return success && closed;
}

bool queryFileSize(const char* const utf8_path, std::size_t& size) noexcept
{
    size = 0u;
    std::FILE* const handle = openReadFile(utf8_path);
    if (handle == nullptr)
    {
        return false;
    }
    std::size_t file_size = 0u;
    const bool success = closeReadFile(handle, queryFileSize(handle, file_size));
    if (success)
    {
        size = file_size;
    }
    return success;
}

bool loadFileInto(const char* const utf8_path, const CByteView& destination) noexcept
{
    if (!destination.is_ready())
    {
        return false;
    }
    std::FILE* const handle = openReadFile(utf8_path);
    if (handle == nullptr)
    {
        return false;
    }
    std::size_t file_size = 0u;
    const bool success = queryFileSize(handle, file_size) &&
        (file_size == destination.size()) &&
        readFileContent(handle, destination.data(), destination.size());
    return closeReadFile(handle, success);
}

static void recordReadError(SFileDiagnostic& diagnostic, const EFileOperation operation,
    const int error) noexcept
{
    diagnostic.operation = operation;
    diagnostic.domain = EFileErrorDomain::errno_value;
    diagnostic.native_error = static_cast<std::uint32_t>(error);
    diagnostic.validity |= k_file_error_known;
}

SFileReadResult loadFileDetailed(const char* const utf8_path, CByteBuffer& buffer,
    const std::uint64_t maximum_input_bytes, const std::size_t pad, const std::size_t alignment) noexcept
{
    buffer.deallocate();
    SFileReadResult result;
    result.diagnostic.allowed_bytes = maximum_input_bytes;
    result.diagnostic.validity = k_file_allowed_known;
    const path::NativePath native_path = path::makeNativePath(utf8_path);
    if (native_path.is_empty())
    {
        result.outcome = EFileReadOutcome::open_failed;
        result.diagnostic.operation = EFileOperation::resolve;
        return result;
    }
    errno = 0;
    std::FILE* const handle = openFile(native_path, EOpenMode::BinaryRead);
    if (handle == nullptr)
    {
        const int error = errno;
        result.outcome = (error == ENOENT) ? EFileReadOutcome::not_found : EFileReadOutcome::open_failed;
        recordReadError(result.diagnostic, EFileOperation::open, error);
        return result;
    }

    std::uint64_t wide_size = 0u;
    errno = 0;
    if (!queryFileSizeWide(handle, wide_size))
    {
        const int error = errno;
        result.outcome = EFileReadOutcome::size_failed;
        recordReadError(result.diagnostic, EFileOperation::size, error);
    }
    else
    {
        result.diagnostic.observed_bytes = wide_size;
        result.diagnostic.validity |= k_file_observed_known;
        if ((maximum_input_bytes != 0u) && (wide_size > maximum_input_bytes))
        {
            result.outcome = EFileReadOutcome::limit_exceeded;
            result.diagnostic.operation = EFileOperation::size;
        }
        else if ((wide_size > std::numeric_limits<std::size_t>::max()) ||
            (alignment > memory::k_byte_size_ceiling))
        {
            result.outcome = EFileReadOutcome::allocation_failed;
            result.diagnostic.operation = EFileOperation::allocate;
        }
        else
        {
            const std::size_t file_size = static_cast<std::size_t>(wide_size);
            const std::size_t effective_alignment = std::max(std::size_t{ 16u }, memory::condition_alignment(alignment));
            const bool fits = pad <= (std::numeric_limits<std::size_t>::max() - file_size);
            const std::size_t size = fits ? (file_size + pad) : 0u;
            const std::size_t aligned_size = fits ? memory::condition_bytes(effective_alignment, size) : 0u;
            if ((file_size != 0u) && (!fits || (aligned_size == 0u) || !buffer.allocate(aligned_size, effective_alignment)))
            {
                result.outcome = EFileReadOutcome::allocation_failed;
                result.diagnostic.operation = EFileOperation::allocate;
            }
            else
            {
                result.outcome = (file_size == 0u) ? EFileReadOutcome::empty : EFileReadOutcome::success;
                if (file_size != 0u)
                {
                    errno = 0;
                    const std::size_t read = std::fread(buffer.data(), 1u, file_size, handle);
                    const int error = errno;
                    if (std::ferror(handle) != 0)
                    {
                        result.outcome = EFileReadOutcome::read_failed;
                        recordReadError(result.diagnostic, EFileOperation::read, error);
                    }
                    else if (read != file_size)
                    {
                        result.outcome = EFileReadOutcome::short_read;
                        result.diagnostic.operation = EFileOperation::read;
                    }
                }
                if ((result.outcome == EFileReadOutcome::success) || (result.outcome == EFileReadOutcome::empty))
                {
                    errno = 0;
                    const int extra = std::fgetc(handle);
                    const int error = errno;
                    if (std::ferror(handle) != 0)
                    {
                        result.outcome = EFileReadOutcome::read_failed;
                        recordReadError(result.diagnostic, EFileOperation::length_check, error);
                    }
                    else if (extra != EOF)
                    {
                        result.outcome = EFileReadOutcome::changed_length;
                        result.diagnostic.operation = EFileOperation::length_check;
                    }
                    else
                    {
                        std::uint64_t final_size = 0u;
                        errno = 0;
                        if (!queryFileSizeWide(handle, final_size))
                        {
                            const int size_error = errno;
                            result.outcome = EFileReadOutcome::size_failed;
                            recordReadError(result.diagnostic, EFileOperation::length_check, size_error);
                        }
                        else if (final_size != wide_size)
                        {
                            result.outcome = EFileReadOutcome::changed_length;
                            result.diagnostic.operation = EFileOperation::length_check;
                        }
                    }
                }
                if (result.outcome == EFileReadOutcome::success)
                {
                    std::memset((buffer.data() + file_size), 0, (aligned_size - file_size));
                    (void)buffer.set_size(size);
                }
            }
        }
    }
    errno = 0;
    if (std::fclose(handle) != 0)
    {
        const int error = errno;
        if ((result.outcome == EFileReadOutcome::success) || (result.outcome == EFileReadOutcome::empty))
        {
            result.outcome = EFileReadOutcome::close_failed;
            recordReadError(result.diagnostic, EFileOperation::close, error);
        }
        else
        {
            recordReadError(result.secondary, EFileOperation::close, error);
        }
    }
    if (result.outcome != EFileReadOutcome::success)
    {
        buffer.deallocate();
    }
    return result;
}

CByteBuffer loadFile(const char* const utf8_path, const std::size_t pad, const std::size_t alignment) noexcept
{
    CByteBuffer buffer;
    (void)loadFileDetailed(utf8_path, buffer, 0u, pad, alignment);
    return buffer;
}

static void recordSaveError(SFileSaveDiagnostic& diagnostic, const EFileSaveOperation operation,
    const EFileErrorDomain domain, const std::uint32_t error) noexcept
{
    SFileSaveFailure& failure = (diagnostic.primary.operation == EFileSaveOperation::none) ?
        diagnostic.primary : diagnostic.secondary;
    // Bounded reporting keeps the first primary and first secondary failure.
    if (failure.operation == EFileSaveOperation::none)
    {
        failure = { error, domain, operation };
    }
}

bool saveFile(const char* const utf8_path, const CByteConstView& view,
    SFileSaveDiagnostic* const diagnostic) noexcept
{
    SFileSaveDiagnostic result;
    bool success = false;
    const path::NativePath std_path = path::makeNativePath(utf8_path);
    const path::NativePath tmp_path = path::makeTempNativePath(std_path);
    if (view.is_empty() || std_path.is_empty() || tmp_path.is_empty())
    {
        result.primary.operation = EFileSaveOperation::path;
    }
    else
    {
        errno = 0;
        std::FILE* const handle = openFile(tmp_path, EOpenMode::BinaryWrite);
        if (handle == nullptr)
        {
            const int error = errno;
            recordSaveError(result, EFileSaveOperation::open, EFileErrorDomain::errno_value,
                static_cast<std::uint32_t>(error));
        }
        else
        {
            errno = 0;
            if (std::fwrite(view.data(), 1u, view.size(), handle) != view.size())
            {
                const int error = errno;
                recordSaveError(result, EFileSaveOperation::write, EFileErrorDomain::errno_value,
                    static_cast<std::uint32_t>(error));
            }
            errno = 0;
            if (std::fflush(handle) != 0)
            {
                const int error = errno;
                recordSaveError(result, EFileSaveOperation::flush, EFileErrorDomain::errno_value,
                    static_cast<std::uint32_t>(error));
            }
            errno = 0;
            if (std::fclose(handle) != 0)
            {
                const int error = errno;
                recordSaveError(result, EFileSaveOperation::close, EFileErrorDomain::errno_value,
                    static_cast<std::uint32_t>(error));
            }
            if (result.primary.operation == EFileSaveOperation::none)
            {
                success = renameFile(tmp_path, std_path);
                if (!success)
                {
#if MV_PLATFORM_WINDOWS
                    const std::uint32_t error = GetLastError();
                    recordSaveError(result, EFileSaveOperation::replace, EFileErrorDomain::win32, error);
#else
                    const int error = errno;
                    recordSaveError(result, EFileSaveOperation::replace, EFileErrorDomain::errno_value,
                        static_cast<std::uint32_t>(error));
#endif
                }
            }
            if (!success && !removeFile(tmp_path))
            {
                const int error = errno;
                result.cleanup = { static_cast<std::uint32_t>(error), EFileErrorDomain::errno_value,
                    EFileSaveOperation::remove };
            }
        }
    }
    if (diagnostic != nullptr) *diagnostic = result;
    return success;
}

}   //  namespace platform::filesystem
