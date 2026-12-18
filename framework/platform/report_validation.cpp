
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    report_validation.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    18 Nov 26
//
//  Checks declarations, category-local IDs, rooted ranges, query outcomes and relationships before Host publication.

#include "framework/platform/report_validation.hpp"
#include "framework/platform/report.hpp"
#include "data_model/document_parser.hpp"
#include "schema/data_block_view.hpp"
#include "schema/types/type_compatibility.hpp"

#include <algorithm>
#include <cstring>
#include <new>

namespace platform::reports
{

using namespace platform_report_v1;

EQueryEvidence query_evidence(const PlatformQueryResult& query) noexcept
{
    using Q = PlatformQueryKind;
    using Status = PlatformQueryStatus;
    if (query.status == Status::success)
    {
        if ((query.api == PlatformQueryApi::windows_ccd) && (query.native_flags != 0x51u))
        {
            return EQueryEvidence::reduced_profile;
        }
        return (query.reason == PlatformQueryReason::none) ? EQueryEvidence::observed : EQueryEvidence::incomplete;
    }
    if ((query.status == Status::not_applicable) && (query.reason == PlatformQueryReason::none) &&
        (query.error_domain == PlatformErrorDomain::none) && !query.native_error && !query.call_count &&
        !query.attempts && !query.blocked_by_query_id && !query.returned_count)
    {
        return EQueryEvidence::inapplicable;
    }
    if ((query.status == Status::unsupported) && (query.reason == PlatformQueryReason::api_not_supported))
    {
        // The validator authenticates whole-backend unsupported discovery.
        if (query.kind == Q::inventory)
        {
            return EQueryEvidence::unsupported;
        }
        if (((query.kind == Q::adapter_description) || (query.kind == Q::output_description)) &&
            (query.api == PlatformQueryApi::windows_dxgi) && (query.subject_kind == PlatformSubjectKind::adapter) &&
            query.subject_id && (query.error_domain == PlatformErrorDomain::hresult) && (query.native_error == 0x887a0004u) &&
            query.call_count && query.attempts && !query.blocked_by_query_id && !query.returned_count)
        {
            return EQueryEvidence::unsupported;
        }
    }
    return EQueryEvidence::incomplete;
}

static bool separate_definition(const schema::CResolvedTypes& actual, const schema::CResolvedTypes& canonical,
    const schema::CTypesIndex index, const std::uint32_t depth, std::uint64_t& credits) noexcept
{
    if (!credits || (depth > 256u))
    {
        return false;
    }
    --credits;
    schema::SDeclaration declaration;
    if (actual.declaration(index, declaration) && canonical.find_declaration(actual.name(declaration.name)).is_valid())
    {
        return false;
    }
    schema::SType type;
    if (!actual.type(index, type))
    {
        schema::SAssociation association;
        if (actual.association(index, association))
        {
            return !association.target.is_valid() || separate_definition(actual, canonical, association.target, (depth + 1u), credits);
        }
        schema::SInterface interface;
        if (!actual.interface_info(index, interface))
        {
            return false;
        }
        for (std::uint32_t i = 0u; i < interface.count; ++i)
        {
            schema::SInterfaceMember member;
            if (!actual.interface_member(actual.interface_member_at(index, i), member) ||
                !separate_definition(actual, canonical, member.declaration, (depth + 1u), credits))
            {
                return false;
            }
        }
        return true;
    }
    if (type.element_or_storage.is_valid() && !separate_definition(actual, canonical, type.element_or_storage, (depth + 1u), credits))
    {
        return false;
    }
    if (type.category == schema::ECategory::structure)
    {
        for (std::uint32_t i = 0u; i < type.count; ++i)
        {
            schema::SMember member;
            if (!actual.member(actual.member_at(index, i), member) ||
                !separate_definition(actual, canonical, member.type, (depth + 1u), credits))
            {
                return false;
            }
        }
    }
    if (type.category == schema::ECategory::bit_structure)
    {
        for (std::uint32_t i = 0u; i < type.count; ++i)
        {
            schema::SField field;
            if (!actual.field(actual.field_at(index, i), field) ||
                !separate_definition(actual, canonical, field.type, (depth + 1u), credits))
            {
                return false;
            }
        }
    }
    return true;
}

static bool expected_types(const schema::CResolvedTypes& expected, const schema::CDataBlockView& view,
    const bool section, CModeReader& modes) noexcept
{
    const schema::CResolvedTypes& actual = *view.types();
    if (!section && (expected.declaration_count() != actual.declaration_count()))
    {
        return false;
    }
    schema::CDeclarationCompatibility comparison{ expected, actual, schema::EDeclarationMatch::definition };
    for (std::uint32_t i = 0u; i < expected.declaration_count(); ++i)
    {
        const schema::CTypesIndex type = expected.declaration_at(i);
        if (comparison.compare_named(type, view, modes) != schema::ETypeMatchResult::match)
        {
            return false;
        }
    }
    std::uint64_t credits = schema::SDataOperationLimits{}.work_credits;
    for (std::uint32_t i = 0u; i < actual.declaration_count(); ++i)
    {
        schema::SDeclaration declaration;
        if (!actual.declaration(actual.declaration_at(i), declaration))
        {
            return false;
        }
        const CStringView name = actual.name(declaration.name);
        if ((name.length() >= 8u) && (std::memcmp(name.cstring(), "Platform", 8u) == 0) &&
            !expected.find_declaration(name).is_valid())
        {
            return false;
        }
        if (section && !expected.find_declaration(name).is_valid() &&
            !separate_definition(actual, expected, actual.declaration_at(i), 0u, credits))
        {
            return false;
        }
    }
    return true;
}

template<typename T>
static bool read(const schema::CDataBlockView& view, const schema::CDataEntryHandle handle,
    const std::uint32_t ordinal, T& result) noexcept
{
    schema::CDataValueView value;
    CByteConstView bytes;
    if (!view.value(handle, ordinal, value) || !view.bytes(value, bytes) || (bytes.size() != sizeof(T)))
    {
        return false;
    }
    std::memcpy(&result, bytes.data(), sizeof(T));
    return true;
}

//==============================================================================
//  Report table indexing
//==============================================================================

struct SRowIndex { std::uint32_t id, ordinal; };

struct STable
{
    schema::CDataEntryHandle entry;
    std::uint32_t count{};
    TPodVector<SRowIndex> index;

    bool bind_batch(const schema::CDataBlockView& view, const SCollection& collection, std::uint32_t& ordinal,
        bool& finished, bool& allocation_failed) noexcept
    {
        if (!ordinal)
        {
            entry = collection.find(view);
            finished = true;
            if (!entry) return true;
            schema::SDataEntryInfo info;
            if (!view.entry(entry, info) || !info.count)
            {
                return false;
            }
            count = info.count;
            if (collection.index == EIndex::none) return true;
            if (!index.resize(count))
            {
                allocation_failed = true;
                return false;
            }
            finished = false;
        }
        const std::uint32_t end = ordinal + std::min(64u, (count - ordinal));
        for (; ordinal < end; ++ordinal)
        {
            schema::CDataValueView value;
            CByteConstView bytes;
            std::uint32_t id{};
            if (!view.value(entry, ordinal, value) || !view.bytes(value, bytes) || (bytes.size() < sizeof(id)))
            {
                return false;
            }
            std::memcpy(&id, bytes.data(), sizeof(id));
            if (!id || (id > INT32_MAX))
            {
                return false;
            }
            index[ordinal] = { id, ordinal };
        }
        if (ordinal != count) return true;
        finished = true;
        std::sort(index.data(), index.data() + count,
            [](const SRowIndex a, const SRowIndex b) noexcept { return a.id < b.id; });
        for (std::uint32_t i = 1u; i < count; ++i)
        {
            if (index[i - 1u].id == index[i].id)
            {
                return false;
            }
        }
        return true;
    }

    std::uint32_t find(const std::uint32_t id) const noexcept
    {
        if (!index.size()) return UINT32_MAX;
        const SRowIndex* const end = index.data() + index.size();
        const SRowIndex* const found = std::lower_bound(index.data(), end, id,
            [](const SRowIndex record, const std::uint32_t key) noexcept { return record.id < key; });
        return ((found != end) && (found->id == id)) ? found->ordinal : UINT32_MAX;
    }

    bool covers(const schema::SSpanReference span, const bool absent) const noexcept
    {
        //  Checked binding already established the exact element type, directory
        //  and bounds. Only one named collection per element type is admitted.
        return (span.first == 0) && (count == span.count) && (absent ? (span.collection_id == -1) : (span.collection_id >= 0));
    }
};

//==============================================================================
//  Row traversal and report evidence
//==============================================================================

enum class EFactTable { adapters, sources, displays, paths, catalogues, identities, monitors };

struct SRowCursor
{
    std::size_t table{};
    std::uint32_t ordinal{};
};

struct SQueryValidation
{
    TPodVector<std::uint32_t> parents;
    TPodVector<std::uint8_t> visited;
    std::uint64_t calls{};
    std::uint32_t ordinal{}, node{ UINT32_MAX };
    enum class EPhase { header, rows, descend, unwind } phase{ EPhase::header };
    bool gdi{}, dxgi{};
};

struct SEvidence
{
    struct SEndpoint { std::uint64_t luid; std::uint32_t endpoint; };
    TPodVector<std::uint8_t> reached, payload, source_paths, display_paths, has_luid;
    TPodVector<std::uint64_t> luids;
    TPodVector<SEndpoint> source_keys, target_keys;
    std::uint64_t work{ schema::SDataOperationLimits{}.work_credits };
    std::uint32_t reached_count{}, payload_count{}, member_count{};
    bool has_primary{}, has_primary_monitor{};
    TPodVector<std::uint32_t> xids;
    PlatformDeviceAddress primary_nodes[k_native_limits.adapters_per_backend]{};
    PlatformDeviceAddress connectors[k_native_limits.displays]{};
};

struct SReportTables
{
    const schema::CDataBlockView& view;
    STable adapters, sources, displays, paths, catalogues, modes, identities, bytes, queries, monitors, members, preferred;
    bool randr{}, complete_coverage{};
    std::uint32_t profile{};
    std::uint32_t inventory{}, providers{}, primary{}, monitor_query{};
    CModeReader mode_reader;
    // A successful DRI3 open is the root of a device-local sysfs lookup.
    // Index by resolved subject, independently of query and record order.
    std::uint32_t opens[k_native_limits.adapters_per_backend]{};
    std::uint32_t nodes[k_native_limits.adapters_per_backend]{};
    std::uint32_t connectors[k_native_limits.displays]{};

