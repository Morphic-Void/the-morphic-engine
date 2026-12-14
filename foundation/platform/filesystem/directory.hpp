
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    directory.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    22 Sep 26
//
//  Basic directory queries for the directory-backed filesystem image.

#pragma once

#ifndef PLATFORM_FILESYSTEM_DIRECTORY_HPP_INCLUDED
#define PLATFORM_FILESYSTEM_DIRECTORY_HPP_INCLUDED

#include "containers/StringBuffers.hpp"

namespace platform::filesystem
{

enum class EDirectoryEntry : std::uint8_t { file = 0, directory, other };

enum class EDirectoryQuery : std::uint8_t { complete = 0, open_failed, read_failed, visitor_failed };

//  Enumerates one directory, excluding . and ... The name is borrowed only for
//  the callback. Symlinks/reparse points are other; callers must not recurse into
//  them. Empty directories succeed. A false visitor return stops enumeration.
using FDirectoryVisitor = bool (*)(void* const, const char* const, const EDirectoryEntry) noexcept;
[[nodiscard]] EDirectoryQuery query_directory(const char* const path, const FDirectoryVisitor visitor, void* const context) noexcept;

//  Tests one existing directory, rejecting a symlink/reparse point. Does not
//  enumerate, create anything or test the existence of a final file leaf.
//  Accepts the native POSIX root or Windows letter/colon/separator drive roots;
//  this does not change file-path validation or add UNC/extended-path support.
[[nodiscard]] bool directory_exists(const char* const path) noexcept;

// Resolve a native locator against its configuration file before engine allocation starts.
inline constexpr std::size_t k_absolute_locator_capacity = 4096u;
[[nodiscard]] bool resolve_relative_locator(const char* const bootstrap, const char* const locator,
    char (&destination)[k_absolute_locator_capacity]) noexcept;

//  Directory of the running process image, not argv[0] or the working directory.
//  Queries the full executable filename into 1 KiB of typed stack storage.
//  Truncation fails without changing destination; there is no growth fallback.
[[nodiscard]] bool executable_directory(CSimpleString& destination) noexcept;

}   //  namespace platform::filesystem

#endif  //  PLATFORM_FILESYSTEM_DIRECTORY_HPP_INCLUDED
