
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    asset_messages.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    20 Oct 26
//
//  Public asset and bundle requests, borrowed views and completions.

#pragma once

#ifndef ASSET_MESSAGES_HPP_INCLUDED
#define ASSET_MESSAGES_HPP_INCLUDED

#include "framework/system/system_ids.hpp"
#include <cstddef>
#include <cstdint>

#include "foundation/assets/asset_id.hpp"
#include "foundation/assets/bundle.hpp"
#include "foundation/containers/ByteBuffers.hpp"
#include "foundation/containers/StringBuffers.hpp"
#include "foundation/data_model/baked_document.hpp"
#include "foundation/data_model/live_document.hpp"
#include "foundation/data_model/document_findings.hpp"
#include "foundation/data_model/document_writer.hpp"
#include "foundation/image/codec/tga.hpp"
#include "foundation/image/image_view.hpp"
#include "foundation/system/erased_owner_registration.hpp"
#include "foundation/system/system_type_registration.hpp"
#include "foundation/platform/filesystem/file_diagnostics.hpp"

//==============================================================================
//  Client-to-Host asset requests and shared settings
//  Asset operations keep ownership in the Host. Returned views do not extend
//  lifetime, and callers must not mutate an asset while an operation reads it.
//==============================================================================

enum class EAssetFileFormat : std::uint8_t { raw = 0, baked, json, tga };

enum class EAssetRetention : std::uint8_t { discard = 0, source, baked };

enum class EAssetReadPolicy : std::uint8_t { default_policy = 0, backing_file };

enum class EAssetStatus : std::uint8_t
{
    success = 0,
    invalid_request,
    invalid_asset,
    allocation_failed,
    read_failed,
    conditioning_failed,
    policy_rejected,
    write_failed,
    delivery_failed,
    busy,
    not_found,
    empty_file,
    limit_exceeded
};

struct AssetSaveSettings
{
    EAssetFileFormat format{ EAssetFileFormat::baked };
    image::codec::tga::EncodeOptions image{};
    CDocumentWriteOptions document{ EDocumentWriteMode::strict_json };
};

//==============================================================================
//  Document transfer and file requests
//==============================================================================

template<typename T>
struct TAssetTransferStorage
{
    T value;
    CSimpleString file;

    [[nodiscard]] memory::SMemoryAttribution memory_attribution() const noexcept
    {
        return memory::combine_memory_attribution(value.memory_attribution(), file.memory_attribution());
    }

    void unsafe_replace_memory_context_without_accounting(
        memory::CMemoryContext* const expected_source, memory::CMemoryContext* const target) noexcept
    {
        value.unsafe_replace_memory_context_without_accounting(expected_source, target);
        file.unsafe_replace_memory_context_without_accounting(expected_source, target);
    }
};

template<typename T>
struct TAssetTransferRequest
{
    TAssetTransferStorage<T> storage;
    AssetSaveSettings settings;

    //  Retention::baked requests conditioning even when save is false.
    EAssetRetention retention{ EAssetRetention::source };
    bool save{ false };

    //  Source storage metadata, used only by ImageAssetTransfer. Encoding uses settings.image.
    image::codec::tga::decoded_image_desc description{ image::codec::tga::decoded_image_desc::RGBA };
    bool storage_bottom_up{ false };
};

using RawAssetTransfer = TAssetTransferRequest<CByteBuffer>;
using ImageAssetTransfer = TAssetTransferRequest<CByteRectBuffer>;

//  Transfers the complete logical buffer, including bytes after the document.
using BakedAssetTransfer = TAssetTransferRequest<CBakedDocumentBlock>;
using LiveAssetTransfer = TAssetTransferRequest<CLiveDocument>;

struct AssetLoadRequest
{
    std::uint32_t size{ sizeof(AssetLoadRequest) }, version{ 1u };
    //  Logical image path, or native: followed by an absolute UTF-8 native path.
    //  Native loads use normal conditioning/retention without image caching.
    CSimpleString file;
    EAssetFileFormat format{ EAssetFileFormat::raw };
    std::size_t alignment{ 16u };
    CDocumentParseOptions policy{};
    bool decode_top_down{ true };
    EAssetReadPolicy read_policy{ EAssetReadPolicy::default_policy };
    std::uint64_t maximum_input_bytes{ 0u };
};
static_assert(std::is_standard_layout_v<AssetLoadRequest>);
static_assert(offsetof(AssetLoadRequest, size) == 0u);
static_assert(offsetof(AssetLoadRequest, version) == 4u);
static_assert(offsetof(AssetLoadRequest, file) == 8u);

