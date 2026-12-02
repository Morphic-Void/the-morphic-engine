
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    service_provider.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    03 Nov 26
//
//  Execution-independent provider availability and advertised contracts.

#pragma once

#include "runtime/execution/client_record.hpp"
#include "framework/module/service_provider.hpp"

namespace host
{

struct SServiceProvider
{
    [[nodiscard]] bool module_ready() const noexcept;
    [[nodiscard]] const modules::SDeclaredService* find_contract(const services::SServiceContract& contract) const noexcept;

    SClientRecord* client{ nullptr };
    //  Borrowed from the installed module; cleared before client/binding retirement.
    const modules::SDeclaredService* contracts{ nullptr };
    std::uint32_t contract_count{ 0u };
    bool installed{ true };
};

inline bool SServiceProvider::module_ready() const noexcept
{
    return installed && (client != nullptr) && (client->phase == EClientPhase::ready) && !client->stop_requested && !client->terminal();
}

inline const modules::SDeclaredService* SServiceProvider::find_contract(const services::SServiceContract& contract) const noexcept
{
    for (std::uint32_t index = 0u; index < contract_count; ++index)
    {
        const modules::SDeclaredService& entry = contracts[index];
        if ((entry.contract.number == contract.number) && (entry.contract.version == contract.version))
        {
            return &entry;
        }
    }
    return nullptr;
}

}   //  namespace host
