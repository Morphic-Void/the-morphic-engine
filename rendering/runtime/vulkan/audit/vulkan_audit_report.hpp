
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_audit_report.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    06 Dec 26
//
//  Fixed logical audit authoring, validation, independent copying and strict JSON inspection.

#pragma once

#include "runtime/vulkan/audit/vulkan_audit_query.hpp"
#include "runtime/vulkan/audit/vulkan_audit_layout.inl"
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
bool associate_platform(SAuditFacts& facts, const schema::CDataBlockView& platform, const SAuditProvenance& provenance) noexcept;

inline constexpr char k_association_type[] = "VulkanAuditAssociation";
namespace audit_collections
{
inline constexpr schema::SCollectionName devices{ "VulkanAuditDevice", "vulkan_devices" };
inline constexpr schema::SCollectionName properties{ "VulkanAuditPhysicalDeviceProperties", "vulkan_properties" };
inline constexpr schema::SCollectionName features{ "VulkanAuditPhysicalDeviceFeatures", "vulkan_features" };
inline constexpr schema::SCollectionName heaps{ "VulkanAuditMemoryHeap", "vulkan_heaps" };
inline constexpr schema::SCollectionName memory_types{ "VulkanAuditMemoryType", "vulkan_memory_types" };
inline constexpr schema::SCollectionName queues{ "VulkanAuditQueueFamilyProperties", "vulkan_queues" };
inline constexpr schema::SCollectionName formats{ "VulkanAuditFormat", "vulkan_formats" };
inline constexpr schema::SCollectionName extensions{ "VulkanAuditExtension", "vulkan_extensions" };
inline constexpr schema::SCollectionName layers{ "VulkanAuditLayer", "vulkan_layers" };
inline constexpr schema::SCollectionName queries{ "VulkanAuditQuery", "vulkan_queries" };
inline constexpr schema::SCollectionName associations{ k_association_type, "vulkan_associations" };
inline constexpr schema::SCollectionName diagnostics{ "VulkanAuditDiagnostic", "vulkan_diagnostics" };
}

// Published only on successful validation, for that exact view generation.
// Vulkan-only reports leave the Platform reader unbound.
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