//  This envelope owns the filename, but only borrows the retained source asset.
struct AssetSaveRequest
{
    CSimpleString file;
    CAssetId source{};
    AssetSaveSettings settings;
};

//==============================================================================
//  Bundle paths and requests
//==============================================================================

//  Owning path groups keep all nested allocations visible to erased transport.
struct BundleLoadPaths
{
    CSimpleString file;
    CSimpleString root;

    [[nodiscard]] memory::SMemoryAttribution memory_attribution() const noexcept
    {
        return memory::combine_memory_attribution(file.memory_attribution(), root.memory_attribution());
    }
    void unsafe_replace_memory_context_without_accounting(
        memory::CMemoryContext* const source, memory::CMemoryContext* const target) noexcept
    {
        file.unsafe_replace_memory_context_without_accounting(source, target);
        root.unsafe_replace_memory_context_without_accounting(source, target);
    }
};

struct BundleBakePaths
{
    CSimpleString source_root;
    CSimpleString subdirectory; //  Empty selects the entire source root.
    CSimpleString root;

    [[nodiscard]] memory::SMemoryAttribution memory_attribution() const noexcept
    {
        return memory::combine_memory_attribution(source_root.memory_attribution(),
            memory::combine_memory_attribution(subdirectory.memory_attribution(), root.memory_attribution()));
    }
    void unsafe_replace_memory_context_without_accounting(
        memory::CMemoryContext* const source, memory::CMemoryContext* const target) noexcept
    {
        source_root.unsafe_replace_memory_context_without_accounting(source, target);
        subdirectory.unsafe_replace_memory_context_without_accounting(source, target);
        root.unsafe_replace_memory_context_without_accounting(source, target);
    }
};

struct BundleLoadRequest { BundleLoadPaths paths; };

struct BundleBakeRequest { BundleBakePaths paths; };

struct BundleReferenceRequest { CAssetId source{}; };

//==============================================================================
//  Asset acquisition, release and disposal
//==============================================================================

//  Host-issued acquisition identities are distinct from asset identities and
//  are never reused during a service lifetime. Only the acquiring client may
//  release one. Copying a view or token does not acquire another reference.
class CAssetAcquisitionId
{
public:
    constexpr CAssetAcquisitionId() noexcept = default;
    explicit constexpr CAssetAcquisitionId(const std::uint64_t value) noexcept : m_value{ value } {}
    [[nodiscard]] constexpr std::uint64_t query_value() const noexcept { return m_value; }
    [[nodiscard]] explicit constexpr operator bool() const noexcept { return m_value != 0u; }
    [[nodiscard]] constexpr std::int32_t relationship(const CAssetAcquisitionId other) const noexcept
    {
        return (m_value < other.m_value) ? -1 : ((m_value > other.m_value) ? 1 : 0);
    }
    [[nodiscard]] constexpr bool operator==(const CAssetAcquisitionId other) const noexcept { return m_value == other.m_value; }
    [[nodiscard]] constexpr bool operator!=(const CAssetAcquisitionId other) const noexcept { return !(*this == other); }
private:
    std::uint64_t m_value{ 0u };
};

enum class EAssetAcquireView : std::uint8_t { bytes = 0, bundle };

struct AssetAcquireRequest { CAssetId source{}; EAssetAcquireView view{ EAssetAcquireView::bytes }; };

struct AssetReleaseRequest { CAssetAcquisitionId acquisition{}; };

union AssetAcquiredViews
{
    CByteConstView bytes;
    bundle::CBundleView bundle;
    AssetAcquiredViews() noexcept : bytes{} {}
    explicit AssetAcquiredViews(const CByteConstView value) noexcept : bytes{ value } {}
    explicit AssetAcquiredViews(const bundle::CBundleView value) noexcept : bundle{ value } {}
};