    bool device_query(const PlatformQueryResult& row) noexcept
    {
        const bool display = row.subject_kind == PlatformSubjectKind::display;
        const bool open = row.api == PlatformQueryApi::x11_dri3;
        const std::uint32_t index = display ? displays.find(row.subject_id) : adapters.find(row.subject_id);
        if (index >= (display ? k_native_limits.displays : k_native_limits.adapters_per_backend))
        {
            return false;
        }
        std::uint32_t& slot = display ? connectors[index] : (open ? opens[index] : nodes[index]);
        const bool success = row.status == PlatformQueryStatus::success;
        if (slot || (success != static_cast<bool>(row.returned_count)) ||
            (success && (open || display) && ((row.reason != PlatformQueryReason::none) ||
                (row.error_domain != PlatformErrorDomain::none))) ||
            (row.returned_count > ((open || display) ? 1u : 3u)) ||
            ((row.error_domain != PlatformErrorDomain::none) && (row.error_domain != PlatformErrorDomain::linux_errno) &&
                (!open || (row.error_domain != PlatformErrorDomain::x11))))
        {
            return false;
        }
        slot = success ? row.id : UINT32_MAX;
        return true;
    }

    template<typename T>
    bool lookup(const STable& table, const std::uint32_t id, T& result) const noexcept
    {
        const std::uint32_t i = table.find(id);
        return (i < table.count) && read(view, table.entry, i, result);
    }

    bool query(const std::uint32_t id) const noexcept { return queries.find(id) != UINT32_MAX; }

    bool fact_query(const std::uint32_t query_id, const PlatformQueryKind kind, const PlatformSubjectKind subject,
        const std::uint32_t id, const bool present, const bool allow_inventory = false) const noexcept
    {
        PlatformQueryResult row{};
        if (!lookup(queries, query_id, row) || (row.kind != kind) || (present && (row.status != PlatformQueryStatus::success)))
        {
            return false;
        }
        // EnumDisplayDevices monitor enumeration cannot supply adapter-level primary/attachment flags.
        if (allow_inventory && row.native_flags) return false;
        return ((row.subject_kind == subject) && (row.subject_id == id)) ||
            (allow_inventory && (row.subject_kind == PlatformSubjectKind::report) && !row.subject_id);
    }

    bool subject(const PlatformQueryResult& row) const noexcept
    {
        switch (row.subject_kind)
        {
            case PlatformSubjectKind::report:
            {
                return row.subject_id == 0u;
            }
            case PlatformSubjectKind::adapter:
            {
                return adapters.find(row.subject_id) != UINT32_MAX;
            }
            case PlatformSubjectKind::source:
            {
                return sources.find(row.subject_id) != UINT32_MAX;
            }
            case PlatformSubjectKind::display:
            {
                return displays.find(row.subject_id) != UINT32_MAX;
            }
            case PlatformSubjectKind::path:
            {
                return paths.find(row.subject_id) != UINT32_MAX;
            }
            case PlatformSubjectKind::mode_catalogue:
            {
                return catalogues.find(row.subject_id) != UINT32_MAX;
            }
            case PlatformSubjectKind::native_identity:
            {
                return identities.find(row.subject_id) != UINT32_MAX;
            }
            case PlatformSubjectKind::query:
            {
                return query(row.subject_id);
            }
        }
        return false;
    }

    bool provenance(const PlatformQueryResult& row) const noexcept
    {
        using Q = PlatformQueryKind;
        using A = PlatformQueryApi;
        using S = PlatformSubjectKind;
        if (randr)
        {
            if (row.kind == Q::device_identity)
            {
                return ((row.api == A::x11_dri3) && (row.subject_kind == S::adapter)) ||
                    ((row.api == A::linux_sysfs) && ((row.subject_kind == S::adapter) || (row.subject_kind == S::display)));
            }
            if (row.api != A::x11_randr) return false;
            switch (row.kind)
            {
                case Q::inventory:
                {
                    return (row.id == inventory) && (row.subject_kind == S::report);
                }
                case Q::consistency_check:
                {
                    return row.subject_kind == S::report;
                }
                case Q::provider_inventory:
                {
                    return (row.id == providers) && (row.subject_kind == S::report);
                }
                case Q::logical_monitors:
                {
                    return (row.id == monitor_query) && (row.subject_kind == S::report);
                }
                case Q::primary_output:
                {
                    return (row.id == primary) && (row.subject_kind == S::report);
                }
                case Q::source_identity:
                case Q::source_transform:
                {
                    return row.subject_kind == S::source;
                }
                case Q::adapter_description:
                {
                    return row.subject_kind == S::adapter;
                }
                case Q::display_identity:
                case Q::output_properties:
                case Q::mode_catalogue:
                {
                    return row.subject_kind == S::display;
                }
                default:
                {
                    return false;
                }
            }
        }
        switch (row.kind)
        {
            case Q::inventory:
            case Q::consistency_check:
            {
                return (row.api == A::windows_ccd) && (row.subject_kind == S::report);
            }
            case Q::adapter_identity:
            {
                return (row.api == A::windows_display_device_info) && (row.subject_kind == S::adapter);
            }
            case Q::source_identity:
            {
                return (row.api == A::windows_display_device_info) && (row.subject_kind == S::source);
            }
            case Q::display_identity:
            {
                return (row.api == A::windows_display_device_info) && (row.subject_kind == S::display);
            }
            case Q::current_desktop_settings:
            {
                return (row.api == A::windows_gdi_settings) && (row.subject_kind == S::source);
            }
            case Q::desktop_annotation:
            {
                return row.api == A::windows_gdi_devices;
            }
            case Q::adapter_output_inventory:
            case Q::adapter_description:
            case Q::output_description:
            {
                return row.api == A::windows_dxgi;
            }
            case Q::mode_catalogue:
            {
                return ((row.api == A::windows_dxgi) || (row.api == A::windows_gdi_settings)) &&
                    (row.subject_kind == S::mode_catalogue);
            }
            default:
            {
                return false;
            }
        }
    }

