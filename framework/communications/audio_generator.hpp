
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    audio_generator.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    31 Dec 26
//
//  Executive to Audio, on one direct connection. Only trusted, resident
//  Executive code may supply the operation. Audio calls it synchronously,
//  borrowing writable stereo float frames for this call alone.

#pragma once
#include "platform/platform_defines.hpp"
#include "framework/system/system_ids.hpp"
#include "system/system_type_registration.hpp"

namespace modules
{

enum class EAudioOperation : std::uint32_t { install, update, replace };

//  One fresh, increasing message slot per installation. An update names
//  its installation by slot. Replacement names the preceding slot too.
//  RunTestsResult for an installation ends that borrow. If closing cancels
//  delivery, retain the state and code through connection_retired.
struct SAudioGenerator
{
    using Fill = bool (MV_STD_ABI_CALL *)(void* const state, const std::uint32_t rate,
        const std::uint64_t first, const std::uint32_t parameter, float* const stereo,
        const std::uint32_t frames) noexcept;

    std::uint32_t size{ sizeof(SAudioGenerator) }, version{ 1u };
    EAudioOperation operation{ EAudioOperation::install };
    std::int32_t previous{ -1 };
    std::uint32_t parameter{}, duration_ms{}; // Zero duration streams until cancellation.
    void* state{};
    Fill fill{};

    [[nodiscard]] bool compatible() const noexcept
    {
        return (size == sizeof(SAudioGenerator)) && (version == 1u);
    }
};
static_assert(sizeof(SAudioGenerator) <= 48u);

}   //  namespace modules

MV_REGISTER_SYSTEM_TYPE(modules::SAudioGenerator, system_type_ids::audio_generator);
