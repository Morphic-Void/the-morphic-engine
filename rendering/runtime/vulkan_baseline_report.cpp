
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_baseline_report.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    07 Dec 26
//
//  Historical provenance is read through checked storage; live checks stay strict.

#include "runtime/vulkan_baseline_report.hpp"
#include "runtime/vulkan_audit_layout.inl"
#include "framework/platform/report.hpp"
#include "schema/blocks/data_block_format.hpp"
#include "schema/operations/data_operation_internal.hpp"
#include <cstring>

namespace rendering::vulkan
{

template<class T>
static bool row_value(const schema::CDataBlockView& view, const schema::CDataValueView row, T& value) noexcept
{
    CByteConstView bytes;
    if (!view.bytes(row, bytes) || (bytes.size() != sizeof(T)))
    {
        return false;
    }
    std::memcpy(&value, bytes.data(), sizeof(T));
    return true;
}

static EBaselineValidation disposition(const schema::SDataOperationDiagnostic& diagnostic) noexcept
{
    return ((diagnostic.reason == schema::EDataOperationReason::allocation_failed) ||
        (diagnostic.reason == schema::EDataOperationReason::limit_exceeded)) ?
        EBaselineValidation::unresolved : EBaselineValidation::rejected;
}

bool copy_audit_block(const CByteConstView bytes, CBakedDocumentBlock& output,
    schema::SDataOperationDiagnostic& diagnostic, const schema::SDataOperationLimits limits) noexcept
{
    diagnostic = {};
    diagnostic.stage = schema::EDataOperationStage::construction;
    if (output.is_ready() || !bytes.data() || !bytes.size())
    {
        diagnostic.reason = schema::EDataOperationReason::invalid_input;
        return false;
    }
    schema::detail::CDataOperation operation{ limits };
    if (!operation.valid())
    {
        diagnostic.reason = schema::EDataOperationReason::invalid_input;
        return false;
    }
    if (!operation.output(bytes.size()) || !operation.source(bytes.data(), bytes.size()) ||
        !operation.bytes_work(bytes.size()) || !operation.reserve_external(bytes.size()))
    {
        operation.diagnose(diagnostic);
        return false;
    }
    CByteBuffer copy;
    if (!copy.reallocate(bytes.size(), bytes.size(), schema::detail::k_data_block_alignment))
    {
        diagnostic.reason = schema::EDataOperationReason::allocation_failed;
        return false;
    }
    std::memcpy(copy.data(), bytes.data(), bytes.size());
    // Container validation can allocate scratch. Keep that operation's error
    // separately from the container's boolean so OOM never becomes corruption.
    schema::detail::CDataOperationScope scope{ operation };
    schema::detail::SDataBlockView container;
    schema::SDataBlockDiagnostic block;
    const bool valid = operation.reserve_external(copy.capacity() - copy.size()) &&
        schema::detail::validate_data_block(copy.data(), copy.size(), container, block) &&
        output.adopt_buffer(std::move(copy)) && schema::detail::data_healthy();
    if (!valid) (void)operation.fail(schema::EDataOperationReason::invalid_input);
    operation.diagnose(diagnostic);
    diagnostic.block = block;
    // No caller-visible diagnostic borrows an index from temporary storage.
    if (diagnostic.block.location.kind != schema::EDataBlockLocationKind::file_byte)
    {
        diagnostic.block.location = {};
    }
    if (!valid) output = {};
    return valid;
}

EBaselineValidation CBaselineReport::open(const CByteConstView bytes,
    schema::SDataOperationDiagnostic& diagnostic, const schema::SDataOperationLimits limits) noexcept
{
    clear();
    CBakedDocumentBlock copy;
    if (!copy_audit_block(bytes, copy, diagnostic, limits))
    {
        return disposition(diagnostic);
    }
    // Adoption has a second checked container traversal, with its own bounded
    // scratch scope; the already-owned copy retains the parent allocator.
    {
        schema::detail::CDataOperation operation{ limits };
        schema::detail::CDataOperationScope scope{ operation };
        schema::SDataBlockDiagnostic block;
        const bool valid = m_block.adopt_local(std::move(copy), block) && schema::detail::data_healthy();
        if (!valid) (void)operation.fail(schema::EDataOperationReason::invalid_input);
        operation.diagnose(diagnostic);
        diagnostic.block = block;
        diagnostic.block.location = {};
        if (!valid) return disposition(diagnostic);
    }
    if (!m_view.bind(m_block, limits, diagnostic))
    {
        return disposition(diagnostic);
    }
    schema::CDataValueView header;
    rendering_audit_v1::RenderingAuditHeader value{};
    if (!m_view.value(m_view.find_instance(CStringView{ "RenderingAuditHeader" }, CStringView{ "rendering_audit" }), 0u, header) ||
        !row_value(m_view, header, value))
    {
        diagnostic.reason = schema::EDataOperationReason::invalid_input;
        return EBaselineValidation::rejected;
    }
    // Check wide values before narrowing to the provider's public status enums.
    if ((value.platform_last_update > static_cast<unsigned>(platform::reports::ELastUpdate::cancelled)) ||
        (value.platform_failure_stage > static_cast<unsigned>(platform::reports::EStage::authoring)) ||
        (value.platform_failure_reason > static_cast<unsigned>(platform::reports::EReason::unsupported_backend)) ||
        (value.platform_error_domain > static_cast<unsigned>(platform::reports::EErrorDomain::hresult)))
    {
        diagnostic.reason = schema::EDataOperationReason::invalid_input;
        return EBaselineValidation::rejected;
    }
    SAuditProvenance historical;
    historical.owner = value.owner;
    historical.capture = value.capture;
    historical.platform_status = static_cast<EQueryStatus>(value.platform_status);
    historical.platform = { { value.platform_provider }, value.platform_capture };
    historical.revision = value.platform_revision;
    historical.platform_service_status = value.platform_service_status;
    historical.provider_status.completed_capture = value.platform_completed_capture;
    historical.provider_status.in_progress = value.platform_in_progress != 0;
    historical.provider_status.last_update = static_cast<platform::reports::ELastUpdate>(value.platform_last_update);
    historical.provider_status.failure = { static_cast<platform::reports::EStage>(value.platform_failure_stage),
        static_cast<platform::reports::EReason>(value.platform_failure_reason),
        static_cast<platform::reports::EErrorDomain>(value.platform_error_domain), value.platform_native_error };
    if (!validate_audit(m_view, historical, limits, diagnostic))
    {
        return disposition(diagnostic);
    }
    m_provenance = historical;
    return EBaselineValidation::valid;
}

bool CBaselineReport::release(CBakedDocumentBlock& output) noexcept
{
    if (!m_provenance.owner || output.is_ready())
    {
        return false;
    }
    m_view.clear();
    return m_block.release_local(output);
}

SBaselineFields baseline_fields(const platform_report_v1::PlatformDesktopState& value,
    const platform_report_v1::PlatformQueryApi api) noexcept
{
    using namespace platform_report_v1;
    using namespace PlatformDesktopFields;
    SBaselineFields result{ UINT32_MAX, value.known_fields };
    if (api == PlatformQueryApi::windows_ccd)
    {
        result.required = rectangle | format;
        if ((value.format.native_code >= 1u) && (value.format.native_code <= 4u)) result.required |= depth;
    }
    else if (api == PlatformQueryApi::windows_gdi_settings)
    {
        result.required = rectangle | depth | refresh | rotation | scaling;
    }
    if (value.format.value == PlatformFormat::unknown) result.known &= ~format;
    if (value.refresh.precision == PlatformRefreshPrecision::unknown) result.known &= ~refresh;
    if (value.rotation.value == PlatformRotation::unknown) result.known &= ~rotation;
    if (value.scaling.value == PlatformScaling::unknown) result.known &= ~scaling;
    return result;
}

SBaselineFields baseline_fields(const platform_report_v1::PlatformSignalState& value,
    const std::uint32_t profile, const std::uint32_t path_flags) noexcept
{
    using namespace platform_report_v1;
    using namespace PlatformSignalFields;
    SBaselineFields result{ extent | physical_refresh | reported_refresh | scan | rotation | scaling, value.known_fields };
    // QDC_VIRTUAL_REFRESH_RATE_AWARE and DISPLAYCONFIG_PATH_BOOST_REFRESH_RATE.
    if ((profile & 0x40u) && (path_flags & 0x10u)) result.required |= virtual_refresh;
    if (value.reported_refresh.precision == PlatformRefreshPrecision::unknown) result.known &= ~reported_refresh;
    if (value.physical_refresh.precision == PlatformRefreshPrecision::unknown) result.known &= ~physical_refresh;
    if (value.virtual_refresh.precision == PlatformRefreshPrecision::unknown) result.known &= ~virtual_refresh;
    if (value.scan.value == PlatformScan::unknown) result.known &= ~scan;
    if (value.rotation.value == PlatformRotation::unknown) result.known &= ~rotation;
    if (value.scaling.value == PlatformScaling::unknown) result.known &= ~scaling;
    return result;
}

SBaselineFields baseline_fields(const platform_report_v1::PlatformDesktopImageState& value) noexcept
{
    return { value.known_fields ? 7u : 0u, value.known_fields };
}

SBaselineFields baseline_fields(const platform_report_v1::PlatformDisplayModeValue& value,
    const platform_report_v1::PlatformQueryApi api) noexcept
{
    using namespace platform_report_v1;
    using namespace PlatformModeFields;
    SBaselineFields result{ UINT32_MAX, value.known_fields };
    if (api == PlatformQueryApi::windows_gdi_settings) result.required = extent | depth | refresh | scan | rotation;
    else if (api == PlatformQueryApi::windows_dxgi) result.required = extent | refresh | scan | scaling;
    if (value.refresh.precision == PlatformRefreshPrecision::unknown) result.known &= ~refresh;
    if (value.scan.value == PlatformScan::unknown) result.known &= ~scan;
    if (value.rotation.value == PlatformRotation::unknown) result.known &= ~rotation;
    if (value.scaling.value == PlatformScaling::unknown) result.known &= ~scaling;
    return result;
}

static bool required_facts(const schema::CDataBlockView& checked, const schema::SDataRangeView queries) noexcept
{
    using namespace platform_report_v1;
    struct SQuery { std::uint32_t id{}, flags{}; PlatformQueryApi api{}; bool success{}; };
    TPodVector<SQuery> index;
    if (!index.resize(queries.count)) return false;
    for (std::uint32_t i = 0u; i < queries.count; ++i)
    {
        schema::CDataValueView row;
        PlatformQueryResult value{};
        if (!schema::detail::data_work() || !checked.element(queries, i, row) || !row_value(checked, row, value))
        {
            return false;
        }
        index[i] = { value.id, value.native_flags, value.api, value.status == PlatformQueryStatus::success };
    }
    if (index.size() && !schema::detail::data_sort(index.data(), (index.data() + index.size()),
        [](const SQuery a, const SQuery b) noexcept { return a.id < b.id; }))
    {
        return false;
    }
    const auto query = [&](const std::uint32_t id) noexcept
    {
        std::size_t first{}, end = index.size();
        while (first < end)
        {
            if (!schema::detail::data_work()) return SQuery{};
            const std::size_t middle = first + ((end - first) >> 1u);
            if (index[middle].id == id) return index[middle];
            if (index[middle].id < id) first = middle + 1u;
            else end = middle;
        }
        return SQuery{};
    };
    const char* const types[]{ "PlatformDisplaySource", "PlatformDisplayPath", "PlatformModeCatalogue", "PlatformDisplay" };
    const char* const names[]{ "sources", "paths", "mode_catalogues", "displays" };
    for (unsigned table = 0u; table < std::extent_v<decltype(types)>; ++table)
    {
        const schema::CDataEntryHandle entry = checked.find_collection(CStringView{ types[table] }, CStringView{ names[table] });
        schema::SDataEntryInfo info;
        if (!entry) continue;
        if (!checked.entry(entry, info)) return false;
        for (std::uint32_t i = 0u; i < info.count; ++i)
        {
            schema::CDataValueView row;
            if (!schema::detail::data_work() || !checked.value(entry, i, row))
            {
                return false;
            }
            if (!table)
            {
                PlatformDisplaySource value{};
                if (!row_value(checked, row, value) ||
                    (query(value.desktop.query_id).api != PlatformQueryApi::windows_ccd) ||
                    (query(value.gdi_current.query_id).api != PlatformQueryApi::windows_gdi_settings) ||
                    !baseline_fields(value.desktop, query(value.desktop.query_id).api).complete() ||
                    !baseline_fields(value.gdi_current, query(value.gdi_current.query_id).api).complete())
                {
                    return false;
                }
                if (query(value.annotation_query_id).success && ((value.primary == PlatformTruth::unknown) ||
                    (value.desktop_attached == PlatformTruth::unknown)))
                {
                    return false;
                }
            }
            else if (table == 1u)
            {
                PlatformDisplayPath value{};
                if (!row_value(checked, row, value)) return false;
                const SQuery provenance = query(value.signal.query_id);
                if ((provenance.api != PlatformQueryApi::windows_ccd) ||
                    (query(value.desktop_image.query_id).api != PlatformQueryApi::windows_ccd) ||
                    !baseline_fields(value.signal, provenance.flags, value.native_flags).complete() ||
                    !baseline_fields(value.desktop_image).complete())
                {
                    return false;
                }
            }
            else if (table == 2u)
            {
                PlatformModeCatalogue catalogue{};
                schema::CDataValueView modes;
                schema::SDataRangeView range;
                if (!row_value(checked, row, catalogue) || !checked.member(row, CStringView{ "modes" }, modes) || !checked.span(modes, range))
                {
                    return false;
                }
                const SQuery provenance = query(catalogue.query_id);
                for (std::uint32_t j = 0u; j < range.count; ++j)
                {
                    schema::CDataValueView mode;
                    PlatformDisplayModeValue value{};
                    if (!schema::detail::data_work() || !checked.element(range, j, mode) || !row_value(checked, mode, value) ||
                        !baseline_fields(value, provenance.api).complete())
                    {
                        return false;
                    }
                }
            }
            else
            {
                PlatformDisplay value{};
                if (!row_value(checked, row, value) || (value.active == PlatformTruth::unknown) ||
                    (value.available == PlatformTruth::unknown) || (value.connection.value == PlatformConnection::unknown))
                {
                    return false;
                }
            }
        }
    }
    return schema::detail::data_healthy();
}

static bool rooted_dependencies(const schema::CDataBlockView& checked, const schema::SDataRangeView rows,
    const std::uint32_t root) noexcept
{
    struct SLink { std::uint32_t id{}, parent{}; std::uint8_t visited{}; };
    schema::detail::CDataOperation operation{ {} };
    schema::detail::CDataOperationScope scope{ operation };
    TPodVector<SLink> links;
    if (!operation.source(checked.file_bytes().data(), checked.file_bytes().size()) ||
        !operation.records(rows.count) || !links.resize(rows.count))
    {
        return false;
    }
    for (std::uint32_t i = 0u; i < rows.count; ++i)
    {
        schema::CDataValueView row;
        platform_report_v1::PlatformQueryResult value{};
        if (!operation.work() || !checked.element(rows, i, row) || !row_value(checked, row, value))
        {
            return false;
        }
        links[i] = { value.id, value.blocked_by_query_id, static_cast<std::uint8_t>((value.id == root) ? 2u : 0u) };
    }
    if (!schema::detail::data_sort(links.data(), (links.data() + links.size()),
        [](const SLink a, const SLink b) noexcept { return a.id < b.id; }))
    {
        return false;
    }
    const auto find = [&](const std::uint32_t id) noexcept
    {
        std::size_t begin{}, end = links.size();
        while (begin < end)
        {
            if (!operation.work()) return UINT32_MAX;
            const std::size_t middle = begin + ((end - begin) >> 1u);
            if (links[middle].id == id)
            {
                return static_cast<std::uint32_t>(middle);
            }
            if (links[middle].id < id) begin = middle + 1u;
            else end = middle;
        }
        return UINT32_MAX;
    };
    for (std::uint32_t i = 0u; i < rows.count; ++i)
    {
        std::uint32_t current = i;
        while ((current != UINT32_MAX) && !links[current].visited)
        {
            if (!operation.work()) return false;
            links[current].visited = 1u;
            current = find(links[current].parent);
        }
        if ((current == UINT32_MAX) || (links[current].visited != 2u))
        {
            return false;
        }
        current = i;
        while (links[current].visited == 1u)
        {
            if (!operation.work()) return false;
            links[current].visited = 2u;
            current = find(links[current].parent);
            if (current == UINT32_MAX) return false;
        }
    }
    return schema::detail::data_healthy();
}

static SBaselineUsability usability(const schema::CDataBlockView& checked, const bool inspect_required) noexcept
{
    using namespace platform_report_v1;
    SBaselineUsability result;
    schema::CDataValueView header;
    rendering_audit_v1::RenderingAuditHeader audit{};
    if (!checked.value(checked.find_instance(CStringView{ "RenderingAuditHeader" }, CStringView{ "rendering_audit" }), 0u, header) ||
        !row_value(checked, header, audit))
    {
        return result;
    }
    result.vulkan_complete = audit.inventory_complete && !audit.diagnostic_errors && !audit.diagnostic_truncated &&
        !audit.diagnostic_dropped && !audit.diagnostic_invalid_text && !audit.diagnostic_pending;
    // Strict validation already checks the fixed required Vulkan query profile,
    // guarded optional queries, counts and every referenced fact when complete.
    if (audit.platform_status != rendering_audit_v1::VulkanAuditQueryStatus::success)
    {
        return result;
    }
    PlatformReportHeader platform{};
    schema::CDataValueView queries;
    schema::SDataRangeView range;
    if (!checked.value(checked.find_instance(CStringView{ "PlatformReportHeader" }, CStringView{ "report" }), 0u, header) ||
        !row_value(checked, header, platform) || !checked.member(header, CStringView{ "queries" }, queries) || !checked.span(queries, range))
    {
        return result;
    }
    const bool unsupported = platform.discovery == PlatformDiscovery::unsupported;
    if ((platform.discovery != PlatformDiscovery::captured) && !unsupported)
    {
        return result;
    }
    bool inventory{}, consistency{}, limitation{};
    for (std::uint32_t i = 0u; i < range.count; ++i)
    {
        schema::CDataValueView row;
        PlatformQueryResult query{};
        if (!schema::detail::data_work() || !checked.element(range, i, row) || !row_value(checked, row, query))
        {
            return result;
        }
        result.query = query.id;
        const bool root = query.id == platform.inventory_query_id;
        const bool check = query.id == platform.consistency_query_id;
        if (unsupported)
        {
            if (root)
            {
                inventory = (query.status == PlatformQueryStatus::unsupported) &&
                    (query.reason == PlatformQueryReason::api_not_supported);
                if (!inventory) return result;
            }
            else if ((query.status != PlatformQueryStatus::blocked) && (query.status != PlatformQueryStatus::not_applicable))
            {
                return result;
            }
            consistency |= check;
            continue;
        }
        if (query.status == PlatformQueryStatus::success)
        {
            if (query.reason != PlatformQueryReason::none)
            {
                return result;
            }
            if ((root || check) && (query.native_flags != 0x51u))
            {
                return result;
            }
            inventory |= root;
            consistency |= check;
            continue;
        }
        const bool subsidiary = (query.kind == PlatformQueryKind::adapter_identity) ||
            (query.kind == PlatformQueryKind::source_identity) || (query.kind == PlatformQueryKind::display_identity) ||
            (query.kind == PlatformQueryKind::desktop_annotation) || (query.kind == PlatformQueryKind::adapter_description) ||
            (query.kind == PlatformQueryKind::output_description);
        if (!subsidiary) return result;
        const bool unavailable = (query.status == PlatformQueryStatus::unsupported) &&
            (query.reason == PlatformQueryReason::api_not_supported) &&
            ((query.kind == PlatformQueryKind::adapter_description) || (query.kind == PlatformQueryKind::output_description)) &&
            (query.api == PlatformQueryApi::windows_dxgi) && (query.subject_kind == PlatformSubjectKind::adapter) && query.subject_id &&
            (query.error_domain == PlatformErrorDomain::hresult) && (query.native_error == 0x887a0004u) &&
            query.call_count && query.attempts && !query.blocked_by_query_id && !query.returned_count;
        const bool inapplicable = (query.status == PlatformQueryStatus::not_applicable) &&
            (query.reason == PlatformQueryReason::none) && (query.error_domain == PlatformErrorDomain::none) &&
            !query.native_error && !query.call_count && !query.attempts && !query.blocked_by_query_id;
        if (!unavailable && !inapplicable)
        {
            return result;
        }
        limitation = true;
    }
    if (!inventory || !consistency || (!unsupported && (platform.coverage == PlatformCoverage::limited) && !limitation))
    {
        return result;
    }
    if (unsupported && !rooted_dependencies(checked, range, platform.inventory_query_id))
    {
        return result;
    }
    if (inspect_required && !unsupported && !required_facts(checked, range))
    {
        return result;
    }
    result.query = 0u;
    result.platform_complete = true;
    result.topology_known = !unsupported;
    result.usable = result.vulkan_complete && inspect_required;
    return result;
}

SBaselineUsability baseline_usability(const schema::CDataBlockView& checked, const bool inspect_required) noexcept
{
    // Reuse the comparison's sticky budget when present. Standalone CPU reads
    // use the same existing limits; scratch never escapes this synchronous scope.
    if (schema::detail::data_active())
    {
        return usability(checked, inspect_required);
    }
    schema::detail::CDataOperation operation{ {} };
    schema::detail::CDataOperationScope scope{ operation };
    if (!operation.source(checked.file_bytes().data(), checked.file_bytes().size()))
    {
        return {};
    }
    return usability(checked, inspect_required);
}

}   // namespace rendering::vulkan