//  Success pins immutable storage until release. This protects lifetime, not
//  concurrent mutation: callers must keep the source immutable while acquired.
//  Failed acquisition returns neither a token nor a view. Bundle closure and
//  pending disposal reject new acquisitions without invalidating admitted ones.
struct AssetAcquireResult
{
    CAssetAcquisitionId acquisition{};
    AssetAcquiredViews views;
    EAssetAcquireView view{ EAssetAcquireView::bytes };
    EAssetStatus status{ EAssetStatus::invalid_asset };
    [[nodiscard]] CByteConstView byte_view() const noexcept
    {
        return ((status == EAssetStatus::success) && (view == EAssetAcquireView::bytes)) ? views.bytes : CByteConstView{};
    }
    [[nodiscard]] bundle::CBundleView bundle_view() const noexcept
    {
        return ((status == EAssetStatus::success) && (view == EAssetAcquireView::bundle)) ? views.bundle : bundle::CBundleView{};
    }
};

//  Quiesce every user of the view before posting release. Success releases the
//  borrow only; asset disposal is separate. Invalid, stale or foreign tokens
//  return invalid_request without affecting any acquisition.
struct AssetReleaseResult { CAssetAcquisitionId acquisition{}; EAssetStatus status{ EAssetStatus::invalid_request }; };

//  Callers quiesce unprotected views before disposal; acquired views remain valid
//  until release. Completion contains
//  no view; an accepted request prevents further saves using this identity.
struct AssetDisposeRequest { CAssetId asset{}; };

//==============================================================================
//  Host-to-client asset completions
//  Views borrow Host storage. Disposal returns only the identity and status.
//==============================================================================

struct AssetDisposeResult
{
    CAssetId asset{};
    EAssetStatus status{ EAssetStatus::invalid_asset };
};

struct BundleDisposedNotification { CAssetId asset{}; };

enum class EAssetKind : std::uint8_t { none = 0, raw, image, baked, live, file_diagnostic, bundle = 7 };

using AssetFileDiagnostic = platform::filesystem::SFileDiagnostic;

struct BakedAssetView
{
    memory::CMemoryConstView bytes; // Complete logical file or exact bundle-entry range.
    CBakedDocument document;        // Validated document prefix; appended bytes are opaque.
};

union AssetViews
{
    memory::CMemoryConstView bytes;
    BakedAssetView baked;
    bundle::CBundleView bundle;
    const image::CImageView* image;
    CLiveDocument* live;
    AssetFileDiagnostic file_diagnostic;

    AssetViews() noexcept : bytes{} {}
    explicit AssetViews(const memory::CMemoryConstView& value) noexcept : bytes{ value } {}
    explicit AssetViews(const BakedAssetView& value) noexcept : baked{ value } {}
    explicit AssetViews(const bundle::CBundleView& value) noexcept : bundle{ value } {}
    explicit AssetViews(const image::CImageView* const value) noexcept : image{ value } {}
    explicit AssetViews(CLiveDocument* const value) noexcept : live{ value } {}
    explicit AssetViews(const AssetFileDiagnostic& value) noexcept : file_diagnostic{ value } {}
};

struct AssetResult
{
    CAssetId asset{};
    AssetViews views;
    EAssetKind kind{ EAssetKind::none };
    EAssetStatus status{ EAssetStatus::invalid_request };
    EDocumentPolicyStatus document_policy{ EDocumentPolicyStatus::unexamined };
    std::uint32_t document_findings{ 0u };

    void set_file_diagnostic(const AssetFileDiagnostic& value, const EAssetStatus failure) noexcept
    {
        asset = {};
        views = AssetViews{ value };
        kind = EAssetKind::file_diagnostic;
        status = failure;
        document_policy = EDocumentPolicyStatus::unexamined;
        document_findings = 0u;
    }

