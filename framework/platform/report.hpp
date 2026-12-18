
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    report.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    18 Nov 26
//
//  Version-1 Platform report layout, limits and named collections.

#pragma once

#include "framework/platform/report_layout.inl"
#include "schema/data_block_view.hpp"

#include <cstring>

namespace platform::reports
{

inline constexpr std::uint32_t k_report_version = 1u;
inline constexpr platform_report_v1::PlatformNativeLimits k_native_limits{
    3u, 3u, 3u, 64u, 256u, 256u, 256u, 256u, 8192u, 16384u, 4096u, 32768u, 65536u };

inline constexpr platform_report_v1::PlatformSchemaLimits schema_limits(const schema::SDataOperationLimits limits) noexcept
{
    return { limits.inspected_source_bytes, limits.owned_bytes, limits.result_bytes, limits.work_credits,
        limits.document_nodes, limits.records, limits.depth };
}

// The supported baked layout is little-endian and contains no mode-value padding.
// Ordering by the complete encoded value preserves every raw qualifier and rational.
[[nodiscard]] inline int compare_modes(const platform_report_v1::PlatformDisplayModeValue& a,
    const platform_report_v1::PlatformDisplayModeValue& b) noexcept
{
    static_assert(std::has_unique_object_representations_v<platform_report_v1::PlatformDisplayModeValue>);
    return std::memcmp(&a, &b, sizeof(a));
}

[[nodiscard]] inline bool same_mode_context(const platform_report_v1::PlatformModeCatalogue& a,
    const platform_report_v1::PlatformModeCatalogue& b) noexcept
{
    return (a.applicable_fields == b.applicable_fields) && (a.expected_fields == b.expected_fields) &&
        (a.scope == b.scope) && (a.filter_flags == b.filter_flags) &&
        (a.format_filter.value == b.format_filter.value) && (a.format_filter.native_code == b.format_filter.native_code) &&
        (a.orientation_filter.value == b.orientation_filter.value) && (a.orientation_filter.native_code == b.orientation_filter.native_code);
}

// Enumeration coverage is independent of the field coverage of returned rows.
// A failing enumeration can retain earlier records. A successful enumeration
// may also omit unresolved providers. Compare counts before mode compaction.
enum class ECollectionCoverage { complete, partial, unsupported, unavailable, failed, inapplicable };

[[nodiscard]] inline constexpr ECollectionCoverage collection_coverage(
    const platform_report_v1::PlatformQueryResult& query, const std::uint32_t retained) noexcept
{
    using Status = platform_report_v1::PlatformQueryStatus;
    if (query.status == Status::success)
    {
        return (retained == query.returned_count) ? ECollectionCoverage::complete : ECollectionCoverage::partial;
    }
    if (retained) return ECollectionCoverage::partial;
    switch (query.status)
    {
        case Status::unsupported: return ECollectionCoverage::unsupported;
        case Status::not_applicable: return ECollectionCoverage::inapplicable;
        case Status::blocked:
        case Status::unavailable: return ECollectionCoverage::unavailable;
        default: return ECollectionCoverage::failed;
    }
}

// Compute per physical axis from signal pixels before rotation. Zero marks
// missing dimensions or an estimate outside the representable range.
inline constexpr std::uint32_t estimated_millidpi(const std::uint32_t pixels, const std::uint32_t millimetres) noexcept
{
    if (!millimetres) return 0u;
    const std::uint64_t scaled = (UINT64_C(25400) * pixels) + (millimetres >> 1u);
    const std::uint64_t density = scaled / millimetres;
    return (density <= UINT32_MAX) ? static_cast<std::uint32_t>(density) : 0u;
}

inline constexpr std::uint64_t common_divisor(std::uint64_t a, std::uint64_t b) noexcept
{
    while (b)
    {
        const std::uint64_t remainder = a % b;
        a = b;
        b = remainder;
    }
    return a;
}

// Inventory and consistency native_flags encode the negotiated RandR
// version. Zero means the server lacks the extension.
inline constexpr std::uint32_t randr_version(const std::uint32_t major, const std::uint32_t minor) noexcept
{
    return (major << 16u) | minor;
}

inline constexpr std::uint32_t randr_signal_fields = platform_report_v1::PlatformSignalFields::extent |
    platform_report_v1::PlatformSignalFields::physical_refresh | platform_report_v1::PlatformSignalFields::scan |
    platform_report_v1::PlatformSignalFields::rotation;

inline constexpr std::uint32_t randr_signal_expected(const platform_report_v1::PlatformTiming timing) noexcept
{
    return (timing == platform_report_v1::PlatformTiming::absent) ?
        (randr_signal_fields & ~platform_report_v1::PlatformSignalFields::physical_refresh) : randr_signal_fields;
}

inline constexpr std::uint32_t randr_mode_fields = platform_report_v1::PlatformModeFields::extent |
    platform_report_v1::PlatformModeFields::scan | platform_report_v1::PlatformModeFields::refresh;

// A mode without supplied timing has no refresh obligation. A supplied
// timing that cannot be converted still carries the catalogue expectation.
inline constexpr std::uint32_t mode_expected(const platform_report_v1::PlatformModeCatalogue& list,
    const platform_report_v1::PlatformDisplayModeValue& mode) noexcept
{
    return (mode.timing == platform_report_v1::PlatformTiming::absent) ?
        (list.expected_fields & ~platform_report_v1::PlatformModeFields::refresh) : list.expected_fields;
}

namespace windows
{
using namespace platform_report_v1;

inline constexpr std::uint32_t desktop_fields = PlatformDesktopFields::rectangle | PlatformDesktopFields::format |
    PlatformDesktopFields::depth;
inline constexpr std::uint32_t settings_fields = PlatformDesktopFields::rectangle | PlatformDesktopFields::depth |
    PlatformDesktopFields::refresh | PlatformDesktopFields::rotation | PlatformDesktopFields::scaling;
inline constexpr std::uint32_t signal_fields = PlatformSignalFields::extent | PlatformSignalFields::reported_refresh |
    PlatformSignalFields::physical_refresh | PlatformSignalFields::scan | PlatformSignalFields::rotation | PlatformSignalFields::scaling;
inline constexpr std::uint32_t gdi_fields = PlatformModeFields::extent | PlatformModeFields::refresh |
    PlatformModeFields::depth | PlatformModeFields::scan | PlatformModeFields::rotation;
inline constexpr std::uint32_t dxgi_fields = PlatformModeFields::extent | PlatformModeFields::refresh |
    PlatformModeFields::scan | PlatformModeFields::scaling;

inline constexpr std::uint32_t desktop_expected(const std::uint32_t format) noexcept
{
    return ((format >= 1u) && (format <= 4u)) ? desktop_fields : (desktop_fields & ~PlatformDesktopFields::depth);
}

inline constexpr std::uint32_t signal_expected(const std::uint32_t profile, const std::uint32_t flags) noexcept
{
    return ((profile & 0x40u) && (flags & 0x10u)) ? (signal_fields | PlatformSignalFields::virtual_refresh) : signal_fields;
}

inline void catalogue_fields(PlatformModeCatalogue& row, const bool dxgi) noexcept
{
    row.expected_fields = dxgi ? dxgi_fields : gdi_fields;
    row.applicable_fields = row.expected_fields | PlatformModeFields::scaling;
    row.preferred = { -1, 0, 0u };
}
}

inline void identity_permissions(platform_report_v1::PlatformNativeIdentity& row) noexcept
{
    using namespace platform_report_v1;
    using I = PlatformNativeIdentityKind;
    using namespace PlatformIdentityUses;
    if ((row.kind == I::windows_adapter_device_path) || (row.kind == I::windows_monitor_device_path) ||
        (row.kind == I::windows_monitor_interface_name))
    {
        row.scope = PlatformIdentityScope::persistent;
        row.permitted_uses = inspection | historical;
    }
    else if ((row.kind <= I::windows_ccd_target) || (row.kind >= I::drm_primary))
    {
        row.scope = PlatformIdentityScope::system;
        row.permitted_uses = inspection | correlation;
    }
    else
    {
        row.scope = PlatformIdentityScope::session;
        row.permitted_uses = (row.kind >= I::randr_provider) ? (inspection | correlation) : inspection;
    }
}

// These are qualifications of an admitted observation. Consumers decide
// which known limitations they can tolerate for a particular use.
enum class EQueryEvidence { observed, reduced_profile, unsupported, inapplicable, incomplete };

[[nodiscard]] EQueryEvidence query_evidence(const platform_report_v1::PlatformQueryResult& query) noexcept;

[[nodiscard]] inline constexpr bool expects_connection(const platform_report_v1::PlatformQueryProfile profile) noexcept
{
    return profile == platform_report_v1::PlatformQueryProfile::windows_desktop_discovery_v1;
}

enum class EIndex { fact_id, none };

struct SCollection : schema::SCollectionName
{
    EIndex index;
};

template<typename T>
struct TCollection : SCollection
{
    using Record = T;
};

namespace collections
{
#define MV_PLATFORM_COLLECTION(field, record, name, policy) \
    inline constexpr char field##_type[] = #record; \
    inline constexpr TCollection<platform_report_v1::record> field{ { { field##_type, name }, EIndex::policy } };
#include "framework/platform/report_collections.def"
#undef MV_PLATFORM_COLLECTION
}

inline constexpr SCollection k_collections[]{
#define MV_PLATFORM_COLLECTION(field, record, name, policy) collections::field,
#include "framework/platform/report_collections.def"
#undef MV_PLATFORM_COLLECTION
};

[[nodiscard]] inline CByteConstView schema_source() noexcept
{
    static constexpr char source[] =
#include "framework/platform/report_types.inl"
    ;
    return { reinterpret_cast<const std::uint8_t*>(source), (sizeof(source) - 1u), 1u };
}

}   //  namespace platform::reports
