
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    native_cases.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    07 Dec 26
//
//  Isolated native permission, replacement/cleanup and sparse wide-file checks.

#pragma once

#include <filesystem>
#include "tests/support/test_context.hpp"
#include "tests/environment/test_paths.hpp"
#include "foundation/platform/filesystem/file.hpp"
#include "foundation/platform/filesystem/internal/file_utils.hpp"
#if MV_PLATFORM_WINDOWS
#include "foundation/platform/windows_include.hpp"
#include <winioctl.h>
#else
#include <unistd.h>
#endif

namespace host_file_native_tests
{
static void run(tests::TTestContext& ctx)
{
    namespace fs = platform::filesystem;
    const std::string directory = test_environment::test_output_path("native-file-failures");
    std::error_code error;
    (void)std::filesystem::create_directories(directory, error);
    TEST_EXPECT(ctx, !error);
    const std::string target = directory + "/target.bin";
    const platform::path::NativePath native = platform::path::makeNativePath(target.c_str());
    const platform::path::NativePath temporary = platform::path::makeTempNativePath(native);
    constexpr std::uint8_t original[]{ 1u, 2u, 3u };
    constexpr std::uint8_t replacement[]{ 7u, 8u, 9u, 10u };
    TEST_EXPECT(ctx, fs::saveFile(target.c_str(), CByteConstView{ original, sizeof(original) }));
    CByteBuffer buffer;
    fs::SFileReadResult read;
#if MV_PLATFORM_WINDOWS
    HANDLE denied = CreateFileW(native.data(), GENERIC_READ, 0u, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    TEST_EXPECT(ctx, denied != INVALID_HANDLE_VALUE);
    if (denied != INVALID_HANDLE_VALUE)
    {
        read = fs::loadFileDetailed(target.c_str(), buffer, 16u);
        TEST_EXPECT(ctx, ((read.outcome == fs::EFileReadOutcome::open_failed) &&
            (read.diagnostic.operation == fs::EFileOperation::open) &&
            (read.diagnostic.domain == fs::EFileErrorDomain::errno_value) && (read.diagnostic.native_error != 0u)));
        TEST_EXPECT(ctx, CloseHandle(denied) != 0);
    }
#else
    std::filesystem::permissions(target, std::filesystem::perms::none, error);
    TEST_EXPECT(ctx, !error);
    read = fs::loadFileDetailed(target.c_str(), buffer, 16u);
    TEST_EXPECT(ctx, ((read.outcome == fs::EFileReadOutcome::open_failed) &&
        (read.diagnostic.operation == fs::EFileOperation::open) &&
        (read.diagnostic.domain == fs::EFileErrorDomain::errno_value) && (read.diagnostic.native_error != 0u)));
    std::filesystem::permissions(target, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write, error);
    TEST_EXPECT(ctx, !error);
#endif
    std::FILE* const temp = fs::openFile(temporary, fs::EOpenMode::BinaryWrite);
    TEST_EXPECT(ctx, temp != nullptr);
    if (temp == nullptr) return;
    TEST_EXPECT(ctx, std::fclose(temp) == 0);
#if MV_PLATFORM_WINDOWS
    const DWORD sharing = FILE_SHARE_READ | FILE_SHARE_WRITE;
    HANDLE held_target = CreateFileW(native.data(), GENERIC_READ, sharing, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    TEST_EXPECT(ctx, held_target != INVALID_HANDLE_VALUE);
#else
    // Existing writable temp can be opened; replacement and removal need parent
    // write permission. Run as the ordinary non-root fixture user.
    std::filesystem::permissions(directory, std::filesystem::perms::owner_read | std::filesystem::perms::owner_exec, error);
    TEST_EXPECT(ctx, !error);
#endif
    fs::SFileSaveDiagnostic diagnostic;
    const bool saved = fs::saveFile(target.c_str(), CByteConstView{ replacement, sizeof(replacement) }, &diagnostic);
    std::printf("Native replacement failure: saved=%u primary=%u/%u cleanup=%u/%u\n",
        static_cast<unsigned>(saved), static_cast<unsigned>(diagnostic.primary.operation),
        diagnostic.primary.native_error, static_cast<unsigned>(diagnostic.cleanup.operation), diagnostic.cleanup.native_error);
#if MV_PLATFORM_WINDOWS
    if (held_target != INVALID_HANDLE_VALUE)
    {
        TEST_EXPECT(ctx, CloseHandle(held_target) != 0);
    }
#else
    std::filesystem::permissions(directory, std::filesystem::perms::owner_all, error);
    TEST_EXPECT(ctx, !error);
#endif
    TEST_EXPECT(ctx, (!saved && (diagnostic.primary.operation == fs::EFileSaveOperation::replace)));
    buffer = fs::loadFile(target.c_str());
    TEST_EXPECT(ctx, ((buffer.size() == sizeof(original)) && (std::memcmp(buffer.data(), original, sizeof(original)) == 0)));
#if MV_PLATFORM_WINDOWS
    // The native sharing violation blocks replacement; normal temp cleanup
    // succeeds. Controlled fault tests separately cover failed Windows cleanup.
    TEST_EXPECT(ctx, diagnostic.cleanup.operation == fs::EFileSaveOperation::none);
    TEST_EXPECT(ctx, !std::filesystem::exists(target + ".tmp"));
#else
    TEST_EXPECT(ctx, ((diagnostic.cleanup.operation == fs::EFileSaveOperation::remove) &&
        (diagnostic.cleanup.native_error != 0u)));
    TEST_EXPECT(ctx, std::filesystem::exists(target + ".tmp"));
    TEST_EXPECT(ctx, fs::removeFile(temporary));
#endif
    TEST_EXPECT(ctx, fs::saveFile(target.c_str(), CByteConstView{ replacement, sizeof(replacement) }, &diagnostic));
    buffer = fs::loadFile(target.c_str());
    TEST_EXPECT(ctx, ((buffer.size() == sizeof(replacement)) && (std::memcmp(buffer.data(), replacement, sizeof(replacement)) == 0)));

    const std::string large = directory + "/sparse-wide.bin";
    const platform::path::NativePath wide = platform::path::makeNativePath(large.c_str());
    constexpr std::uint64_t wide_size = 0x100000001ull;
    bool created = false;
#if MV_PLATFORM_WINDOWS
    HANDLE sparse = CreateFileW(wide.data(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (sparse != INVALID_HANDLE_VALUE)
    {
        DWORD returned = 0u;
        LARGE_INTEGER size;
        size.QuadPart = wide_size;
        created = (DeviceIoControl(sparse, FSCTL_SET_SPARSE, nullptr, 0u, nullptr, 0u, &returned, nullptr) != 0) &&
            (SetFilePointerEx(sparse, size, nullptr, FILE_BEGIN) != 0) && (SetEndOfFile(sparse) != 0);
        TEST_EXPECT(ctx, CloseHandle(sparse) != 0);
    }
#else
    std::FILE* const sparse = fs::openFile(wide, fs::EOpenMode::BinaryWrite);
    if (sparse != nullptr)
    {
        created = ftruncate(fileno(sparse), static_cast<off_t>(wide_size)) == 0;
        TEST_EXPECT(ctx, std::fclose(sparse) == 0);
    }
#endif
    TEST_EXPECT(ctx, created);
    if (created)
    {
        read = fs::loadFileDetailed(large.c_str(), buffer, 16u);
        TEST_EXPECT(ctx, ((read.outcome == fs::EFileReadOutcome::limit_exceeded) &&
            (read.diagnostic.observed_bytes == wide_size) && !buffer.is_ready()));
        read = fs::loadFileDetailed(large.c_str(), buffer, 0u);
        TEST_EXPECT(ctx, ((read.outcome == fs::EFileReadOutcome::allocation_failed) &&
            (read.diagnostic.observed_bytes == wide_size) && !buffer.is_ready()));
    }
    TEST_EXPECT(ctx, fs::removeFile(wide));
}
}   // namespace host_file_native_tests