    [[nodiscard]] bool is_valid_file_diagnostic() const noexcept
    {
        using namespace platform::filesystem;
        if ((kind != EAssetKind::file_diagnostic) || asset ||
            (document_policy != EDocumentPolicyStatus::unexamined) || (document_findings != 0u))
        {
            return false;
        }
        const AssetFileDiagnostic& diagnostic = views.file_diagnostic;
        if (!diagnostic.is_valid()) return false;
        const bool observed = (diagnostic.validity & k_file_observed_known) != 0u;
        const bool allowed = (diagnostic.validity & k_file_allowed_known) != 0u;
        const bool native_error = (diagnostic.validity & k_file_error_known) != 0u;
        //  ENOENT is 2 on the supported CRT/POSIX ABIs. Win32 supplies
        //  ERROR_FILE_NOT_FOUND (2) or ERROR_PATH_NOT_FOUND (3).
        const bool native_absence = ((diagnostic.domain == EFileErrorDomain::errno_value) && (diagnostic.native_error == 2u)) ||
            ((diagnostic.domain == EFileErrorDomain::win32) &&
                ((diagnostic.native_error == 2u) || (diagnostic.native_error == 3u)));
        switch (status)
        {
            case EAssetStatus::not_found:
            {
                return (diagnostic.operation == EFileOperation::open) && !observed && native_error && native_absence;
            }
            case EAssetStatus::empty_file:
            {
                return (diagnostic.operation == EFileOperation::none) && observed &&
                    (diagnostic.observed_bytes == 0u) && !native_error;
            }
            case EAssetStatus::limit_exceeded:
            {
                return (diagnostic.operation == EFileOperation::size) && observed && allowed &&
                    (diagnostic.allowed_bytes != 0u) && (diagnostic.observed_bytes > diagnostic.allowed_bytes) && !native_error;
            }
            case EAssetStatus::allocation_failed:
            {
                return (diagnostic.operation == EFileOperation::allocate) && !native_error &&
                    (!observed || !allowed || (diagnostic.allowed_bytes == 0u) ||
                        (diagnostic.observed_bytes <= diagnostic.allowed_bytes));
            }
            case EAssetStatus::read_failed:
            {
                if (observed && allowed && (diagnostic.allowed_bytes != 0u) &&
                    (diagnostic.observed_bytes > diagnostic.allowed_bytes))
                {
                    return false;
                }
                if (diagnostic.operation == EFileOperation::resolve)
                {
                    return !observed && !native_error;
                }
                if (diagnostic.operation == EFileOperation::open)
                {
                    return !observed && native_error && !native_absence;
                }
                if (diagnostic.operation == EFileOperation::size)
                {
                    return !observed && native_error;
                }
                if (diagnostic.operation == EFileOperation::close)
                {
                    return observed && native_error;
                }
                return (diagnostic.operation == EFileOperation::read) ||
                    (diagnostic.operation == EFileOperation::length_check);
            }
            default:
            {
                return false;
            }
        }
    }

    [[nodiscard]] AssetFileDiagnostic file_diagnostic() const noexcept
    {
        return is_valid_file_diagnostic() ? views.file_diagnostic : AssetFileDiagnostic{};
    }

    void set_raw_view(const memory::CMemoryConstView& value) noexcept
    {
        views = AssetViews{ value };
        kind = EAssetKind::raw;
    }

    void set_bundle_view(const bundle::CBundleView& value) noexcept
    {
        views = AssetViews{ value };
        kind = EAssetKind::bundle;
    }

    [[nodiscard]] bundle::CBundleView bundle_view() const noexcept
    {
        return (kind == EAssetKind::bundle) ? views.bundle : bundle::CBundleView{};
    }

    void set_baked_view(const BakedAssetView& value) noexcept
    {
        views = AssetViews{ value };
        kind = EAssetKind::baked;
    }

    void set_image_view(const image::CImageView* const value) noexcept
    {
        views = AssetViews{ value };
        kind = EAssetKind::image;
    }

    void set_live_view(CLiveDocument* const value) noexcept
    {
        views = AssetViews{ value };
        kind = EAssetKind::live;
    }

    [[nodiscard]] CByteConstView byte_view() const noexcept
    {
        if (kind == EAssetKind::bundle) return views.bundle.bytes();
        const memory::CMemoryConstView bytes = (kind == EAssetKind::raw) ? views.bytes :
            ((kind == EAssetKind::baked) ? views.baked.bytes : memory::CMemoryConstView{});
        return CByteConstView{ static_cast<const std::uint8_t*>(bytes.data()), bytes.count(), bytes.storage_alignment() };
    }

