
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vendor_allocator.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    31 Oct 26
//
//  Explicit-context vendor allocation bridge; no ambient thread context.

#pragma once
#include <cstddef>
#include "memory/memory_context.hpp"

namespace audio
{
[[nodiscard]] void* vendor_allocate(const std::size_t bytes, memory::CMemoryContext& memory) noexcept;
[[nodiscard]] void* vendor_reallocate(void* const block, const std::size_t bytes, memory::CMemoryContext& memory) noexcept;
void vendor_free(void* const block, memory::CMemoryContext& memory) noexcept;
}   //  namespace audio
