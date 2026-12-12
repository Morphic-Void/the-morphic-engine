
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_audit_report.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    06 Dec 26
//
//  Fixed logical audit authoring, validation, independent copying and strict JSON inspection.

#pragma once

#include "runtime/vulkan_audit_query.hpp"
#include "runtime/vulkan_audit_layout.inl"
#include "framework/platform/report_validation.hpp"
#include "schema/data_copy.hpp"
#include "data_model/document_writer.hpp"

namespace rendering::vulkan
{

struct SAuditProvenance
{
    std::uint64_t owner{}, capture{};
    EQueryStatus platform_status{ EQueryStatus::not_requested };
    platform::reports::SCaptureIdentity platform;
    std::uint64_t revision{};
    std::uint32_t platform_service_status{};
    platform::reports::SProviderStatus provider_status;
};

CByteConstView audit_schema_source() noexcept;
bool author_audit(const SAuditFacts& facts, const SAuditProvenance& provenance, CLiveDocument& document) noexcept;
bool associate_platform(SAuditFacts& facts, const schema::CDataBlockView& platform) noexcept;
// Only an owned export of an already validated canonical Platform report is admitted.
bool prepare_platform_modes(CLiveDocument& document, const schema::CResolvedTypes& canonical) noexcept;

// Published only on successful validation, for that exact view generation.
// Vulkan-only reports leave the Platform reader unbound.
inline constexpr char k_association_type[] = "VulkanAuditAssociation";
using CAssociationReader = schema::TDataRecordReader<rendering_audit_v1::VulkanAuditAssociation, k_association_type>;
struct SAuditReaders
{
    CAssociationReader associations;
    platform::reports::CModeReader modes;
};

bool validate_audit(const schema::CDataBlockView& view, const SAuditProvenance& provenance) noexcept;
// The same strict validation with a durable distinction between rejected input
// and resource exhaustion. The latter never authorises replacing a saved file.
bool validate_audit(const schema::CDataBlockView& view, const SAuditProvenance& provenance,
    const schema::SDataOperationLimits limits, schema::SDataOperationDiagnostic& diagnostic, SAuditReaders& readers) noexcept;
CDocumentWriteResult inspect_audit(const schema::CDataBlockView& view) noexcept;

}   //  namespace rendering::vulkan
