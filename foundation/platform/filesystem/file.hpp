
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
// 
//  File:   file.hpp
//  Author: Ritchie Brannan
//  Date:   1 Mar 26
//
//  Basic load and save utility functions (file <=> memory blob)
//
//  Multi-threaded usage assumes that multiple threads will not be saving
//  files with the same name.

#pragma once

#ifndef FILE_HPP_INCLUDED
#define FILE_HPP_INCLUDED

#include <cstddef>
#include "containers/ByteBuffers.hpp"
#include "platform/filesystem/file_diagnostics.hpp"

namespace platform::filesystem
{

//  utf8_path is expected to be UTF-8 encoded.

//  Reports the exact unpadded file size. An empty file succeeds with size zero.
//  On path, open, size-query or close failure, returns false and resets size to zero.
bool queryFileSize(const char* const utf8_path, std::size_t& size) noexcept;

//  Loads a complete non-empty file into caller-owned storage of exactly its size.
//  Does not allocate content storage, resize, impose alignment or write padding.
//  Invalid views, size mismatches and open/read/close failures return false.
//  A read or close failure may leave modified destination bytes; discard them.
//  The caller keeps the file unchanged throughout the operation.
bool loadFileInto(const char* const utf8_path, const CByteView& destination) noexcept;

//  Empty files are treated as failure.
//  On failure, the buffer is empty.
//  On success, the buffer size includes pad bytes, which are zero-filled.
//  Alignment uses memory conditioning with a 16-byte floor; above-cap requests fail.
//  Capacity is rounded to effective alignment and the entire unused tail is zeroed.
CByteBuffer loadFile(const char* const utf8_path, const std::size_t pad = 0, const std::size_t alignment = 16u) noexcept;

//  One opened stream supplies size, content and final end/length checks. The
//  ceiling precedes address-space/allocation checks; zero means uncapped.
//  Empty input has its own successful native outcome and no ready buffer.
//  Failure clears all bytes. Observable length changes reject; same-length
//  concurrent writes are not an atomic snapshot. The caller owns writer exclusion.
[[nodiscard]] SFileReadResult loadFileDetailed(const char* const utf8_path, CByteBuffer& buffer,
    const std::uint64_t maximum_input_bytes = 0u, const std::size_t pad = 0u,
    const std::size_t alignment = 16u) noexcept;

//  Will not write empty files.
//  Semi-atomic file writing.
//  On failure, best effort is made clean up partial writes.
//  Optional bounded diagnostics preserve the primary failure and failed temp
//  removal. Replacement success is final; no later failure is manufactured.
bool saveFile(const char* const utf8_path, const CByteConstView& view,
    SFileSaveDiagnostic* const diagnostic = nullptr) noexcept;

}   //  namespace platform::filesystem

#endif  //  #ifndef FILE_HPP_INCLUDED