    [[nodiscard]] CBakedDocument document_view() const noexcept
    {
        return (kind == EAssetKind::baked) ? views.baked.document : CBakedDocument{};
    }

    //  Copy the published metadata; texel storage remains owned by the Host.
    [[nodiscard]] image::CImageView image_view() const noexcept
    {
        return ((kind == EAssetKind::image) && (views.image != nullptr)) ? *views.image : image::CImageView{};
    }

    [[nodiscard]] CLiveDocument* live_document() const noexcept
    {
        return (kind == EAssetKind::live) ? views.live : nullptr;
    }
};

static_assert(std::is_standard_layout_v<AssetViews> && std::is_trivially_copyable_v<AssetViews>);
static_assert(std::is_standard_layout_v<AssetResult> && std::is_trivially_copyable_v<AssetResult>);
static_assert(sizeof(AssetResult) <= 48u);
static_assert(alignof(AssetResult) == 8u);
static_assert(offsetof(AssetResult, asset) == 0u);
static_assert(offsetof(AssetResult, views) == 8u);
static_assert(offsetof(AssetResult, kind) == (8u + sizeof(AssetViews)));
static_assert(offsetof(AssetResult, status) == (offsetof(AssetResult, kind) + 1u));
static_assert(offsetof(AssetResult, document_policy) == (offsetof(AssetResult, kind) + 2u));
static_assert(offsetof(AssetResult, document_findings) == (offsetof(AssetResult, kind) + 4u));
static_assert(sizeof(AssetResult) == (offsetof(AssetResult, document_findings) + 4u));

//  Type bindings precede owning-payload eligibility.
MV_REGISTER_SYSTEM_TYPE(RawAssetTransfer, system_type_ids::raw_asset_transfer);
MV_REGISTER_SYSTEM_TYPE(ImageAssetTransfer, system_type_ids::image_asset_transfer);
MV_REGISTER_SYSTEM_TYPE(BakedAssetTransfer, system_type_ids::baked_asset_transfer);
MV_REGISTER_SYSTEM_TYPE(LiveAssetTransfer, system_type_ids::live_asset_transfer);
MV_REGISTER_SYSTEM_TYPE(AssetLoadRequest, system_type_ids::asset_load_request);
MV_REGISTER_SYSTEM_TYPE(AssetSaveRequest, system_type_ids::asset_save_request);
MV_REGISTER_SYSTEM_TYPE(AssetDisposeRequest, system_type_ids::asset_dispose_request);
MV_REGISTER_SYSTEM_TYPE(AssetDisposeResult, system_type_ids::asset_dispose_result);
MV_REGISTER_SYSTEM_TYPE(AssetResult, system_type_ids::asset_result);
MV_REGISTER_SYSTEM_TYPE(BundleDisposedNotification, system_type_ids::bundle_disposed_notification);
MV_REGISTER_SYSTEM_TYPE(BundleLoadRequest, system_type_ids::bundle_load_request);
MV_REGISTER_SYSTEM_TYPE(BundleBakeRequest, system_type_ids::bundle_bake_request);
MV_REGISTER_SYSTEM_TYPE(BundleReferenceRequest, system_type_ids::bundle_reference_request);
MV_REGISTER_SYSTEM_TYPE(AssetAcquireRequest, system_type_ids::asset_acquire_request);
MV_REGISTER_SYSTEM_TYPE(AssetAcquireResult, system_type_ids::asset_acquire_result);
MV_REGISTER_SYSTEM_TYPE(AssetReleaseRequest, system_type_ids::asset_release_request);
MV_REGISTER_SYSTEM_TYPE(AssetReleaseResult, system_type_ids::asset_release_result);

#define MV_ERASED_OWNER_PAYLOAD(type) MV_REGISTER_ERASED_OWNER_PAYLOAD(type);
#define MV_ERASED_OWNER_PAYLOAD_WITH_STORAGE(type, member) MV_REGISTER_ERASED_OWNER_PAYLOAD(type);
#include "framework/assets/asset_owner_payloads.def"
#undef MV_ERASED_OWNER_PAYLOAD_WITH_STORAGE
#undef MV_ERASED_OWNER_PAYLOAD

#endif  //  ASSET_MESSAGES_HPP_INCLUDED
