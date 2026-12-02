
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    service_provider.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    03 Nov 26
//
//  Optional module service advertisement, independent of execution capability.

#pragma once

#include <cstddef>
#include <type_traits>
#include "framework/module/module_binding.hpp"
#include "framework/services/service_protocol.hpp"

namespace modules
{

inline constexpr char k_service_provider_symbol_name[]{ "morphic_module_service_provider_v1" };

enum class EServiceDispatch : std::uint32_t { coordinator = 1u, registered_facility };

struct SDeclaredService
{
    services::SServiceContract contract;
    EServiceDispatch dispatch{};
};

struct SServiceProviderV1
{
    [[nodiscard]] bool is_valid() const noexcept;

    std::uint32_t size{ sizeof(SServiceProviderV1) };
    std::uint32_t version{ 1u };
    std::uint32_t flags{ 0u };
    std::uint32_t contract_count{ 0u };
    //  Immutable storage remains valid until the module binding is released.
    const SDeclaredService* contracts{ nullptr };
    std::uint32_t declaration_size{ sizeof(SDeclaredService) };
};
using FQueryServiceProvider = EBindingResult(MV_STD_ABI_CALL*)(const std::uint32_t, SServiceProviderV1* const) noexcept;

inline bool SServiceProviderV1::is_valid() const noexcept
{
    if ((size != sizeof(SServiceProviderV1)) || (version != 1u) || (flags != 0u) ||
        (declaration_size != sizeof(SDeclaredService)) || (contract_count > 16u) || ((contract_count != 0u) && (contracts == nullptr)))
    {
        return false;
    }
    for (std::uint32_t index = 0u; index < contract_count; ++index)
    {
        const SDeclaredService& declaration = contracts[index];
        if ((declaration.dispatch != EServiceDispatch::coordinator) && (declaration.dispatch != EServiceDispatch::registered_facility))
        {
            return false;
        }
        const services::SServiceContract& contract = declaration.contract;
        if ((contract.number == 0u) || (contract.version == 0u))
        {
            return false;
        }
        for (std::uint32_t previous = 0u; previous < index; ++previous)
        {
            if (contracts[previous].contract.number == contract.number)
            {
                return false;
            }
        }
    }
    return true;
}

static_assert(sizeof(SDeclaredService) == 12u);
static_assert(offsetof(SDeclaredService, dispatch) == 8u);
static_assert(offsetof(SServiceProviderV1, declaration_size) == (16u + sizeof(void*)));
static_assert(sizeof(SServiceProviderV1) == ((sizeof(void*) == 8u) ? 32u : 24u));
static_assert(std::is_standard_layout_v<SServiceProviderV1> && std::is_trivially_copyable_v<SServiceProviderV1>);

}   //  namespace modules
