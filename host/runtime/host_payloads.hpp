
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    host_payloads.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    20 Oct 26
//
//  Host-private worker exchanges and retained storage; bindings belong to the component.

#pragma once

#ifndef HOST_PAYLOADS_HPP_INCLUDED
#define HOST_PAYLOADS_HPP_INCLUDED

#include "framework/system/storage_type_bindings.hpp"
#include "framework/module/module_messages.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include <cstddef>
#include <cstdint>

#include "framework/assets/asset_messages.hpp"
#include "host/assets/asset_storage.hpp"
#include "framework/assets/schema_messages.hpp"
#include "foundation/schema/schema.hpp"
#include <atomic>
#include "host/filesystem/filesystem_image.hpp"

//==============================================================================
//  File I/O: borrowed Host inputs and worker completions
//  FileLoadResult identifies an owning reply whose payload is ByteStorage.
//==============================================================================

struct FileLoadRequest
{
    const char* file;
    std::size_t alignment{ 16u };
    std::uint64_t maximum_input_bytes{ 0u };
    EAssetReadPolicy read_policy{ EAssetReadPolicy::default_policy };
};
static_assert(sizeof(FileLoadRequest) <= 48u);

struct FileSaveRequest { const char* file; CByteConstView view; };

struct FileLoadResult {};

struct FileSaveResult { bool success; };

//==============================================================================
//  Retained document storage
//==============================================================================

struct BakedDocumentAsset { CBakedDocumentBlock block; };

struct LiveDocumentAsset { CLiveDocument document; };

//==============================================================================
//  Schema conditioning and processing
//==============================================================================

//  Nominated schema conditioning and retirement use only Host-owned state.
struct SchemaConditioning
{
    schema::CPreparedSchema prepared;
    SchemaPrepareRequest request;
    CByteConstView source;
    schema::SPreparationDiagnostic diagnostic;
};

struct SchemaConditionWork { SchemaConditioning* state{ nullptr }; bool retire{ false }; };

struct SchemaConditionResult { bool retire{ false }; };

struct SchemaOutputAsset
{
    const CBakedDocumentBlock* document{};
    const SSchemaOutputV1* descriptor{};
};

namespace host
{
struct SchemaProcessConditioning
{
    void execute() noexcept;
    CErasedOwner envelope;
    schema::SSchemaProcessSource sources[3];
    schema::SSchemaAssemblyPlan plan;
    schema::SDataOperationLimits limits;
    CBakedDocumentBlock* output{};
    memory::CMemoryContext* parent{};
    std::atomic<bool>* stop{};
    modules::SEligibleBudgetAnchor deadline;
    modules::SHostRestrictionReader restriction;
    ESchemaProcessStatus status{ ESchemaProcessStatus::invalid_schema };
    SSchemaProcessFailure failure;
    std::uint64_t client{}, request{};
};

}   // namespace host

struct SchemaProcessWork
{
    host::SchemaProcessConditioning* process{};
    CBakedDocumentBlock* reclaim{};
};

struct SchemaProcessDone { bool reclaimed{}; };

//==============================================================================
//  Bundle build and preparation
//==============================================================================

//  The worker borrows a private Host capture; the completion owns full storage.
struct BundleBuildWork { const filesystem_image::CBakeInput* input{ nullptr }; };

struct BundleBuildResult
{
    CBakedDocumentBlock block;
    bundle::SBuildResult result{ bundle::EBuildStatus::allocation_failed };
    bundle::CBundleView view; //  Successful builder validation, backed by block.
};

//  Host-owned, address-stable work storage. Only the conditioning worker may
//  access it between dispatch and completion; no live-image nodes are borrowed.
struct BundlePreparation
{
    CByteBuffer loaded;
    CBakedDocumentBlock block;
    bundle::CBundleView view;
    filesystem_image::CBundleDirectory directory;
};

