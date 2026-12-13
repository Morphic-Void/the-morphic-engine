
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
    return (a.scope == b.scope) && (a.filter_flags == b.filter_flags) &&
        (a.format_filter.value == b.format_filter.value) && (a.format_filter.native_code == b.format_filter.native_code) &&
        (a.orientation_filter.value == b.orientation_filter.value) && (a.orientation_filter.native_code == b.orientation_filter.native_code);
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