    bool prepare_evidence(SEvidence& facts) const noexcept;
    bool evidence_row(SEvidence& facts, const PlatformReportHeader& header, const EFactTable table, const std::uint32_t i) const noexcept;
    bool outcomes(const PlatformReportHeader& header, SQueryValidation& state, bool& finished) noexcept;
    bool topology_row(const EFactTable table, const std::uint32_t i) const noexcept;
    struct SModes
    {
        struct SList { PlatformModeCatalogue catalogue; const std::uint8_t* first; };
        TPodVector<SList> lists;
        TPodVector<std::uint32_t> owners;
        bool listed[k_native_limits.displays]{};
        std::uint32_t references{};
        PlatformSignalState active{};
        std::uint64_t raw{};
        std::uint32_t reached{}, catalogue{}, ordinal{};
        PlatformDisplayModeValue previous{};
    };
    bool mode_batch(SModes& cursor) const noexcept;
};

bool SReportTables::outcomes(const PlatformReportHeader& header, SQueryValidation& state, bool& finished) noexcept
{
    using Phase = SQueryValidation::EPhase;
    if (state.phase == Phase::header)
    {
        PlatformQueryResult core{}, check{};
        if (!lookup(queries, header.inventory_query_id, core) || !lookup(queries, header.consistency_query_id, check) ||
            (core.kind != PlatformQueryKind::inventory) || (check.kind != PlatformQueryKind::consistency_check) ||
            (core.api != (randr ? PlatformQueryApi::x11_randr : PlatformQueryApi::windows_ccd)) || (check.api != core.api) ||
            (core.subject_kind != PlatformSubjectKind::report) || (check.subject_kind != PlatformSubjectKind::report))
        {
            return false;
        }
        constexpr std::uint32_t full_profile = 0x51u, virtual_profile = 0x11u, basic_profile = 1u;
        profile = core.native_flags;
        if (!randr && (core.native_flags != full_profile) && (core.native_flags != virtual_profile) && (core.native_flags != basic_profile))
        {
            return false;
        }
        if (!randr && (core.native_flags != full_profile) && (header.coverage != PlatformCoverage::limited))
        {
            return false;
        }
        const bool normal = header.discovery == PlatformDiscovery::captured;
        if (normal)
        {
            if ((core.status != PlatformQueryStatus::success) || (check.status != core.status) ||
                (core.native_flags != check.native_flags))
            {
                return false;
            }
        }
        else if (randr)
        {
            if ((header.coverage != PlatformCoverage::limited) || (header.discovery != PlatformDiscovery::unsupported) ||
                (core.status != PlatformQueryStatus::unsupported) || (core.reason != PlatformQueryReason::api_not_supported) ||
                (check.status != PlatformQueryStatus::blocked) || (check.blocked_by_query_id != core.id) || (queries.count != 2u))
            {
                return false;
            }
        }
        else if ((header.coverage != PlatformCoverage::limited) ||
            (core.status != ((header.discovery == PlatformDiscovery::unsupported) ?
                PlatformQueryStatus::unsupported : PlatformQueryStatus::unavailable)) ||
            (core.error_domain != PlatformErrorDomain::win32) ||
            ((header.discovery == PlatformDiscovery::unsupported) ? ((core.native_error != 50u) || (core.reason != PlatformQueryReason::api_not_supported)) :
                ((core.native_error != 5u) || (core.reason != PlatformQueryReason::access_denied))) ||
            ((check.status != PlatformQueryStatus::blocked) && (check.status != PlatformQueryStatus::not_applicable)))
        {
            return false;
        }
        if (randr && ((check.native_flags != profile) || (profile > randr_version(1u, 6u)) ||
            (profile && (profile < randr_version(1u, 0u))) || (normal != (profile >= randr_version(1u, 3u)))))
        {
            return false;
        }
        if (randr && normal)
        {
            PlatformQueryResult provider{}, monitor{}, selection{};
            if (!lookup(queries, providers, provider) || (provider.kind != PlatformQueryKind::provider_inventory) ||
                !lookup(queries, monitor_query, monitor) || (monitor.kind != PlatformQueryKind::logical_monitors) ||
                !lookup(queries, primary, selection) || (selection.kind != PlatformQueryKind::primary_output) ||
                ((profile < randr_version(1u, 4u)) && ((provider.status != PlatformQueryStatus::blocked) ||
                    (provider.reason != PlatformQueryReason::api_not_supported))) ||
                ((profile < randr_version(1u, 5u)) && ((monitor.status != PlatformQueryStatus::blocked) ||
                    (monitor.reason != PlatformQueryReason::api_not_supported))) ||
                !monitors.covers(header.monitors, (monitor.status != PlatformQueryStatus::success)) ||
                (monitors.count != monitor.returned_count) || (adapters.count > provider.returned_count) ||
                (adapters.count && (provider.status != PlatformQueryStatus::success)) ||
                !adapters.covers(header.adapters, (!adapters.count && (provider.status != PlatformQueryStatus::success))) ||
                (complete_coverage && (collection_coverage(provider, adapters.count) != ECollectionCoverage::complete)) ||
                (catalogues.count != displays.count) ||
                (adapters.count > k_native_limits.adapters_per_backend) || (paths.count > displays.count))
            {
                return false;
            }
        }
        else if (providers || monitor_query || primary || !monitors.covers(header.monitors, true))
        {
            return false;
        }
        state.phase = Phase::rows;
    }
    if (state.phase == Phase::rows)
    {
        const std::uint32_t end = state.ordinal + std::min(64u, (queries.count - state.ordinal));
        for (; state.ordinal < end; ++state.ordinal)
        {
            const std::uint32_t i = state.ordinal;
            PlatformQueryResult q{};
            if (!read(view, queries.entry, i, q) || !subject(q) || !provenance(q))
            {
                return false;
            }
            if (randr && (q.kind == PlatformQueryKind::device_identity) && !device_query(q))
            {
                return false;
            }
            if (q.subject_kind == PlatformSubjectKind::report)
            {
                state.gdi |= q.kind == PlatformQueryKind::desktop_annotation;
                state.dxgi |= q.kind == PlatformQueryKind::adapter_output_inventory;
            }
            const bool blocked = (q.status == PlatformQueryStatus::blocked) || (q.status == PlatformQueryStatus::not_applicable);
            if ((q.kind < PlatformQueryKind::inventory) || (q.kind > PlatformQueryKind::device_identity) ||
                (q.api < PlatformQueryApi::windows_ccd) || (q.api > PlatformQueryApi::linux_sysfs) ||
                (q.status < PlatformQueryStatus::success) || (q.status > PlatformQueryStatus::not_applicable) ||
                (q.reason > PlatformQueryReason::topology_changed) || (q.error_domain > PlatformErrorDomain::linux_errno) ||
                ((q.error_domain != PlatformErrorDomain::none) && (randr != (q.error_domain >= PlatformErrorDomain::xcb))) ||
                (blocked && (q.call_count || q.attempts || q.elapsed_ns || q.returned_count)) || (!blocked && (!q.attempts || !q.call_count)) ||
                ((q.error_domain == PlatformErrorDomain::none) && q.native_error) ||
                ((header.coverage == PlatformCoverage::complete) && ((q.reason != PlatformQueryReason::none) ||
                    ((q.status != PlatformQueryStatus::success) && (q.status != PlatformQueryStatus::not_applicable)))))
            {
                return false;
            }
            state.calls += q.call_count;
            state.parents[i] = q.blocked_by_query_id ? queries.find(q.blocked_by_query_id) : UINT32_MAX;
            if (q.blocked_by_query_id && (!blocked || (state.parents[i] == UINT32_MAX)))
            {
                return false;
            }
        }
        if (state.ordinal == queries.count)
        {
            state.phase = Phase::descend;
            state.ordinal = 0u;
            state.node = 0u;
        }
        return true;
    }
    // Walk dependency edges within the same turn allowance even for a long chain.
    for (unsigned step = 0u; step < 64u; ++step)
    {
        if (state.phase == Phase::descend)
        {
            if ((state.node != UINT32_MAX) && !state.visited[state.node])
            {
                state.visited[state.node] = 1u;
                state.node = state.parents[state.node];
                continue;
            }
            if ((state.node != UINT32_MAX) && (state.visited[state.node] == 1u))
            {
                return false;
            }
            state.phase = Phase::unwind;
            state.node = state.ordinal;
        }
        if ((state.node != UINT32_MAX) && (state.visited[state.node] == 1u))
        {
            state.visited[state.node] = 2u;
            state.node = state.parents[state.node];
            continue;
        }
        if (++state.ordinal == queries.count)
        {
            finished = true;
            return (state.calls <= header.native_calls) && ((header.capture_attempts > 1u) || (state.calls == header.native_calls)) &&
                (randr || (header.discovery != PlatformDiscovery::captured) || (state.gdi && state.dxgi));
        }
        state.node = state.ordinal;
        state.phase = Phase::descend;
    }
    return true;
}

static bool refresh(const PlatformRefresh value) noexcept
{
    switch (value.precision)
    {
        case PlatformRefreshPrecision::rational:
        {
            return value.denominator != 0u;
        }
        case PlatformRefreshPrecision::integer_hz:
        {
            return value.denominator == 1u;
        }
        case PlatformRefreshPrecision::unknown:
        case PlatformRefreshPrecision::unspecified:
        {
            return !value.numerator && !value.denominator;
        }
    }
    return false;
}

static bool effective_limits(const PlatformReportHeader& header) noexcept
{
    const PlatformNativeLimits& limits = header.native_limits;
    constexpr PlatformSchemaLimits schema = schema_limits({});
    return (limits.capture_attempts == k_native_limits.capture_attempts) &&
        (limits.query_passes == k_native_limits.query_passes) &&
        (limits.flag_profiles == k_native_limits.flag_profiles) &&
        (limits.adapters_per_backend == k_native_limits.adapters_per_backend) &&
        (limits.sources == k_native_limits.sources) &&
        (limits.displays == k_native_limits.displays) &&
        (limits.outputs == k_native_limits.outputs) &&
        (limits.monitor_records == k_native_limits.monitor_records) &&
        (limits.ccd_paths == k_native_limits.ccd_paths) &&
        (limits.ccd_modes == k_native_limits.ccd_modes) &&
        (limits.modes_per_scope == k_native_limits.modes_per_scope) &&
        (limits.total_mode_rows == k_native_limits.total_mode_rows) &&
        (limits.native_calls == k_native_limits.native_calls) &&
        (header.schema_limits.inspected_source_bytes == schema.inspected_source_bytes) &&
        (header.schema_limits.owned_bytes == schema.owned_bytes) &&
        (header.schema_limits.result_bytes == schema.result_bytes) &&
        (header.schema_limits.work_credits == schema.work_credits) &&
        (header.schema_limits.document_nodes == schema.document_nodes) &&
        (header.schema_limits.records == schema.records) &&
        (header.schema_limits.depth == schema.depth);
}

template<typename T>
static bool zero(const T& value) noexcept
{
    static_assert(std::has_unique_object_representations_v<T>);
    constexpr T empty{};
    return std::memcmp(&value, &empty, sizeof(T)) == 0;
}

template<typename T>
static bool known(const std::uint32_t mask, const std::uint32_t bit, const T& field) noexcept
{
    return (mask & bit) || zero(field);
}

template<typename T, typename E>
static bool wrapper(const T value, const E last) noexcept
{
    return ((value.value <= last) && ((value.value != E::unknown) || !value.native_code)) || (value.value == E::other);
}

template<typename T>
static bool masks(const T& row, const std::uint32_t applicable, const std::uint32_t expected) noexcept
{
    return (row.applicable_fields == applicable) && (row.expected_fields == expected) &&
        !((expected | row.known_fields) & ~applicable);
}

static bool desktop_fields(const PlatformDesktopState& row) noexcept
{
    using namespace PlatformDesktopFields;
    const std::uint32_t mask = row.known_fields;
    return !(mask & ~63u) && known(mask, rectangle, row.rectangle) && known(mask, format, row.format) &&
        known(mask, depth, row.bits_per_pixel) && known(mask, PlatformDesktopFields::refresh, row.refresh) &&
        known(mask, rotation, row.rotation) && known(mask, scaling, row.scaling) &&
        wrapper(row.format, PlatformFormat::desktop_32bpp) && wrapper(row.rotation, PlatformRotation::counterclockwise_270) &&
        wrapper(row.scaling, PlatformScaling::unspecified) && reports::refresh(row.refresh);
}

static bool path_fields(const PlatformDisplayPath& row) noexcept
{
    const PlatformSignalState& state = row.signal;
    const std::uint32_t mask = state.known_fields;
    const PlatformDesktopImageState& image = row.desktop_image;
    using namespace PlatformSignalFields;
    return !(mask & ~127u) && known(mask, extent, state.extent) && known(mask, reported_refresh, state.reported_refresh) &&
        known(mask, physical_refresh, state.physical_refresh) && known(mask, virtual_refresh, state.virtual_refresh) &&
        known(mask, scan, state.scan) && known(mask, rotation, state.rotation) && known(mask, scaling, state.scaling) &&
        refresh(state.reported_refresh) && refresh(state.physical_refresh) && refresh(state.virtual_refresh) &&
        wrapper(state.scan, PlatformScan::interlaced_unspecified) && wrapper(state.rotation, PlatformRotation::counterclockwise_270) &&
        wrapper(state.scaling, PlatformScaling::unspecified) && !(image.known_fields & ~7u) &&
        known(image.known_fields, 1u, image.path_source_extent) && known(image.known_fields, 2u, image.image_region) &&
        known(image.known_fields, 4u, image.image_clip);
}

static bool mode_fields(const PlatformDisplayModeValue& row) noexcept
{
    using namespace PlatformModeFields;
    const std::uint32_t mask = row.known_fields;
    return !(mask & ~63u) && known(mask, extent, row.extent) && known(mask, PlatformModeFields::refresh, row.refresh) &&
        known(mask, depth, row.bits_per_pixel) && known(mask, scan, row.scan) &&
        known(mask, scaling, row.scaling) && known(mask, rotation, row.rotation) && wrapper(row.scan, PlatformScan::interlaced_unspecified) &&
        wrapper(row.rotation, PlatformRotation::counterclockwise_270) && wrapper(row.scaling, PlatformScaling::unspecified) &&
        reports::refresh(row.refresh);
}

static bool randr_scan(const PlatformScanValue scan) noexcept
{
    return scan.value == ((scan.native_code & 16u) ? PlatformScan::interlaced_unspecified : PlatformScan::progressive);
}

static bool randr_rotation(const PlatformRotationValue rotation) noexcept
{
    switch (rotation.native_code)
    {
        case 1u: return rotation.value == PlatformRotation::identity;
        case 2u: return rotation.value == PlatformRotation::counterclockwise_90;
        case 4u: return rotation.value == PlatformRotation::counterclockwise_180;
        case 8u: return rotation.value == PlatformRotation::counterclockwise_270;
        default: return false;
    }
}

static bool randr_rate(const PlatformTiming timing, const PlatformRefresh& rate, const bool known_rate) noexcept
{
    if (timing == PlatformTiming::derived)
    {
        return known_rate && (rate.precision == PlatformRefreshPrecision::rational) && rate.numerator &&
            rate.denominator && (common_divisor(rate.numerator, rate.denominator) == 1u);
    }
    return !known_rate && ((timing == PlatformTiming::absent) || (timing == PlatformTiming::unusable)) && zero(rate);
}

static bool address_valid(const PlatformNativeIdentity& row) noexcept
{
    using I = PlatformNativeIdentityKind;
    const PlatformDeviceAddress& value = row.address;
    PlatformDeviceAddress expected{};
    switch (row.kind)
    {
        case I::randr_provider:
        case I::randr_crtc:
        case I::randr_output:
        {
            if (!value.xid) return false;
            expected.xid = value.xid;
            break;
        }
        case I::drm_primary:
        case I::drm_render:
        {
            if (!value.major_number) return false;
            expected.major_number = value.major_number;
            expected.minor_number = value.minor_number;
            break;
        }
        case I::pci_address:
        {
            if ((value.bus > 255u) || (value.device > 31u) || (value.function_number > 7u))
            {
                return false;
            }
            expected.domain = value.domain;
            expected.bus = value.bus;
            expected.device = value.device;
            expected.function_number = value.function_number;
            break;
        }
        case I::drm_connector:
        {
            if (!value.connector || !value.major_number)
            {
                return false;
            }
            expected.major_number = value.major_number;
            expected.minor_number = value.minor_number;
            expected.connector = value.connector;
            break;
        }
        default:
        {
            return false;
        }
    }
    return (row.text.string_value_id == -1) && (row.bytes.collection_id == -1) &&
        !std::memcmp(&expected, &value, sizeof(value));
}

bool SReportTables::topology_row(const EFactTable table, const std::uint32_t i) const noexcept
{
    switch (table)
    {
        case EFactTable::identities:
        {
            PlatformNativeIdentity row{};
            if (!read(view, identities.entry, i, row) || !query(row.query_id))
            {
                return false;
            }
            PlatformNativeIdentity policy = row;
            identity_permissions(policy);
            if ((row.scope != policy.scope) || (row.permitted_uses != policy.permitted_uses))
            {
                return false;
            }
            if (randr) return address_valid(row);
            if (!zero(row.address)) return false;
            if ((row.kind >= PlatformNativeIdentityKind::windows_adapter_luid) && (row.kind <= PlatformNativeIdentityKind::windows_ccd_target))
            {
                const std::uint32_t size = (row.kind == PlatformNativeIdentityKind::windows_adapter_luid) ? 8u : 12u;
                if ((row.bytes.count != size) || (row.text.string_value_id != -1))
                {
                    return false;
                }
            }
            else if ((row.kind < PlatformNativeIdentityKind::windows_adapter_device_path) ||
                (row.kind > PlatformNativeIdentityKind::windows_monitor_interface_name) ||
                (row.text.string_value_id <= 0) || (row.bytes.collection_id != -1))
            {
                return false;
            }
            return true;
        }
        case EFactTable::adapters:
        {
            PlatformAdapter row{};
            if (!read(view, adapters.entry, i, row) || !fact_query(row.label_query_id, PlatformQueryKind::adapter_description,
                PlatformSubjectKind::adapter, row.id, (row.label.string_value_id >= 0)) ||
                !query(row.discovery_query_id))
            {
                return false;
            }
            return true;
        }
        case EFactTable::sources:
        {
            PlatformDisplaySource row{};
            if (!read(view, sources.entry, i, row) || ((!randr || row.adapter_id) && (adapters.find(row.adapter_id) == UINT32_MAX)))
            {
                return false;
            }
            if (randr)
            {
                PlatformQueryResult transform{};
                PlatformTransform matrix = row.transform;
                matrix.query_id = 0u;
                matrix.reflect_x = matrix.reflect_y = PlatformTruth::unknown;
                return (row.active == PlatformTruth::yes) && (row.primary == PlatformTruth::unknown) &&
                    (row.desktop_attached == PlatformTruth::yes) && !row.annotation_query_id && zero(row.current_settings) &&
                    fact_query(row.topology_query_id, PlatformQueryKind::source_identity, PlatformSubjectKind::source, row.id, true) &&
                    (row.desktop.query_id == row.topology_query_id) && desktop_fields(row.desktop) &&
                    masks(row.desktop, PlatformDesktopFields::rectangle, PlatformDesktopFields::rectangle) &&
                    row.desktop.rectangle.width && row.desktop.rectangle.height &&
                    (row.transform.reflect_x >= PlatformTruth::no) && (row.transform.reflect_x <= PlatformTruth::yes) &&
                    (row.transform.reflect_y >= PlatformTruth::no) && (row.transform.reflect_y <= PlatformTruth::yes) &&
                    fact_query(row.transform.query_id, PlatformQueryKind::source_transform, PlatformSubjectKind::source, row.id, false) &&
                    lookup(queries, row.transform.query_id, transform) && ((transform.status == PlatformQueryStatus::success) || zero(matrix));
            }
            if (!zero(row.transform) || !masks(row.desktop, windows::desktop_fields, windows::desktop_expected(row.desktop.format.native_code)) ||
                !masks(row.current_settings, windows::settings_fields, windows::settings_fields) ||
                !query(row.topology_query_id) || !fact_query(row.annotation_query_id, PlatformQueryKind::desktop_annotation,
                    PlatformSubjectKind::source, row.id, ((row.primary != PlatformTruth::unknown) || (row.desktop_attached != PlatformTruth::unknown)), true) ||
                !query(row.desktop.query_id) || !fact_query(row.current_settings.query_id, PlatformQueryKind::current_desktop_settings,
                    PlatformSubjectKind::source, row.id, (row.current_settings.known_fields != 0u)) ||
                (row.active != PlatformTruth::yes) || (row.primary > PlatformTruth::yes) ||
                (row.desktop_attached > PlatformTruth::yes) || !desktop_fields(row.desktop) || !desktop_fields(row.current_settings))
            {
                return false;
            }
            return true;
        }
        case EFactTable::displays:
        {
            PlatformDisplay row{};
            if (!read(view, displays.entry, i, row) || ((!randr || row.adapter_id) && (adapters.find(row.adapter_id) == UINT32_MAX)))
            {
                return false;
            }
            if (randr)
            {
                PlatformQueryResult selection{};
                const bool from_connector = row.connection_query_id != row.properties_query_id;
                if (from_connector && ((row.connection.value == PlatformConnection::unknown) ||
                    (row.connection_query_id != connectors[i]) ||
                    !fact_query(row.connection_query_id, PlatformQueryKind::device_identity, PlatformSubjectKind::display, row.id, true)))
                {
                    return false;
                }
                return (row.active >= PlatformTruth::no) && (row.active <= PlatformTruth::yes) && (row.available <= PlatformTruth::yes) &&
                    (row.primary <= PlatformTruth::yes) && (row.non_desktop <= PlatformTruth::yes) &&
                    lookup(queries, primary, selection) && ((row.primary != PlatformTruth::unknown) == (selection.status == PlatformQueryStatus::success)) &&
                    (row.label_query_id == row.state_query_id) &&
                    fact_query(row.state_query_id, PlatformQueryKind::display_identity, PlatformSubjectKind::display, row.id, true) &&
                    fact_query(row.properties_query_id, PlatformQueryKind::output_properties, PlatformSubjectKind::display, row.id,
                        ((connectors[i] && (connectors[i] != UINT32_MAX)) || (row.connection.value != PlatformConnection::unknown) ||
                            (row.non_desktop != PlatformTruth::unknown))) &&
                    wrapper(row.connection, PlatformConnection::virtual_output) &&
                    ((row.active == PlatformTruth::yes) || zero(row.estimated_millidpi));
            }
            if ((row.primary != PlatformTruth::unknown) || (row.non_desktop != PlatformTruth::unknown) ||
                !zero(row.millimetres) || !zero(row.estimated_millidpi) || row.properties_query_id ||
                !fact_query(row.label_query_id, PlatformQueryKind::display_identity, PlatformSubjectKind::display, row.id, (row.label.string_value_id >= 0)) ||
                !query(row.connection_query_id) || !query(row.state_query_id) ||
                (row.active > PlatformTruth::yes) || (row.available > PlatformTruth::yes) ||
                !wrapper(row.connection, PlatformConnection::virtual_output) || ((row.active != PlatformTruth::yes) && (row.available != PlatformTruth::yes)))
            {
                return false;
            }
            return true;
        }
        case EFactTable::paths:
        {
            PlatformDisplayPath row{};
            PlatformDisplaySource source{};
            PlatformDisplay display{};
            if (!read(view, paths.entry, i, row) || !lookup(sources, row.source_id, source) ||
                !lookup(displays, row.display_id, display) || (source.active != PlatformTruth::yes) ||
                (display.active != PlatformTruth::yes) || !query(row.query_id) || !query(row.signal.query_id) ||
                !path_fields(row))
            {
                return false;
            }
            if (randr)
            {
                const PlatformSignalState& state = row.signal;
                const bool known_rate = (state.known_fields & PlatformSignalFields::physical_refresh) != 0u;
                return (row.query_id == source.topology_query_id) && (row.signal.query_id == row.query_id) &&
                    zero(row.desktop_image) && (row.image_supplied == PlatformTruth::unknown) &&
                    masks(state, randr_signal_fields, randr_signal_expected(state.timing)) &&
                    randr_rate(state.timing, state.physical_refresh, known_rate) &&
                    (!complete_coverage || (state.timing != PlatformTiming::unusable)) &&
                    (display.estimated_millidpi.width == estimated_millidpi(state.extent.width, display.millimetres.width)) &&
                    (display.estimated_millidpi.height == estimated_millidpi(state.extent.height, display.millimetres.height)) &&
                    state.extent.width && state.extent.height &&
                    randr_rotation(state.rotation) && randr_scan(state.scan);
            }
            const std::uint32_t signal = windows::signal_expected(profile, row.native_flags);
            const std::uint32_t image = (row.image_supplied == PlatformTruth::yes) ? 7u : 0u;
            return ((row.image_supplied == PlatformTruth::yes) || (row.image_supplied == PlatformTruth::no)) &&
                (row.signal.timing == PlatformTiming::reported) && masks(row.signal, signal, signal) &&
                masks(row.desktop_image, image, image) && query(row.desktop_image.query_id);
        }
        default:
        {
            return false;
        }
    }
}

static bool identity_query(const PlatformNativeIdentityKind identity, const PlatformQueryResult& query,
    const PlatformSubjectKind owner, const std::uint32_t owner_id, const std::uint32_t adapter_id,
    const std::uint32_t inventory_id) noexcept
{
    using I = PlatformNativeIdentityKind;
    using S = PlatformSubjectKind;
    using Q = PlatformQueryKind;
    const bool own_query = (query.subject_kind == owner) && (query.subject_id == owner_id);
    switch (identity)
    {
        case I::randr_provider:
        {
            return (owner == S::adapter) && (query.kind == Q::adapter_description) && own_query;
        }
        case I::randr_crtc:
        {
            return (owner == S::source) && (query.kind == Q::source_identity) && own_query;
        }
        case I::randr_output:
        {
            return (owner == S::display) && (query.kind == Q::display_identity) && own_query;
        }
        case I::drm_primary:
        case I::drm_render:
        case I::pci_address:
        {
            return (owner == S::adapter) && (query.kind == Q::device_identity) && own_query &&
                (query.api == PlatformQueryApi::linux_sysfs);
        }
        case I::drm_connector:
        {
            return (owner == S::display) && adapter_id && (query.kind == Q::device_identity) && own_query &&
                (query.api == PlatformQueryApi::linux_sysfs);
        }
        case I::windows_adapter_luid:
        {
            return (owner == S::adapter) && ((query.id == inventory_id) || ((query.kind == Q::adapter_description) && own_query));
        }
        case I::windows_ccd_source:
        {
            return (owner == S::source) && (query.id == inventory_id);
        }
        case I::windows_ccd_target:
        {
            return (owner == S::display) && (query.id == inventory_id);
        }
        case I::windows_adapter_device_path:
        {
            return (owner == S::adapter) && (query.kind == Q::adapter_identity) && own_query;
        }
        case I::windows_gdi_source_name:
        {
            return (owner == S::source) && (query.kind == Q::source_identity) && own_query;
        }
        case I::windows_monitor_device_path:
        {
            return (owner == S::display) && (query.kind == Q::display_identity) && own_query;
        }
        case I::windows_dxgi_output_name:
        {
            return (owner == S::mode_catalogue) && (query.kind == Q::output_description) &&
                (query.subject_kind == S::adapter) && (query.subject_id == adapter_id);
        }
        case I::windows_monitor_interface_name:
        {
            // GDI enumerates these under a source name, including names without a unique CCD source match.
            return (owner == S::display) && (query.kind == Q::desktop_annotation) && (query.native_flags == 1u) &&
                ((query.subject_kind == S::source) || (query.subject_kind == S::report));
        }
    }
    return false;
}

bool SReportTables::prepare_evidence(SEvidence& facts) const noexcept
{
    if (!facts.source_keys.reserve(sources.count) || !facts.target_keys.reserve(displays.count) ||
        (identities.count && !facts.reached.push_back_zeroed(identities.count)) || (bytes.count && !facts.payload.push_back_zeroed(bytes.count)) ||
        (sources.count && !facts.source_paths.push_back_zeroed(sources.count)) || (displays.count && !facts.display_paths.push_back_zeroed(displays.count)) ||
        (adapters.count && (!facts.has_luid.push_back_zeroed(adapters.count) || !facts.luids.push_back_zeroed(adapters.count))))
    {
        return false;
    }
    return true;
}

bool SReportTables::evidence_row(SEvidence& facts, const PlatformReportHeader& header, const EFactTable table,
    const std::uint32_t i) const noexcept
{
    const auto range = [&](const schema::SSpanReference span, const PlatformSubjectKind subject,
        const std::uint32_t ordinal, const std::uint32_t subject_id, const std::uint32_t adapter_id) noexcept
    {
        bool tuple{};
        PlatformDeviceAddress render{};
        std::uint32_t kinds{};
        if (span.count > facts.work) return false;
        facts.work -= span.count;
        for (std::uint32_t n = 0u; n < span.count; ++n)
        {
            const std::uint32_t i = static_cast<std::uint32_t>(span.first) + n;
            PlatformNativeIdentity row{};
            PlatformQueryResult query{};
            if (!read(view, identities.entry, i, row) || !lookup(queries, row.query_id, query) ||
                (query.status != PlatformQueryStatus::success) ||
                !identity_query(row.kind, query, subject, subject_id, adapter_id, header.inventory_query_id))
            {
                return false;
            }
            if (!facts.reached[i]) ++facts.reached_count;
            facts.reached[i] = 1u;
            using I = PlatformNativeIdentityKind;
            using S = PlatformSubjectKind;
            if (randr)
            {
                const std::uint32_t bit = 1u << static_cast<unsigned>(row.kind);
                if (kinds & bit) return false;
                kinds |= bit;
                if (row.kind <= I::randr_output)
                {
                    tuple = true;
                    for (std::size_t j = 0u; j < facts.xids.size(); ++j)
                    {
                        if (facts.xids[j] == row.address.xid)
                        {
                            return false;
                        }
                    }
                    if (!facts.xids.push_back(row.address.xid))
                    {
                        return false;
                    }
                }
                else if (row.kind == I::drm_connector)
                {
                    const std::uint32_t adapter = adapters.find(adapter_id);
                    if ((adapter >= adapters.count) || (connectors[ordinal] != query.id))
                    {
                        return false;
                    }
                    const PlatformDeviceAddress& primary_node = facts.primary_nodes[adapter];
                    if ((row.address.major_number != primary_node.major_number) ||
                        (row.address.minor_number != primary_node.minor_number))
                    {
                        return false;
                    }
                    for (std::uint32_t prior = 0u; prior < ordinal; ++prior)
                    {
                        const PlatformDeviceAddress& other = facts.connectors[prior];
                        if ((other.connector == row.address.connector) && (other.major_number == row.address.major_number) &&
                            (other.minor_number == row.address.minor_number))
                        {
                            return false;
                        }
                    }
                    facts.connectors[ordinal] = row.address;
                }
                else
                {
                    if ((query.id != nodes[ordinal]) || (query.returned_count != (span.count - 1u)))
                    {
                        return false;
                    }
                    if (row.kind == I::drm_primary) facts.primary_nodes[ordinal] = row.address;
                    if (row.kind == I::drm_render) render = row.address;
                }
            }
            else if (row.kind <= I::windows_ccd_target)
            {
                if (tuple) return false;
                tuple = true;
                std::uint64_t luid{};
                std::uint32_t endpoint{};
                for (std::uint32_t b = 0u; b < row.bytes.count; ++b)
                {
                    const std::uint32_t at = static_cast<std::uint32_t>(row.bytes.first) + b;
                    PlatformByte byte{};
                    if (!read(view, bytes.entry, at, byte))
                    {
                        return false;
                    }
                    if (!facts.payload[at]) ++facts.payload_count;
                    facts.payload[at] = 1u;
                    if (b < 8u) luid |= static_cast<std::uint64_t>(byte.value) << (b << 3u);
                    else endpoint |= static_cast<std::uint32_t>(byte.value) << ((b - 8u) << 3u);
                }
                if (subject == S::adapter)
                {
                    for (std::uint32_t prior = 0u; prior < ordinal; ++prior)
                    {
                        if (facts.has_luid[prior] && (facts.luids[prior] == luid))
                        {
                            return false;
                        }
                    }
                    facts.has_luid[ordinal] = 1u;
                    facts.luids[ordinal] = luid;
                }
                else
                {
                    const std::uint32_t a = adapters.find(adapter_id);
                    if (!facts.has_luid[a] || (luid != facts.luids[a]))
                    {
                        return false;
                    }
                    TPodVector<SEvidence::SEndpoint>& keys = (subject == S::source) ? facts.source_keys : facts.target_keys;
                    for (std::size_t k = 0u; k < keys.size(); ++k)
                    {
                        if ((keys[k].luid == luid) && (keys[k].endpoint == endpoint))
                        {
                            return false;
                        }
                    }
                    if (!keys.push_back({ luid, endpoint }))
                    {
                        return false;
                    }
                }
            }
        }
        if (randr)
        {
            if (subject == PlatformSubjectKind::adapter)
            {
                const PlatformDeviceAddress& node = facts.primary_nodes[ordinal];
                const bool opened = opens[ordinal] && (opens[ordinal] != UINT32_MAX);
                const bool resolved = nodes[ordinal] && (nodes[ordinal] != UINT32_MAX);
                return tuple && (opened == static_cast<bool>(nodes[ordinal])) &&
                    (resolved == static_cast<bool>(node.major_number || render.major_number)) &&
                    (!node.major_number || (node.major_number != render.major_number) || (node.minor_number != render.minor_number));
            }
            if (subject == PlatformSubjectKind::display)
            {
                const bool linked = connectors[ordinal] && (connectors[ordinal] != UINT32_MAX);
                return tuple && (linked == static_cast<bool>(facts.connectors[ordinal].connector));
            }
            return tuple;
        }
        return ((subject != PlatformSubjectKind::source) && (subject != PlatformSubjectKind::display)) || tuple;
    };
    switch (table)
    {
        case EFactTable::adapters:
        {
            PlatformAdapter a{};
            PlatformQueryResult discovery{};
            if (!read(view, adapters.entry, i, a) || !range(a.identities, PlatformSubjectKind::adapter, i, a.id, a.id) ||
                !lookup(queries, a.discovery_query_id, discovery))
            {
                return false;
            }
            if (randr)
            {
                return (a.discovery_query_id == providers) && (discovery.status == PlatformQueryStatus::success);
            }
            if (a.discovery_query_id == header.inventory_query_id)
            {
                if (!facts.has_luid[i]) return false;
            }
            else if (discovery.kind == PlatformQueryKind::adapter_output_inventory)
            {
                // A later enumeration error can follow an observed adapter whose own description failed.
                if ((discovery.subject_kind != PlatformSubjectKind::report) || !discovery.returned_count ||
                    ((discovery.status != PlatformQueryStatus::success) && (discovery.status != PlatformQueryStatus::failed) &&
                        (discovery.status != PlatformQueryStatus::unsupported)))
                {
                    return false;
                }
            }
            else if ((discovery.kind != PlatformQueryKind::adapter_description) || (discovery.status != PlatformQueryStatus::success) ||
                (discovery.subject_kind != PlatformSubjectKind::adapter) || (discovery.subject_id != a.id))
            {
                return false;
            }
            return true;
        }
        case EFactTable::paths:
        {
            PlatformDisplayPath p{};
            if (!read(view, paths.entry, i, p) ||
                (randr ? (facts.display_paths[displays.find(p.display_id)] != 0u) :
                    ((p.query_id != header.inventory_query_id) || (p.signal.query_id != p.query_id) || (p.desktop_image.query_id != p.query_id))))
            {
                return false;
            }
            facts.source_paths[sources.find(p.source_id)] = 1u;
            facts.display_paths[displays.find(p.display_id)] = 1u;
            return true;
        }
        case EFactTable::sources:
        {
            PlatformDisplaySource s{};
            if (!read(view, sources.entry, i, s) || !facts.source_paths[i] || (!randr && (s.topology_query_id != header.inventory_query_id)) ||
                (s.desktop.query_id != s.topology_query_id) || !range(s.identities, PlatformSubjectKind::source, i, s.id, s.adapter_id))
            {
                return false;
            }
            return true;
        }
        case EFactTable::displays:
        {
            PlatformDisplay d{};
            if (!read(view, displays.entry, i, d) || (static_cast<bool>(facts.display_paths[i]) != (d.active == PlatformTruth::yes)) ||
                (!randr && ((d.state_query_id != header.inventory_query_id) || (d.connection_query_id != header.inventory_query_id))) ||
                ((d.primary == PlatformTruth::yes) && facts.has_primary) ||
                !range(d.identities, PlatformSubjectKind::display, i, d.id, d.adapter_id))
            {
                return false;
            }
            facts.has_primary |= d.primary == PlatformTruth::yes;
            return true;
        }
        case EFactTable::monitors:
        {
            PlatformLogicalMonitor monitor{};
            if (!read(view, monitors.entry, i, monitor) || (monitor.query_id != monitor_query) ||
                !monitor.rectangle.width || !monitor.rectangle.height || (monitor.primary < PlatformTruth::no) ||
                ((monitor.primary == PlatformTruth::yes) && facts.has_primary_monitor) ||
                (monitor.primary > PlatformTruth::yes) || (monitor.automatic < PlatformTruth::no) ||
                (monitor.automatic > PlatformTruth::yes) || (monitor.members.collection_id < 0) ||
                (monitor.members.count > displays.count) ||
                (monitor.members.count && (static_cast<std::uint32_t>(monitor.members.first) != facts.member_count)))
            {
                return false;
            }
            facts.has_primary_monitor |= monitor.primary == PlatformTruth::yes;
            bool seen[k_native_limits.displays]{};
            for (std::uint32_t n = 0u; n < monitor.members.count; ++n)
            {
                PlatformMonitorMember member{};
                if (!read(view, members.entry, facts.member_count++, member))
                {
                    return false;
                }
                const std::uint32_t index = displays.find(member.display_id);
                if ((index == UINT32_MAX) || seen[index])
                {
                    return false;
                }
                seen[index] = true;
            }
            return true;
        }
        case EFactTable::catalogues:
        {
            PlatformModeCatalogue c{};
            if (!read(view, catalogues.entry, i, c) ||
                (randr ? (c.identities.collection_id != -1) : !range(c.identities, PlatformSubjectKind::mode_catalogue, i, c.id, c.adapter_id)))
            {
                return false;
            }
            return true;
        }
        default:
        {
            return false;
        }
    }
}

template<typename Enum, std::size_t Count>
static Enum native_enum(const std::uint32_t code, const Enum (&values)[Count]) noexcept
{
    return (code < Count) ? values[code] : Enum::other;
}

// Validate the translation as well as the stored raw value. The portable
// declaration uses the Windows protocol numbers without requiring SDK headers.
static bool catalogue_value(const PlatformDisplayModeValue& mode, const PlatformQueryApi api) noexcept
{
    using namespace PlatformModeFields;
    if (!mode_fields(mode)) return false;
    if (api == PlatformQueryApi::x11_randr)
    {
        if (!mode.extent.width || !mode.extent.height || !randr_scan(mode.scan))
        {
            return false;
        }
        return randr_rate(mode.timing, mode.refresh, ((mode.known_fields & PlatformModeFields::refresh) != 0u));
    }
    if (mode.timing != PlatformTiming::reported)
    {
        return false;
    }
    if (api == PlatformQueryApi::windows_dxgi)
    {
        constexpr PlatformScan scans[]{ PlatformScan::unspecified, PlatformScan::progressive,
            PlatformScan::interlaced_upper_first, PlatformScan::interlaced_lower_first };
        constexpr PlatformScaling scalings[]{ PlatformScaling::unspecified, PlatformScaling::centered, PlatformScaling::stretched };
        const std::uint32_t scan_code = mode.scan.native_code;
        const std::uint32_t scaling_code = mode.scaling.native_code;
        return (mode.known_fields == (extent | PlatformModeFields::refresh | scan | scaling)) &&
            ((mode.refresh.precision == PlatformRefreshPrecision::rational) || (mode.refresh.precision == PlatformRefreshPrecision::unspecified)) &&
            (mode.scan.value == native_enum(scan_code, scans)) &&
            (mode.scaling.value == native_enum(scaling_code, scalings));
    }
    constexpr PlatformRotation rotations[]{ PlatformRotation::identity, PlatformRotation::counterclockwise_90,
        PlatformRotation::counterclockwise_180, PlatformRotation::counterclockwise_270 };
    constexpr PlatformScaling scalings[]{ PlatformScaling::preferred, PlatformScaling::stretched, PlatformScaling::centered };
    const std::uint32_t rotation_code = mode.rotation.native_code;
    const std::uint32_t scaling_code = mode.scaling.native_code;
    const PlatformScan scan_value = (mode.scan.native_code & 2u) ? PlatformScan::interlaced_unspecified : PlatformScan::progressive;
    return (!(mode.known_fields & scan) || (mode.scan.value == scan_value)) &&
        (!(mode.known_fields & scaling) || (mode.scaling.value == native_enum(scaling_code, scalings))) &&
        (!(mode.known_fields & rotation) || (mode.rotation.value == native_enum(rotation_code, rotations))) &&
        (!(mode.known_fields & PlatformModeFields::refresh) || (mode.refresh.precision == PlatformRefreshPrecision::unspecified) ||
            ((mode.refresh.precision == PlatformRefreshPrecision::integer_hz) && (mode.refresh.numerator > 1u)));
}

bool SReportTables::mode_batch(SModes& cursor) const noexcept
{
    const std::uint32_t i = cursor.catalogue;
    PlatformModeCatalogue row{};
    PlatformQueryResult outcome{};
    if (!read(view, catalogues.entry, i, row) || !lookup(queries, row.query_id, outcome) ||
        (row.filter_flags & ~63u) || (row.active_ordinal > row.modes.count) ||
        (row.preferred.count > row.modes.count) ||
        (row.scope < PlatformModeScope::display) || (row.scope > PlatformModeScope::native_output) ||
        !wrapper(row.format_filter, PlatformFormat::desktop_32bpp) || !wrapper(row.orientation_filter, PlatformRotation::counterclockwise_270) ||
        ((row.modes.collection_id >= 0) != (outcome.status == PlatformQueryStatus::success)) ||
        (row.modes.count > outcome.returned_count) || (row.modes.count > k_native_limits.modes_per_scope) ||
        (row.adapter_id && (adapters.find(row.adapter_id) == UINT32_MAX)) ||
        (row.source_id && (sources.find(row.source_id) == UINT32_MAX)) ||
        (row.display_id && (displays.find(row.display_id) == UINT32_MAX)))
    {
        return false;
    }
    if (!cursor.ordinal) cursor.raw += outcome.returned_count;
    if ((outcome.returned_count > k_native_limits.modes_per_scope) || (cursor.raw > k_native_limits.total_mode_rows))
    {
        return false;
    }
    PlatformDisplaySource source{};
    PlatformDisplay display{};
    if ((row.source_id && (!lookup(sources, row.source_id, source) || (row.adapter_id && (source.adapter_id != row.adapter_id)))) ||
        (row.display_id && (!lookup(displays, row.display_id, display) || (row.adapter_id && (display.adapter_id != row.adapter_id)))))
    {
        return false;
    }
    if (randr)
    {
        const bool success = outcome.status == PlatformQueryStatus::success;
        if (!row.display_id || (row.scope != PlatformModeScope::display) || row.source_id || row.filter_flags ||
            !zero(row.format_filter) || !zero(row.orientation_filter) || (row.adapter_id != display.adapter_id) ||
            (row.applicable_fields != randr_mode_fields) || (row.expected_fields != randr_mode_fields) ||
            (outcome.subject_kind != PlatformSubjectKind::display) || (outcome.subject_id != row.display_id) ||
            ((row.query_id != display.state_query_id) && (outcome.kind != PlatformQueryKind::mode_catalogue)) ||
            ((row.preferred.collection_id >= 0) != success) || (success && (static_cast<bool>(row.modes.count) != static_cast<bool>(outcome.returned_count))) ||
            (static_cast<bool>(row.active_ordinal) != (success && (display.active == PlatformTruth::yes))))
        {
            return false;
        }
        if (!cursor.ordinal)
        {
            const std::uint32_t index = displays.find(row.display_id);
            if (cursor.listed[index]) return false;
            cursor.listed[index] = true;
            if (row.active_ordinal)
            {
                cursor.active = {};
                for (std::uint32_t n = 0u; n < paths.count; ++n)
                {
                    PlatformDisplayPath path{};
                    if (!read(view, paths.entry, n, path))
                    {
                        return false;
                    }
                    if (path.display_id == row.display_id)
                    {
                        cursor.active = path.signal;
                        break;
                    }
                }
            }
            std::uint32_t previous{};
            for (std::uint32_t n = 0u; n < row.preferred.count; ++n)
            {
                PlatformModeReference ref{};
                if (((row.preferred.first + n) != cursor.references) || !read(view, preferred.entry, cursor.references, ref) ||
                    (ref.ordinal <= previous) || (ref.ordinal > row.modes.count))
                {
                    return false;
                }
                previous = ref.ordinal;
                ++cursor.references;
            }
        }
    }
    else if ((outcome.kind != PlatformQueryKind::mode_catalogue) || (outcome.subject_kind != PlatformSubjectKind::mode_catalogue) ||
        (outcome.subject_id != row.id) || row.active_ordinal || (row.preferred.collection_id != -1) ||
        (row.expected_fields != ((outcome.api == PlatformQueryApi::windows_dxgi) ? windows::dxgi_fields : windows::gdi_fields)) ||
        (row.applicable_fields != (row.expected_fields | PlatformModeFields::scaling)))
    {
        return false;
    }
    else if (outcome.api == PlatformQueryApi::windows_gdi_settings)
    {
        if ((row.scope != PlatformModeScope::source) || (row.filter_flags != 3u) || outcome.native_flags || !zero(row.format_filter))
        {
            return false;
        }
    }
    else if ((outcome.api != PlatformQueryApi::windows_dxgi) || (outcome.native_flags != 3u) || (row.filter_flags != 60u) ||
        (row.scope != PlatformModeScope::native_output) || (row.format_filter.value != PlatformFormat::rgba8_unorm) ||
        (row.format_filter.native_code != 28u))
    {
        return false;
    }
    if (((row.scope == PlatformModeScope::display) && !row.display_id) ||
        ((row.scope == PlatformModeScope::source) && (!row.source_id || row.display_id)) ||
        ((row.scope == PlatformModeScope::native_output) && (!row.adapter_id || row.display_id)))
    {
        return false;
    }
    const std::uint32_t end = std::min(row.modes.count, (cursor.ordinal + 64u));
    for (; cursor.ordinal < end; ++cursor.ordinal)
    {
        const std::uint32_t index = static_cast<std::uint32_t>(row.modes.first) + cursor.ordinal;
        schema::CDataValueView value;
        PlatformDisplayModeValue mode{};
        if ((index >= modes.count) || !view.value(modes.entry, index, value) || !mode_reader.read(view, value, mode) ||
            (complete_coverage && randr && (mode_expected(row, mode) & ~mode.known_fields)) ||
            (mode.known_fields & ~row.applicable_fields) || !catalogue_value(mode, outcome.api) ||
            (cursor.ordinal && (compare_modes(cursor.previous, mode) >= 0)))
        {
            return false;
        }
        if (row.active_ordinal == (cursor.ordinal + 1u))
        {
            const PlatformSignalState& signal = cursor.active;
            if ((signal.extent.width != mode.extent.width) || (signal.extent.height != mode.extent.height) ||
                (signal.scan.value != mode.scan.value) || (signal.scan.native_code != mode.scan.native_code) ||
                (signal.physical_refresh.precision != mode.refresh.precision) ||
                (signal.physical_refresh.numerator != mode.refresh.numerator) ||
                (signal.physical_refresh.denominator != mode.refresh.denominator) ||
                (signal.timing != mode.timing))
            {
                return false;
            }
        }
        cursor.previous = mode;
        if (!cursor.owners[index])
        {
            cursor.owners[index] = i + 1u;
            ++cursor.reached;
        }
        else
        {
            PlatformModeCatalogue owner{};
            if (!read(view, catalogues.entry, (cursor.owners[index] - 1u), owner) || (owner.modes.first != row.modes.first) ||
                (owner.modes.count != row.modes.count) || !same_mode_context(row, owner))
            {
                return false;
            }
        }
    }
    if (cursor.ordinal == row.modes.count)
    {
        if (row.modes.count && (cursor.owners[row.modes.first] == (i + 1u)))
        {
            // value() returns records inside the acquired file. Verify a packed
            // range before comparing complete lists without materialising them.
            const auto first = static_cast<std::uint32_t>(row.modes.first);
            schema::CDataValueView head, tail;
            CByteConstView start, last;
            const std::size_t size = row.modes.count * sizeof(PlatformDisplayModeValue);
            if (!view.value(modes.entry, first, head) || !view.value(modes.entry, (first + row.modes.count - 1u), tail) ||
                !view.bytes(head, start) || !view.bytes(tail, last) ||
                ((last.data() - start.data()) != static_cast<std::ptrdiff_t>(size - sizeof(PlatformDisplayModeValue))))
            {
                return false;
            }
            for (std::size_t n = 0u; n < cursor.lists.size(); ++n)
            {
                const auto& prior = cursor.lists[n];
                if ((row.modes.count == prior.catalogue.modes.count) && same_mode_context(row, prior.catalogue) &&
                    (std::memcmp(start.data(), prior.first, size) == 0))
                {
                    return false;
                }
            }
            if (!cursor.lists.push_back({ row, start.data() }))
            {
                return false;
            }
        }
        ++cursor.catalogue;
        cursor.ordinal = 0u;
    }
    return true;
}

//==============================================================================
//  Validation state and progress
//==============================================================================

struct SValidationState
{
    enum class EPhase { index, header_ranges, outcomes, topology, modes, evidence, done };
    schema::CDataBlockView owned_view;
    const schema::CDataBlockView& view;
    SReportTables tables{ view };
    PlatformReportHeader header{};
    SReportTables::SModes modes;
    SEvidence facts;
    SQueryValidation queries;
    SRowCursor rows;
    EPhase phase{ EPhase::index };
    std::uint32_t index{}, nonempty{}, section_collections{};