struct BundlePrepareWork { BundlePreparation* preparation{ nullptr }; };

struct BundlePrepareResult { EAssetStatus status{ EAssetStatus::conditioning_failed }; };

//  Only the Host creates these carriers, with a backing lease on their record.
struct BorrowedBundleAsset { AssetResult view; };

//==============================================================================
//  Document conditioning: borrowed Host inputs and owning worker output
//==============================================================================

enum class EDocumentSource : std::uint8_t { text = 0, baked, live };

union DocumentConditionSource
{
    CByteConstView text;
    CBakedDocument baked;
    const CLiveDocument* live;

    DocumentConditionSource() noexcept : text{} {}
    explicit DocumentConditionSource(const CByteConstView& value) noexcept : text{ value } {}
    explicit DocumentConditionSource(const CBakedDocument& value) noexcept : baked{ value } {}
    explicit DocumentConditionSource(const CLiveDocument* const value) noexcept : live{ value } {}
};

//  The Host owns every object referenced here until the worker completes.
struct DocumentConditionRequest
{
    DocumentConditionSource source;
    const CDocumentWriteOptions* options{ nullptr };
    CDocumentParseOptions policy{};
    EDocumentSource kind{ EDocumentSource::text };
    bool write_json{ false };

    void set_text_source(const CByteConstView& value) noexcept
    {
        source = DocumentConditionSource{ value };
        kind = EDocumentSource::text;
    }

    void set_baked_source(const CBakedDocument& value) noexcept
    {
        source = DocumentConditionSource{ value };
        kind = EDocumentSource::baked;
    }

    void set_live_source(const CLiveDocument* const value) noexcept
    {
        source = DocumentConditionSource{ value };
        kind = EDocumentSource::live;
    }
};

struct DocumentConditionStorage
{
    CBakedDocumentBlock baked;
    CByteBuffer text;

    [[nodiscard]] memory::SMemoryAttribution memory_attribution() const noexcept
    {
        return memory::combine_memory_attribution(baked.memory_attribution(), text.memory_attribution());
    }

    void unsafe_replace_memory_context_without_accounting(
        memory::CMemoryContext* const expected_source, memory::CMemoryContext* const target) noexcept
    {
        baked.unsafe_replace_memory_context_without_accounting(expected_source, target);
        text.unsafe_replace_memory_context_without_accounting(expected_source, target);
    }
};

struct DocumentConditionResult
{
    DocumentConditionStorage storage;
    EAssetStatus status{ EAssetStatus::conditioning_failed };
    EDocumentPolicyStatus policy{ EDocumentPolicyStatus::unexamined };
    std::uint32_t findings{ 0u };
};

//==============================================================================
//  Module worker exchange
//  Only the Host and its worker need the complete job definition.
//==============================================================================

namespace host { struct SModuleWork; }

//  The Host keeps the record and inputs stable until completion. Only the worker
//  mutates the job while it is borrowed; no client supplies this pointer.
struct ModuleWorkRequest { host::SModuleWork* work{ nullptr }; };

struct ModuleWorkResult { modules::EModuleStatus status{ modules::EModuleStatus::invalid_request }; };

//==============================================================================
//  Module inventory and filesystem scans
//==============================================================================

namespace host { class CModuleInventory; }
struct InventoryReadRequest
{
    const char* locator{};
    const filesystem_image::CImage* image{};
    host::CModuleInventory* inventory{};
};

struct InventoryReadResult { bool valid{}; };

struct FilesystemScanRequest { const filesystem_image::SRootScan* root{ nullptr }; };

struct FilesystemScanResult
{
    CLiveDocument document;
    filesystem_image::EScanStatus status{ filesystem_image::EScanStatus::allocation_failed };
};

namespace threading
{

template<> struct TMessagePayload<FileLoadResult> { using type = ByteStorage; };

}   //  namespace threading

#endif  //  HOST_PAYLOADS_HPP_INCLUDED
