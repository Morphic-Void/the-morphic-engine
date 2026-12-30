
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vendor_allocator.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    31 Oct 26
//
//  Aligned metadata retains the exact allocation size through realloc/free.

#include "platform/platform_defines.hpp"
#if !MV_PLATFORM_WINDOWS
#include "vendor_allocator.hpp"
#include <cstring>

namespace audio
{
struct alignas(std::max_align_t) SAllocationHeader { std::size_t bytes; };

void* vendor_allocate(const std::size_t bytes, memory::CMemoryContext& memory) noexcept
{
    //  Check the foreign size before adding the header or entering the allocator.
    if ((bytes == 0u) || (bytes > (memory::k_byte_size_ceiling - sizeof(SAllocationHeader))))
    {
        return nullptr;
    }
    SAllocationHeader* const header = static_cast<SAllocationHeader*>(
        memory.allocate(alignof(SAllocationHeader), (sizeof(SAllocationHeader) + bytes)));
    if (header == nullptr) return nullptr;
    header->bytes = bytes;
    return header + 1;
}

void vendor_free(void* const block, memory::CMemoryContext& memory) noexcept
{
    if (block == nullptr) return;
    SAllocationHeader* const header = static_cast<SAllocationHeader*>(block) - 1;
    memory.deallocate(alignof(SAllocationHeader), (sizeof(SAllocationHeader) + header->bytes), header);
}

void* vendor_reallocate(void* const block, const std::size_t bytes, memory::CMemoryContext& memory) noexcept
{
    if (bytes == 0u)
    {
        vendor_free(block, memory);
        return nullptr;
    }
    void* const replacement = vendor_allocate(bytes, memory);
    if (replacement == nullptr) return nullptr;
    if (block != nullptr)
    {
        const std::size_t old_bytes = (static_cast<SAllocationHeader*>(block) - 1)->bytes;
        std::memcpy(replacement, block, ((old_bytes < bytes) ? old_bytes : bytes));
        vendor_free(block, memory);
    }
    return replacement;
}
}   //  namespace audio
#endif
