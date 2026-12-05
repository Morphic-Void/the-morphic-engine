
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    module_requests.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    05 Dec 26
//
//  Construct and inspect the owning lifecycle envelopes exchanged with Host.

#pragma once

#include "framework/module/module_messages.hpp"
#include "framework/threading/messages/message_helpers.hpp"

namespace modules
{

template<typename T>
[[nodiscard]] inline threading::CErasedOwnerMsg module_envelope(const std::int32_t slot, const T& request) noexcept
{
    threading::CErasedOwnerMsg message = threading::make_owner_message<T>(slot);
    if (T* const payload = message.owner().payload<T>()) *payload = request;
    return message;
}

[[nodiscard]] inline threading::CErasedOwnerMsg make_module_request(const std::int32_t slot,
    const SModuleTransition& transition) noexcept
{
    switch (transition.action)
    {
        case EModuleAction::ensure:
        {
            return module_envelope(slot, EnsureModuleRequest{ transition.selector });
        }
        case EModuleAction::acquire:
        {
            return module_envelope(slot, AcquireModuleDependencyRequest{ transition.selector });
        }
        case EModuleAction::unload:
        {
            return module_envelope(slot, UnloadModuleRequest{ transition.module, transition.expected });
        }
        case EModuleAction::replace:
        {
            return module_envelope(slot,
                ReplaceModuleRequest{ transition.module, transition.expected, transition.selector });
        }
    }
    return {};
}

[[nodiscard]] inline bool read_module_request(const threading::CErasedOwnerMsg& message, SModuleTransition& result) noexcept
{
    result = {};
    if (message.is_message_a<EnsureModuleRequest>())
    {
        const auto* const request = message.owner().payload<EnsureModuleRequest>();
        if (!request) return false;
        result.selector = request->selector;
        return true;
    }
    if (message.is_message_a<AcquireModuleDependencyRequest>())
    {
        const auto* const request = message.owner().payload<AcquireModuleDependencyRequest>();
        if (!request) return false;
        result.selector = request->selector;
        result.action = EModuleAction::acquire;
        return true;
    }
    if (message.is_message_a<UnloadModuleRequest>())
    {
        const auto* const request = message.owner().payload<UnloadModuleRequest>();
        if (!request) return false;
        result.module = request->module;
        result.expected = request->expected;
        result.action = EModuleAction::unload;
        return true;
    }
    if (message.is_message_a<ReplaceModuleRequest>())
    {
        const auto* const request = message.owner().payload<ReplaceModuleRequest>();
        if (!request) return false;
        result.module = request->module;
        result.expected = request->expected;
        result.selector = request->selector;
        result.action = EModuleAction::replace;
        return true;
    }
    return false;
}

[[nodiscard]] inline bool is_module_request(const threading::CErasedOwnerMsg& message) noexcept
{
    return message.is_message_a<EnsureModuleRequest>() || message.is_message_a<AcquireModuleDependencyRequest>() ||
        message.is_message_a<UnloadModuleRequest>() || message.is_message_a<ReplaceModuleRequest>();
}

}   //  namespace modules
