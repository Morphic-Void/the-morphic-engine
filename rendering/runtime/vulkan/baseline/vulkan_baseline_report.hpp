
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_baseline_report.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    07 Dec 26
//
//  CPU-only historical validation, exact owned copies and baseline usability.

#pragma once

#include "runtime/vulkan/audit/vulkan_audit_report.hpp"
#include "framework/platform/report.hpp"

namespace rendering::vulkan
{

enum class EBaselineValidation : std::uint8_t { valid, rejected, unresolved };

struct SBaselineUsability
{
    bool usable{}, vulkan_complete{}, platform_complete{}, topology_known{};
    std::uint32_t query{};
};

// API-specific observation coverage, independent of native correspondence.
struct SBaselineFields
{
    std::uint32_t required{}, known{};
    bool complete() const noexcept { return (known & required) == required; }
};
SBaselineFields baseline_fields(const platform_report_v1::PlatformDesktopState& value,
    const platform_report_v1::PlatformQueryApi api) noexcept;
SBaselineFields baseline_fields(const platform_report_v1::PlatformSignalState& value,
    const std::uint32_t profile, const std::uint32_t path_flags) noexcept;
SBaselineFields baseline_fields(const platform_report_v1::PlatformDesktopImageState& value) noexcept;
SBaselineFields baseline_fields(const platform_report_v1::PlatformDisplayModeValue& value,
    const platform_report_v1::PlatformQueryApi api) noexcept;

bool copy_audit_block(const CByteConstView bytes, CBakedDocumentBlock& output,
    schema::SDataOperationDiagnostic& diagnostic, const schema::SDataOperationLimits limits = {}) noexcept;

// Owns the exact immutable block before any Host backing can be disposed. This
// object contains no instance, grant, selection or native-device authority.
class CBaselineReport final
{
public:
    EBaselineValidation open(const CByteConstView bytes, schema::SDataOperationDiagnostic& diagnostic,
        const schema::SDataOperationLimits limits = {}) noexcept;
    void clear() noexcept
    {
        m_readers = {};
        m_view.clear();
        m_block.clear();
        m_provenance = {};
    }
    const schema::CDataBlockView& view() const noexcept { return m_view; }
    const SAuditReaders& readers() const noexcept { return m_readers; }
    const SAuditProvenance& provenance() const noexcept { return m_provenance; }
    CByteConstView bytes() const noexcept { return m_block.file_bytes(); }
    bool ready() const noexcept { return m_provenance.owner != 0u; }
private:
    schema::CBakedDataBlock m_block;
    schema::CDataBlockView m_view;
    SAuditReaders m_readers;
    SAuditProvenance m_provenance;
};

// Comparison checks facts in its serviced record chunks. The query-only form
// never grants usable adoption; standalone callers always inspect required facts.
SBaselineUsability baseline_usability(const schema::CDataBlockView& checked, const bool inspect_required = true) noexcept;

}   // namespace rendering::vulkan