    explicit SValidationState(const schema::CDataBlockView* const borrowed = nullptr) noexcept
        : view{ borrowed ? *borrowed : owned_view } {}

    bool advance_rows(const bool evidence, bool& finished) noexcept
    {
        // Adapter identities must precede source/target tuples, and path flags
        // must be available before testing source/display activity.
        struct SGroup { EFactTable kind; std::uint32_t count; };
        const SGroup topology[]{ { EFactTable::identities, tables.identities.count }, { EFactTable::adapters, tables.adapters.count },
            { EFactTable::sources, tables.sources.count }, { EFactTable::displays, tables.displays.count }, { EFactTable::paths, tables.paths.count },
            { EFactTable::monitors, 0u } };
        const SGroup provenance[]{ { EFactTable::adapters, tables.adapters.count }, { EFactTable::paths, tables.paths.count },
            { EFactTable::sources, tables.sources.count }, { EFactTable::displays, tables.displays.count }, { EFactTable::catalogues, tables.catalogues.count },
            { EFactTable::monitors, tables.monitors.count } };
        static_assert(std::extent_v<decltype(topology)> == std::extent_v<decltype(provenance)>);
        const SGroup group = evidence ? provenance[rows.table] : topology[rows.table];
        const std::uint32_t end = rows.ordinal + std::min(32u, (group.count - rows.ordinal));
        for (; rows.ordinal < end; ++rows.ordinal)
        {
            if (evidence ? !tables.evidence_row(facts, header, group.kind, rows.ordinal) : !tables.topology_row(group.kind, rows.ordinal))
            {
                return false;
            }
        }
        if (rows.ordinal == group.count)
        {
            rows.ordinal = 0u;
            if (++rows.table == std::extent_v<decltype(topology)>)
            {
                finished = true;
                rows = {};
            }
        }
        return true;
    }

};

void CReportValidation::clear() noexcept
{
    if (!m_storage.data()) return;
    reinterpret_cast<SValidationState*>(m_storage.data())->~SValidationState();
    m_storage.deallocate();
}

static SFailure begin_traversal(SValidationState& state, const schema::CDataEntryHandle instance,
    const SCaptureIdentity capture, const schema::CResolvedTypes& canonical, const bool section) noexcept
{
    constexpr SFailure invalid{ EStage::validation, EReason::invalid_data };
    const schema::CDataBlockView& view = state.view;
    if (!view.is_ready() || !expected_types(canonical, view, section, state.tables.mode_reader) ||
        (!section && (view.entry_count(schema::EDataEntryKind::instance) != 1u)))
    {
        return invalid;
    }
    schema::SDataEntryInfo header_info;
    if (!view.entry(instance, header_info) || (header_info.kind != schema::EDataEntryKind::instance) ||
        header_info.parent || !(header_info.type_name == CStringView{ "PlatformReportHeader" }) ||
        !(header_info.name == CStringView{ "report" }))
    {
        return invalid;
    }
    // Permit exactly the named Platform root and one collection of each canonical
    // element type. Checked reference binding then cannot redirect a Platform span
    // into a second collection of the same type, including an unrooted one.
    for (const schema::EDataEntryKind kind : { schema::EDataEntryKind::instance, schema::EDataEntryKind::collection })
    {
        for (std::uint32_t i = 0u; i < view.entry_count(kind); ++i)
        {
            schema::SDataEntryInfo entry;
            if (!view.entry(view.entry_at(kind, i), entry))
            {
                return invalid;
            }
            const bool platform = canonical.find_declaration(entry.type_name).is_valid();
            if (!platform && section)
            {
                continue;
            }
            if (kind == schema::EDataEntryKind::instance)
            {
                if (entry.parent || !(entry.type_name == CStringView{ "PlatformReportHeader" }) ||
                    !(entry.name == CStringView{ "report" }))
                {
                    return invalid;
                }
            }
            else
            {
                bool named{};
                for (const SCollection& collection : k_collections)
                {
                    named |= collection.matches(entry);
                }
                if (!named) return invalid;
                ++state.section_collections;
            }
        }
    }
    PlatformReportHeader& header = state.header;
    if (!read(view, instance, 0u, header) || (header.kind != PlatformReportKind::platform_report) ||
        (header.schema_version != k_report_version) || !(((header.platform == PlatformBackend::windows) &&
            (header.query_profile == PlatformQueryProfile::windows_desktop_discovery_v1)) ||
            ((header.platform == PlatformBackend::linux_x11) && (header.query_profile == PlatformQueryProfile::linux_x11_randr_v1))) ||
        (header.clock != PlatformClock::system_awake_ns) || (header.visibility_scope != PlatformVisibilityScope::calling_session) ||
        (header.coverage < PlatformCoverage::complete) || (header.coverage > PlatformCoverage::limited) ||
        (header.discovery < PlatformDiscovery::captured) || (header.discovery > PlatformDiscovery::unavailable) ||
        !effective_limits(header) || !capture.capture_id || !capture.platform_instance.value || (header.capture_id != capture.capture_id) ||
        (header.platform_instance != capture.platform_instance.value) || (header.capture_end_ns < header.capture_begin_ns) ||
        !header.capture_attempts || (header.capture_attempts > k_native_limits.capture_attempts) ||
        !header.native_calls || (header.native_calls > k_native_limits.native_calls))
    {
        return invalid;
    }
    return {};
}

SFailure CReportValidation::begin(const schema::CBakedDataBlock& block, const SCaptureIdentity capture,
    const schema::SDataOperationLimits limits, const schema::CResolvedTypes& canonical) noexcept
{
    constexpr SFailure invalid{ EStage::validation, EReason::invalid_data };
    if (m_storage.data()) return invalid;
    if (!m_storage.reallocate(sizeof(SValidationState), sizeof(SValidationState), alignof(SValidationState)))
    {
        return { EStage::validation, EReason::allocation_failed };
    }
    auto& state = *new (m_storage.data()) SValidationState{};
    schema::SDataOperationDiagnostic diagnostic;
    if (!state.owned_view.bind(block, limits, diagnostic))
    {
        if (diagnostic.reason == schema::EDataOperationReason::allocation_failed)
        {
            return { EStage::validation, EReason::allocation_failed };
        }
        if (diagnostic.reason == schema::EDataOperationReason::limit_exceeded)
        {
            return { EStage::validation, EReason::limit_exceeded };
        }
        return invalid;
    }
    return begin_traversal(state, state.view.find_instance(CStringView{ "PlatformReportHeader" }, CStringView{ "report" }),
        capture, canonical, false);
}

SFailure CReportValidation::begin(const schema::CDataBlockView& view, const SCaptureIdentity capture,
    const schema::CResolvedTypes& canonical) noexcept
{
    return begin_borrowed(view, view.find_instance(CStringView{ "PlatformReportHeader" }, CStringView{ "report" }),
        capture, canonical, false);
}

SFailure CReportValidation::begin_section(const schema::CDataBlockView& view,
    const schema::CDataEntryHandle header, const SCaptureIdentity capture,
    const schema::CResolvedTypes& canonical) noexcept
{
    return begin_borrowed(view, header, capture, canonical, true);
}

SFailure CReportValidation::begin_borrowed(const schema::CDataBlockView& view,
    const schema::CDataEntryHandle header, const SCaptureIdentity capture,
    const schema::CResolvedTypes& canonical, const bool section) noexcept
{
    if (m_storage.data())
    {
        return { EStage::validation, EReason::invalid_data };
    }
    if (!m_storage.reallocate(sizeof(SValidationState), sizeof(SValidationState), alignof(SValidationState)))
    {
        return { EStage::validation, EReason::allocation_failed };
    }
    auto& state = *new (m_storage.data()) SValidationState{ &view };
    return begin_traversal(state, header, capture, canonical, section);
}

SFailure CReportValidation::advance(bool& complete) noexcept
{
    constexpr SFailure invalid{ EStage::validation, EReason::invalid_data };
    complete = false;
    if (!m_storage.data()) return invalid;
    auto& state = *reinterpret_cast<SValidationState*>(m_storage.data());
    const auto& view = state.view;
    const PlatformReportHeader& header = state.header;
    auto& t = state.tables;
    using Phase = SValidationState::EPhase;
    switch (state.phase)
    {
        case Phase::index:
        {
            struct SBinding { STable& table; const SCollection& collection; };
            const SBinding tables[]{
#define MV_PLATFORM_COLLECTION(field, record, name, policy) { t.field, collections::field },
#include "framework/platform/report_collections.def"
#undef MV_PLATFORM_COLLECTION
            };
            const SBinding& binding = tables[state.index];
            STable& table = binding.table;
            bool finished{};
            bool allocation_failed{};
            if (!table.bind_batch(view, binding.collection, state.rows.ordinal, finished, allocation_failed))
            {
                return allocation_failed ? SFailure{ EStage::validation, EReason::allocation_failed } : invalid;
            }
            if (!finished) break;
            state.rows.ordinal = 0u;
            if (table.count) ++state.nonempty;
            if (++state.index == std::extent_v<decltype(tables)>) state.phase = Phase::header_ranges;
            break;
        }
        case Phase::header_ranges:
        {
            const bool absent = header.discovery != PlatformDiscovery::captured;
            t.complete_coverage = header.coverage == PlatformCoverage::complete;
            t.randr = header.platform == PlatformBackend::linux_x11;
            t.inventory = header.inventory_query_id;
            t.providers = header.provider_query_id;
            t.monitor_query = header.monitor_query_id;
            t.primary = header.primary_query_id;
            if ((state.nonempty != state.section_collections) || (t.monitors.count > k_native_limits.monitor_records) ||
                (t.members.count > (k_native_limits.monitor_records * k_native_limits.outputs)) ||
                (t.preferred.count > k_native_limits.total_mode_rows) ||
                ((!t.randr || absent) && !t.adapters.covers(header.adapters, absent)) || !t.sources.covers(header.sources, absent) ||
                !t.displays.covers(header.displays, absent) || !t.paths.covers(header.paths, absent) ||
                !t.catalogues.covers(header.mode_catalogues, absent) || !t.identities.covers(header.native_identities, false) ||
                !t.queries.covers(header.queries, false) || !t.queries.count || (t.sources.count > k_native_limits.sources) ||
                (t.adapters.count > (k_native_limits.adapters_per_backend << 1u)) || (t.displays.count > k_native_limits.displays) || (t.paths.count > k_native_limits.ccd_paths) ||
                (t.catalogues.count > (k_native_limits.outputs + k_native_limits.sources)) ||
                (t.modes.count > k_native_limits.total_mode_rows))
            {
                return invalid;
            }
            if ((t.modes.count && !state.modes.owners.push_back_zeroed(t.modes.count)) ||
                !state.modes.lists.reserve(t.catalogues.count) || !state.queries.parents.resize(t.queries.count) ||
                !state.queries.visited.push_back_zeroed(t.queries.count))
            {
                return { EStage::validation, EReason::allocation_failed };
            }
            state.phase = Phase::outcomes;
            break;
        }
        case Phase::outcomes:
        {
            bool finished{};
            if (!t.outcomes(header, state.queries, finished))
            {
                return invalid;
            }
            if (finished)
            {
                state.queries = {};
                state.phase = Phase::topology;
            }
            break;
        }
        case Phase::topology:
        {
            bool finished{};
            if (!state.advance_rows(false, finished))
            {
                return invalid;
            }
            if (finished) state.phase = Phase::modes;
            break;
        }
        case Phase::modes:
        {
            if (state.modes.catalogue < t.catalogues.count)
            {
                if (!t.mode_batch(state.modes))
                {
                    return invalid;
                }
            }
            else
            {
                if ((state.modes.reached != t.modes.count) || (state.modes.references != t.preferred.count))
                {
                    return invalid;
                }
                if (!t.prepare_evidence(state.facts))
                {
                    return { EStage::validation, EReason::allocation_failed };
                }
                state.phase = Phase::evidence;
            }
            break;
        }
        case Phase::evidence:
        {
            if (!state.advance_rows(true, complete))
            {
                return invalid;
            }
            if (complete)
            {
                if ((state.facts.member_count != t.members.count) || (state.facts.reached_count != t.identities.count) || (state.facts.payload_count != t.bytes.count))
                {
                    return invalid;
                }
                state.phase = Phase::done;
            }
            break;
        }
        case Phase::done:
        {
            complete = true;
            break;
        }
    }
    return {};
}

CModeReader CReportValidation::mode_reader() const noexcept
{
    if (!m_storage.data()) return {};
    const auto& state = *reinterpret_cast<const SValidationState*>(m_storage.data());
    return (state.phase == SValidationState::EPhase::done) ? state.tables.mode_reader : CModeReader{};
}

SFailure validate_report(const schema::CBakedDataBlock& block, const SCaptureIdentity capture,
    const schema::SDataOperationLimits limits) noexcept
{
    CLiveDocument source;
    schema::SDiagnostic error;
    schema::CResolvedTypes canonical;
    if (!document_parser::parse(schema_source(), source).accepted() || !canonical.resolve(source, error))
    {
        return { EStage::validation, EReason::allocation_failed };
    }
    CReportValidation validation;
    SFailure failure = validation.begin(block, capture, limits, canonical);
    bool complete{};
    while (!complete && (failure.reason == EReason::none))
    {
        failure = validation.advance(complete);
    }
    return failure;
}

}   //  namespace platform::reports
