
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    module_inventory.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    05 Dec 26
//
//  Validated, immutable installed implementations and role defaults for one Host run.

#pragma once

#include "framework/module/module_identity.hpp"
#include "host/filesystem/filesystem_image.hpp"

namespace host
{

struct SInstalledModule
{
    modules::SImplementationIdentity identity;
    module_ids::id_type slot{};
    char file[1024]{};
};

class CModuleInventory
{
public:
    // Only the startup worker populates the table. Host adopts it on completion.
    [[nodiscard]] const char* read(const char* const locator, const filesystem_image::CImage& image) noexcept;
    [[nodiscard]] const SInstalledModule* named(const CStringView name) const noexcept;
    [[nodiscard]] const SInstalledModule* role_default(const mount_point_ids::id_type role) const noexcept;

private:
    TPodVector<SInstalledModule> m_entries;
    std::uint32_t m_defaults[mount_point_ids::k_count]{}; // One-based entry indices.
};

}   //  namespace host
