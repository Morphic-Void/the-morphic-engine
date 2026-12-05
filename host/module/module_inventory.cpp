
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    module_inventory.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    05 Dec 26
//
//  Read the bounded startup inventory and resolve its defaults against registered roles.

#include "host/module/module_inventory.hpp"

#include "foundation/data_model/document_parser.hpp"
#include "foundation/filesystem/logical_path.hpp"
#include "foundation/platform/filesystem/file.hpp"
#include "foundation/system/system_id_registry.hpp"
#include "host/config/module_extension.hpp"

namespace host
{

static constexpr std::size_t k_entry_limit = 256u;
static constexpr std::size_t k_byte_limit = 256u << 10u;

// Bound container depth and token allocation before the general document parser
// builds a tree. Outside strings, the sole permitted scalar is schemaVersion 1.
static bool bounded_inventory_text(const CByteConstView& bytes) noexcept
{
    const char* const data = static_cast<const char*>(static_cast<const void*>(bytes.data()));
    std::size_t tokens = 0u, depth = 0u;
    bool quoted = false;
    for (std::size_t i = 0u; i < bytes.size(); ++i)
    {
        const char c = data[i];
        if (quoted)
        {
            if (c == '\\')
            {
                ++i;
                if ((i == bytes.size()) || !data[i] || !std::strchr("\"\\/bfnrtu", data[i]))
                {
                    return false;
                }
            }
            else if (c == '"') quoted = false;
            else if (static_cast<unsigned char>(c) < 0x20u)
            {
                return false;
            }
            continue;
        }
        if ((c == '{') || (c == '['))
        {
            if (++depth > 3u) return false;
        }
        else if ((c == '}') || (c == ']'))
        {
            if (!depth) return false;
            --depth;
        }
        else if (c == '"') quoted = true;
        else if ((c == ' ') || (c == '\t') || (c == '\r') || (c == '\n'))
        {
            continue;
        }
        else if ((c != ':') && (c != ',') && (c != '1'))
        {
            return false;
        }
        if (++tokens > ((k_entry_limit * 16u) + 64u))
        {
            return false;
        }
    }
    return !depth && !quoted;
}

static module_ids::id_type registered_slot(const CStringView role) noexcept
{
    const auto* const registry = system_id_registry::installed_view();
    if (!registry || role.empty())
    {
        return {};
    }
    for (std::uint32_t i = 0u; i < registry->module_count; ++i)
    {
        const auto& slot = registry->modules[i];
        if ((slot.id != module_ids::executable) &&
            (role == CStringView{ system_id_registry::lookup_mount_point_name(slot.mount_point_id) }))
        {
            return slot.id;
        }
    }
    return {};
}

const SInstalledModule* CModuleInventory::named(const CStringView name) const noexcept
{
    for (std::size_t i = 0u; i < m_entries.size(); ++i)
    {
        const SInstalledModule& entry = m_entries[i];
        if (name == CStringView{ entry.identity.name, entry.identity.name_length })
        {
            return &entry;
        }
    }
    return nullptr;
}

const SInstalledModule* CModuleInventory::role_default(const mount_point_ids::id_type role) const noexcept
{
    const auto index = mount_point_ids::ops::decode_id(role).raw_value();
    if (!mount_point_ids::ops::is_valid_id(role) || (index >= mount_point_ids::k_count) || !m_defaults[index])
    {
        return nullptr;
    }
    return &m_entries[m_defaults[index] - 1u];
}

static bool module_file(const CStringView value, const filesystem_image::CImage& image,
    char (&result)[1024]) noexcept
{
    if (value.empty() || (value.length() >= sizeof(result)) ||
        (std::strlen(value.cstring()) != value.length()) ||
        !config::expand_module_extension(value.cstring(), result, sizeof(result)) ||
        std::strstr(result, "${"))
    {
        return false;
    }
    const char* const separator = std::strstr(result, ":/");
    CSimpleString root;
    return separator && root.set(result, static_cast<std::size_t>((separator + 1) - result)) &&
        (image.root_state(root.cstring()) == filesystem_image::ERootState::directory) &&
        logical_path::valid_relative_file(CStringView{ separator + 2 });
}

const char* CModuleInventory::read(const char* const locator, const filesystem_image::CImage& image) noexcept
{
    CByteBuffer bytes;
    std::size_t length = 0u;
    if (!platform::filesystem::queryFileSize(locator, length) || !length || (length > k_byte_limit) ||
        !bytes.reallocate(length, length) || !platform::filesystem::loadFileInto(locator, bytes.view()))
    {
        return "inventory read or byte limit";
    }
    CLiveDocument document;
    if (!bounded_inventory_text(bytes.const_view()) ||
        !document_parser::parse(bytes.const_view(), document, { document_policy::k_utf8 }).accepted())
    {
        return "inventory JSON syntax, duplicate member or structure limit";
    }
    const CNodeKey root = document.root();
    const CNodeKey entries = document.object_child(root, CStringView{ "modules" });
    const CNodeKey defaults = document.object_child(root, CStringView{ "defaults" });
    std::uint64_t version = 0u;
    if ((document.value_type(root) != ELiveValueType::object) || (document.child_count(root) != 3u) ||
        !document.unsigned_integer_value(document.object_child(root, CStringView{ "schemaVersion" }), version) ||
        (version != 1u) || (document.value_type(entries) != ELiveValueType::array) ||
        (document.child_count(entries) > k_entry_limit) || (document.value_type(defaults) != ELiveValueType::object))
    {
        return "inventory fields, version or entry limit";
    }

    CModuleInventory candidate;
    if (!candidate.m_entries.reserve(document.child_count(entries)))
    {
        return "inventory allocation";
    }
    for (CNodeKey item = document.first_child(entries); item.is_valid(); item = document.next_sibling(item))
    {
        const auto field = [&](const char* const key) noexcept
        {
            return document.string_value(document.object_child(item, CStringView{ key }));
        };
        SInstalledModule entry;
        const CStringView name = field("id");
        entry.slot = registered_slot(field("role"));
        if ((document.value_type(item) != ELiveValueType::object) || (document.child_count(item) != 3u) ||
            !modules::valid_implementation_name(name.cstring(), name.length()) || candidate.named(name) ||
            !module_ids::ops::is_valid_id(entry.slot) || !module_file(field("file"), image, entry.file))
        {
            return "invalid inventory entry, repeated id, role or logical file";
        }
        entry.identity.role = module_ids::ops::get_mount_point_id(entry.slot);
        entry.identity.name_length = static_cast<std::uint32_t>(name.length());
        std::memcpy(entry.identity.name, name.cstring(), name.length());
        if (!candidate.m_entries.push_back(entry))
        {
            return "inventory allocation";
        }
    }
    for (CNodeKey item = document.first_child(defaults); item.is_valid(); item = document.next_sibling(item))
    {
        const SInstalledModule* const entry = candidate.named(document.string_value(item));
        if (!entry || (entry->slot != registered_slot(document.name(item))))
        {
            return "unknown or role-mismatched inventory default";
        }
        const auto index = mount_point_ids::ops::decode_id(entry->identity.role).raw_value();
        candidate.m_defaults[index] = static_cast<std::uint32_t>(entry - candidate.m_entries.data()) + 1u;
    }
    if (!candidate.role_default(mount_point_ids::executive))
    {
        return "missing Executive default";
    }
    *this = std::move(candidate);
    return nullptr;
}

}   //  namespace host
